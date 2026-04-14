from __future__ import annotations

import csv
import json
import math
from dataclasses import asdict, dataclass
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_PRED = ROOT / "output" / "datasets" / "Anaheim" / "flows.csv"
DEFAULT_REF = ROOT / "Datasets" / "Anaheim" / "Anaheim_flow.tntp"
DEFAULT_OUT_DIR = ROOT / "output" / "datasets" / "Anaheim"

SVG_WIDTH = 900
SVG_HEIGHT = 900
MARGIN_LEFT = 90
MARGIN_RIGHT = 30
MARGIN_TOP = 40
MARGIN_BOTTOM = 90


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
            parts = line.strip().split()
            if len(parts) < 3:
                continue
            try:
                tail = int(parts[0])
                head = int(parts[1])
                volume = float(parts[2])
            except ValueError:
                continue
            flows[(tail, head)] = volume
    return flows


def paired_rows(
    predicted: dict[tuple[int, int], float],
    reference: dict[tuple[int, int], float],
) -> list[tuple[tuple[int, int], float, float]]:
    keys = sorted(set(predicted) & set(reference))
    return [(key, reference[key], predicted[key]) for key in keys]


def mean(values: list[float]) -> float:
    return sum(values) / max(1, len(values))


def compute_fit_stats(reference_values: list[float], predicted_values: list[float]) -> FitStats:
    x = reference_values
    y = predicted_values
    n = len(x)
    if n == 0:
        raise RuntimeError("No overlapping links between predicted and reference flows.")

    x_mean = mean(x)
    y_mean = mean(y)
    sxx = sum((value - x_mean) ** 2 for value in x)
    syy = sum((value - y_mean) ** 2 for value in y)
    sxy = sum((xv - x_mean) * (yv - y_mean) for xv, yv in zip(x, y))

    slope = 0.0 if abs(sxx) <= 1e-12 else sxy / sxx
    intercept = y_mean - slope * x_mean
    fitted = [slope * xv + intercept for xv in x]
    fit_residuals = [yv - yhat for yv, yhat in zip(y, fitted)]
    identity_residuals = [yv - xv for xv, yv in zip(x, y)]
    ss_res = sum(res * res for res in fit_residuals)
    ss_tot = syy
    r_squared = 1.0 if abs(ss_tot) <= 1e-12 else 1.0 - ss_res / ss_tot
    pearson_r = 1.0 if abs(sxx) <= 1e-12 or abs(syy) <= 1e-12 else sxy / math.sqrt(sxx * syy)
    rmse = math.sqrt(mean([res * res for res in identity_residuals]))
    mae = mean([abs(res) for res in identity_residuals])
    mean_bias = mean(identity_residuals)
    positive_errors = [abs(yv - xv) / xv for xv, yv in zip(x, y) if xv > 0.0]
    mape_percent = 100.0 * mean(positive_errors) if positive_errors else 0.0

    return FitStats(
        points=n,
        slope=slope,
        intercept=intercept,
        r_squared=r_squared,
        pearson_r=pearson_r,
        rmse=rmse,
        mae=mae,
        mean_bias=mean_bias,
        mape_percent=mape_percent,
    )


def save_scatter_plot(reference_values: list[float], predicted_values: list[float], stats: FitStats, out_path: Path) -> None:
    plot_width = SVG_WIDTH - MARGIN_LEFT - MARGIN_RIGHT
    plot_height = SVG_HEIGHT - MARGIN_TOP - MARGIN_BOTTOM
    max_value = max(max(reference_values), max(predicted_values), 1.0)
    axis_max = max_value * 1.05

    def scale_x(value: float) -> float:
        return MARGIN_LEFT + (value / axis_max) * plot_width

    def scale_y(value: float) -> float:
        return SVG_HEIGHT - MARGIN_BOTTOM - (value / axis_max) * plot_height

    ticks = 5
    grid_lines: list[str] = []
    labels: list[str] = []
    for idx in range(ticks + 1):
        value = axis_max * idx / ticks
        x = scale_x(value)
        y = scale_y(value)
        grid_lines.append(
            f'<line x1="{x:.2f}" y1="{MARGIN_TOP}" x2="{x:.2f}" y2="{SVG_HEIGHT - MARGIN_BOTTOM}" '
            'stroke="#e3e3e3" stroke-width="1" />'
        )
        grid_lines.append(
            f'<line x1="{MARGIN_LEFT}" y1="{y:.2f}" x2="{SVG_WIDTH - MARGIN_RIGHT}" y2="{y:.2f}" '
            'stroke="#e3e3e3" stroke-width="1" />'
        )
        labels.append(
            f'<text x="{x:.2f}" y="{SVG_HEIGHT - MARGIN_BOTTOM + 24}" text-anchor="middle" '
            f'font-size="12" fill="#444">{value:.0f}</text>'
        )
        labels.append(
            f'<text x="{MARGIN_LEFT - 12}" y="{y + 4:.2f}" text-anchor="end" '
            f'font-size="12" fill="#444">{value:.0f}</text>'
        )

    points = [
        f'<circle cx="{scale_x(xv):.2f}" cy="{scale_y(yv):.2f}" r="2.2" fill="#1f77b4" fill-opacity="0.35" />'
        for xv, yv in zip(reference_values, predicted_values)
    ]

    line_x0 = 0.0
    line_x1 = axis_max
    identity = (
        f'<line x1="{scale_x(line_x0):.2f}" y1="{scale_y(line_x0):.2f}" '
        f'x2="{scale_x(line_x1):.2f}" y2="{scale_y(line_x1):.2f}" '
        'stroke="#7f7f7f" stroke-width="2" stroke-dasharray="8 6" />'
    )
    fit_y0 = stats.slope * line_x0 + stats.intercept
    fit_y1 = stats.slope * line_x1 + stats.intercept
    fit_line = (
        f'<line x1="{scale_x(line_x0):.2f}" y1="{scale_y(fit_y0):.2f}" '
        f'x2="{scale_x(line_x1):.2f}" y2="{scale_y(fit_y1):.2f}" '
        'stroke="#d62728" stroke-width="2.5" />'
    )

    annotation = (
        f"y = {stats.slope:.4f}x {'+' if stats.intercept >= 0 else '-'} {abs(stats.intercept):.4f}\\n"
        f"R^2 = {stats.r_squared:.6f}\\n"
        f"Pearson r = {stats.pearson_r:.6f}\\n"
        f"RMSE = {stats.rmse:.4f}"
    )
    annotation_lines = annotation.split("\\n")
    annotation_svg = []
    base_x = MARGIN_LEFT + 22
    base_y = MARGIN_TOP + 28
    annotation_svg.append(
        f'<rect x="{base_x - 12}" y="{base_y - 22}" width="270" height="{26 * len(annotation_lines) + 18}" '
        'fill="white" fill-opacity="0.92" stroke="#cccccc" rx="8" ry="8" />'
    )
    for idx, line in enumerate(annotation_lines):
        annotation_svg.append(
            f'<text x="{base_x}" y="{base_y + idx * 24}" font-size="15" fill="#222">{line}</text>'
        )

    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" width="{SVG_WIDTH}" height="{SVG_HEIGHT}" viewBox="0 0 {SVG_WIDTH} {SVG_HEIGHT}">
  <rect width="100%" height="100%" fill="white" />
  <text x="{SVG_WIDTH / 2:.2f}" y="26" text-anchor="middle" font-size="22" font-weight="700" fill="#222">
    Anaheim assigned flow vs Anaheim_flow.tntp volume
  </text>
  {''.join(grid_lines)}
  <line x1="{MARGIN_LEFT}" y1="{SVG_HEIGHT - MARGIN_BOTTOM}" x2="{SVG_WIDTH - MARGIN_RIGHT}" y2="{SVG_HEIGHT - MARGIN_BOTTOM}" stroke="#222" stroke-width="2" />
  <line x1="{MARGIN_LEFT}" y1="{MARGIN_TOP}" x2="{MARGIN_LEFT}" y2="{SVG_HEIGHT - MARGIN_BOTTOM}" stroke="#222" stroke-width="2" />
  {''.join(labels)}
  {identity}
  {fit_line}
  {''.join(points)}
  {''.join(annotation_svg)}
  <text x="{SVG_WIDTH / 2:.2f}" y="{SVG_HEIGHT - 28}" text-anchor="middle" font-size="16" fill="#222">
    Reference flow (Datasets/Anaheim/Anaheim_flow.tntp Volume)
  </text>
  <text x="26" y="{SVG_HEIGHT / 2:.2f}" text-anchor="middle" font-size="16" fill="#222"
        transform="rotate(-90 26 {SVG_HEIGHT / 2:.2f})">
    Assigned flow (output/datasets/Anaheim/flows.csv flow)
  </text>
</svg>
"""
    out_path.write_text(svg, encoding="utf-8")


def write_pairs_csv(rows: list[tuple[tuple[int, int], float, float]], out_path: Path) -> None:
    with out_path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(["tail", "head", "reference_flow", "predicted_flow", "error"])
        for (tail, head), ref_flow, pred_flow in rows:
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
    rows = paired_rows(predicted, reference)
    if not rows:
        raise RuntimeError("No overlapping links between predicted and reference flows.")

    reference_values = [ref_flow for _, ref_flow, _ in rows]
    predicted_values = [pred_flow for _, _, pred_flow in rows]
    stats = compute_fit_stats(reference_values, predicted_values)

    DEFAULT_OUT_DIR.mkdir(parents=True, exist_ok=True)
    save_scatter_plot(
        reference_values,
        predicted_values,
        stats,
        DEFAULT_OUT_DIR / "anaheim_flow_scatter.svg",
    )
    write_pairs_csv(rows, DEFAULT_OUT_DIR / "anaheim_flow_pairs.csv")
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
