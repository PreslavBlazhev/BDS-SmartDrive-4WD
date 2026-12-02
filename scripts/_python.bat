@echo off
rem Намира Python 3.12 чрез uv (инсталиран без админ права) и изпълнява скрипт: call scripts\_python.bat script.py [args]
set "UVEXE="
if exist "%USERPROFILE%\.local\bin\uv.exe" set "UVEXE=%USERPROFILE%\.local\bin\uv.exe"
if not defined UVEXE for /f "delims=" %%i in ('where uv 2^>nul') do if not defined UVEXE set "UVEXE=%%i"
if not defined UVEXE (
  echo [ГРЕШКА] Не е намерен uv ^(Python мениджър^).
  echo   Инсталирайте: powershell -ExecutionPolicy Bypass -c "irm https://astral.sh/uv/install.ps1 ^| iex"
  exit /b 2
)
set "PYTHONIOENCODING=utf-8"
"%UVEXE%" run --no-project --python 3.12 %*
exit /b %ERRORLEVEL%
