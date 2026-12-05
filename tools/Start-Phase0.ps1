param([switch]$Probe,[string]$Profile='default')
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$dep=Join-Path $root 'build\phase0-deps\ucrt64\bin'
$exe=Join-Path $root 'build\phase0-native\tc_phase0.exe'
if(!(Test-Path -LiteralPath $exe) -or !(Test-Path -LiteralPath $dep)){throw 'Build Phase 0 before starting.'}
$original=$env:Path
try {
 $env:Path="$dep;C:\msys64\ucrt64\bin;$original"
 if($Probe){ & $exe --probe } else { & $exe --local-login $Profile }
 if($LASTEXITCODE -ne 0){throw "Phase 0 exit $LASTEXITCODE"}
} finally { $env:Path=$original }
