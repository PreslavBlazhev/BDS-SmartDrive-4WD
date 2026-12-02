#!/usr/bin/env python3
"""Събира JUnit резултатите (firmware/Unity, симулатор/Node, Android/JUnit) в releases/BDS-SmartDrive-TestReport.md.
Софтуерен PASS никога не се отчита като физически PASS."""
import datetime
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LOGS = ROOT / "releases" / "logs"

SUITES = {
    "Firmware (C++ native, Unity)": [LOGS / "firmware-junit.xml"],
    "Simulator (JavaScript, node:test)": [LOGS / "simulator-junit.xml"],
    "Android (Kotlin, JUnit)": sorted((ROOT / "android-app" / "app" / "build" / "test-results" / "testDebugUnitTest").glob("*.xml")),
}

# Изискване (раздел 21) -> regex за имената на тестовете, които го покриват; физически статус.
REQ = [
    (1, "Firmware boot без движение", [r"T01_"], "NOT RUN"),
    (2, "BLE connect без движение", [r"T02_"], "NOT RUN"),
    (3, "DRIVE без ARM се отхвърля", [r"T03_", r"DRIVE without ARM"], "NOT RUN"),
    (4, "ARM при валидно състояние", [r"T04_", r"arm_requires_hello"], "NOT RUN"),
    (5, "Left forward", [r"T05_"], "BLOCKED"),
    (6, "Left reverse", [r"T06_"], "BLOCKED"),
    (7, "Right forward", [r"T07_"], "BLOCKED"),
    (8, "Right reverse", [r"T08_"], "BLOCKED"),
    (9, "Both forward", [r"T09_", r"T04_T09"], "BLOCKED"),
    (10, "Both reverse", [r"T10_"], "BLOCKED"),
    (11, "Left rotation", [r"T11_", r"left rotation"], "BLOCKED"),
    (12, "Right rotation", [r"T12_"], "BLOCKED"),
    (13, "Independent left/right stop", [r"T13_", r"releasingOneSideZeroesOnlyThatSide", r"sideStopSuppresses"], "BLOCKED"),
    (14, "Speed limiting", [r"T14_", r"speedIsClamped", r"max_speed_and_trim"], "BLOCKED"),
    (15, "Acceleration ramp", [r"T15_", r"deceleration_rate"], "BLOCKED"),
    (16, "Direction reversal", [r"T16_"], "BLOCKED"),
    (17, "Invalid command rejection", [r"T17"], "NOT RUN"),
    (18, "Protocol version mismatch", [r"T18"], "NOT RUN"),
    (19, "Command watchdog", [r"T19"], "BLOCKED"),
    (20, "BLE disconnect stop", [r"T20"], "BLOCKED"),
    (21, "Emergency stop", [r"T21"], "BLOCKED"),
    (22, "Emergency stop latch", [r"T22", r"T21_T22"], "NOT RUN"),
    (23, "Reconnect без автоматично движение", [r"T23", r"T20_linkLoss"], "NOT RUN"),
    (24, "App background stop", [r"T24"], "BLOCKED"),
    (25, "Pointer cancellation stop", [r"T25"], "NOT RUN"),
    (26, "Multi-touch control", [r"T26"], "NOT RUN"),
    (27, "Sensor timeout", [r"T27"], "BLOCKED"),
    (28, "Invalid sensor data", [r"T28", r"median_filter"], "BLOCKED"),
    (29, "Obstacle protection", [r"T29", r"obstacle_blocks_when_sensor_not_forward"], "BLOCKED"),
    (30, "Configuration persistence", [r"T30"], "NOT RUN"),
    (31, "Configuration rejection while armed", [r"T31"], "NOT RUN"),
    (32, "Missing optional sensors", [r"T32", r"disabled_current_sensor"], "NOT RUN"),
    (33, "Safe hardware profile", [r"T33"], "NOT RUN"),
    (34, "Protocol encoding/decoding", [r"T34", r"crc", r"CRC", r"fit_min_att", r"criticalCommandsFit"], "N/A"),
    (35, "Sequence number rollover", [r"T35", r"rollover"], "N/A"),
    (36, "Telemetry stale detection", [r"T36"], "NOT RUN"),
    (37, "Demo mode separation", [r"T37"], "N/A"),
    (38, "Firmware restart recovery", [r"T38"], "NOT RUN"),
    (39, "Motor driver unavailable", [r"T39", r"driver_unavailable_when_pwm"], "BLOCKED"),
    (40, "Invalid hardware configuration", [r"T40"], "NOT RUN"),
]
V11 = [  # v1.1 изисквания (раздел 14 на актуализацията)
    ("MPU6050", [r"test_imu_level", r"test_imu_impact", r"test_imu_telemetry"]),
    ("IMU calibration", [r"imu_calibration"]),
    ("Tilt protection", [r"tilt_protection", r"tilt beyond", r"TiltStop"]),
    ("Rollover protection", [r"rollover_protection", r"tilt_and_rollover", r"^v1\.1 rollover"]),
    ("Sensor disconnect", [r"imu_disconnect", r"imu_lost", r"IMU failure", r"ImuLoss"]),
    ("L293D hardware profile", [r"l293d"]),
    ("Motor hardware lock", [r"hardware_lock", r"HardwareLocked", r"hardware-locked"]),
    ("Current protection", [r"current_protection", r"current_warning", r"overload"]),
    ("ADC conversion", [r"adc_conversion", r"current_sensor_math"]),
    ("Sensor telemetry", [r"imu_telemetry_frames", r"IMU/power telemetry", r"liveData", r"T32_missing"]),
    ("BLE protocol compatibility", [r"T34", r"T18", r"fit_min_att"]),
    ("Android Live Data", [r"liveData", r"dataQuality"]),
    ("Diagnostic Trouble Codes", [r"dtc", r"Dtc", r"DTC"]),
    ("Freeze Frame", [r"freeze", r"Freeze"]),
    ("Simulator scenarios", [r"^v1\.1 "]),
    ("Safe firmware startup", [r"safe_firmware_startup", r"T33_safe", r"T01_"]),
]

EXTRA = [  # допълнителни тестове според рисковете
    ("HEARTBEAT не поддържа движение", [r"T19b", r"heartbeat_does_not"]),
    ("Link timeout без кадри", [r"link_timeout"]),
    ("E-STOP работи по всеки канал", [r"estop_always_works"]),
    ("Остаряла (stale) DRIVE команда", [r"stale_drive_sequence"]),
    ("HELLO при ARM -> DISARM", [r"hello_while_armed"]),
    ("Радарно сканиране само при спряна количка", [r"radar_scan"]),
    ("Сензорът не гледа напред -> блокиране", [r"not_forward"]),
    ("Драйвер-специфични безопасни състояния", [r"tb6612_boot", r"drv8833", r"l298n"]),
    ("4-канален вариант (GroupedMotorDriver)", [r"grouped_four_channel"]),
    ("Валидация на настройки (диапазон/комбинации)", [r"config_range_and_combination"]),
    ("Симулирана авария на драйвера", [r"motor_fault", r"simulated motor fault"]),
    ("ACS712 математика и калибрация", [r"current_sensor_math"]),
    ("SG90 граници и импулси", [r"servo_limits"]),
    ("Конфликтни бутони на една страна", [r"conflictingButtons"]),
    ("D-pad", [r"dpad"]),
]


def parse(paths):
    cases = []
    for p in paths:
        if not p.exists():
            continue
        try:
            root = ET.parse(p).getroot()
        except ET.ParseError:
            continue
        for tc in root.iter("testcase"):
            name = tc.get("name", "")
            status = "PASS"
            if tc.find("failure") is not None or tc.find("error") is not None:
                status = "FAIL"
            elif tc.find("skipped") is not None:
                status = "NOT RUN"
            cases.append((name, status))
    return cases


def main():
    all_cases = {s: parse(p) for s, p in SUITES.items()}
    flat = [(s, n, st) for s, cs in all_cases.items() for n, st in cs]
    L = ["# BDS SmartDrive 4WD — Тестов отчет", "",
         f"Генериран: {datetime.datetime.now().strftime('%Y-%m-%d %H:%M')} от `scripts/make_test_report.py`", "",
         "Статуси: **PASS**, **FAIL**, **BLOCKED** (липсва хардуер/компонент), **NOT RUN**, **N/A**.", "",
         "> Колоната „Физически“ се отнася до реална количка. Тест, преминал само в софтуер/симулация, "
         "**НЕ** се отчита като физически PASS. Към момента няма валидиран моторен драйвер и захранване.", "",
         "## Обобщение по набори", "", "| Набор | Общо | PASS | FAIL | NOT RUN |", "|---|---:|---:|---:|---:|"]
    for s, cs in all_cases.items():
        if not cs:
            L.append(f"| {s} | 0 | — | — | NOT RUN (няма резултати) |")
            continue
        L.append(f"| {s} | {len(cs)} | {sum(1 for _, x in cs if x == 'PASS')} | {sum(1 for _, x in cs if x == 'FAIL')} | "
                 f"{sum(1 for _, x in cs if x == 'NOT RUN')} |")
    tot = len(flat)
    L += ["", f"**Общо автоматични тестове: {tot}, PASS: {sum(1 for *_, x in flat if x == 'PASS')}, "
              f"FAIL: {sum(1 for *_, x in flat if x == 'FAIL')}**", ""]

    L += ["## Задължителни сценарии (раздел 21 от заданието)", "",
          "| # | Сценарий | Софтуер | Физически | Доказателство (автоматичен тест) |", "|---:|---|---|---|---|"]
    for num, title, pats, phys in REQ:
        hits = [(s, n, st) for s, n, st in flat if any(re.search(p, n) for p in pats)]
        sw = "NOT RUN" if not hits else ("FAIL" if any(st == "FAIL" for *_, st in hits) else "PASS")
        ev = "<br>".join(f"{s.split(' (')[0]}: `{n}` {st}" for s, n, st in hits[:4]) or "—"
        L.append(f"| {num} | {title} | {sw} | {phys} | {ev} |")
    L += ["", "## Допълнителни тестове според установените рискове", "", "| Риск | Софтуер | Тестове |", "|---|---|---|"]
    for title, pats in EXTRA:
        hits = [(s, n, st) for s, n, st in flat if any(re.search(p, n, re.I) for p in pats)]
        sw = "NOT RUN" if not hits else ("FAIL" if any(st == "FAIL" for *_, st in hits) else "PASS")
        L.append(f"| {title} | {sw} | {', '.join('`' + n + '`' for _, n, _ in hits[:4]) or '—'} |")

    L += ["", "## v1.1 — нови изисквания", "", "| Изискване | Софтуер | Физически | Тестове |", "|---|---|---|---|"]
    for title, pats in V11:
        hits = [(su, n, st) for su, n, st in flat if any(re.search(p, n) for p in pats)]
        sw = "NOT RUN" if not hits else ("FAIL" if any(st == "FAIL" for *_, st in hits) else "PASS")
        L.append(f"| {title} | {sw} | {'BLOCKED' if title in ('MPU6050', 'Tilt protection', 'Rollover protection', 'L293D hardware profile', 'Current protection') else 'NOT RUN'} | "
                 f"{', '.join('`' + n + '`' for _, n, _ in hits[:4]) or '—'} |")
    L += ["", "## Физически тестове (docs/14_HARDWARE_VALIDATION_BG.md)", "",
          "| Тест | Статус | Причина |", "|---|---|---|",
          "| Измерване на моторите (A1–A5) | NOT RUN | изисква мултиметър и потребителя |",
          "| Захранване (B1–B9) | BLOCKED | наличните батерии не са подходящи; DC адаптерът е непотвърден |",
          "| Драйвер (C1–C8) | BLOCKED | няма H-bridge драйвер |",
          "| Свързване (D1–D8) | NOT RUN | |",
          "| Функционални (E1–E11) | BLOCKED | няма драйвер |",
          "| ESP32 по USB (COM5): esptool chip_id/read_mac/flash_id | PASS | ESP32-D0WD-V3 rev 3.1, 4 MB, 30.11.2026 |",
          "| Качване на esp32_safe v1.1.0 + boot DISARMED, BLE реклама | PASS | сериен монитор, hash verified, 30.11.2026 |",
          "| BLE с реален телефон: свързване, ARM, управление (виртуални мотори), E-STOP latch, reconnect без ARM | PASS (потребител) | ръчен тест на потребителя, 30.11.2026; без физическо движение |",
          "| L293D вариант A (M1, M2) | BLOCKED | захранване, прекъсвач, предпазител, резистори, мултиметър |",
          "| MPU6050 на реална количка | BLOCKED | незапоени пинове |",
          "| HC-SR04 на реална количка | BLOCKED | няма резистори за делителя на ECHO |",
          "| ACS712 | BLOCKED | неизвестен вариант, няма моторна верига |",
          "| Инсталиране + стартиране на APK (емулатор Android 15) | PASS | Splash и „Свързване“ рендерирани; ръчна проверка |",
          "| Интерактивни UI проверки (Управление/Демо) на емулатор | BLOCKED | емулаторът замръзва (срив на виртуалния му Bluetooth) |", ""]

    L += ["## Всички автоматични тестове", ""]
    for s, cs in all_cases.items():
        L += [f"### {s}", ""]
        if not cs:
            L += ["_няма резултати (стъпката не е изпълнена)_", ""]
            continue
        L += [f"- {st} — `{n}`" for n, st in cs] + [""]
    out = ROOT / "releases" / "BDS-SmartDrive-TestReport.md"
    out.parent.mkdir(exist_ok=True)
    out.write_text("\n".join(L) + "\n", encoding="utf-8")
    print("test report ->", out, f"({tot} tests)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
