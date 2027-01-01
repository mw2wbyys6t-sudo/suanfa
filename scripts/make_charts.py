#!/usr/bin/env python3
"""根据基准测试 CSV 生成 SVG 性能图表（写入 docs/images）。仅使用 Python 标准库。"""
import csv
import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BENCH_DIR = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "docs", "benchmark")
OUT_DIR = os.path.join(ROOT, "docs", "images")

COLORS = ["#0D9488", "#0284C7", "#EA580C", "#7C3AED", "#DB2777", "#059669"]
TEXT = "#1F2937"
MUTED = "#6B7280"
GRID = "#E5E7EB"
BG = "#FFFFFF"


def load(path):
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            try:
                r["n"] = float(r["n"])
                r["value"] = float(r["value"])
            except (ValueError, KeyError):
                continue
            rows.append(r)
    return rows


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def svg_header(w, h, title, subtitle=""):
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" font-family="Noto Sans CJK SC, Noto Sans SC, Microsoft YaHei, DejaVu Sans, sans-serif">',
        f'<rect width="100%" height="100%" fill="{BG}"/>',
        f'<text x="{w/2}" y="30" text-anchor="middle" font-size="18" font-weight="700" fill="{TEXT}">{esc(title)}</text>',
    ]
    if subtitle:
        parts.append(f'<text x="{w/2}" y="52" text-anchor="middle" font-size="12" fill="{MUTED}">{esc(subtitle)}</text>')
    return parts


def line_chart(path, title, subtitle, series, xlabel, ylabel, x_log=True, y_log=True, width=820, height=460, x_fmt=None, y_fmt=None):
    """series: [{name, points:[(x,y)], color}]"""
    L, R, T, B = 78, 190, 74, 62
    pw, ph = width - L - R, height - T - B
    xs = [p[0] for s in series for p in s["points"] if p[1] > 0]
    ys = [p[1] for s in series for p in s["points"] if p[1] > 0]
    if not xs:
        return
    xmin, xmax = min(xs), max(xs)
    ymin, ymax = min(ys), max(ys)
    if y_log:
        ymin = 10 ** math.floor(math.log10(ymin))
        ymax = 10 ** math.ceil(math.log10(ymax))
    else:
        ymin, ymax = 0, ymax * 1.15
    if x_log:
        xmin = 10 ** math.floor(math.log10(xmin))
        xmax = 10 ** math.ceil(math.log10(xmax))
    else:
        xmax = xmax * 1.1

    def sx(x):
        if x_log:
            return L + (math.log10(max(x, xmin)) - math.log10(xmin)) / (math.log10(xmax) - math.log10(xmin)) * pw
        return L + (x - xmin) / (xmax - xmin) * pw

    def sy(y):
        if y_log:
            y = max(y, ymin)
            return T + ph - (math.log10(y) - math.log10(ymin)) / (math.log10(ymax) - math.log10(ymin)) * ph
        return T + ph - (y - ymin) / (ymax - ymin) * ph

    out = svg_header(width, height, title, subtitle)
    # 网格与刻度
    def y_ticks():
        if y_log:
            lo, hi = int(math.log10(ymin)), int(math.log10(ymax))
            return [10.0 ** e for e in range(lo, hi + 1)]
        return [ymin + (ymax - ymin) * i / 4 for i in range(5)]

    for yv in y_ticks():
        yy = sy(yv)
        out.append(f'<line x1="{L}" y1="{yy:.1f}" x2="{L+pw}" y2="{yy:.1f}" stroke="{GRID}" stroke-width="1"/>')
        label = y_fmt(yv) if y_fmt else (f"{yv:.3g}")
        out.append(f'<text x="{L-10}" y="{yy+4:.1f}" text-anchor="end" font-size="11" fill="{MUTED}">{esc(label)}</text>')

    x_ticks = [p[0] for p in sorted({p for s in series for p in s["points"]}, key=lambda t: t[0])]
    seen = set()
    for xv in x_ticks:
        if xv in seen:
            continue
        seen.add(xv)
        xx = sx(xv)
        out.append(f'<line x1="{xx:.1f}" y1="{T}" x2="{xx:.1f}" y2="{T+ph}" stroke="{GRID}" stroke-width="1"/>')
        label = x_fmt(xv) if x_fmt else (f"{xv:.3g}")
        out.append(f'<text x="{xx:.1f}" y="{T+ph+20}" text-anchor="middle" font-size="11" fill="{MUTED}">{esc(label)}</text>')

    # 轴
    out.append(f'<line x1="{L}" y1="{T}" x2="{L}" y2="{T+ph}" stroke="#9CA3AF" stroke-width="1.2"/>')
    out.append(f'<line x1="{L}" y1="{T+ph}" x2="{L+pw}" y2="{T+ph}" stroke="#9CA3AF" stroke-width="1.2"/>')
    out.append(f'<text x="{L+pw/2}" y="{height-18}" text-anchor="middle" font-size="12" fill="{MUTED}">{esc(xlabel)}</text>')
    out.append(f'<text x="22" y="{T+ph/2}" text-anchor="middle" font-size="12" fill="{MUTED}" transform="rotate(-90 22 {T+ph/2})">{esc(ylabel)}</text>')

    # 折线
    for i, s in enumerate(series):
        pts = [(sx(x), sy(y)) for x, y in s["points"] if y > 0]
        pts.sort()
        if not pts:
            continue
        color = s.get("color", COLORS[i % len(COLORS)])
        poly = " ".join(f"{x:.1f},{y:.1f}" for x, y in pts)
        out.append(f'<polyline points="{poly}" fill="none" stroke="{color}" stroke-width="2.4" stroke-linejoin="round"/>')
        for x, y in pts:
            out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="4" fill="{color}" stroke="#fff" stroke-width="1.5"/>')

    # 图例
    lx = L + pw + 16
    for i, s in enumerate(series):
        color = s.get("color", COLORS[i % len(COLORS)])
        ly = T + 14 + i * 24
        out.append(f'<rect x="{lx}" y="{ly-9}" width="14" height="4" rx="2" fill="{color}"/>')
        out.append(f'<text x="{lx+20}" y="{ly-3}" font-size="12" fill="{TEXT}">{esc(s["name"])}</text>')
    out.append("</svg>")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("written", path)


def bar_chart(path, title, subtitle, categories, groups, ylabel, width=820, height=440, y_fmt=None):
    """groups: [{name, values:[...]}]"""
    L, R, T, B = 78, 190, 74, 66
    pw, ph = width - L - R, height - T - B
    vmax = max([v for g in groups for v in g["values"]] + [1e-9]) * 1.15
    out = svg_header(width, height, title, subtitle)
    for i in range(5):
        yv = vmax * i / 4
        yy = T + ph - ph * i / 4
        out.append(f'<line x1="{L}" y1="{yy:.1f}" x2="{L+pw}" y2="{yy:.1f}" stroke="{GRID}" stroke-width="1"/>')
        label = y_fmt(yv) if y_fmt else f"{yv:.3g}"
        out.append(f'<text x="{L-10}" y="{yy+4:.1f}" text-anchor="end" font-size="11" fill="{MUTED}">{esc(label)}</text>')
    out.append(f'<line x1="{L}" y1="{T}" x2="{L}" y2="{T+ph}" stroke="#9CA3AF" stroke-width="1.2"/>')
    out.append(f'<line x1="{L}" y1="{T+ph}" x2="{L+pw}" y2="{T+ph}" stroke="#9CA3AF" stroke-width="1.2"/>')
    out.append(f'<text x="22" y="{T+ph/2}" text-anchor="middle" font-size="12" fill="{MUTED}" transform="rotate(-90 22 {T+ph/2})">{esc(ylabel)}</text>')
    ncat = len(categories)
    ng = len(groups)
    group_w = pw / max(1, ncat)
    bar_w = group_w * 0.72 / max(1, ng)
    for ci, cat in enumerate(categories):
        gx = L + ci * group_w + group_w * 0.14
        for gi, g in enumerate(groups):
            v = g["values"][ci]
            h = ph * v / vmax
            color = g.get("color", COLORS[gi % len(COLORS)])
            x = gx + gi * bar_w
            y = T + ph - h
            out.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{bar_w-2:.1f}" height="{h:.1f}" rx="3" fill="{color}" opacity="0.88"/>')
            label = y_fmt(v) if y_fmt else f"{v:.3g}"
            fs = 10 if ng <= 3 else 9
            out.append(f'<text x="{x+bar_w/2:.1f}" y="{y-5:.1f}" text-anchor="middle" font-size="{fs}" fill="{TEXT}">{esc(label)}</text>')
        out.append(f'<text x="{L+ci*group_w+group_w/2:.1f}" y="{T+ph+20}" text-anchor="middle" font-size="11.5" fill="{MUTED}">{esc(cat)}</text>')
    lx = L + pw + 16
    for i, g in enumerate(groups):
        color = g.get("color", COLORS[i % len(COLORS)])
        ly = T + 14 + i * 24
        out.append(f'<rect x="{lx}" y="{ly-10}" width="12" height="12" rx="3" fill="{color}"/>')
        out.append(f'<text x="{lx+19}" y="{ly+1}" font-size="12" fill="{TEXT}">{esc(g["name"])}</text>')
    out.append("</svg>")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("written", path)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    core = load(os.path.join(BENCH_DIR, "bench_core.csv"))
    engine = load(os.path.join(BENCH_DIR, "bench_engine.csv"))

    # 1) 随机数据排序耗时 vs n（对数坐标）
    series = []
    for algo, label in [("insertionSort", "插入排序"), ("quickSort", "快速排序"), ("mergeSort", "归并排序")]:
        pts = [(r["n"], r["value"]) for r in core if r["experiment"] == "sort" and r["variant"] == f"{algo}-random" and r["metric"] == "timeMs"]
        series.append({"name": label, "points": sorted(pts)})
    line_chart(os.path.join(OUT_DIR, "chart_sort_random.svg"),
               "随机数据排序耗时对比（对数坐标）", "NexusTransfer 自研排序算法 · 实测（单线程）",
               series, "数据规模 n", "耗时 (ms)", x_fmt=lambda v: f"{int(v):,}", y_fmt=lambda v: f"{v:g} ms")

    # 2) 不同数据形态下耗时（n=20000 快排/归并；n=5000 插入）
    cats = ["随机", "近乎有序", "逆序", "大量重复", "完全相等"]
    pats = ["random", "nearlySorted", "reverse", "duplicates", "allEqual"]

    def vals(algo, n):
        out = []
        for p in pats:
            hit = [r for r in core if r["experiment"] == "sort" and r["variant"] == f"{algo}-{p}" and r["metric"] == "timeMs" and int(r["n"]) == n]
            out.append(hit[0]["value"] if hit else 0.0)
        return out

    bar_chart(os.path.join(OUT_DIR, "chart_sort_patterns.svg"),
              "不同数据形态下的排序耗时", "快速排序 / 归并排序 n=20000，插入排序 n=5000（实测 ms）",
              cats,
              [{"name": "快速排序 n=20000", "values": vals("quickSort", 20000)},
               {"name": "归并排序 n=20000", "values": vals("mergeSort", 20000)},
               {"name": "插入排序 n=5000", "values": vals("insertionSort", 5000)}],
              "耗时 (ms)", y_fmt=lambda v: f"{v:.0f} ms" if v >= 1 else f"{v:.2f}")

    # 3) 查找平均耗时 vs n
    series = []
    for key, label in [("linearSearch", "顺序查找 O(n)"), ("binarySearch", "二分查找 O(log n)"), ("hashLookup", "哈希查找 O(1)")]:
        pts = [(r["n"], r["value"]) for r in core if r["experiment"] == "search" and r["variant"] == key and r["metric"] == "timeUsPerQuery"]
        series.append({"name": label, "points": sorted(pts)})
    line_chart(os.path.join(OUT_DIR, "chart_search.svg"),
               "查找算法平均耗时对比（1000 次随机查询）", "对数坐标 · 数据已排序 · 哈希表为自研链地址法实现",
               series, "数据规模 n", "平均耗时 (μs)", x_fmt=lambda v: f"{int(v):,}", y_fmt=lambda v: f"{v:g} μs")

    # 4) 引擎：分块大小 vs 吞吐
    chunk_points = [(r["n"] / 1024.0, r["value"]) for r in engine if r["experiment"] == "chunkSize" and r["metric"] == "throughputMBps"]
    bar_chart(os.path.join(OUT_DIR, "chart_engine_chunk.svg"),
              "分块大小对传输吞吐的影响", "真实 TLS 回环传输 32 MiB 文件 · 滑动窗口 16 · 实测",
              [f"{int(x)} KB" for x, _ in sorted(chunk_points)],
              [{"name": "吞吐 (MB/s)", "values": [y for _, y in sorted(chunk_points)]}],
              "吞吐 (MB/s)", y_fmt=lambda v: f"{v:.1f}")

    # 5) 引擎：滑动窗口 vs 吞吐
    win_points = sorted([(r["n"], r["value"]) for r in engine if r["experiment"] == "window" and r["metric"] == "throughputMBps"])
    bar_chart(os.path.join(OUT_DIR, "chart_engine_window.svg"),
              "应用层滑动窗口大小对吞吐的影响", "32 MiB · 分块 256 KB · 在途未确认分块上限 · 实测",
              [f"{int(x)} 块" for x, _ in win_points],
              [{"name": "吞吐 (MB/s)", "values": [y for _, y in win_points]}],
              "吞吐 (MB/s)", y_fmt=lambda v: f"{v:.1f}")

    # 6) 引擎：并发任务数 vs 总耗时
    conc = sorted([(int(r["n"]), r["value"]) for r in engine if r["experiment"] == "concurrency" and r["metric"] == "totalTimeMs"])
    if conc:
        bar_chart(os.path.join(OUT_DIR, "chart_engine_concurrency.svg"),
                  "并发任务数对总耗时的影响", "4 × 16 MiB 文件 · 分块 1 MiB · 2 核容器实测",
                  [f"{n} 个任务" for n, _ in conc],
                  [{"name": "总耗时 (ms)", "values": [v for _, v in conc]}],
                  "总耗时 (ms)", y_fmt=lambda v: f"{v:.0f}")

    # 7) 优先队列操作吞吐 vs n
    series = []
    for metric, label in [("push", "push O(log n)"), ("pop", "pop O(log n)"), ("floydBuild", "Floyd 建堆 O(n)")]:
        pts = [(r["n"], r["value"]) for r in core if r["experiment"] == "heap" and r["variant"] == metric and r["metric"] == "timeMs"]
        series.append({"name": label, "points": sorted(pts)})
    line_chart(os.path.join(OUT_DIR, "chart_heap.svg"),
               "二叉堆（优先队列）操作耗时 vs 规模", "对数坐标 · 随机优先级 · 单线程实测",
               series, "元素个数 n", "总耗时 (ms)", x_fmt=lambda v: f"{int(v):,}", y_fmt=lambda v: f"{v:g} ms")

    # 8) 哈希表查找/插入 ns vs n
    series = []
    for metric, label in [("insert", "插入 ns/op"), ("find", "查找 ns/op")]:
        pts = [(r["n"], r["value"]) for r in core if r["experiment"] == "hashmap" and r["variant"] == metric and r["metric"] == "nsPerOp"]
        series.append({"name": label, "points": sorted(pts)})
    line_chart(os.path.join(OUT_DIR, "chart_hashmap.svg"),
               "哈希表单次操作耗时 vs 规模（链地址法 + 质数桶）", "对数坐标 · 装载因子 ≤ 0.75 自动扩容",
               series, "元素个数 n", "单次操作耗时 (ns)", x_fmt=lambda v: f"{int(v):,}", y_fmt=lambda v: f"{v:g} ns")


if __name__ == "__main__":
    main()
