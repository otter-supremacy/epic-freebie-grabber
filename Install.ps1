# Run from an extracted, verified release in PowerShell 7.
$ErrorActionPreference='Stop'
$dest=Join-Path $env:LOCALAPPDATA 'Programs\Epic Freebie Grabber'
$exe=Join-Path $dest 'EpicWatcher.exe'
$source=Join-Path $PSScriptRoot 'EpicWatcher.exe'
if($source -eq $exe){throw 'Extract the release to a separate directory first.'}
function Invoke-GrabberCheck([string]$Path,[string]$Mode){
    $test=Start-Process -FilePath $Path -ArgumentList $Mode -PassThru -WindowStyle Hidden
    if(!$test.WaitForExit(45000) -or $test.ExitCode){throw "Failed $Mode"}
}
Invoke-GrabberCheck (Join-Path $PSScriptRoot 'Update.exe') '--verify'
Invoke-GrabberCheck $source '--self-test'
$running=@(Get-Process EpicWatcher -ErrorAction SilentlyContinue)
$original=$exe
if($running.Count){
    if($running.Where({$_.MainWindowTitle -like 'Epic Store*'}).Count){throw 'Finish the active Epic session before installing.'}
    $original=$running[0].Path
    if(!$original -or $running.Where({$_.Path -ne $original}).Count){throw 'Multiple active builds'}
}
$folder=New-Item -ItemType Directory -Force -Path $dest
$backup=New-Item -ItemType Directory -Path (Join-Path $dest ('backup-'+[guid]::NewGuid().ToString()))
$known='EpicWatcher.exe','Update.exe','version.txt','release.txt','previous.exe','previous.version','previous.sha256'
foreach($item in $known){
    $path=Join-Path $dest $item
    if(Test-Path -LiteralPath $path){Copy-Item -LiteralPath $path -Destination $backup.FullName}
}
$runKey='HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$oldRun=Get-ItemPropertyValue -LiteralPath $runKey -Name EpicFreebieGrabber -ErrorAction SilentlyContinue
if($running.Count){
    Invoke-GrabberCheck $original '--exit'
    foreach($p in $running){if(!$p.WaitForExit(20000)){throw 'Watcher is still busy'}}
}
$db=Join-Path $env:USERPROFILE '.epic-free-games.sqlite3'
try{
    if(Test-Path -LiteralPath $db){
        if((Test-Path -LiteralPath "$db-wal") -or (Test-Path -LiteralPath "$db-journal")){throw 'Database is busy'}
        Copy-Item -LiteralPath $db -Destination $backup.FullName
    }
    if((Test-Path -LiteralPath $original) -and (Get-FileHash $original).Hash -ne (Get-FileHash $source).Hash){
        Copy-Item -LiteralPath $original -Destination "$dest\previous.exe" -Force
        [IO.File]::WriteAllText("$dest\previous.sha256",(Get-FileHash $original).Hash)
        $prev=if(Test-Path "$dest\version.txt"){Get-Content "$dest\version.txt" -Raw}else{'1.0.0'}
        [IO.File]::WriteAllText("$dest\previous.version",$prev)
    }
    foreach($item in 'EpicWatcher.exe','Update.exe','version.txt','release.txt'){
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $item) -Destination $dest -Force
    }
    Invoke-GrabberCheck "$dest\Update.exe" '--verify'
    Invoke-GrabberCheck $exe '--probe'
    if(!$oldRun -or $oldRun -like '*EpicWatcher.exe*'){Invoke-GrabberCheck $exe '--enable-startup'}
    $linkPath=Join-Path ([Environment]::GetFolderPath('Desktop')) 'Epic Freebie Grabber.lnk'
    $lnk=(New-Object -ComObject WScript.Shell).CreateShortcut($linkPath)
    $lnk.TargetPath=$exe
    $lnk.WorkingDirectory=$dest
    $lnk.IconLocation="$exe,0"
    $lnk.Save()
    Start-Process -FilePath $exe -WorkingDirectory $dest -WindowStyle Normal
    Write-Output "Installed $exe"
    Write-Output "Backup $($backup.FullName)"
}catch{
    foreach($item in $known){
        $saved=Join-Path $backup.FullName $item
        if(Test-Path -LiteralPath $saved){Copy-Item -LiteralPath $saved -Destination $dest -Force}
    }
    if($oldRun){Set-ItemProperty -LiteralPath $runKey -Name EpicFreebieGrabber -Value $oldRun}
    if($running.Count){Start-Process -FilePath $original -WindowStyle Normal}
    throw
}
