; Il Setup di Texfix per Windows: lo crea «build.cmd setup» (Inno Setup 6) in build\Texfix-Setup.exe, con Texfix già compilato.
; La prima volta installa; se Texfix c'è già propone di aggiornarlo, ripararlo o disinstallarlo. I programmi che Texfix usa
; li controlla e li installa programmi.ps1. Senza finestre: /VERYSILENT, con /PROGRAMMI="tex git" per installare anche quelli.
#ifndef Version
  #error Si lancia con build.cmd setup
#endif
#define Id "{8C0B7F1E-5B0D-4C36-9B1C-6E2A7D41F3A9}"

[Setup]
AppId={{#Id}
AppName=Texfix
AppVersion={#Version}
AppVerName=Texfix {#Version}
AppPublisher=Texfix
AppPublisherURL=https://github.com/cheeeccooo/texfix
AppUpdatesURL=https://github.com/cheeeccooo/texfix/releases/latest
VersionInfoVersion={#Version}
; nell'utente, senza diritti di amministratore
PrivilegesRequired=lowest
DefaultDirName={autopf}\Texfix
DisableDirPage=auto
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
; il nome che Texfix tiene finché è aperto (main.cpp): così non si aggiorna e non si disinstalla mentre ci si lavora
AppMutex=Texfix-aperto
WizardStyle=modern
SetupIconFile=icone\texfix.ico
Compression=lzma2/max
SolidCompression=yes
SourceDir=..
OutputDir=build
OutputBaseFilename=Texfix-Setup
UninstallDisplayName=Texfix
UninstallDisplayIcon={app}\Texfix.exe

[Languages]
Name: "it"; MessagesFile: "compiler:Languages\Italian.isl"

[Messages]
WizardSelectTasks=Icone
SelectTasksDesc=Dove vuoi trovare Texfix?
SelectTasksLabel2=Scegli dove mettere un'icona, poi seleziona "Avanti". Se le togli tutte e due, Texfix si apre dalla sua cartella.
FinishedLabel=Texfix è installato.%n%nSe non l'hai mai fatto, apri un terminale e lancia «claude» una volta: serve per l'accesso dell'agente.
FinishedLabelNoIcons=Texfix è installato.%n%nSe non l'hai mai fatto, apri un terminale e lancia «claude» una volta: serve per l'accesso dell'agente.

[Tasks]
Name: "desktop"; Description: "Aggiungi un'icona sul &desktop"
Name: "start"; Description: "Aggiungi al menu &Start"; Flags: unchecked

[InstallDelete]
; una scelta tolta aggiornando toglie anche il collegamento di prima
Type: files; Name: "{autodesktop}\Texfix.lnk"; Tasks: not desktop
Type: files; Name: "{autoprograms}\Texfix.lnk"; Tasks: not start

[Files]
Source: "build\Release\*"; DestDir: "{app}"; Excludes: "texfix_*.exe,*.pdb,*.ilk"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Crt}\*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "installer\programmi.ps1"; Flags: dontcopy

[Icons]
Name: "{autodesktop}\Texfix"; Filename: "{app}\Texfix.exe"; Tasks: desktop
Name: "{autoprograms}\Texfix"; Filename: "{app}\Texfix.exe"; Tasks: start

[Run]
Filename: "{app}\Texfix.exe"; Description: "Apri Texfix"; Flags: nowait postinstall skipifsilent

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#Id}_is1';

var
  ChoicePage, ProgramsPage: TInputOptionWizardPage;
  Working: TOutputProgressWizardPage;
  TimeLabel: TNewStaticText;
  Keys, Lines: TStringList;       { le chiavi dei programmi, nell'ordine della pagina; le righe di programmi.ps1 }
  Failed: String;
  Leaving: Boolean;
  Began: DWORD;

function GetTickCount: DWORD; external 'GetTickCount@kernel32.dll stdcall';

{ ---- quanto manca ---- }
function InWords(Seconds: Integer): String;
begin
  if Seconds < 5 then Result := 'mancano pochi secondi'
  else if Seconds < 60 then Result := Format('mancano circa %d secondi', [((Seconds + 4) div 5) * 5])
  else if Seconds < 90 then Result := 'manca circa 1 minuto'
  else Result := Format('mancano circa %d minuti', [(Seconds + 30) div 60]);
end;

procedure CurInstallProgressChanged(CurProgress, MaxProgress: Integer);
var
  Part: Extended;
  Spent: DWORD;
  Text: String;
begin
  if MaxProgress <= 0 then Exit;
  if Began = 0 then Began := GetTickCount;
  Part := 1.0 * CurProgress / MaxProgress;
  Text := IntToStr(Round(100 * Part)) + '%';
  Spent := GetTickCount - Began;
  if (Spent > 1000) and (Part > 0.05) and (Part < 1) then      { prima la stima non dice niente }
    Text := Text + ', ' + InWords(Round(Spent / 1000 * (1 - Part) / Part));
  TimeLabel.Caption := Text;
end;

{ ---- i programmi che Texfix usa ---- }
procedure OnLine(const S: String; const Error, FirstLine: Boolean);
var
  Rest, Percent, What: String;
  P: Integer;
begin
  Log(S);
  if Copy(S, 1, 2) = '!!' then
    Failed := Failed + #13#10 + '  - ' + Copy(S, 3, Length(S))
  else if Copy(S, 1, 2) = '@@' then begin
    Rest := Copy(S, 3, Length(S));
    P := Pos('|', Rest); Percent := Copy(Rest, 1, P - 1); Delete(Rest, 1, P);
    P := Pos('|', Rest); What := Copy(Rest, 1, P - 1); Delete(Rest, 1, P);
    if Rest <> '' then Rest := ', ' + InWords(StrToIntDef(Rest, 0)) + ' per questo programma';
    Working.SetText(What, Percent + '%' + Rest);
    Working.SetProgress(StrToIntDef(Percent, 0), 100);
  end else if not Error then
    Lines.Add(S);
end;

procedure RunPrograms(Arguments: String);
var
  Code: Integer;
begin
  Lines.Clear;
  Failed := '';
  ExtractTemporaryFile('programmi.ps1');
  if not ExecAndLogOutput(ExpandConstant('{sys}\WindowsPowerShell\v1.0\powershell.exe'),
      '-NoProfile -ExecutionPolicy Bypass -File "' + ExpandConstant('{tmp}\programmi.ps1') + '" ' + Arguments,
      '', SW_HIDE, ewWaitUntilTerminated, Code, @OnLine) or (Code <> 0) then
    Log('programmi.ps1 non riuscito: ' + IntToStr(Code));
end;

function MissingPrograms: Boolean;
var
  I, P: Integer;
  Line, Key: String;
  Present: Boolean;
begin
  Result := False;
  Working.SetText('Controllo quali programmi ci sono già…', '');
  Working.SetProgress(0, 0);
  Working.Show;
  try
    RunPrograms('-Elenca');
  finally
    Working.Hide;
  end;
  Keys.Clear;
  ProgramsPage.CheckListBox.Items.Clear;
  for I := 0 to Lines.Count - 1 do begin
    Line := Lines[I];
    P := Pos('|', Line);
    if (P = 0) or (Copy(Line, P + 2, 1) <> '|') or (Pos(Copy(Line, P + 1, 1), '01') = 0) then Continue;      { un errore di PowerShell non è un programma }
    Key := Copy(Line, 1, P - 1);
    Present := Copy(Line, P + 1, 1) = '1';
    Delete(Line, 1, P + 2);
    if Present then Line := Line + ': c''è già' else Result := True;
    ProgramsPage.Add(Line);
    Keys.Add(Key);
    ProgramsPage.Values[Keys.Count - 1] := not Present;
    ProgramsPage.CheckListBox.ItemEnabled[Keys.Count - 1] := not Present;
  end;
end;

function Wanted(Names: Boolean): String;
var
  I: Integer;
begin
  Result := '';
  for I := 0 to Keys.Count - 1 do
    if ProgramsPage.Values[I] then
      if Names then Result := Result + '      ' + ProgramsPage.CheckListBox.ItemCaption[I] + #13#10
      else Result := Result + ' ' + Keys[I];
  if not Names then Result := Trim(Result);
end;

{ ---- la finestra ---- }
procedure InitializeWizard;
var
  Before, First: String;
  Old, New: Int64;
begin
  Keys := TStringList.Create;
  Lines := TStringList.Create;
  if RegQueryStringValue(HKA, UninstallKey, 'DisplayVersion', Before) then begin
    First := 'Aggiorna alla versione {#Version}';
    if StrToVersion(Before, Old) and StrToVersion('{#Version}', New) then begin
      if ComparePackedVersion(Old, New) = 0 then First := 'Ripara: rimette i file di Texfix com''erano';
      if ComparePackedVersion(Old, New) > 0 then First := 'Torna alla versione {#Version}, più vecchia di quella installata';
    end;
    ChoicePage := CreateInputOptionPage(wpWelcome, 'Texfix è già installato', 'C''è la versione ' + Before + '. Che cosa vuoi fare?',
      'I tuoi progetti e le tue preferenze restano dove sono.', True, False);
    ChoicePage.Add(First);
    ChoicePage.Add('Disinstalla Texfix');
    ChoicePage.Values[0] := True;
  end;
  ProgramsPage := CreateInputOptionPage(wpSelectTasks, 'Programmi che Texfix usa', 'Alcuni mancano: quali installo?',
    'Senza TeX i documenti non si compilano; senza Claude Code l''agente non lavora. Gli altri servono solo per ciò che è scritto accanto. ' +
    'TeX può richiedere parecchi minuti.', False, False);
  Working := CreateOutputProgressPage('Programmi che Texfix usa', 'Ci può volere un po'': la finestra si aggiorna da sé.');
  TimeLabel := TNewStaticText.Create(WizardForm);
  TimeLabel.Parent := WizardForm.InstallingPage;
  TimeLabel.Top := WizardForm.ProgressGauge.Top + WizardForm.ProgressGauge.Height + ScaleY(8);
end;

function Writable(Dir: String): Boolean;
var
  Existing, Probe: String;
begin
  Existing := Dir;
  while not DirExists(Existing) and (ExtractFileDir(Existing) <> Existing) do Existing := ExtractFileDir(Existing);
  Probe := GenerateUniqueName(Existing, '.tmp');
  Result := CreateDir(Probe) and RemoveDir(Probe);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Command: String;
  Code: Integer;
begin
  Result := True;
  if WizardSilent then Exit;
  if (ChoicePage <> nil) and (CurPageID = ChoicePage.ID) and ChoicePage.Values[1] then begin
    Result := False;
    if RegQueryStringValue(HKA, UninstallKey, 'UninstallString', Command)
        and Exec(RemoveQuotes(Command), '', '', SW_SHOW, ewNoWait, Code) then begin
      Leaving := True;
      WizardForm.Close;
    end else
      MsgBox('Non riesco ad aprire la disinstallazione: prova da Impostazioni, App installate.', mbError, MB_OK);
  end else if (CurPageID = wpSelectDir) and not Writable(WizardDirValue) then begin
    Result := False;
    MsgBox('In questa cartella non posso scrivere. Scegline un''altra, oppure chiudi e riapri il Setup con «Esegui come amministratore».', mbError, MB_OK);
  end else if CurPageID = wpSelectTasks then
    MissingPrograms;
end;

procedure CancelButtonClick(CurPageID: Integer; var Cancel, Confirm: Boolean);
begin
  if Leaving then Confirm := False;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
var
  I: Integer;
begin
  Result := False;
  if PageID = ProgramsPage.ID then begin
    Result := True;
    for I := 0 to Keys.Count - 1 do
      if ProgramsPage.CheckListBox.ItemEnabled[I] then Result := False;
  end;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo, MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := MemoDirInfo;
  if MemoTasksInfo <> '' then Result := Result + NewLine + NewLine + MemoTasksInfo;
  if Wanted(True) <> '' then Result := Result + NewLine + NewLine + 'Programmi da installare:' + NewLine + Wanted(True);
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  What: String;
begin
  if CurStep <> ssPostInstall then Exit;
  if WizardSilent then What := ExpandConstant('{param:PROGRAMMI|}') else What := Wanted(False);
  if What = '' then Exit;
  Working.SetText('Comincio…', '');
  Working.SetProgress(0, 100);
  Working.Show;
  try
    RunPrograms('-Installa "' + What + '"');
  finally
    Working.Hide;
  end;
  if Failed <> '' then
    SuppressibleMsgBox('Texfix è installato, ma questi programmi no:' + Failed + #13#10#13#10 +
      'Rilancia il Setup per riprovare, o installali a mano.', mbError, MB_OK, IDOK);
end;

{ ---- la disinstallazione: i progetti mai, preferenze e libreria solo se lo si chiede ---- }
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Data: String;
begin
  Data := ExpandConstant('{userappdata}\Texfix\Texfix (nuovo)');
  if (CurUninstallStep = usPostUninstall) and not UninstallSilent and DirExists(Data) then
    if MsgBox('Cancello anche le preferenze e la tua libreria di stili e profili?' + #13#10 + 'Non si recuperano. I tuoi progetti restano in ogni caso.',
        mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then begin
      DelTree(Data, True, True, True);
      RemoveDir(ExpandConstant('{userappdata}\Texfix'));
    end;
end;
