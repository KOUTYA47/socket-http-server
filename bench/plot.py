# bench/results/*.csv からスループットと所要時間のグラフを作る
# 使い方: python bench/plot.py
import pandas as pd
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from pathlib import Path

results = Path(__file__).parent / "results"
files = {
    "fork": results / "fork.csv",
    "thread": results / "thread.csv",
    "select": results / "select.csv",
    "go": results / "go.csv",
}
markers = {"fork": "o", "thread": "D", "select": "s", "go": "^"}

raw = {}
stats = {}
for key, path in files.items():
    df = pd.read_csv(path)
    df["success"] = df["Iterations"] * (1.0 - df["error_rate"])
    df["throughput"] = df["success"] / df["total_time"]
    raw[key] = df
    stats[key] = df.groupby("Iterations").agg(
        mean_time=("total_time", "mean"),
        std_time=("total_time", "std"),
        mean_tp=("throughput", "mean"),
        std_tp=("throughput", "std"),
        mean_err=("error_rate", "mean"),
    ).sort_index()


def plot_with_error(mean_col, std_col, ylabel, title, outfn):
    fig, ax = plt.subplots(figsize=(6, 4))
    for key in files.keys():
        grp = stats[key]
        x = grp.index
        y = grp[mean_col]
        yerr = grp[std_col].fillna(0)
        # ±1σ の塗りつぶし
        ax.fill_between(x, y - yerr, y + yerr, alpha=0.2)
        ax.plot(x, y, marker=markers[key], linewidth=2, label=key)
    ax.set_xscale("log")
    ax.set_xlabel("concurrent clients")
    ax.set_ylabel(ylabel)
    ax.set_title(title)
    ax.grid(color="gray", linestyle="--", linewidth=0.5, alpha=0.5)
    ax.legend()
    plt.tight_layout()
    fig.savefig(outfn, dpi=150)
    plt.close(fig)


plot_with_error("mean_tp", "std_tp", "throughput [req/s]", "Throughput", results / "throughput.png")
plot_with_error("mean_time", "std_time", "total time [s]", "Time to finish all requests", results / "time.png")

# 表にして出す（README 用）
table = pd.DataFrame({k: stats[k]["mean_tp"].round(0) for k in files})
err = pd.DataFrame({k: stats[k]["mean_err"] for k in files})
print("throughput [req/s]")
print(table.to_string())
print("\nerror rate")
print(err.to_string())
