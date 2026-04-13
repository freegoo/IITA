from __future__ import annotations

import csv
from dataclasses import dataclass
from pathlib import Path

import matplotlib
import numpy as np

matplotlib.use("Agg")
import matplotlib.pyplot as plt


ROOT = Path(__file__).resolve().parents[1]
OUTPUT_DIR = ROOT / "output" / "scatter_plots"


@dataclass(frozen=True)
class DatasetSpec:
    name: str
    ita_flows: Path
    sue_reference: Path
    ue_reference: Path


DATASETS = [
    DatasetSpec(
        name="Anaheim",
        ita_flows=ROOT / "output" / "Anaheim" / "flows.csv",
        sue_reference=ROOT / "Datasets" / "Anaheim" / "SUE.csv",
        ue_reference=ROOT / "Datasets" / "Anaheim" / "UE.csv",
    ),
    DatasetSpec(
        name="Chicago-Sketch",
        ita_flows=ROOT / "output" / "Chicago-Sketch" / "flows.csv",
        sue_reference=ROOT / "Datasets" / "Chicago-Sketch" / "SUE.csv",
        ue_reference=ROOT / "Datasets" / "Chicago-Sketch" / "UE.csv",
    ),
    DatasetSpec(
        name="Philadelphia",
        ita_flows=ROOT / "output" / "Philadelphia-full-20260413-1643" / "flows.csv",
        sue_reference=ROOT / "Datasets" / "Philadelphia" / "SUE.csv",
        ue_reference=ROOT / "Datasets" / "Philadelphia" / "UE.csv",
    ),
    DatasetSpec(
        name="chicago-regional",
        ita_flows=ROOT / "output" / "chicago-regional-full-20260413-1605" / "flows.csv",
        sue_reference=ROOT / "Datasets" / "chicago-regional" / "SUE.csv",
        ue_reference=ROOT / "Datasets" / "chicago-regional" / "UE.csv",
    ),
]


def load_ita_flows(path: Path) -> dict[tuple[int, int], float]:
    flows: dict[tuple[int, int], float] = {}
    with path.open("r", newline="", encoding="utf-8") as handle:
        reader = csv.DictReader(handle)
        for row in reader:
            key = (int(row["tail"]), int(row["head"]))
            flows[key] = float(row["flow"])
    return flows


def load_reference_flows(path: Path) -> dict[tuple[int, int], float]:
    flows: dict[tuple[int, int], float] = {}
    with path.open("r", newline="", encoding="utf-8") as handle:
        reader = csv.DictReader(handle)
        for row in reader:
            tail_key = "tail" if "tail" in row else "From"
            head_key = "head" if "head" in row else "To"
            flow_key = "flow" if "flow" in row else "Flow"
            key = (int(row[tail_key]), int(row[head_key]))
            flows[key] = float(row[flow_key])
    return flows


def paired_arrays(
    ita_flows: dict[tuple[int, int], float], reference_flows: dict[tuple[int, int], float]
) -> tuple[np.ndarray, np.ndarray]:
    keys = sorted(set(ita_flows) & set(reference_flows))
    x = np.array([reference_flows[key] for key in keys], dtype=np.float64)
    y = np.array([ita_flows[key] for key in keys], dtype=np.float64)
    return x, y


def regression_stats(x: np.ndarray, y: np.ndarray) -> tuple[float, float, float]:
    slope, intercept = np.polyfit(x, y, deg=1)
    y_hat = slope * x + intercept
    ss_res = np.sum((y - y_hat) ** 2)
    ss_tot = np.sum((y - y.mean()) ** 2)
    r_squared = 1.0 if ss_tot == 0 else 1.0 - ss_res / ss_tot
    return slope, intercept, r_squared


def format_equation(slope: float, intercept: float, r_squared: float) -> str:
    sign = "+" if intercept >= 0 else "-"
    return (
        f"y = {slope:.4f}x {sign} {abs(intercept):.4f}\n"
        f"$R^2$ = {r_squared:.4f}"
    )


def add_scatter(ax: plt.Axes, x: np.ndarray, y: np.ndarray, title: str, ref_label: str) -> dict[str, float]:
    slope, intercept, r_squared = regression_stats(x, y)
    xy_max = float(max(np.max(x), np.max(y)))
    line_x = np.linspace(0.0, xy_max, 200)
    line_y = slope * line_x + intercept

    ax.scatter(x, y, s=8, alpha=0.22, color="#1f77b4", edgecolors="none", rasterized=True)
    ax.plot(line_x, line_x, linestyle="--", linewidth=1.2, color="#7f7f7f", label="y = x")
    ax.plot(line_x, line_y, linewidth=1.6, color="#d62728", label="Linear fit")
    ax.set_title(title, fontsize=11, fontweight="bold")
    ax.set_xlabel(f"{ref_label} flow")
    ax.set_ylabel("ITA flow")
    ax.grid(True, alpha=0.25)
    ax.legend(loc="lower right", fontsize=8)
    ax.text(
        0.03,
        0.97,
        format_equation(slope, intercept, r_squared),
        transform=ax.transAxes,
        va="top",
        ha="left",
        fontsize=9,
        bbox={"boxstyle": "round,pad=0.35", "facecolor": "white", "alpha": 0.9, "edgecolor": "#cccccc"},
    )
    return {
        "points": int(x.size),
        "slope": float(slope),
        "intercept": float(intercept),
        "r_squared": float(r_squared),
    }


def save_dataset_figure(spec: DatasetSpec) -> list[dict[str, float | str]]:
    ita = load_ita_flows(spec.ita_flows)
    sue = load_reference_flows(spec.sue_reference)
    ue = load_reference_flows(spec.ue_reference)
    pairs = [
        ("SUE", sue),
        ("UE", ue),
    ]

    fig, axes = plt.subplots(1, 2, figsize=(14, 6), constrained_layout=True)
    fig.suptitle(f"{spec.name}: ITA vs reference flows", fontsize=14, fontweight="bold")

    rows: list[dict[str, float | str]] = []
    for ax, (label, reference) in zip(axes, pairs):
        x, y = paired_arrays(ita, reference)
        stats = add_scatter(ax, x, y, f"{spec.name} vs {label}", label)
        rows.append({"dataset": spec.name, "reference": label, **stats})

    out_path = OUTPUT_DIR / f"{spec.name.lower().replace('-', '_')}_scatter.png"
    fig.savefig(out_path, dpi=220, bbox_inches="tight")
    plt.close(fig)
    return rows


def save_combined_figure(all_pairs: list[tuple[str, str, np.ndarray, np.ndarray]]) -> None:
    fig, axes = plt.subplots(4, 2, figsize=(14, 24), constrained_layout=True)
    fig.suptitle("ITA flow vs UE / SUE reference flows", fontsize=16, fontweight="bold")
    for ax, (dataset_name, reference_name, x, y) in zip(axes.flat, all_pairs):
        add_scatter(ax, x, y, f"{dataset_name} vs {reference_name}", reference_name)
    out_path = OUTPUT_DIR / "all_datasets_scatter.png"
    fig.savefig(out_path, dpi=220, bbox_inches="tight")
    plt.close(fig)


def write_summary(rows: list[dict[str, float | str]]) -> None:
    out_path = OUTPUT_DIR / "regression_summary.csv"
    with out_path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=["dataset", "reference", "points", "slope", "intercept", "r_squared"],
        )
        writer.writeheader()
        writer.writerows(rows)


def main() -> None:
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    summary_rows: list[dict[str, float | str]] = []
    combined_pairs: list[tuple[str, str, np.ndarray, np.ndarray]] = []

    for spec in DATASETS:
        summary_rows.extend(save_dataset_figure(spec))
        ita = load_ita_flows(spec.ita_flows)
        sue = load_reference_flows(spec.sue_reference)
        ue = load_reference_flows(spec.ue_reference)
        combined_pairs.append((spec.name, "SUE", *paired_arrays(ita, sue)))
        combined_pairs.append((spec.name, "UE", *paired_arrays(ita, ue)))

    save_combined_figure(combined_pairs)
    write_summary(summary_rows)
    print(f"Saved plots to {OUTPUT_DIR}")


if __name__ == "__main__":
    main()
