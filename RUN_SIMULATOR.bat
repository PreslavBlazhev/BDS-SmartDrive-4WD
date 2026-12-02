@echo off
chcp 65001 >nul
cd /d "%~dp0"
if not exist "%~dp0simulator\index.html" (
  echo [ГРЕШКА] Липсва simulator\index.html
  pause
  exit /b 1
)
echo Стартиране на симулатора в браузъра...
echo   Управление: W/S = лява страна, I/K = дясна, стрелки = D-pad, Интервал = АВАРИЙНО СПИРАНЕ
start "" "%~dp0simulator\index.html"
exit /b 0
