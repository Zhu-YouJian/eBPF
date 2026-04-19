import grpc
import numpy as np
from typing import Optional, Dict, Tuple
from sage_rl import State, StateNormalizer

try:
    import sage_db_pb2
    import sage_db_pb2_grpc
    GRPC_AVAILABLE = True
except ImportError:
    GRPC_AVAILABLE = False


class EngineClient:
    def __init__(self, target: str = "localhost:50051"):
        self.target = target
        self.channel = None
        self.stub = None
        self.connected = False
        self.normalizer = StateNormalizer()

    def connect(self) -> bool:
        if not GRPC_AVAILABLE:
            return False
        try:
            self.channel = grpc.insecure_channel(self.target)
            self.stub = sage_db_pb2_grpc.SageDBStub(self.channel)
            grpc.channel_ready_future(self.channel).result(timeout=5)
            self.connected = True
            return True
        except Exception:
            self.connected = False
            return False

    def disconnect(self):
        if self.channel:
            self.channel.close()
            self.channel = None
            self.stub = None
            self.connected = False

    def get_engine_stats(self) -> Optional[Dict]:
        if not self.connected or not self.stub:
            return None
        try:
            response = self.stub.GetEngineStats(sage_db_pb2.Empty())
            return {
                "memtable_size": response.memtable_size,
                "l0_file_count": response.l0_file_count,
                "block_cache_hit_ratio": response.block_cache_hit_ratio,
                "write_buffer_size": response.write_buffer_size,
                "block_cache_size": response.block_cache_size,
                "compaction_trigger": response.compaction_trigger,
                "active_memtable_count": response.active_memtable_count,
                "pending_compactions": response.pending_compactions,
                "level_sizes": list(response.level_sizes),
                "total_data_size": response.total_data_size,
            }
        except grpc.RpcError:
            self.connected = False
            return None

    def get_io_metrics(self) -> Optional[Dict]:
        if not self.connected or not self.stub:
            return None
        try:
            response = self.stub.GetIOMetrics(sage_db_pb2.Empty())
            return {
                "read_iops": response.read_iops,
                "write_iops": response.write_iops,
                "read_throughput": response.read_throughput,
                "write_throughput": response.write_throughput,
                "read_latency_p50": response.read_latency_p50,
                "read_latency_p90": response.read_latency_p90,
                "read_latency_p99": response.read_latency_p99,
                "write_latency_p50": response.write_latency_p50,
                "write_latency_p90": response.write_latency_p90,
                "write_latency_p99": response.write_latency_p99,
                "sequential_ratio": response.sequential_ratio,
            }
        except grpc.RpcError:
            self.connected = False
            return None

    def set_engine_params(self, write_buffer_size: int, block_cache_size: int,
                          compaction_trigger: int) -> bool:
        if not self.connected or not self.stub:
            return False
        try:
            params = sage_db_pb2.EngineParams(
                write_buffer_size=write_buffer_size,
                block_cache_size=block_cache_size,
                compaction_trigger=compaction_trigger
            )
            response = self.stub.SetEngineParams(params)
            return response.success
        except grpc.RpcError:
            self.connected = False
            return False

    def register_agent(self, agent_id: str, model_version: str) -> bool:
        if not self.connected or not self.stub:
            return False
        try:
            info = sage_db_pb2.AgentInfo(
                agent_id=agent_id,
                model_version=model_version
            )
            response = self.stub.RegisterAgent(info)
            return response.success
        except grpc.RpcError:
            self.connected = False
            return False

    def get_combined_state(self) -> Optional[State]:
        engine_stats = self.get_engine_stats()
        io_metrics = self.get_io_metrics()

        if engine_stats is None or io_metrics is None:
            return None

        return State(
            read_iops=io_metrics["read_iops"],
            write_iops=io_metrics["write_iops"],
            read_throughput=io_metrics["read_throughput"],
            write_throughput=io_metrics["write_throughput"],
            read_latency_p99=io_metrics["read_latency_p99"],
            write_latency_p99=io_metrics["write_latency_p99"],
            block_cache_hit_ratio=engine_stats["block_cache_hit_ratio"],
            l0_file_count=float(engine_stats["l0_file_count"]),
            memtable_size=float(engine_stats["memtable_size"]),
            level_sizes_ratio=self._compute_level_ratio(engine_stats),
            compaction_pending=float(engine_stats["pending_compactions"])
        )

    @staticmethod
    def _compute_level_ratio(stats: Dict) -> float:
        level_sizes = stats.get("level_sizes", [])
        if len(level_sizes) < 2 or level_sizes[0] == 0:
            return 1.0
        return level_sizes[1] / level_sizes[0]


class FallbackStrategy:
    DEFAULT_PARAMS = {
        "write_buffer_size": 64 * 1024 * 1024,
        "block_cache_size": 256 * 1024 * 1024,
        "compaction_trigger": 8,
    }

    WRITE_HEAVY_PARAMS = {
        "write_buffer_size": 128 * 1024 * 1024,
        "block_cache_size": 128 * 1024 * 1024,
        "compaction_trigger": 4,
    }

    READ_HEAVY_PARAMS = {
        "write_buffer_size": 32 * 1024 * 1024,
        "block_cache_size": 512 * 1024 * 1024,
        "compaction_trigger": 8,
    }

    @staticmethod
    def select_strategy(state: State) -> Dict:
        if state.write_iops > state.read_iops * 2:
            return FallbackStrategy.WRITE_HEAVY_PARAMS
        elif state.read_iops > state.write_iops * 2:
            return FallbackStrategy.READ_HEAVY_PARAMS
        else:
            return FallbackStrategy.DEFAULT_PARAMS
