import unittest
import numpy as np
import torch
from sage_rl import (State, StateNormalizer, RewardCalculator, RewardWeights,
                     Transition, Trajectory, PPOAgent, ActorCritic,
                     SageTuner, SafetyChecker,
                     STATE_DIM, ACTION_DIM, ACTION_NAMES, ACTION_EFFECTS)


class TestState(unittest.TestCase):
    def test_to_vector(self):
        s = State(read_iops=1000, write_iops=2000, read_latency_p99=500)
        v = s.to_vector()
        self.assertEqual(len(v), STATE_DIM)
        self.assertAlmostEqual(v[0], 1000)
        self.assertAlmostEqual(v[1], 2000)
        self.assertAlmostEqual(v[4], 500)

    def test_from_vector(self):
        v = np.zeros(STATE_DIM, dtype=np.float32)
        v[0] = 100
        s = State.from_vector(v)
        self.assertAlmostEqual(s.read_iops, 100)


class TestStateNormalizer(unittest.TestCase):
    def test_normalize_shape(self):
        s = State(read_iops=50000, write_iops=30000)
        norm = StateNormalizer()
        v = norm.normalize(s)
        self.assertEqual(v.shape, (STATE_DIM,))

    def test_normalize_range(self):
        s = State(read_iops=50000, write_iops=30000,
                  read_latency_p99=5000, write_latency_p99=8000,
                  block_cache_hit_ratio=0.85)
        norm = StateNormalizer()
        v = norm.normalize(s)
        for i in range(STATE_DIM):
            self.assertGreaterEqual(v[i], 0.0)
            self.assertLessEqual(v[i], 1.0)

    def test_log_normalize(self):
        s = State(read_latency_p99=100000)
        norm = StateNormalizer()
        v = norm.normalize(s)
        self.assertGreater(v[4], 0.0)
        self.assertLessEqual(v[4], 1.0)


class TestRewardCalculator(unittest.TestCase):
    def test_basic_reward(self):
        calc = RewardCalculator()
        s = State(read_latency_p99=500, write_latency_p99=800,
                  read_throughput=10*1024*1024, write_throughput=20*1024*1024)
        r = calc.compute(s)
        self.assertIsInstance(r, float)

    def test_lower_latency_higher_reward(self):
        calc = RewardCalculator()
        s_good = State(read_latency_p99=100, write_latency_p99=200)
        s_bad = State(read_latency_p99=10000, write_latency_p99=20000)
        r_good = calc.compute(s_good)
        r_bad = calc.compute(s_bad)
        self.assertGreater(r_good, r_bad)

    def test_instability_penalty(self):
        calc = RewardCalculator()
        prev = State(read_latency_p99=500, write_latency_p99=800)
        curr = State(read_latency_p99=5000, write_latency_p99=8000)
        r_stable = calc.compute(curr, prev, action=0)
        r_no_prev = calc.compute(curr)
        self.assertLess(r_stable, r_no_prev)


class TestTrajectory(unittest.TestCase):
    def test_add_and_access(self):
        traj = Trajectory()
        t = Transition(
            state=np.zeros(STATE_DIM),
            action=0, reward=1.0,
            next_state=np.zeros(STATE_DIM),
            log_prob=-1.0, value=0.5, done=False
        )
        traj.add(t)
        self.assertEqual(len(traj), 1)
        self.assertEqual(traj.actions()[0], 0)
        self.assertAlmostEqual(traj.rewards()[0], 1.0)


class TestActorCritic(unittest.TestCase):
    def test_output_shapes(self):
        model = ActorCritic()
        state = torch.randn(1, STATE_DIM)
        probs, value = model(state)
        self.assertEqual(probs.shape, (1, ACTION_DIM))
        self.assertEqual(value.shape, (1, 1))

    def test_probs_sum_to_one(self):
        model = ActorCritic()
        state = torch.randn(1, STATE_DIM)
        probs, _ = model(state)
        self.assertAlmostEqual(probs.sum().item(), 1.0, places=5)

    def test_get_action(self):
        model = ActorCritic()
        state = np.zeros(STATE_DIM, dtype=np.float32)
        action, log_prob, value = model.get_action(state)
        self.assertGreaterEqual(action, 0)
        self.assertLess(action, ACTION_DIM)


class TestPPOAgent(unittest.TestCase):
    def test_select_action(self):
        agent = PPOAgent()
        state = np.zeros(STATE_DIM, dtype=np.float32)
        action, log_prob, value = agent.select_action(state)
        self.assertGreaterEqual(action, 0)
        self.assertLess(action, ACTION_DIM)

    def test_compute_gae(self):
        agent = PPOAgent()
        rewards = np.array([1.0, 1.0, 1.0, 1.0, 1.0])
        values = np.array([0.5, 0.6, 0.7, 0.8, 0.9])
        dones = np.array([0, 0, 0, 0, 0])
        advantages, returns = agent.compute_gae(rewards, values, dones, 1.0)
        self.assertEqual(len(advantages), 5)
        self.assertEqual(len(returns), 5)

    def test_update(self):
        agent = PPOAgent()
        n = 64
        states = np.random.randn(n, STATE_DIM).astype(np.float32)
        actions = np.random.randint(0, ACTION_DIM, n)
        old_log_probs = np.random.randn(n).astype(np.float32)
        advantages = np.random.randn(n).astype(np.float32)
        returns = np.random.randn(n).astype(np.float32)

        metrics = agent.update(states, actions, old_log_probs, advantages, returns)
        self.assertIn("policy_loss", metrics)
        self.assertIn("value_loss", metrics)
        self.assertIn("entropy", metrics)


class TestSafetyChecker(unittest.TestCase):
    def test_no_change_action(self):
        checker = SafetyChecker()
        params = checker.check_and_smooth(7)
        self.assertEqual(params["write_buffer_size"], 64 * 1024 * 1024)

    def test_write_optimized(self):
        checker = SafetyChecker()
        params = checker.check_and_smooth(0)
        self.assertGreater(params["write_buffer_size"], 64 * 1024 * 1024)

    def test_boundary_check(self):
        checker = SafetyChecker()
        for _ in range(50):
            action = np.random.randint(0, ACTION_DIM)
            params = checker.check_and_smooth(action)
            self.assertGreaterEqual(params["write_buffer_size"], 4 * 1024 * 1024)
            self.assertLessEqual(params["write_buffer_size"], 256 * 1024 * 1024)


class TestSageTuner(unittest.TestCase):
    def test_observe_returns_params(self):
        tuner = SageTuner()
        state = State(read_iops=10000, write_iops=20000)
        params = tuner.observe(state)
        self.assertIn("write_buffer_size", params)
        self.assertIn("block_cache_size", params)
        self.assertIn("compaction_trigger", params)

    def test_deterministic_mode(self):
        tuner = SageTuner(deterministic=True)
        state = State(read_iops=10000, write_iops=20000)
        tuner.observe(state)
        params = tuner.observe(state)
        self.assertIn("write_buffer_size", params)


class TestActionEffects(unittest.TestCase):
    def test_all_actions_have_effects(self):
        for action_id in range(ACTION_DIM):
            self.assertIn(action_id, ACTION_EFFECTS)

    def test_action_names_match(self):
        self.assertEqual(len(ACTION_NAMES), ACTION_DIM)


if __name__ == "__main__":
    unittest.main()
