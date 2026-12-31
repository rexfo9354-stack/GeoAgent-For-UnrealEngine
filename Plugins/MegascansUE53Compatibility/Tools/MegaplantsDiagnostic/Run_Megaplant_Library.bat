@echo off
setlocal
set INPUT=D:\UrealEngie\maggeo\Content\Megaplant_Library
set OUTPUT=%~dp0..\..\MegaplantsDiagnostic
"%~dp0MegaplantsDiagnostic.exe" --input "%INPUT%" --output "%OUTPUT%"
echo.
echo Reports: %OUTPUT%
pause
