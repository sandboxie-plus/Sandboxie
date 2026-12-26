@echo off
REM Builds docs.7z - the offline documentation shared by SandMan and the MCP server.
REM
REM Resolution order, so a local build stays cheap and CI stays current:
REM
REM   1. an existing docs.7z is used as-is          (local builds)
REM   2. otherwise a sandboxie-docs checkout is packed
REM   3. otherwise the docs are cloned, then packed
REM
REM Pass --force to skip step 1 and always rebuild from source. That is what CI
REM should do: a pack committed months ago would quietly ship stale settings
REM documentation, and the agent has no way to tell.
REM
REM Non-solid (-ms=off) is also deliberate. A solid archive must be decoded from
REM the start of the stream to reach any one member, and the access pattern here
REM is "read two pages out of six hundred". Non-solid costs about twice the size
REM and makes that read O(1).
REM
REM   build_docs_pack.cmd [--force] [--no-clone] [--repo <dir>] [--out <file>]
REM                       [--media] [--localizations]
REM Optional flags rebuild from source, including the English pages and index.
REM --media adds docs-media.7z. --localizations adds docs-<locale>.7z for enabled
REM languages. Together they also build docs-media-<locale>.7z for unique images.
REM Sidecars use the --out stem. Use a clean output directory for distribution:
REM unrequested packages and disabled languages are not touched.

setlocal EnableDelayedExpansion

REM Captured before any shift. A shift moves %0 along with the rest, so after
REM parsing an option that takes a value, the script's own directory would
REM resolve to that value's directory instead. Every later path is built from
REM scriptDir for that reason.
set "scriptDir=%~dp0"

set "docsRepo="
set "outFile=%scriptDir%docs.7z"
set "force="
set "noClone="
set "options="

:parseArgs
if "%~1" == "" goto argsDone
for %%A in (--media --localizations) do (
	if /I "%~1" == "%%A" (
		set "options=!options! %%A"
		set "force=1"
		shift /1
		goto parseArgs
	)
)
if /I "%~1" == "--force"    ( set "force=1"   & shift /1 & goto parseArgs )
if /I "%~1" == "--no-clone" ( set "noClone=1" & shift /1 & goto parseArgs )
if /I "%~1" == "--repo"     ( set "docsRepo=%~2" & shift /1 & shift /1 & goto parseArgs )
if /I "%~1" == "--out"      ( set "outFile=%~2"  & shift /1 & shift /1 & goto parseArgs )
echo ERROR: unknown argument "%~1"
exit /b 2
:argsDone

REM ---- 1. an existing pack wins unless we were told to rebuild --------------
if exist "%outFile%" (
	if not defined force (
		echo Using the existing pack "%outFile%".
		for %%S in ("%outFile%") do echo Size: %%~zS bytes
		echo Pass --force to rebuild it from source.
		exit /b 0
	)
	echo Rebuilding "%outFile%" from source.
)

set "sevenZip=C:\Program Files\7-Zip\7z.exe"
set "settingsIni=%scriptDir%..\Sandboxie\install\SbieSettings.ini"
set "clonedInto="

REM ---- 2. find the documentation sources ------------------------------------
if not defined docsRepo set "docsRepo=%scriptDir%..\..\GitHub\sandboxie-docs"
if not exist "%docsRepo%\docs\Content" (
	REM A build-local clone rather than one beside the repository: a CI
	REM workspace is not guaranteed to be writable one level up.
	set "clonedInto=%scriptDir%_docs_src"
	if exist "!clonedInto!\docs\Content" (
		set "docsRepo=!clonedInto!"
	) else (
		if defined noClone (
			echo ERROR: no documentation at "%docsRepo%\docs\Content" and --no-clone was given.
			exit /b 1
		)
		where git >nul 2>&1
		if errorlevel 1 (
			echo ERROR: no documentation at "%docsRepo%\docs\Content" and git is not available.
			echo Pass --repo ^<dir^> pointing at a sandboxie-docs checkout.
			exit /b 1
		)
		echo Cloning sandboxie-docs into "!clonedInto!" ...
		git clone --depth 1 https://github.com/sandboxie-plus/sandboxie-docs.git "!clonedInto!"
		if errorlevel 1 (
			echo ERROR: the clone failed.
			exit /b 1
		)
		set "docsRepo=!clonedInto!"
	)
)

set "docsDir=%docsRepo%\docs"
if not exist "%docsDir%\Content" (
	echo ERROR: no documentation at "%docsDir%\Content"
	exit /b 1
)
if not exist "%sevenZip%" (
	echo ERROR: 7-Zip not found at "%sevenZip%"
	exit /b 1
)
if not exist "%settingsIni%" (
	echo ERROR: no settings reference at "%settingsIni%"
	exit /b 1
)

REM python is on PATH on a developer machine and on a GitHub runner; the
REM launcher is the fallback for a machine where only "py" is registered.
set "pythonCmd=python"
python -c "" >nul 2>&1
if errorlevel 1 set "pythonCmd=py -3"

REM End the quoted directory with a dot so a trailing backslash cannot escape the quote.
%pythonCmd% -B "%scriptDir%build_docs_pack.py" "%docsRepo%\." "%settingsIni%" "%sevenZip%" "%outFile%" %options%
exit /b %errorlevel%
