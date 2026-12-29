param([Parameter(Mandatory)][string]$Stage)
$ErrorActionPreference='Stop'
$folder=(New-Item -ItemType Directory -Path (Join-Path $env:TEMP ('GrabberValidation-'+[guid]::NewGuid()))).FullName
foreach($file in 'Update.exe','release.txt','EpicWatcher.exe'){
    Copy-Item -LiteralPath (Join-Path $Stage $file) -Destination $folder
}
function Invoke-Validation([string]$Program,[string]$Mode,[int]$Expected){
    $proc=Start-Process (Join-Path $folder $Program) -ArgumentList $Mode -Environment @{USERPROFILE=$folder} -WorkingDirectory $folder -WindowStyle Hidden -PassThru
    if(!$proc.WaitForExit(30000) -or $proc.ExitCode -ne $Expected){throw "Unexpected $Mode exit $($proc.ExitCode)"}
}
Invoke-Validation Update.exe --verify 0
$manifest=Join-Path $folder release.txt
[IO.File]::AppendAllText($manifest,'!')
Invoke-Validation Update.exe --verify 1
Copy-Item (Join-Path $Stage release.txt) -Destination $folder -Force
$binary=Join-Path $folder EpicWatcher.exe
[IO.File]::AppendAllText($binary,'broken')
Invoke-Validation Update.exe --verify 1
Copy-Item (Join-Path $Stage EpicWatcher.exe) -Destination $folder -Force
$env:OTTER_TEST_DIR=$folder
@'
import os, pathlib, sqlite3
db=sqlite3.connect(pathlib.Path(os.environ['OTTER_TEST_DIR'])/'.epic-free-games.sqlite3')
db.executescript("""
CREATE TABLE accounts(name TEXT PRIMARY KEY COLLATE NOCASE,country TEXT NOT NULL);
INSERT INTO accounts VALUES('test','IN');
CREATE TABLE claims(account TEXT,slug TEXT,PRIMARY KEY(account,slug));
INSERT INTO claims VALUES('test','owned');
CREATE TABLE pending_orders(account TEXT,slug TEXT,expires INTEGER,PRIMARY KEY(account,slug));
INSERT INTO pending_orders VALUES('test','in-flight',253402300799);
""")
db.close()
'@ | python -
if($LASTEXITCODE){throw "Test setup failed"}
Invoke-Validation EpicWatcher.exe --probe 0
Invoke-Validation EpicWatcher.exe --probe 0
$testDb=Join-Path $folder '.epic-free-games.sqlite3'
Copy-Item -LiteralPath $testDb -Destination "$folder\before.sqlite3"
$goodDb=(Get-FileHash $testDb).Hash
@'
import os, pathlib, sqlite3
db=sqlite3.connect(pathlib.Path(os.environ['OTTER_TEST_DIR'])/'.epic-free-games.sqlite3')
assert db.execute('SELECT * FROM pending_orders').fetchall()==[('test','in-flight',253402300799)]
assert db.execute('SELECT * FROM claims').fetchall()==[('test','owned')]
assert not db.execute('SELECT * FROM ownership_v2').fetchall()
db.execute('DROP TABLE jobs_v2')
db.execute('CREATE TABLE jobs_v2(broken TEXT)')
db.commit()
db.close()
'@ | python -
if($LASTEXITCODE){throw "Upgrade lost pending record"}
Invoke-Validation EpicWatcher.exe --probe 1
$simulator=Join-Path $folder 'RestoreTest.exe'
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /define:TEST_RECOVERY /out:$simulator "$PSScriptRoot\Update.cs"
if($LASTEXITCODE){throw 'Recovery test compilation failed'}
$goodApp=(Get-FileHash $binary).Hash
Copy-Item -LiteralPath $binary -Destination "$folder\previous.exe"
[IO.File]::AppendAllText($binary,'interrupted')
[IO.File]::WriteAllLines("$folder\upgrade.pending",@('2.0.0','2.0.1',$goodApp))
Invoke-Validation RestoreTest.exe --simulate 0
if((Get-FileHash $testDb).Hash -ne $goodDb -or (Get-FileHash $binary).Hash -ne $goodApp -or (Test-Path "$folder\upgrade.pending")){throw 'Rollback failed'}
Invoke-Validation EpicWatcher.exe --probe 0
Write-Output 'Passed interrupted-upgrade restoration of both the old executable and database.'
Write-Output 'Passed package signature, tamper checks, repeat migration, legacy history, pending order retention and invalid database refusal.'
