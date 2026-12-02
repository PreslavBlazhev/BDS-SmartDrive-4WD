@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"
:menu
cls
echo ==================================================
echo   BDS SmartDrive 4WD
echo   Bulgaria Digital Services x TU Varna
echo ==================================================
echo   1. Състояние на проекта
echo   2. Стартирай симулатора
echo   3. Компилирай Android APK
echo   4. Компилирай ESP32 firmware
echo   5. Качи безопасния firmware на ESP32
echo   6. Отвори документацията
echo   7. Пусни тестовете
echo   8. Отвори папка releases
echo   9. Изход
echo ==================================================
set "CH="
set /p CH="Избор (1-9): "
if "%CH%"=="1" goto status
if "%CH%"=="2" goto sim
if "%CH%"=="3" goto apk
if "%CH%"=="4" goto fw
if "%CH%"=="5" goto flash
if "%CH%"=="6" goto docs
if "%CH%"=="7" goto tests
if "%CH%"=="8" goto rel
if "%CH%"=="9" exit /b 0
echo Невалиден избор.
pause
goto menu

:status
type "%~dp0PROJECT_STATUS.md" | more
pause
goto menu

:sim
call "%~dp0RUN_SIMULATOR.bat"
pause
goto menu

:apk
call "%~dp0scripts\_python.bat" "%~dp0scripts\build_all.py" --skip-firmware
if errorlevel 1 (echo [ГРЕШКА] Android build е неуспешен. Вижте releases\logs\) else (echo [OK] APK: releases\BDS-SmartDrive-Android-v1.1.0-debug.apk)
pause
goto menu

:fw
call "%~dp0scripts\_python.bat" "%~dp0scripts\build_all.py" --skip-android
if errorlevel 1 (echo [ГРЕШКА] Firmware build е неуспешен. Вижте releases\logs\) else (echo [OK] Firmware: releases\BDS-SmartDrive-ESP32-v1.1.0-safe.bin)
pause
goto menu

:flash
call "%~dp0FLASH_ESP32.bat"
goto menu

:docs
start "" "%~dp0docs"
start "" "%~dp0README.md"
goto menu

:tests
call "%~dp0scripts\_python.bat" "%~dp0scripts\build_all.py" --tests-only
if errorlevel 1 (echo [ГРЕШКА] Има неуспешни тестове.) else (echo [OK] Всички тестове преминаха.)
echo Отчет: releases\BDS-SmartDrive-TestReport.md
pause
goto menu

:rel
if not exist "%~dp0releases" mkdir "%~dp0releases"
start "" "%~dp0releases"
goto menu
