@echo off
setlocal
set "PATH=%PATH%;%ProgramFiles%\PuTTY"
python.exe "%~dp0windows_log.py" "%~f0" %*
exit /b %ERRORLEVEL%
