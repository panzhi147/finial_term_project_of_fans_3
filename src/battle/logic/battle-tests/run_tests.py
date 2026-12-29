"""构建并运行 BattleService 的独立场景，生成可离线打开的检查报告。"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import webbrowser
from datetime import datetime

HERE = Path(__file__).resolve().parent
BUILD = HERE / "build"
REPORTS = HERE / "reports"
EXE = BUILD / ("contract.exe" if os.name == "nt" else "contract")
TIMEOUT = 5
LABELS = {"PASS": "通过", "FAIL": "不符合", "SKIP": "未验证", "ERROR": "运行异常"}


def build(root, rebuild):
    compiler = shutil.which("g++")
    if not compiler:
        raise RuntimeError("找不到 g++。请将支持 C++17 的 MinGW-w64 的 bin 目录加入 PATH。")
    include = root / "include"
    source = root / "src" / "battle"
    game_files = sorted(source.glob("*.cpp"))
    if not game_files or not (include / "spire/battle/battle_service_api.hpp").is_file():
        raise RuntimeError(f"在 {root} 找不到战斗源码或公开头文件。请用 --root 指向含 include、src、data 的工程根目录。")
    tests = sorted(HERE.glob("*.cpp"))
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Wpedantic",
             "-finput-charset=UTF-8", "-fexec-charset=UTF-8", "-I", str(include)]
    vendor = root.parent.parent.parent / "third_party" / "rapidjson" / "include"
    if vendor.is_dir():
        flags.extend(["-isystem", str(vendor)])
    cmd = [compiler, *flags, *map(str, tests + game_files), "-o", str(EXE)]
    # 缓存只用于编译。内容数据由每次启动的测试进程直接读取。
    h = hashlib.sha256()
    h.update(repr((cmd, Path(compiler).stat().st_mtime_ns)).encode())
    for folder in (HERE, include, source, vendor):
        paths = folder.glob("*") if folder == HERE else folder.rglob("*")
        for path in sorted(paths):
            if path.is_file() and path.suffix.lower() in (".cpp", ".h", ".hpp", ".inl", ".inc", ".tpp"):
                h.update(str(path).encode())
                h.update(hashlib.sha256(path.read_bytes()).digest())
    key = h.hexdigest()
    BUILD.mkdir(exist_ok=True)
    stamp = BUILD / "build.sha256"
    if not rebuild and EXE.exists() and stamp.exists() and stamp.read_text() == key:
        return key
    print("正在编译战斗逻辑和测试程序…", flush=True)
    stamp.write_text("", encoding="ascii")
    process = subprocess.run(cmd, cwd=HERE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             encoding="utf-8", errors="replace", timeout=180)
    log = BUILD / "compile.log"
    log.write_text(process.stdout, encoding="utf-8")
    if process.stdout:
        print(process.stdout)
    if process.returncode:
        raise RuntimeError(f"编译或链接失败，未运行测试。请检查首条 error 和公开接口声明。日志位于 {log}")
    stamp.write_text(key, encoding="ascii")
    return key


def invoke(root, *args):
    return subprocess.run([str(EXE), *args], cwd=root, capture_output=True,
                          encoding="utf-8", errors="replace", timeout=TIMEOUT)


def collect(root, prefix):
    result = invoke(root, "--list")
    if result.returncode:
        raise RuntimeError(f"无法读取用例清单，退出码 {result.returncode}。{result.stderr}")
    cases = {}
    for line in result.stdout.splitlines():
        case_id, title, api, hint = line.split("\t")
        if case_id in cases:
            raise RuntimeError(f"重复用例编号 {case_id}")
        cases[case_id] = dict(id=case_id, title=title, api=api.split(), hint=hint)
    selected = [c for name, c in cases.items() if name.startswith(prefix)]
    if not selected:
        raise RuntimeError("未匹配到任何用例。请运行 python run_tests.py --list 查看编号。")
    groups = ["OPEN", "ACT", "REJ", "COST", "TEAM", "PILE", "POT", "CHOICE", "EVENT", "END", "REPLAY"]
    def order(c):
        group = c["id"].rstrip("0123456789")
        return (groups.index(group) if group in groups else len(groups), c["id"])
    return sorted(selected, key=order)


def parse_result(case, output, error, code):
    skipped = ""
    passed = False
    for line in output.splitlines():
        parts = line.split("\t")
        if parts[0] == "CHECK" and len(parts) == 5:
            _, field, expected, actual, location = parts
            case["checks"].append(dict(field=field, expected=expected, actual=actual, location=location))
        elif line == "PASS":
            passed = True
        elif len(parts) == 2 and parts[0] == "SKIP":
            skipped = parts[1]
    bad = next((c for c in case["checks"] if c["expected"] != c["actual"]), None)
    if code == 1 and bad:
        case["status"] = "FAIL"
        case["reason"] = f'{bad["field"]}　预期 {bad["expected"]}，实际 {bad["actual"]}　{bad["location"]}'
    elif code == 0 and passed and case["checks"] and not bad and not skipped:
        case["status"] = "PASS"
    elif code == 3 and skipped and not bad:
        case.update(status="SKIP", reason=skipped)
    else:
        case.update(status="ERROR", reason=f"测试进程异常或输出不完整，退出码 {code}。{error.strip()[-1000:]}")


def execute(root, seed, case):
    start = time.perf_counter()
    case.update(checks=[], reason="")
    try:
        proc = invoke(root, case["id"], str(seed))
        parse_result(case, proc.stdout, proc.stderr, proc.returncode)
    except subprocess.TimeoutExpired as exc:
        parse_result(case, (exc.stdout or b"").decode("utf-8", "replace"), "", None)
        case.update(status="ERROR", reason=f"超过 {TIMEOUT} 秒仍未返回，已结束本用例。请检查自动推进和触发循环。")
    except OSError as exc:
        case.update(status="ERROR", reason=str(exc))
    case["ms"] = round((time.perf_counter() - start) * 1000, 1)
    print(f'{case["status"]:5}  {case["id"]:<9} {case["title"]}', flush=True)
    if case["reason"]:
        print("       " + case["reason"])
        if case["status"] == "FAIL":
            print("       " + case["hint"])


def write_reports(args, key, cases):
    counts = {s: sum(c["status"] == s for c in cases) for s in LABELS}
    data = dict(root=str(args.root), runner=str(HERE / "run_tests.py"), seed=str(args.seed),
                time=datetime.now().astimezone().isoformat(timespec="seconds"), build=key,
                prefix=args.case, counts=counts, cases=cases)
    REPORTS.mkdir(exist_ok=True)
    page = REPORTS / ("filtered.html" if args.case else "index.html")
    results = REPORTS / ("filtered.json" if args.case else "results.json")
    template = (HERE / "report.html.in").read_text(encoding="utf-8")
    payload = json.dumps(data, ensure_ascii=False).replace("<", "\\u003c")
    results.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf-8")
    page.write_text(template.replace("__DATA__", payload), encoding="utf-8")
    print(f"\n共 {len(cases)} 项　" + "　".join(f"{LABELS[s]} {n}" for s, n in counts.items()))
    print(f"详细报告  {page}\n原始数据  {results}")
    if args.open:
        webbrowser.open(page.as_uri())
    if counts["ERROR"]:
        return 2
    if counts["FAIL"]:
        return 1
    return 3 if counts["SKIP"] else 0


def main():
    parser = argparse.ArgumentParser(description="BattleService 对外接口测试")
    parser.add_argument("--root", type=Path, default=os.environ.get("SPIRE_ROOT", str(HERE.parent)),
                        help="含 include、src、data 的工程根目录")
    parser.add_argument("--case", type=str.upper, default="", help="只运行指定编号或前缀，例如 ACT03 或 PILE")
    parser.add_argument("--seed", type=int, default=42, help="无符号 64 位随机种子，默认 42")
    parser.add_argument("--list", action="store_true", help="只列出符合条件的用例")
    parser.add_argument("--open", action="store_true", help="结束后打开离线报告")
    parser.add_argument("--rebuild", action="store_true", help="强制重新编译")
    args = parser.parse_args()
    if not 0 <= args.seed < 2**64:
        parser.error("--seed 应在 0 至 18446744073709551615 之间")
    args.root = args.root.resolve()
    print(f"战斗工程  {args.root}    随机种子  {args.seed}", flush=True)
    key = build(args.root, args.rebuild)
    cases = collect(args.root, args.case)
    if args.list:
        for c in cases:
            print(f'{c["id"]:<9} {c["title"]}    {" ".join(c["api"])}')
        return 0
    for case in cases:
        execute(args.root, args.seed, case)
    return write_reports(args, key, cases)


if __name__ == "__main__":
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8", errors="replace")
    try:
        sys.exit(main())
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as exc:
        print(f"测试未完成，本次没有生成有效报告。{exc}", file=sys.stderr)
        sys.exit(2)
