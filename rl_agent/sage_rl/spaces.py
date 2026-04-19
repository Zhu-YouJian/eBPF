import numpy as np
from typing import Dict, List, Tuple, Optional
from dataclasses import dataclass, field


STATE_DIM = 11
ACTION_DIM = 8

STATE_NAMES = [
    "read_iops", "write_iops",
    "read_throughput", "write_throughput",
    "read_latency_p99", "write_latency_p99",
    "block_cache_hit_ratio",
    "l0_file_count", "memtable_size",
    "level_sizes_ratio",
    "compaction_pending"
]

ACTION_NAMES = [
    "write_optimized",
    "read_optimized",
    "balanced",
    "compaction_aggressive",
    "compaction_lazy",
    "cache_enlarge",
    "cache_shrink",
    "no_change"
]

ACTION_EFFECTS = {
    0: {"write_buffer_size": 1.25, "compaction_trigger": 0.8},
    1: {"write_buffer_size": 0.8, "block_cache_size": 1.5},
    2: {"write_buffer_size": 1.0, "block_cache_size": 1.0},
    3: {"compaction_trigger": 0.5, "max_compaction_level": 1},
    4: {"compaction_trigger": 2.0},
    5: {"block_cache_size": 1.5},
    6: {"block_cache_size": 0.5},
    7: {}
}


@dataclass
class State:
    read_iops: float = 0.0
    write_iops: float = 0.0
    read_throughput: float = 0.0
    write_throughput: float = 0.0
    read_latency_p99: float = 0.0
    write_latency_p99: float = 0.0
    block_cache_hit_ratio: float = 0.0
    l0_file_count: float = 0.0
    memtable_size: float = 0.0
    level_sizes_ratio: float = 0.0
    compaction_pending: float = 0.0

    def to_vector(self) -> np.ndarray:
        return np.array([
            self.read_iops, self.write_iops,
            self.read_throughput, self.write_throughput,
            self.read_latency_p99, self.write_latency_p99,
            self.block_cache_hit_ratio,
            self.l0_file_count, self.memtable_size,
            self.level_sizes_ratio,
            self.compaction_pending
        ], dtype=np.float32)

    @staticmethod
    def from_vector(v: np.ndarray) -> "State":
        return State(
            read_iops=float(v[0]),
            write_iops=float(v[1]),
            read_throughput=float(v[2]),
            write_throughput=float(v[3]),
            read_latency_p99=float(v[4]),
            write_latency_p99=float(v[5]),
            block_cache_hit_ratio=float(v[6]),
            l0_file_count=float(v[7]),
            memtable_size=float(v[8]),
            level_sizes_ratio=float(v[9]),
            compaction_pending=float(v[10])
        )


class StateNormalizer:
    def __init__(self):
        self.read_iops_range = (0, 100000)
        self.write_iops_range = (0, 100000)
        self.throughput_range = (0, 500 * 1024 * 1024)
        self.latency_range = (0, 100000)
        self.l0_range = (0, 50)
        self.memtable_range = (0, 256 * 1024 * 1024)
        self.level_ratio_range = (0, 10)
        self.compaction_range = (0, 10)

    def normalize(self, state: State) -> np.ndarray:
        v = state.to_vector()

        v[0] = self._minmax(v[0], *self.read_iops_range)
        v[1] = self._minmax(v[1], *self.write_iops_range)
        v[2] = self._minmax(v[2], *self.throughput_range)
        v[3] = self._minmax(v[3], *self.throughput_range)
        v[4] = self._log_normalize(v[4])
        v[5] = self._log_normalize(v[5])
        v[6] = np.clip(v[6], 0, 1)
        v[7] = self._minmax(v[7], *self.l0_range)
        v[8] = self._minmax(v[8], *self.memtable_range)
        v[9] = self._minmax(v[9], *self.level_ratio_range)
        v[10] = self._minmax(v[10], *self.compaction_range)

        return v.astype(np.float32)

    @staticmethod
    def _minmax(val: float, vmin: float, vmax: float) -> float:
        if vmax <= vmin:
            return 0.0
        return np.clip((val - vmin) / (vmax - vmin), 0, 1)

    @staticmethod
    def _log_normalize(val: float) -> float:
        if val <= 0:
            return 0.0
        return np.clip(np.log1p(val) / np.log1p(100000), 0, 1)


@dataclass
class RewardWeights:
    alpha: float = 0.3
    beta: float = 0.3
    gamma: float = 0.4
    delta: float = 0.5
    epsilon: float = 0.5
    zeta: float = 0.1
    eta: float = 0.2
    w1: float = 0.6
    w2: float = 0.3
    w3: float = 0.1


class RewardCalculator:
    def __init__(self, weights: Optional[RewardWeights] = None):
        self.weights = weights or RewardWeights()
        self.max_throughput = 500 * 1024 * 1024

    def compute(self, state: State, prev_state: Optional[State] = None,
                action: Optional[int] = None) -> float:
        w = self.weights

        r_perf = (w.alpha * (1.0 / (1.0 + state.read_latency_p99 / 1000.0)) +
                  w.beta * (1.0 / (1.0 + state.write_latency_p99 / 1000.0)) +
                  w.gamma * (state.read_throughput + state.write_throughput) / self.max_throughput)

        mem_usage = state.memtable_size / (256 * 1024 * 1024)
        cpu_usage = 0.5
        r_resource = w.delta * (1.0 - mem_usage) + w.epsilon * (1.0 - cpu_usage)

        r_instability = 0.0
        if prev_state is not None:
            param_delta = 0.0
            if action is not None and action in ACTION_EFFECTS:
                for factor in ACTION_EFFECTS[action].values():
                    param_delta += abs(factor - 1.0)

            latency_delta = (abs(state.read_latency_p99 - prev_state.read_latency_p99) +
                             abs(state.write_latency_p99 - prev_state.write_latency_p99)) / 1000.0

            r_instability = w.zeta * param_delta + w.eta * latency_delta

        return w.w1 * r_perf + w.w2 * r_resource - w.w3 * r_instability


@dataclass
class Transition:
    state: np.ndarray
    action: int
    reward: float
    next_state: np.ndarray
    log_prob: float
    value: float
    done: bool


@dataclass
class Trajectory:
    transitions: List[Transition] = field(default_factory=list)

    def add(self, transition: Transition):
        self.transitions.append(transition)

    def __len__(self):
        return len(self.transitions)

    def states(self) -> np.ndarray:
        return np.array([t.state for t in self.transitions])

    def actions(self) -> np.ndarray:
        return np.array([t.action for t in self.transitions])

    def rewards(self) -> np.ndarray:
        return np.array([t.reward for t in self.transitions])

    def log_probs(self) -> np.ndarray:
        return np.array([t.log_prob for t in self.transitions])

    def values(self) -> np.ndarray:
        return np.array([t.value for t in self.transitions])

    def dones(self) -> np.ndarray:
        return np.array([t.done for t in self.transitions])
