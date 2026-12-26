@echo off
setlocal EnableExtensions

rem SyPB / SwNPC Windows x86 build.
rem Requires Visual Studio 2022 Build Tools with:
rem   - Desktop development with C++
rem   - MSVC v143 x86/x64 build tools
rem   - Windows 10/11 SDK
rem The solution already contains the SDK headers it needs; no CMake or
rem separate dependency download step is required.

set "ROOT=%~dp0"
set "SOLUTION=%ROOT%Project_SyPB.sln"
set "OUTPUT=%ROOT%Project_OutPut_Release"
set "PACKAGE=%ROOT%build\release"
set "CONFIG=SyPB_Release"
set "PLATFORM=Win32"

echo.
echo ========================================
echo   SyPB + SyPB API + SwNPC build
echo ========================================
echo.

if not exist "%SOLUTION%" (
    echo ERROR: Could not find "%SOLUTION%".
    exit /b 1
)

rem Locate MSBuild from Visual Studio 2022.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "MSBUILD="
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe`) do (
        set "MSBUILD=%%I"
    )
)

rem Fall back to MSBuild already available on PATH.
if not defined MSBUILD (
    for /f "delims=" %%I in ('where msbuild 2^>nul') do (
        set "MSBUILD=%%I"
        goto :msbuild_found
    )
)

:msbuild_found
if not defined MSBUILD (
    echo ERROR: MSBuild was not found.
    echo Install Visual Studio 2022 Build Tools with the C++ desktop workload.
    exit /b 1
)

echo Using: "%MSBUILD%"
echo Configuration: %CONFIG%^|%PLATFORM%
echo.

"%MSBUILD%" "%SOLUTION%" /m /nologo /verbosity:minimal /p:Configuration=%CONFIG% /p:Platform=%PLATFORM% /p:BuildProjectReferences=true
if errorlevel 1 (
    echo.
    echo ERROR: Build failed. See the MSBuild errors above.
    exit /b 1
)

rem Verify that all three expected x86 DLLs were produced.
if not exist "%OUTPUT%\sypb.dll" (
    echo ERROR: Missing SyPB bot binary: "%OUTPUT%\sypb.dll"
    exit /b 1
)
if not exist "%OUTPUT%\sypb_amxx.dll" (
    echo ERROR: Missing SyPB AMXX API binary: "%OUTPUT%\sypb_amxx.dll"
    exit /b 1
)
if not exist "%OUTPUT%\SwNPC_amxx.dll" (
    echo ERROR: Missing SwNPC AMXX module binary: "%OUTPUT%\SwNPC_amxx.dll"
    exit /b 1
)

rem Collect distributable binaries and Pawn include files in one folder.
if not exist "%PACKAGE%" mkdir "%PACKAGE%"
if errorlevel 1 (
    echo ERROR: Could not create "%PACKAGE%".
    exit /b 1
)

copy /y "%OUTPUT%\sypb.dll" "%PACKAGE%\sypb.dll" >nul
if errorlevel 1 exit /b 1
copy /y "%OUTPUT%\sypb_amxx.dll" "%PACKAGE%\sypb_amxx.dll" >nul
if errorlevel 1 exit /b 1
copy /y "%OUTPUT%\SwNPC_amxx.dll" "%PACKAGE%\SwNPC_amxx.dll" >nul
if errorlevel 1 exit /b 1

if not exist "%PACKAGE%\include" mkdir "%PACKAGE%\include"
if exist "%ROOT%AMXX\sypb.inc" copy /y "%ROOT%AMXX\sypb.inc" "%PACKAGE%\include\sypb.inc" >nul
if exist "%ROOT%AMXX\swnpc.inc" copy /y "%ROOT%AMXX\swnpc.inc" "%PACKAGE%\include\swnpc.inc" >nul

echo.
echo ========================================
echo   BUILD SUCCEEDED
echo ========================================
echo Output: "%PACKAGE%"
echo.
echo Built binaries:
echo   sypb.dll         - SyPB bot plugin
echo   sypb_amxx.dll    - SyPB AMXX API module
echo   SwNPC_amxx.dll   - SwNPC AMXX module
echo.
echo AMXX include files are in: "%PACKAGE%\include"
echo The binaries are staged only; install them into your
echo GoldSrc server's correct plugin/module folders manually.
echo.
exit /b 0
