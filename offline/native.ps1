$ErrorActionPreference='Stop'
. "$PSScriptRoot\env.ps1"
Set-Location "$root\build\src\windhawk\app"
$out="$root\obj-app"
New-Item -ItemType Directory -Path $out -Force | Out-Null
$env:INCLUDE="$PWD\libraries;$PWD\..\shared;$PWD\..\shared\libraries;$PWD;$env:WINDHAWK_OFFLINE_KIT\tools\wtl.10.1.0\lib\native\include;$env:INCLUDE"
$cpp=@('engine_control.cpp','storage_manager.cpp','..\shared\portable_settings.cpp',
       "$root\calendar-tray.cpp","$root\calendar-test.cpp")
$flags=@('/nologo','/c','/O2','/MT','/EHsc','/std:c++latest','/guard:cf','/sdl','/D_WINDOWS','/DSTRICT','/DNDEBUG','/DUNICODE','/D_UNICODE','/utf-8',"/Fo$out\", "/Fp$out\app.pch")
Set-Content "$out\tray.rc" '1 ICON "rsrc/app.ico"' -Encoding ascii
rc.exe /nologo /fo "$out\app.res" "$out\tray.rc"
if($LASTEXITCODE){exit 1}
cl.exe @flags /Ycstdafx.h stdafx.cpp
if($LASTEXITCODE){exit 2}
cl.exe @flags /Yustdafx.h /MP4 @cpp
if($LASTEXITCODE){exit 3}
$common=@('/nologo','/guard:cf','/cetcompat','/opt:ref','/opt:icf','/manifest:embed',
          '/manifestinput:rsrc\compatibility.manifest',"$out\stdafx.obj","$out\storage_manager.obj",
          "$out\portable_settings.obj",'kernel32.lib','user32.lib','advapi32.lib','shell32.lib','ole32.lib')
link.exe @common /subsystem:windows "/out:$root\ChinaCalendar.exe" "$out\engine_control.obj" "$out\calendar-tray.obj" "$out\app.res"
if($LASTEXITCODE){exit 4}
# The console test supplies a fake EngineControl and is never distributed.
link.exe @common /subsystem:console "/out:$root\calendar-test.exe" "$out\calendar-test.obj"
exit $LASTEXITCODE
