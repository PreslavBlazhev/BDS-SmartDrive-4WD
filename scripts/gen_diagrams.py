#!/usr/bin/env python3
"""Генерира SVG диаграмите в hardware/diagrams/ (само стандартна библиотека).
Всяка диаграма има заглавие, статус (ПОТВЪРДЕНА / ПРЕДВАРИТЕЛНА) и легенда."""
from pathlib import Path
from xml.sax.saxutils import escape

OUT = Path(__file__).resolve().parent.parent / "hardware" / "diagrams"
OUT.mkdir(parents=True, exist_ok=True)

C = dict(bg="#0b1424", panel="#111d30", line="#24344f", text="#f1f5f9", muted="#94a3b8", blue="#2563eb",
         accent="#60a5fa", ok="#22c55e", warn="#f59e0b", danger="#ef4444", red="#dc2626", black="#0f172a",
         power="#ef4444", gnd="#94a3b8", sig="#60a5fa", motor="#f59e0b", logic="#22c55e", purple="#a78bfa")


class Svg:
    def __init__(self, w, h, title, status, subtitle=""):
        self.w, self.h, self.parts = w, h, []
        self.parts.append(f'<rect width="{w}" height="{h}" fill="{C["bg"]}"/>')
        self.text(24, 38, title, 22, C["text"], "bold")
        if subtitle:
            self.text(24, 62, subtitle, 13, C["muted"])
        col = C["ok"] if status == "ПОТВЪРДЕНА" else (C["warn"] if status.startswith("ПРЕДВАРИТЕЛНА") else C["accent"])
        tw = 12 + len(status) * 8.2
        self.parts.append(f'<rect x="{w - tw - 24}" y="18" width="{tw}" height="28" rx="14" fill="{col}" fill-opacity="0.15" stroke="{col}"/>')
        self.text(w - tw / 2 - 24, 37, status, 13, col, "bold", "middle")

    def text(self, x, y, s, size=13, color=None, weight="normal", anchor="start"):
        self.parts.append(f'<text x="{x}" y="{y}" font-family="Segoe UI, Arial, sans-serif" font-size="{size}" '
                          f'fill="{color or C["text"]}" font-weight="{weight}" text-anchor="{anchor}">{escape(s)}</text>')

    def box(self, x, y, w, h, label="", fill=None, stroke=None, sub="", rx=10, size=14):
        self.parts.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill or C["panel"]}" '
                          f'stroke="{stroke or C["line"]}" stroke-width="2"/>')
        if label:
            lines = label.split("\n")
            y0 = y + h / 2 - (len(lines) - 1) * (size + 3) / 2 + (size / 3) - (8 if sub else 0)
            for i, ln in enumerate(lines):
                self.text(x + w / 2, y0 + i * (size + 3), ln, size, C["text"], "bold", "middle")
            if sub:
                for i, ln in enumerate(sub.split("\n")):
                    self.text(x + w / 2, y0 + len(lines) * (size + 3) + 2 + i * 15, ln, 12, C["muted"], "normal", "middle")

    def line(self, pts, color, width=3, dash=None, arrow=False):
        d = " ".join(f"{'M' if i == 0 else 'L'}{x},{y}" for i, (x, y) in enumerate(pts))
        da = f' stroke-dasharray="{dash}"' if dash else ""
        mk = f' marker-end="url(#a{color[1:]})"' if arrow else ""
        self.parts.append(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{width}"{da}{mk} stroke-linejoin="round"/>')

    def label(self, x, y, s, color=None, size=12, anchor="middle"):
        self.text(x, y, s, size, color or C["muted"], "normal", anchor)

    def legend(self, items, x=None, y=None):
        x = 24 if x is None else x
        y = self.h - 26 - 22 * ((len(items) + 2) // 3) if y is None else y
        self.text(x, y - 8, "Легенда:", 13, C["text"], "bold")
        for i, (color, name, kind) in enumerate(items):
            cx = x + (i % 3) * 300
            cy = y + 14 + (i // 3) * 22
            if kind == "line":
                self.line([(cx, cy - 4), (cx + 34, cy - 4)], color, 3)
            elif kind == "dash":
                self.line([(cx, cy - 4), (cx + 34, cy - 4)], color, 3, "6 4")
            else:
                self.parts.append(f'<rect x="{cx}" y="{cy - 12}" width="34" height="14" rx="3" fill="{color}" fill-opacity="0.35" stroke="{color}"/>')
            self.text(cx + 44, cy, name, 12, C["muted"])

    def warning(self, s, y=None):
        y = y or 84
        self.parts.append(f'<rect x="24" y="{y - 18}" width="{self.w - 48}" height="28" rx="6" fill="{C["danger"]}" fill-opacity="0.15" stroke="{C["danger"]}"/>')
        self.text(self.w / 2, y, s, 13, "#fecaca", "bold", "middle")

    def save(self, name):
        colors = {C[k] for k in C}
        defs = "".join(
            f'<marker id="a{c[1:]}" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse">'
            f'<path d="M0,0 L10,5 L0,10 z" fill="{c}"/></marker>' for c in colors)
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" viewBox="0 0 {self.w} {self.h}">'
               f'<defs>{defs}</defs>' + "".join(self.parts) + "</svg>\n")
        (OUT / name).write_text(svg, encoding="utf-8")
        print("wrote", name)


# 1 ---------------------------------------------------------------- architecture
s = Svg(1100, 620, "Обща архитектура на BDS SmartDrive 4WD", "СОФТУЕРНА АРХИТЕКТУРА", "Телефон (BLE central) ↔ ESP32 (BLE peripheral) ↔ драйвер ↔ мотори")
s.box(40, 110, 300, 360, "", C["panel"], C["accent"])
s.text(190, 138, "Android приложение", 16, C["accent"], "bold", "middle")
for i, (n, sub) in enumerate([("UI (Compose)", "Табло, Управление, Радар..."), ("SmartDriveController", "HELLO, ARM, DRIVE 20 Hz"),
                              ("Transport (интерфейс)", "BleTransport | DemoTransport"), ("Codec", "протокол v1 + CRC-8")]):
    s.box(60, 155 + i * 76, 260, 62, n, C["bg"], C["line"], sub, size=13)
s.box(420, 210, 240, 140, "Bluetooth Low Energy", C["bg"], C["purple"], "GATT услуга, 6 характеристики\n≤ 20 байта на кадър\nбез интернет", size=14)
s.line([(340, 280), (418, 280)], C["purple"], 3, arrow=True)
s.line([(420, 300), (342, 300)], C["purple"], 3, arrow=True)
s.box(740, 110, 320, 360, "", C["panel"], C["ok"])
s.text(900, 138, "ESP32 firmware", 16, C["ok"], "bold", "middle")
for i, (n, sub) in enumerate([("BLE Manager (NimBLE)", "опашка към loop()"), ("SmartDriveCore", "state machine, watchdog, E-STOP"),
                              ("MotorController", "рампа, trim, инверсия"), ("IMotorDriver", "SAFE | TB6612 | DRV8833 | L298N")]):
    s.box(760, 155 + i * 76, 280, 62, n, C["bg"], C["line"], sub, size=13)
s.line([(660, 280), (738, 280)], C["purple"], 3, arrow=True)
s.line([(740, 300), (662, 300)], C["purple"], 3, arrow=True)
s.box(760, 500, 130, 56, "Драйвер\n(H-bridge)", C["bg"], C["motor"], size=13)
s.box(910, 500, 130, 56, "4 × TT мотор\nляво | дясно", C["bg"], C["motor"], size=13)
s.line([(900, 470), (825, 498)], C["motor"], 3, arrow=True)
s.line([(890, 528), (908, 528)], C["motor"], 3, arrow=True)
s.box(420, 400, 240, 70, "Симулатор (браузър)", C["bg"], C["warn"], "същият протокол, виртуален ESP32", size=13)
s.legend([(C["purple"], "BLE кадри (бинарен протокол)", "line"), (C["motor"], "моторна верига (мощност)", "line"),
          (C["accent"], "приложение", "box"), (C["ok"], "firmware", "box"), (C["warn"], "симулация (без хардуер)", "box")])
s.save("01_architecture.svg")

# 2 ---------------------------------------------------------------- chassis (v1.1 real layout)
s = Svg(900, 680, "Шаси отгоре — реално разположение (v1.1)", "ПО ОПИСАНИЕ НА ПОТРЕБИТЕЛЯ", "Стрелката сочи НАПРЕД. Номерацията на моторите е тази, която сте задали.")
s.box(300, 120, 300, 440, "", "#0f2547", C["accent"], rx=24)
s.parts.append(f'<path d="M450,132 L430,160 L470,160 Z" fill="{C["text"]}"/>')
s.text(450, 177, "НАПРЕД", 12, C["text"], "bold", "middle")
for (x, y, n, sub) in [(240, 150, "M1", "преден ляв"), (600, 150, "M2", "преден десен"), (240, 420, "M3", "заден ляв"), (600, 420, "M4", "заден десен")]:
    s.box(x, y, 60, 100, "", C["black"], C["motor"], rx=8)
    s.text(x + 30 + (-70 if x < 300 else 70), y + 45, n, 15, C["motor"], "bold", "middle")
    s.text(x + 30 + (-70 if x < 300 else 70), y + 63, sub, 12, C["muted"], "normal", "middle")
s.box(405, 96, 90, 24, "HC-SR04", C["bg"], C["accent"], size=11, rx=6)
s.box(395, 190, 110, 40, "MPU6050", C["bg"], C["purple"], "малък breadboard", size=11, rx=6)
s.box(330, 255, 170, 110, "ESP32", C["bg"], C["ok"], "основен breadboard", size=14)
s.box(510, 270, 75, 80, "L293D", C["bg"], C["motor"], "DIP-16", size=12, rx=6)
s.box(350, 395, 200, 60, "Батерии 4×AA", C["bg"], C["power"], "6 V, цинк-въглерод", size=13)
s.box(385, 470, 130, 40, "ACS712 (?)", C["bg"], C["purple"], size=12, rx=6)
s.label(150, 330, "ЛЯВА ГРУПА: M1 + M3", C["accent"], 14)
s.label(750, 330, "ДЯСНА ГРУПА: M2 + M4", C["accent"], 14)
s.legend([(C["motor"], "мотор / драйвер", "box"), (C["ok"], "ESP32", "box"), (C["power"], "батерии", "box"),
          (C["accent"], "HC-SR04 (неподвижен)", "box"), (C["purple"], "MPU6050 / ACS712", "box")])
s.save("02_chassis_top_view.svg")

# 3 ---------------------------------------------------------------- motor grouping
s = Svg(1100, 600, "Групиране на моторите по страни (differential drive)", "ПРЕДВАРИТЕЛНА СХЕМА",
        "Вариант А: 2 канала (два мотора паралелно на канал) · Вариант Б: 4 канала (два драйвера)")
s.warning("Вариант А е допустим САМО ако каналът издържа сумарния ток на ДВАТА мотора, включително пусковия и блокиращия.")
s.text(270, 130, "Вариант А — 2 канала", 16, C["accent"], "bold", "middle")
s.box(190, 230, 160, 120, "Драйвер\nканал A | канал B", C["bg"], C["motor"], size=13)
for i, (y, n) in enumerate([(160, "M1 преден ляв"), (300, "M3 заден ляв")]):
    s.box(30, y, 120, 50, n, C["black"], C["motor"], size=12)
    s.line([(150, y + 25), (190, 260 + i * 10)], C["motor"], 3)
for i, (y, n) in enumerate([(160, "M2 преден десен"), (300, "M4 заден десен")]):
    s.box(390, y, 120, 50, n, C["black"], C["motor"], size=12)
    s.line([(390, y + 25), (350, 300 + i * 10)], C["motor"], 3)
s.label(270, 380, "OUT A → M1 ∥ M3 (лява)    OUT B → M2 ∥ M4 (дясна)", C["muted"], 12)
s.text(820, 130, "Вариант Б — 4 канала (GroupedMotorDriver)", 16, C["accent"], "bold", "middle")
s.box(740, 160, 160, 80, "Драйвер 1 (преден)\nA | B", C["bg"], C["motor"], size=12)
s.box(740, 300, 160, 80, "Драйвер 2 (заден)\nA | B", C["bg"], C["motor"], size=12)
for (x, y, n, tx) in [(590, 170, "M1 преден ляв", 740), (590, 310, "M3 заден ляв", 740), (950, 170, "M2 преден десен", 900), (950, 310, "M4 заден десен", 900)]:
    s.box(x, y, 120, 50, n, C["black"], C["motor"], size=12)
    s.line([(x + (120 if x < 740 else 0), y + 25), (tx, y + 30)], C["motor"], 3)
s.label(820, 410, "Софтуерно: drive(ЛЯВО) → канал A на двата драйвера", C["muted"], 12)
s.box(60, 440, 980, 70, "", C["panel"], C["line"])
s.text(80, 466, "Посока: смяната на двата проводника на мотора обръща посоката му. Червеният проводник НЕ гарантира посока „напред“.", 13, C["text"])
s.text(80, 490, "Ако страна се върти обратно — разменете проводниците ИЛИ включете INVERT_LEFT / INVERT_RIGHT в Настройки (docs/09_CALIBRATION_BG.md).", 13, C["muted"])
s.legend([(C["motor"], "моторен проводник / мотор", "line"), (C["motor"], "драйвер", "box")])
s.save("03_motor_grouping.svg")

# 4 ---------------------------------------------------------------- power
s = Svg(1100, 660, "Разпределение на захранването", "ПРЕДВАРИТЕЛНА СХЕМА — НЕ ВКЛЮЧВАЙТЕ",
        "Препоръчана схема за първи тестове: отделно захранване за логиката и за моторите, обща маса (GND).")
s.warning("НЕ подавайте 6 V към 3V3 на ESP32. НЕ ползвайте непотвърдения DC адаптер. НЕ прекарвайте моторния ток през breadboard.")
s.box(40, 140, 220, 90, "Power bank (USB 5 V)", C["bg"], C["power"], "само за ESP32 (логика)", size=14)
s.box(380, 140, 220, 90, "ESP32 DevKit", C["bg"], C["ok"], "захранен през Micro USB", size=14)
s.line([(260, 185), (378, 185)], C["power"], 4, arrow=True)
s.label(320, 175, "USB 5 V", C["power"])
s.box(40, 320, 220, 110, "Батерия за моторите", C["bg"], C["power"], "напр. 4×AA NiMH (≈4.8 V)\nили друга — след валидация", size=14)
s.box(330, 330, 70, 40, "Ключ", C["bg"], C["warn"], size=12, rx=6)
s.box(420, 330, 90, 40, "Предпазител", C["bg"], C["warn"], size=12, rx=6)
s.box(560, 300, 220, 130, "Моторен драйвер", C["bg"], C["motor"], "VM = мотори\nVCC = 3.3 V логика\nSTBY/EN = GPIO23 + 10 kΩ", size=14)
s.box(850, 300, 200, 130, "4 × TT мотор", C["bg"], C["motor"], "ляво | дясно", size=14)
s.line([(260, 350), (328, 350)], C["power"], 4, arrow=True)
s.line([(400, 350), (418, 350)], C["power"], 4, arrow=True)
s.line([(510, 350), (558, 350)], C["power"], 4, arrow=True)
s.line([(780, 365), (848, 365)], C["motor"], 4, arrow=True)
s.line([(490, 230), (490, 290), (600, 290), (600, 298)], C["logic"], 3, arrow=True)
s.label(545, 282, "GPIO + 3V3 (логика)", C["logic"])
s.line([(150, 430), (150, 520), (670, 520), (670, 432)], C["gnd"], 3, "8 5")
s.line([(470, 520), (470, 232)], C["gnd"], 3, "8 5")
s.label(400, 540, "ОБЩА МАСА (GND): минус на батерията ↔ GND на драйвера ↔ GND на ESP32", C["gnd"], 13)
s.box(850, 140, 200, 90, "Кондензатор 100 nF\nна всеки мотор", C["bg"], C["accent"], "+ 100–470 µF на VM", size=12)
s.legend([(C["power"], "захранване (+)", "line"), (C["gnd"], "маса (GND)", "dash"), (C["logic"], "логически сигнали 3.3 V", "line"),
          (C["motor"], "моторен ток", "line"), (C["warn"], "защита (ключ/предпазител)", "box")])
s.save("04_power_distribution.svg")

# 5 ---------------------------------------------------------------- BLE
s = Svg(1100, 640, "BLE комуникация — GATT услуга и жизнен цикъл", "ПРОТОКОЛ v1", "Услуга b0d50001-4a7e-4c1b-9e2d-7f3c5a8b1e60 · всички кадри ≤ 20 байта")
rows = [("DRIVE", "…0002", "Write / Write No Resp.", "DRIVE, STOP, E-STOP, HEARTBEAT", C["accent"]),
        ("SYSTEM", "…0003", "Write", "HELLO, ARM, DISARM, CONFIG, SERVO…", C["accent"]),
        ("TELEMETRY", "…0004", "Notify", "STATE 10 Hz, SENSORS 5 Hz, DIAG 1 Hz, RADAR", C["ok"]),
        ("CONFIGURATION", "…0005", "Notify / Read", "CONFIG_VALUE", C["ok"]),
        ("DEVICE_INFO", "…0006", "Read / Notify", "версия, профил, възможности", C["ok"]),
        ("EVENTS", "…0007", "Notify", "ACK, ERROR, SAFETY_EVENT", C["ok"])]
for i, (n, u, p, m, col) in enumerate(rows):
    y = 100 + i * 46
    s.box(30, y, 170, 38, n, C["bg"], col, size=13, rx=6)
    s.text(215, y + 24, u, 13, C["muted"])
    s.text(290, y + 24, p, 13, C["text"])
    s.text(470, y + 24, m, 13, C["muted"])
s.text(30, 405, "Кадър: [версия u8][тип u8][seq u16 LE][данни…][CRC-8]", 14, C["text"], "bold")
s.text(30, 428, "DRIVE (8 B): 01 10 SS SS L(i8) R(i8) FLAGS CRC   ·   E-STOP (5 B): 01 05 SS SS CRC", 13, C["muted"])
s.text(800, 120, "Жизнен цикъл", 15, C["accent"], "bold", "middle")
steps = ["Сканиране (UUID / име)", "Свързване + MTU 185", "Абонамент за известия", "HELLO → DEVICE_INFO", "ARM (само от потребителя)",
         "DRIVE на 50 ms, HEARTBEAT 500 ms", "Прекъсване → мотори OFF"]
for i, st in enumerate(steps):
    s.box(690, 135 + i * 42, 220, 32, st, C["bg"], C["danger"] if i == 6 else C["line"], size=12, rx=6)
    if i < len(steps) - 1:
        s.line([(800, 167 + i * 42), (800, 175 + i * 42)], C["accent"], 2, arrow=True)
s.legend([(C["accent"], "запис (телефон → ESP32)", "box"), (C["ok"], "известие (ESP32 → телефон)", "box"),
          (C["danger"], "безопасно поведение", "box")])
s.save("05_ble_communication.svg")

# 6 ---------------------------------------------------------------- pinout
s = Svg(1100, 760, "ESP32 DevKit (38 pin) — предварителен pin map", "ПРЕДВАРИТЕЛНА СХЕМА",
        "Подреждането на изводите зависи от конкретната платка — сверете надписите ВЪРХУ ВАШАТА платка.")
s.box(420, 110, 260, 540, "", "#0f2547", C["ok"], rx=16)
s.text(550, 380, "ESP32", 26, C["ok"], "bold", "middle")
s.text(550, 405, "WROOM-32", 14, C["muted"], "normal", "middle")
s.box(510, 625, 80, 30, "USB", C["bg"], C["line"], size=12, rx=4)
left = [("3V3", C["power"], "3.3 V изход (≤ ~500 mA общо)"), ("EN", C["muted"], "рестарт"), ("GPIO36", C["muted"], "свободен (само вход)"),
        ("GPIO39", C["muted"], "свободен (само вход)"), ("GPIO34", C["purple"], "ACS712 (през делител!) — само вход"),
        ("GPIO35", C["muted"], "свободен (само вход)"), ("GPIO32", C["motor"], "ДЯСНО посока A (BIN1/IN3)"),
        ("GPIO33", C["motor"], "ДЯСНО посока B (BIN2/IN4)"), ("GPIO25", C["motor"], "ЛЯВО посока A (AIN1/IN1)"),
        ("GPIO26", C["motor"], "ЛЯВО посока B (AIN2/IN2)"), ("GPIO27", C["motor"], "ЛЯВО PWM (PWMA/ENA)"),
        ("GPIO14", C["motor"], "ДЯСНО PWM (PWMB/ENB)"), ("GPIO12", C["danger"], "strapping — НЕ ползвай"),
        ("GND", C["gnd"], "маса"), ("GPIO13", C["accent"], "SG90 сигнал"), ("GPIO9-11", C["danger"], "FLASH — ЗАБРАНЕНИ"),
        ("5V/VIN", C["power"], "5 V (само регулирани 5 V!)")]
right = [("GND", C["gnd"], "маса"), ("GPIO23", C["logic"], "STBY / nSLEEP (+10 kΩ към GND)"), ("GPIO22", C["muted"], "свободен"),
         ("TX0", C["muted"], "сериен (USB)"), ("RX0", C["muted"], "сериен (USB)"), ("GPIO21", C["muted"], "свободен"),
         ("GND", C["gnd"], "маса"), ("GPIO19", C["accent"], "HC-SR04 ECHO (през делител!)"), ("GPIO18", C["accent"], "HC-SR04 TRIG"),
         ("GPIO5", C["danger"], "strapping"), ("GPIO17", C["muted"], "свободен"), ("GPIO16", C["muted"], "свободен"),
         ("GPIO4", C["muted"], "свободен"), ("GPIO0", C["danger"], "BOOT — strapping"), ("GPIO2", C["danger"], "strapping / LED"),
         ("GPIO15", C["danger"], "strapping"), ("GPIO6-8", C["danger"], "FLASH — ЗАБРАНЕНИ")]
for i, (n, col, d) in enumerate(left):
    y = 130 + i * 29
    s.parts.append(f'<circle cx="420" cy="{y}" r="6" fill="{col}"/>')
    s.text(410, y + 5, n, 13, col, "bold", "end")
    s.text(320, y + 5, d, 12, C["muted"], "normal", "end")
for i, (n, col, d) in enumerate(right):
    y = 130 + i * 29
    s.parts.append(f'<circle cx="680" cy="{y}" r="6" fill="{col}"/>')
    s.text(690, y + 5, n, 13, col, "bold")
    s.text(760, y + 5, d, 12, C["muted"])
s.legend([(C["motor"], "моторен драйвер (профил TB6612/L298N)", "box"), (C["logic"], "разрешаване на драйвера", "box"),
          (C["accent"], "сензори / серво", "box"), (C["purple"], "аналогов вход", "box"), (C["danger"], "забранени / strapping", "box"),
          (C["power"], "захранване", "box")], y=700)
s.save("06_esp32_pinout.svg")

# 7 ---------------------------------------------------------------- breadboard
s = Svg(1100, 560, "Как е свързан breadboard отвътре", "ОБЯСНИТЕЛНА СХЕМА", "Отворите в един ред от 5 са свързани помежду си. Захранващите шини са по дължина.")
s.box(60, 110, 980, 330, "", "#e5e7eb", "#9ca3af", rx=12)
for side, y in (("top", 125), ("bot", 400)):
    s.parts.append(f'<rect x="80" y="{y}" width="940" height="26" fill="#fde2e2" stroke="{C["power"]}"/>')
    s.parts.append(f'<rect x="80" y="{y + 26}" width="940" height="0" />')
    for k in range(40):
        s.parts.append(f'<circle cx="{100 + k * 23}" cy="{y + 13}" r="4" fill="#374151"/>')
s.text(84, 120, "+ шина (червена линия) — свързана по цялата дължина", 12, C["red"], "bold")
s.text(84, 448, "− шина (синя линия) — GND", 12, "#1d4ed8", "bold")
for col in range(30):
    x = 110 + col * 31
    for row in range(5):
        s.parts.append(f'<circle cx="{x}" cy="{175 + row * 20}" r="4" fill="#374151"/>')
        s.parts.append(f'<circle cx="{x}" cy="{290 + row * 20}" r="4" fill="#374151"/>')
s.parts.append(f'<rect x="{110 + 4 * 31 - 9}" y="165" width="18" height="100" rx="6" fill="none" stroke="{C["ok"]}" stroke-width="3"/>')
s.parts.append(f'<rect x="{110 + 4 * 31 - 9}" y="280" width="18" height="100" rx="6" fill="none" stroke="{C["blue"]}" stroke-width="3"/>')
s.parts.append(f'<rect x="80" y="268" width="940" height="8" fill="#9ca3af"/>')
s.text(560, 274, "канал в средата — разделя горната и долната половина", 11, "#111827", "normal", "middle")
s.label(300, 160, "← тези 5 отвора са ЕДНА точка", "#065f46", 12)
s.warning("Breadboard и тънките Dupont кабели НЕ са за моторния ток (до няколко ампера). Само за логически сигнали.", 500)
s.legend([(C["ok"], "свързани отвори (горна половина)", "box"), (C["blue"], "свързани отвори (долна половина)", "box"),
          (C["power"], "захранваща шина", "box")], y=528 - 0)
s.save("07_breadboard.svg")

# 8 ---------------------------------------------------------------- HC-SR04 divider
s = Svg(1000, 560, "HC-SR04 — делител на напрежение за ECHO", "ПРЕДВАРИТЕЛНА СХЕМА", "ECHO излиза с 5 V. GPIO на ESP32 издържат максимум 3.3 V (абсолютно ≤ 3.6 V).")
s.box(60, 140, 200, 220, "HC-SR04", C["bg"], C["accent"])
for i, (n, col) in enumerate([("VCC", C["power"]), ("TRIG", C["sig"]), ("ECHO", C["warn"]), ("GND", C["gnd"])]):
    s.text(270, 175 + i * 50, n, 13, col, "bold")
s.box(740, 140, 200, 220, "ESP32", C["bg"], C["ok"])
for i, (n, col) in enumerate([("5V (VIN)", C["power"]), ("GPIO18", C["sig"]), ("GPIO19", C["warn"]), ("GND", C["gnd"])]):
    s.text(730, 175 + i * 50, n, 13, col, "bold", "end")
s.line([(320, 170), (650, 170)], C["power"], 3)
s.line([(320, 220), (650, 220)], C["sig"], 3)
s.label(480, 212, "TRIG: 3.3 V от ESP32 е достатъчно", C["muted"])
s.line([(320, 270), (400, 270)], C["warn"], 3)
s.parts.append(f'<rect x="400" y="258" width="70" height="24" rx="4" fill="#f5d0a9" stroke="#92400e"/>')
s.text(435, 300, "R1 = 1 kΩ", 13, C["text"], "bold", "middle")
s.line([(470, 270), (650, 270)], C["warn"], 3)
s.parts.append(f'<circle cx="540" cy="270" r="5" fill="{C["warn"]}"/>')
s.line([(540, 270), (540, 300)], C["warn"], 3)
s.parts.append(f'<rect x="528" y="300" width="24" height="60" rx="4" fill="#f5d0a9" stroke="#92400e"/>')
s.text(560, 340, "R2 = 2 kΩ (2 × 1 kΩ)", 13, C["text"], "bold")
s.line([(540, 360), (540, 380)], C["gnd"], 3)
s.line([(320, 320), (380, 320), (380, 380), (650, 380)], C["gnd"], 3, "8 5")
s.text(500, 430, "U(GPIO19) = 5 V × R2 / (R1 + R2) = 5 × 2 / 3 ≈ 3.33 V", 15, C["ok"], "bold", "middle")
s.text(500, 455, "Алтернатива: 10 kΩ + 20 kΩ, или готов level shifter. Активирайте сензора във firmware чак след проверка с мултиметър.", 12, C["muted"], "normal", "middle")
s.legend([(C["power"], "5 V", "line"), (C["sig"], "TRIG (3.3 V)", "line"), (C["warn"], "ECHO (5 V → 3.3 V)", "line"), (C["gnd"], "GND", "dash")])
s.save("08_hcsr04_voltage_divider.svg")

# 9 ---------------------------------------------------------------- ACS712
s = Svg(1000, 560, "ACS712 — измерване на ток (концепция)", "ПРЕДВАРИТЕЛНА СХЕМА", "Сензорът е ПОСЛЕДОВАТЕЛНО във веригата на моторите — никога паралелно на батерията.")
s.warning("Свързване паралелно на батерията = късо съединение! Токът минава ПРЕЗ двата винта на ACS712.")
s.box(60, 160, 170, 100, "Батерия\n(мотори)", C["bg"], C["power"])
s.box(330, 160, 200, 100, "ACS712", C["bg"], C["purple"], "IP+     IP−", size=15)
s.box(640, 160, 170, 100, "Драйвер VM", C["bg"], C["motor"])
s.line([(230, 190), (328, 190)], C["power"], 4, arrow=True)
s.line([(530, 190), (638, 190)], C["power"], 4, arrow=True)
s.label(280, 180, "+", C["power"], 16)
s.line([(725, 260), (725, 300), (145, 300), (145, 262)], C["gnd"], 3, "8 5")
s.label(430, 320, "връщане (−) директно към батерията", C["gnd"])
s.box(330, 360, 200, 80, "OUT (0–5 V)\nVCC 5 V · GND", C["bg"], C["purple"], size=13)
s.line([(430, 260), (430, 358)], C["purple"], 2, "4 3")
s.parts.append(f'<rect x="580" y="388" width="70" height="24" rx="4" fill="#f5d0a9" stroke="#92400e"/>')
s.text(615, 430, "10 kΩ", 12, C["text"], "bold", "middle")
s.line([(530, 400), (580, 400)], C["purple"], 3)
s.line([(650, 400), (760, 400)], C["purple"], 3)
s.parts.append(f'<rect x="690" y="410" width="24" height="50" rx="4" fill="#f5d0a9" stroke="#92400e"/>')
s.text(722, 448, "20 kΩ → GND", 12, C["text"], "bold")
s.box(770, 370, 170, 60, "ESP32 GPIO34", C["bg"], C["ok"], "ADC1, ≤ 3.3 V", size=13)
s.text(500, 495, "5A: 185 mV/A · 20A: 100 mV/A · 30A: 66 mV/A — вариантът се чете от надписа на чипа. Нулата се калибрира при изключени мотори.", 12, C["muted"], "normal", "middle")
s.legend([(C["power"], "измерван ток", "line"), (C["purple"], "аналогов сигнал", "line"), (C["gnd"], "GND", "dash")])
s.save("09_acs712_concept.svg")

# 10 --------------------------------------------------------------- servo power
s = Svg(1000, 520, "SG90 — захранване на сервото", "ПРЕДВАРИТЕЛНА СХЕМА", "Сервото НЕ се захранва от 3V3 извода на ESP32.")
s.box(60, 150, 220, 100, "5 V регулатор\n(DC-DC buck ≥ 1 A)", C["bg"], C["power"], size=14)
s.box(400, 150, 200, 140, "SG90", C["bg"], C["accent"], "кафяв = GND\nчервен = +5 V\nоранжев = сигнал", size=15)
s.box(720, 150, 200, 100, "ESP32", C["bg"], C["ok"], "GPIO13 (PWM 50 Hz)", size=14)
s.line([(280, 185), (398, 185)], C["power"], 4, arrow=True)
s.label(340, 175, "+5 V", C["power"])
s.line([(718, 200), (602, 200)], C["sig"], 3, arrow=True)
s.label(660, 190, "сигнал", C["sig"])
s.line([(170, 250), (170, 360), (500, 360), (500, 292)], C["gnd"], 3, "8 5")
s.line([(500, 360), (820, 360), (820, 252)], C["gnd"], 3, "8 5")
s.label(500, 385, "ОБЩА МАСА: GND регулатор ↔ GND серво ↔ GND ESP32", C["gnd"], 13)
s.text(500, 430, "Кондензатор 220–470 µF до сервото срещу спадане на напрежението. Начални граници 30°–150° (конфигурируеми).", 12, C["muted"], "normal", "middle")
s.legend([(C["power"], "+5 V", "line"), (C["sig"], "сигнал 3.3 V", "line"), (C["gnd"], "GND", "dash")])
s.save("10_servo_power.svg")

# 11 --------------------------------------------------------------- state machine
s = Svg(1150, 640, "Система от състояния и аварийно спиране (firmware)", "ПОТВЪРДЕНА В ТЕСТОВЕ (СОФТУЕР)", "Проверено с 63 native теста + симулатор. Не е safety-certified.")
pos = {"BOOTING": (60, 120), "DISARMED": (60, 270), "CONNECTED": (330, 270), "ARMED": (600, 270), "DRIVING": (870, 170),
       "STOPPED": (870, 370), "EMERGENCY_STOP": (330, 480), "FAULT": (60, 480)}
cols = {"EMERGENCY_STOP": C["danger"], "FAULT": C["danger"], "DRIVING": C["ok"], "ARMED": C["ok"]}
for n, (x, y) in pos.items():
    s.box(x, y, 210, 56, n, C["bg"], cols.get(n, C["accent"]), size=14)
def arrow(a, b, txt, dx=0, dy=0, color=None):
    (x1, y1), (x2, y2) = pos[a], pos[b]
    p1 = (x1 + 105 + dx, y1 + 28 + dy); p2 = (x2 + 105 + dx, y2 + 28 + dy)
    s.line([p1, p2], color or C["accent"], 2, arrow=True)
    s.label((p1[0] + p2[0]) / 2, (p1[1] + p2[1]) / 2 - 6, txt, C["muted"], 11)
s.line([(165, 176), (165, 268)], C["accent"], 2, arrow=True); s.label(230, 225, "init OK, мотори OFF", C["muted"], 11)
s.line([(270, 290), (328, 290)], C["accent"], 2, arrow=True); s.label(300, 282, "BLE", C["muted"], 11)
s.line([(328, 312), (270, 312)], C["muted"], 2, arrow=True); s.label(300, 330, "прекъсване", C["muted"], 11)
s.line([(540, 290), (598, 290)], C["ok"], 2, arrow=True); s.label(570, 282, "ARM", C["ok"], 11)
s.line([(598, 312), (540, 312)], C["warn"], 2, arrow=True); s.label(570, 340, "DISARM / watchdog", C["warn"], 11)
s.line([(810, 280), (868, 210)], C["ok"], 2, arrow=True); s.label(830, 230, "DRIVE ≠ 0", C["ok"], 11)
s.line([(868, 225), (812, 290)], C["muted"], 2, arrow=True); s.label(900, 262, "0 / 0", C["muted"], 11)
s.line([(975, 226), (975, 368)], C["warn"], 2, arrow=True); s.label(1030, 300, "STOP", C["warn"], 11)
s.line([(868, 398), (812, 306)], C["muted"], 2, arrow=True); s.label(800, 380, "DRIVE 0/0 (неутрално)", C["muted"], 11)
s.line([(705, 326), (480, 478)], C["danger"], 3, arrow=True); s.label(640, 420, "E-STOP (от всяко състояние)", C["danger"], 12)
s.line([(250, 480), (360, 328)], C["accent"], 2, arrow=True); s.label(255, 420, "CLEAR_FAULT", C["accent"], 11, "start")
s.line([(435, 478), (435, 330)], C["accent"], 2, arrow=True); s.label(520, 455, "CLEAR_FAULT → нов ARM", C["accent"], 11)
s.line([(165, 176), (60, 176), (40, 176), (40, 500), (58, 500)], C["danger"], 2, "6 4", arrow=True); s.label(48, 400, "невалидна\nконфиг.", C["danger"], 11, "start")
s.box(560, 470, 560, 110, "", C["panel"], C["line"])
s.text(575, 495, "При ВСЯКО преминаване към DISARMED/CONNECTED/E-STOP/FAULT моторите се изключват.", 12, C["text"])
s.text(575, 517, "Watchdog: няма валидна DRIVE команда > 350 ms → изход 0, DISARM, нужен е нов ARM.", 12, C["muted"])
s.text(575, 539, "HEARTBEAT НЕ поддържа движение. Reconnect НЕ възстановява ARM/скорост.", 12, C["muted"])
s.text(575, 561, "E-STOP е заключен: DRIVE и ARM се отхвърлят до CLEAR_FAULT.", 12, C["muted"])
s.legend([(C["ok"], "движение разрешено", "box"), (C["accent"], "безопасно, без движение", "box"), (C["danger"], "авария (заключено)", "box")], y=612)
s.save("11_state_machine.svg")


# 12 --------------------------------------------------------------- L293D pinout
s = Svg(1000, 660, "L293D DIP-16 — изводи и ролята им в проекта", "ПО ДОКУМЕНТАЦИЯТА (TI SLRS008)", "Гледан ОТГОРЕ. Вдлъбнатината (U) е ГОРЕ; пин 1 е горе вляво (често отбелязан с точка).")
s.box(380, 150, 240, 360, "", "#1f2937", C["muted"], rx=10)
s.parts.append(f'<path d="M480,150 a20,20 0 0,0 40,0" fill="{C["bg"]}" stroke="{C["muted"]}" stroke-width="2"/>')
s.parts.append(f'<circle cx="400" cy="172" r="5" fill="{C["muted"]}"/>')
s.text(500, 335, "L293D", 22, C["text"], "bold", "middle")
s.text(500, 360, "DIP-16", 13, C["muted"], "normal", "middle")
left = [(1, "EN1,2", "GPIO27 (PWM ляво) + 10 kΩ→GND", C["sig"]), (2, "1A", "GPIO25", C["logic"]), (3, "1Y", "M1 проводник 1", C["motor"]),
        (4, "GND", "обща маса", C["gnd"]), (5, "GND", "обща маса", C["gnd"]), (6, "2Y", "M1 проводник 2", C["motor"]),
        (7, "2A", "GPIO26", C["logic"]), (8, "VCC2", "+ моторно захранване (BLOCKED)", C["power"])]
right = [(16, "VCC1", "+5 V логика (5V/VIN)", C["power"]), (15, "4A", "GPIO33", C["logic"]), (14, "4Y", "M2 проводник 2", C["motor"]),
         (13, "GND", "обща маса", C["gnd"]), (12, "GND", "обща маса", C["gnd"]), (11, "3Y", "M2 проводник 1", C["motor"]),
         (10, "3A", "GPIO32", C["logic"]), (9, "EN3,4", "GPIO14 (PWM дясно) + 10 kΩ→GND", C["sig"])]
# пин 1 е долу вляво при U отляво: долният ред 1..8 отляво надясно, горният 16..9
for i, (n, name, use, col) in enumerate(left):
    y = 175 + i * 43
    s.parts.append(f'<rect x="350" y="{y - 8}" width="30" height="16" fill="#cbd5e1"/>')
    s.text(345, y + 5, f"{n} {name}", 13, col, "bold", "end")
    s.text(200, y + 5, use, 12, C["muted"], "normal", "end")
for i, (n, name, use, col) in enumerate(right):
    y = 175 + i * 43
    s.parts.append(f'<rect x="620" y="{y - 8}" width="30" height="16" fill="#cbd5e1"/>')
    s.text(655, y + 5, f"{name} {n}", 13, col, "bold")
    s.text(760, y + 5, use, 12, C["muted"])
s.text(500, 545, "600 mA/канал (1.2 A пик ≤ 100 µs) · пад ≈ 2.6 V · VCC1 4.5–7 V · VIH ≥ 2.3 V (3.3 V GPIO е ОК) · PWM ≤ 5 kHz", 13, C["warn"], "normal", "middle")
s.legend([(C["logic"], "посока (IN)", "box"), (C["sig"], "PWM / EN", "box"), (C["motor"], "изход към мотор", "box"),
          (C["power"], "захранване", "box"), (C["gnd"], "GND (и топлоотвеждане)", "box")], y=600)
s.save("12_l293d_pinout.svg")

# 13 --------------------------------------------------------------- L293D variant A wiring
s = Svg(1100, 660, "L293D — вариант A (един мотор на канал): ESP32 ↔ L293D ↔ M1, M2", "ПРЕДВАРИТЕЛНА СХЕМА — BLOCKED",
        "M3 и M4 НЕ се свързват. Моторното захранване остава изключено, докато не бъде валидирано.")
s.warning("BLOCKED: липсват подходящи батерии, прекъсвач, предпазител, 10 kΩ резистори, кондензатори и мултиметър.")
s.box(40, 130, 230, 420, "", C["panel"], C["ok"])
s.text(155, 155, "ESP32", 16, C["ok"], "bold", "middle")
YEL = "#facc15"
esp = [("GPIO27", YEL), ("GPIO25", C["logic"]), ("GPIO26", C["logic"]), ("GPIO14", YEL), ("GPIO32", C["logic"]), ("GPIO33", C["logic"]), ("5V/VIN", C["power"]), ("GND", C["gnd"])]
l = [("1 EN1,2", 0), ("2 1A", 1), ("7 2A", 2), ("9 EN3,4", 3), ("10 3A", 4), ("15 4A", 5), ("16 VCC1", 6), ("4,5,12,13 GND", 7)]
s.box(470, 130, 220, 420, "", "#1f2937", C["motor"])
s.text(580, 155, "L293D", 16, C["motor"], "bold", "middle")
for i, (n, col) in enumerate(esp):
    y = 190 + i * 44
    s.text(250, y + 5, n, 13, col, "bold", "end")
    s.text(490, y + 5, l[i][0], 13, col, "bold")
    s.line([(258, y), (482, y)], col, 3, "6 4" if col == C["gnd"] else None)
s.text(370, 180, "цвят / Dupont M-M", 11, C["muted"], "normal", "middle")
for y in (190, 322):
    s.parts.append(f'<rect x="440" y="{y - 30}" width="26" height="12" fill="#f5d0a9" stroke="#92400e"/>')
    s.line([(453, y - 18), (453, y)], "#f5d0a9", 2)
    s.text(436, y - 34, "10 kΩ → GND", 10, C["muted"], "normal", "end")
s.box(800, 170, 160, 70, "M1 преден ляв", C["black"], C["motor"], "пинове 3 и 6", size=13)
s.box(800, 330, 160, 70, "M2 преден десен", C["black"], C["motor"], "пинове 11 и 14", size=13)
s.line([(690, 205), (798, 205)], C["motor"], 4)
s.line([(690, 365), (798, 365)], C["motor"], 4)
s.box(740, 460, 340, 80, "VCC2 (пин 8) ← прекъсвач ← предпазител ← +", C["bg"], C["danger"], "BLOCKED — оставете НЕСВЪРЗАН", size=12)
s.box(800, 255, 160, 50, "M3, M4", C["bg"], C["muted"], "НЕ се свързват", size=12)
s.legend([(C["logic"], "посока — зелен кабел", "line"), (YEL, "PWM/EN — жълт кабел", "line"), (C["power"], "+5 V — червен кабел", "line"),
          (C["gnd"], "GND — черен кабел", "dash"), (C["motor"], "мотор (дебел проводник)", "line")])
s.save("13_l293d_variant_a.svg")

# 14 --------------------------------------------------------------- MPU6050
s = Svg(1000, 520, "MPU6050 (GY-521) — I2C към ESP32", "ПРЕДВАРИТЕЛНА СХЕМА — BLOCKED (незапоени пинове)",
        "SDA = GPIO21, SCL = GPIO22 — проверени за конфликти с моторните и сензорните изводи.")
s.box(60, 130, 260, 300, "", C["panel"], C["purple"])
s.text(190, 155, "GY-521 / MPU6050", 15, C["purple"], "bold", "middle")
s.box(660, 130, 260, 300, "", C["panel"], C["ok"])
s.text(790, 155, "ESP32", 15, C["ok"], "bold", "middle")
rows = [("VCC", "3V3", "#f97316", "оранжев"), ("GND", "GND", C["gnd"], "черен"), ("SCL", "GPIO22", "#e5e7eb", "бял"),
        ("SDA", "GPIO21", "#3b82f6", "син"), ("AD0", "GND (адрес 0x68)", C["gnd"], "черен"), ("INT", "— не се свързва", C["muted"], "")]
for i, (a, b, col, cname) in enumerate(rows):
    y = 190 + i * 40
    s.text(300, y + 5, a, 14, col, "bold", "end")
    s.text(680, y + 5, b, 14, col, "bold")
    if b.startswith("—"):
        continue
    s.line([(308, y), (672, y)], col, 3, "6 4" if col == C["gnd"] else None)
    s.label(490, y - 6, f"{cname}, Dupont M-F", C["muted"], 11)
s.text(500, 470, "Оси при монтаж: X напред · Y наляво · Z нагоре. Изисква запоени пинове — притиснати незапоени пинове дават ненадежден контакт.", 12, C["muted"], "normal", "middle")
s.legend([("#f97316", "3.3 V", "line"), (C["gnd"], "GND", "dash"), ("#3b82f6", "SDA", "line"), ("#e5e7eb", "SCL", "line")], y=492)
s.save("14_mpu6050_i2c.svg")

# 15 --------------------------------------------------------------- power architecture v1.1
s = Svg(1150, 640, "Захранваща архитектура v1.1 (бъдещо свързване)", "ПРЕДВАРИТЕЛНА СХЕМА — МОТОРНОТО ЗАХРАНВАНЕ Е BLOCKED",
        "Отделно логическо (USB) и моторно захранване, обща маса, прекъсвач, предпазител, филтриране.")
s.warning("Наличните цинк-въглеродни батерии НЕ са подходящи за моторите. Не подавайте 6 V към 3V3 или VIN.")
chain = [("Батерия +", C["power"]), ("Главен\nпрекъсвач", C["warn"]), ("Предпазител\n(напр. 1 A бавен)", C["warn"]),
         ("ACS712\nIP+ → IP−", C["purple"]), ("220–470 µF\n∥ 100 nF", C["accent"]), ("L293D VCC2\n(пин 8)", C["motor"])]
for i, (n, col) in enumerate(chain):
    x = 30 + i * 185
    s.box(x, 150, 160, 80, n, C["bg"], col, size=13)
    if i:
        s.line([(x - 25, 190), (x - 2, 190)], C["power"], 4, arrow=True)
s.box(30, 300, 200, 80, "USB / power bank", C["bg"], C["power"], "само логика", size=13)
s.box(300, 300, 200, 80, "ESP32", C["bg"], C["ok"], "brownout детектор", size=14)
s.box(580, 300, 220, 80, "L293D VCC1 (пин 16)", C["bg"], C["motor"], "+5 V от 5V/VIN · 100 nF", size=12)
s.line([(230, 340), (298, 340)], C["power"], 4, arrow=True)
s.line([(500, 340), (578, 340)], C["power"], 3, arrow=True)
s.label(540, 330, "5 V", C["power"])
s.box(860, 290, 260, 100, "M1, M2 (вариант A)", C["black"], C["motor"], "100 nF на клемите на всеки мотор", size=13)
s.line([(1000, 230), (1000, 288)], C["motor"], 4, arrow=True)
s.line([(130, 380), (130, 470), (990, 470), (990, 392)], C["gnd"], 3, "8 5")
s.line([(400, 382), (400, 470)], C["gnd"], 3, "8 5")
s.line([(690, 382), (690, 470)], C["gnd"], 3, "8 5")
s.line([(110, 232), (20, 232), (20, 470), (130, 470)], C["gnd"], 3, "8 5")
s.label(560, 492, "ОБЩА МАСА: батерия − ↔ L293D GND (4,5,12,13) ↔ ESP32 GND ↔ сензори GND", C["gnd"], 13)
s.legend([(C["power"], "захранване +", "line"), (C["gnd"], "GND", "dash"), (C["warn"], "защита", "box"), (C["accent"], "филтриране", "box")])
s.save("15_power_architecture_v11.svg")

# 16 --------------------------------------------------------------- stages
s = Svg(1150, 600, "Етапи на свързване — какво е позволено сега", "СТАТУС КЪМ 2026-11-30", "Зелено = безопасно веднага · жълто = условно · червено = блокирано")
stages = [("0", "ESP32 само по USB", "esp32_safe, BLE, приложение", C["ok"], "БЕЗОПАСНО ВЕДНАГА"),
          ("1", "HC-SR04", "нужни 1 kΩ + 2 kΩ (делител ECHO)", C["warn"], "УСЛОВНО"),
          ("2", "MPU6050", "нужно запояване на пиновете", C["danger"], "BLOCKED"),
          ("3", "L293D логика", "нужни 2 × 10 kΩ pull-down", C["danger"], "BLOCKED"),
          ("4", "Мотори + захранване", "батерии, прекъсвач, предпазител, измервания", C["danger"], "BLOCKED"),
          ("5", "ACS712", "вариант + моторна верига", C["danger"], "BLOCKED")]
for i, (n, name, need, col, st) in enumerate(stages):
    x = 30 + (i % 3) * 370
    y = 110 + (i // 3) * 200
    s.box(x, y, 340, 160, "", C["panel"], col)
    s.text(x + 20, y + 40, f"Етап {n}", 15, col, "bold")
    s.text(x + 20, y + 72, name, 18, C["text"], "bold")
    s.text(x + 20, y + 102, need, 13, C["muted"])
    s.text(x + 20, y + 136, st, 14, col, "bold")
s.legend([(C["ok"], "безопасно", "box"), (C["warn"], "условно", "box"), (C["danger"], "блокирано", "box")])
s.save("16_wiring_stages_status.svg")
