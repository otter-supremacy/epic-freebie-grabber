# Exercise the actual launcher using a disposable child, without WebView2,
# the account database, startup settings, or any connection to Epic.
$ErrorActionPreference = 'Stop'
$dir = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ("grabber-recovery-" + [guid]::NewGuid()))
Copy-Item -LiteralPath "$PSScriptRoot\build.ps1","$PSScriptRoot\app.rc" -Destination $dir.FullName
Copy-Item -LiteralPath "$PSScriptRoot\assets" -Destination $dir.FullName -Recurse
$header = [IO.File]::ReadAllText("$PSScriptRoot\monitor.h")
# Compress only the waiting periods in the isolated build.
$header = $header.Replace('FALSE,80000)', 'FALSE,500)').Replace('Sleep(3000*', 'Sleep(50*')
[IO.File]::WriteAllText("$dir\monitor.h",$header)
@'
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <ctime>
using namespace std;
auto home=filesystem::current_path();
#include "monitor.h"
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR arg,int){
    if(!*arg)return supervise(true,false);
    auto id=GetCurrentProcessId();
    heartbeat=workerEvent(id,L".pulse",false);
    normalExit=workerEvent(id,L".exit",true);
    if(!filesystem::exists("crash")){
        ofstream("crash")<<id;
        return 23;
    }
    if(!filesystem::exists("freeze")){
        ofstream("freeze")<<id;
        SetEvent(heartbeat);
        Sleep(15000);
        return 24;
    }
    for(int i=0;i<10;i++){SetEvent(heartbeat);Sleep(200);}
    ofstream("clean")<<id;
    markStopping();
    return 0;
}
'@ | Set-Content -LiteralPath "$dir\main.cpp" -Encoding utf8
pwsh -NoProfile -File "$dir\build.ps1"
if($LASTEXITCODE){throw 'Monitor test build failed'}
$app=Start-Process "$dir\EpicWatcher.exe" -WorkingDirectory $dir.FullName -WindowStyle Hidden -PassThru -Wait
$log=Get-Content -LiteralPath "$dir\.epic-watcher.log"
if($app.ExitCode -ne 0 -or $log.Count -ne 2 -or
    $log[0] -notmatch 'stopped code=23 restarting' -or
    $log[1] -notmatch 'unresponsive.*restarting' -or
    !(Test-Path -LiteralPath "$dir\clean")){
    throw "Unexpected launcher behavior in $dir"
}
Write-Output 'Passed: crash recovery, hang recovery, live heartbeat and deliberate exit.'
