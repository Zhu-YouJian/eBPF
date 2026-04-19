import numpy as np
import torch
from typing import List, Optional, Dict
from .spaces import (State, StateNormalizer, RewardCalculator, RewardWeights,
                     Transition, Trajectory, ACTION_EFFECTS)
from .ppo import PPOAgent


class SafetyChecker:
    def __init__(self, max_step_change: float = 0.5):
        self.max_step_change = max_step_change
        self.param_bounds = {
            "write_buffer_size": (4 * 1024 * 1024, 256 * 1024 * 1024),
            "block_cache_size": (16 * 1024 * 1024, 1024 * 1024 * 1024),
            "compaction_trigger": (2, 50),
        }
        self.current_params: Dict[str, float] = {
            "write_buffer_size": 64 * 1024 * 1024,
            "block_cache_size": 256 * 1024 * 1024,
            "compaction_trigger": 8,
        }

    def check_and_smooth(self, action: int) -> Dict[str, float]:
        effects = ACTION_EFFECTS.get(action, {})
        new_params = {}

        for param, current_val in self.current_params.items():
            if param in effects:
                factor = effects[param]
                proposed = current_val * factor

                max_change = current_val * self.max_step_change
                proposed = np.clip(proposed,
                                   current_val - max_change,
                                   current_val + max_change)

                if param in self.param_bounds:
                    vmin, vmax = self.param_bounds[param]
                    proposed = np.clip(proposed, vmin, vmax)

                new_params[param] = float(proposed)
            else:
                new_params[param] = float(current_val)

        self.current_params = new_params
        return new_params

    def reset(self, params: Optional[Dict[str, float]] = None):
        if params:
            self.current_params = params
        else:
            self.current_params = {
                "write_buffer_size": 64 * 1024 * 1024,
                "block_cache_size": 256 * 1024 * 1024,
                "compaction_trigger": 8,
            }


class SageTuner:
    def __init__(self, reward_weights: Optional[RewardWeights] = None,
                 lr: float = 3e-4, deterministic: bool = False):
        self.normalizer = StateNormalizer()
        self.reward_calc = RewardCalculator(reward_weights)
        self.agent = PPOAgent(lr=lr)
        self.safety = SafetyChecker()
        self.deterministic = deterministic

        self.prev_state: Optional[State] = None
        self.current_trajectory = Trajectory()
        self.all_trajectories: List[Trajectory] = []

        self._step_count = 0
        self._collect_steps = 2048

    def observe(self, state: State) -> Dict[str, float]:
        norm_state = self.normalizer.normalize(state)
        action, log_prob, value = self.agent.select_action(
            norm_state, deterministic=self.deterministic)

        reward = self.reward_calc.compute(state, self.prev_state, action)

        if self.prev_state is not None:
            prev_norm = self.normalizer.normalize(self.prev_state)
            transition = Transition(
                state=prev_norm,
                action=action,
                reward=reward,
                next_state=norm_state,
                log_prob=log_prob,
                value=value,
                done=False
            )
            self.current_trajectory.add(transition)
            self._step_count += 1

        self.prev_state = state

        safe_params = self.safety.check_and_smooth(action)

        if self._step_count >= self._collect_steps:
            self._finish_trajectory()
            self._train()
            self._step_count = 0

        return safe_params

    def _finish_trajectory(self):
        if len(self.current_trajectory) > 0:
            self.all_trajectories.append(self.current_trajectory)
            self.current_trajectory = Trajectory()

    def _train(self):
        if not self.all_trajectories:
            return

        all_states = []
        all_actions = []
        all_old_log_probs = []
        all_advantages = []
        all_returns = []

        for traj in self.all_trajectories:
            if len(traj) == 0:
                continue

            states = traj.states()
            actions = traj.actions()
            rewards = traj.rewards()
            log_probs = traj.log_probs()
            values = traj.values()
            dones = traj.dones()

            with torch.no_grad():
                _, next_value = self.agent.network(
                    torch.FloatTensor(states[-1:]).to(self.agent.device))
                next_value = next_value.item()

            advantages, returns = self.agent.compute_gae(
                rewards, values, dones, next_value)

            all_states.append(states)
            all_actions.append(actions)
            all_old_log_probs.append(log_probs)
            all_advantages.append(advantages)
            all_returns.append(returns)

        if not all_states:
            return

        metrics = self.agent.update(
            np.concatenate(all_states),
            np.concatenate(all_actions),
            np.concatenate(all_old_log_probs),
            np.concatenate(all_advantages),
            np.concatenate(all_returns)
        )

        self.all_trajectories.clear()
        return metrics

    def save_model(self, path: str):
        self.agent.save(path)

    def load_model(self, path: str):
        self.agent.load(path)

    def set_deterministic(self, deterministic: bool):
        self.deterministic = deterministic

    def reset(self):
        self.prev_state = None
        self.current_trajectory = Trajectory()
        self.all_trajectories.clear()
        self._step_count = 0
        self.safety.reset()
