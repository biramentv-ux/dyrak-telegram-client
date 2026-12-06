param([switch]$Build)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
# TDLib/tdjson live only under build/phase0-deps/ucrt64/bin. They are NOT on the
# system PATH, so a bare ctest fails with STATUS_DLL_NOT_FOUND. We prepend them
# (and the MSYS2 ucrt64 toolchain) to $env:Path locally and restore it after.
$dep=Join-Path $root 'build\phase0-deps\ucrt64\bin'
$msys='C:\msys64\ucrt64\bin'
if(!(Test-Path -LiteralPath $dep)){throw 'Phase 0 deps (ucrt64) are missing. Run Build-Phase0.ps1 first.'}
if(!(Test-Path -LiteralPath (Join-Path $root 'build\phase0-native'))){throw 'Phase 0 not built. Run Build-Phase0.ps1 first.'}
$original=$env:Path
try {
  $env:Path="$dep;$msys;$original"
  ctest.exe --test-dir (Join-Path $root 'build\phase0-native') --output-on-failure
  if($LASTEXITCODE -ne 0){throw "CTest failed (exit $LASTEXITCODE)"}
} finally { $env:Path=$original }
