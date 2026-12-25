; Fae's installer (Inno Setup 6). Made by tools/release/package.py from a finished release build:
;   ISCC /DBuild=<build dir> /DVersion=<x.y.z> /O<output dir> installer.iss
; For the current Windows account only: no administrator rights, no service, nothing started with Windows.
; The profile lives next to fae.exe, as in a folder built from the sources: an update replaces the program's files
; and leaves the profile alone; uninstalling keeps it unless the person says otherwise.
; /FAEUPDATE=<folder>: started by Fae itself as it closes (src/self-update-host.h). It waits for Fae to be gone, closes
; nothing, and opens Fae again when a command line was left in updates\reopen.txt, whether the update went well or not.
#ifndef Build
  #error Build is missing: use tools/release/package.py
#endif

[Setup]
AppId={{7D0B6B1E-5C0E-4C53-9B6B-FAE0B7A3D251}
AppName=Fae
AppVersion={#Version}
AppVerName=Fae {#Version}
AppPublisher=peredchicago
AppPublisherURL=https://github.com/peredchicago/fae
AppSupportURL=https://github.com/peredchicago/fae/issues
AppUpdatesURL=https://github.com/peredchicago/fae/releases
VersionInfoVersion={#Version}.0
PrivilegesRequired=lowest
DefaultDirName={localappdata}\Programs\Fae
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputBaseFilename=Fae-Setup
SetupIconFile=..\..\src\icons\browser-live.ico
UninstallDisplayIcon={app}\fae.exe
UninstallDisplayName=Fae
WizardStyle=modern dynamic
WizardImageFile=wizard.png
WizardImageFileDynamicDark=wizard.png
WizardSmallImageFile=wizard-small.png
WizardSmallImageFileDynamicDark=wizard-small.png
Compression=lzma2/max
SolidCompression=yes
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
en.FaeRunning=Fae is open. Close it, then try again.
fr.FaeRunning=Fae est ouvert. Fermez-le, puis réessayez.
en.DeleteProfile=Also delete your bookmarks, history, passwords and settings?%n%nThey are in %1.%nChoose No to find them again if you reinstall Fae.
fr.DeleteProfile=Supprimer aussi vos favoris, votre historique, vos mots de passe et vos réglages ?%n%nIls sont dans %1.%nChoisissez Non pour les retrouver si vous réinstallez Fae.
en.ProfileLeft=Some of your data could not be deleted: a program is still using it. Delete this folder yourself:%n%n%1
fr.ProfileLeft=Une partie de vos données n'a pas pu être supprimée : un programme l'utilise encore. Supprimez vous-même ce dossier :%n%n%1

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[InstallDelete]
; Files a new version no longer has. Only over an earlier install.
Type: filesandordirs; Name: "{app}\assets"; Check: Installed

[Files]
Source: "{#Build}\fae.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Build}\WebView2Loader.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Build}\version.json"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Build}\*-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Build}\*-NOTICE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Build}\assets\*"; DestDir: "{app}\assets"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{userprograms}\{code:LinkName}"; Filename: "{app}\fae.exe"; WorkingDir: "{app}"; AppUserModelID: "Fae.browser"
Name: "{userdesktop}\{code:LinkName}"; Filename: "{app}\fae.exe"; WorkingDir: "{app}"; AppUserModelID: "Fae.browser"; Tasks: desktopicon

[Run]
; Fae among the browsers Windows offers. The default browser itself is never changed: only the person can do that.
Filename: "{app}\fae.exe"; Parameters: "--register-default"; Flags: runhidden waituntilterminated; Check: MayRegister
Filename: "{app}\fae.exe"; Description: "{cm:LaunchProgram,Fae}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{app}\updates"

[UninstallRun]
; Leaves the registration alone when it belongs to another copy of Fae.
Filename: "{app}\fae.exe"; Parameters: "--unregister-default"; Flags: runhidden waituntilterminated; RunOnceId: "unregister"

[Code]
function CreateMutexW(Security: LongWord; Owner: LongBool; Name: String): THandle; external 'CreateMutexW@kernel32.dll stdcall';
function CloseHandle(Handle: THandle): LongBool; external 'CloseHandle@kernel32.dll stdcall';

var
  Installing: THandle;
  Kept: String;   { where the version being replaced waits, until the new one is whole }

function UpdatedFolder: String;
begin
  Result := RemoveQuotes(ExpandConstant('{param:FAEUPDATE|}'));
end;

function InitializeSetup: Boolean;
begin
  Result := True;
  if UpdatedFolder <> '' then Installing := CreateMutexW(0, False, 'Local\Fae.Installing');
end;

{ The program files as they are, moved or copied to updates\old: Inno does not give back what it replaced or deleted.
  assets\ moves last and in one go: a file in use there stops everything before anything has changed. }
procedure CopyAll(Mask, Source, Target: String);
var
  Found: TFindRec;
begin
  if not FindFirst(Source + '\' + Mask, Found) then Exit;
  try
    repeat
      if (Found.Attributes and FILE_ATTRIBUTE_DIRECTORY) = 0 then
        if not CopyFile(Source + '\' + Found.Name, Target + '\' + Found.Name, False) then Log('Not copied: ' + Found.Name);
    until not FindNext(Found);
  finally
    FindClose(Found);
  end;
end;

procedure CopyProgram(Source, Target: String);
begin
  CopyAll('*-LICENSE.txt', Source, Target);
  CopyAll('*-NOTICE.txt', Source, Target);
  CopyAll('WebView2Loader.dll', Source, Target);
  CopyAll('version.json', Source, Target);
  CopyAll('fae.exe', Source, Target);
end;

function Moved(Source, Target: String): Boolean;
var
  Tries: Integer;
begin
  Result := False;
  for Tries := 1 to 20 do
  begin
    Result := RenameFile(Source, Target);
    if Result then Exit;
    Sleep(250);
  end;
end;

function KeepOld(App: String): Boolean;
var
  Old: String;
begin
  Result := True;
  Old := App + '\updates\old';
  { Still there: an update was cut short (power). That one is the whole version, not what the cut left behind. }
  if not (DirExists(Old + '\assets') and FileExists(Old + '\fae.exe')) then
  begin
    if not FileExists(App + '\fae.exe') or not DirExists(App + '\assets') then Exit;
    DelTree(Old, True, True, True);
    Result := ForceDirectories(Old);
    if Result then CopyProgram(App, Old);
    Result := Result and FileExists(Old + '\fae.exe') and FileExists(Old + '\WebView2Loader.dll') and FileExists(Old + '\version.json');
    Result := Result and SaveStringToFile(App + '\updates\installing', '', False) and Moved(App + '\assets', Old + '\assets');
    if not Result then
    begin
      DeleteFile(App + '\updates\installing');
      DelTree(Old, True, True, True);
      Exit;
    end;
  end;
  SaveStringToFile(App + '\updates\installing', '', False);
  Kept := Old;
end;

procedure DropOld(App: String);
begin
  DeleteFile(App + '\updates\installing');
  DelTree(Kept, True, True, True);
  Kept := '';
end;

procedure GiveBackOld;
var
  App: String;
begin
  if Kept = '' then Exit;
  App := ExtractFileDir(ExtractFileDir(Kept));
  Log('The new version did not go in: the former one is put back');
  DelTree(App + '\assets', True, True, True);
  if not Moved(Kept + '\assets', App + '\assets') then
  begin
    Log('assets could not be put back');
    Exit;
  end;
  CopyProgram(Kept, App);
  DropOld(App);
end;

{ The mutex goes first: a Fae opened from here on starts by itself, one opened before has left its command line. }
procedure DeinitializeSetup;
var
  Code: Integer;
begin
  GiveBackOld;
  if UpdatedFolder = '' then Exit;
  if Installing <> 0 then CloseHandle(Installing);
  if FileExists(UpdatedFolder + '\updates\reopen.txt') then
    Exec(UpdatedFolder + '\fae.exe', '--after-update', UpdatedFolder, SW_SHOWNORMAL, ewNoWait, Code);
end;

function Installed: Boolean;
begin
  Result := FileExists(ExpandConstant('{app}\unins000.exe'));
end;

{ A copy built from the sources keeps its own Start menu link and its place among the browsers. }
function LinkName(Param: String): String;
var
  Link, Target: String;
  Shell: Variant;
begin
  Result := 'Fae';
  Link := ExpandConstant('{userprograms}\Fae.lnk');
  if not FileExists(Link) then Exit;
  try
    Shell := CreateOleObject('WScript.Shell');
    Target := Shell.CreateShortcut(Link).TargetPath;
    if FileExists(Target) and (CompareText(Target, ExpandConstant('{app}\fae.exe')) <> 0) then Result := 'Fae (installed)';
  except
    Log('Start menu link not readable: ' + GetExceptionMessage);
  end;
end;

function MayRegister: Boolean;
var
  Command, Mine: String;
begin
  Mine := '"' + ExpandConstant('{app}\fae.exe') + '"';
  Result := not RegQueryStringValue(HKCU, 'Software\Clients\StartMenuInternet\Fae.browser\shell\open\command', '', Command)
    or (CompareText(Command, Mine) = 0) or not FileExists(RemoveQuotes(Command));
end;

{ First install: Fae opens in the language of this installer. A language already chosen is kept. }
procedure CurStepChanged(CurStep: TSetupStep);
var
  Path: String;
begin
  { By hand, with a file in use, Windows' own retry box takes over; by itself, nothing has changed yet: Fae goes on as it was. }
  if (CurStep = ssInstall) and not KeepOld(ExpandConstant('{app}')) and (UpdatedFolder <> '') then Abort;
  if CurStep <> ssPostInstall then Exit;
  if Kept <> '' then DropOld(ExpandConstant('{app}'));
  Path := ExpandConstant('{app}\ui-language');
  if not FileExists(Path) then
    SaveStringToFile(Path, 'browser-ui-language 1' + #10 + 'language=' + ActiveLanguage + #10, False);
end;

{ A running program cannot be opened for writing. }
function FaeOpen: Boolean;
var
  F: TFileStream;
begin
  Result := False;
  if not FileExists(ExpandConstant('{app}\fae.exe')) then Exit;
  try
    F := TFileStream.Create(ExpandConstant('{app}\fae.exe'), fmOpenReadWrite or fmShareDenyNone);
    F.Free;
  except
    Result := True;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Tries: Integer;
begin
  Result := '';
  if UpdatedFolder = '' then Exit;
  for Tries := 1 to 300 do
  begin
    if not FaeOpen then Exit;
    Sleep(200);
  end;
  Result := CustomMessage('FaeRunning');
end;

function InitializeUninstall: Boolean;
begin
  Result := True;
  while Result and FaeOpen do
    Result := SuppressibleMsgBox(CustomMessage('FaeRunning'), mbError, MB_RETRYCANCEL, IDCANCEL) = IDRETRY;
end;

{ Only the usual folder is ever emptied: a folder chosen on the command line may hold something else. }
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  App: String;
  Tries: Integer;
begin
  App := ExpandConstant('{app}');
  if (CurUninstallStep <> usPostUninstall) or not DirExists(App) then Exit;
  if CompareText(App, ExpandConstant('{localappdata}\Programs\Fae')) <> 0 then Exit;
  if SuppressibleMsgBox(FmtMessage(CustomMessage('DeleteProfile'), [App]), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) <> IDYES then Exit;
  { The engine holds its files for a moment after Fae closes. }
  for Tries := 1 to 40 do
  begin
    DelTree(App, True, True, True);
    if not DirExists(App) then Exit;
    Sleep(500);
  end;
  SuppressibleMsgBox(FmtMessage(CustomMessage('ProfileLeft'), [App]), mbError, MB_OK, IDOK);
end;
