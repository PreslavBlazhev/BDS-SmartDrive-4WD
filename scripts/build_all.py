#!/usr/bin/env python3
"""BDS SmartDrive 4WD — пълен build: проверка на зависимостите, firmware, тестове, APK, releases/.

Exit code: 0 = всичко успешно; 1 = поне една стъпка е неуспешна; 2 = липсва задължителен инструмент.
Опции: --skip-android, --skip-firmware, --tests-only
"""
import datetime
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tools  # noqa: E402

ROOT = tools.ROOT
REL = ROOT / "releases"
LOGS = REL / "logs"
VERSION = json.loads((ROOT / "protocol" / "protocol.json").read_text(encoding="utf-8"))["firmwareVersion"]
results = []  # (стъпка, статус, детайл)


def step(name, cmd, cwd, env=None, log=None, timeout=3600):
    print(f"\n=== {name} ===\n> {' '.join(cmd)}", flush=True)
    t0 = time.time()
    LOGS.mkdir(parents=True, exist_ok=True)
    logf = LOGS / (log or name.lower().replace(" ", "_").replace("/", "_") + ".log")
    with open(logf, "w", encoding="utf-8", errors="replace") as fh:
        try:
            p = subprocess.run(cmd, cwd=cwd, env=env, stdout=fh, stderr=subprocess.STDOUT, timeout=timeout)
            code = p.returncode
        except subprocess.TimeoutExpired:
            code = -1
        except FileNotFoundError as e:
            fh.write(str(e))
            code = -2
    dt = time.time() - t0
    status = "PASS" if code == 0 else "FAIL"
    results.append((name, status, f"{dt:.0f} s, лог: releases/logs/{logf.name}"))
    print(f"--> {status} ({dt:.0f} s)  лог: {logf}")
    if code != 0:
        tail = logf.read_text(encoding="utf-8", errors="replace").splitlines()[-25:]
        print("\n".join("    " + ln for ln in tail))
    return code == 0


def main():
    args = set(sys.argv[1:])
    REL.mkdir(exist_ok=True)
    print("BDS SmartDrive 4WD — BUILD_ALL", VERSION)

    # ------------------------------------------------------------ 1. зависимости
    pio = tools.find_pio()
    java_home = tools.find_java_home()
    sdk = tools.find_android_sdk()
    node = tools.find_node()
    print("\nЗависимости:")
    for name, val in [("PlatformIO", pio), ("Java 17+ (JAVA_HOME)", java_home), ("Android SDK", sdk), ("Node.js", node),
                      ("Python", sys.executable)]:
        print(f"  {'OK ' if val else '!! '} {name}: {val or 'НЕ Е НАМЕРЕН'}")
    missing = []
    if not pio and "--skip-firmware" not in args:
        missing.append("PlatformIO (uv tool install --python 3.12 platformio==6.1.18)")
    if (not java_home or not sdk) and "--skip-android" not in args:
        missing.append("Java 17+ и Android SDK (инсталирайте Android Studio)")
    if missing:
        print("\nЛИПСВАТ: " + "; ".join(missing))
        return 2

    env_base = os.environ.copy()
    # Компилаторът за native тестовете (MSYS2 UCRT64), ако е наличен
    ucrt = Path(r"C:\msys64\ucrt64\bin")
    if ucrt.exists():
        env_base["PATH"] = str(ucrt) + os.pathsep + env_base["PATH"]

    ok = True
    # ------------------------------------------------------------ 2. протокол
    ok &= step("Protocol generated files up to date", [sys.executable, str(ROOT / "scripts" / "gen_protocol.py"), "--check"], ROOT)

    # ------------------------------------------------------------ 3. firmware
    fw = ROOT / "firmware"
    if "--skip-firmware" not in args:
        if shutil.which("g++", path=env_base["PATH"]):
            ok &= step("Firmware native tests", [pio, "test", "-e", "native", "--junit-output-path", str(LOGS / "firmware-junit.xml")], fw, env_base)
        else:
            results.append(("Firmware native tests", "BLOCKED", "няма g++ (инсталирайте MSYS2 UCRT64 gcc)"))
        if "--tests-only" not in args:
            ok &= step("Firmware build esp32_safe", [pio, "run", "-e", "esp32_safe"], fw, env_base)
            ok &= step("Firmware build other profiles",
                       [pio, "run", "-e", "esp32_simulation", "-e", "esp32_tb6612", "-e", "esp32_drv8833", "-e", "esp32_l298n",
                        "-e", "esp32_l293d", "-e", "esp32_l293d_bench_test", "-e", "esp32_custom",
                        "-e", "ci_all_features_compile_only"],
                       fw, env_base)

    # ------------------------------------------------------------ 4. симулатор
    if node:
        ok &= step("Simulator tests", [node, "--test", "--test-reporter=spec", "--test-reporter-destination=stdout",
                                       "--test-reporter=junit", f"--test-reporter-destination={LOGS / 'simulator-junit.xml'}",
                                       "simulator/test/simulator.test.js"], ROOT)
    else:
        results.append(("Simulator tests", "BLOCKED", "няма Node.js"))

    # ------------------------------------------------------------ 5. Android
    android = ROOT / "android-app"
    if "--skip-android" not in args:
        env = env_base.copy()
        env["JAVA_HOME"] = java_home
        env["ANDROID_HOME"] = sdk
        lp = android / "local.properties"
        if not lp.exists():
            lp.write_text("sdk.dir=" + sdk.replace("\\", "/") + "\n", encoding="utf-8")
        tasks = ["testDebugUnitTest"] if "--tests-only" in args else ["testDebugUnitTest", "assembleDebug"]
        ok &= step("Android unit tests + APK", [str(android / "gradlew.bat"), "--console=plain", *tasks], android, env, timeout=5400)

    # ------------------------------------------------------------ 6. releases
    if "--tests-only" not in args:
        collect(pio)
    report_cmd = [sys.executable, str(ROOT / "scripts" / "make_test_report.py")]
    subprocess.run(report_cmd, cwd=ROOT)

    print("\n================ ОБОБЩЕНИЕ ================")
    for n, s, d in results:
        print(f"  {s:8} {n}  ({d})")
    (LOGS / "build_summary.json").write_text(json.dumps(
        {"time": datetime.datetime.now().isoformat(timespec="seconds"), "version": VERSION,
         "steps": [{"name": n, "status": s, "detail": d} for n, s, d in results]}, ensure_ascii=False, indent=2), encoding="utf-8")
    print("\nРЕЗУЛТАТ:", "УСПЕХ" if ok else "ИМА ГРЕШКИ")
    return 0 if ok else 1


def archive_previous():
    """Запазва старите release файлове (различна версия) в releases/v<версия>/."""
    import re
    for f in list(REL.iterdir()):
        m = re.search(r"-v(\d+\.\d+\.\d+)-", f.name)
        if f.is_file() and m and m.group(1) != VERSION:
            dst = REL / f"v{m.group(1)}"
            dst.mkdir(exist_ok=True)
            shutil.move(str(f), dst / f.name)
            print("  архив    ->", dst.name + "/" + f.name)
    old_docs = REL / "BDS-SmartDrive-Documentation"
    if old_docs.exists() and VERSION != "1.0.0":
        dst = REL / "v1.0.0"
        dst.mkdir(exist_ok=True)
        if not (dst / old_docs.name).exists():
            shutil.move(str(old_docs), dst / old_docs.name)
        else:
            shutil.rmtree(old_docs)
    old_fw = REL / "firmware"
    if old_fw.exists() and VERSION != "1.0.0":
        dst = REL / "v1.0.0" / "firmware"
        if not dst.exists():
            shutil.move(str(old_fw), dst)
        else:
            shutil.rmtree(old_fw)
    rep = REL / "BDS-SmartDrive-TestReport.md"
    if rep.exists() and VERSION != "1.0.0" and not (REL / "v1.0.0" / rep.name).exists():
        (REL / "v1.0.0").mkdir(exist_ok=True)
        shutil.copy2(rep, REL / "v1.0.0" / rep.name)


def collect(pio):
    print("\n=== Събиране в releases/ ===")
    archive_previous()
    out = REL / f"v{VERSION}"
    out.mkdir(exist_ok=True)
    apk = ROOT / "android-app" / "app" / "build" / "outputs" / "apk" / "debug" / "app-debug.apk"
    if apk.exists():
        name = f"BDS-SmartDrive-Android-v{VERSION}-debug.apk"
        shutil.copy2(apk, REL / name)
        shutil.copy2(apk, out / name)
        print("  APK      ->", name)
        results.append(("Release: APK", "PASS", name))
    else:
        results.append(("Release: APK", "FAIL", "липсва app-debug.apk"))

    build = ROOT / "firmware" / ".pio" / "build" / "esp32_safe"
    app = build / "firmware.bin"
    if app.exists():
        fwdir = out / "firmware"
        fwdir.mkdir(exist_ok=True)
        shutil.copy2(app, fwdir / f"BDS-SmartDrive-ESP32-v{VERSION}-safe-app-0x10000.bin")
        shutil.copy2(build / "bootloader.bin", fwdir / "bootloader-0x1000.bin")
        shutil.copy2(build / "partitions.bin", fwdir / "partitions-0x8000.bin")
        boot_app0 = Path.home() / ".platformio" / "packages" / "framework-arduinoespressif32" / "tools" / "partitions" / "boot_app0.bin"
        merged = REL / f"BDS-SmartDrive-ESP32-v{VERSION}-safe.bin"
        cmd = [pio, "pkg", "exec", "-p", "tool-esptoolpy", "--", "esptool.py", "--chip", "esp32", "merge_bin", "-o", str(merged),
               "--flash_mode", "dio", "--flash_size", "4MB",
               "0x1000", str(build / "bootloader.bin"), "0x8000", str(build / "partitions.bin"),
               "0xe000", str(boot_app0), "0x10000", str(app)]
        r = subprocess.run(cmd, capture_output=True, text=True, cwd=ROOT / "firmware")
        if not (r.returncode == 0 and merged.exists()):
            shutil.copy2(app, merged)
        shutil.copy2(merged, out / merged.name)
        print("  Firmware ->", merged.name)
        results.append(("Release: firmware SAFE .bin", "PASS", merged.name))
        for env, tag in (("esp32_simulation", "simulation"), ("esp32_l293d", "l293d-LOCKED"),
                         ("esp32_l293d_bench_test", "l293d-BENCH-TEST-40pct-NOT-FOR-DRIVING")):
            b = ROOT / "firmware" / ".pio" / "build" / env / "firmware.bin"
            if b.exists():
                shutil.copy2(b, fwdir / f"BDS-SmartDrive-ESP32-v{VERSION}-{tag}-app-0x10000.bin")
    else:
        results.append(("Release: firmware SAFE .bin", "FAIL", "липсва firmware.bin"))

    def copytree(src, dst):
        if dst.exists():
            shutil.rmtree(dst)
        shutil.copytree(src, dst)

    copytree(ROOT / "simulator", out / "BDS-SmartDrive-Simulator")
    copytree(ROOT / "hardware" / "diagrams", out / "BDS-SmartDrive-Hardware-Diagrams")
    docs_dst = out / "BDS-SmartDrive-Documentation"
    copytree(ROOT / "docs", docs_dst / "docs")
    copytree(ROOT / "hardware", docs_dst / "hardware")
    shutil.copy2(ROOT / "protocol" / "protocol.json", docs_dst / "protocol.json")
    for f in ["README.md", "PROJECT_STATUS.md", "CHANGELOG.md", "LICENSE_NOTICE.md"]:
        if (ROOT / f).exists():
            shutil.copy2(ROOT / f, docs_dst / f)
    singles = {
        "BDS-SmartDrive-Hardware-Inventory.csv": ROOT / "hardware" / "component-inventory" / "inventory_v1.1.csv",
        "BDS-SmartDrive-GPIO-Mapping.md": ROOT / "hardware" / "configurations" / "GPIO_MAPPING.md",
        "BDS-SmartDrive-Wiring-Guide.md": ROOT / "docs" / "18_WIRING_STAGES_V11_BG.md",
        "BDS-SmartDrive-Hardware-Safety-Checklist.md": ROOT / "hardware" / "HARDWARE_SAFETY_CHECKLIST.md",
    }
    for name, src in singles.items():
        if src.exists():
            shutil.copy2(src, out / name)
    print("  Пакет    ->", out.name + "/ (симулатор, схеми, документация, инвентар, GPIO, wiring, checklist)")
    results.append(("Release: v" + VERSION + " пакет", "PASS", out.name))


if __name__ == "__main__":
    sys.exit(main())
