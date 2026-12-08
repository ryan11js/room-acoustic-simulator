@echo off
setlocal
cd /d "%~dp0.."
set PS=powershell.exe -NoProfile -ExecutionPolicy Bypass -File
set BIN=build\vs2022

:menu
echo.
echo  Acoustic Space dev menu
echo  -----------------------
echo  1. Build (Release)
echo  2. Build + run all tests (core, plugin smoke test, music demos -^> output\)
echo  3. Install VST3 (asks for admin only if needed)
echo  4. Run Room Designer
echo  5. Run plugin Standalone
echo  6. Render music demos only        (output\)
echo  7. Render paper figures/CSVs      (figures\)
echo  0. Exit
set /p choice=Choice:
if "%choice%"=="1" %PS% scripts\build.ps1
if "%choice%"=="2" %PS% scripts\build.ps1 -Test
if "%choice%"=="3" %PS% scripts\install-vst3.ps1
if "%choice%"=="4" start "" "%BIN%\designer\AcousticSpaceDesigner_artefacts\Release\Acoustic Space Designer.exe"
if "%choice%"=="5" start "" "%BIN%\plugin\AcousticSpace_artefacts\Release\Standalone\Acoustic Space.exe"
if "%choice%"=="6" "%BIN%\tools\roomcli_artefacts\Release\roomcli.exe" demo --music test_music.mp3 --out output
if "%choice%"=="7" call :figures
if "%choice%"=="0" exit /b 0
goto menu

:figures
set CLI=%BIN%\tools\roomcli_artefacts\Release\roomcli.exe
"%CLI%" materials --out figures
"%CLI%" sbir --out figures
for %%P in ("Recording Studio" "Small Car" "Compact MPV (validation)" "Living Room" "Tiled Bathroom" "Lab Room (validation)") do "%CLI%" render %%P --out figures --quality normal
for %%S in (0.05 0.3 0.6) do "%CLI%" render "Compact MPV (validation)" --out figures --scattering %%S
python "%~dp0paper_figures.py"
exit /b 0
