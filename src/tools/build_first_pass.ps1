param([ValidateSet('configure','build','test')][string]$Phase='configure', [string]$BuildSource=(Join-Path (Split-Path $PSScriptRoot) 'viewer'),
    [string]$ArtifactName='first-pass', [string]$Channel='SnowPastel Shade Experimental', [string[]]$ExtraConfigureOptions=@(),
    [string]$ToolEnvironment=$env:VIRTUAL_ENV)
$ErrorActionPreference='Stop'
$projectRoot = Split-Path $PSScriptRoot
$artifactRoot = Join-Path $projectRoot "artifacts/$ArtifactName"
[IO.Directory]::CreateDirectory($artifactRoot) | Out-Null
$vs = & 'C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe' -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
if (!$vs) { throw 'VS2022 C++ tools missing' }
$cmakeBin=Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin'
if (!$ToolEnvironment) {
    $autobuildCommand = Get-Command autobuild.exe -CommandType Application -ErrorAction SilentlyContinue
    if (!$autobuildCommand) { throw 'Pass -ToolEnvironment with the path to a Python environment containing autobuild.' }
    $ToolEnvironment = Split-Path (Split-Path $autobuildCommand.Source)
}
$toolEnv=(Resolve-Path -LiteralPath $ToolEnvironment).Path
$env:PATH="$toolEnv/Scripts;$cmakeBin;$env:PATH"
$env:PYTHON="$toolEnv/Scripts/python.exe"
$env:PYTHONUTF8='1'
$env:PYTHONNOUSERSITE='1'
$env:AUTOBUILD="$toolEnv/Scripts/autobuild.exe"
$env:AUTOBUILD_ADDRSIZE='64'
$env:AUTOBUILD_VSVER='170'
$env:AUTOBUILD_BUILD_ID='1'
$env:AUTOBUILD_CPU_COUNT='2'
$env:AUTOBUILD_CONFIGURATION='ReleaseOS'
$env:AUTOBUILD_VARIABLES_FILE=Join-Path $projectRoot 'sources/build-variables/variables'
$env:AUTOBUILD_INSTALLABLE_CACHE=Join-Path $projectRoot 'artifacts/seed-cache'
foreach ($entry in @(@('APPDATA','roaming'),@('LOCALAPPDATA','local'),@('TEMP','temp'),@('TMP','temp'))) {
    $path=Join-Path $artifactRoot $entry[1]
    [IO.Directory]::CreateDirectory($path) | Out-Null
    [Environment]::SetEnvironmentVariable($entry[0],$path,'Process')
}
if (!(Test-Path "$BuildSource/indra/newview/pipeline.cpp")) { throw 'Prepare a short physical build copy first (see docs/FIRST_PASS.md)' }
if ((Get-Content "$BuildSource/indra/newview/pipeline.cpp" -Raw) -notmatch 'renderSnowPastelShade') { throw 'Wrong source tree' }
$template=[uri]::new((Join-Path $projectRoot 'sources/master-message-template/message_template.msg'))
Push-Location $BuildSource
try {
    if ($Phase -eq 'configure') {
        $options=@(
            "-DVIEWER_CHANNEL:STRING=$Channel"
            '-DCMAKE_CXX_FLAGS:STRING=/DWIN32 /D_WINDOWS /EHsc /utf-8'
            '-DCMAKE_C_FLAGS:STRING=/DWIN32 /D_WINDOWS /utf-8'
            '-DPACKAGE:BOOL=OFF','-DUSE_VELOPACK:BOOL=OFF','-DINSTALL_PROPRIETARY:BOOL=OFF'
            '-DUSE_KDU:BOOL=OFF','-DUSE_OPENAL:BOOL=ON','-DHAVOK:BOOL=OFF','-DHAVOK_TPV:BOOL=OFF'
            '-DUSE_BUGSPLAT:BOOL=OFF','-DLL_TESTS:BOOL=ON','-DENABLE_MEDIA_PLUGINS:BOOL=ON'
            "-DPython3_EXECUTABLE:FILEPATH=$env:PYTHON"
            "-DCMAKE_GENERATOR_INSTANCE:PATH=$vs"
            "-DTEMPLATE_VERIFIER_MASTER_URL:STRING=$($template.AbsoluteUri)"
        )
        $options += $ExtraConfigureOptions
        & $env:AUTOBUILD configure -c ReleaseOS --id 1 -- @options *> "$artifactRoot/configure.log"
    } elseif ($Phase -eq 'build') {
        & "$cmakeBin/cmake.exe" --build build-vc170-64 --config Release --parallel 2 *> "$artifactRoot/build.log"
    } else {
        & "$cmakeBin/ctest.exe" --test-dir build-vc170-64 -C Release --output-on-failure --output-junit "$artifactRoot/ctest.xml" *> "$artifactRoot/test.log"
    }
    $result=$LASTEXITCODE
    Write-Output "$Phase exit=$result; logs=$artifactRoot"
    if ($result) { throw "$Phase failed: $result" }
} finally { Pop-Location }
