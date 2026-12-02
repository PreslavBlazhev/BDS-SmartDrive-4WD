#!/usr/bin/env python3
"""Интерактивно качване на firmware на ESP32. Качва САМО профили без мотори (esp32_safe по подразбиране).
Моторни профили НЕ се предлагат тук — виж docs/06_ESP32_FLASHING_BG.md."""
import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tools  # noqa: E402

FW = tools.ROOT / "firmware"
PROFILES = {"1": ("esp32_safe", "SAFE_NO_MOTORS — BLE + логика, моторните изходи НЕ се активират (препоръчан)"),
            "2": ("esp32_simulation", "SIMULATION — виртуални мотори и СИМУЛИРАНИ сензори (за демонстрация на приложението)")}


def ask(prompt):
    try:
        return input(prompt).strip()
    except EOFError:
        return ""


def main():
    pio = tools.find_pio()
    if not pio:
        print("ГРЕШКА: PlatformIO не е намерен.\n  Инсталирайте: uv tool install --python 3.12 platformio==6.1.18")
        return 2
    print("PlatformIO:", pio)

    profile = "esp32_safe"
    if "--choose-profile" in sys.argv:
        print("\nПрофил:")
        for k, (n, d) in PROFILES.items():
            print(f"  {k}) {n:18} {d}")
        profile = PROFILES.get(ask("Избор [1]: ") or "1", PROFILES["1"])[0]

    r = subprocess.run([pio, "device", "list", "--serial", "--json-output"], capture_output=True, text=True)
    try:
        ports = json.loads(r.stdout or "[]")
    except json.JSONDecodeError:
        ports = []
    usable = []
    print("\nСерийни портове:")
    for p in ports:
        desc = f"{p.get('description', '')} {p.get('hwid', '')}"
        bt = "bluetooth" in desc.lower() or "BTHENUM" in desc.upper()
        tag = "  (Bluetooth — НЕ е ESP32)" if bt else ""
        if not bt:
            usable.append(p)
        print(f"  {'-' if bt else len(usable)}) {p['port']:7} {p.get('description', '')}{tag}")
    if not usable:
        print("\nНе е открит USB сериен порт за ESP32.\n"
              "  * Свържете ESP32 с USB кабел ЗА ДАННИ (не само за зареждане).\n"
              "  * Инсталирайте драйвер CP210x или CH340 (според чипа до USB порта).\n"
              "  * Проверете в Диспечер на устройствата -> Портове (COM и LPT).")
        return 3
    # Предпочитаме CP210x (USB-UART на вашата платка, обикновено COM5), но потребителят винаги избира.
    pref = next((n for n, p in enumerate(usable, 1) if "10C4:EA60" in p.get("hwid", "").upper() or "CP210" in p.get("description", "").upper()), None)
    if pref is None:
        pref = next((n for n, p in enumerate(usable, 1) if p["port"].upper() == "COM5"), None)
    hint = f" [Enter = {pref} ({usable[pref - 1]['port']})]" if pref else ""
    sel = ask(f"\nНомер на порта (1-{len(usable)}){hint}: ") or (str(pref) if pref else "")
    if not sel.isdigit() or not (1 <= int(sel) <= len(usable)):
        print("Отказано: невалиден избор.")
        return 4
    port = usable[int(sel) - 1]["port"]

    print("\n================================================")
    print(f"  Порт:     {port}")
    print(f"  Профил:   {profile}")
    print("  Моторите: НЕ се активират (виртуален драйвер)")
    print("================================================")
    if ask("Напишете ДА (или YES), за да компилирате и запишете: ").upper() not in ("ДА", "YES"):
        print("Отказано от потребителя.")
        return 5

    print("\nКомпилиране и запис… (ако остане на 'Connecting...', задръжте бутона BOOT)")
    code = subprocess.run([pio, "run", "-e", profile, "-t", "upload", "--upload-port", port], cwd=FW).returncode
    if code != 0:
        print("\nГРЕШКА при качването (код", code, "). Виж docs/10_TROUBLESHOOTING_BG.md")
        return code
    print("\nГОТОВО. Firmware е записан.")
    if ask("Да отворя ли серийния монитор? (y/N): ").lower() in ("y", "yes", "д", "да"):
        print("Изход от монитора: Ctrl+C")
        subprocess.run([pio, "device", "monitor", "-b", "115200", "-p", port], cwd=FW)
    return 0


if __name__ == "__main__":
    sys.exit(main())
