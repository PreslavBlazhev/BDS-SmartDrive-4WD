@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"
echo ==============================================
echo  BDS SmartDrive 4WD - качване на firmware
echo  По подразбиране: esp32_safe (моторите НЕ се активират)
echo ==============================================
call "%~dp0scripts\_python.bat" "%~dp0scripts\flash_esp32.py" %*
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" echo [ГРЕШКА] Код %RC%. Вижте docs\10_TROUBLESHOOTING_BG.md
pause
exit /b %RC%
