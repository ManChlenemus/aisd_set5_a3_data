import argparse
import csv
from collections import defaultdict


def read_stream_results(path):
    rows = []
    with open(path, newline='', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for row in reader:
            rows.append({
                'stream_id': int(row['stream_id']),
                'step_index': int(row['step_index']),
                'prefix_size': int(row['prefix_size']),
                'exact': int(row['exact']),
                'estimate': float(row.get('estimate', 0.0)),
                'estimate_improved': float(row.get('estimate_improved', 0.0)),
            })
    return rows


def read_stats(path):
    rows = []
    with open(path, newline='', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for row in reader:
            rows.append({
                'step_index': int(row['step_index']),
                'prefix_size': int(row['prefix_size']),
                'mean_estimate': float(row['mean_estimate']),
                'std_estimate': float(row['std_estimate']),
                'mean_exact': float(row['mean_exact']),
            })
    return rows


def plot_graphs(stream_csv, stats_csv, stream_id, out1, out2, show, improved=False):
    try:
        import matplotlib.pyplot as plt
    except Exception as e:
        raise SystemExit(
            "matplotlib is required. Install with: pip install matplotlib\n" + str(e)
        )

    stream_rows = read_stream_results(stream_csv)
    stats_rows = read_stats(stats_csv)

    by_stream = defaultdict(list)
    for r in stream_rows:
        by_stream[r['stream_id']].append(r)

    if stream_id not in by_stream:
        raise SystemExit(f"stream_id {stream_id} not found in {stream_csv}")

    srows = sorted(by_stream[stream_id], key=lambda x: x['step_index'])
    x = [r['prefix_size'] for r in srows]
    y_exact = [r['exact'] for r in srows]
    y_est = [r['estimate_improved'] if improved else r['estimate'] for r in srows]

    plt.figure(figsize=(8, 5))
    plt.plot(x, y_exact, label='Exact F0', linewidth=2)
    plt.plot(x, y_est, label='HLL estimate' + (' (improved)' if improved else ''), linewidth=2)
    plt.xlabel('Processed items (prefix size)')
    plt.ylabel('Unique count')
    plt.title(f'Graph 1: Stream {stream_id}' + (' (improved)' if improved else ''))
    plt.legend()
    plt.grid(True, alpha=0.3)
    plt.tight_layout()
    plt.savefig(out1, dpi=160)

    stats_rows = sorted(stats_rows, key=lambda x: x['step_index'])
    xs = [r['prefix_size'] for r in stats_rows]
    mean = [r['mean_estimate'] for r in stats_rows]
    std = [r['std_estimate'] for r in stats_rows]

    upper = [m + s for m, s in zip(mean, std)]
    lower = [m - s for m, s in zip(mean, std)]

    plt.figure(figsize=(8, 5))
    plt.plot(xs, mean, label='E(Nt)', linewidth=2)
    plt.fill_between(xs, lower, upper, alpha=0.2, label='E(Nt) +/- sigma')
    plt.xlabel('Processed items (prefix size)')
    plt.ylabel('Estimated unique count')
    plt.title('Graph 2: Mean and Std Dev' + (' (improved)' if improved else ''))
    plt.legend()
    plt.grid(True, alpha=0.3)
    plt.tight_layout()
    plt.savefig(out2, dpi=160)

    if show:
        plt.show()


def main():
    parser = argparse.ArgumentParser(description='Plot HyperLogLog results')
    parser.add_argument('--stream-csv', default='stream_results.csv')
    parser.add_argument('--stats-csv', default='stats.csv')
    parser.add_argument('--stream-id', type=int, default=0)
    parser.add_argument('--out1', default='graph1.png')
    parser.add_argument('--out2', default='graph2.png')
    parser.add_argument('--show', action='store_true')
    parser.add_argument('--improved', action='store_true', help='Use improved CSVs and fields')
    args = parser.parse_args()

    plot_graphs(args.stream_csv, args.stats_csv, args.stream_id, args.out1, args.out2, args.show, args.improved)


if __name__ == '__main__':
    main()
