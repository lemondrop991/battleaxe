@echo off
setlocal EnableExtensions

rem SyPB / SwNPC Windows x86 build and local game deployment.
rem Requires Visual Studio 2022 Build Tools with the C++ desktop workload.

set "ROOT=%~dp0"
pushd "%ROOT%"
if errorlevel 1 (
    echo ERROR: Could not enter repository directory.
    exit /b 1
)

rem Fetch the newest remote commits and fast-forward the checked-out branch.
rem This deliberately refuses to overwrite local changes or merge divergent history.
echo Updating source from origin...
git rev-parse --is-inside-work-tree >nul 2>&1
if errorlevel 1 (
    echo ERROR: This folder is not a Git repository.
    goto :failed
)
for /f "delims=" %%B in ('git symbolic-ref --quiet --short HEAD 2^>nul') do set "CURRENT_BRANCH=%%B"
if not defined CURRENT_BRANCH (
    echo ERROR: HEAD is detached. Check out the branch you want to build first.
    goto :failed
)
for /f "delims=" %%U in ('git rev-parse --abbrev-ref --symbolic-full-name "@{u}" 2^>nul') do set "UPSTREAM=%%U"
if not defined UPSTREAM (
    echo ERROR: Branch "%CURRENT_BRANCH%" has no upstream configured.
    echo Set its upstream with: git branch --set-upstream-to=origin/%CURRENT_BRANCH%
    goto :failed
)
git fetch --prune origin
if errorlevel 1 (
    echo ERROR: Could not fetch the latest changes from origin.
    goto :failed
)
git merge --ff-only "%UPSTREAM%"
if errorlevel 1 (
    echo ERROR: Update could not be applied as a fast-forward.
    echo Commit or stash local changes, or resolve the branch divergence, then retry.
    goto :failed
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
    goto :failed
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
    goto :failed
)

echo Using: "%MSBUILD%"
echo Configuration: %CONFIG%^|%PLATFORM%
echo.

rem Remove all previous generated outputs so stale binaries cannot be deployed.
echo Cleaning previous build output...
if exist "%OUTPUT%" rmdir /s /q "%OUTPUT%"
if exist "%PACKAGE%" rmdir /s /q "%PACKAGE%"
if exist "%OUTPUT%" (
    echo ERROR: Could not remove "%OUTPUT%".
    goto :failed
)
if exist "%PACKAGE%" (
    echo ERROR: Could not remove "%PACKAGE%".
    goto :failed
)

rem Rebuild every solution project and project reference from the fetched source.
"%MSBUILD%" "%SOLUTION%" /t:Rebuild /m /nologo /verbosity:minimal /p:Configuration=%CONFIG% /p:Platform=%PLATFORM% /p:BuildProjectReferences=true
if errorlevel 1 (
    echo ERROR: Build failed. See the MSBuild errors above.
    goto :failed
)

rem Verify required binaries before changing anything in the game installation.
if not exist "%OUTPUT%\sypb.dll" (
    echo ERROR: Missing SyPB bot binary: "%OUTPUT%\sypb.dll"
    goto :failed
)
if not exist "%OUTPUT%\sypb_amxx.dll" (
    echo ERROR: Missing SyPB AMXX API binary: "%OUTPUT%\sypb_amxx.dll"
    goto :failed
)
if not exist "%OUTPUT%\SwNPC_amxx.dll" (
    echo ERROR: Missing SwNPC AMXX module binary: "%OUTPUT%\SwNPC_amxx.dll"
    goto :failed
)
if not exist "%ROOT%AMXX" (
    echo ERROR: Missing AMXX source directory: "%ROOT%AMXX"
    goto :failed
)

rem Create destination folders if necessary.
if not exist "%SYPB_DLL_DIR%" mkdir "%SYPB_DLL_DIR%"
if errorlevel 1 goto :deploy_failed
if not exist "%AMXX_MODULE_DIR%" mkdir "%AMXX_MODULE_DIR%"
if errorlevel 1 goto :deploy_failed
if not exist "%AMXX_INCLUDE_DIR%" mkdir "%AMXX_INCLUDE_DIR%"
if errorlevel 1 goto :deploy_failed
if not exist "%AMXX_SCRIPTING_DIR%" mkdir "%AMXX_SCRIPTING_DIR%"
if errorlevel 1 goto :deploy_failed

echo Deploying freshly built binaries...
copy /y "%OUTPUT%\sypb.dll" "%SYPB_DLL_DIR%\sypb.dll" >nul
if errorlevel 1 goto :deploy_failed
copy /y "%OUTPUT%\sypb_amxx.dll" "%AMXX_MODULE_DIR%\sypb_amxx.dll" >nul
if errorlevel 1 goto :deploy_failed
copy /y "%OUTPUT%\SwNPC_amxx.dll" "%AMXX_MODULE_DIR%\SwNPC_amxx.dll" >nul
if errorlevel 1 goto :deploy_failed

rem Deploy every repository Pawn include and source plugin, not a fixed filename list.
rem Existing unrelated AMXX files are left untouched.
for %%F in ("%ROOT%AMXX\*.inc") do (
    if exist "%%~fF" (
        copy /y "%%~fF" "%AMXX_INCLUDE_DIR%\%%~nxF" >nul
        if errorlevel 1 goto :deploy_failed
    )
)
for %%F in ("%ROOT%AMXX\*.sma") do (
    if exist "%%~fF" (
        copy /y "%%~fF" "%AMXX_SCRIPTING_DIR%\%%~nxF" >nul
        if errorlevel 1 goto :deploy_failed
    )
)

rem Keep the optional CSBTE firmware bundle in its own add-on folder.
if exist "%ROOT%AMXX\SyPB Extras - CSBTE Firmware" (
    if not exist "%GAME_ADDONS%\sypb\extras\CSBTE Firmware" mkdir "%GAME_ADDONS%\sypb\extras\CSBTE Firmware"
    if errorlevel 1 goto :deploy_failed
    for %%F in ("%ROOT%AMXX\SyPB Extras - CSBTE Firmware\*") do (
        if exist "%%~fF" (
            copy /y "%%~fF" "%GAME_ADDONS%\sypb\extras\CSBTE Firmware\%%~nxF" >nul
            if errorlevel 1 goto :deploy_failed
        )
    )
)

echo.
echo ========================================
echo   BUILD AND DEPLOY SUCCEEDED
echo ========================================
echo.
echo Updated files in:
echo   "%SYPB_DLL_DIR%"
echo   "%AMXX_MODULE_DIR%"
echo   "%AMXX_INCLUDE_DIR%"
echo   "%AMXX_SCRIPTING_DIR%"
echo.
popd
exit /b 0

:deploy_failed
echo.
echo ERROR: Deployment failed. Check folder permissions and make sure the game/server
echo is not locking any DLL files.
goto :failed

:failed
popd
exit /b 1
