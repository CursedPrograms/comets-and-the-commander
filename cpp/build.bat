@echo off
rem Builds dist\CometsAndTheCommander.exe: the web game in its own window (WebView2), the game packed inside it.
rem Needs Visual Studio 2022 and Python. Fetches Microsoft's WebView2 SDK once.
setlocal EnableDelayedExpansion
cd /d "%~dp0"
if not exist sdk\build\native\include\WebView2.h (
  echo Getting the WebView2 SDK, once...
  mkdir sdk 2>nul
  curl -sL -o sdk\wv2.zip https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/1.0.4314.35 || goto :error
  tar -xf sdk\wv2.zip -C sdk || goto :error
  del sdk\wv2.zip
)
if not exist vendor\three.min.js (
  mkdir vendor 2>nul
  curl -sL -o vendor\three.min.js https://cdnjs.cloudflare.com/ajax/libs/three.js/r128/three.min.js || goto :error
)
python pack_game.py || goto :error
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -property installationPath`) do set "VS=%%i"
if not defined VS set "VS=%ProgramFiles%\Microsoft Visual Studio\2022\Community"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || goto :error
mkdir dist 2>nul
rc /nologo /fo obj\app.res app.rc || goto :error
cl /nologo /EHsc /std:c++17 /O2 /MT /utf-8 /DUNICODE /D_UNICODE /Isdk\build\native\include /Iobj /Foobj\ main.cpp obj\app.res ^
   /Fe:dist\CometsAndTheCommander.exe /link /SUBSYSTEM:WINDOWS sdk\build\native\x64\WebView2LoaderStatic.lib || goto :error
echo Built: cpp\dist\CometsAndTheCommander.exe
exit /b 0
:error
echo Build failed.
exit /b 1
