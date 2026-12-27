@echo off
setlocal EnableExtensions

rem SyPB / SwNPC Windows x86 build and local game deployment.
rem Requires Visual Studio 2022 Build Tools with:
rem   - Desktop development with C++
rem   - MSVC v143 x86/x64 build tools
rem   - Windows 10/11 SDK

set "ROOT=%~dp0"
pushd "%ROOT%"
if errorlevel 1 (
    echo ERROR: Could not enter repository directory.
    exit /b 1
)

rem Pull the latest commits for the currently checked-out branch before building.
echo Updating source from the tracked GitHub branch...
git pull
if errorlevel 1 (
    echo.
    echo ERROR: Git update failed. Resolve the Git issue and run build.bat again.
    popd
    exit /b 1
)
echo Source update complete.
for /f "delims=" %%I in ('git rev-parse --short HEAD') do echo Building commit: %%I
echo.
set "SOLUTION=%ROOT%Project_SyPB.sln"
set "OUTPUT=%ROOT%Project_OutPut_Release"
set "PACKAGE=%ROOT%build\release"
set "CONFIG=SyPB_Release"
set "PLATFORM=Win32"

rem Local Counter-Strike 1.6 installation destinations.
set "GAME_ADDONS=C:\Games\GMS\Counter Strike 1.6 Lite b8684\cstrike\addons"
set "SYPB_DLL_DIR=%GAME_ADDONS%\sypb\dlls"
set "AMXX_MODULE_DIR=%GAME_ADDONS%\amxmodx\modules"
set "AMXX_INCLUDE_DIR=%GAME_ADDONS%\amxmodx\scripting\include"
set "AMXX_SCRIPTING_DIR=%GAME_ADDONS%\amxmodx\scripting"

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

rem Remove generated output and staging folders so stale DLLs cannot be
rem mistaken for newly built files. These paths are inside the repository.
echo Cleaning previous build output...
if exist "%OUTPUT%" rmdir /s /q "%OUTPUT%"
if exist "%PACKAGE%" rmdir /s /q "%PACKAGE%"

if exist "%OUTPUT%" (
    echo ERROR: Could not remove "%OUTPUT%".
    exit /b 1
)
if exist "%PACKAGE%" (
    echo ERROR: Could not remove "%PACKAGE%".
    exit /b 1
)

rem Rebuild all projects rather than relying on incremental timestamps.
"%MSBUILD%" "%SOLUTION%" /t:Rebuild /m /nologo /verbosity:minimal /p:Configuration=%CONFIG% /p:Platform=%PLATFORM% /p:BuildProjectReferences=true
if errorlevel 1 (
    echo.
    echo ERROR: Build failed. See the MSBuild errors above.
    exit /b 1
)

rem Verify that all three expected x86 DLLs were produced by this build.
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

rem Verify the Pawn include files before deploying anything.
if not exist "%ROOT%AMXX\sypb.inc" (
    echo ERROR: Missing AMXX include: "%ROOT%AMXX\sypb.inc"
    exit /b 1
)
if not exist "%ROOT%AMXX\swnpc.inc" (
    echo ERROR: Missing AMXX include: "%ROOT%AMXX\swnpc.inc"
    exit /b 1
)
if not exist "%ROOT%AMXX\swnpc_zombie_example.sma" (
    echo ERROR: Missing example plugin: "%ROOT%AMXX\swnpc_zombie_example.sma"
    exit /b 1
)

rem Create the game's destination folders if they do not already exist.
if not exist "%SYPB_DLL_DIR%" mkdir "%SYPB_DLL_DIR%"
if errorlevel 1 goto :deploy_failed
if not exist "%AMXX_MODULE_DIR%" mkdir "%AMXX_MODULE_DIR%"
if errorlevel 1 goto :deploy_failed
if not exist "%AMXX_INCLUDE_DIR%" mkdir "%AMXX_INCLUDE_DIR%"
if errorlevel 1 goto :deploy_failed

rem Deploy the freshly built binaries. /Y replaces existing files silently.
echo Deploying files to:
echo   "%GAME_ADDONS%"
copy /y "%OUTPUT%\sypb.dll" "%SYPB_DLL_DIR%\sypb.dll" >nul
if errorlevel 1 goto :deploy_failed
copy /y "%OUTPUT%\sypb_amxx.dll" "%AMXX_MODULE_DIR%\sypb_amxx.dll" >nul
if errorlevel 1 goto :deploy_failed
copy /y "%OUTPUT%\SwNPC_amxx.dll" "%AMXX_MODULE_DIR%\SwNPC_amxx.dll" >nul
if errorlevel 1 goto :deploy_failed
copy /y "%ROOT%AMXX\sypb.inc" "%AMXX_INCLUDE_DIR%\sypb.inc" >nul
if errorlevel 1 goto :deploy_failed
copy /y "%ROOT%AMXX\swnpc.inc" "%AMXX_INCLUDE_DIR%\swnpc.inc" >nul
if errorlevel 1 goto :deploy_failed
copy /y "%ROOT%AMXX\swnpc_zombie_example.sma" "%AMXX_SCRIPTING_DIR%\swnpc_zombie_example.sma" >nul
if errorlevel 1 goto :deploy_failed

rem Future example .sma plugins should be placed in:
rem   "%AMXX_SCRIPTING_DIR%"

echo.
echo ========================================
echo   BUILD AND DEPLOY SUCCEEDED
echo ========================================
echo.
echo Game files updated:
echo   "%SYPB_DLL_DIR%\sypb.dll"
echo   "%AMXX_MODULE_DIR%\sypb_amxx.dll"
echo   "%AMXX_MODULE_DIR%\SwNPC_amxx.dll"
echo   "%AMXX_INCLUDE_DIR%\sypb.inc"
echo   "%AMXX_INCLUDE_DIR%\swnpc.inc"
echo.
popd
exit /b 0

:deploy_failed
echo.
echo ERROR: Deployment failed. Check that the game folders are writable
echo and that the DLL files are not locked by a running game/server.
exit /b 1
