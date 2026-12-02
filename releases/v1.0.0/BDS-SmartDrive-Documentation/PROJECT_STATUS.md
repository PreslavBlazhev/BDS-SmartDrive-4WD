# PROJECT STATUS — BDS SmartDrive 4WD v1.0.0

Обновено: 2026-11-30

## Текуща фаза

**PHASE 14 — Physical Integration Preparation: завършена.**
Следваща: **PHASE 15 — Hardware Validation** (изисква физическия хардуер, драйвер и измервания от потребителя).

| Фаза | Статус |
|---|---|
| 1 Environment Audit & Architecture | ✅ [docs/00_ENVIRONMENT_AUDIT.md](docs/00_ENVIRONMENT_AUDIT.md) |
| 2 Repository & Shared Protocol | ✅ `protocol/protocol.json` + генератор + вектори |
| 3 Firmware Core & Safety State Machine | ✅ |
| 4 Motor Driver Abstraction & Profiles | ✅ (профилите за драйвери са ПРЕДВАРИТЕЛНИ) |
| 5 BLE Communication | ✅ компилира се; ⚠ не е пускан на реален ESP32 |
| 6 Android Core | ✅ |
| 7 Premium UI & Multi-touch | ✅ (Splash и „Свързване“ проверени на емулатор Android 15; останалото — чрез JVM тестове) |
| 8 Simulator & Demo Transport | ✅ |
| 9 Optional Sensor Modules | ✅ код + тестове; изключени по подразбиране |
| 10 Automated Testing | ✅ 101 автоматични теста |
| 11 Hardware Documentation | ✅ docs 01–14 + 11 SVG диаграми |
| 12 Build Automation & APK | ✅ BUILD_ALL.bat, APK, .bin |
| 13 Final Software Audit | ✅ |
| 14 Physical Integration Preparation | ✅ чеклист, инвентар, липсващи компоненти |
| 15 Hardware Validation | ⛔ BLOCKED — няма драйвер, захранване, измервания |

## Software Readiness vs Hardware Readiness

| | Готовност | Обосновка |
|---|---|---|
| **Software Readiness** | **≈ 90%** | целият код, тестове, build, APK, firmware, симулатор, документация; липсва изпробване с реален телефон + ESP32 по BLE |
| **Hardware Readiness** | **≈ 10%** | налични: ESP32, шаси, мотори; **липсват** драйвер, подходящо захранване, ключ, предпазител; нищо не е измерено |

Физическият проект **не е завършен**: няма реално свързана и тествана количка.

## Завършени задачи

* Общ протокол v1 (C++/Kotlin/JS от един JSON), тестови вектори, CRC-8, rollover.
* Firmware: state machine, watchdog 350 ms, link timeout, заключващ E-STOP, рампи, trim, инверсия,
  мин. скорост, безопасна смяна на посоката, драйвери TB6612/DRV8833/L298N/4-канален/CUSTOM,
  SAFE и SIMULATION профили, HC-SR04 (ISR, медиана), SG90 (радар), ACS712 (калибрация), NVS, NimBLE.
* Android: 8 екрана, multi-touch, D-pad, BLE central с GATT опашка, Demo транспорт, BG/EN,
  runtime разрешения, жизнен цикъл (background/lock/focus/rotation), икона.
* Симулатор в браузъра с 2D свят, препятствия, ултразвук, радар, аварии, `?autodemo`.
* BUILD_ALL / FLASH_ESP32 / RUN_SIMULATOR / START_PROJECT; автоматичен тестов отчет.

## Незавършени задачи

* BLE тест с реален Samsung Galaxy A55 и ESP32 (`esp32_safe`) — **NOT RUN** (ESP32 не е свързан).
* `BDS_BLE_SECURITY=2` (сдвояване с код) — компилира се, не е изпробван на телефон.
* Инструментални Compose UI тестове на устройство — не са написани (логиката е покрита от JVM тестове).
* Проверка на емулатор (Android 15, 1080×2340): APK се инсталира и стартира, Splash и „Свързване“ се
  рендерират правилно (BG/EN, отстъпи). По-нататъшна интерактивна проверка е невъзможна: system_server на
  емулатора замръзва заради срив в неговия виртуален Bluetooth стек + софтуерен GPU. Препоръка: проверка на
  реален Galaxy A55 (Демо режим → Управление).
* Release подписване — процедура документирана, ключ не е създаден (не се пази в хранилището).
* Официални лога — място е подготвено (`assets/branding/`), файлове не са предоставени.

## Изпълнени тестове

| Набор | Тестове | Резултат |
|---|---:|---|
| Firmware native (Unity) | 63 | ✅ 63 PASS |
| Симулатор (node:test) | 14 | ✅ 14 PASS |
| Android JVM (JUnit) | 24 | ✅ 24 PASS |
| **Общо** | **101** | **101 PASS, 0 FAIL** |
| Физически тестове | 0 | NOT RUN / BLOCKED |

Подробно: `releases/BDS-SmartDrive-TestReport.md` (съпоставка T01–T40).

## Неуспешни тестове

Няма към момента на build-а. (По време на разработката бяха открити и поправени: нулиране на
сензорния филтър от сервото при първия цикъл; гонка в абонамента за входящи BLE кадри; огледален
завой в 2D симулатора; удвояване на брояча на E-STOP.)

## Build status

| Артефакт | Статус |
|---|---|
| `releases/BDS-SmartDrive-Android-v1.0.0-debug.apk` | ✅ |
| `releases/BDS-SmartDrive-ESP32-v1.0.0-safe.bin` (обединен образ, адрес 0x0) | ✅ |
| `releases/firmware/*` (app, bootloader, partitions, simulation) | ✅ |
| Всички firmware профили (safe, simulation, tb6612, drv8833, l298n, custom) | ✅ компилират се |
| Вариант със сензори + BLE сигурност (tb6612 + всички флагове) | ✅ компилира се |
| `releases/BDS-SmartDrive-Documentation/` | ✅ |
| `releases/BDS-SmartDrive-TestReport.md` | ✅ |

## Липсващи зависимости (софтуер)

Няма блокиращи на тази машина. На друга машина: виж [docs/00_ENVIRONMENT_AUDIT.md](docs/00_ENVIRONMENT_AUDIT.md).

## Hardware blockers

1. **Няма H-bridge моторен драйвер** (ULN2003/реле/shield не са заместител).
2. **Няма подходящо захранване за моторите** (Toshiba Heavy Duty са цинк-въглеродни).
3. Няма ключ и предпазител на моторната верига.
4. Параметрите на моторите (работен/пусков/блокиращ ток) не са измерени.
5. DC адаптерът е непотвърден — не се използва.
6. Вариантът на ACS712 не е прочетен.
7. ESP32 не е свързан към компютъра (USB порт не е открит).

## Software blockers

Няма. Рискове: BLE поведението на реален телефон (MTU, connection interval, Samsung специфики) —
проверява се в Етап B на [docs/08_FIRST_START_BG.md](docs/08_FIRST_START_BG.md).

## Следващи стъпки

1. Свържете ESP32 по USB → `FLASH_ESP32.bat` (esp32_safe).
2. Инсталирайте APK на телефона → свържете се → изпълнете Етап B от docs/08.
3. Купете задължителните компоненти (docs/02, раздел „Липсващи компоненти“).
4. Измерете моторите (docs/14, раздел A) → изберете драйвер.
5. Попълнете docs/14 → качете моторния профил → физически тестове E1–E11.
