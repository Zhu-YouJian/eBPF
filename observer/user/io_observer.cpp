#include "io_observer.h"
#include <bpf/libbpf.h>
#include <bpf/bpf.h>
#include <linux/perf_event.h>
#include <sys/sysinfo.h>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>

namespace sagedb {

IoObserver::IoObserver(const std::string& bpf_object_path)
    : bpf_object_path_(bpf_object_path),
      running_(false),
      sampling_interval_(std::chrono::milliseconds(1000)),
      bpf_obj_(nullptr),
      process_io_map_fd_(-1),
      device_latency_map_fd_(-1),
      events_fd_(-1),
      pid_filter_fd_(-1)
{
    memset(&current_metrics_, 0, sizeof(current_metrics_));
}

IoObserver::~IoObserver()
{
    Stop();
}

bool IoObserver::Start(uint32_t target_pid)
{
    if (running_.load()) return true;

    if (bpf_object_path_.empty()) {
        std::cerr << "IoObserver: BPF object path not set" << std::endl;
        return false;
    }

    struct bpf_object *obj = bpf_object__open(bpf_object_path_.c_str());
    if (libbpf_get_error(obj)) {
        std::cerr << "IoObserver: Failed to open BPF object" << std::endl;
        return false;
    }

    if (bpf_object__load(obj) != 0) {
        std::cerr << "IoObserver: Failed to load BPF object" << std::endl;
        bpf_object__close(obj);
        return false;
    }

    bpf_obj_ = obj;

    struct bpf_map *pmap = bpf_object__find_map_by_name(obj, "process_io_map");
    if (pmap) process_io_map_fd_ = bpf_map__fd(pmap);

    struct bpf_map *dmap = bpf_object__find_map_by_name(obj, "device_latency_map");
    if (dmap) device_latency_map_fd_ = bpf_map__fd(dmap);

    struct bpf_map *emap = bpf_object__find_map_by_name(obj, "events");
    if (emap) events_fd_ = bpf_map__fd(emap);

    struct bpf_map *pfmap = bpf_object__find_map_by_name(obj, "pid_filter");
    if (pfmap) pid_filter_fd_ = bpf_map__fd(pfmap);

    if (target_pid > 0 && pid_filter_fd_ >= 0) {
        uint64_t val = 1;
        bpf_map_update_elem(pid_filter_fd_, &target_pid, &val, BPF_ANY);
    } else if (pid_filter_fd_ >= 0) {
        uint32_t key = 0;
        uint64_t val = 1;
        bpf_map_update_elem(pid_filter_fd_, &key, &val, BPF_ANY);
    }

    struct bpf_program *prog;
    bpf_object__for_each_program(prog, obj) {
        struct bpf_link *link = bpf_program__attach(prog);
        if (libbpf_get_error(link)) {
            std::cerr << "IoObserver: Failed to attach program: "
                      << bpf_program__name(prog) << std::endl;
        }
    }

    running_.store(true);
    collection_thread_ = std::thread(&IoObserver::CollectionThread, this);

    return true;
}

void IoObserver::Stop()
{
    if (!running_.load()) return;

    running_.store(false);
    if (collection_thread_.joinable()) {
        collection_thread_.join();
    }

    if (bpf_obj_) {
        bpf_object__close(static_cast<struct bpf_object*>(bpf_obj_));
        bpf_obj_ = nullptr;
    }

    process_io_map_fd_ = -1;
    device_latency_map_fd_ = -1;
    events_fd_ = -1;
    pid_filter_fd_ = -1;
}

bool IoObserver::IsRunning() const
{
    return running_.load();
}

IoMetrics IoObserver::GetMetrics() const
{
    std::lock_guard<std::mutex> lock(metrics_mutex_);
    return current_metrics_;
}

std::vector<DeviceMetrics> IoObserver::GetDeviceMetrics() const
{
    std::lock_guard<std::mutex> lock(metrics_mutex_);
    return device_metrics_;
}

std::unordered_map<uint32_t, IoMetrics> IoObserver::GetPerPidMetrics() const
{
    std::lock_guard<std::mutex> lock(metrics_mutex_);
    std::unordered_map<uint32_t, IoMetrics> result;

    auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    for (const auto& [pid, prev] : prev_pid_stats_) {
        IoMetrics m = {};
        m.timestamp_ms = now_ms;
        double elapsed_s = 1.0;
        if (prev.timestamp_ms > 0) {
            elapsed_s = (now_ms - prev.timestamp_ms) / 1000.0;
            if (elapsed_s <= 0) elapsed_s = 1.0;
        }
        m.read_iops = static_cast<uint64_t>(prev.stats.read_ops / elapsed_s);
        m.write_iops = static_cast<uint64_t>(prev.stats.write_ops / elapsed_s);
        m.read_throughput = static_cast<uint64_t>(prev.stats.read_bytes / elapsed_s);
        m.write_throughput = static_cast<uint64_t>(prev.stats.write_bytes / elapsed_s);
        result[pid] = m;
    }

    return result;
}

void IoObserver::SetSamplingInterval(std::chrono::milliseconds interval)
{
    sampling_interval_ = interval;
}

void IoObserver::SetMetricsCallback(std::function<void(const IoMetrics&)> callback)
{
    metrics_callback_ = callback;
}

void IoObserver::AddTracedPid(uint32_t pid)
{
    if (pid_filter_fd_ >= 0) {
        uint64_t val = 1;
        bpf_map_update_elem(pid_filter_fd_, &pid, &val, BPF_ANY);
    }
}

void IoObserver::RemoveTracedPid(uint32_t pid)
{
    if (pid_filter_fd_ >= 0) {
        bpf_map_delete_elem(pid_filter_fd_, &pid);
    }
}

void IoObserver::CollectionThread()
{
    while (running_.load()) {
        CollectMapData();
        ComputeMetrics();

        {
            std::lock_guard<std::mutex> lock(metrics_mutex_);
            if (metrics_callback_) {
                metrics_callback_(current_metrics_);
            }
        }

        std::this_thread::sleep_for(sampling_interval_);
    }
}

void IoObserver::CollectMapData()
{
    if (process_io_map_fd_ < 0 || device_latency_map_fd_ < 0) return;

    auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    uint32_t key = 0, next_key = 0;
    while (bpf_map_get_next_key(process_io_map_fd_, &key, &next_key) == 0) {
        struct io_stats stats = {};
        if (bpf_map_lookup_elem(process_io_map_fd_, &next_key, &stats) == 0) {
            PrevStats prev = {};
            prev.stats = stats;
            prev.timestamp_ms = now_ms;
            prev_pid_stats_[next_key] = prev;
        }
        key = next_key;
    }

    key = 0;
    while (bpf_map_get_next_key(device_latency_map_fd_, &key, &next_key) == 0) {
        struct latency_hist hist = {};
        if (bpf_map_lookup_elem(device_latency_map_fd_, &next_key, &hist) == 0) {
            prev_device_hists_[next_key] = hist;
        }
        key = next_key;
    }
}

void IoObserver::ComputeMetrics()
{
    std::lock_guard<std::mutex> lock(metrics_mutex_);

    auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    current_metrics_.timestamp_ms = now_ms;

    uint64_t total_read_ops = 0, total_write_ops = 0;
    uint64_t total_read_bytes = 0, total_write_bytes = 0;

    for (auto& [pid, prev] : prev_pid_stats_) {
        total_read_ops += prev.stats.read_ops;
        total_write_ops += prev.stats.write_ops;
        total_read_bytes += prev.stats.read_bytes;
        total_write_bytes += prev.stats.write_bytes;
    }

    current_metrics_.read_iops = total_read_ops;
    current_metrics_.write_iops = total_write_ops;
    current_metrics_.read_throughput = total_read_bytes;
    current_metrics_.write_throughput = total_write_bytes;

    device_metrics_.clear();
    for (auto& [dev, hist] : prev_device_hists_) {
        DeviceMetrics dm = {};
        dm.device_id = dev;
        dm.latency_p50 = PercentileFromHist(hist, 0.50);
        dm.latency_p90 = PercentileFromHist(hist, 0.90);
        dm.latency_p99 = PercentileFromHist(hist, 0.99);

        dm.total_ops = 0;
        for (int i = 0; i < LATENCY_BUCKETS; i++) {
            dm.total_ops += hist.buckets[i];
        }

        device_metrics_.push_back(dm);
    }

    if (!prev_device_hists_.empty()) {
        struct latency_hist combined = {};
        for (auto& [dev, hist] : prev_device_hists_) {
            for (int i = 0; i < LATENCY_BUCKETS; i++) {
                combined.buckets[i] += hist.buckets[i];
            }
        }
        current_metrics_.read_latency_p50 = PercentileFromHist(combined, 0.50);
        current_metrics_.read_latency_p90 = PercentileFromHist(combined, 0.90);
        current_metrics_.read_latency_p99 = PercentileFromHist(combined, 0.99);
        current_metrics_.write_latency_p50 = current_metrics_.read_latency_p50;
        current_metrics_.write_latency_p90 = current_metrics_.read_latency_p90;
        current_metrics_.write_latency_p99 = current_metrics_.read_latency_p99;
    }
}

double IoObserver::PercentileFromHist(const struct latency_hist& hist, double pct) const
{
    static const double bucket_bounds[LATENCY_BUCKETS] = {
        0.5, 1.5, 3.0, 6.0, 12.0, 24.0, 48.0, 96.0,
        192.0, 384.0, 768.0, 1536.0, 3072.0, 6144.0, 12288.0, 24576.0
    };

    uint64_t total = 0;
    for (int i = 0; i < LATENCY_BUCKETS; i++) {
        total += hist.buckets[i];
    }

    if (total == 0) return 0.0;

    uint64_t target = static_cast<uint64_t>(total * pct);
    uint64_t cumulative = 0;

    for (int i = 0; i < LATENCY_BUCKETS; i++) {
        cumulative += hist.buckets[i];
        if (cumulative >= target) {
            return bucket_bounds[i] * 1000.0;
        }
    }

    return bucket_bounds[LATENCY_BUCKETS - 1] * 1000.0;
}

}
