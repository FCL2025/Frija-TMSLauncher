@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
set "basefolder=Base.wz"
if not exist "%basefolder%\" ( 
    echo Can't find folder "%basefolder%"
    pause
    exit /b 1
)

echo Move img from Base folder...
move "%basefolder%\*.img" .
if exist "%basefolder%\*.img" (
    echo Some img files can't be moved, so "%basefolder%" is kept. Close the programs using them and run again
    pause
    exit /b 1
)

echo Delete Base.wz folder...
rmdir /s /q "%basefolder%"

echo Rename folder...
for /d %%f in (*.wz) do (
    set foldername=%%~nf
    ren "%%f" "!foldername!"
)

echo Done!

pause
