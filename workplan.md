# Workplan — 基于当前代码的实施清单

> 当前版本：**iita-0.9b**（2026-04-16）

## 1. 当前目标

- [x] 用 `C++17` 搭建 IITA 主程序与可执行工具链。
- [x] 实现 TNTP 数据加载、OD 整数化、最短路、候选路径生成、Logit/PSL 概率计算。
- [x] 实现”期望加载迭代 + 最终整数装载”的整数交通分配主流程。
- [x] 输出分配结果并与 `UE.csv` / `SUE.csv` 做基础误差评估。
- [x] 四个基准数据集（Anaheim / Chicago-Sketch / Philadelphia / chicago-regional）全部可运行并产出 report。
- [x] 把当前实现补齐为”可稳定复现、测试更完整、文档更一致”的版本。

## 2. 项目骨架状态

- [x] `CMakeLists.txt`
- [x] `include/iita/`
- [x] `src/`
- [x] `apps/run_chicago_sketch.cpp`
- [x] `apps/integerize_only.cpp`
- [x] `apps/eval_only.cpp`
- [x] `tests/`
- [x] 输出目录约定已统一，全部使用 `output/`。

## 3. 模块实现状态

- [x] `network.hpp / network.cpp`
  已实现 `Link`、`Network`、邻接表、边查找、BPR 更新、流量清零、TSTT 统计。
- [x] `tntp.hpp / tntp.cpp`
  已实现 `*_net.tntp` 与 `*_trips.tntp` 解析。
- [x] TNTP header / 数据一致性校验
  已实现 `validate_network`：检查 link 节点 ID 范围、capacity > 0、fftt > 0，加载后自动运行并将异常打印到 stderr。
- [x] `csv.hpp / csv.cpp`
  已实现 CSV 读取，供 `UE.csv` / `SUE.csv` 和结果评估使用。
- [x] `demand.hpp / demand.cpp`
  已实现 `S1`、`S2`、`S3`、`S2B` 以及统计输出。
- [x] `shortest_path.hpp / shortest_path.cpp`
  已实现单源 Dijkstra，并支持 centroid through-node 约束。
- [x] `ktrees.hpp / ktrees.cpp`
  已实现最多 `19` 棵扰动最短路树、路径去重、重叠过滤、按目标数量裁剪路径集。
- [x] `logit.hpp / logit.cpp`
  已实现 Logit、PSL 和 `adaptive_theta`。
- [x] `rng.hpp / rng.cpp`
  已实现 Gumbel、分类抽样和 multinomial 抽样。
- [x] `ita.hpp / ita.cpp`
  已实现整数分配主循环、收敛判据、最终整数装载、路径审计记录。
- [x] `evaluation.hpp / evaluation.cpp`
  已实现误差统计以及 `flows.csv`、`relaxed_flows.csv`、`metrics.json`、`report.md`、`path_records.csv` 输出。

## 4. 已完成能力

- [x] 读取数据集目录并自动推断 TNTP 文件前缀。
- [x] 保留 zone / node 编号体系，按原编号构建邻接表。
- [x] 对 OD 矩阵执行整数化并输出总量、最大误差、平均误差、非零保留率。
- [x] 为非零 OD 构造候选路径集，路径数随需求规模自适应变化，且满足 `k <= 19`。
- [x] 对候选路径计算成本、重叠度、效用和选择概率。
- [x] 在主迭代中按共享扰动成本构造多棵 SPT，并进行期望加载平滑。
- [x] 在最终装载阶段进行整数 multinomial 抽样，保证最终链路流量为整数。
- [x] 输出与 `SUE.csv` / `UE.csv` 的 `RMSE`、`MAPE` 等基础指标。
- [x] 支持 OpenMP 并行编译开关，按 origin 并行执行主循环。

## 5. 当前实现与原始设想的差异

- [~] “逐车随机抽样”已等价替换为“每个 OD 一次 multinomial 抽样”
  结果仍是整数车辆分配，但实现不是显式逐车循环。
- [~] 主循环采用“期望加载迭代 + 最终整数装载”两阶段
  并非每一轮都执行完整整数随机装载。
- [~] 候选路径数量当前主要由需求规模分段决定
  还没有把“唯一候选路径数 + 相对成本”联合建模得更精细。
- [~] 结果输出比原计划更多
  额外包含 `relaxed_flows.csv` 和 `path_records.csv`。

## 6. 测试状态

- [x] TNTP 解析测试
- [x] OD 整数化测试
- [x] Logit 基础测试
- [x] Dijkstra / centroid through-node 测试
- [x] 整数分配总量守恒测试
- [x] 路径数量上限测试
- [x] PSL 细化测试（PS factor、disjoint/overlapping paths、single path、sum=1）
- [x] RNG / multinomial 测试（sum守恒、可重现、单桶、Gumbel均值）
- [x] 候选路径去重与重叠过滤测试（线性网络→1条、三角网络→≥1条、成本为正）
- [ ] 输出文件内容测试
- [ ] Chicago-Sketch / Anaheim 固定 seed 端到端回归测试
  注：OpenMP dynamic scheduling 下 per-link 流量非确定，建议以"总量守恒 + RMSE 在合理范围"作为回归判据。

## 7. 待补工作

- [x] 统一 `output/` 与 `results/` 目录约定——`results/` 已加入 `.gitignore`，统一使用 `output/`。
- [x] 在加载阶段补充数据集级校验——`validate_network` 自动运行，warnings 打印到 stderr。
- [x] 统一 CLI 参数风格：`integerize_only` 支持 `--integerize`（兼容旧 `--strategy`）、`--seed`、`--dataset`；`eval_only` 新增全部 5 项指标输出及 `--out` JSON 写出。
- [x] 将更多运行参数写入 `metrics.json`：seed、integerize_strategy、adaptive_theta、use_psl、overlap_threshold、total_assigned_vehicles、iteration_count 以及全部 5 项评估指标。
- [x] 增加车辆守恒验证：`run_final_integer_loading` 累计实际装载量并与预期 total_demand 比对，不匹配时警告输出。
- [x] 补全高价值单测（PSL、RNG/multinomial、K-Trees、S2B/NaiveRound integerization）。
- [x] 复核并补齐 `report.md` / `metrics.json` 中指标字段（`max_relative_error`、`mean_vc_ratio_error`、`travel_time_bias` 均已写出）。
- [ ] 输出文件内容端到端测试（验证 flows.csv / metrics.json 格式和数值范围）。
- [ ] Chicago-Sketch / Anaheim 固定 seed 端到端回归测试。

## 8. 近期优先级

- [x] P1：补齐回归测试与 RNG / 路径集测试（27 项全通过）。
- [x] P1：统一输出目录和 CLI 入口行为。
- [x] P1：把 evaluation 已计算的指标完整写入结果文件。
- [x] P2：加载阶段 validate_network 覆盖 Chicago-Sketch / Anaheim / philadelphia / chicago-regional。
- [ ] P2：进一步细化自适应候选路径数量策略。
- [ ] P3：根据性能需要继续优化主循环与路径记录开销。

## 9. 里程碑更新

- [x] M1：完成数据加载、Network、BPR 更新。
- [x] M2：完成 OD 整数化与统计输出。
- [x] M3：完成候选路径集构造与概率计算。
- [x] M4：完成整数分配主循环与最终整数装载。
- [x] M5-part：四个基准数据集全部可运行并产出评估报告（Anaheim 0.4s / Chicago-Sketch 9.2s / Philadelphia / chicago-regional 609s）。
- [x] M5：完成评估、测试与可复现运行
  27 项测试全部通过；metrics.json / report.md 已输出所有运行参数和评估指标；CLI 三个入口参数风格统一；数据集级 validate_network 自动运行。
