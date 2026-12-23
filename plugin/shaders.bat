@echo off
REM XSharper shaders - compiles the HLSL files in "shaders" to Xbox 360
REM microcode headers (shaders\*.h), which XSharper.cpp includes.
REM Run it before build.bat, and again whenever a .hlsl file changes.
REM No ( ) blocks on purpose: the XDK path contains "(x86)", which breaks them.

setlocal
cd /d "%~dp0"

if not defined XEDK goto :noxedk

set "FXC=%XEDK%\bin\win32\fxc.exe"
if exist "%~dp0fxc.exe" set "FXC=%~dp0fxc.exe"
if not exist "%FXC%" goto :nofxc

"%FXC%" /nologo /T vs_3_0 /E main /Vn g_FullscreenVs /Fh shaders\fullscreen_vs.h shaders\fullscreen_vs.hlsl
if errorlevel 1 goto :fail

REM Post pass: one shader per option combination (no runtime constants).
REM L = level (12/25/37/50 %), n = refined, f = with FXAA;
REM fxaa_ps = FXAA only (sharpening off).
"%FXC%" /nologo /T ps_3_0 /E main /D SHARPEN=0 /D FXAA=1 /Vn g_FxaaPs /Fh shaders\fxaa_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
REM XSharp (our own): xsL, n = refined (smooths grain), f = with FXAA.
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=0.5 /D XWIDE=0.3 /D NOISE=0 /D FXAA=0 /Vn g_Xs1Ps /Fh shaders\xs1_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.0 /D XWIDE=0.55 /D NOISE=0 /D FXAA=0 /Vn g_Xs2Ps /Fh shaders\xs2_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.5 /D XWIDE=0.85 /D NOISE=0 /D FXAA=0 /Vn g_Xs3Ps /Fh shaders\xs3_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=2.1 /D XWIDE=1.2 /D NOISE=0 /D FXAA=0 /Vn g_Xs4Ps /Fh shaders\xs4_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=0.5 /D XWIDE=0.3 /D NOISE=1 /D FXAA=0 /Vn g_Xs1nPs /Fh shaders\xs1n_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.0 /D XWIDE=0.55 /D NOISE=1 /D FXAA=0 /Vn g_Xs2nPs /Fh shaders\xs2n_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.5 /D XWIDE=0.85 /D NOISE=1 /D FXAA=0 /Vn g_Xs3nPs /Fh shaders\xs3n_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=2.1 /D XWIDE=1.2 /D NOISE=1 /D FXAA=0 /Vn g_Xs4nPs /Fh shaders\xs4n_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=0.5 /D XWIDE=0.3 /D NOISE=0 /D FXAA=1 /Vn g_Xs1fPs /Fh shaders\xs1f_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.0 /D XWIDE=0.55 /D NOISE=0 /D FXAA=1 /Vn g_Xs2fPs /Fh shaders\xs2f_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.5 /D XWIDE=0.85 /D NOISE=0 /D FXAA=1 /Vn g_Xs3fPs /Fh shaders\xs3f_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=2.1 /D XWIDE=1.2 /D NOISE=0 /D FXAA=1 /Vn g_Xs4fPs /Fh shaders\xs4f_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=0.5 /D XWIDE=0.3 /D NOISE=1 /D FXAA=1 /Vn g_Xs1nfPs /Fh shaders\xs1nf_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.0 /D XWIDE=0.55 /D NOISE=1 /D FXAA=1 /Vn g_Xs2nfPs /Fh shaders\xs2nf_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.5 /D XWIDE=0.85 /D NOISE=1 /D FXAA=1 /Vn g_Xs3nfPs /Fh shaders\xs3nf_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=2.1 /D XWIDE=1.2 /D NOISE=1 /D FXAA=1 /Vn g_Xs4nfPs /Fh shaders\xs4nf_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
REM RCAS (FSR 1 sharpener): rcasL, n = denoise, f = with FXAA. RSCALE = its
REM strength (2^-sharpness: 0.25 / 0.42 / 0.66 / 0.87).
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.25 /D NOISE=0 /D FXAA=0 /Vn g_Rcas1Ps /Fh shaders\rcas1_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.42 /D NOISE=0 /D FXAA=0 /Vn g_Rcas2Ps /Fh shaders\rcas2_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.66 /D NOISE=0 /D FXAA=0 /Vn g_Rcas3Ps /Fh shaders\rcas3_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.87 /D NOISE=0 /D FXAA=0 /Vn g_Rcas4Ps /Fh shaders\rcas4_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.25 /D NOISE=1 /D FXAA=0 /Vn g_Rcas1nPs /Fh shaders\rcas1n_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.42 /D NOISE=1 /D FXAA=0 /Vn g_Rcas2nPs /Fh shaders\rcas2n_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.66 /D NOISE=1 /D FXAA=0 /Vn g_Rcas3nPs /Fh shaders\rcas3n_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.87 /D NOISE=1 /D FXAA=0 /Vn g_Rcas4nPs /Fh shaders\rcas4n_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.25 /D NOISE=0 /D FXAA=1 /Vn g_Rcas1fPs /Fh shaders\rcas1f_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.42 /D NOISE=0 /D FXAA=1 /Vn g_Rcas2fPs /Fh shaders\rcas2f_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.66 /D NOISE=0 /D FXAA=1 /Vn g_Rcas3fPs /Fh shaders\rcas3f_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.87 /D NOISE=0 /D FXAA=1 /Vn g_Rcas4fPs /Fh shaders\rcas4f_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.25 /D NOISE=1 /D FXAA=1 /Vn g_Rcas1nfPs /Fh shaders\rcas1nf_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.42 /D NOISE=1 /D FXAA=1 /Vn g_Rcas2nfPs /Fh shaders\rcas2nf_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.66 /D NOISE=1 /D FXAA=1 /Vn g_Rcas3nfPs /Fh shaders\rcas3nf_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.87 /D NOISE=1 /D FXAA=1 /Vn g_Rcas4nfPs /Fh shaders\rcas4nf_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail

REM XEdge (our own anti-aliasing) instead of FXAA: e at the end of the name.
"%FXC%" /nologo /T ps_3_0 /E main /D SHARPEN=0 /D EDGE=1 /Vn g_XedgePs /Fh shaders\xedge_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=0.5 /D XWIDE=0.3 /D NOISE=0 /D EDGE=1 /Vn g_Xs1ePs /Fh shaders\xs1e_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.0 /D XWIDE=0.55 /D NOISE=0 /D EDGE=1 /Vn g_Xs2ePs /Fh shaders\xs2e_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.5 /D XWIDE=0.85 /D NOISE=0 /D EDGE=1 /Vn g_Xs3ePs /Fh shaders\xs3e_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=2.1 /D XWIDE=1.2 /D NOISE=0 /D EDGE=1 /Vn g_Xs4ePs /Fh shaders\xs4e_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=0.5 /D XWIDE=0.3 /D NOISE=1 /D EDGE=1 /Vn g_Xs1nePs /Fh shaders\xs1ne_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.0 /D XWIDE=0.55 /D NOISE=1 /D EDGE=1 /Vn g_Xs2nePs /Fh shaders\xs2ne_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=1.5 /D XWIDE=0.85 /D NOISE=1 /D EDGE=1 /Vn g_Xs3nePs /Fh shaders\xs3ne_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D XSHARP=1 /D XFINE=2.1 /D XWIDE=1.2 /D NOISE=1 /D EDGE=1 /Vn g_Xs4nePs /Fh shaders\xs4ne_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.25 /D NOISE=0 /D EDGE=1 /Vn g_Rcas1ePs /Fh shaders\rcas1e_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.42 /D NOISE=0 /D EDGE=1 /Vn g_Rcas2ePs /Fh shaders\rcas2e_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.66 /D NOISE=0 /D EDGE=1 /Vn g_Rcas3ePs /Fh shaders\rcas3e_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.87 /D NOISE=0 /D EDGE=1 /Vn g_Rcas4ePs /Fh shaders\rcas4e_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.25 /D NOISE=1 /D EDGE=1 /Vn g_Rcas1nePs /Fh shaders\rcas1ne_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.42 /D NOISE=1 /D EDGE=1 /Vn g_Rcas2nePs /Fh shaders\rcas2ne_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.66 /D NOISE=1 /D EDGE=1 /Vn g_Rcas3nePs /Fh shaders\rcas3ne_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail
"%FXC%" /nologo /T ps_3_0 /E main /D RSCALE=0.87 /D NOISE=1 /D EDGE=1 /Vn g_Rcas4nePs /Fh shaders\rcas4ne_ps.h shaders\cas_ps.hlsl
if errorlevel 1 goto :fail

echo.
echo Done: shaders\*.h
goto :end

:noxedk
echo [ERROR] XEDK is not set - is the Xbox 360 SDK installed?
goto :fail

:nofxc
echo [ERROR] fxc.exe not found: "%FXC%"
goto :fail

:fail
echo.
echo [ERROR] The shader build stopped.

:end
echo.
pause
