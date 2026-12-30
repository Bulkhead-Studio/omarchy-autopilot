"""Time the Fcitx handler on synthetic GTK input inside the isolated Sway test.

Only the disposable test build contains timing code. No interaction with the
desktop service. Compare to a prior checkout with --before /path/to/checkout.
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TIMER = """
#include <chrono>
#include <cstdio>
struct TimerSample {
  using Clock = std::chrono::steady_clock;
  Clock::time_point start = Clock::now();
  ~TimerSample() {
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
    std::fprintf(stderr, "Handler_ns %lld\\n", (long long)ns.count());
  }
};
"""


def bench(source, version):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        for name in ["ime", "scripts", "tests"]:
            shutil.copytree((ROOT if name == "tests" else source)/name, folder/name)
        for f in source.glob("*.js"):
            shutil.copy(f, folder)
        pilot = folder/"ime/pilot.cpp"
        code = pilot.read_text()
        marker = "  void key(KeyEvent &e) {"
        assert code.count(marker) == 1
        pilot.write_text(TIMER + code.replace(marker, marker + """
    if (!e.isRelease()) { TimerSample t; keyBody(e); }
  }
  void keyBody(KeyEvent &e) {"""))
        result = subprocess.run(["tests/ime", "--timing"], cwd=folder,
                                stdout=subprocess.PIPE, text=True, check=True)
        for line in result.stdout.splitlines():
            name, *values = line.split()
            ns = sorted(map(int, values))
            if len(ns) < 300:
                raise SystemExit("Incomplete timed run for " + name)
            print(f"{version:8} {name:9} {len(ns)} presses, "
                  f"median {ns[len(ns)//2]}, p95 {ns[len(ns)*95//100]}, "
                  f"p99 {ns[len(ns)*99//100]}, mean {sum(ns)/len(ns):.0f} ns", flush=True)


args = argparse.ArgumentParser()
args.add_argument("--before", type=Path)
before = args.parse_args().before
if before:
    bench(before, "before")
bench(ROOT, "current")
