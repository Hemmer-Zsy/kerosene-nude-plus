param(
    [Parameter(Mandatory=$true)][string]$Sdk,
    [Parameter(Mandatory=$true)][string]$Bin,
    [string]$Project = "$PSScriptRoot/..",
    [ValidateSet('all','collection','restore','menu')][string]$Suite = 'all'
)
$ErrorActionPreference = 'Stop'
$Sdk = (Resolve-Path -LiteralPath $Sdk).Path
$Bin = (Resolve-Path -LiteralPath $Bin).Path
$Project = (Resolve-Path -LiteralPath $Project).Path
$src = "$Project/src"
$vc = (Get-ChildItem -LiteralPath "$Sdk/VC/Tools/MSVC" -Directory | Sort-Object Name | Select-Object -Last 1).FullName
$ver = (Get-ChildItem -LiteralPath "$Sdk/Windows Kits/10/Include" -Directory | Sort-Object Name | Select-Object -Last 1).Name
$kits = "$Sdk/Windows Kits/10/Lib/$ver"
if (!$vc -or !$ver) { throw 'The SDK must contain MSVC and Windows 10 SDK headers and libraries.' }

# Read current code on every run. Missing anchors fail the build instead of
# silently testing a saved copy. All slices live only in the temporary directory.
function Get-Slice([string]$Text, [string]$From, [string]$Until) {
    $a = $Text.IndexOf($From,[StringComparison]::Ordinal)
    if ($a -lt 0) { throw "Missing source anchor: $From" }
    $b = $Text.IndexOf($Until,$a+$From.Length,[StringComparison]::Ordinal)
    if ($b -lt 0) { throw "Missing end anchor: $Until" }
    $Text.Substring($a,$b-$a)
}
function Get-FunctionBody([string]$Text, [string]$From) {
    $a = $Text.IndexOf($From,[StringComparison]::Ordinal)
    if ($a -lt 0) { throw "Missing function: $From" }
    $b = $Text.IndexOf('{',$a)
    $depth = 0
    for ($i=$b; $i -ge 0 -and $i -lt $Text.Length; $i++) {
        if ($Text[$i] -eq '{') { $depth++ }
        if ($Text[$i] -eq '}') {
            $depth--
            if ($depth -eq 0) { return $Text.Substring($a,$i+1-$a) }
        }
    }
    throw "Unbalanced braces in $From"
}
function Write-Include([string]$Name, [string[]]$Lines) {
    [IO.File]::WriteAllLines("$out/$Name",$Lines,[Text.UTF8Encoding]::new($false))
}
function New-CollectionIncludes {
    $h = [IO.File]::ReadAllText("$src/kerosene.h")
    $m = [IO.File]::ReadAllText("$src/metaped.cpp")
    Write-Include 'types.inc' @(
        ((Get-Slice $m 'constexpr uint32_t kMaxComponents = ' ';')+';')
        ((Get-Slice $h 'struct PieceKey {' '};')+'};')
        ((Get-Slice $h 'struct Worn {' '};')+'};')
        (Get-FunctionBody $m 'bool detailCategory(uint32_t c) {')
    )
    Write-Include 'edit.inc' (Get-Slice $m 'using AddBatchFn=' 'void discardCollection(')
    Write-Include 'batch.inc' (Get-Slice $m 'int detailBatch(const Ped& p,' 'bool detailKey(')
}
function New-RestoreIncludes {
    $n = [IO.File]::ReadAllText("$src/nudeplus.cpp")
    $m = [IO.File]::ReadAllText("$src/metaped.cpp")
    Write-Include 'actual.inc' @(
        'namespace metaped {'
        ((Get-Slice $m 'struct Named {' '};')+'};')
        ((Get-Slice $m 'const Named kCovering[] = {' '};')+'};')
        ((Get-Slice $m 'const Named kOrnaments[] = {' '};')+'};')
        ((Get-Slice $m 'const Named kAccessories[] = {' '};')+'};')
        ((Get-Slice $m 'constexpr uint32_t kBodyUppers = ' ';')+';')
        Get-FunctionBody $m 'const Named* find(const Named* b,'
        Get-FunctionBody $m 'bool covering(uint32_t h)'
        Get-FunctionBody $m 'bool accessory(uint32_t h)'
        Get-FunctionBody $m 'bool has(const std::vector<uint32_t>& v, uint32_t h)'
        Get-FunctionBody $m 'bool detailCategory(uint32_t c)'
        Get-Slice $m 'bool preserveOrnament(uint32_t c) {' 'bool listable('
        Get-Slice $m 'bool hasBody(const std::vector<uint32_t>& categories)' 'bool removeBulk('
        Get-FunctionBody $m 'bool removeBulk(const Ped& p,'
        '}'
        'namespace nudeplus {'
        ((Get-Slice $n 'constexpr double kConfirmSeconds = ' ';')+';')
        Get-FunctionBody $n 'uint32_t wornVariant(const metaped::Worn& w)'
        Get-FunctionBody $n 'bool isDetailCategory(uint32_t cat)'
        Get-FunctionBody $n 'bool containsU32('
        Get-Slice $n 'struct SavedPiece {' 'int g_pending ='
        Get-FunctionBody $n 'PedState* stateOf(const Ped& p)'
        Get-FunctionBody $n 'uint64_t fingerprint(const Ped& p,'
        Get-FunctionBody $n 'bool matches(const metaped::Worn& w,'
        Get-FunctionBody $n 'bool canDressBack(const Ped& p)'
        Get-FunctionBody $n 'uint64_t identityOf(const Ped& p)'
        Get-Slice $n 'bool sameLook(const std::vector<metaped::Worn>& a,' 'bool removeAdded('
        Get-Slice $n 'struct Profile {' 'std::wstring profilePath('
        Get-FunctionBody $n 'std::string prefix(uint64_t id)'
        Get-FunctionBody $n 'Profile profile(uint64_t id)'
        Get-Slice $n 'int profileTier(const Ped& p)' 'void rememberProfile('
        'bool settlePending(const Ped&, PedState&);'
        'Result finish(bool,Result,const std::string&);'
        Get-FunctionBody $n 'Result dressBackNow(const Ped& p,'
        Get-FunctionBody $n 'Result restoreAllNow(const Ped& p,'
        '}'
    )
}
function New-MenuIncludes {
    $l = [IO.File]::ReadAllText("$src/np_locale.cpp")
    Write-Include 'locale-offline.inc' @(
        Get-Slice $l '#include "bridge.h"' 'const char* initialName()'
        Get-FunctionBody $l 'bool sync()'
        'bool title(){mockTitle=bank[0][lang];return true;}'
        Get-FunctionBody $l 'std::string message(const char* source)'
        '}'
    )
}

$suites = if ($Suite -eq 'all') { 'collection','restore','menu' } else { $Suite }
$out = Join-Path $PSScriptRoot ('.build-' + [guid]::NewGuid().ToString('N'))
$oldTemp = $env:TEMP
$oldTmp = $env:TMP
New-Item -ItemType Directory -Path $out | Out-Null
Push-Location -LiteralPath $out
try {
    $env:TEMP = $out
    $env:TMP = $out
    $opts = @('/nologo','/std:c++17','/O1','/EHsc','/MT','/utf-8','/W3','/WX','/Gy','/Gw',
              '/D_CRT_SECURE_NO_WARNINGS',"/winsysroot$Sdk","/I$out","/I$Project/sdk/vicehook/inc",
              "/I$Project/include","/I$src")
    foreach ($name in $suites) {
        Write-Output "== $name =="
        switch ($name) {
            'collection' { New-CollectionIncludes }
            'restore' { New-RestoreIncludes }
            'menu' { New-MenuIncludes }
        }
        & "$Bin/clang-cl.exe" @opts "/Fo$name.obj" /c "$PSScriptRoot/$name.cpp"
        if ($LASTEXITCODE) { throw "$name compile failed" }
        & "$Bin/lld-link.exe" /nologo /machine:x64 /subsystem:console /opt:ref,icf "/libpath:$vc/lib/x64" "/libpath:$kits/ucrt/x64" "/libpath:$kits/um/x64" "/out:$name.exe" "$name.obj"
        if ($LASTEXITCODE) { throw "$name link failed" }
        & "$out/$name.exe"
        if ($LASTEXITCODE) { throw "$name test failed ($LASTEXITCODE)" }
    }
    Write-Output 'All requested suites passed.'
} finally {
    $env:TEMP = $oldTemp
    $env:TMP = $oldTmp
    Pop-Location
    if ((Split-Path -Parent $out) -eq $PSScriptRoot -and (Split-Path -Leaf $out) -match '^\.build-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $out -Recurse -Force
    }
}
