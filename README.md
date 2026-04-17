# IITA — Integer (Iterative) Traffic Assignment

> Version **iita-1.2a** · C++17 · CMake · Windows / Linux

A research implementation of Integer Traffic Assignment on standard [TNTP](https://github.com/bstabler/TransportationNetworks) benchmark networks. The algorithm distributes OD demand as discrete integer vehicles via K-Trees path generation, Logit / Path-Size-Logit route choice, and multinomial sampling, iterated until VHT gap convergence.

---

## Repository layout

```text
IITA/
├── Datasets/               TNTP benchmark networks
│   ├── Anaheim/            416 nodes / 914 links / 38 zones
│   ├── Chicago-Sketch/     mid-size
│   ├── Philadelphia/       mid-size (no _flow.tntp)
│   └── chicago-regional/   ~13k nodes / 39k links / 1790 zones
├── include/iita/           Public C++ headers
├── src/                    Library source files
├── apps/                   Executable entry points
│   ├── run_chicago_sketch.cpp   Main assignment driver (→ iita.exe)
│   ├── integerize_only.cpp      OD integerization tool
│   └── eval_only.cpp            Evaluation-only tool
├── tests/                  Unit tests
├── output/                 Run outputs (gitignored)
├── ref/                    Reference material (read-only)
├── CMakeLists.txt
└── workplan.md
```

---

## Build

Requires CMake ≥ 3.16, a C++17 compiler, and optionally OpenMP.
The default build type is Release (`-O3 -march=native`).

```bash
cmake -S . -B build
cmake --build build -j4
```

Outputs:

- `build/iita.exe` — main assignment executable
- `build/integerize_only.exe`
- `build/eval_only.exe`
- `build/iita_tests.exe`

---

## Usage

### Main assignment (`iita.exe`)

```text
iita.exe --dataset <path> [options]
```

| Flag | Default | Description |
| ---- | ------- | ----------- |
| `--dataset <path>` | `Datasets/Chicago-Sketch` | Path to TNTP dataset directory |
| `--out <path>` | `output/chicago_sketch` | Output directory |
| `--theta <value\|auto>` | `0.5` | Logit dispersion parameter; `auto` samples ODs to calibrate |
| `--theta-sample <n>` | `50` | OD sample size for auto-theta calibration |
| `--adaptive-theta` | off | Enable per-OD adaptive theta scaling |
| `--max-k <n>` | `19` | Max candidate paths per OD |
| `--max-iters <n>` | `200` | Max assignment iterations |
| `--vht-gap <v>` | `1e-4` | VHT convergence threshold |
| `--integerize <S1\|S2\|S2B\|S3>` | `S2B` | OD integerization strategy |
| `--seed <n>` | `42` | RNG seed |
| `--capture-paths` | off | Write `path_records.csv` (large on big networks) |

**Examples:**

```bash
# Anaheim with auto theta
./build/iita.exe --dataset Datasets/Anaheim --theta auto --out output/anaheim

# Chicago-Regional (large, ~10 min)
./build/iita.exe --dataset Datasets/chicago-regional --theta auto \
    --max-iters 50 --out output/chicago_regional
```

---

## Outputs

Each run writes to the specified `--out` directory:

| File | Contents |
| ---- | -------- |
| `flows.csv` | Final integer link flows |
| `relaxed_flows.csv` | Expected (fractional) link flows before final sampling |
| `metrics.json` | RMSE / MAPE vs SUE and UE, timing, iteration count |
| `report.md` | Human-readable summary with iteration table |
| `path_records.csv` | Per-path audit records (only with `--capture-paths`) |

---

## Benchmark results

Results at current default settings (`--theta auto`, `--max-k 19`, `--max-iters 200`, `--vht-gap 1e-4`, Release build):

| Dataset | Vehicles | SUE RMSE | SUE MAPE | UE RMSE | Time |
| ------- | -------- | -------- | -------- | ------- | ---- |
| Anaheim | 104,697 | 398 | 2.51% | 1,749 | 0.06 s |
| Chicago-Sketch | 1,137,495 | 827 | 0.22% | 328 | 1.86 s |
| chicago-regional | — | — | — | — | ~10 min |

---

## Algorithm summary

1. **OD integerization** — round continuous OD demands to integers (strategies S1–S3, S2B).
2. **K-Trees generation** — per origin: tree 0 = Dijkstra on current costs; trees 1..K-1 = Dijkstra on Gumbel-perturbed costs with `σ = 1/θ`. Centroid nodes excluded from through-routing. K trees built in parallel.
3. **Cost filter** — candidate paths with cost exceeding a piecewise threshold of the shortest-path cost are dropped (tighter for long trips, looser for short ones).
4. **Saturation-aware theta** — mean v/c on the shortest path scales θ per OD: low saturation concentrates flow on the fastest route; high saturation spreads it across alternatives.
5. **Path-Size Logit** — utility `V_k = −θ·c_k + ln(PS_k)` where `PS_k` corrects for path overlap. Overlap-index filter enforces diversity.
6. **Expected loading iteration** — smooth fractional flows; update BPR travel times; cached OD path sets avoid repeated rebuilds on stable iterations, and a short plateau detector trims low-yield tail iterations.
7. **Final integer loading** — multinomial sample each OD's integer demand across its path set; accumulate integer link flows.

See [CLAUDE.md](CLAUDE.md) for full algorithmic context.

---

## Running tests

```bash
./build/iita_tests.exe
```

Covers: TNTP parsing, OD integerization, Logit / PSL, Dijkstra / centroid constraints, flow conservation, path count limits, RNG / multinomial correctness.

---

## Datasets

All networks follow the [Bar-Gera TNTP format](https://github.com/bstabler/TransportationNetworks). Ground-truth reference files per dataset:

- `UE.csv` — User Equilibrium link flows (deterministic reference)
- `SUE.csv` — Stochastic UE link flows (stochastic reference)
- `*_flow.tntp` — Bar-Gera canonical flows (where available)

Chicago-Sketch notes:

- `ChicagoSketch_net.tntp` has been normalised so centroid connectors use positive free-flow time from `ChicagoSketch_flow.tntp`, and `<FIRST THRU NODE>` is set to `388`.
- `ChicagoSketch_trips.tntp` has intrazonal (`origin == destination`) demand zeroed so total demand matches the assignment model, which routes only interzonal trips.

See [Datasets/chicago-regional/README.md](Datasets/chicago-regional/README.md) for known data issues in the large network.
