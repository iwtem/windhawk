# Run from the offline directory in the source checkout. Requires PowerShell 7.
param([string]$Kit=(Join-Path (Split-Path (Split-Path $PSScriptRoot)) 'Windhawk-OfflineBuild'))
$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot
$kitPath=(Resolve-Path -LiteralPath $Kit).Path
$job=Join-Path $kitPath ('builds\'+(Get-Date -Format yyyyMMdd-HHmmss-fff))
if(Test-Path -LiteralPath $job){throw "Build directory exists: $job"}
$env:WINDHAWK_OFFLINE_KIT=$kitPath
New-Item -ItemType Directory -Path "$job\build\src\windhawk" -Force | Out-Null
foreach ($entry in 'app','engine','shared'){
    Copy-Item -LiteralPath "$project\src\windhawk\$entry" -Destination "$job\build\src\windhawk" -Recurse
}
Copy-Item -LiteralPath "$project\mods" -Destination "$job\build" -Recurse
Copy-Item -LiteralPath "$project\LICENSE" -Destination "$job\build"
Copy-Item -LiteralPath "$kitPath\headers" -Destination $job -Recurse
Copy-Item "$PSScriptRoot\*.ps1","$PSScriptRoot\calendar.def","$PSScriptRoot\calendar-window.cpp","$PSScriptRoot\使用说明.txt" $job
$pwsh=Join-Path $PSHOME pwsh.exe
foreach($target in 'native','build-engine x64','build-engine x86','calendar','window','stage Windhawk-Calendar'){
    $parts=$target.Split(' ')
    $call=@('-NoProfile','-File',"$job\$($parts[0]).ps1")
    if($parts.Count -gt 1){$call+=$parts[1]}
    Write-Output "Building $target"
    & $pwsh @call *> "$job\$target.log"
    if($LASTEXITCODE){Get-Content "$job\$target.log" -Tail 20;throw "$target failed ($job)"}
}
$package="$job\Windhawk-Calendar"
$bins=Get-ChildItem -LiteralPath $package -File -Recurse | Where-Object {$_.Extension -in '.exe','.dll'}
if($bins.Count -ne 5){throw 'Unexpected binary count'}
$bins|ForEach-Object {
    $entry=$_.FullName
    $imports=& "$kitPath\tools\msvc\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64\link.exe" /dump /imports $entry
    if($LASTEXITCODE -or ($imports -match '^\s*(wininet|winhttp|ws2_32|urlmon|dnsapi|websocket|wsock32)\.dll\s*$')){throw "Review imports: $entry"}
    "$((Get-FileHash -LiteralPath $entry).Hash)  $([IO.Path]::GetRelativePath($package,$entry))"
}|Set-Content "$package\SHA256.txt" -Encoding ascii
Compress-Archive -LiteralPath $package -DestinationPath "$package.zip"
Write-Output "Ready: $package.zip"
