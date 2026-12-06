@echo off
title ETS2 MMI Infotainment Server
color 0B
echo ========================================================================
echo   ETS2 MMI Infotainment Windows Server (Material 3 Expressive)
echo ========================================================================
echo.

if exist "ETS2_MMI_Server.exe" (
    echo [INFO] Starting ETS2_MMI_Server.exe...
    ETS2_MMI_Server.exe
    goto end
)

if exist "x64\Release\ETS2_MMI_Server.exe" (
    echo [INFO] Starting x64\Release\ETS2_MMI_Server.exe...
    x64\Release\ETS2_MMI_Server.exe
    goto end
)

echo [ERROR] ETS2_MMI_Server.exe was not found! Build the project first.
pause

:end
