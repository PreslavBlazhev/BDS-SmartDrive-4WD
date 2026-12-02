#!/usr/bin/env python3
"""НЕРАЗРУШИТЕЛНА проверка на ESP32 по USB: само четене (chip_id, read_mac, flash_id) + 5 s сериен изход.
НЕ изтрива, НЕ пише, НЕ качва firmware."""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tools  # noqa: E402


def find_port(pio):
    r = subprocess.run([pio, "device", "list", "--serial", "--json-output"], capture_output=True, text=True)
    try:
        ports = json.loads(r.stdout or "[]")
    except json.JSONDecodeError:
        ports = []
    usb = [p for p in ports if "bluetooth" not in (p.get("description", "") + p.get("hwid", "")).lower()
           and "BTHENUM" not in p.get("hwid", "").upper()]
    cp = [p for p in usb if "10C4:EA60" in p.get("hwid", "").upper() or "CP210" in p.get("description", "").upper()]
    return (cp or usb), ports


def main():
    pio = tools.find_pio()
    if not pio:
        print("PlatformIO не е намерен.")
        return 2
    want = sys.argv[1] if len(sys.argv) > 1 else None
    cands, allp = find_port(pio)
    print("Серийни портове:", ", ".join(f"{p['port']} ({p.get('description', '')})" for p in allp) or "няма")
    port = want or (cands[0]["port"] if cands else None)
    if not port:
        print("\nESP32 НЕ Е ОТКРИТ. Включете платката с USB кабел ЗА ДАННИ и опитайте отново.\n"
              "(Windows помни CP210x на COM5, но устройството трябва да е физически свързано.)")
        return 3
    print(f"\nПорт: {port}  — само четене, без запис/изтриване\n")
    ok = True
    for cmd in (["chip_id"], ["read_mac"], ["flash_id"]):
        full = [pio, "pkg", "exec", "-p", "tool-esptoolpy", "--", "esptool.py", "--port", port, "--chip", "auto",
                "--after", "hard_reset", *cmd]
        r = subprocess.run(full, capture_output=True, text=True, cwd=tools.ROOT / "firmware")
        out = (r.stdout or "") + (r.stderr or "")
        keep = [ln for ln in out.splitlines() if any(k in ln for k in ("Chip is", "Features", "Crystal", "MAC:", "Manufacturer",
                                                                       "Device:", "flash size", "Detected flash", "error", "Error", "Failed"))]
        print(f"--- esptool {cmd[0]} (код {r.returncode})")
        print("\n".join("  " + k for k in dict.fromkeys(keep)) or "  (няма изход)")
        ok &= r.returncode == 0
    try:
        import serial  # pyserial идва с PlatformIO; при липса пропускаме
        time.sleep(1.0)
        with serial.Serial(port, 115200, timeout=0.2) as s:
            t0 = time.time()
            buf = b""
            while time.time() - t0 < 5:
                buf += s.read(512)
        txt = buf.decode("utf-8", errors="replace").strip()
        print("--- сериен изход за 5 s (текущият firmware):")
        print("\n".join("  " + ln for ln in txt.splitlines()[-25:]) or "  (тишина)")
    except Exception as e:  # noqa: BLE001
        print("--- сериен монитор пропуснат:", e)
    print("\nРЕЗУЛТАТ:", "ESP32 отговаря (USB комуникацията работи)" if ok else "ИМА ПРОБЛЕМ — виж docs/10_TROUBLESHOOTING_BG.md")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
