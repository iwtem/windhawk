param([string]$name='package')
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$dest=Join-Path $root $name
foreach($dir in 'Engine\64','Engine\32','Data\Engine\Mods\64','Data\ModsSource','Docs'){
    New-Item -ItemType Directory -Path "$dest\$dir" -Force|Out-Null
}
Copy-Item "$root\windhawk.exe" $dest
@"
[Settings]
Language=zh-CN
DisableUpdateCheck=1
"@|Set-Content -Encoding unicode "$dest\Data\settings.ini"
Copy-Item "$root\obj-x64\windhawk.dll" "$dest\Engine\64"
Copy-Item "$root\obj-x86\windhawk.dll" "$dest\Engine\32"
Copy-Item "$root\china-holidays-offline.dll" "$dest\Data\Engine\Mods\64"
Copy-Item "$root\build\mods\china-holidays-offline.wh.cpp" "$dest\Data\ModsSource"
Copy-Item "$root\build\LICENSE","$root\calendar-window.cpp" "$dest\Docs"
@"
[Storage]
Portable=1
EnginePath=Engine
AppDataPath=Data
"@ | Set-Content -Encoding unicode "$dest\windhawk.ini"
@"
[Storage]
Portable=1
AppDataPath=..\Data\Engine
"@| Set-Content -Encoding unicode "$dest\Engine\engine.ini"
@"
[Mod]
LibraryFileName=china-holidays-offline.dll
Disabled=0
Version=1.1.2
Include=ShellExperienceHost.exe|ShellHost.exe
Architecture=x86-64
"@|Set-Content -Encoding unicode "$dest\Data\Engine\Mods\china-holidays-offline.ini"
Copy-Item "$root\windhawk-ui.exe" $dest



Copy-Item "$root\使用说明.txt" $dest
