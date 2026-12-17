@echo off
setlocal

if defined MSYSTEM (
    echo ERROR: Run this script from Windows Command Prompt, not an MSYS shell. 1>&2
    exit /b 1
)
where python.exe >nul 2>&1
if errorlevel 1 (
    echo ERROR: Python is required on PATH. 1>&2
    exit /b 1
)
where git.exe >nul 2>&1
if errorlevel 1 (
    echo ERROR: Git is required on PATH. 1>&2
    exit /b 1
)

for %%I in ("%~dp0.") do set "ESP_DIR=%%~fI"
set "IDF_DIR="
set "IDF_TOOLS_PATH=%ESP_DIR%\tools\windows"
set "IDF_PYTHON_ENV_PATH="
set "PATH=%PATH%;%ProgramFiles%\PuTTY"
where putty.exe >nul 2>&1
if errorlevel 1 (
    where winget.exe >nul 2>&1
    if errorlevel 1 (
        echo ERROR: Install PuTTY or Windows App Installer, then run setup.bat again. 1>&2
        exit /b 1
    )
    echo Installing PuTTY for serial monitoring...
    winget install --id PuTTY.PuTTY --exact --source winget --silent --accept-package-agreements --accept-source-agreements
    if errorlevel 1 exit /b 1
    where putty.exe >nul 2>&1
    if errorlevel 1 (
        echo ERROR: PuTTY is not visible yet. Open a new Command Prompt and rerun setup.bat. 1>&2
        exit /b 1
    )
)

python.exe "%ESP_DIR%\setup_sources.py"
if errorlevel 1 (
    echo ERROR: Source setup failed. 1>&2
    exit /b 1
)
for /f "delims=" %%I in ('python.exe "%ESP_DIR%\setup_sources.py" idf-dir') do set "IDF_DIR=%%I"
if not defined IDF_DIR (
    echo ERROR: Could not resolve ESP-IDF from manifest.json. 1>&2
    exit /b 1
)
call "%IDF_DIR%\install.bat" esp32s3
if errorlevel 1 (
    echo ERROR: ESP-IDF tool installation failed. 1>&2
    exit /b 1
)
call "%IDF_DIR%\export.bat"
if errorlevel 1 (
    echo ERROR: ESP-IDF environment activation failed. 1>&2
    exit /b 1
)
if not defined IDF_PYTHON_ENV_PATH (
    echo ERROR: ESP-IDF did not activate its Python environment. 1>&2
    exit /b 1
)
set "IDF_PYTHON=%IDF_PYTHON_ENV_PATH%\Scripts\python.exe"
if not exist "%IDF_PYTHON%" (
    echo ERROR: ESP-IDF Python was not found at "%IDF_PYTHON%". 1>&2
    exit /b 1
)

"%IDF_PYTHON%" "%ESP_DIR%\setup_sources.py" install-windows-mpy-cross
if errorlevel 1 (
    echo ERROR: mpy-cross installation failed. Windows x64 Python is required. 1>&2
    exit /b 1
)
set "MPY_CROSS=%IDF_PYTHON_ENV_PATH%\Lib\site-packages\mpy_cross\mpy-cross.exe"
if not exist "%MPY_CROSS%" (
    echo ERROR: mpy-cross executable was not installed at "%MPY_CROSS%". 1>&2
    exit /b 1
)
"%IDF_PYTHON%" "%ESP_DIR%\setup_sources.py" check-windows-mpy-cross "%MPY_CROSS%"
if errorlevel 1 (
    echo ERROR: mpy-cross does not match the MicroPython version in manifest.json. 1>&2
    exit /b 1
)
echo Windows setup complete. Run build.bat to build the firmware.
exit /b 0
