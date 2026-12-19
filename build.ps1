param(
 [Parameter(Mandatory=$true)][string]$Sdk,
 [Parameter(Mandatory=$true)][string]$Bin,
 [string]$ViceSdk="$PSScriptRoot/sdk/vicehook",
 [string]$ImportLib,
 [switch]$Quick
)
$ErrorActionPreference='Stop'
$dest='release'
$Sdk=(Resolve-Path -LiteralPath $Sdk).Path
$Bin=(Resolve-Path -LiteralPath $Bin).Path
$ViceSdk=(Resolve-Path -LiteralPath $ViceSdk).Path
if($ImportLib){$ImportLib=(Resolve-Path -LiteralPath $ImportLib).Path}
$here=$PSScriptRoot
$obj=Join-Path $here "obj\$dest"
New-Item -Path $obj -ItemType Directory -Force | Out-Null
$env:TEMP=$obj; $env:TMP=$obj
$vc=(Get-ChildItem "$Sdk\VC\Tools\MSVC" -Directory | Sort-Object Name | Select-Object -Last 1).FullName
$ver=(Get-ChildItem "$Sdk\Windows Kits\10\Include" -Directory | Sort-Object Name | Select-Object -Last 1).Name
$kits="$Sdk\Windows Kits\10\Lib\$ver"
if(!$ImportLib){
 $ImportLib="$obj\ViceHook.lib"
 & "$Bin\lld-link.exe" /lib /machine:x64 "/def:$ViceSdk\ViceHook.def" "/out:$ImportLib"
 if($LASTEXITCODE){throw 'ViceHook import library'}
}
$out="$here\$dest\KeroseneNudePlus.asi"
New-Item -ItemType Directory -Force "$here\$dest" | Out-Null
$opts=@('/nologo','/std:c++17','/O2','/Os','/Gy','/Gw','/EHsc','/MT','/Brepro','/utf-8','/W3','/D_CRT_SECURE_NO_WARNINGS',"/winsysroot$Sdk","/I$ViceSdk\inc","/I$here\include","/I$here\src")
$objs=@()
$latest=(Get-ChildItem "$here\src","$here\include" -File | Where-Object { $_.Extension -ne '.cpp' } | Sort-Object LastWriteTime | Select-Object -Last 1).LastWriteTime
# A relative source name keeps MS ABI anonymous-namespace type names stable
# when the source archive is unpacked into a different directory.
Push-Location -LiteralPath $here
try {
foreach($f in (Get-ChildItem -LiteralPath "$here\src" -Filter '*.cpp' | Sort-Object Name)){
 $o="$obj\$($f.BaseName).obj"
 $objs+=$o
 if($Quick -and $f.BaseName -ne 'addon' -and (Test-Path $o) -and (Get-Item $o).LastWriteTime -gt $f.LastWriteTime -and (Get-Item $o).LastWriteTime -gt $latest){continue}
 & "$Bin\clang-cl.exe" @opts "/Fo$o" /c "src/$($f.Name)"
 if($LASTEXITCODE){throw "Compile error $f"}
 Write-Output "built $($f.Name)"
}
} finally { Pop-Location }
& "$Bin\lld-link.exe" /nologo /dll /machine:x64 /Brepro /opt:ref,icf "/libpath:$vc\lib\x64" "/libpath:$kits\ucrt\x64" "/libpath:$kits\um\x64" "/out:$out" @objs "$ImportLib" user32.lib gdi32.lib bcrypt.lib crypt32.lib
if($LASTEXITCODE){throw 'Link failed'}
Get-FileHash -LiteralPath $out | Format-List
