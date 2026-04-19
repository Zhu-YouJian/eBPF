#include "grpc_server.h"
#include "kv_engine.h"
#include <iostream>
#include <chrono>

#ifdef SAGEDB_GRPC_ENABLED
#include <grpcpp/grpcpp.h>
#include "sage_db.grpc.pb.h"
#endif

namespace sagedb {

struct GrpcServer::Impl {
    std::unique_ptr<grpc::Server> server;
};

GrpcServer::GrpcServer(KVEngine* engine, const GrpcServerConfig& config)
    : engine_(engine), config_(config), running_(false)
{
}

GrpcServer::~GrpcServer()
{
    Stop();
}

bool GrpcServer::Start()
{
    if (running_.load()) return true;
    running_.store(true);
    server_thread_ = std::thread(&GrpcServer::ServerThread, this);
    return true;
}

void GrpcServer::Stop()
{
    if (!running_.load()) return;
    running_.store(false);
#ifdef SAGEDB_GRPC_ENABLED
    if (impl_ && impl_->server) {
        impl_->server->Shutdown();
    }
#endif
    if (server_thread_.joinable()) {
        server_thread_.join();
    }
}

bool GrpcServer::IsRunning() const
{
    return running_.load();
}

void GrpcServer::SetIOMetricsProvider(std::function<void(uint64_t&, uint64_t&, uint64_t&, uint64_t&,
                                                          double&, double&, double&,
                                                          double&, double&, double&,
                                                          double&)> provider)
{
    io_metrics_provider_ = provider;
}

void GrpcServer::ServerThread()
{
#ifdef SAGEDB_GRPC_ENABLED
    std::string addr = config_.host + ":" + std::to_string(config_.port);

    grpc::ServerBuilder builder;
    builder.AddListeningPort(addr, grpc::InsecureServerCredentials());

    auto service = std::make_unique<SageDB::AsyncService>();

    builder.RegisterService(service.get());

    auto cq = builder.AddCompletionQueue();
    impl_ = std::make_unique<Impl>();
    impl_->server = builder.BuildAndStart();

    std::cout << "gRPC Server listening on " << addr << std::endl;
    impl_->server->Wait();
#else
    std::cout << "gRPC not enabled, server thread idle" << std::endl;
    while (running_.load()) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
#endif
}

GrpcClient::GrpcClient(const std::string& target)
    : target_(target)
{
}

bool GrpcClient::GetEngineStats(uint64_t& memtable_size, uint32_t& l0_file_count,
                                 double& cache_hit_ratio, uint64_t& write_buffer_size,
                                 uint32_t& compaction_trigger)
{
#ifdef SAGEDB_GRPC_ENABLED
    auto channel = grpc::CreateChannel(target_, grpc::InsecureChannelCredentials());
    auto stub = SageDB::NewStub(channel);

    grpc::ClientContext context;
    Empty request;
    EngineStats response;

    auto status = stub->GetEngineStats(&context, request, &response);
    if (status.ok()) {
        memtable_size = response.memtable_size();
        l0_file_count = response.l0_file_count();
        cache_hit_ratio = response.block_cache_hit_ratio();
        write_buffer_size = response.write_buffer_size();
        compaction_trigger = response.compaction_trigger();
        connected_ = true;
        return true;
    }
    connected_ = false;
#endif
    return false;
}

bool GrpcClient::SetEngineParams(uint64_t write_buffer_size, uint64_t block_cache_size,
                                   uint32_t compaction_trigger)
{
#ifdef SAGEDB_GRPC_ENABLED
    auto channel = grpc::CreateChannel(target_, grpc::InsecureChannelCredentials());
    auto stub = SageDB::NewStub(channel);

    grpc::ClientContext context;
    EngineParams request;
    request.set_write_buffer_size(write_buffer_size);
    request.set_block_cache_size(block_cache_size);
    request.set_compaction_trigger(compaction_trigger);

    StatusResponse response;
    auto status = stub->SetEngineParams(&context, request, &response);
    if (status.ok()) {
        connected_ = true;
        return response.success();
    }
    connected_ = false;
#endif
    return false;
}

bool GrpcClient::GetIOMetrics(uint64_t& read_iops, uint64_t& write_iops,
                                double& read_latency_p99, double& write_latency_p99)
{
#ifdef SAGEDB_GRPC_ENABLED
    auto channel = grpc::CreateChannel(target_, grpc::InsecureChannelCredentials());
    auto stub = SageDB::NewStub(channel);

    grpc::ClientContext context;
    Empty request;
    IOMetrics response;

    auto status = stub->GetIOMetrics(&context, request, &response);
    if (status.ok()) {
        read_iops = response.read_iops();
        write_iops = response.write_iops();
        read_latency_p99 = response.read_latency_p99();
        write_latency_p99 = response.write_latency_p99();
        connected_ = true;
        return true;
    }
    connected_ = false;
#endif
    return false;
}

bool GrpcClient::RegisterAgent(const std::string& agent_id, const std::string& model_version)
{
#ifdef SAGEDB_GRPC_ENABLED
    auto channel = grpc::CreateChannel(target_, grpc::InsecureChannelCredentials());
    auto stub = SageDB::NewStub(channel);

    grpc::ClientContext context;
    AgentInfo request;
    request.set_agent_id(agent_id);
    request.set_model_version(model_version);

    StatusResponse response;
    auto status = stub->RegisterAgent(&context, request, &response);
    if (status.ok()) {
        connected_ = true;
        return response.success();
    }
    connected_ = false;
#endif
    return false;
}

}
