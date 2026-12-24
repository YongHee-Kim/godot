# Builds mmlsynth.exe, the synthesiser without the engine, in a few seconds. Needs Visual Studio.
# Usage: pwsh -NoProfile -File build.ps1 [-Out folder]. The default folder is out/ next to this file.
param([string]$Out = (Join-Path $PSScriptRoot "out"))
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -property installationPath
New-Item -ItemType Directory -Force (Join-Path $Out "obj") | Out-Null
$env:Path = "$(Split-Path $vswhere);$env:Path"
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && cd /d `"$PSScriptRoot`" && cl /nologo /std:c++17 /O2 /EHsc /W3 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS ..\synth\*.cpp main.cpp /Fe:`"$Out\mmlsynth.exe`" /Fo:`"$Out\obj\\`" "
exit $LASTEXITCODE
