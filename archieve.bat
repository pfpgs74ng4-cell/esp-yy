@echo off
setlocal
python.exe "%~dp0archieve.py" %*
exit /b %ERRORLEVEL%
