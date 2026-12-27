param([string]$Zig='zig',[switch]$EnableSampleSpend)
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

$target=Join-Path $build 'training.hef-examples'
New-Item -ItemType Directory -Force $target | Out-Null
if($EnableSampleSpend){$flags+='-DENABLE_SAMPLE_SPEND'}
Compile -Arguments @('-shared','examples/demo.c','examples/frostbite.c','-luser32','-o',(Join-Path $target 'hef_examples.dll'))
Copy-Item -LiteralPath 'examples/hellforge-mod.json' -Destination $target
Copy-Item -LiteralPath 'examples/assets/HEF_LABS.png' -Destination (Join-Path $target 'icon.png')
Compile -Arguments @('examples/test_purchase.c','-o',(Join-Path $build 'test_purchase.exe'))
& (Join-Path $build 'test_purchase.exe')
if($LASTEXITCODE){throw 'Purchase regression failed'}
Write-Output $target

foreach($lab in @('content-lab','status-lab','attachment-lab')){
    $source=Join-Path $root "examples/$lab"
    $manifest=Join-Path $source 'hellforge-mod.json'
    $info=Get-Content -Raw -LiteralPath $manifest | ConvertFrom-Json
    $folder=Join-Path $build $info.id
    New-Item -ItemType Directory -Force $folder | Out-Null
    $files=@((Join-Path $source 'src/lab.c'))
    if($lab -eq 'status-lab'){$files+=Join-Path $source 'src/frostbite.c'}
    Compile -Arguments (@('-shared')+$files+@('-luser32','-o',(Join-Path $folder $info.code.dll)))
    Copy-Item -LiteralPath $manifest -Destination $folder
    Copy-Item -LiteralPath 'examples/assets/HEF_LABS.png' -Destination (Join-Path $folder 'icon.png')
    Write-Output $folder
}
