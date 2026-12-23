param([string]$Log = "$PSScriptRoot\..\build\qa\V2Extend.log")
$ErrorActionPreference = 'Stop'
$data = Get-Content -LiteralPath $Log -Raw
$start = $data.LastIndexOf('V2Extend 0.')
if ($start -lt 0) { throw 'No game session found' }
$data = $data.Substring($start)
$required = @('final scene ready=1', 'window id=998871 count=1', 'selected id=998871 option=1',
    'MP3 option playback started', 'window id=998872 count=2 captured=2 super=1',
    'picture loaded', 'overlay id=998872', 'first draw id=998872', 'native dialog hidden',
    'selected id=998872 option=1', 'window id=998873 count=1 captured=1 super=1',
    'overlay id=998873', 'first draw id=998873', 'native dialog hidden',
    'selected id=998873 option=1', 'MP3 option playback started')
$position = 0
foreach ($item in $required) {
    $position = $data.IndexOf($item, $position)
    if ($position -lt 0) { throw "Missing or out of order: $item" }
    $position += $item.Length
}
$session = $data.Substring(0,$position)
foreach($item in @('MP3 super playback started','video first frame 480x288','video frames=144')){
    if (!$session.Contains($item)) {throw "Missing: $item. Let the six-second video finish before choosing."}
}
if ($session -match 'render unavailable|draw failed|video unavailable|MP3 \w+ error'){
    throw 'Media or rendering failed in test session'
}
Write-Output 'PASS: picture and video dialogs, first-frame ordering, event commands, MP3 and 144 video frames.'
