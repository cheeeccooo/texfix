# I programmi che Texfix usa su Windows (Git, TeX, Poppler, pandoc, Claude Code): che cosa c'è e come si installa ciò che
# manca. Lo carica install.cmd e lo lancia il Setup (Texfix.iss), che ne legge le righe:
#   programmi.ps1 -Elenca                 chiave|1 o 0 (c'è o manca)|nome
#   programmi.ps1 -Installa "tex git"     @@percentuale|che cosa fa|secondi che mancano;  !!nome  se non è riuscito
param([switch]$Elenca, [string]$Installa = '')
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'   # la barra di Invoke-WebRequest rallenta molto lo scaricamento

function Have($cmd) { [bool](Get-Command $cmd -ErrorAction SilentlyContinue) }
function Poppler-Bin {
    Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\oschwartz10612.Poppler_*\*\Library\bin" -Directory -ErrorAction SilentlyContinue |
        Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
}
function VS-Path {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { return $null }
    & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
# Il PATH aggiornato, più gli strumenti installati ma fuori dal PATH di questa sessione
function Refresh-Path {
    $machine = [Environment]::GetEnvironmentVariable('Path', 'Machine')
    $user = [Environment]::GetEnvironmentVariable('Path', 'User')
    $env:Path = "$machine;$user"
    $extra = @("$env:USERPROFILE\.local\bin", "$env:LOCALAPPDATA\Microsoft\WinGet\Links", "$env:APPDATA\npm",
               "$env:ProgramFiles\MiKTeX\miktex\bin\x64", "$env:LOCALAPPDATA\Programs\MiKTeX\miktex\bin\x64",
               "$env:ProgramFiles\Git\cmd", "$env:ProgramFiles\Pandoc")
    $tl = Get-ChildItem 'C:\texlive\*\bin\windows', 'C:\texlive\*\bin\win64' -Directory -ErrorAction SilentlyContinue |
        Sort-Object FullName | Select-Object -Last 1
    if ($tl) { $extra += $tl.FullName }
    # La CMake che arriva con Visual Studio
    $vs = VS-Path
    if ($vs) { $extra += "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin" }
    foreach ($d in $extra) { if ((Test-Path $d) -and ($env:Path -notlike "*$d*")) { $env:Path = "$env:Path;$d" } }
    # Poppler davanti a TeX Live, che ha un suo pdftoppm più povero
    $pop = Poppler-Bin
    if ($pop) { $env:Path = "$pop;$env:Path" }
}

function Pdftoppm-Ok { (Have pdftoppm) -and (Have pdfunite) -and (Have pdfseparate) }
# File LaTeX che usano Texfix, i suoi stili e «styles», ciascuno con il pacchetto (TeX Live e MiKTeX) che lo contiene
$TexFiles = [ordered]@{ 'amsthm.sty' = 'amscls'; 'amssymb.sty' = 'amsfonts'; 'mathtools.sty' = 'mathtools'; 'cleveref.sty' = 'cleveref'
    'hyperref.sty' = 'hyperref'; 'italian.ldf' = 'babel-italian'; 'tikz.sty' = 'pgf'; 'pgfplots.sty' = 'pgfplots'
    'varwidth.sty' = 'varwidth'; 'preview.sty' = 'preview'; 'tcolorbox.sty' = 'tcolorbox'; 'environ.sty' = 'environ'
    'trimspaces.sty' = 'trimspaces'; 'tikzfill.image.sty' = 'tikzfill'; 'pdfcol.sty' = 'pdfcol'; 'enumitem.sty' = 'enumitem'
    'titlesec.sty' = 'titlesec'; 'fancyhdr.sty' = 'fancyhdr'; 'stackengine.sty' = 'stackengine'; 'listofitems.sty' = 'listofitems'
    'cancel.sty' = 'cancel'; 'contour.sty' = 'contour'; 'truncate.sty' = 'truncate'; 'microtype.sty' = 'microtype'
    'caption.sty' = 'caption'; 'float.sty' = 'float'; 'bm.sty' = 'tools'; 'raleway.sty' = 'raleway'; 'plex-serif.sty' = 'plex'
    'fontaxes.sty' = 'fontaxes'; 'mweights.sty' = 'mweights'; 'ly1enc.def' = 'ly1'; 'bookmark.sty' = 'bookmark'; 'geometry.sty' = 'geometry'
    'ecrm1000.tfm' = 'ec'; 'aliascnt.sty' = 'aliascnt'; 'siunitx.sty' = 'siunitx'; 'csquotes.sty' = 'csquotes'
    'mylatexformat.ltx' = 'mylatexformat' }
function Tex-Missing {
    $out = @()
    # una domanda sola per tutti i file: kpsewhich risponde con i percorsi di quelli che trova,
    # e può lasciare righe vuote per gli altri
    $found = if (Have kpsewhich) { @(cmd /c "kpsewhich $($TexFiles.Keys -join ' ') 2>nul" | Where-Object { $_.Trim() } | ForEach-Object { Split-Path $_ -Leaf }) } else { @() }
    foreach ($f in $TexFiles.Keys) { if ($found -notcontains $f) { $out += $TexFiles[$f] } }
    if (-not (Have latexmk)) { $out += 'latexmk' }
    if (-not (Have synctex)) { $out += 'synctex' }
    return $out
}
function Is-MiKTeX { (Have initexmf) -or ((Get-Command pdflatex -ErrorAction SilentlyContinue).Source -like '*MiKTeX*') }
function Tex-Root {
    $pdflatex = (Get-Command pdflatex -ErrorAction SilentlyContinue).Source
    if ($pdflatex) { return Split-Path (Split-Path (Split-Path $pdflatex)) }
    return 'C:\texlive\<anno>'
}

# Ciò che scrivono i programmi: per il Setup diventa avanzamento, se no si vede com'è. TeX Live dice da sé a che punto è:
# «[12/130, time/total: 00:10/01:30]» install-tl, «[2/9, 00:03/00:20]» tlmgr
$Share = @{ Done = 0; Of = 1; Name = '' }
function Tell([double]$part, [string]$what, $left = '') {
    if ($Installa) { [Console]::WriteLine("@@$([int](100 * ($Share.Done + $part) / $Share.Of))|$what|$left") }
}
function Seconds([string]$clock) { $n = 0; foreach ($x in $clock -split ':') { $n = 60 * $n + [int]$x }; return $n }
filter Follow([double]$from = 0, [double]$to = 1) {
    $line = "$_"
    if (-not $Installa) { Write-Host $line; return }
    if ($line -match '\[\s*(\d+)/(\d+),(?: time/total:)? *([\d:?]+)/([\d:?]+)') {
        $n, $of, $spent, $total = [int]$Matches[1], [int]$Matches[2], $Matches[3], $Matches[4]     # il prossimo -match li cambia
        $left = if ("$spent$total" -notmatch '\?') { [Math]::Max(0, (Seconds $total) - (Seconds $spent)) } else { '' }
        Tell ($from + ($to - $from) * $n / [Math]::Max(1, $of)) "$($Share.Name): pacchetto $n di $of" $left
    }
}
function Winget([string]$id) {
    if (-not (Have winget)) { throw "serve winget: installa 'App Installer' dal Microsoft Store" }
    cmd /c "winget install --id $id -e --silent --accept-source-agreements --accept-package-agreements 2>&1" | Follow
}
function Install-TeX {
    if (-not (Have pdflatex)) {
        $tmp = Join-Path $env:TEMP 'texfix-texlive'
        New-Item -ItemType Directory -Force $tmp | Out-Null
        Invoke-WebRequest 'https://mirror.ctan.org/systems/texlive/tlnet/install-tl.zip' -OutFile "$tmp\install-tl.zip" -UseBasicParsing
        Expand-Archive "$tmp\install-tl.zip" -DestinationPath $tmp -Force
        $dir = Get-ChildItem $tmp -Directory -Filter 'install-tl-*' | Sort-Object Name | Select-Object -Last 1
        cmd /c "`"$($dir.FullName)\install-tl-windows.bat`" -no-gui -no-interaction -scheme scheme-basic 2>&1 <nul" | Follow 0 0.6
        if ($LASTEXITCODE) { return }
        Refresh-Path
    }
    # latexmk ha bisogno di Perl: TeX Live lo porta con sé, MiKTeX no
    $pkgs = @(Tex-Missing)
    if (-not $pkgs) { return }
    if (Is-MiKTeX) {
        foreach ($p in $pkgs) { $c = if (Have miktex) { "miktex packages install $p" } else { "mpm --install=$p" }; cmd /c "$c 2>&1" | Follow }
    } else {
        cmd /c "tlmgr update --self 2>&1" | Follow 0.6 0.6       # un tlmgr più vecchio dell'archivio non installa niente
        cmd /c "tlmgr install $($pkgs -join ' ') 2>&1" | Follow 0.6 1
    }
}
function Install-Poppler {
    if (-not (Poppler-Bin)) { Winget 'oschwartz10612.Poppler' }
    $pop = Poppler-Bin
    if (-not $pop) { return }
    # nel PATH prima di TeX Live
    $parts = [Environment]::GetEnvironmentVariable('Path', 'User') -split ';' | Where-Object { $_ -and ($_.TrimEnd('\') -ne $pop.TrimEnd('\')) }
    [Environment]::SetEnvironmentVariable('Path', ((@($pop) + $parts) -join ';'), 'User')
}

$Programs = [ordered]@{
    git     = @{ Name = 'Git (version control)'; Where = "$env:ProgramFiles\Git"; Ok = { Have git }; Install = { Winget 'Git.Git' } }
    tex     = @{ Name = 'TeX Live, con i pacchetti LaTeX che servono'; Where = (Tex-Root); Ok = { (Have pdflatex) -and -not (Tex-Missing) }; Install = { Install-TeX } }
    poppler = @{ Name = 'Poppler (pagine dei PDF)'; Where = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages, e nel PATH del tuo utente"; Ok = { Pdftoppm-Ok }; Install = { Install-Poppler } }
    pandoc  = @{ Name = 'pandoc (legge i .docx, .odt, .rtf)'; Where = "$env:LOCALAPPDATA\Pandoc"; Ok = { Have pandoc }; Install = { Winget 'JohnMacFarlane.Pandoc' } }
    claude  = @{ Name = 'Claude Code (l''agente)'; Where = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages"; Ok = { Have claude }; Install = { Winget 'Anthropic.ClaudeCode' } }
}

# Un controllo che si rompe vale «manca»: non deve fermare quelli che vengono dopo
function Present($p) { try { [bool](& $p.Ok) } catch { $false } }

if ($Elenca -or $Installa) {
    [Console]::OutputEncoding = New-Object Text.UTF8Encoding $false
    Refresh-Path
}
if ($Elenca) {
    foreach ($key in $Programs.Keys) { [Console]::WriteLine("$key|$([int](Present $Programs[$key]))|$($Programs[$key].Name)") }
}
if ($Installa) {
    $keys = @($Installa -split '[ ,]+' | Where-Object { $Programs.Contains($_) })
    $Share.Of = [Math]::Max(1, $keys.Count)
    foreach ($key in $keys) {
        $p = $Programs[$key]
        $Share.Name = $p.Name
        if (-not (Present $p)) {
            Tell 0 $p.Name
            try { & $p.Install } catch { [Console]::WriteLine("$_") }
            Refresh-Path
            if (-not (Present $p)) { [Console]::WriteLine("!!$($p.Name)") }
        }
        $Share.Done++
        Tell 0 $p.Name
    }
}
