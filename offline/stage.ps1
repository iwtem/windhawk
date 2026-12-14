param([string]$name='package')
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$dest=Join-Path $root $name
foreach($dir in 'Engine\64','Data\Engine\Mods\64','Data\ModsSource','Docs'){
    New-Item -ItemType Directory -Path "$dest\$dir" -Force|Out-Null
}
Copy-Item "$root\ChinaCalendar.exe" $dest
$hosts='ShellExperienceHost.exe|ShellHost.exe'
@"
[Settings]
Exclude=*
Include=$hosts
"@|Set-Content -Encoding unicode "$dest\Data\Engine\settings.ini"
Copy-Item "$root\obj-x64\windhawk.dll" "$dest\Engine\64"
Copy-Item "$root\china-holidays-offline.dll" "$dest\Data\Engine\Mods\64"
Copy-Item "$root\build\mods\china-holidays-offline.wh.cpp" "$dest\Data\ModsSource"
Copy-Item "$root\build\LICENSE" "$dest\Docs"
@"
[Storage]
Portable=1
EnginePath=Engine
AppDataPath=Data
"@ | Set-Content -Encoding unicode "$dest\ChinaCalendar.ini"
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
Include=$hosts
Architecture=x86-64
"@|Set-Content -Encoding unicode "$dest\Data\Engine\Mods\china-holidays-offline.ini"
Copy-Item "$root\使用说明.txt" $dest
