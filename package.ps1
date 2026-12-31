param(
    [Parameter(Mandatory)][string]$Stage,
    [version]$Version='2.0.1',
    [switch]$InitializePublisher
)
$ErrorActionPreference='Stop'
$Stage=(Resolve-Path -LiteralPath $Stage).Path
$publicFile=Join-Path $PSScriptRoot publisher.xml
$params=[Security.Cryptography.CspParameters]::new(24)
$params.KeyContainerName='Otter.EpicFreebieGrabber.Release'
$params.Flags=[Security.Cryptography.CspProviderFlags]::UseNonExportableKey
if(!$InitializePublisher){$params.Flags=[Security.Cryptography.CspProviderFlags]::UseExistingKey}
$key=[Security.Cryptography.RSACryptoServiceProvider]::new(3072,$params)
try{
    $public=$key.ToXmlString($false)
    if($InitializePublisher -and !(Test-Path -LiteralPath $publicFile)){
        [IO.File]::WriteAllText($publicFile,$public)
    }
    if([IO.File]::ReadAllText($publicFile).Trim() -ne $public){throw 'Release key mismatch'}
    $hash=(Get-FileHash -LiteralPath (Join-Path $Stage EpicWatcher.exe) -Algorithm SHA256).Hash
    $text=$Version.ToString()+[char]10+$hash
    $sig=$key.SignData([Text.Encoding]::UTF8.GetBytes($text),'SHA256')
    [IO.File]::WriteAllText((Join-Path $Stage 'release.txt'),$text+[char]10+[Convert]::ToBase64String($sig))
    [IO.File]::WriteAllText((Join-Path $Stage 'version.txt'),$Version.ToString())
}finally{$key.Dispose()}
$manager=Join-Path $Stage Update.exe
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /out:$manager "/resource:$publicFile,publisher.xml" "$PSScriptRoot\Update.cs"
if($LASTEXITCODE){throw 'Update manager build failed'}
$verify=Start-Process $manager -ArgumentList '--verify' -PassThru -Wait -WindowStyle Hidden
if($verify.ExitCode){throw 'Signature verification failed'}
Copy-Item "$PSScriptRoot\Install.ps1" -Destination $Stage
$items='Install.ps1','EpicWatcher.exe','Update.exe','version.txt','release.txt' | ForEach-Object {Join-Path $Stage $_}
Compress-Archive -LiteralPath $items -DestinationPath "$Stage\EpicFreebieGrabber-$Version.zip" -Force
Write-Output "Verified release $Version"
