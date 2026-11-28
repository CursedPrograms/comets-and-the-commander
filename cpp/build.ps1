# Builds dist\CometsAndTheCommander.exe (Windows only: it's a WebView2 window). Runs build.bat.
& cmd /c "`"$PSScriptRoot\build.bat`""
exit $LASTEXITCODE
