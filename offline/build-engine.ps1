param([string]$arch='x64')
$ErrorActionPreference='Stop'
. "$PSScriptRoot\env.ps1" $arch
Set-Location "$root\build\src\windhawk\engine"
$out="$root\obj-$arch"
New-Item -ItemType Directory -Path $out -Force | Out-Null
$env:INCLUDE="$PWD\libraries;$PWD\..\shared;$PWD\..\shared\libraries;$PWD;$env:INCLUDE"
$env:LIB="$PWD\libraries;$env:LIB"
$platform=if($arch -eq 'x64'){'x64'}else{'Win32'}
$dia=if($arch -eq 'x64'){'libraries\dia\lib\amd64\diaguids.lib'}else{'libraries\dia\lib\diaguids.lib'}
$flags=@('/nologo','/c','/O2','/MT','/guard:cf','/sdl','/DWIN32','/D_WINDOWS','/DZYDIS_STATIC_BUILD','/DNDEBUG','/DUNICODE','/D_UNICODE','/utf-8',"/Fo$out\")
$files=([xml](Get-Content engine.vcxproj -Raw)).Project.ItemGroup.ClCompile | Where-Object {$_.Include -and !($_.ExcludedFromBuild | Where-Object {$_.Condition -like "*Release|$platform'*" -and $_.'#text' -eq 'true'})} | ForEach-Object {$_.Include}
$cpp=$files | Where-Object {$_ -like '*.cpp' -and $_ -ne 'stdafx.cpp'}
$c=$files | Where-Object {$_ -like '*.c'}
rc.exe /nologo /l 409 /d NDEBUG /fo "$out\engine.res" rsrc.rc
if($LASTEXITCODE){exit 1}
foreach($group in ($c | Group-Object {Split-Path $_})){
  $sub="$out\$($group.Name)"
  New-Item -ItemType Directory -Path $sub -Force | Out-Null
  $cc=@($flags|Where-Object {$_ -notlike '/Fo*'})+@("/Fo$sub\",'/std:clatest','/D_CRT_SECURE_NO_WARNINGS','/MP4')+$group.Group
  cl.exe @cc
  if($LASTEXITCODE){exit 2}
}
cl.exe @flags /EHsc /std:c++latest "/Fp$out\engine.pch" /Ycstdafx.h stdafx.cpp
if($LASTEXITCODE){exit 3}
cl.exe @flags /EHsc /std:c++latest "/Fp$out\engine.pch" /Yustdafx.h /MP4 @cpp
if($LASTEXITCODE){exit 4}
$objects=$files | ForEach-Object {if($_ -like '*.c'){"$out\$([IO.Path]::ChangeExtension($_,'obj'))"}else{"$out\$([IO.Path]::GetFileNameWithoutExtension($_)).obj"}}
link.exe /nologo /dll /guard:cf /cetcompat /opt:ref /opt:icf /def:_exports.def "/out:$out\windhawk.dll" @objects "$out\engine.res" ntdll.lib $dia version.lib kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib odbc32.lib odbccp32.lib
exit $LASTEXITCODE
