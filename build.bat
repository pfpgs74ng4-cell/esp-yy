@echo off
setlocal
if /i "%YUANYUAN_LOGGING_SCRIPT%"=="%~nx0" goto :logged
python.exe "%~dp0scripts\windows_log.py" "%~f0" %*
exit /b %ERRORLEVEL%
:logged
set "YUANYUAN_LOGGING_SCRIPT="

if defined MSYSTEM (
    echo ERROR: Run this script from Windows Command Prompt, not an MSYS shell. 1>&2
    exit /b 1
)
for %%I in ("%~dp0.") do set "ESP_DIR=%%~fI"
set "PROJECT_DIR=%ESP_DIR%\projects\yuanyuan"
set "IDF_DIR="
set "IDF_TOOLS_PATH=%ESP_DIR%\tools\windows"
set "IDF_PYTHON_ENV_PATH="
set "BUILD_DIR=%PROJECT_DIR%\build-yuanyuan-windows-unified"
set "BUILD_MARKER=%BUILD_DIR%\windows-build.complete"
if not "%~2"=="" goto :usage
if "%~1"=="" goto :build
if /i "%~1"=="build" goto :build
if /i "%~1"=="clean" goto :clean
goto :usage

:clean
if not exist "%BUILD_DIR%" (
    echo Build directory does not exist: "%BUILD_DIR%"
    exit /b 0
)
rmdir /s /q "%BUILD_DIR%"
if exist "%BUILD_DIR%" (
    echo ERROR: Could not remove Windows build directory. 1>&2
    exit /b 1
)
echo Removed Windows build directory: "%BUILD_DIR%"
exit /b 0

:usage
echo Usage: build.bat [build^|clean] 1>&2
exit /b 2

:build
if exist "%BUILD_MARKER%" del /q "%BUILD_MARKER%"
if exist "%BUILD_MARKER%" (
    echo ERROR: Could not remove the previous build marker. 1>&2
    exit /b 1
)
python.exe "%ESP_DIR%\package_firmware.py" --clear
if errorlevel 1 exit /b 1
set "SOURCE_DIR=%ESP_DIR:\=/%/micropython/ports/esp32"
if exist "%BUILD_DIR%\CMakeCache.txt" (
    findstr /i /l /x /c:"CMAKE_HOME_DIRECTORY:INTERNAL=%SOURCE_DIR%" "%BUILD_DIR%\CMakeCache.txt" >nul
    if errorlevel 1 (
        echo ERROR: Build cache belongs to another source directory. Run build.bat clean first. 1>&2
        exit /b 1
    )
)

python.exe "%ESP_DIR%\setup_sources.py" check-micropython
if errorlevel 1 (
    echo ERROR: MicroPython commit verification failed. 1>&2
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
set "MICROPY_MPYCROSS=%IDF_PYTHON_ENV_PATH%\Lib\site-packages\mpy_cross\mpy-cross.exe"
if not exist "%IDF_PYTHON%" (
    echo ERROR: ESP-IDF Python is missing. Run setup.bat first. 1>&2
    exit /b 1
)
if not exist "%MICROPY_MPYCROSS%" (
    echo ERROR: mpy-cross is missing. Run setup.bat first. 1>&2
    exit /b 1
)
"%IDF_PYTHON%" "%ESP_DIR%\setup_sources.py" check-windows-mpy-cross "%MICROPY_MPYCROSS%"
if errorlevel 1 (
    echo ERROR: mpy-cross does not match manifest.json. Run setup.bat again. 1>&2
    exit /b 1
)

set "QSTR_PATCH=%ESP_DIR%\patches\windows-qstr.patch"
git -C "%ESP_DIR%\micropython" apply --reverse --check "%QSTR_PATCH%" >nul 2>&1
if errorlevel 1 (
    git -C "%ESP_DIR%\micropython" apply "%QSTR_PATCH%"
    if errorlevel 1 exit /b 1
)
set "BOARD_DIR=%PROJECT_DIR:\=/%/board"
pushd "%ESP_DIR%\micropython\ports\esp32"
if errorlevel 1 (
    echo ERROR: MicroPython ESP32 port is missing. 1>&2
    exit /b 1
)
"%IDF_PYTHON%" "%IDF_DIR%\tools\idf.py" -D MICROPY_BOARD=YUANYUAN -D "MICROPY_BOARD_DIR=%BOARD_DIR%" -B "%BUILD_DIR%" build
if errorlevel 1 (
    popd
    echo ERROR: Firmware build failed. 1>&2
    exit /b 1
)
popd
if not exist "%BUILD_DIR%\flash_args" (
    echo ERROR: Build did not produce flash_args. 1>&2
    exit /b 1
)
"%IDF_PYTHON%" "%ESP_DIR%\package_firmware.py" "%BUILD_DIR%"
if errorlevel 1 (
    echo ERROR: Firmware packaging failed. 1>&2
    exit /b 1
)
> "%BUILD_MARKER%" echo Windows build completed successfully.
if errorlevel 1 (
    echo ERROR: Could not write the build marker. 1>&2
    exit /b 1
)
echo Serial flashing resets OTA selection and migration can overwrite data; back up first.
echo Flash with: cd flash_package then flash.bat COM3
exit /b 0
