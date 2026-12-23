# This smoke test uses only the disposable, windowed game copy in build/qa.
$ErrorActionPreference='Stop'
$repo=(Resolve-Path "$PSScriptRoot\..").Path
$qa=(Resolve-Path "$repo\build\qa").Path
$exe="$qa\v2game.exe"
$launcher="$qa\AthenaLauncher.exe"
$plugins="$qa\Athena\plugins"
$manifest="$qa\Athena.ini"
$manager="$qa\Athena.dll"
if($qa -ne "$repo\build\qa" -or (Get-Item -LiteralPath $qa).LinkType){throw 'Expected a real build/qa directory'}
if((Get-FileHash $exe).Hash -ne '27116AC6F1C9FD3B8D77EEE7B16A80E4B0BC0844681969AD6C674B8C8FF694B9'){throw 'Wrong QA game version'}
if((Get-Content "$qa\userdir.txt" -Raw).Trim() -ne '.' -or (Get-Content "$qa\settings.txt" -Raw) -notmatch 'fullScreen=no'){throw 'QA settings required'}
if(Test-Path -LiteralPath "$qa\d3d9.dll"){throw 'QA copy still contains legacy d3d9.dll; remove it before running the launcher-only tests'}
function Get-QaGame {
    Get-Process v2game -ErrorAction SilentlyContinue | Where-Object { try { $_.Path -eq $exe } catch { $false } } | Select-Object -First 1
}
if(Get-QaGame){throw 'QA game already open'}
foreach($item in 'Athena.ini','AthenaLauncher.exe','Athena.dll','Athena\plugins\V2Extend.dll','Athena\plugins\Hello.dll'){
    if((Get-FileHash "$qa\$item").Hash -ne (Get-FileHash "$repo\dist\$item").Hash){throw "QA file differs: $item"}
}
foreach($path in "$manager.test-off","$plugins\HelloCopy.dll","$plugins\NotPlugin.dll"){
    if(Test-Path -LiteralPath $path){throw "Test path already exists: $path"}
}
function Get-TestLog([string]$file){
    if(Test-Path -LiteralPath $file){return [IO.File]::ReadAllText($file)}
    return ""
}
function Test-Run([string]$label,[string[]]$expect,[string]$pluginMarker,[int]$timeout=20){
    $a="$qa\Athena.log"
    $v="$qa\V2Extend.log"
    $l="$qa\AthenaLauncher.log"
    $startA=(Get-TestLog $a).Length
    $startV=(Get-TestLog $v).Length
    $startL=(Get-TestLog $l).Length
    $launcherProc=Start-Process -FilePath $launcher -ArgumentList '--quiet' -WorkingDirectory $qa -WindowStyle Hidden -PassThru
    try {
        $timer=[Diagnostics.Stopwatch]::StartNew()
        do {
            Start-Sleep -Milliseconds 400
            $game=Get-QaGame
            $outA=(Get-TestLog $a).Substring($startA)
            $outV=(Get-TestLog $v).Substring($startV)
            $ready=if($pluginMarker){$outV.Contains($pluginMarker)}else{$timer.Elapsed.TotalSeconds -gt 4}
            if($ready){break}
            if(-not $game -and $launcherProc.HasExited -and $launcherProc.ExitCode -ne 0){
                throw "$label launcher failed $($launcherProc.ExitCode) $outA $outV $(Get-TestLog $l).Substring($startL)"
            }
        }while($timer.Elapsed.TotalSeconds -lt $timeout)
        $game=Get-QaGame
        if(!$game){throw "$label game did not start $outA $outV $(Get-TestLog $l).Substring($startL)"}
        if(!$ready){throw "$label timeout $outA $outV $(Get-TestLog $l).Substring($startL)"}
        if(!$pluginMarker -and $outV){throw "$label V2Extend started unexpectedly"}
        if(!$expect.Length -and $outA){throw "$label Athena started unexpectedly"}
        $index=0
        foreach($line in $expect){
            $index=$outA.IndexOf($line,$index)
            if($index -lt 0){throw "$label missing or out of order: $line $outA"}
            $index+=$line.Length
        }
        if(([regex]::Matches($outA,'Athena 1.0.0 /')).Count -gt 1){throw "More than one startup: $label"}
        if($label -eq 'default' -and (!$outV.Contains('event 998872 super=1 options=2') -or !$outV.Contains('native RGB'))){throw "Event or RGB registration missing $outV"}
        Write-Output "PASS $label"
        Write-Output $outA
        if($pluginMarker){Write-Output $outV}
    } finally {
        $game=Get-QaGame
        if($game){
            Stop-Process -InputObject $game -Force
            $game.WaitForExit(10000) | Out-Null
        }
    }
}
try {
    Copy-Item -LiteralPath "$plugins\Hello.dll" -Destination "$plugins\HelloCopy.dll"
    Copy-Item -LiteralPath "$manager" -Destination "$plugins\NotPlugin.dll"
    @'
[Athena]
Enabled=yes
[Plugins]
Hello.dll=yes
NoFile.dll=yes
NotPlugin.dll=yes
HelloCopy.dll=yes
V2Extend.dll=yes
[V2Extend]
SuperEvent=no
OptionVoice=no
TextColor=no
'@ | Set-Content -LiteralPath $manifest -Encoding ascii
    Test-Run 'multiple' @('Hello from the Athena example plugin.','active Hello.dll','skip NoFile.dll','skip NotPlugin.dll','skip HelloCopy.dll: duplicate id','active V2Extend.dll','ready, active plugins=2') 'RGB=0 options=0 super=0'
    @'
[Athena]
Enabled=yes
[Plugins]
Hello.dll=yes
V2Extend.dll=no
'@ | Set-Content -LiteralPath $manifest -Encoding ascii
    Test-Run 'standalone' @('active Hello.dll','disabled V2Extend.dll','ready, active plugins=1') ''
    @'
[Athena]
Enabled=no
[Plugins]
Hello.dll=yes
V2Extend.dll=yes
'@ | Set-Content -LiteralPath $manifest -Encoding ascii
    Test-Run 'disabled' @('loader disabled') ''
    Move-Item -LiteralPath $manager -Destination "$manager.test-off"
    Test-Run 'without Athena.dll' @() ''
    Move-Item -LiteralPath "$manager.test-off" -Destination $manager
    Copy-Item -LiteralPath "$repo\dist\Athena.ini" -Destination $manifest -Force
    Test-Run 'default' @('active V2Extend.dll','disabled Hello.dll','ready, active plugins=1') 'final scene ready=1' 120
}finally{
    if(Test-Path -LiteralPath "$manager.test-off"){Move-Item -LiteralPath "$manager.test-off" -Destination $manager}
    Copy-Item -LiteralPath "$repo\dist\Athena.ini" -Destination $manifest -Force
    foreach($file in "$plugins\HelloCopy.dll","$plugins\NotPlugin.dll"){
        if(Test-Path -LiteralPath $file){Remove-Item -LiteralPath $file}
    }
    $game=Get-QaGame
    if($game){
        Stop-Process -InputObject $game -Force -ErrorAction SilentlyContinue
        $game.WaitForExit(10000) | Out-Null
    }
}
