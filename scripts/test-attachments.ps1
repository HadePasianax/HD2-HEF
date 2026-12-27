param([string]$Zig='zig')
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $root
$compiler=(Get-Command $Zig -ErrorAction Stop).Source
$build=Join-Path $root 'build'
New-Item -ItemType Directory -Force $build | Out-Null
$env:ZIG_LIB_DIR=Join-Path (Split-Path -Parent $compiler) 'lib'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $build 'zig-global'
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $build 'zig-local'
$env:TEMP=$build;$env:TMP=$build
$flags=@('cc','-target','x86_64-windows-gnu','-O2','-g0','-Wall','-Werror','-Wno-unused-parameter','-I',(Join-Path $root 'vendor/hellforge-sdk-20'))
function Compile {
 param([string[]]$Arguments)
 & $compiler @flags @Arguments
 if($LASTEXITCODE -ne 0){throw 'Compilation failed'}
}
$flags+=@('-I',(Join-Path $root 'include'))
Compile -Arguments @('tests/attachment.c','-o',(Join-Path $build 'attachment-test.exe'))
& (Join-Path $build 'attachment-test.exe')
if($LASTEXITCODE){throw 'Attachment tests failed'}
