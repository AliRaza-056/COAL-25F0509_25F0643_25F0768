@echo off
setlocal
cd /d "%~dp0"

if not exist "src\MARIO.ASM" (
    echo ERROR: src\MARIO.ASM was not found.
    exit /b 1
)

where nasm >nul 2>nul
if errorlevel 1 (
    echo ERROR: NASM was not found in PATH.
    exit /b 1
)

nasm -f bin -Isrc/ -o MARIO.COM src\MARIO.ASM
if errorlevel 1 (
    echo Assembly failed.
    exit /b 1
)

echo Build successful: MARIO.COM
endlocal
