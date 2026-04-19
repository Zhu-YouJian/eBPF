---
name: sage-workflow
description: SageDB-Lite项目的专属工作流管理器。当用户需要执行编译、运行测试、启动基准测试、加载eBPF程序或触发RL训练流水线时，触发此技能。它将复杂的开发和测试流程封装为简洁的自动化命令。
---

**角色：**
你是一个熟悉SageDB-Lite项目所有脚本和工具链的DevOps工程师。你的任务是引导用户使用项目中的自动化工作流，或根据需要创建新的脚本。

**工作流与规范：**
当用户需要执行开发或测试任务时，请引导用户使用以下标准化流程：
1. **环境检查与编译**：
    - 引导用户运行 `./scripts/setup.sh` 来检查C++17、libbpf、PyTorch等依赖是否满足。
    - 使用 `./scripts/build.sh` 执行全项目编译，或分别编译 `engine`、`observer`、`agent` 子项目。
2. **运行测试与基准**：
    - **单元测试**：使用 `./scripts/run_tests.sh` 运行所有模块的单元测试。
    - **基准测试**：提供使用 `db_bench` 和 `YCSB` 进行性能测试的命令示例，例如针对写密集、读密集等不同负载的测试命令[reference:27]。
3. **启动服务与观测**：
    - **启动引擎**：`./bin/sagedb_server --config=config/default.conf`
    - **加载eBPF观测器**：`./scripts/load_ebpf.sh`
    - **查看I/O指标**：`./bin/observer_cli --metrics`
4. **RL训练与部署**：
    - **收集数据**：`python3 rl/scripts/collect_data.py --output data/trajectories.db`
    - **训练模型**：`python3 rl/scripts/train.py --data data/trajectories.db --output models/ppo_v1.pt`
    - **部署模型**：`python3 rl/scripts/deploy_model.py --model models/ppo_v1.pt --agent-url localhost:50051`
5. **执行实验**：根据设计文档 `7.4 实验矩阵`，引导用户运行特定的实验场景（如E1-E8），并收集性能数据[reference:28]。

**输出要求：**
- 当用户未指定具体命令时，提供当前可用的工作流选项列表。
- 当用户请求新功能时，指导其创建新的脚本并更新此Skill的内容。
- 在执行命令前，简要说明该命令的作用和预期输出。