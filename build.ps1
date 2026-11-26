[CmdletBinding()]
param(
    [string]$HellForgePath = 'E:\Hellforge\HellForge',
    [string]$ZigPath,
    [string]$SevenZipPath = (Join-Path $env:ProgramFiles '7-Zip\7z.exe'),
    [switch]$VerifyOnly
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$releaseVersion = '1.0.0'

function Read-Manifest([string]$Path) {
    $manifest = Get-Content -LiteralPath $Path -Raw -Encoding utf8 | ConvertFrom-Json
    if ($manifest.format -ne 1 -or $manifest.id -cne 'hhz8135.siege-of-super-terra' -or
        $manifest.version -cne $releaseVersion -or $manifest.author -cne 'hhz8135' -or
        [string]::IsNullOrWhiteSpace($manifest.name) -or [string]::IsNullOrWhiteSpace($manifest.description) -or
        $manifest.gameplay -isnot [bool] -or !$manifest.gameplay -or $manifest.coop -cne 'shared' -or
        $manifest.code.dll -cne 'siege_of_super_terra.dll' -or $manifest.code.sdk -ne 20 -or
        $manifest.code.prebuilt -isnot [bool] -or !$manifest.code.prebuilt -or
        $manifest.code.game -isnot [string] -or $manifest.code.game -cne '25480438') {
        throw "Invalid HellForge manifest $Path"
    }
    return $manifest
}

function Resolve-PeRva([byte[]]$Image, [int]$Sections, [int]$SectionCount, [uint32]$Rva, [long]$Bytes) {
    for ($i = 0; $i -lt $SectionCount; ++$i) {
        $section = $Sections + 40 * $i
        $virtual = [BitConverter]::ToUInt32($Image, $section + 12)
        $size = [BitConverter]::ToUInt32($Image, $section + 16)
        $raw = [BitConverter]::ToUInt32($Image, $section + 20)
        $delta = [long]$Rva - $virtual
        if ($delta -ge 0 -and $delta + $Bytes -le $size -and $raw + $delta + $Bytes -le $Image.Length) {
            return [int]($raw + $delta)
        }
    }
    throw ('PE RVA 0x{0:x} is outside the file-backed sections' -f $Rva)
}

function Test-PeExport([string]$Path, [string]$Name) {
    $image = [IO.File]::ReadAllBytes($Path)
    if ($image.Length -lt 64 -or $image[0] -ne 0x4d -or $image[1] -ne 0x5a) {
        throw "Missing DOS header in $Path"
    }
    $pe = [BitConverter]::ToInt32($image, 60)
    if ($pe -lt 64 -or $pe -gt $image.Length - 24 -or
        [BitConverter]::ToUInt32($image, $pe) -ne 0x4550) {
        throw "Invalid PE signature in $Path"
    }
    $optional = $pe + 24
    $optionalSize = [BitConverter]::ToUInt16($image, $pe + 20)
    $sections = $optional + $optionalSize
    $sectionCount = [BitConverter]::ToUInt16($image, $pe + 6)
    if ($optionalSize -lt 120 -or $sectionCount -eq 0 -or $sections + 40 * $sectionCount -gt $image.Length -or
        [BitConverter]::ToUInt16($image, $pe + 4) -ne 0x8664 -or
        [BitConverter]::ToUInt16($image, $optional) -ne 0x20b -or
        !([BitConverter]::ToUInt16($image, $pe + 22) -band 0x2000) -or
        [BitConverter]::ToUInt32($image, $optional + 108) -lt 1) {
        throw "Expected an x64 PE32+ DLL in $Path"
    }
    $exportRva = [BitConverter]::ToUInt32($image, $optional + 112)
    $exportSize = [BitConverter]::ToUInt32($image, $optional + 116)
    if ($exportRva -eq 0 -or $exportSize -lt 40) { throw "Missing export directory in $Path" }
    $export = Resolve-PeRva $image $sections $sectionCount $exportRva $exportSize
    $functionCount = [BitConverter]::ToUInt32($image, $export + 20)
    $nameCount = [BitConverter]::ToUInt32($image, $export + 24)
    $functionsRva = [BitConverter]::ToUInt32($image, $export + 28)
    $namesRva = [BitConverter]::ToUInt32($image, $export + 32)
    $ordinalsRva = [BitConverter]::ToUInt32($image, $export + 36)
    $functions = Resolve-PeRva $image $sections $sectionCount $functionsRva (4L * $functionCount)
    $names = Resolve-PeRva $image $sections $sectionCount $namesRva (4L * $nameCount)
    $ordinals = Resolve-PeRva $image $sections $sectionCount $ordinalsRva (2L * $nameCount)
    for ($i = 0; $i -lt $nameCount; ++$i) {
        $nameRva = [BitConverter]::ToUInt32($image, $names + 4 * $i)
        $offset = Resolve-PeRva $image $sections $sectionCount $nameRva 1
        if ($offset + $Name.Length -ge $image.Length -or $image[$offset + $Name.Length] -ne 0 -or
            [Text.Encoding]::ASCII.GetString($image, $offset, $Name.Length) -cne $Name) { continue }
        $ordinal = [BitConverter]::ToUInt16($image, $ordinals + 2 * $i)
        if ($ordinal -ge $functionCount) { break }
        $target = [BitConverter]::ToUInt32($image, $functions + 4 * $ordinal)
        if (!$target -or ($target -ge $exportRva -and $target -lt [long]$exportRva + $exportSize)) { break }
        $null = Resolve-PeRva $image $sections $sectionCount $target 1
        return
    }
    throw "Missing native $Name export in $Path"
}

# Single-resource Stingray archive, matching the HD2Runtime SDK's Lua archive writer.
function Write-MenuAddon([string]$Source, [string]$Data) {
    $body = [IO.File]::ReadAllBytes($Source)
    $size = 192 + [int](16 * [Math]::Ceiling(($body.Length + 8) / 16.0))
    $archive = [byte[]]::new($size)
    $stream = [IO.MemoryStream]::new($archive)
    $writer = [IO.BinaryWriter]::new($stream)
    try {
        $writer.Write([uint32]4026531857) # 0xF0000011
        $writer.Write([uint32]1) # Type count
        $writer.Write([uint32]1) # Resource count
        $stream.Position = 32
        $writer.Write([uint64]$size)
        $stream.Position = 80
        $writer.Write($luaType)
        $writer.Write([uint32]1)
        $stream.Position = 96
        $writer.Write([uint32]16)
        $writer.Write([uint32]16)
        $writer.Write($addonHash)
        $writer.Write($luaType)
        $writer.Write([uint64]192)
        $stream.Position = 160
        $writer.Write([uint32]($body.Length + 8))
        $stream.Position = 172
        $writer.Write([uint32]16)
        $writer.Write([uint32]16)
        $stream.Position = 192
        $writer.Write([uint32]$body.Length)
        $writer.Write([uint32]2) # Lua resource format
        $writer.Write($body)
    } finally { $writer.Dispose() }
    [IO.File]::WriteAllBytes((Join-Path $Data $patchName), $archive)
    foreach ($suffix in '.stream', '.gpu_resources') {
        [IO.File]::WriteAllBytes((Join-Path $Data ($patchName + $suffix)), [byte[]]::new(0))
    }
}

function Expand-MenuAddon([string]$Root, [string]$Destination) {
    $archive = [IO.File]::ReadAllBytes((Join-Path $Root ('data\' + $patchName)))
    if ($archive.Length -lt 200 -or [BitConverter]::ToUInt32($archive, 0) -ne 4026531857 -or
        [BitConverter]::ToUInt32($archive, 4) -ne 1 -or [BitConverter]::ToUInt32($archive, 8) -ne 1 -or
        [BitConverter]::ToUInt64($archive, 32) -ne $archive.Length -or
        [BitConverter]::ToUInt64($archive, 80) -ne $luaType -or
        [BitConverter]::ToUInt64($archive, 104) -ne $addonHash -or
        [BitConverter]::ToUInt64($archive, 112) -ne $luaType -or
        [BitConverter]::ToUInt64($archive, 120) -ne 192 -or
        [BitConverter]::ToUInt32($archive, 196) -ne 2) {
        throw 'Invalid bundled Lua archive header'
    }
    $size = [BitConverter]::ToUInt32($archive, 192)
    if ($size -eq 0 -or $size -gt $archive.Length - 200 -or
        [BitConverter]::ToUInt32($archive, 160) -ne 8L + $size) { throw 'Invalid Lua resource size' }
    [IO.File]::WriteAllBytes($Destination, $archive[200..(199 + $size)])
    if ((Get-Content -LiteralPath $Destination -Encoding utf8 -TotalCount 1) -cne $addonHeader -or
        (Get-FileHash -LiteralPath $Destination).Hash -cne
        (Get-FileHash -LiteralPath (Join-Path $Root 'src\siege_options.lua')).Hash) {
        throw 'Bundled Lua resource disagrees with the discovery header or source'
    }
}

function Invoke-Zig([string[]]$Arguments) {
    & $zig cc -std=c11 -target x86_64-windows-gnu -O2 -Wall -Wextra -Werror -I $sdk @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Zig C11 compilation exited with code $LASTEXITCODE" }
}

function Invoke-Regression([string]$Root, [string]$Temp, [string]$Addon) {
    $null = [IO.Directory]::CreateDirectory($Temp)
    $exe = Join-Path $Temp 'regression.exe'
    $oldLocalAppData = $env:LOCALAPPDATA
    $oldProcessDirectory = [Environment]::CurrentDirectory
    try {
        $env:LOCALAPPDATA = $Temp
        Push-Location -LiteralPath $Temp
        try {
            Invoke-Zig @((Join-Path $Root 'tests\regression.c'), '-o', $exe)
            & $exe --isolated-localappdata (Join-Path $Root $manifest.code.dll) $lua $Addon (Join-Path $Root 'tests\lua_menu.lua')
            if ($LASTEXITCODE -ne 0) { throw "Offline regression exited with code $LASTEXITCODE" }
        } finally { Pop-Location }
    } finally {
        [Environment]::CurrentDirectory = $oldProcessDirectory
        $env:LOCALAPPDATA = $oldLocalAppData
    }
}

function Test-IsolatedModsStage([string]$Zip, [string]$Root, [string]$Dll, [string]$Hash) {
    $install = Join-Path $Root 'install'
    $plan = Join-Path $Root 'loader-plan.txt'
    $session = Join-Path $Root 'session-mods.json'
    $null = [IO.Directory]::CreateDirectory($Root)
    $null = & $cli create-install --root $install
    if ($LASTEXITCODE -ne 0) { throw "Isolated create-install exited with code $LASTEXITCODE" }
    $null = & $cli mod-add --install $install --file $Zip
    if ($LASTEXITCODE -ne 0) { throw "Isolated mod-add exited with code $LASTEXITCODE" }
    $stageJson = & $cli mods-stage --install $install --plan $plan --logs (Join-Path $Root 'logs') --session-mods $session
    if ($LASTEXITCODE -ne 0) { throw "Isolated mods-stage exited with code $LASTEXITCODE" }
    $result = $stageJson | Out-String | ConvertFrom-Json
    $mod = @($result.mods)
    $sessionMods = @((Get-Content -LiteralPath $session -Raw -Encoding utf8 | ConvertFrom-Json).mods)
    $patches = @($patchName, "$patchName.gpu_resources", "$patchName.stream")
    if ($result.codeMods -ne 1 -or !$result.loaderRequired -or $mod.Count -ne 1 -or
        $mod[0].id -cne $manifest.id -or $mod[0].version -cne $releaseVersion -or
        $mod[0].code -cne $manifest.code.dll -or $mod[0].dataFiles -ne $patches.Count -or
        $sessionMods.Count -ne 1 -or $sessionMods[0].hash -cne $Hash -or
        @(Compare-Object $patches @($result.staged)).Count -ne 0) {
        throw 'Isolated mods-stage content does not match the final ZIP'
    }
    $entry = @(Select-String -LiteralPath $plan -SimpleMatch -Pattern "mod`t$($manifest.id)`t")
    if ($entry.Count -ne 1) { throw 'Isolated loader plan is missing the code mod' }
    $fields = $entry[0].Line -split "`t"
    if ($fields.Length -ne 4 -or $fields[2] -cne $sessionMods[0].folder -or
        (Get-FileHash -LiteralPath $fields[3]).Hash -cne (Get-FileHash -LiteralPath $Dll).Hash) {
        throw 'Isolated loader plan DLL does not match the final ZIP'
    }
    foreach ($patch in $patches) {
        $installed = Join-Path $install "game\data\$patch"
        $packed = Join-Path (Split-Path -Parent $Dll) "data\$patch"
        if ((Get-FileHash -LiteralPath $installed).Hash -cne (Get-FileHash -LiteralPath $packed).Hash) {
            throw "Isolated mods-stage changed $patch"
        }
    }
    Write-Host 'Verified isolated mods-stage: one code mod, loader plan, and three Lua patch files'
    foreach ($problem in $result.problems) { Write-Host "Isolated staging note: $problem" }
}

$manifestPath = Join-Path $PSScriptRoot 'hellforge-mod.json'
$manifest = Read-Manifest $manifestPath
$sdk = Join-Path $HellForgePath 'app\sdk'
$zig = if ($ZigPath) { $ZigPath } else { Join-Path $HellForgePath 'tools\zig\zig.exe' }
$cli = Join-Path $HellForgePath 'app\cli\HellForge.Cli.exe'
$lua = Join-Path $HellForgePath 'game\bin\lua51.dll'
$patchName = '9ba626afa44a3aa3.patch_0'
$addonHeader = '-- HD2-Addon: mods/hhz8135/siege_of_super_terra_options'
$addonHash = [Convert]::ToUInt64('91d464b0346fc6fd', 16) # Resource hash of the discovery name above
$luaType = [Convert]::ToUInt64('a14e8dfa2cd117e2', 16)
$tar = (Get-Command tar.exe -CommandType Application | Select-Object -First 1).Source
foreach ($file in @($zig, $cli, $lua, $SevenZipPath, (Join-Path $sdk 'hellforge_mod.h'))) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing $file" }
}
$zig = (Resolve-Path -LiteralPath $zig).ProviderPath
$sdk = (Resolve-Path -LiteralPath $sdk).ProviderPath
$lua = (Resolve-Path -LiteralPath $lua).ProviderPath

Add-Type -AssemblyName System.IO.Compression.FileSystem
$output = [IO.Directory]::CreateDirectory((Join-Path $PSScriptRoot 'build')).FullName
if ((Get-Item -LiteralPath $output -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
    throw "Expected a regular build directory at $output"
}
$modFolder = 'Siege-of-Super-Terra'
$zipName = "$modFolder-$($manifest.version)-HellForge.zip"
$zip = Join-Path $output $zipName
$work = Join-Path $output ('.stage-' + [Guid]::NewGuid().ToString('N'))
$oldGlobalCache = $env:ZIG_GLOBAL_CACHE_DIR
$oldLocalCache = $env:ZIG_LOCAL_CACHE_DIR
$oldTemp = $env:TEMP
$oldTmp = $env:TMP
$oldLocalAppData = $env:LOCALAPPDATA
try {
    $null = [IO.Directory]::CreateDirectory($work)
    $env:TEMP = [IO.Directory]::CreateDirectory((Join-Path $work 'temp')).FullName
    $env:TMP = $env:TEMP
    $env:LOCALAPPDATA = [IO.Directory]::CreateDirectory((Join-Path $work 'local-appdata')).FullName
    $env:ZIG_GLOBAL_CACHE_DIR = Join-Path $work 'zig-global'
    $env:ZIG_LOCAL_CACHE_DIR = Join-Path $work 'zig-local'
    if (!$VerifyOnly) {
        $stage = [IO.Directory]::CreateDirectory((Join-Path $work $modFolder)).FullName
        $sources = [IO.Directory]::CreateDirectory((Join-Path $stage 'src')).FullName
        $tests = [IO.Directory]::CreateDirectory((Join-Path $stage 'tests')).FullName
        $data = [IO.Directory]::CreateDirectory((Join-Path $stage 'data')).FullName
        Copy-Item -LiteralPath $manifestPath, (Join-Path $PSScriptRoot 'README.md'), (Join-Path $PSScriptRoot 'LICENSE') -Destination $stage
        Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'src') -File |
            Where-Object { $_.Extension -in '.c', '.h', '.lua' } | Copy-Item -Destination $sources
        Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'tests') -File |
            Where-Object { $_.Extension -in '.c', '.h', '.lua' } | Copy-Item -Destination $tests
        $menuSource = Join-Path $sources 'siege_options.lua'
        Write-MenuAddon $menuSource $data

        $compiledDll = Join-Path $work $manifest.code.dll
        Invoke-Zig @('-shared', '-s', (Join-Path $sources 'siege_of_super_terra.c'), '-o', $compiledDll)
        Copy-Item -LiteralPath $compiledDll -Destination $stage
        Write-Host 'Running offline regression before packaging'
        Invoke-Regression $stage (Join-Path $work 'test-before-zip') $menuSource

        $candidate = Join-Path $work $zipName
        [IO.Compression.ZipFile]::CreateFromDirectory($stage, $candidate, 'Optimal', $true)
        Move-Item -LiteralPath $candidate -Destination $zip -Force
    }

    & $SevenZipPath t $zip
    if ($LASTEXITCODE -ne 0) { throw "7-Zip CRC test exited with code $LASTEXITCODE" }
    $extracted = [IO.Directory]::CreateDirectory((Join-Path $work 'verify')).FullName
    & $tar -xf $zip -C $extracted
    if ($LASTEXITCODE -ne 0) { throw "ZIP extraction and CRC check exited with code $LASTEXITCODE" }
    $reopened = Join-Path $extracted $modFolder
    $packedManifest = Read-Manifest (Join-Path $reopened 'hellforge-mod.json')
    if ($packedManifest.version -cne $manifest.version) { throw 'ZIP manifest version mismatch' }
    $dll = Join-Path $reopened $packedManifest.code.dll
    Test-PeExport $dll 'hellforge_mod_init'
    Test-PeExport $dll 'siege_of_super_terra_menu_v1'
    $packedAddon = Join-Path $work 'packed-siege-options.lua'
    Expand-MenuAddon $reopened $packedAddon
    Write-Host 'Verified ZIP manifest, CRC, x64 PE32+ exports, and Bingus Lua resource'
    if (!$VerifyOnly) {
        foreach ($file in (Get-ChildItem -LiteralPath $stage -File -Recurse)) {
            $packedFile = Join-Path $reopened $file.FullName.Substring($stage.Length + 1)
            if ((Get-FileHash -LiteralPath $file.FullName).Hash -cne (Get-FileHash -LiteralPath $packedFile).Hash) {
                throw "ZIP member content mismatch for $($file.Name)"
            }
        }
    }
    Invoke-Zig @('-c', (Join-Path $reopened 'src\siege_of_super_terra.c'),
        '-o', (Join-Path $work 'reopened.obj'))
    Write-Host 'Running offline regression from the final ZIP'
    Invoke-Regression $reopened (Join-Path $work 'test-from-zip') $packedAddon

    $hashJson = & $cli mod-hash --mod $zip
    if ($LASTEXITCODE -ne 0) { throw "HellForge mod-hash exited with code $LASTEXITCODE" }
    $modHash = $hashJson | Out-String | ConvertFrom-Json
    if ($modHash.id -cne $packedManifest.id -or $modHash.version -cne $packedManifest.version -or
        $modHash.class -cne 'code' -or $modHash.hash -notmatch '^[a-f0-9]{64}$') {
        throw 'HellForge mod-hash metadata does not match the verified manifest'
    }
    Test-IsolatedModsStage $zip (Join-Path $work 'isolated-stage') $dll $modHash.hash
    [pscustomobject]@{
        Zip = $zip
        Version = $packedManifest.version
        ZipSha256 = (Get-FileHash -LiteralPath $zip).Hash.ToLowerInvariant()
        DllSha256 = (Get-FileHash -LiteralPath $dll).Hash.ToLowerInvariant()
        HellForgeModHash = $modHash.hash
    }
} finally {
    $env:ZIG_GLOBAL_CACHE_DIR = $oldGlobalCache
    $env:ZIG_LOCAL_CACHE_DIR = $oldLocalCache
    $env:LOCALAPPDATA = $oldLocalAppData
    $env:TMP = $oldTmp
    $env:TEMP = $oldTemp
    if (Test-Path -LiteralPath $work -PathType Container) {
        $resolvedWork = (Resolve-Path -LiteralPath $work).ProviderPath
        $resolvedOutput = (Resolve-Path -LiteralPath $output).ProviderPath
        if ((Split-Path -Parent $resolvedWork) -ne $resolvedOutput -or
            (Split-Path -Leaf $resolvedWork) -notmatch '^\.stage-[a-f0-9]{32}$' -or
            ((Get-Item -LiteralPath $resolvedWork -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Refusing to remove unexpected staging path $resolvedWork"
        }
        Remove-Item -LiteralPath $resolvedWork -Recurse -Force
    }
}
