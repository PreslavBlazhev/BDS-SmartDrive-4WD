@echo off
chcp 65001 >nul
cd /d "%~dp0.."
echo Неразрушителна проверка на ESP32 (само четене)...
call "%~dp0_python.bat" "%~dp0check_esp32.py" %*
pause
