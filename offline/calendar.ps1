$ErrorActionPreference='Stop'
. "$PSScriptRoot\env.ps1"
Set-Location $root
cl.exe /nologo /c /std:c++latest /O2 /MT /EHsc /utf-8 /bigobj /guard:cf /permissive- /Zc:__cplusplus /Zc:preprocessor /DNOMINMAX /DUNICODE /D_UNICODE /DWH_MOD '/DWH_MOD_ID=L"china-holidays-offline"' '/DWH_MOD_VERSION=L"1.1.2"' /DWH_WINDHAWK_VERSION=0x02000000 /Iheaders /FIwindhawk_api.h /Focalendar.obj build\mods\china-holidays-offline.wh.cpp
if($LASTEXITCODE){exit 1}
link.exe /nologo /dll /guard:cf /cetcompat /opt:ref /opt:icf /def:calendar.def /out:china-holidays-offline.dll calendar.obj obj-x64\windhawk.lib user32.lib gdi32.lib comctl32.lib ole32.lib oleaut32.lib runtimeobject.lib windowsapp.lib advapi32.lib shell32.lib
exit $LASTEXITCODE
