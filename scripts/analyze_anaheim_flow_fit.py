from __future__ import annotations

import csv
import json
import math
from dataclasses import asdict, dataclass
from pathlib import Path

import matplotlib
import numpy as np

matplotlib.use("Agg")
import matplotlib.pyplot as plt


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_PRED = ROOT / "output" / "Anaheim-fit" / "flows.csv"
DEFAULT_REF = ROOT / "Datasets" / "Anaheim" / "Anaheim_flow.tntp"
DEFAULT_OUT_DIR = ROOT / "output" / "Anaheim-fit"


@dataclass(frozen=True)
class FitStats:
    points: int
    slope: float
    intercept: float
    r_squared: float
    pearson_r: float
    rmse: float
    mae: float
    mean_bias: float
    mape_percent: float


def load_predicted_flows(path: Path) -> dict[tuple[int, int], float]:
    flows: dict[tuple[int, int], float] = {}
    with path.open("r", newline="", encoding="utf-8") as handle:
        reader = csv.DictReader(handle)
        for row in reader:
            flows[(int(row["tail"]), int(row["head"]))] = float(row["flow"])
    return flows


def load_reference_flows(path: Path) -> dict[tuple[int, int], float]:
    flows: dict[tuple[int, int], float] = {}
    with path.open("r", encoding="utf-8") as handle:
        for line in handle:
            stripped = line.strip()
            if not stripped:
                continue
            parts = stripped.split()
            if len(parts) < 4:
                continue
            try:
                tail = int(parts[0])
                head = int(parts[1])
                volume = float(parts[2])
            except ValueError:
                continue
            flows[(tail, head)] = volume
    return flows


def paired_arrays(
    predicted: dict[tuple[int, int], float], reference: dict[tuple[int, int], float]
) -> tuple[list[tuple[int, int]], np.ndarray, np.ndarray]:
    keys = sorted(set(predicted) & set(reference))
    x = np.array([reference[key] for key in keys], dtype=np.float64)
    y = np.array([predicted[key] for key in keys], dtype=np.float64)
    return keys, x, y


def compute_fit_stats(x: np.ndarray, y: np.ndarray) -> FitStats:
    slope, intercept = np.polyfit(x, y, deg=1)
    y_hat = slope * x + intercept
    residual = y - x
    fit_residual = y - y_hat
    ss_res = float(np.sum(fit_residual**2))
    ss_tot = float(np.sum((y - y.mean()) ** 2))
    r_squared = 1.0 if ss_tot == 0.0 else 1.0 - ss_res / ss_tot
    pearson_r = float(np.corrcoef(x, y)[0, 1]) if x.size > 1 else 1.0
    rmse = float(np.sqrt(np.mean(residual**2)))
    mae = float(np.mean(np.abs(residual)))
    mean_bias = float(np.mean(residual))
    positive_mask = x > 0.0
    if np.any(positive_mask):
        mape_percent = float(np.mean(np.abs(residual[positive_mask]) / x[positive_mask]) * 100.0)
    else:
        mape_percent = 0.0
    return FitStats(
        points=int(x.size),
        slope=float(slope),
        intercept=float(intercept),
        r_squared=float(r_squared),
        pearson_r=pearson_r,
        rmse=rmse,
        mae=mae,
        mean_bias=mean_bias,
        mape_percent=mape_percent,
    )


def save_scatter_plot(x: np.ndarray, y: np.ndarray, stats: FitStats, out_path: Path) -> None:
    fig, ax = plt.subplots(figsize=(8, 8), constrained_layout=True)
    xy_max = float(max(np.max(x), np.max(y)))
    line_x = np.linspace(0.0, xy_max, 256)
    line_y = stats.slope * line_x + stats.intercept

    ax.scatter(x, y, s=12, alpha=0.35, color="#1f77b4", edgecolors="none", rasterized=True)
    ax.plot(line_x, line_x, linestyle="--", linewidth=1.3, color="#7f7f7f", label="y = x")
    ax.plot(line_x, line_y, linewidth=1.8, color="#d62728", label="Linear fit")
    ax.set_title("Anaheim Predicted Flow vs Anaheim_flow.tntp Volume", fontsize=13, fontweight="bold")
    ax.set_xlabel("Reference flow (Anaheim_flow.tntp Volume)")
    ax.set_ylabel("Predicted integer flow")
    ax.grid(True, alpha=0.25)
    ax.legend(loc="lower right")
    ax.text(
        0.03,
        0.97,
        (
            f"y = {stats.slope:.4f}x "
            f"{'+' if stats.intercept >= 0 else '-'} {abs(stats.intercept):.4f}\n"
            f"R^2 = {stats.r_squared:.6f}\n"
            f"Pearson r = {stats.pearson_r:.6f}\n"
            f"RMSE = {stats.rmse:.4f}"
        ),
        transform=ax.transAxes,
        va="top",
        ha="left",
        fontsize=10,
        bbox={"boxstyle": "round,pad=0.35", "facecolor": "white", "alpha": 0.9, "edgecolor": "#cccccc"},
    )
    fig.savefig(out_path, dpi=220, bbox_inches="tight")
    plt.close(fig)


def write_pairs_csv(
    keys: list[tuple[int, int]],
    x: np.ndarray,
    y: np.ndarray,
    out_path: Path,
) -> None:
    with out_path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(["tail", "head", "reference_flow", "predicted_flow", "error"])
        for (tail, head), ref_flow, pred_flow in zip(keys, x, y):
            writer.writerow([tail, head, ref_flow, pred_flow, pred_flow - ref_flow])


def write_summary(stats: FitStats, out_path: Path) -> None:
    payload = asdict(stats)
    payload["goodness_of_fit"] = {
        "r_squared_interpretation": "Closer to 1 indicates stronger linear agreement.",
        "pearson_r_interpretation": "Closer to 1 indicates stronger positive correlation.",
    }
    out_path.write_text(json.dumps(payload, indent=2), encoding="utf-8")


def main() -> None:
    predicted = load_predicted_flows(DEFAULT_PRED)
    reference = load_reference_flows(DEFAULT_REF)
    keys, x, y = paired_arrays(predicted, reference)
    if x.size == 0:
        raise RuntimeError("No overlapping links between predicted and reference flows.")

    stats = compute_fit_stats(x, y)
    DEFAULT_OUT_DIR.mkdir(parents=True, exist_ok=True)
    save_scatter_plot(x, y, stats, DEFAULT_OUT_DIR / "anaheim_flow_scatter.png")
    write_pairs_csv(keys, x, y, DEFAULT_OUT_DIR / "anaheim_flow_pairs.csv")
    write_summary(stats, DEFAULT_OUT_DIR / "anaheim_flow_fit.json")

    print(f"points={stats.points}")
    print(f"slope={stats.slope:.8f}")
    print(f"intercept={stats.intercept:.8f}")
    print(f"r_squared={stats.r_squared:.8f}")
    print(f"pearson_r={stats.pearson_r:.8f}")
    print(f"rmse={stats.rmse:.8f}")
    print(f"mae={stats.mae:.8f}")
    print(f"mean_bias={stats.mean_bias:.8f}")
    print(f"mape_percent={stats.mape_percent:.8f}")


if __name__ == "__main__":
    main()
