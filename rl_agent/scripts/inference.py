import argparse
import time
import numpy as np
from sage_rl import SageTuner, State, SafetyChecker


def run_inference(args):
    tuner = SageTuner(deterministic=True)
    tuner.load_model(args.model_path)
    tuner.safety.reset()

    print(f"Loaded model from: {args.model_path}")
    print(f"Running inference with interval: {args.interval}s")
    print(f"Action history will be logged to: {args.log_file}")
    print("-" * 60)

    step = 0
    try:
        while True:
            state = _get_state_from_engine(args.engine_addr)
            if state is None:
                print("Warning: Failed to get state from engine, using defaults")
                state = State()

            params = tuner.observe(state)

            action_name = "unknown"
            if tuner.prev_state is not None:
                from sage_rl import ACTION_NAMES
                norm_state = tuner.normalizer.normalize(state)
                action, _, _ = tuner.agent.select_action(norm_state, deterministic=True)
                action_name = ACTION_NAMES[action] if action < len(ACTION_NAMES) else "unknown"

            log_line = (f"[Step {step}] Action: {action_name} | "
                       f"Params: buf={params['write_buffer_size']/(1024*1024):.0f}MB, "
                       f"cache={params['block_cache_size']/(1024*1024):.0f}MB, "
                       f"trigger={params['compaction_trigger']}")

            print(log_line)

            if args.log_file:
                with open(args.log_file, "a") as f:
                    f.write(log_line + "\n")

            _apply_params_to_engine(args.engine_addr, params)

            step += 1
            time.sleep(args.interval)

    except KeyboardInterrupt:
        print("\nInference stopped by user")


def _get_state_from_engine(addr: str):
    return State(
        read_iops=10000, write_iops=20000,
        read_throughput=10*1024*1024, write_throughput=20*1024*1024,
        read_latency_p99=500, write_latency_p99=800,
        block_cache_hit_ratio=0.85,
        l0_file_count=5, memtable_size=32*1024*1024,
        level_sizes_ratio=1.5, compaction_pending=1
    )


def _apply_params_to_engine(addr: str, params: dict):
    pass


def main():
    parser = argparse.ArgumentParser(description="SageDB-Lite RL Tuner Inference")
    parser.add_argument("--model-path", type=str, required=True,
                       help="Path to trained model (.pt file)")
    parser.add_argument("--engine-addr", type=str, default="localhost:50051",
                       help="gRPC address of the storage engine")
    parser.add_argument("--interval", type=float, default=5.0,
                       help="Inference interval in seconds")
    parser.add_argument("--log-file", type=str, default="",
                       help="Log file for action history")
    args = parser.parse_args()
    run_inference(args)


if __name__ == "__main__":
    main()
