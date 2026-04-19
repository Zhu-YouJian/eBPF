#pragma once

#include <string>
#include <memory>
#include <mutex>
#include <functional>
#include <thread>
#include <atomic>

namespace sagedb {

class KVEngine;

struct GrpcServerConfig {
    std::string host = "0.0.0.0";
    int port = 50051;
    int num_threads = 4;
};

class GrpcServer {
public:
    explicit GrpcServer(KVEngine* engine, const GrpcServerConfig& config = {});
    ~GrpcServer();

    bool Start();
    void Stop();
    bool IsRunning() const;

    void SetIOMetricsProvider(std::function<void(uint64_t&, uint64_t&, uint64_t&, uint64_t&,
                                                 double&, double&, double&,
                                                 double&, double&, double&,
                                                 double&)> provider);

private:
    void ServerThread();

    KVEngine* engine_;
    GrpcServerConfig config_;
    std::atomic<bool> running_;
    std::thread server_thread_;
    std::function<void(uint64_t&, uint64_t&, uint64_t&, uint64_t&,
                       double&, double&, double&,
                       double&, double&, double&,
                       double&)> io_metrics_provider_;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class GrpcClient {
public:
    explicit GrpcClient(const std::string& target = "localhost:50051");
    ~GrpcClient() = default;

    bool GetEngineStats(uint64_t& memtable_size, uint32_t& l0_file_count,
                        double& cache_hit_ratio, uint64_t& write_buffer_size,
                        uint32_t& compaction_trigger);

    bool SetEngineParams(uint64_t write_buffer_size, uint64_t block_cache_size,
                         uint32_t compaction_trigger);

    bool GetIOMetrics(uint64_t& read_iops, uint64_t& write_iops,
                      double& read_latency_p99, double& write_latency_p99);

    bool RegisterAgent(const std::string& agent_id, const std::string& model_version);

    bool IsConnected() const { return connected_; }

private:
    std::string target_;
    bool connected_ = false;
};

}
