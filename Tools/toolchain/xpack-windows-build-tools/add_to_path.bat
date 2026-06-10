@echo off
set NEWPATH="%~dp0bin"
echo %path% | find /i "%NEWPATH:"=%">nul || setx /M PATH "%PATH%;%NEWPATH%"
pause
