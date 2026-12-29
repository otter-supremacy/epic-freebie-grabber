param([string]$OutputDirectory=$PSScriptRoot)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
if (!$vs) { $vs = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\18\BuildTools" }
$vc = (Get-ChildItem "$vs\VC\Tools\MSVC" -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
function Get-SdkPackage($name,$version,$folder) {
    if (!(Test-Path "$folder\*.nuspec")) {
        New-Item -ItemType Directory -Force $folder | Out-Null
        Invoke-WebRequest "https://api.nuget.org/v3-flatcontainer/$name/$version/$name.$version.nupkg" -OutFile "$folder\sdk.zip"
        tar.exe -xf "$folder\sdk.zip" -C $folder
        if ($LASTEXITCODE) {throw "Extraction failed for $name"}
    }
}
$inc = "$env:TEMP\epiccpp-microsoft.windows.sdk.cpp"
$libs = "$env:TEMP\epiccpp-microsoft.windows.sdk.cpp.x64"
$wv = "$env:USERPROFILE\.nuget\packages\microsoft.web.webview2\1.0.4314.35"
Get-SdkPackage microsoft.windows.sdk.cpp 10.0.28000.3231 $inc
Get-SdkPackage microsoft.windows.sdk.cpp.x64 10.0.28000.3231 $libs
Get-SdkPackage microsoft.web.webview2 1.0.4314.35 $wv
$json = "$env:TEMP\epic-json.hpp"
if (!(Test-Path $json)) {
    Invoke-WebRequest 'https://raw.githubusercontent.com/nlohmann/json/v3.12.0/single_include/nlohmann/json.hpp' -OutFile $json
}
if ((Get-FileHash $json).Hash -ne 'AAF127C04CB31C406E5B04A63F1AE89369FCCDE6D8FA7CDDA1ED4F32DFC5DE63') { throw "Unexpected JSON header" }
$headers = "$inc\c\Include\10.0.28000.0"
$env:INCLUDE = "$vc\include;$headers\ucrt;$headers\um;$headers\shared;$headers\winrt;$wv\build\native\include;$env:TEMP"
$env:LIB = "$vc\lib\x64;$libs\c\um\x64;$libs\c\ucrt\x64;$wv\build\native\x64"
$env:Path = "$vc\bin\Hostx64\x64;$inc\c\bin\10.0.28000.0\x64;$env:Path"
$res = Join-Path $env:TEMP 'epic-watcher.res'
rc.exe /nologo /fo $res app.rc
if ($LASTEXITCODE) { throw "Could not embed the app icon" }
cl.exe /nologo /std:c++20 /EHsc /utf-8 /MT /O1 /Fo"$env:TEMP\epic-watcher.obj" /Fe"$OutputDirectory\EpicWatcher.exe" main.cpp $res /link /SUBSYSTEM:WINDOWS WebView2LoaderStatic.lib winsqlite3.lib user32.lib ole32.lib shell32.lib shlwapi.lib version.lib winhttp.lib bcrypt.lib advapi32.lib crypt32.lib
if ($LASTEXITCODE) { throw "Build failed" }
