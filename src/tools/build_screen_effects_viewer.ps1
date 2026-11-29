param([ValidateSet('configure','build','test')][string]$Phase='build',[string]$BuildSource='C:/SPSFX/v',[string]$ArtifactName='shade-viewer')
$ErrorActionPreference='Stop'
$projectRoot=Split-Path $PSScriptRoot
$old=Join-Path $BuildSource 'build-vc170-64/newview-fx-explorer/Release/snowpastel-fx-explorer.exe'
$before=if (Test-Path -LiteralPath $old) { (Get-FileHash -LiteralPath $old).Hash }
$options=@("-DSNOWPASTEL_FX_ROOT:PATH=$projectRoot/experiments/viewer-fx-explorer")
try {
    & "$PSScriptRoot/build_first_pass.ps1" -Phase $Phase -BuildSource $BuildSource -ArtifactName $ArtifactName -Channel 'SnowPastel Shade Viewer' -ExtraConfigureOptions $options
} finally {
    if ($before -and (Get-FileHash -LiteralPath $old).Hash -ne $before) {throw 'Previous explorer EXE changed'}
}
