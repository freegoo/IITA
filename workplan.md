# Workplan — 基于当前代码的实施清单

## 1. 当前目标

- [x] 用 `C++17` 搭建 IITA 主程序与可执行工具链。
- [x] 实现 TNTP 数据加载、OD 整数化、最短路、候选路径生成、Logit/PSL 概率计算。
- [x] 实现“期望加载迭代 + 最终整数装载”的整数交通分配主流程。
- [x] 输出分配结果并与 `UE.csv` / `SUE.csv` 做基础误差评估。
- [ ] 把当前实现补齐为“可稳定复现、测试更完整、文档更一致”的版本。

## 2. 项目骨架状态

- [x] `CMakeLists.txt`
- [x] `include/iita/`
- [x] `src/`
- [x] `apps/run_chicago_sketch.cpp`
- [x] `apps/integerize_only.cpp`
- [x] `apps/eval_only.cpp`
- [x] `tests/`
- [~] 输出目录约定已形成
  当前默认同时使用 `output/` 与 `results/`，后续需要统一。

## 3. 模块实现状态

- [x] `network.hpp / network.cpp`
  已实现 `Link`、`Network`、邻接表、边查找、BPR 更新、流量清零、TSTT 统计。
- [x] `tntp.hpp / tntp.cpp`
  已实现 `*_net.tntp` 与 `*_trips.tntp` 解析。
- [~] TNTP header / 数据一致性校验
  已读取 `num_zones`、`num_nodes`、`first_thru_node`，但还没有把数据集规模断言做成系统化校验。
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
- [ ] PSL 细化测试
- [ ] RNG / multinomial 回归测试
- [ ] 候选路径去重与重叠过滤测试
- [ ] 输出文件内容测试
- [ ] Chicago-Sketch / Anaheim 固定 seed 回归测试

## 7. 待补工作

- [ ] 统一 `output/` 与 `results/` 目录约定，避免工具默认路径不一致。
- [ ] 在加载阶段补充数据集级校验
  例如 link 数、node 数、zone 数、总需求量检查。
- [ ] 明确并固化 CLI 参数文档
  当前已支持 `--dataset`、`--integerize`、`--max-k`、`--theta`、`--adaptive-theta`、`--max-iters`、`--flow-gap`、`--seed`、`--out`、`--capture-paths`，但 `integerize_only` / `eval_only` 的参数风格还不完全统一。
- [ ] 将更多运行参数写入 `metrics.json`
  包括整数化策略、seed、是否启用自适应 theta、是否启用 PSL。
- [ ] 增加更细的结果校验
  包括“总分配车辆数 = 整数 OD 总量”的显式断言，以及路径记录与链路流量的一致性检查。
- [ ] 补全高价值单测与固定 seed 回归测试。
- [ ] 复核 `report.md` / `metrics.json` 中指标字段，补齐 `max_relative_error`、`vc_ratio` 偏差、旅行时间偏差等已计算但未完整写出的内容。

## 8. 近期优先级

- [ ] P1：补齐回归测试与 RNG / 路径集测试，先把现有实现稳定住。
- [ ] P1：统一输出目录和 CLI 入口行为，减少使用歧义。
- [ ] P1：把 evaluation 已计算的指标完整写入结果文件。
- [ ] P2：补充 Chicago-Sketch 数据集显式校验与运行前检查。
- [ ] P2：进一步细化自适应候选路径数量策略。
- [ ] P3：根据性能需要继续优化主循环与路径记录开销。

## 9. 里程碑更新

- [x] M1：完成数据加载、Network、BPR 更新。
- [x] M2：完成 OD 整数化与统计输出。
- [x] M3：完成候选路径集构造与概率计算。
- [x] M4：完成整数分配主循环与最终整数装载。
- [~] M5：完成评估、测试与可复现运行
  评估输出已可用，但测试覆盖和可复现回归还需要继续补强。
