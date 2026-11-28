#!/bin/sh
# Builds dist/CometsAndTheCommander.exe. Windows only (a WebView2 window): from Git Bash this runs build.bat.
# On Linux and macOS, play the web version: open ../index.html or https://cursedprograms.github.io/comets-and-the-commander/
cd "$(dirname "$0")" || exit 1
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) cmd.exe //c build.bat ;;
  *) echo "The exe is Windows only. Play the web version instead: open ../index.html"; exit 1 ;;
esac
