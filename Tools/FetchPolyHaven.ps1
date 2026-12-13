# MythFPS: downloads the photoscanned CC0 materials and props listed in
# Art/External/polyhaven.json from Poly Haven (https://polyhaven.com, CC0 1.0 public domain)
# into Art/External/PolyHaven/ (git-ignored). Twin of Tools/fetch_polyhaven.py.
# Windows PowerShell 5.1 compatible, no extra modules.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File Tools\FetchPolyHaven.ps1 [-Resolution 2k] [-TexturesOnly] [-ModelsOnly] [-Only id1,id2]
#
# Files already present with the expected size are skipped. Tools/SetupArt.py imports whatever
# is there; anything missing falls back to the generated textures in Art/Textures.
param(
    [string]$Resolution = "",
    [switch]$TexturesOnly,
    [switch]$ModelsOnly,
    [string[]]$Only = @()
)
$ErrorActionPreference = "Continue"
$ProgressPreference = "SilentlyContinue"   # the progress bar makes Invoke-WebRequest many times slower
try {
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
} catch {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
}

$Project = Split-Path -Parent $PSScriptRoot
$ManifestPath = Join-Path $Project "Art\External\polyhaven.json"
$Out = Join-Path $Project "Art\External\PolyHaven"
$Api = "https://api.polyhaven.com"
$UserAgent = "MythFPS-AssetFetcher/1.0"
$TexMaps = @("Diffuse", "nor_dx", "arm")
$SkipKeys = @("fbx", "gltf", "blend", "usd", "mtlx")

$Stats = @{ Downloaded = 0; Skipped = 0; Failed = 0; Bytes = [int64]0 }
$Failures = New-Object System.Collections.Generic.List[string]

function Get-Prop($Obj, [string]$Name) {
    if ($null -eq $Obj) { return $null }
    $p = $Obj.PSObject.Properties[$Name]
    if ($null -eq $p) { return $null }
    return $p.Value
}

function Test-NotFound($Err) {
    try {
        $resp = $Err.Exception.Response
        if ($null -ne $resp -and [int]$resp.StatusCode -eq 404) { return $true }
    } catch { }
    return $false
}

function Get-Json([string]$Url, [int]$Retries = 3) {
    for ($i = 1; $i -le $Retries; $i++) {
        try {
            return Invoke-RestMethod -Uri $Url -UseBasicParsing -UserAgent $UserAgent -TimeoutSec 60
        } catch {
            if ((Test-NotFound $_) -or $i -eq $Retries) { throw }
            Start-Sleep -Seconds (2 * $i)
        }
    }
}

function Save-File([string]$Url, [string]$Dest, $Size) {
    if (Test-Path -LiteralPath $Dest) {
        if ($null -eq $Size -or (Get-Item -LiteralPath $Dest).Length -eq [int64]$Size) {
            $Stats.Skipped++
            return $true
        }
    }
    $dir = Split-Path -Parent $Dest
    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    $tmp = "$Dest.part"
    for ($i = 1; $i -le 3; $i++) {
        try {
            Invoke-WebRequest -Uri $Url -OutFile $tmp -UseBasicParsing -UserAgent $UserAgent -TimeoutSec 300
            Move-Item -LiteralPath $tmp -Destination $Dest -Force
            $len = (Get-Item -LiteralPath $Dest).Length
            $Stats.Downloaded++
            $Stats.Bytes += $len
            Write-Host ("  + {0} ({1:N1} MB)" -f (Split-Path -Leaf $Dest), ($len / 1MB))
            return $true
        } catch {
            if ((Test-NotFound $_) -or $i -eq 3) {
                Remove-Item -LiteralPath $tmp -ErrorAction SilentlyContinue
                $Stats.Failed++
                $Failures.Add("$Url ($($_.Exception.Message))")
                Write-Warning ("  {0}: {1}" -f (Split-Path -Leaf $Dest), $_.Exception.Message)
                return $false
            }
            Start-Sleep -Seconds (2 * $i)
        }
    }
    return $false
}

# entry = { "2k": { "jpg": { url, size, md5 } } } -> @(url, size) or $null
function Select-Map($Entry, [string]$Res, [string[]]$Formats = @("jpg", "png")) {
    if ($null -eq $Entry -or $Entry -is [string]) { return $null }
    $byFmt = Get-Prop $Entry $Res
    if ($null -eq $byFmt) { $byFmt = Get-Prop $Entry "2k" }
    if ($null -eq $byFmt) { $byFmt = Get-Prop $Entry "1k" }
    if ($null -eq $byFmt -or $byFmt -is [string]) { return $null }
    foreach ($fmt in $Formats) {
        $f = Get-Prop $byFmt $fmt
        if ($null -ne $f -and $null -ne (Get-Prop $f "url")) { return @((Get-Prop $f "url"), (Get-Prop $f "size")) }
    }
    return $null
}

function Get-UrlLeaf([string]$Url) { return $Url.Substring($Url.LastIndexOf('/') + 1) }

function Get-Texture($Asset, [string]$Res) {
    $id = $Asset.id
    Write-Host "texture $id"
    try { $files = Get-Json "$Api/files/$id" } catch {
        $Stats.Failed++; $Failures.Add("${id}: api ($($_.Exception.Message))")
        Write-Warning "  api: $($_.Exception.Message)"
        return
    }
    $keys = @($TexMaps)
    if (Get-Prop $Asset "disp") { $keys += "Displacement" }
    foreach ($key in $keys) {
        $formats = @("jpg", "png")
        if ($key -eq "Displacement") { $formats = @("png", "jpg") }
        $found = Select-Map (Get-Prop $files $key) $Res $formats
        if ($null -eq $found) { Write-Host "  ? no $Res $key map"; continue }
        $dest = Join-Path $Out ("Textures\{0}\{1}" -f $id, (Get-UrlLeaf $found[0]))
        [void](Save-File $found[0] $dest $found[1])
    }
}

function Get-Model($Asset, [string]$Res) {
    $id = $Asset.id
    Write-Host "model $id"
    try { $files = Get-Json "$Api/files/$id" } catch {
        $Stats.Failed++; $Failures.Add("${id}: api ($($_.Exception.Message))")
        Write-Warning "  api: $($_.Exception.Message)"
        return
    }
    $folder = Join-Path $Out "Models\$id"
    $fbxRoot = Get-Prop $files "fbx"
    $fbxRes = Get-Prop $fbxRoot $Res
    if ($null -eq $fbxRes) { $fbxRes = Get-Prop $fbxRoot "2k" }
    $fbx = Get-Prop $fbxRes "fbx"
    if ($null -eq $fbx) {
        $Stats.Failed++; $Failures.Add("${id}: no fbx")
        Write-Warning "  no fbx"
        return
    }
    [void](Save-File $fbx.url (Join-Path $folder (Get-UrlLeaf $fbx.url)) (Get-Prop $fbx "size"))
    $have = @{}
    $include = Get-Prop $fbx "include"
    if ($null -ne $include) {
        foreach ($p in $include.PSObject.Properties) {
            $rel = $p.Name
            $info = $p.Value
            $leaf = Get-UrlLeaf $rel
            if ($rel.ToLower().EndsWith(".exr")) {
                # EXR maps are big and unnecessary: take the DirectX-normal jpg twin instead.
                if ($leaf.Contains("_nor_gl_")) {
                    $jpg = $info.url.Replace("/exr/", "/jpg/").Replace("_nor_gl_", "_nor_dx_")
                    $jpg = $jpg.Substring(0, $jpg.LastIndexOf('.')) + ".jpg"
                    $target = Join-Path $folder ("textures\" + (Get-UrlLeaf $jpg))
                    if (Save-File $jpg $target $null) { $have[(Get-UrlLeaf $jpg)] = $true }
                }
                continue
            }
            $dest = Join-Path $folder ($rel -replace '/', '\')
            if (Save-File $info.url $dest (Get-Prop $info "size")) { $have[$leaf] = $true }
        }
    }
    foreach ($p in $files.PSObject.Properties) {
        $key = $p.Name
        if ($SkipKeys -contains $key) { continue }
        $low = $key.ToLower()
        if (-not ($TexMaps -contains $key) -and -not $low.Contains("alpha") -and -not $low.Contains("opacity")) { continue }
        $found = Select-Map $p.Value $Res
        if ($null -eq $found) { continue }
        $leaf = Get-UrlLeaf $found[0]
        if ($have.ContainsKey($leaf)) { continue }
        [void](Save-File $found[0] (Join-Path $folder ("textures\" + $leaf)) $found[1])
    }
}

function Write-Credits($Manifest) {
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("# Poly Haven assets"); $lines.Add("")
    $lines.Add("Photoscanned materials and models by [Poly Haven](https://polyhaven.com), released under")
    $lines.Add("[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (public domain). Thank you to the")
    $lines.Add("Poly Haven team and their artists; consider supporting them at https://www.patreon.com/polyhaven.")
    $lines.Add(""); $lines.Add("Downloaded by Tools/FetchPolyHaven.ps1 / Tools/fetch_polyhaven.py from Art/External/polyhaven.json."); $lines.Add("")
    $offline = 0
    foreach ($section in @(@("Textures", $Manifest.textures), @("Models", $Manifest.models))) {
        $lines.Add("## " + $section[0]); $lines.Add("")
        foreach ($item in $section[1]) {
            $display = $item.id
            $authors = ""
            if ($offline -lt 3) {
                try {
                    $info = Get-Json "$Api/info/$($item.id)" 1
                    $names = @()
                    $a = Get-Prop $info "authors"
                    if ($null -ne $a) { $names = @($a.PSObject.Properties | ForEach-Object { $_.Name } | Sort-Object) }
                    if ($names.Count -gt 0) { $authors = " by " + ($names -join ", ") }
                    $n = Get-Prop $info "name"
                    if ($n) { $display = $n }
                    $offline = 0
                } catch { $offline++ }
            }
            $note = Get-Prop $item "role"
            if (-not $note) { $note = Get-Prop $item "usage" }
            $lines.Add(("- [{0}](https://polyhaven.com/a/{1}){2} (CC0): {3}" -f $display, $item.id, $authors, $note))
        }
        $lines.Add("")
    }
    if (-not (Test-Path -LiteralPath $Out)) { New-Item -ItemType Directory -Force -Path $Out | Out-Null }
    Set-Content -LiteralPath (Join-Path $Out "CREDITS.md") -Value $lines -Encoding UTF8
}

$Manifest = Get-Content -LiteralPath $ManifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
if (-not $Resolution) { $Resolution = Get-Prop $Manifest "resolution" }
if (-not $Resolution) { $Resolution = "2k" }
$OnlySet = @($Only | ForEach-Object { $_ -split ',' } | Where-Object { $_ })

if (-not $ModelsOnly) {
    foreach ($t in $Manifest.textures) {
        if ($OnlySet.Count -eq 0 -or $OnlySet -contains $t.id) { Get-Texture $t $Resolution }
    }
}
if (-not $TexturesOnly) {
    foreach ($m in $Manifest.models) {
        if ($OnlySet.Count -eq 0 -or $OnlySet -contains $m.id) { Get-Model $m $Resolution }
    }
}
try { Write-Credits $Manifest } catch { Write-Warning "credits: $($_.Exception.Message)" }

Write-Host ("Poly Haven: {0} downloaded ({1:N0} MB), {2} up to date, {3} failed" -f $Stats.Downloaded, ($Stats.Bytes / 1MB), $Stats.Skipped, $Stats.Failed)
foreach ($f in ($Failures | Select-Object -First 30)) { Write-Host "  failed: $f" }
if ($Stats.Failed -gt 0) { exit 1 }
exit 0
