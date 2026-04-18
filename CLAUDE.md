# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Repository Purpose

Research implementation of **Integer (Iterative) Traffic Assignment (IITA)** on standard TNTP transportation network benchmarks, written in C++17. The algorithm distributes OD demand as discrete integer vehicles via K-Trees path generation, Path-Size Logit (PSL) route choice, and multinomial sampling. Assignment runs in two phases: fractional MSA equilibration, then final integer-loading MSA averaging.

Current version: **iita-1.4a** (2026-04-17).

## Repository Layout

```
IITA/
├── CMakeLists.txt          CMake build (C++17, default Release -O3 -march=native)
├── VERSION                 Version string "ITA 1.4a"
├── include/iita/           Public C++ headers (one per module)
├── src/                    Core library source (10 modules)
├── apps/                   Executable entry points (3 tools)
├── tests/                  Unit test suite (26+ tests)
├── Datasets/               TNTP benchmark networks
│   ├── Anaheim/            416 nodes / 914 links / 38 zones  ← prototype here
│   ├── Chicago-Sketch/     mid-size (fixed: fftt, FIRST THRU NODE, intrazonal)
│   ├── Philadelphia/       mid-size (no _flow.tntp)
│   └── chicago-regional/   ~13k nodes / 39k links / 1790 zones
├── output/                 Run outputs (gitignored)
├── ref/                    Reference material (read-only — do not build here)
├── scripts/                Python analysis/visualization scripts
└── workplan.md             Implementation checklist (Chinese)
```

## C++ Source Modules (`src/` + `include/iita/`)

| Module | Key Classes / Functions |
|--------|------------------------|
| `network` | `Link`, `Network`, CSR adjacency, `update_travel_times()`, `total_system_travel_time()` |
| `tntp` | `load_tntp_network()`, `validate_network()` (checks capacity/fftt sanity) |
| `csv` | `CsvTable`, `read_csv()` — for UE/SUE reference files and output |
| `demand` | `IntegerizationStrategy` (S1/S2/S3/S2B), `integerize_od()`, `IntegerizationStats` |
| `shortest_path` | `ShortestPathTree`, `build_shortest_path_tree()`, centroid through-node constraint |
| `ktrees` | `PathAlternative`, `PathSet`, `build_k_trees()`, `build_path_set()` |
| `logit` | `logit_probability()`, `psl_logit_probability()`, `compute_path_size_factors()`, `adaptive_theta()` |
| `rng` | `sample_gumbel()` (inline 53-bit), `sample_categorical()`, `sample_multinomial()` |
| `ita` | `run_integer_assignment()`, `AssignmentOptions`, `AssignmentResult`, `compute_auto_theta()` |
| `evaluation` | `FlowMetrics`, `evaluate_against_reference()`, `write_assignment_outputs()` |

## Build Directories

Two build trees coexist — **neither is redundant**:

| Directory | Compiler | Build Type | Purpose |
|-----------|----------|------------|---------|
| `build/` | MinGW GCC (`msys64/mingw64`) | **Debug** | Development / step-through debugging |
| `build-release/` | MinGW GCC (`msys64/mingw64`) | **Release** (`-O3 -march=native`) | Benchmarking and actual runs |

Both use the same toolchain (`C:/msys64/mingw64/bin/g++.exe`, MinGW Makefiles). Executables in `build-release/` are 5–7× smaller and 3–5× faster. **Use `build-release/` for performance runs.**

To rebuild:
```bash
# Debug
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j4

# Release
cmake -S . -B build-release -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j4
```

## Version Management

Version is defined in one place — `CMakeLists.txt`:

```cmake
set(IITA_VERSION_STRING "ITA 1.4a")   # human-readable, stamped into .exe and source
set(IITA_FILE_VERSION   "1.4.0.0")    # Windows FILEVERSION (four integers)
```

At configure time, `configure_file()` generates `${CMAKE_CURRENT_BINARY_DIR}/iita_version.rc` from the template `resources/iita_version.rc.in`. The template is tracked in git; the generated `.rc` lives only in the build directory and is never committed.

To cut a new release: update both variables in `CMakeLists.txt`, update `VERSION`, then rebuild.

## Executables

| Binary | Entry point | Purpose |
|--------|-------------|---------|
| `iita.exe` | `apps/run_chicago_sketch.cpp` | Main integer assignment (any dataset) |
| `integerize_only.exe` | `apps/integerize_only.cpp` | OD integerization only |
| `eval_only.exe` | `apps/eval_only.cpp` | Evaluate existing flows against reference |
| `iita_tests.exe` | `tests/` | Unit test suite |

## Datasets — TNTP Format

Each `Datasets/<Network>/` folder contains:

- `*_net.tntp` — link table (tail, head, capacity, fftt, BPR B/Power, …). Header declares `<NUMBER OF ZONES>`, `<NUMBER OF NODES>`, `<FIRST THRU NODE>`, `<NUMBER OF LINKS>`. **Nodes with id `< FIRST THRU NODE` are zone centroids and must not be used as through-routing nodes in Dijkstra.**
- `*_trips.tntp` — OD demand matrix (`Origin i` blocks with `j : d;` entries).
- `*_node.tntp` — node coordinates (absent for chicago-regional).
- `*_flow.tntp` — Bar-Gera reference equilibrium flows (where available).
- `UE.csv` — User Equilibrium reference (`flow`, `vc_ratio`, `travel_time`, `generalized_cost`).
- `SUE.csv` — Stochastic UE reference (`From,To,Flow,Cost,VC_Ratio`).

Chicago-Sketch data fixes applied in-place: centroid connector `fftt` set to positive values from `_flow.tntp`, `<FIRST THRU NODE>=388`, intrazonal demand zeroed.

See [Datasets/chicago-regional/README.md](Datasets/chicago-regional/README.md) for known issues in the large network (Skyway speed/fftt discrepancy, bidirectional ramp coding).

## Key Algorithmic Context

### Two-Phase Assignment

1. **Expected loading (fractional MSA)** — each iteration builds K-Trees per origin, computes PSL probabilities, loads expected flow `y = demand · P(path)`, then MSA-averages into link flows. Converges to a fractional stochastic equilibrium. Path caching avoids rebuild on stable iterations; plateau detection stops low-yield tail iterations.

2. **Final integer loading (integer MSA)** — starting from the relaxed equilibrium, runs `final_smoothing_iters` (default 8) multinomial samplings; MSA-averages them (step `1/(iter+2)`). Cancels the convex-BPR Jensen bias that a single integer realization induces. The last realization's integer counts populate `turn_movements.csv`.

### K-Trees Path Generation

- Tree 0: plain Dijkstra on current BPR travel times.
- Trees 1..K-1: Dijkstra on Gumbel-perturbed link costs (`σ = 1/θ`). Gumbel uses inline 53-bit direct sampling (no distribution allocation).
- K trees built in parallel via OpenMP (per-origin; default `K ≤ 19`).
- Candidate set filtered by piecewise cost-ratio threshold (tighter for long trips, looser for short trips) and Jaccard overlap index.

### Path-Size Logit (PSL)

`V_k = −θ·c_k + ln(PS_k)` where `PS_k = Σ_{a∈k} (t_a / C_k) · (1 / n_shared_a)`.

Corrects for overlapping paths in the K-Tree choice set. Implemented with thread-local dense marking arrays (O(Σ|paths|) per origin).

### Adaptive Theta & Auto-Calibration

- Per-OD scaling: `θ_OD = θ_scale / t_shortest(r,s)`. Low v/c → concentrate on fastest route; high v/c → spread to alternatives.
- Auto-theta: samples OD shortest-path costs from `min(num_zones, n_sample)` evenly-spaced origins; sets `θ = 0.5772 · median / std`, clamped to `[0.1, 20.0]`.

### OD Integerization Strategies

| Strategy | Description |
|----------|-------------|
| S1 | Naive `round()` |
| S2 | Largest-remainder method (Hamilton) |
| S3 | Stochastic rounding |
| S2B | Hybrid: S2 backbone + S3 fractional correction |

Default: **S2B**.

## Validation

Always validate against the in-dataset reference CSVs:
- Deterministic UE → `UE.csv` (RMSE/MAPE on link flow, v/c deviation, TSTT).
- Stochastic / logit → `SUE.csv`.
- `*_flow.tntp` (where present) is the canonical Bar-Gera reference.

Prototype and iterate on **Anaheim** first (0.14 s, 5 iterations). chicago-regional takes ~13 min.

Current v14a benchmark:

| Dataset | Theta | Iters | SUE RMSE | UE MAPE | Time |
|---------|-------|-------|----------|---------|------|
| Anaheim | 1.467 | 5 | 346 | 66.2% | 0.14 s |
| Chicago-Sketch | 1.075 | 23 | 805 | 2.38% | 3.44 s |
| Philadelphia | 0.916 | 60 | 1,378 | 18.2% | 786.9 s |
| chicago-regional | 1.125 | 65 | 421 | 5.19% | 815.8 s |

## Reference Material (`ref/` — read-only)

- `ref/itam_py/integer_assignment.py` — partial K-Trees ITA prototype in Python (uses external `Network` class not in this repo). Algorithm matches the C++ implementation but uses `scipy.sparse.csgraph.dijkstra` for the large-network path and 40/30/20/10% incremental batch loading.
- `ref/itam_py/k_shortest_paths.py` — sparse Dijkstra with excluded-links support.
- `ref/交通分配算法整数解问题.html` — saved ChatGPT discussion (Chinese) on why classical TA treats flow as continuous and why integer assignment is NP-hard / context-specific. **Framing document**: consult before proposing algorithmic directions.
- `ref/IITA_技术文档.docx`, `ref/IITA算法分析.docx` — Chinese technical documentation.
- `ref/auto theta算法说明.md`, `ref/psl算法说明.md`, `ref/多项式整数采样算法说明.md` — algorithm notes.

## Test Suite

Run `build-release/iita_tests.exe`. 26+ tests covering:

| File | Coverage |
|------|----------|
| `test_tntp.cpp` | TNTP parsing, header parsing, validation |
| `test_demand.cpp` | S1/S2/S3/S2B strategies, statistics |
| `test_logit.cpp` | Logit, PSL factors, sum=1, adaptive theta |
| `test_rng.cpp` | Gumbel sampling, multinomial sum conservation, reproducibility |
| `test_ktrees.cpp` | K-tree generation, deduplication, cost filtering, overlap filtering |
| `test_dijkstra.cpp` | Single-source SP, centroid constraints, early termination |
| `test_ita.cpp` | Flow conservation, total demand matching |

## Output Files

Each run writes to `--out <dir>`:

| File | Contents |
|------|----------|
| `flows.csv` | MSA-averaged link flows from final integer phase + BPR times + v/c |
| `relaxed_flows.csv` | Fractional flows from expected-loading phase |
| `turn_movements.csv` | Integer turn volumes from last multinomial realization |
| `metrics.json` | RMSE/MAPE vs SUE & UE, timing, iteration count, resolved theta, all CLI params |
| `report.md` | Human-readable summary with per-iteration table |
| `path_records.csv` | Per-path audit (only with `--capture-paths`; large on big networks) |
