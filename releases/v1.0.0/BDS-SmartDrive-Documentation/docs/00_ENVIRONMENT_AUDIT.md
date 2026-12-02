# 00. Отчет за средата (Environment Audit)

Дата: 2026-11-30 · Машина на разработката (Windows)

| Инструмент | Намерено | Версия | Действие |
|---|---|---|---|
| ОС | ✅ | Windows 11 Home 10.0.26300 | — |
| Git | ✅ | 2.55.0 | хранилището е инициализирано (`main`) |
| Java (PATH) | ⚠ | OpenJDK 1.8.0_302 (Temurin) | твърде стара за AGP 8 → използва се JBR от Android Studio |
| Java 17+ | ✅ | OpenJDK 21.0.10 (Android Studio JBR) | `C:\Program Files\Android\Android Studio\jbr` — скриптовете я откриват автоматично |
| Android SDK | ✅ | platforms 35, 36, 36.1; build-tools 34/35/36 | `%LOCALAPPDATA%\Android\Sdk` |
| ADB | ✅ | 1.0.41 (platform-tools 37.0.0) | — |
| Gradle | ✅ | 8.14.5 (wrapper, кеширан) | wrapper в `android-app/gradle/wrapper` |
| Android cmdline-tools | ❌ → ✅ | 9862592 | инсталирани без админ права (за емулатор/system image) |
| Python | ⚠ | Microsoft Store стъб; MSYS2 Python 3.14 без pip | инсталиран **uv 0.13.10** (без админ) → изолиран Python 3.12 |
| PlatformIO | ❌ → ✅ | Core 6.1.18 | `uv tool install --python 3.12 platformio==6.1.18` |
| ESP32 платформа | ❌ → ✅ | espressif32 6.9.0 (Arduino-ESP32 2.0.17) | изтеглена от PlatformIO |
| C++ компилатор (native тестове) | ✅ | GCC 16.2.0 (MSYS2 UCRT64) | `C:\msys64\ucrt64\bin` |
| Node.js | ✅ | 21.5.0 | тестове на симулатора |
| VS Code | ✅ | наличен (`code` в PATH) | по желание: разширение PlatformIO IDE |
| Microsoft Edge | ✅ | — | headless снимки на диаграмите/симулатора |
| Хардуерна виртуализация | ✅ | WHPX | Android емулатор |
| Серийни портове | ⚠ | COM3, COM4 — **Standard Serial over Bluetooth** | **няма свързан ESP32** по USB |
| Свободно място на C: | ⚠ | ~29 GB от 476 GB (94% заето) | достатъчно, но следете |

## Фиксирани версии на зависимостите

* Firmware: `platformio/espressif32@6.9.0`, `h2zero/NimBLE-Arduino@1.4.3`, C++17.
* Android: AGP 8.13.2, Kotlin 2.2.21, Compose BOM 2025.10.01, core-ktx 1.17.0, appcompat 1.7.1,
  activity-compose 1.11.0, lifecycle 2.9.4, coroutines 1.10.2, JUnit 4.13.2; compileSdk/targetSdk 36, minSdk 26.

## Какво трябва да направи потребителят на друг компютър

1. Инсталирайте **Android Studio** (дава JDK 17+ и Android SDK).
2. Инсталирайте **uv**: `powershell -ExecutionPolicy Bypass -c "irm https://astral.sh/uv/install.ps1 | iex"`.
3. `uv tool install --python 3.12 platformio==6.1.18`.
4. За native тестовете на firmware: GCC (напр. MSYS2 → `pacman -S mingw-w64-ucrt-x86_64-gcc`).
   Без него BUILD_ALL маркира тези тестове като BLOCKED, но компилира firmware.
5. Node.js ≥ 20 (за тестовете на симулатора; самият симулатор работи и без Node).
6. USB драйвер CP210x или CH340 за ESP32.
