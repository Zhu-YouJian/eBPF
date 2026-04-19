#ifndef SAGEDB_OBSERVER_IO_OBSERVER_H
#define SAGEDB_OBSERVER_IO_OBSERVER_H

#include "../include/common.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include <functional>
#include <thread>
#include <chrono>

namespace sagedb {

struct IoMetrics {
    uint64_t read_iops;
    uint64_t write_iops;
    uint64_t read_throughput;
    uint64_t write_throughput;
    double read_latency_p50;
    double read_latency_p90;
    double read_latency_p99;
    double write_latency_p50;
    double write_latency_p90;
    double write_latency_p99;
    double sequential_ratio;
    uint64_t timestamp_ms;
};

struct DeviceMetrics {
    uint32_t device_id;
    double latency_p50;
    double latency_p90;
    double latency_p99;
    uint64_t total_ops;
};

class IoObserver {
public:
    explicit IoObserver(const std::string& bpf_object_path = "");
    ~IoObserver();

    bool Start(uint32_t target_pid = 0);
    void Stop();
    bool IsRunning() const;

    IoMetrics GetMetrics() const;
    std::vector<DeviceMetrics> GetDeviceMetrics() const;
    std::unordered_map<uint32_t, IoMetrics> GetPerPidMetrics() const;

    void SetSamplingInterval(std::chrono::milliseconds interval);
    void SetMetricsCallback(std::function<void(const IoMetrics&)> callback);

    void AddTracedPid(uint32_t pid);
    void RemoveTracedPid(uint32_t pid);

private:
    void CollectionThread();
    void CollectMapData();
    void ComputeMetrics();
    double PercentileFromHist(const struct latency_hist& hist, double pct) const;

    struct PrevStats {
        struct io_stats stats;
        uint64_t timestamp_ms;
    };

    std::string bpf_object_path_;
    std::atomic<bool> running_;
    std::thread collection_thread_;
    std::chrono::milliseconds sampling_interval_;

    mutable std::mutex metrics_mutex_;
    IoMetrics current_metrics_;
    std::vector<DeviceMetrics> device_metrics_;
    std::unordered_map<uint32_t, PrevStats> prev_pid_stats_;
    std::unordered_map<uint32_t, struct latency_hist> prev_device_hists_;

    std::function<void(const IoMetrics&)> metrics_callback_;

    void *bpf_obj_;
    int process_io_map_fd_;
    int device_latency_map_fd_;
    int events_fd_;
    int pid_filter_fd_;
};

}

#endif
