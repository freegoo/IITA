from __future__ import annotations

import csv
import json
from dataclasses import asdict, dataclass
from pathlib import Path

import matplotlib
import numpy as np

matplotlib.use("Agg")
import matplotlib.pyplot as plt


ROOT = Path(__file__).resolve().parents[1]
OUTPUT_DIR = ROOT / "output" / "scatter_plots" / "ue_vs_ita"


@dataclass(frozen=True)
class DatasetSpec:
    name: str
    output_dir: Path
    ue_reference: Path


@dataclass(frozen=True)
class FitStats:
    points: int
    slope: float
    intercept: float
    r_squared: float
    pearson_r: float
    rmse: float
    mae: float


DATASETS = [
    DatasetSpec(
        name="Anaheim",
        output_dir=ROOT / "output" / "datasets" / "Anaheim",
        ue_reference=ROOT / "Datasets" / "Anaheim" / "UE.csv",
    ),
    DatasetSpec(
        name="Chicago-Sketch",
        output_dir=ROOT / "output" / "datasets" / "Chicago-Sketch",
        ue_reference=ROOT / "Datasets" / "Chicago-Sketch" / "UE.csv",
    ),
    DatasetSpec(
        name="Philadelphia",
        output_dir=ROOT / "output" / "datasets" / "Philadelphia",
        ue_reference=ROOT / "Datasets" / "Philadelphia" / "UE.csv",
    ),
    DatasetSpec(
        name="chicago-regional",
        output_dir=ROOT / "output" / "datasets" / "chicago-regional",
        ue_reference=ROOT / "Datasets" / "chicago-regional" / "UE.csv",
    ),
]


def safe_name(name: str) -> str:
    return name.lower().replace("-", "_")


def load_ita_flows(path: Path) -> dict[tuple[int, int], float]:
    flows: dict[tuple[int, int], float] = {}
    with path.open("r", newline="", encoding="utf-8") as handle:
        reader = csv.DictReader(handle)
        for row in reader:
            flows[(int(row["tail"]), int(row["head"]))] = float(row["flow"])
    return flows


def load_reference_flows(path: Path) -> dict[tuple[int, int], float]:
    flows: dict[tuple[int, int], float] = {}
    with path.open("r", newline="", encoding="utf-8") as handle:
        reader = csv.DictReader(handle)
        for row in reader:
            tail_key = "tail" if "tail" in row else "From"
            head_key = "head" if "head" in row else "To"
            flow_key = "flow" if "flow" in row else "Flow"
            flows[(int(row[tail_key]), int(row[head_key]))] = float(row[flow_key])
    return flows


def paired_arrays(
    ita_flows: dict[tuple[int, int], float], ue_flows: dict[tuple[int, int], float]
) -> tuple[np.ndarray, np.ndarray]:
    keys = sorted(set(ita_flows) & set(ue_flows))
    if not keys:
        raise RuntimeError("No overlapping links between ITA flows and UE reference.")
    x = np.array([ue_flows[key] for key in keys], dtype=np.float64)
    y = np.array([ita_flows[key] for key in keys], dtype=np.float64)
    return x, y


def compute_fit_stats(x: np.ndarray, y: np.ndarray) -> FitStats:
    if x.size == 0:
        raise RuntimeError("Cannot fit empty arrays.")

    if np.allclose(x, x[0]):
        slope = 0.0
        intercept = float(y.mean())
        y_hat = np.full_like(y, intercept)
    else:
        slope, intercept = np.polyfit(x, y, deg=1)
        y_hat = slope * x + intercept

    ss_res = float(np.sum((y - y_hat) ** 2))
    ss_tot = float(np.sum((y - y.mean()) ** 2))
    r_squared = 1.0 if ss_tot == 0.0 else 1.0 - ss_res / ss_tot
    rmse = float(np.sqrt(np.mean((y - x) ** 2)))
    mae = float(np.mean(np.abs(y - x)))

    std_x = float(np.std(x))
    std_y = float(np.std(y))
    if std_x == 0.0 or std_y == 0.0:
        pearson_r = 1.0 if np.allclose(x, y) else 0.0
    else:
        pearson_r = float(np.corrcoef(x, y)[0, 1])

    return FitStats(
        points=int(x.size),
        slope=float(slope),
        intercept=float(intercept),
        r_squared=float(r_squared),
        pearson_r=pearson_r,
        rmse=rmse,
        mae=mae,
    )


def annotation_text(stats: FitStats) -> str:
    sign = "+" if stats.intercept >= 0 else "-"
    return "\n".join(
        [
            f"y = {stats.slope:.4f}x {sign} {abs(stats.intercept):.4f}",
            f"R^2 = {stats.r_squared:.4f}",
            f"Pearson r = {stats.pearson_r:.4f}",
            f"RMSE = {stats.rmse:.2f}",
            f"MAE = {stats.mae:.2f}",
            f"n = {stats.points}",
        ]
    )


def save_dataset_scatter(spec: DatasetSpec) -> dict[str, float | int | str]:
    ita_path = spec.output_dir / "flows.csv"
    ita_flows = load_ita_flows(ita_path)
    ue_flows = load_reference_flows(spec.ue_reference)
    x, y = paired_arrays(ita_flows, ue_flows)
    stats = compute_fit_stats(x, y)

    fig, ax = plt.subplots(figsize=(8.5, 7.0), constrained_layout=True)
    xy_max = float(max(np.max(x), np.max(y)))
    line_x = np.linspace(0.0, xy_max, 200)
    line_y = stats.slope * line_x + stats.intercept

    ax.scatter(x, y, s=8, alpha=0.24, color="#1f77b4", edgecolors="none", rasterized=True)
    ax.plot(line_x, line_x, linestyle="--", linewidth=1.2, color="#7f7f7f", label="y = x")
    ax.plot(line_x, line_y, linewidth=1.6, color="#d62728", label="Linear fit")
    ax.set_title(f"{spec.name}: ITA flow vs UE flow", fontsize=13, fontweight="bold")
    ax.set_xlabel("UE flow")
    ax.set_ylabel("ITA flow")
    ax.grid(True, alpha=0.25)
    ax.legend(loc="lower right", fontsize=9)
    ax.text(
        0.03,
        0.97,
        annotation_text(stats),
        transform=ax.transAxes,
        va="top",
        ha="left",
        fontsize=9,
        bbox={"boxstyle": "round,pad=0.35", "facecolor": "white", "alpha": 0.92, "edgecolor": "#cccccc"},
    )

    png_path = OUTPUT_DIR / f"{safe_name(spec.name)}_ue_scatter.png"
    fig.savefig(png_path, dpi=220, bbox_inches="tight")
    plt.close(fig)

    summary = {
        "dataset": spec.name,
        "ita_flows": str(ita_path.relative_to(ROOT)),
        "ue_reference": str(spec.ue_reference.relative_to(ROOT)),
        "plot": str(png_path.relative_to(ROOT)),
        **asdict(stats),
    }

    json_path = OUTPUT_DIR / f"{safe_name(spec.name)}_ue_fit.json"
    with json_path.open("w", encoding="utf-8") as handle:
        json.dump(summary, handle, indent=2, ensure_ascii=False)

    return summary


def save_combined_figure(rows: list[dict[str, float | int | str]]) -> None:
    fig, axes = plt.subplots(2, 2, figsize=(14, 11), constrained_layout=True)
    fig.suptitle("ITA flow vs UE flow across datasets", fontsize=16, fontweight="bold")

    for ax, spec in zip(axes.flat, DATASETS):
        ita_flows = load_ita_flows(spec.output_dir / "flows.csv")
        ue_flows = load_reference_flows(spec.ue_reference)
        x, y = paired_arrays(ita_flows, ue_flows)
        stats = compute_fit_stats(x, y)
        xy_max = float(max(np.max(x), np.max(y)))
        line_x = np.linspace(0.0, xy_max, 200)
        line_y = stats.slope * line_x + stats.intercept

        ax.scatter(x, y, s=5, alpha=0.20, color="#1f77b4", edgecolors="none", rasterized=True)
        ax.plot(line_x, line_x, linestyle="--", linewidth=1.0, color="#7f7f7f")
        ax.plot(line_x, line_y, linewidth=1.4, color="#d62728")
        ax.set_title(spec.name, fontsize=11, fontweight="bold")
        ax.set_xlabel("UE flow")
        ax.set_ylabel("ITA flow")
        ax.grid(True, alpha=0.25)
        ax.text(
            0.03,
            0.97,
            f"R^2 = {stats.r_squared:.4f}\nRMSE = {stats.rmse:.2f}",
            transform=ax.transAxes,
            va="top",
            ha="left",
            fontsize=8,
            bbox={"boxstyle": "round,pad=0.25", "facecolor": "white", "alpha": 0.90, "edgecolor": "#cccccc"},
        )

    out_path = OUTPUT_DIR / "all_datasets_ue_scatter.png"
    fig.savefig(out_path, dpi=220, bbox_inches="tight")
    plt.close(fig)


def write_summary(rows: list[dict[str, float | int | str]]) -> None:
    csv_path = OUTPUT_DIR / "ue_fit_summary.csv"
    with csv_path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=[
                "dataset",
                "points",
                "slope",
                "intercept",
                "r_squared",
                "pearson_r",
                "rmse",
                "mae",
                "ita_flows",
                "ue_reference",
                "plot",
            ],
        )
        writer.writeheader()
        writer.writerows(rows)

    json_path = OUTPUT_DIR / "ue_fit_summary.json"
    with json_path.open("w", encoding="utf-8") as handle:
        json.dump(rows, handle, indent=2, ensure_ascii=False)


def main() -> None:
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)

    rows = [save_dataset_scatter(spec) for spec in DATASETS]
    save_combined_figure(rows)
    write_summary(rows)

    print(f"Saved UE scatter plots to {OUTPUT_DIR}")
    for row in rows:
        print(
            f"{row['dataset']}: R^2={row['r_squared']:.4f}, "
            f"Pearson r={row['pearson_r']:.4f}, RMSE={row['rmse']:.2f}, MAE={row['mae']:.2f}"
        )


if __name__ == "__main__":
    main()
