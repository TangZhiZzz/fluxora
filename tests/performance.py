"""分阶段测量 Fluxora，写入不含网卡名或进程名的本地报告。"""
import argparse
import csv
import datetime
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def summarize(folder, stages, result):
    with (folder / "samples.csv").open(encoding="utf-8") as src:
        rows = list(csv.DictReader(src))
    checked = "SQLite quick_check: ok" in (folder / "status.log").read_text()
    ok = result == 0 and checked
    report = [
        "# Fluxora 性能测试",
        "",
        "每行使用该阶段最后一次累计读数。内存列列出阶段内每分钟采样的起点、终点和峰值。",
        "仅统计主进程，写入按 SQLite 页数统计。运行时间按系统活跃时间计算，不阻止 Mac 休眠。",
        "",
        "| 页面 | 秒 | CPU 均值 | 内存 MiB（首 / 尾 / 峰） | 中断唤醒 | 写入页数 | 最大间隔（秒） | 采样数 |",
        "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |",
    ]
    for key, title, duration in stages:
        data = [row for row in rows if row["page"] == key]
        if not data:
            ok = False
            continue
        last = data[-1]
        rss = [float(r["rss_mib"]) for r in data]
        ok &= float(last["elapsed_s"]) >= duration and int(last["samples"]) > 0
        report.append(
            f"| {title} | {last['elapsed_s']} | {last['cpu_percent']}% | "
            f"{rss[0]:.2f} / {rss[-1]:.2f} / {max(rss):.2f} | {last['interrupt_wakeups']} | "
            f"{last['db_pages_written']} | {last['max_tick_s']} | {last['samples']} |"
        )
    report.extend(["", "数据库完整性检查" + ("通过。" if checked else "未通过或未执行。"),
                   "已完成全部阶段，性能指标需结合负载判断。" if ok else "本轮测试不完整，不能用于验收。"])
    (folder / "report.md").write_text("\n".join(report) + "\n", encoding="utf-8")
    print("\n".join(report))
    return ok


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--full", action="store_true", help="连续测试 8 小时，默认运行短测")
    args = parser.parse_args()
    seconds, extra = (1800, 23400) if args.full else (10, 10)
    stages = [("menu", "菜单栏", seconds), ("overview", "总览", seconds),
              ("apps", "应用流量", seconds), ("background", "后台", extra)]
    subprocess.run(["cargo", "build", "--release", "--locked"], cwd=ROOT, check=True)
    folder = ROOT / "target" / ("performance-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
    folder.mkdir()
    print(folder, flush=True)
    command = [ROOT / "target/release/fluxora", "--check", "--benchmark", str(seconds),
               "--background-seconds", str(extra), "-private", "NO", "-pauseApps", "NO", "-autoCheck", "NO"]
    with (folder / "samples.csv").open("w") as out, (folder / "status.log").open("w") as log:
        result = subprocess.run(command, cwd=ROOT, stdout=out, stderr=log, check=False)
    return 0 if summarize(folder, stages, result.returncode) else 1


if __name__ == "__main__":
    sys.exit(main())
