# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Repository Purpose

Research workspace for **Integer (Iterative) Traffic Assignment (IITA)** on standard transportation network benchmarks. There is no build system, package manifest, or test suite — the repo currently contains only input datasets and reference material. New code should be added at the repo root (e.g. a new top-level Python package) rather than inside `ref/`.

## Layout

### `Datasets/` — TNTP benchmark networks

Each subfolder holds a network in the [Bar-Gera TNTP format](https://github.com/bstabler/TransportationNetworks):

- `*_net.tntp` — link table (tail, head, capacity, length, free-flow time, BPR B/Power, speed, toll, type). Header declares `<NUMBER OF ZONES>`, `<NUMBER OF NODES>`, `<FIRST THRU NODE>`, `<NUMBER OF LINKS>`. **Nodes with id `< FIRST THRU NODE` are zone centroids** and must not be used as through nodes in shortest paths.
- `*_trips.tntp` — OD demand matrix, grouped by `Origin i` blocks with `j : d;` entries.
- `*_node.tntp` — node coordinates (absent for chicago-regional).
- `*_flow.tntp` — reference equilibrium link flows (when available).
- `UE.csv` — reference **User Equilibrium** solution with full link attributes + `flow`, `vc_ratio`, `travel_time`, `generalized_cost`. Ground truth for deterministic assignment.
- `SUE.csv` — reference **Stochastic User Equilibrium** solution (`From,To,Flow,Cost,VC_Ratio`). Ground truth for stochastic / logit-based assignment.

Sizes (smallest → largest):
- [Datasets/Anaheim/](Datasets/Anaheim/) — 416 nodes / 914 links / 38 zones. **Prototype here first.**
- [Datasets/Chicago-Sketch/](Datasets/Chicago-Sketch/) — mid-size.
- [Datasets/Philadelphia/](Datasets/Philadelphia/) — mid-size, no `*_flow.tntp`.
- [Datasets/chicago-regional/](Datasets/chicago-regional/) — ~13k nodes / 39k links / 1,790 zones. Scalability stress test; see [its README](Datasets/chicago-regional/README.md) for known data issues (Skyway speed/fftt discrepancy, bidirectional ramp coding).

### `ref/` — reference material (read-only; do not build inside this folder)

- [ref/itam_py/integer_assignment.py](ref/itam_py/integer_assignment.py) — **partial** K-Trees ITA implementation. Algorithm: K diverse shortest-path trees per origin (tree 0 = plain Dijkstra, trees 1..K-1 = Dijkstra on Gumbel-perturbed link costs with `sigma = 1/theta`), then Logit / Path-Size-Logit probabilities + `np.random.Generator.multinomial` sampling, in **40/30/20/10% incremental batches** with BPR updates between batches. Contains both a threaded per-origin worker (`_origin_ita_worker`) and a scipy-vectorised path (`scipy.sparse.csgraph.dijkstra`) for large networks. Features: adaptive theta (`theta_od = theta_scale / t_shortest(r,s)`), PSL overlap correction, overlap-index filtering.
- [ref/itam_py/k_shortest_paths.py](ref/itam_py/k_shortest_paths.py) — sparse Dijkstra with excluded-links support (used as a building block for Yen-style K-shortest-paths).
- **Both files `from .network import Network`** — the `Network` class (link/adjacency data structures, BPR updates, OD demand container) is **NOT in this repo**. Treat it as an external interface. Required surface, inferred from usages:
  - `network.links: Dict[int, Link]` with `link.travel_time`, `link.flow`, BPR params (`capacity`, `fftt`, `b_coef`, `power`, ...)
  - `network._adjacency: Dict[node, List[Tuple[neighbor, link_id]]]`
  - `network.get_adjacent_links(node)`, `network.get_link_by_id(link_id)`
  - an OD demand container iterable by origin → `{dest: demand}`
  When implementing fresh code, either reimplement `Network` matching this interface (so `ref/itam_py/*` stays drop-in usable) or copy the needed functions and strip the import.
- [ref/交通分配算法整数解问题.html](ref/交通分配算法整数解问题.html) + [ref/交通分配算法整数解问题_files/](ref/交通分配算法整数解问题_files/) — saved ChatGPT discussion (Chinese) on why classical traffic assignment treats flow as continuous and why integerising it is NP-hard / generally unnecessary. **Important framing document**: it argues ITA-style integer assignment is only meaningful in specific regimes (small demands, agent-based micro models, discrete-vehicle scenarios) and suggests alternative research directions. Consult this file before proposing new algorithmic directions — it captures the user's working context on *why* this project exists.

## Key Algorithmic Context (from `integer_assignment.py`)

- Assignment is **integer-based**: OD demands are `round()`-ed and distributed via multinomial sampling, so results are stochastic — always thread a seed through for reproducibility.
- **Adaptive theta**: short trips more deterministic, long trips more dispersed.
- **Path-Size Logit**: `V_k = -theta*c_k + ln(PS_k)` where `PS_k = sum_{a in k} (t_a / C_k) * (1 / n_shared_a)`. De-biases overlapping paths in the K-Tree choice set.
- **Overlap filter** drops paths above an overlap-index threshold to enforce diversity.
- Complexity target: `O(K * n_origins)` Dijkstras per batch. The scipy path runs all origins in one GIL-releasing C call and is the intended fast path at chicago-regional scale.

## Validation

Validate any assignment implementation against the in-dataset reference CSVs:
- Deterministic UE → compare link flows / travel times against `UE.csv`.
- Stochastic / logit → compare against `SUE.csv`.
- `*_flow.tntp` (where present) is the canonical Bar-Gera reference and can serve as a second check.

Useful metrics: RMSE on link flow, max `vc_ratio` deviation, total system travel time. Anaheim converges in seconds; chicago-regional will not — prototype on Anaheim first.
