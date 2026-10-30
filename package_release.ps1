#requires -Version 5.1
<#
    Package an already-built game configuration into the release archive that is
    handed out to users. Run it manually AFTER a successful .\build.ps1 (it does
    not compile anything, it only collects the build outputs).

    Archive layout (same as the hand-made TSE1.07_YYYY_MM_DD.zip):

        SE1_ClassicsPatch.gro        resources, repacked from Resources\ (7z)
        Bin\                         built binaries, Bin\DebugFiles\*.map, Plugins\
        Mods\                        Builds\<game>\Mods (des + mod folder)

    Usage:
        .\package_release.ps1                          # -> ..\TSE1.07_<today>.zip
        .\package_release.ps1 -Config Release_TFE105   # -> ..\TFE1.05_<today>.zip
        .\package_release.ps1 -Date 2026_11_02         # force the date in the name
        .\package_release.ps1 -Force                   # overwrite an existing archive
        .\package_release.ps1 -KeepStage               # keep the unpacked staging folder

    Notes:
      * Requires 7-Zip (7z.exe), same prerequisite as Resources\DeployResources.bat.
      * The repository's Resources\SE1_ClassicsPatch.gro is never modified: it is
        copied to the temp staging folder first and updated there.
      * ExtensionSample.dll (plugin sample) is never part of the release.
      * The archive is written to the workspace root (the folder above SuperProject).
#>
[CmdletBinding()]
param(
    [string]$Config  = 'Release_TSE107',
    [string]$Date    = (Get-Date).ToString('yyyy_MM_dd'),
    [string]$OutDir,
    [string]$SevenZip,
    [switch]$Force,
    [switch]$KeepStage
)

$ErrorActionPreference = 'Stop'

$repo = $PSScriptRoot                       # SuperProject
$root = Split-Path -Path $repo -Parent      # workspace root (SeriousSamEngine-impl)

# ── 0. Map the build configuration to the game and the release name ──────────
# Builds\<game> holds the files that are not build outputs (_OG fallbacks, Mods).
$gameByConfig = @{
    'Release_TSE107' = 'TSE107'
    'Release_TSE105' = 'TSE105'
    'Release_TFE105' = 'TFE105'
}
$nameByGame = @{
    'TSE107' = 'TSE1.07'
    'TSE105' = 'TSE1.05'
    'TFE105' = 'TFE1.05'
}

if (-not $gameByConfig.ContainsKey($Config)) {
    throw "Unknown configuration '$Config'. Known: $($gameByConfig.Keys -join ', ')"
}
$game     = $gameByConfig[$Config]
$name     = $nameByGame[$game]
$srcBin   = Join-Path $repo "Bin\$Config"
$gameDir  = Join-Path $repo "Builds\$game"

if ([string]::IsNullOrEmpty($OutDir)) { $OutDir = $root }
$outPath  = Join-Path $OutDir "$($name)_$($Date).zip"

Write-Host "== package_release.ps1  Config=$Config  Game=$game  Date=$Date =="

# ── 1. Locate 7-Zip ─────────────────────────────────────────────────────────
function Find-SevenZip {
    param([string]$Hint)
    if (-not [string]::IsNullOrEmpty($Hint)) {
        if (Test-Path -LiteralPath $Hint) { return $Hint }
        throw "7z.exe not found at '$Hint'."
    }
    foreach ($cmd in @('7z.exe', '7za.exe')) {
        $c = Get-Command $cmd -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($c) { return $c.Source }
    }
    foreach ($p in @(
        (Join-Path ${env:ProgramFiles} '7-Zip\7z.exe'),
        (Join-Path ${env:ProgramFiles(x86)} '7-Zip\7z.exe'),
        'C:\Program Files\7-Zip\7z.exe',
        'C:\Program Files (x86)\7-Zip\7z.exe',
        'E:\Program Files\7-Zip\7z.exe',
        'E:\Program Files (x86)\7-Zip\7z.exe'
    )) {
        if ($p -and (Test-Path -LiteralPath $p)) { return $p }
    }
    throw "7z.exe not found. Install 7-Zip (https://www.7-zip.org) or pass -SevenZip <path>."
}
$sz = Find-SevenZip $SevenZip
Write-Host "  7-Zip   : $sz"

function Invoke-7z {
    param([string]$WorkDir, [string[]]$Arguments)
    Push-Location -LiteralPath $WorkDir
    try {
        $out = & $sz @Arguments 2>&1
        $code = $LASTEXITCODE
    } finally {
        Pop-Location
    }
    if ($code -ge 2) {
        $out | Select-Object -Last 15 | ForEach-Object { Write-Host $_ }
        throw "7z failed (exit $code): $($Arguments -join ' ')"
    }
}

# ── 2. Verify the build outputs are there ───────────────────────────────────
$coreDll = Join-Path $srcBin 'ClassicsCore.dll'
$entDll  = Join-Path $srcBin 'Entities_Custom.dll'
$groSrc  = Join-Path $repo 'Resources\SE1_ClassicsPatch.gro'
$mods    = Join-Path $gameDir 'Mods'
$extraBin= Join-Path $gameDir 'Bin'
$sdl     = Join-Path $repo 'Extras\SDL\lib\x86\SDL3.dll'
$steam   = Join-Path $repo 'Extras\Steamworks\redistributable_bin\steam_api.dll'

$required = @(
    @('build output',  $coreDll),
    @('build output',  $entDll),
    @('resource pack', $groSrc),
    @('SDL3.dll',      $sdl),
    @('steam_api.dll', $steam)
)
$missing = @()
foreach ($r in $required) {
    if (-not (Test-Path -LiteralPath $r[1])) { $missing += "  $($r[0]) : $($r[1])" }
}
if ($missing.Count -gt 0) {
    throw ("Missing input(s) for the package:`n" + ($missing -join "`n") + "`nRun .\build.ps1 -Config $Config first.")
}

if (-not (Test-Path -LiteralPath $OutDir)) { New-Item -ItemType Directory -Path $OutDir -Force | Out-Null }

if ((Test-Path -LiteralPath $outPath) -and -not $Force) {
    throw "Archive already exists: $outPath`nPass -Force to overwrite it."
}

# Optional inputs: a configuration without the mod still packages, but says so.
foreach ($o in @(@('game extras', $extraBin), @('mod files', $mods))) {
    if (-not (Test-Path -LiteralPath $o[1])) {
        Write-Warning "No $($o[0]) at '$($o[1])' - the archive will not contain it."
    }
}

# Staleness check: sources edited after the binaries were linked? Generated
# .cpp files (Ecc output next to a .es of the same name) are not sources.
$srcDirs  = @((Join-Path $repo 'Core'), (Join-Path $repo 'CustomMod'), (Join-Path $repo 'CustomGameClient'))
$srcFiles = Get-ChildItem -Path $srcDirs -Recurse -File -Include *.cpp, *.h, *.es -ErrorAction SilentlyContinue
$esNames  = @{}
foreach ($f in $srcFiles | Where-Object { $_.Extension -eq '.es' }) {
    $esNames[$f.FullName.Substring(0, $f.FullName.Length - 3)] = $true
}
$newestSource = $srcFiles |
    Where-Object { -not ($_.Extension -eq '.cpp' -and $esNames.ContainsKey($_.FullName.Substring(0, $_.FullName.Length - 4))) } |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
$newestBinary = @($coreDll, $entDll) | ForEach-Object { Get-Item -LiteralPath $_ } |
                Sort-Object LastWriteTime | Select-Object -First 1
if ($newestSource -and $newestBinary -and $newestSource.LastWriteTime -gt $newestBinary.LastWriteTime) {
    Write-Warning ("Sources are newer than the build (`'{0}`' {1:yyyy-MM-dd HH:mm:ss} > {2:yyyy-MM-dd HH:mm:ss}) - rebuild first?" -f `
        $newestSource.Name, $newestSource.LastWriteTime, $newestBinary.LastWriteTime)
}

# ── 3. Stage the archive contents ───────────────────────────────────────────
$stage = Join-Path ([System.IO.Path]::GetTempPath()) "SamClassicPatch_pkg_$($game)_$($Date)"
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
$stBin     = Join-Path $stage 'Bin'
$stMaps    = Join-Path $stBin 'DebugFiles'
$stPlugins = Join-Path $stBin 'Plugins'
$stMods    = Join-Path $stage 'Mods'
foreach ($d in @($stBin, $stMaps, $stPlugins, $stMods)) { New-Item -ItemType Directory -Path $d -Force | Out-Null }

# 3a. Binaries: everything the build produced, except the plugin sample
$binFiles = Get-ChildItem -LiteralPath $srcBin -File |
            Where-Object { $_.Extension -in '.dll', '.exe' -and $_.Name -ne 'ExtensionSample.dll' }
foreach ($f in $binFiles) { Copy-Item -LiteralPath $f.FullName -Destination $stBin }

# 3b. Fallback binaries (EngineGUI_OG.dll, Shaders_OG.dll, Plugins\ReadMe.txt)
foreach ($f in (Get-ChildItem -LiteralPath $extraBin -File -Filter '*.dll' -ErrorAction SilentlyContinue)) {
    $dst = Join-Path $stBin $f.Name
    if (-not (Test-Path -LiteralPath $dst)) { Copy-Item -LiteralPath $f.FullName -Destination $stBin }
}
$pluginsReadme = Join-Path $extraBin 'Plugins\ReadMe.txt'
if (Test-Path -LiteralPath $pluginsReadme) { Copy-Item -LiteralPath $pluginsReadme -Destination $stPlugins }

# 3c. Third-party redistributables
Copy-Item -LiteralPath $sdl   -Destination $stBin
Copy-Item -LiteralPath $steam -Destination $stBin

# 3d. Plugins + debug symbols (maps), sample plugin excluded
foreach ($f in (Get-ChildItem -LiteralPath (Join-Path $srcBin 'Plugins') -File -Filter '*.dll' -ErrorAction SilentlyContinue)) {
    Copy-Item -LiteralPath $f.FullName -Destination $stPlugins
}
$maps = @()
$maps += Get-ChildItem -LiteralPath $srcBin -File -Filter '*.map' -ErrorAction SilentlyContinue |
         Where-Object { $_.Name -ne 'ExtensionSample.map' }
$maps += Get-ChildItem -LiteralPath (Join-Path $srcBin 'Plugins') -File -Filter '*.map' -ErrorAction SilentlyContinue
foreach ($f in $maps) { Copy-Item -LiteralPath $f.FullName -Destination $stMaps }

# 3e. Mod files (never ship the submodule bookkeeping)
if (Test-Path -LiteralPath $mods) {
    $null = & robocopy $mods $stMods /E /NFL /NDL /NJH /NJS /NP /XF '.git' '.gitignore' /XD '.git'
    if ($LASTEXITCODE -ge 8) { throw "robocopy failed (exit $LASTEXITCODE) while copying $mods" }
    Remove-Item -LiteralPath (Join-Path $stMods 'ClassicsPatchMod\.git')     -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath (Join-Path $stMods 'ClassicsPatchMod\.gitignore') -Force -ErrorAction SilentlyContinue
}

# 3f. Resource pack: copy the repo GRO, then add Resources\ on top of it
$stGro = Join-Path $stage 'SE1_ClassicsPatch.gro'
Copy-Item -LiteralPath $groSrc -Destination $stGro
Invoke-7z -WorkDir (Join-Path $repo 'Resources') -Arguments @('u', '-tzip', $stGro, '-r', '*', '-x!*.gro', '-x!*.bat')

# ── 4. Create the archive ───────────────────────────────────────────────────
if (Test-Path -LiteralPath $outPath) { Remove-Item -LiteralPath $outPath -Force }
Invoke-7z -WorkDir $stage -Arguments @('a', '-tzip', $outPath, '*', '-mx=9', '-r')

# ── 5. Sanity check + summary ───────────────────────────────────────────────
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($outPath)
try {
    $entries = $zip.Entries.Count
    $groEntry = $zip.Entries | Where-Object { $_.FullName -eq 'SE1_ClassicsPatch.gro' }
    $groOk = ($null -ne $groEntry) -and ($groEntry.Length -gt 0)
} finally {
    $zip.Dispose()
}
if (-not $groOk) { throw "Sanity check failed: SE1_ClassicsPatch.gro is missing from $outPath" }

$files = Get-ChildItem -LiteralPath $stage -Recurse -File
Write-Host ""
$inv = [System.Globalization.CultureInfo]::InvariantCulture
Write-Host ("  Bin\        {0,3} file(s)" -f ((Get-ChildItem -LiteralPath $stBin -File).Count))
Write-Host ("  DebugFiles\ {0,3} file(s)" -f $maps.Count)
Write-Host ("  Plugins\    {0,3} file(s)" -f ((Get-ChildItem -LiteralPath $stPlugins -File).Count))
Write-Host ("  Mods\       {0,3} file(s)" -f ((Get-ChildItem -LiteralPath $stMods -Recurse -File).Count))
Write-Host ("  GRO         {0} bytes" -f (Get-Item -LiteralPath $stGro).Length.ToString('N0', $inv))
Write-Host ("  staged      {0,3} file(s), {1} MB" -f $files.Count, (($files | Measure-Object Length -Sum).Sum / 1MB).ToString('N1', $inv))
Write-Host ""
Write-Host ("Archive: {0}  ({1} bytes, {2} entries)" -f $outPath, (Get-Item -LiteralPath $outPath).Length.ToString('N0', $inv), $entries)
Write-Host ("SHA-256: " + (Get-FileHash -LiteralPath $outPath -Algorithm SHA256).Hash)

if ($KeepStage) {
    Write-Host "Stage kept: $stage"
} else {
    Remove-Item -LiteralPath $stage -Recurse -Force
}
