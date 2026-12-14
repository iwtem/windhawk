$ErrorActionPreference='Stop'
. "$PSScriptRoot\env.ps1"
Set-Location $root
$src=Get-Content build\mods\china-holidays-offline.wh.cpp -Raw -Encoding utf8
$spec=[regex]::Match($src,'(?s)struct ScheduleEntry \{.*?constexpr ScheduleEntry kSchedule\[\] = \{.*?\};')
if(!$spec.Success){throw 'Missing kSchedule'}
Set-Content schedule.inc $spec.Value -Encoding utf8
Set-Content window.rc '1 ICON "build/src/windhawk/app/rsrc/app.ico"' -Encoding ascii
rc.exe /nologo /fo window.res window.rc
if($LASTEXITCODE){exit 1}
cl.exe /nologo /O2 /MT /EHsc /guard:cf /std:c++latest /utf-8 /DUNICODE /D_UNICODE calendar-window.cpp window.res user32.lib gdi32.lib /link /out:windhawk-ui.exe /subsystem:windows /guard:cf /cetcompat /manifest:embed "/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'"
exit $LASTEXITCODE
