@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"
echo ==============================================
echo  BDS SmartDrive 4WD - BUILD_ALL
echo  firmware + тестове + Android APK + releases\
echo ==============================================
call "%~dp0scripts\_python.bat" "%~dp0scripts\build_all.py" %*
set "RC=%ERRORLEVEL%"
echo.
if "%RC%"=="0" (echo [УСПЕХ] Резултатите са в releases\) else (echo [ГРЕШКА] BUILD_ALL завърши с код %RC%. Вижте releases\logs\)
if /i not "%BDS_NO_PAUSE%"=="1" pause
exit /b %RC%
