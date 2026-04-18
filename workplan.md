# Workplan — 基于当前代码的实施清单

> 当前版本：**iita-1.4a**（2026-04-17）

## 1. 当前目标

- [x] 用 `C++17` 搭建 IITA 主程序与可执行工具链。
- [x] 实现 TNTP 数据加载、OD 整数化、最短路、候选路径生成、Logit/PSL 概率计算。
- [x] 实现"期望加载迭代 + 最终整数装载"的整数交通分配主流程。
- [x] 输出分配结果并与 `UE.csv` / `SUE.csv` 做基础误差评估。
- [x] 四个基准数据集（Anaheim / Chicago-Sketch / Philadelphia / chicago-regional）全部可运行并产出 report。
- [x] 把当前实现补齐为"可稳定复现、测试更完整、文档更一致"的版本。
- [x] 补充饱和度感知路径选择偏好与分段代价过滤规则。
- [x] Release 模式 + 代码级性能优化，Anaheim 5.6× / Chicago-Sketch 2.7× 提速。
- [x] 预期装载阶段路径缓存 + 平台期提前停止，减少迭代次数和总耗时。
- [x] 修复 Chicago-Sketch 输入数据：centroid connector 的 `fftt`、`FIRST THRU NODE` 与 intrazonal trips。
- [x] 最终整数装载从单次 multinomial 采样改为 N 次整数采样的 MSA 平均，
  消除 BPR 凸性（Jensen）引入的 VHT 偏差，并完成 auto-theta 下限回调到 0.1，
  恢复不同网络之间的自动 theta 分化。

## 2. 项目骨架状态

- [x] `CMakeLists.txt`（默认 Release，`-O3 -march=native -funroll-loops`）
- [x] `include/iita/`
- [x] `src/`
- [x] `apps/run_chicago_sketch.cpp`
- [x] `apps/integerize_only.cpp`
- [x] `apps/eval_only.cpp`
- [x] `tests/`
- [x] 输出目录约定已统一，全部使用 `output/`。

## 3. 模块实现状态

- [x] `network.hpp / network.cpp`
  已实现 `Link`、`Network`、CSR 邻接表、边查找、BPR 更新、流量清零、TSTT 统计。
- [x] `tntp.hpp / tntp.cpp`
  已实现 `*_net.tntp` 与 `*_trips.tntp` 解析。
- [x] TNTP header / 数据一致性校验
  已实现 `validate_network`：检查 link 节点 ID 范围、capacity > 0、fftt > 0，加载后自动运行并将异常打印到 stderr。
- [x] `csv.hpp / csv.cpp`
  已实现 CSV 读取，供 `UE.csv` / `SUE.csv` 和结果评估使用。
- [x] `demand.hpp / demand.cpp`
  已实现 `S1`、`S2`、`S3`、`S2B` 以及统计输出。
- [x] `shortest_path.hpp / shortest_path.cpp`
  已实现单源 Dijkstra，并支持 centroid through-node 约束与早终止。
- [x] `ktrees.hpp / ktrees.cpp`
  已实现最多 19 棵扰动最短路树、路径去重、分段代价比过滤、Jaccard 重叠过滤、按目标数量裁剪路径集。
- [x] `logit.hpp / logit.cpp`
  已实现 Logit、PSL（thread-local 标记数组实现）和 `adaptive_theta`。
- [x] `rng.hpp / rng.cpp`
  已实现 Gumbel（inline 53-bit 直接采样）、分类抽样和 multinomial 抽样。
- [x] `ita.hpp / ita.cpp`
  已实现整数分配主循环、饱和度感知 theta 缩放、收敛判据、OD 路径缓存、平台期提前停止、
  最终整数装载 MSA 平滑（`final_smoothing_iters` 次整数 multinomial 采样的 MSA 平均，种子取自松弛平衡解）、
  auto-theta 自动校准（当前截断范围 `[0.1, 20.0]`）、路径审计记录。
- [x] `evaluation.hpp / evaluation.cpp`
  已实现误差统计以及 `flows.csv`、`relaxed_flows.csv`、`metrics.json`、`report.md`、`path_records.csv` 输出。

## 4. 已完成能力

- [x] 读取数据集目录并自动推断 TNTP 文件前缀。
- [x] 保留 zone / node 编号体系，按原编号构建 CSR 邻接表。
- [x] 对 OD 矩阵执行整数化并输出总量、最大误差、平均误差、非零保留率。
- [x] 为非零 OD 构造候选路径集，路径数随需求规模自适应变化，且满足 `k <= 19`。
- [x] 对候选路径计算成本、重叠度、效用和选择概率（PSL）。
- [x] 在主迭代中按共享扰动成本构造多棵 SPT，进行期望加载平滑。
- [x] 最终装载阶段对 N 次整数 multinomial 抽样做 MSA 平均：
  每次采样后用平均流量更新 BPR 代价，下一次采样使用新的最短路/候选路径集；
  避免单次整数实现被凸性 BPR 放大导致的 VHT 虚高；最后一次采样的路径/转向仍用于审计输出。
- [x] 输出与 `SUE.csv` / `UE.csv` 的 `RMSE`、`MAPE` 等基础指标。
- [x] 支持 OpenMP 并行（按 origin 并行执行主循环；K 棵扰动树并行生成）。
- [x] 饱和度感知 theta 缩放：低饱和 OD 集中于最短路，高饱和 OD 分散到备选路径。
- [x] 分段代价比过滤：按最优路径成本 t0 的区间动态设定上限系数。
- [x] OD 路径缓存：稳定迭代中复用候选路径集，仅在最短路成本明显变化时刷新。
- [x] 平台期提前停止：在严格 VHT gap 之外，按 TSTT / flow 变化窗口识别低收益尾部迭代。
- [x] Chicago-Sketch 数据修复：connector `fftt` 改为正值，`FIRST THRU NODE=388`，对角线 trips 清零。

## 5. 当前实现与原始设想的差异

- [~] "逐车随机抽样"已等价替换为"每个 OD 一次 multinomial 抽样"（每次采样仍为整数）。
- [~] 主循环采用"期望加载迭代（分数 MSA）+ 最终整数装载（整数 MSA）"两阶段。
- [~] 最终装载对外报告的 `flows.csv` 为 N 次整数实现的 MSA 平均，因此为分数；
  单次整数实现用于 `turn_movements.csv` 和 `path_records.csv`；
  `total_assigned_vehicles` 统计最后一次整数实现的总车辆数。
- [~] 候选路径数量由需求规模分段决定，未与相对成本联合建模。
- [~] 结果输出包含额外的 `relaxed_flows.csv` 和 `path_records.csv`。

## 6. 测试状态

- [x] TNTP 解析测试
- [x] OD 整数化测试
- [x] Logit 基础测试
- [x] Dijkstra / centroid through-node 测试
- [x] 整数分配总量守恒测试
- [x] 路径数量上限测试
- [x] PSL 细化测试（PS factor、disjoint/overlapping paths、single path、sum=1）
- [x] RNG / multinomial 测试（sum 守恒、可重现、单桶、Gumbel 均值）
- [x] 候选路径去重与重叠过滤测试（线性网络→1条、三角网络→≥1条、成本为正）
- [ ] 输出文件内容测试
- [ ] Chicago-Sketch / Anaheim 固定 seed 端到端回归测试

## 7. 待补工作

- [x] 统一 `output/` 目录约定。
- [x] 加载阶段 `validate_network` 覆盖全部数据集。
- [x] 统一 CLI 参数风格（三个入口一致）。
- [x] 将全部运行参数写入 `metrics.json`。
- [x] 增加车辆守恒验证。
- [x] 补全高价值单测（PSL、RNG/multinomial、K-Trees、integerization）。
- [x] 复核并补齐 `report.md` / `metrics.json` 中指标字段。
- [x] 默认 `vht_gap` 调整为 `1e-4`，与当前收敛/性能权衡一致。
- [ ] 输出文件内容端到端测试（验证 flows.csv / metrics.json 格式和数值范围）。
- [ ] Chicago-Sketch / Anaheim 固定 seed 端到端回归测试。

## 8. 近期优先级

- [x] P1：补齐回归测试与 RNG / 路径集测试（27 项全通过）。
- [x] P1：统一输出目录和 CLI 入口行为。
- [x] P1：把 evaluation 已计算的指标完整写入结果文件。
- [x] P2：加载阶段 validate_network 覆盖全部基准数据集。
- [x] P2：分段代价过滤 + 饱和度感知 theta 缩放。
- [x] P3：Release 模式优化（-O3 -march=native）+ 代码级性能优化。
- [x] P3：路径缓存 + 平台期提前停止，压缩预期装载阶段迭代长尾。
- [x] P3：修复 Chicago-Sketch 输入数据与赋值模型不一致问题。
- [ ] P3：输出文件内容端到端测试。

## 9. 里程碑更新

- [x] M1：完成数据加载、Network、BPR 更新。
- [x] M2：完成 OD 整数化与统计输出。
- [x] M3：完成候选路径集构造与概率计算。
- [x] M4：完成整数分配主循环与最终整数装载。
- [x] M5：完成评估、测试与可复现运行（27 项测试全通过）。
- [x] M6：算法优化——分段代价过滤 + 饱和度感知路径选择（ITA 1.0b）。
- [x] M7：性能优化——Release 构建 + inline Gumbel + 并行 K 树生成 + PSL mark-array。
  Anaheim 1.07s → 0.19s；Chicago-Sketch 17.3s → 6.4s。
- [x] M8：IITA 1.2a——默认 `vht_gap=1e-4`、路径缓存与平台期停止、Chicago-Sketch 数据修复。
  当前默认参数实测：Anaheim 5 次迭代 / 0.06s；Chicago-Sketch 23 次迭代 / 1.86s。
- [x] M9：最终整数装载 MSA 平滑 + auto-theta 自动校准（`final_smoothing_iters=8`）。
  已支持按网络 OD 最短路成本分布估计全局 theta，并保留路径审计与最终整数装载平滑。
  新增 CLI `--final-smooth N`。
- [x] M10：文档与实验结果同步到 `v14a`，auto-theta 下限恢复为 `0.1`。
  当前 `output/v14a` 结果：Anaheim θ=1.467 / 5 次迭代 / 0.14s；Chicago-Sketch θ=1.075 / 23 次迭代 / 3.44s；
  Philadelphia θ=0.916 / 60 次迭代 / 786.9s；chicago-regional θ=1.125 / 65 次迭代 / 815.8s。
- [ ] M11：端到端回归测试——固定 seed 的 Anaheim / Chicago-Sketch 输出文件内容校验
  （`flows.csv` 列格式与数值范围、`metrics.json` 字段完整性、固定 seed 流量可重现）。
