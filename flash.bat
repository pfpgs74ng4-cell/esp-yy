@echo off
setlocal
if /i "%YUANYUAN_LOGGING_SCRIPT%"=="%~nx0" goto :logged
python.exe "%~dp0windows_log.py" "%~f0" %*
exit /b %ERRORLEVEL%
:logged
set "YUANYUAN_LOGGING_SCRIPT="

if "%~1"=="" (
    echo Usage: flash.bat COM3 1>&2
    exit /b 2
)
if not "%~2"=="" (
    echo Usage: flash.bat COM3 1>&2
    exit /b 2
)
if defined MSYSTEM (
    echo ERROR: Run this script from Windows Command Prompt, not an MSYS shell. 1>&2
    exit /b 1
)
for %%I in ("%~dp0.") do set "ESP_DIR=%%~fI"
set "PROJECT_DIR=%ESP_DIR%\projects\yuanyuan"
set "IDF_DIR="
set "IDF_TOOLS_PATH=%ESP_DIR%\tools\windows"
set "IDF_PYTHON_ENV_PATH="
set "BUILD_DIR=%PROJECT_DIR%\build-yuanyuan-windows"
if not exist "%BUILD_DIR%\windows-build.complete" (
    echo ERROR: No successful Windows build found. Run build.bat first. 1>&2
    exit /b 1
)
if not exist "%BUILD_DIR%\flash_args" (
    echo ERROR: flash_args is missing. Run build.bat again. 1>&2
    exit /b 1
)
for /f "delims=" %%I in ('python.exe "%ESP_DIR%\setup_sources.py" idf-dir') do set "IDF_DIR=%%I"
if not defined IDF_DIR (
    echo ERROR: Could not resolve ESP-IDF from manifest.json. 1>&2
    exit /b 1
)
if not exist "%IDF_DIR%\export.bat" (
    echo ERROR: ESP-IDF is missing at "%IDF_DIR%". 1>&2
    exit /b 1
)
call "%IDF_DIR%\export.bat"
if errorlevel 1 (
    echo ERROR: ESP-IDF environment activation failed. Run setup.bat first. 1>&2
    exit /b 1
)
if not defined IDF_PYTHON_ENV_PATH (
    echo ERROR: ESP-IDF did not activate its Python environment. Run setup.bat first. 1>&2
    exit /b 1
)
set "IDF_PYTHON=%IDF_PYTHON_ENV_PATH%\Scripts\python.exe"
if not exist "%IDF_PYTHON%" (
    echo ERROR: ESP-IDF Python is missing. Run setup.bat first. 1>&2
    exit /b 1
)
pushd "%BUILD_DIR%"
if errorlevel 1 (
    echo ERROR: Could not enter the Windows build directory. 1>&2
    exit /b 1
)
"%IDF_PYTHON%" -m esptool --chip esp32s3 --port "%~1" --baud 460800 --before default_reset --after hard_reset write_flash @flash_args
set "FLASH_EXIT_CODE=%ERRORLEVEL%"
popd
if not "%FLASH_EXIT_CODE%"=="0" exit /b %FLASH_EXIT_CODE%
set "PATH=%PATH%;%ProgramFiles%\PuTTY"
where putty.exe >nul 2>&1
if errorlevel 1 (
    echo Flash complete. PuTTY was not found on PATH. Open %~1 at 115200 baud.
    exit /b 0
)
call "%~dp0serial-monitor.bat" "%~1"
exit /b %ERRORLEVEL%
