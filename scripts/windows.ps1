# Run in a clean checkout after a Release build with the Windows Qt SDK.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Set-Location $root
$version = python scripts/candidate.py version
if ($LASTEXITCODE) { throw 'Cannot determine version' }
$dir = Join-Path $root 'dist/native'
$stage = Join-Path $dir 'Personal Pointer'
$unpack = Join-Path $dir 'unpacked'
if ((Test-Path $stage) -or (Test-Path $unpack)) { throw 'Use an empty staging directory' }
New-Item -ItemType Directory -Path $stage -Force | Out-Null
Copy-Item 'build/native/Release/personal-pointer.exe' $stage
$exe = Join-Path $stage 'personal-pointer.exe'
windeployqt --release --no-translations --no-compiler-runtime $exe
if ($LASTEXITCODE) { throw 'windeployqt failed' }
Copy-Item -Recurse packaging/licenses $stage
Copy-Item LICENSE, THIRD_PARTY_NOTICES.md, docs/NATIVE.md, docs/NATIVE.fa.md $stage
$archive = Join-Path $dir "personal-pointer-$version-windows-x64.zip"
Compress-Archive -Path $stage -DestinationPath $archive
Expand-Archive -Path $archive -DestinationPath $unpack
$unpacked = Join-Path $unpack 'Personal Pointer'
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
Remove-Item Env:QT_PLUGIN_PATH, Env:QT_QPA_PLATFORM_PLUGIN_PATH, Env:QML2_IMPORT_PATH -ErrorAction SilentlyContinue
$proc = Start-Process -FilePath (Join-Path $unpacked 'personal-pointer.exe') -WorkingDirectory $unpacked -ArgumentList '--self-test' -PassThru
if (-not $proc.WaitForExit(35000)) { $proc.Kill(); throw 'Packaged self-test timed out' }
if ($proc.ExitCode -ne 0) { throw "Packaged Windows self-test failed ($($proc.ExitCode))" }
Write-Output "Tested $archive"
