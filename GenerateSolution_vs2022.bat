@echo off
cd /d %~dp0

for /f "usebackq tokens=*" %%i in (`tools\vswhere.exe -latest -property installationPath`) do set "VS_INSTALL_DIR=%%i"
call "%VS_INSTALL_DIR%\VC\Auxiliary\Build\vcvarsall.bat" x64

:: INSTALL VCPKG
:: Pinned vcpkg commit so every machine gets the same package versions.
:: To update dependencies, change this hash, then re-run this script.
set "VCPKG_COMMIT=d07e37a8b507a250a09696253b41e1a82df0240e"
if not exist "vcpkg" (
    git clone https://github.com/microsoft/vcpkg.git
	cd vcpkg
	git remote set-url origin https://github.com/microsoft/vcpkg.git
) else (
	cd vcpkg
	git fetch origin
)
git checkout %VCPKG_COMMIT%
if errorlevel 1 goto ERROR_END
call bootstrap-vcpkg.bat
cd ..
:: Dependencies are declared in vcpkg.json (manifest mode) and installed during the CMake configure step.
if errorlevel 1 goto ERROR_END

:: CMAKE BUILD
if not exist "build" (
    mkdir build
)

-DCMAKE_TOOLCHAIN_FILE=%~dp0vcpkg/
if errorlevel 1 goto ERROR_END

goto SUCCESS_END

:ERROR_END
echo Build failed!
pause
exit /b 1

:SUCCESS_END
echo Build succeeded!
exit /b 0
