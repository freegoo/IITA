# IITA — Integer (Iterative) Traffic Assignment

> Version **iita-0.9b** · C++17 · CMake · Windows / Linux

A research implementation of Integer Traffic Assignment on standard [TNTP](https://github.com/bstabler/TransportationNetworks) benchmark networks. The algorithm distributes OD demand as discrete integer vehicles via K-Trees path generation, Logit / Path-Size-Logit route choice, and multinomial sampling, iterated until VHT gap convergence.

---

## Repository layout

```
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
├── tests/                  Unit tests (doctest)
├── output/                 Run outputs (gitignored)
├── ref/                    Reference material (read-only)
├── CMakeLists.txt
└── workplan.md
```

---

## Build

Requires CMake ≥ 3.16, a C++17 compiler, and optionally OpenMP.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j4
```

Outputs:
- `build/Release/iita.exe` — main assignment executable
- `build/Release/integerize_only.exe`
- `build/Release/eval_only.exe`
- `build/Release/iita_tests.exe`

---

## Usage

### Main assignment (`iita.exe`)

```
iita.exe --dataset <path> [options]
```

| Flag | Default | Description |
|------|---------|-------------|
| `--dataset <path>` | `Datasets/Chicago-Sketch` | Path to TNTP dataset directory |
| `--out <path>` | `output/chicago_sketch` | Output directory |
| `--theta <value\|auto>` | `0.5` | Logit dispersion parameter; `auto` samples 50 ODs to calibrate |
| `--theta-sample <n>` | `50` | OD sample size for auto-theta calibration |
| `--adaptive-theta` | off | Enable per-OD adaptive theta scaling |
| `--max-k <n>` | `19` | Max candidate paths per OD |
| `--max-iters <n>` | `200` | Max assignment iterations |
| `--vht-gap <v>` | `1e-6` | VHT convergence threshold |
| `--integerize <S1\|S2\|S2B\|S3>` | `S2B` | OD integerization strategy |
| `--seed <n>` | `42` | RNG seed |
| `--capture-paths` | off | Write `path_records.csv` (large files on big networks) |

**Examples:**

```bash
# Anaheim with auto theta
./build/Release/iita.exe --dataset Datasets/Anaheim --theta auto --out output/anaheim

# Chicago-Regional (large, ~10 min)
./build/Release/iita.exe --dataset Datasets/chicago-regional --theta auto \
    --max-iters 50 --out output/chicago_regional
```

---

## Outputs

Each run writes to the specified `--out` directory:

| File | Contents |
|------|----------|
| `flows.csv` | Final integer link flows |
| `relaxed_flows.csv` | Expected (fractional) link flows before final sampling |
| `metrics.json` | RMSE / MAPE vs SUE and UE, timing, iteration count |
| `report.md` | Human-readable summary with iteration table |
| `path_records.csv` | Per-path audit records (only with `--capture-paths`) |

---

## Benchmark results

Results at default settings (`--theta auto`, `--max-k 5`, `--max-iters 100`):

| Dataset | Vehicles | SUE RMSE | SUE MAPE | UE RMSE | Time |
|---------|----------|----------|----------|---------|------|
| Anaheim | 104,697 | 426.5 | 1.94% | 1810 | 0.4 s |
| Chicago-Sketch | 1,260,910 | 892.1 | 0.23% | 327.6 | 9.2 s |
| chicago-regional | 1,360,890 | 481.9 | 0.70% | 385.9 | ~10 min |

---

## Algorithm summary

1. **OD integerization** — round continuous OD demands to integers (strategies S1–S3, S2B).
2. **K-Trees generation** — per origin: tree 0 = Dijkstra on current costs; trees 1..K-1 = Dijkstra on Gumbel-perturbed costs with `σ = 1/θ`. Centroid nodes excluded from through-routing.
3. **Path-Size Logit** — utility `V_k = −θ·c_k + ln(PS_k)` where `PS_k` corrects for path overlap. Overlap-index filter enforces diversity.
4. **Expected loading iteration** — smooth fractional flows; update BPR travel times; repeat until VHT gap < threshold.
5. **Final integer loading** — multinomial sample each OD's integer demand across its path set; accumulate integer link flows.

See [ref/itam_py/integer_assignment.py](ref/itam_py/integer_assignment.py) for the Python reference implementation and [CLAUDE.md](CLAUDE.md) for full algorithmic context.

---

## Running tests

```bash
./build/Release/iita_tests.exe
```

Covers: TNTP parsing, OD integerization, Logit, Dijkstra / centroid constraints, flow conservation, path count limits.

---

## Datasets

All networks follow the [Bar-Gera TNTP format](https://github.com/bstabler/TransportationNetworks). Ground-truth reference files per dataset:

- `UE.csv` — User Equilibrium link flows (deterministic reference)
- `SUE.csv` — Stochastic UE link flows (stochastic reference)
- `*_flow.tntp` — Bar-Gera canonical flows (where available)

See [Datasets/chicago-regional/README.md](Datasets/chicago-regional/README.md) for known data issues in the large network.
