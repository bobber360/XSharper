@echo off
REM XSharper build script - Xbox 360 XDK + xextool
REM Same plugin setup as XPatch360: system DLL, 4 KB pages, fixed base.
REM Double-click it, or run it from the "Xbox 360 Command Prompt".
REM Usage: build.bat            (release)
REM        build.bat clean

setlocal

REM >>> Set this to YOUR xextool.exe (or put xextool.exe next to this file) <<<
set "XEXTOOL=C:\Tools\xextool\xextool.exe"

set "NAME=XSharper"
set "SRC=XSharper.cpp"
set "OUT=bin"

REM XPatch360:  0x91D00000-0x91D97000
REM DashLaunch: 0x91F00000-...  (launch.xex, so 0x91F00000 is taken, also without xbdm!)
REM The loader never relocates plugins: each one needs its own range.
set "BASE=0x91E80000"

cd /d "%~dp0"

if /I "%~1"=="clean" goto :clean

if not defined XEDK goto :noxedk

where cl >nul 2>nul
if not errorlevel 1 goto :haveenv
if not exist "%XEDK%\bin\win32\xdkvars.bat" goto :nocl
echo Loading the XDK environment...
call "%XEDK%\bin\win32\xdkvars.bat" >nul
where cl >nul 2>nul
if errorlevel 1 goto :nocl

:haveenv
if not exist "%SRC%" goto :nosrc
if not exist "xex.xml" goto :noxexxml
REM shaders.bat makes this one last
if not exist "shaders\rcas4ne_ps.h" goto :noshaders

if exist "%~dp0xextool.exe" set "XEXTOOL=%~dp0xextool.exe"
if exist "%XEXTOOL%\" goto :noxextool
if not exist "%XEXTOOL%" goto :noxextool

if not exist "%OUT%" mkdir "%OUT%"

echo === Compile ===
cl /nologo /c /O2 /GS- /W3 /D "_XBOX" /D "NDEBUG" /I "%XEDK%\include\xbox" /Fo"%OUT%\%NAME%.obj" "%SRC%"
if errorlevel 1 goto :fail

REM /DLL + <sysdll/> -> system DLL (Dashlaunch plugin), not a title module
REM /ALIGN:128,4096  -> 4 KB pages, required for the 0x9xxxxxxx range
echo === Link + ImageXex ===
link /nologo /DLL /ALIGN:128,4096 /BASE:%BASE% /XEXCONFIG:xex.xml /OUT:"%OUT%\%NAME%.dll" /LIBPATH:"%XEDK%\lib\xbox" "%OUT%\%NAME%.obj" xapilib.lib xboxkrnl.lib
if errorlevel 1 goto :fail

copy /Y "%OUT%\%NAME%.dll" "%OUT%\%NAME%.xex" >nul

echo === XexTool (retail, limits off, unencrypted) ===
"%XEXTOOL%" -m r -r a -e u "%OUT%\%NAME%.xex"
if errorlevel 1 goto :fail

echo.
echo Done: "%CD%\%OUT%\%NAME%.xex"
echo Check with xextool -l: Retail, DLL Module, NO Title Module, Load Address 91E80000, Page Size 1000
goto :end

:clean
if exist "%OUT%" rmdir /s /q "%OUT%"
echo Cleaned.
goto :end

:noxedk
echo [ERROR] XEDK is not set - is the Xbox 360 SDK installed?
goto :fail

:nocl
echo [ERROR] cl.exe not found. Run this from the "Xbox 360 Command Prompt".
goto :fail

:noxextool
echo [ERROR] xextool.exe not found: "%XEXTOOL%". Edit the XEXTOOL line at the top of build.bat.
goto :fail

:nosrc
echo [ERROR] %SRC% is missing in "%CD%"
goto :fail

:noshaders
echo [ERROR] The compiled shaders are missing. Run shaders.bat first.
goto :fail

:noxexxml
echo [ERROR] xex.xml is missing in "%CD%"
goto :fail

:fail
echo.
echo [ERROR] The build stopped.

:end
echo.
pause
