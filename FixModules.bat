@echo off
REM One-click fix for missing-modules dialog: kill editor, clean patches, rebuild.
call "%~dp0RebuildEditor.bat" /kill
exit /b %ERRORLEVEL%
