param(
    [Parameter(Mandatory=$true)][string[]]$SourceFolder,
    [string]$Preset = '*'
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$library=Join-Path $root 'ScreenEffects'
$data=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'catalog.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$entries=@($data.presets | Where-Object {$_.status -eq 'external' -and ($_.path -like $Preset -or $_.install_path -like $Preset)})
if (!$entries.Count){Write-Output 'No matching optional preset.'; return}
$needed=@{}
foreach ($entry in $entries){
    $needed[$entry.sha256]=$true
    foreach ($name in $entry.assets){
        $item=$data.assets.PSObject.Properties[$name].Value
        $needed[$item.sha256]=$true
        if ($item.bundled_sha256){$needed[$item.bundled_sha256]=$true}
    }
}
$found=@{}
foreach ($dir in (@($library,(Join-Path $PSScriptRoot 'Presets')) + $SourceFolder)){
    if (!(Test-Path -LiteralPath $dir -PathType Container)){continue}
    foreach ($file in Get-ChildItem -LiteralPath $dir -File -Recurse){
        if ($file.Extension -notin '.ini','.fx','.fxh','.h','.png','.jpg','.jpeg','.dds','.bmp','.tga','.cube'){continue}
        $hash=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        if ($needed.ContainsKey($hash)){$found[$hash]=$file.FullName}
    }
}
function Destination([string]$name){
    $prefix=[IO.Path]::GetFullPath($library)+[IO.Path]::DirectorySeparatorChar
    $path=[IO.Path]::GetFullPath((Join-Path $library $name))
    if (!$path.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)){throw "Invalid catalog path: $name"}
    return $path
}
function Install-Verified($file){
    $dest=Destination $file.name
    if (Test-Path -LiteralPath $dest){
        if ((Get-FileHash -LiteralPath $dest).Hash -ne $file.hash){throw "Different file already exists: $dest"}
        return
    }
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest)) | Out-Null
    $tmp=$dest+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
    try {
        [IO.File]::Copy($found[$file.hash],$tmp)
        if ((Get-FileHash -LiteralPath $tmp).Hash -ne $file.hash){throw "Source changed: $tmp"}
        [IO.File]::Move($tmp,$dest)
    } finally { if (Test-Path -LiteralPath $tmp){[IO.File]::Delete($tmp)} }
}
foreach ($entry in $entries){
    if ($entry.unresolved.Count){Write-Output ("Manual review: "+$entry.path+" | "+($entry.unresolved -join ', ')); continue}
    $files=@(foreach ($name in $entry.assets){
        $asset=$data.assets.PSObject.Properties[$name].Value
        $hash=$asset.sha256
        $installed=Destination $name
        if ($asset.bundled_sha256 -and (Test-Path -LiteralPath $installed -PathType Leaf) -and (Get-FileHash -LiteralPath $installed).Hash -eq $asset.bundled_sha256){
            $hash=$asset.bundled_sha256
        }
        [pscustomobject]@{name=$name;hash=$hash}
    })
    $presetPath=if ($entry.install_path){$entry.install_path}else{$entry.path}
    $files+= [pscustomobject]@{name=('library/presets/'+$presetPath);hash=$entry.sha256}
    $missing=@($files | Where-Object {!$found.ContainsKey($_.hash)})
    if ($missing.Count){Write-Output ($entry.path+' | missing: '+($missing.name -join ', ')); continue}
    foreach ($file in $files){ Install-Verified $file }
    if ($entry.distributed){
        $marker=Destination ('library/presets/'+$entry.path.Split('/')[0]+'/.distributed-source')
        if (!(Test-Path -LiteralPath $marker)){[IO.File]::WriteAllText($marker,'')}
    }
    Write-Output ('Installed: '+$presetPath)
}

