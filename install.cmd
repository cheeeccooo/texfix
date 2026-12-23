<# : Windows. Le prime righe sono per cmd, che lancia PowerShell su questo stesso file: per PowerShell sono un commento.
@echo off
rem Prepara Windows per sviluppare Texfix: doppio clic. Dice che cosa installerebbe e chiede conferma prima di farlo.
set "TEXFIX_SCRIPT=%~f0"
powershell -NoProfile -ExecutionPolicy Bypass -Command ". ([ScriptBlock]::Create([IO.File]::ReadAllText($env:TEXFIX_SCRIPT, [Text.Encoding]::UTF8)))"
set "rc=%errorlevel%"
if not defined CI if not defined TEXFIX_NO_PAUSE pause
exit /b %rc%
#>
# Prepara Windows per sviluppare Texfix (chi lo usa soltanto scarica Texfix-Setup.exe). Controlla che cosa c'è già
# (anche installato a mano, con MiKTeX invece di TeX Live), dice che cosa installerebbe e dove, e solo dopo la conferma
# installa ciò che manca, compila il programma (Release e Debug, in build) e lancia le prove. Si può rilanciare.
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $env:TEXFIX_SCRIPT
Set-Location $Root
. "$Root\installer\programmi.ps1"      # Git, TeX, Poppler, pandoc e Claude Code: le stesse regole del Setup

$QtVersion = '6.12.0'
$QtArch = 'win64_msvc2022_64'
# aqtinstall al commit che conosce la disposizione dei file di Qt 6.11 e successivi su Windows (la 3.3.0 non la conosce)
$AqtSource = 'git+https://github.com/miurahr/aqtinstall.git@5a49f2b391ae8ee1d3c0dd87f8b33c1d49a4deb7'
$Tools = Join-Path $Root '.strumenti'

function Say($msg) { Write-Host "`n==> $msg" -ForegroundColor Yellow }
# Due giri sugli stessi passi: nel primo ($Plan) si descrivono, che cosa e dove; dopo la conferma si eseguono.
$Plan = $true
$Steps = 0
function Step([string]$what, [string]$where, [scriptblock]$action) {
    if ($script:Plan) {
        $script:Steps++
        Write-Host "  $($script:Steps). $what"
        Write-Host "     in: $where" -ForegroundColor DarkGray
    } else {
        Say $what
        $global:LASTEXITCODE = 0
        & $action
        if ($LASTEXITCODE) { Write-Host "Non riuscito: $what" -ForegroundColor Red; exit 1 }
    }
}

# Qt scaricato in .strumenti\qt, o uno indicato a mano con la variabile TEXFIX_QT
function Qt-Dir {
    if ($env:TEXFIX_QT -and (Test-Path "$env:TEXFIX_QT\lib\cmake\Qt6Pdf")) { return $env:TEXFIX_QT }
    Get-ChildItem "$Tools\qt\*\msvc*_64" -Directory -ErrorAction SilentlyContinue | Where-Object { Test-Path "$($_.FullName)\lib\cmake\Qt6Pdf" } |
        Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
}
function Qt-Ok { [bool](Qt-Dir) }
# Un Python 3.9 o più recente: nel PATH, dell'installer di python.org, o di conda (miniforge, miniconda, anaconda), che nel PATH
# di Windows di solito non c'è
function Python-Exe {
    $found = @(Get-Command python -All -CommandType Application -ErrorAction SilentlyContinue | ForEach-Object { $_.Source })
    $found += @(Get-ChildItem "$env:LOCALAPPDATA\Programs\Python\Python3*\python.exe", "$env:ProgramFiles\Python3*\python.exe" -ErrorAction SilentlyContinue |
        Sort-Object FullName -Descending | ForEach-Object { $_.FullName })
    foreach ($base in $env:USERPROFILE, $env:LOCALAPPDATA, $env:ProgramData) {
        foreach ($name in 'miniforge3', 'mambaforge', 'miniconda3', 'anaconda3') { $found += "$base\$name\python.exe" }
    }
    foreach ($exe in $found) {
        if (-not (Test-Path $exe)) { continue }
        $v = cmd /c "`"$exe`" --version 2>&1" | Out-String      # (quello finto di Windows apre lo Store e non dice la versione)
        if ($v -match 'Python 3\.(\d+)' -and [int]$Matches[1] -ge 9) { return $exe }
    }
}
function Cmake-Ok {
    if (-not (Have cmake)) { return $false }
    $v = (cmake --version | Select-Object -First 1) -replace '[^0-9.]', ''
    try { return [version]($v.Split('.')[0..1] -join '.') -ge [version]'3.21' } catch { return $false }
}
function Cpp-Ok { [bool](VS-Path) }
Refresh-Path

Say "Controllo che cosa c'è già"
function Status($label, $ok) {
    if ($ok) { Write-Host "  c'è     $label" -ForegroundColor Green } else { Write-Host "  manca   $label" -ForegroundColor Red }
}
function Show-Status {
    Status 'Compilatore C++ (Visual Studio)' (Cpp-Ok)
    Status 'CMake 3.21+' (Cmake-Ok)
    Status "Qt $QtVersion con QtPdf e Qt Quick" (Qt-Ok)
    foreach ($p in $Programs.Values) { Status $p.Name (& $p.Ok) }
}
Show-Status

# winget serve solo se c'è qualcosa da installare con lui
$NeedsWinget = $false
function Winget-Install([string]$what, [string]$where, [string]$id, [string[]]$extra = @()) {
    $script:NeedsWinget = $true
    Step $what $where { winget install --id $id -e --silent --accept-source-agreements --accept-package-agreements @extra }
}

function Install-All {
    foreach ($p in $Programs.Values) {
        if (& $p.Ok) { continue }
        $script:NeedsWinget = $true
        Step $p.Name $p.Where {
            & $p.Install
            Refresh-Path
            if (-not (& $p.Ok)) { $global:LASTEXITCODE = 1 }
        }
    }
    $vsComing = -not (Cpp-Ok)
    if ($vsComing) {
        Winget-Install 'Visual Studio Build Tools con il compilatore C++ e CMake (alcuni GB)' `
            "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools" 'Microsoft.VisualStudio.2022.BuildTools' @('--override',
            '--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended')
        if (-not $script:Plan) { Refresh-Path } # porta anche la sua CMake
    }
    # Visual Studio porta con sé CMake: a parte serve solo se manca anche dopo
    if (-not (Cmake-Ok) -and -not ($script:Plan -and $vsComing)) { Winget-Install 'CMake' "$env:ProgramFiles\CMake" 'Kitware.CMake' }
    if (-not $script:Plan) { Refresh-Path }

    # Qt non è in winget: lo scarica aqtinstall (Python) dal server di Qt, tutto dentro .strumenti
    if (-not (Qt-Ok)) {
        if (-not (Python-Exe)) {
            Winget-Install 'Python 3 (serve solo per scaricare Qt)' "$env:LOCALAPPDATA\Programs\Python" 'Python.Python.3.12'
            if (-not $script:Plan) { Refresh-Path }
        }
        Step "Qt $QtVersion con QtPdf (circa 1,5 GB), scaricato con aqtinstall" "$Tools\qt" {
            & (Python-Exe) -m venv "$Tools\aqt"
            if ($LASTEXITCODE) { return }
            & "$Tools\aqt\Scripts\pip.exe" install --quiet $AqtSource
            if ($LASTEXITCODE) { return }
            & "$Tools\aqt\Scripts\aqt.exe" install-qt windows desktop $QtVersion $QtArch -m qtpdf -O "$Tools\qt"
        }
    }
}

Say 'Che cosa farei'
Install-All
if ($Steps -eq 0) { Write-Host '  Non manca niente: non installo nulla.' }
Write-Host "  $($Steps + 1). Compilo Texfix, Release e Debug, e lancio le prove del motore (qualche minuto)"
Write-Host "     in: $Root\build\Release e $Root\build\Debug" -ForegroundColor DarkGray
$noWinget = $NeedsWinget -and -not (Have winget)
if ($noWinget) { Write-Host "  ! Per installare serve winget: installa 'App Installer' dal Microsoft Store." -ForegroundColor Red }

Write-Host "`nProcedo? [s/N] " -NoNewline
$answer = if ([Console]::IsInputRedirected) { [Console]::In.ReadLine() } else { Read-Host }
if ($answer -notmatch '^(s|si|sì|y|yes)$') {
    Write-Host "Non ho toccato niente."
    exit 0
}
if ($noWinget) {
    Write-Host "Senza winget non posso installare ciò che manca: installa 'App Installer' dal Microsoft Store, poi rilancia install.cmd" -ForegroundColor Red
    exit 1
}

$Plan = $false
Install-All

$qt = Qt-Dir
if (-not $qt) { Write-Host "Qt non c'è: non posso compilare." -ForegroundColor Red; exit 1 }
$env:TEXFIX_QT = $qt
# Prima c'era una sola cartella di lavoro di CMake, direttamente in build: via tutto quello che non è
# build\cmake, build\Release e build\Debug
if (Test-Path 'build\CMakeCache.txt') {
    Get-ChildItem build -Force | Where-Object { $_.Name -notin 'cmake', 'Release', 'Debug' } | Remove-Item -Recurse -Force
}
foreach ($config in 'Release', 'Debug') {
    Say "Compilo Texfix ($config)"
    # Qt appena arrivato: la configurazione di prima puntava altrove
    $cache = "build\cmake\$config\CMakeCache.txt"
    if ((Test-Path $cache) -and -not (Select-String -Path $cache -SimpleMatch "Qt6_DIR:PATH=$($qt -replace '\\', '/')/" -Quiet)) { Remove-Item $cache }
    & "$Root\build.cmd" $config
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}

Say 'Le prove del motore'
& build\Release\texfix_tests.exe -silent
if ($LASTEXITCODE) { Write-Host "Qualche prova non è passata: il programma si apre lo stesso, ma dimmelo." -ForegroundColor Red }

Say 'Riepilogo'
Show-Status
Write-Host "`nPer aprire Texfix: doppio clic su avvia.cmd, o su build\Release\Texfix.exe"
Write-Host "Se non l'hai mai fatto, apri un terminale e lancia 'claude' una volta per fare il login."
