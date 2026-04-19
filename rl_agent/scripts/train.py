import numpy as np
import argparse
import os
import json
from sage_rl import (SageTuner, State, RewardWeights, SafetyChecker,
                     STATE_DIM, ACTION_DIM, ACTION_NAMES)


class SimulatedEngine:
    def __init__(self, seed: int = 42):
        self.rng = np.random.RandomState(seed)
        self.write_buffer_size = 64 * 1024 * 1024
        self.block_cache_size = 256 * 1024 * 1024
        self.compaction_trigger = 8
        self.l0_file_count = 4
        self.memtable_size = 32 * 1024 * 1024
        self.block_cache_hit_ratio = 0.85
        self.step_count = 0
        self.load_pattern = "mixed"

    def step(self, action: dict):
        if "write_buffer_size" in action:
            self.write_buffer_size = int(action["write_buffer_size"])
        if "block_cache_size" in action:
            self.block_cache_size = int(action["block_cache_size"])
        if "compaction_trigger" in action:
            self.compaction_trigger = int(action["compaction_trigger"])

        self.step_count += 1
        self._simulate_load()

    def _simulate_load(self):
        phase = (self.step_count // 200) % 3
        if phase == 0:
            self.load_pattern = "write_heavy"
        elif phase == 1:
            self.load_pattern = "read_heavy"
        else:
            self.load_pattern = "mixed"

    def get_state(self) -> State:
        if self.load_pattern == "write_heavy":
            read_base, write_base = 5000, 50000
        elif self.load_pattern == "read_heavy":
            read_base, write_base = 50000, 5000
        else:
            read_base, write_base = 25000, 25000

        noise = self.rng.normal(0, 0.1, 11)

        cache_factor = min(self.block_cache_size / (256 * 1024 * 1024), 2.0)
        buffer_factor = min(self.write_buffer_size / (64 * 1024 * 1024), 2.0)
        trigger_factor = self.compaction_trigger / 8.0

        read_latency = 500 + 200 * (1 - self.block_cache_hit_ratio) + noise[4] * 100
        write_latency = 1000 + 500 * (1 / buffer_factor) + noise[5] * 200

        if self.l0_file_count > self.compaction_trigger:
            read_latency += (self.l0_file_count - self.compaction_trigger) * 100
            write_latency += (self.l0_file_count - self.compaction_trigger) * 200

        self.l0_file_count = max(1, int(self.compaction_trigger * 0.5 + noise[7] * 3))
        self.memtable_size = int(self.write_buffer_size * (0.3 + 0.4 * abs(noise[8])))
        self.block_cache_hit_ratio = np.clip(0.7 + 0.15 * (cache_factor - 1) + noise[6] * 0.05, 0, 1)

        level_sizes_ratio = 1.0 + noise[9] * 0.5
        compaction_pending = max(0, self.l0_file_count - self.compaction_trigger + noise[10] * 2)

        return State(
            read_iops=read_base * (1 + noise[0] * 0.2),
            write_iops=write_base * (1 + noise[1] * 0.2),
            read_throughput=read_base * 256 * (1 + noise[2] * 0.1),
            write_throughput=write_base * 512 * (1 + noise[3] * 0.1),
            read_latency_p99=max(100, read_latency),
            write_latency_p99=max(200, write_latency),
            block_cache_hit_ratio=self.block_cache_hit_ratio,
            l0_file_count=float(self.l0_file_count),
            memtable_size=float(self.memtable_size),
            level_sizes_ratio=level_sizes_ratio,
            compaction_pending=max(0, compaction_pending)
        )


def train(args):
    weights = RewardWeights(
        alpha=args.alpha, beta=args.beta, gamma=args.gamma,
        w1=args.w1, w2=args.w2, w3=args.w3
    )

    tuner = SageTuner(reward_weights=weights, lr=args.lr, deterministic=False)
    engine = SimulatedEngine(seed=args.seed)

    os.makedirs(args.output_dir, exist_ok=True)

    episode_rewards = []
    best_avg_reward = -float("inf")

    for episode in range(args.episodes):
        engine = SimulatedEngine(seed=args.seed + episode)
        tuner.reset()

        episode_reward = 0
        state = engine.get_state()

        for step in range(args.steps_per_episode):
            params = tuner.observe(state)
            engine.step(params)
            next_state = engine.get_state()

            step_reward = tuner.reward_calc.compute(next_state, state, None)
            episode_reward += step_reward
            state = next_state

        episode_rewards.append(episode_reward)
        avg_reward = np.mean(episode_rewards[-10:])

        if episode % args.log_interval == 0:
            print(f"Episode {episode}/{args.episodes} | "
                  f"Reward: {episode_reward:.2f} | "
                  f"Avg(10): {avg_reward:.2f} | "
                  f"Load: {engine.load_pattern}")

        if avg_reward > best_avg_reward:
            best_avg_reward = avg_reward
            model_path = os.path.join(args.output_dir, "best_model.pt")
            tuner.save_model(model_path)

        if (episode + 1) % args.save_interval == 0:
            model_path = os.path.join(args.output_dir, f"model_ep{episode+1}.pt")
            tuner.save_model(model_path)

    final_path = os.path.join(args.output_dir, "final_model.pt")
    tuner.save_model(final_path)

    history_path = os.path.join(args.output_dir, "training_history.json")
    with open(history_path, "w") as f:
        json.dump({"rewards": episode_rewards, "best_avg_reward": best_avg_reward}, f)

    print(f"\nTraining complete. Best avg reward: {best_avg_reward:.2f}")
    print(f"Models saved to: {args.output_dir}")


def main():
    parser = argparse.ArgumentParser(description="SageDB-Lite RL Tuner Training")
    parser.add_argument("--episodes", type=int, default=100)
    parser.add_argument("--steps-per-episode", type=int, default=500)
    parser.add_argument("--lr", type=float, default=3e-4)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--output-dir", type=str, default="models")
    parser.add_argument("--log-interval", type=int, default=5)
    parser.add_argument("--save-interval", type=int, default=20)
    parser.add_argument("--alpha", type=float, default=0.3)
    parser.add_argument("--beta", type=float, default=0.3)
    parser.add_argument("--gamma", type=float, default=0.4)
    parser.add_argument("--w1", type=float, default=0.6)
    parser.add_argument("--w2", type=float, default=0.3)
    parser.add_argument("--w3", type=float, default=0.1)
    args = parser.parse_args()
    train(args)


if __name__ == "__main__":
    main()
