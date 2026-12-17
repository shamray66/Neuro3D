@echo off
setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0" || goto fail
echo Neuro3D - local performance test / VS 2022 x64 Release
echo Keep the notebook plugged in. Do not minimize or close the three test windows.
echo No installation or network connection is required.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSROOT="
if not exist "%VSWHERE%" goto usepath
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer" || goto usepath
for /f "usebackq delims=" %%i in (`vswhere.exe -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
popd
:usepath
if defined VSROOT if exist "%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set "PATH=%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
where cmake.exe >nul 2>nul || goto missing
set "OMP_WAIT_POLICY=PASSIVE"
set "RUN=Results_%RANDOM%_%RANDOM%"
if exist "%RUN%" goto fail
if exist "%RUN%.zip" goto fail
mkdir "%RUN%" || goto fail
echo [1/4] Configuring
cmake -S . -B bench-build -G "Visual Studio 17 2022" -A x64 -DNEURO_STUDY=ON -DNEURO_HEADLESS=OFF -DNEURO_OPENMP=ON || goto fail
echo [2/4] Compiling
cmake --build bench-build --config Release --parallel 3 || goto fail
echo [3/4] Correctness and training
set "BIN=%CD%\bench-build\Release"
pushd "%RUN%" || goto fail
"%BIN%\NetworkTests.exe" > network.txt 2>&1 || goto testfail
"%BIN%\GeometryTests.exe" > geometry.txt 2>&1 || goto testfail
"%BIN%\Neuro3D.exe" > learning.txt 2>&1 || goto testfail
echo CPU: %PROCESSOR_IDENTIFIER% > system.txt
echo Logical processors: %NUMBER_OF_PROCESSORS% >> system.txt
ver >> system.txt
echo [4/4] Measuring. Let each window finish by itself.
for %%N in (4 6 8) do (
    echo Running Bench%%N...
    "%BIN%\Bench%%N.exe" > "bench%%N.txt" 2>&1 || goto testfail
    findstr /C:"COMPLETE H=%%N" "bench%%N.txt" >nul || goto testfail
)
popd
cmake -E tar cf "%RUN%.zip" --format=zip "%RUN%" || goto fail
echo.
echo DONE. Your results file is %RUN%.zip in this folder.
echo You can close this window and send the results ZIP.
pause
exit /b 0

:missing
echo CMake not found. Run this file from the VS 2022 Developer Command Prompt.
goto fail
:testfail
echo Incomplete run. See the last lines in the text files in the results directory.
for %%F in (network.txt geometry.txt learning.txt bench4.txt bench6.txt bench8.txt) do if exist %%F type "%%F"
popd
:fail
echo STOPPED. No completed run was reported. Please send a screenshot of the error.
pause
exit /b 1
