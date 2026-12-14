$ErrorActionPreference='Stop'
. "$PSScriptRoot\env.ps1"
Set-Location "$root\build\src\windhawk\app"
$out="$root\obj-app"
New-Item -ItemType Directory -Path $out -Force | Out-Null
$env:INCLUDE="$PWD\libraries;$PWD\..\shared;$PWD\..\shared\libraries;$PWD;$env:WINDHAWK_OFFLINE_KIT\tools\wtl.10.1.0\lib\native\include;$env:INCLUDE"
$cpp=([xml](Get-Content app.vcxproj -Raw)).Project.ItemGroup.ClCompile | ForEach-Object {$_.Include} | Where-Object {$_ -and $_ -ne 'stdafx.cpp'}
$flags=@('/nologo','/c','/O2','/MT','/EHsc','/std:c++latest','/guard:cf','/sdl','/D_WINDOWS','/DSTRICT','/DNDEBUG','/DUNICODE','/D_UNICODE','/utf-8',"/Fo$out\", "/Fp$out\app.pch")
rc.exe /nologo /l 409 /n /d NDEBUG /fo "$out\app.res" rsrc.rc
if($LASTEXITCODE){exit 1}
cl.exe @flags /Ycstdafx.h stdafx.cpp
if($LASTEXITCODE){exit 2}
cl.exe @flags /Yustdafx.h /MP5 @cpp
if($LASTEXITCODE){exit 3}
$objects=(@('stdafx.cpp')+$cpp) | ForEach-Object {"$out\$([IO.Path]::GetFileNameWithoutExtension($_)).obj"}
link.exe /nologo /guard:cf /cetcompat /opt:ref /opt:icf /subsystem:windows /manifest:embed /manifestinput:rsrc\compatibility.manifest "/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'" "/out:$root\windhawk.exe" @objects "$out\app.res" dwmapi.lib userenv.lib wevtapi.lib wtsapi32.lib kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib odbc32.lib odbccp32.lib
exit $LASTEXITCODE
