param(
    [ValidateSet('runtime','runtime-configure','runtime-build','viewer-configure','viewer-build','viewer-test')]
    [string]$Phase='runtime',
    [string]$SourceRoot=(Split-Path (Split-Path $PSScriptRoot)),
    [string]$ToolEnvironment='',
    [string]$PackageCache='',
    [int]$Jobs=1
)
$ErrorActionPreference='Stop'
$SourceRoot=(Resolve-Path -LiteralPath $SourceRoot).Path
$vs = & 'C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe' -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
if (!$vs) { throw 'Visual Studio 2022 C++ Build Tools are required.' }
$cmakeBin=Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin'
$cmake=Join-Path $cmakeBin 'cmake.exe'
function Invoke-Checked([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}
if ($Phase -in @('runtime','runtime-configure')) {
    Invoke-Checked $cmake @('-S',"$SourceRoot/work/shared-tracking",'-B',"$SourceRoot/build-runtime",
        '-G','Visual Studio 17 2022','-A','x64',"-DCMAKE_GENERATOR_INSTANCE:PATH=$vs",
        "-DSNOWPASTEL_BASE_SOURCE:PATH=$SourceRoot/reshade-full")
}
if ($Phase -in @('runtime','runtime-build')) {
    Invoke-Checked $cmake @('--build',"$SourceRoot/build-runtime",'--config','Release','--target','ReShade','--parallel',"$Jobs")
}
if ($Phase -eq 'viewer-configure') {
    if (!$ToolEnvironment) { throw 'Set -ToolEnvironment to a Python virtual environment with autobuild installed.' }
    $ToolEnvironment=(Resolve-Path -LiteralPath $ToolEnvironment).Path
    $env:PATH="$ToolEnvironment/Scripts;$cmakeBin;$env:PATH"
    $env:PYTHON="$ToolEnvironment/Scripts/python.exe"
    $physicalSource = & $env:PYTHON -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' $SourceRoot
    if ($LASTEXITCODE -ne 0) { throw 'Could not resolve the source path.' }
    if ($physicalSource.Length -gt 32) {
        throw "Extract the source ZIP to a physically short path such as C:\sv-src (32 characters or fewer). Autobuild resolves subst aliases. Current path: $physicalSource"
    }
    $env:PYTHONUTF8='1'
    $env:PYTHONNOUSERSITE='1'
    $env:AUTOBUILD_ADDRSIZE='64'
    $env:AUTOBUILD_VSVER='170'
    $env:AUTOBUILD_BUILD_ID='1'
    $env:AUTOBUILD_CPU_COUNT="$Jobs"
    $env:AUTOBUILD_CONFIGURATION='ReleaseOS'
    $env:AUTOBUILD_VARIABLES_FILE="$SourceRoot/sources/build-variables/variables"
    $env:AUTOBUILD_INSTALLABLE_CACHE=if ($PackageCache) { (Resolve-Path -LiteralPath $PackageCache).Path } else { "$SourceRoot/build-package-cache" }
    $template=[uri]::new("$SourceRoot/sources/master-message-template/message_template.msg")
    Push-Location "$SourceRoot/viewer"
    try {
        Invoke-Checked "$ToolEnvironment/Scripts/autobuild.exe" @('configure','-c','ReleaseOS','--id','1','--',
            '-DVIEWER_CHANNEL:STRING=SnowPastel Shade Viewer',
            '-DCMAKE_CXX_FLAGS:STRING=/DWIN32 /D_WINDOWS /EHsc /utf-8',
            '-DCMAKE_C_FLAGS:STRING=/DWIN32 /D_WINDOWS /utf-8',
            '-DPACKAGE:BOOL=OFF','-DUSE_VELOPACK:BOOL=OFF','-DINSTALL_PROPRIETARY:BOOL=OFF',
            '-DUSE_KDU:BOOL=OFF','-DUSE_OPENAL:BOOL=ON','-DHAVOK:BOOL=OFF','-DHAVOK_TPV:BOOL=OFF',
            '-DUSE_BUGSPLAT:BOOL=OFF','-DLL_TESTS:BOOL=ON','-DENABLE_MEDIA_PLUGINS:BOOL=ON',
            "-DPython3_EXECUTABLE:FILEPATH=$env:PYTHON", "-DCMAKE_GENERATOR_INSTANCE:PATH=$vs",
            "-DTEMPLATE_VERIFIER_MASTER_URL:STRING=$($template.AbsoluteUri)",
            "-DSNOWPASTEL_FX_ROOT:PATH=$SourceRoot/work/shared-tracking",
            "-DRESHADE_FX_SOURCE_DIR:PATH=$SourceRoot/reshade-full/source")
    } finally { Pop-Location }
}
if ($Phase -eq 'viewer-build') {
    Invoke-Checked $cmake @('--build',"$SourceRoot/viewer/build-vc170-64",'--config','Release','--parallel',"$Jobs")
}
if ($Phase -eq 'viewer-test') {
    Invoke-Checked "$cmakeBin/ctest.exe" @('--test-dir',"$SourceRoot/viewer/build-vc170-64",'-C','Release','--output-on-failure')
}
