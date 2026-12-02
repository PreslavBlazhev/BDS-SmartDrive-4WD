# BDS SmartDrive 4WD

**Bulgaria Digital Services × Технически университет – Варна**
Специалност „Интелигентни транспортни системи“ · версия 1.1.0

Четириколесна роботизирана количка (differential drive), управлявана от собствено Android
приложение през Bluetooth Low Energy. Без интернет, облак, акаунт или компютър след програмирането.

> Учебен проект. Не е safety-certified и не е официално одобрен от университета.
> **Хардуерът не е валидиран** — firmware по подразбиране е в профил `esp32_safe` (без мотори).

## Бърз старт

| Искам да… | Направете |
|---|---|
| видя всичко в едно меню | `START_PROJECT.bat` |
| пробвам без хардуер | `RUN_SIMULATOR.bat` (браузър) или Демо режим в приложението |
| инсталирам приложението | `releases/BDS-SmartDrive-Android-v1.1.0-debug.apk` → [docs/07](docs/07_ANDROID_INSTALLATION_BG.md) |
| проверя ESP32 на COM5 (само четене) | `scripts\check_esp32.bat` → [docs/19](docs/19_COM5_ESP32_CHECK_BG.md) |
| кача firmware на ESP32 | `FLASH_ESP32.bat` → [docs/06](docs/06_ESP32_FLASHING_BG.md) |
| свържа наличния хардуер по етапи | [docs/18](docs/18_WIRING_STAGES_V11_BG.md) (безопасно / условно / блокирано) |
| компилирам и тествам всичко | `BUILD_ALL.bat` (exit code 0 = успех) |
| разбера как да свържа хардуера | [docs/03](docs/03_ELECTRICAL_BASICS_BG.md) → [docs/05](docs/05_WIRING_GUIDE_BG.md) → [docs/14](docs/14_HARDWARE_VALIDATION_BG.md) |

## Структура

```
android-app/     Kotlin + Jetpack Compose приложение (com.bulgariadigitalservices.smartdrive)
firmware/        ESP32 firmware (C++17, Arduino, PlatformIO, NimBLE) + native тестове
protocol/        protocol.json (единствен източник) + test-vectors.json
simulator/       браузърен симулатор (виртуален ESP32 + 2D свят) + Node тестове
hardware/        SVG диаграми, профили, pin map журнал, инвентар
docs/            документация на български (01–14)
scripts/         генератори (протокол, диаграми), build, flash, тестов отчет
tests/           описание на тестовата стратегия
assets/          икона и място за официални лога
releases/        APK, firmware .bin, документация, тестов отчет, логове
```

## Технологии и фиксирани версии

| | |
|---|---|
| Firmware | PlatformIO Core 6.1.18, espressif32 6.9.0 (Arduino-ESP32 2.0.17), NimBLE-Arduino 1.4.3, C++17 |
| Android | AGP 8.13.2, Gradle 8.14.5, Kotlin 2.2.21, Compose BOM 2025.10.01, compileSdk/targetSdk 36, minSdk 26, JDK 17+ |
| Симулатор | HTML5 + JavaScript (без зависимости), Node.js ≥ 20 за тестовете |
| Тестове | Unity (native), JUnit 4 + kotlinx-coroutines-test 1.10.2, node:test |

## Протокол

Бинарен, версия 1, little-endian, CRC-8, кадри ≤ 20 байта. Промените се правят **само** в
`protocol/protocol.json`, след което:

```bat
scripts\_python.bat scripts\gen_protocol.py
```

Генерират се `ProtocolDefs.h` (C++), `ProtocolDefs.kt` (Kotlin), `protocol-defs.js` (JS) и общите
тестови вектори. `BUILD_ALL` проверява, че генерираните файлове са актуални.

## Състояние

Виж [PROJECT_STATUS.md](PROJECT_STATUS.md) — разделено на **Software Readiness** и **Hardware Readiness**.

## Лиценз и марки

Виж [LICENSE_NOTICE.md](LICENSE_NOTICE.md).
