@echo off
net session >nul 2>&1
if %errorLevel% neq 0 (
    echo Requesting Administrator privileges to update C:\Program Files\Common Files\VST3...
    powershell -Command "Start-Process cmd -ArgumentList '/c \"\"%~f0\"\"' -Verb RunAs"
    exit /b
)

set "VST3_SRC=%~dp0build\VocalContour_artefacts\Release\VST3\Vocal Contour.vst3\Contents\x86_64-win\Vocal Contour.vst3"
if not exist "%VST3_SRC%" (
    echo [ERROR] Built VST3 not found at "%VST3_SRC%".
    pause
    exit /b 1
)

echo Closing FL Studio if open to release DLL lock...
taskkill /IM FL64.exe /F >nul 2>&1
timeout /t 1 >nul

echo Copying latest Vocal Contour VST3 to Program Files...
if not exist "C:\Program Files\Common Files\VST3\Vocal Contour.vst3\Contents\x86_64-win" (
    mkdir "C:\Program Files\Common Files\VST3\Vocal Contour.vst3\Contents\x86_64-win"
)
copy /Y "%VST3_SRC%" "C:\Program Files\Common Files\VST3\Vocal Contour.vst3\Contents\x86_64-win\Vocal Contour.vst3" >nul
copy /Y "%~dp0dist\NOTICE.txt" "C:\Program Files\Common Files\VST3\Vocal Contour.vst3\NOTICE.txt" >nul

echo.
echo [SUCCESS] Vocal Contour VST3 updated in C:\Program Files\Common Files\VST3\Vocal Contour.vst3
pause
