; Fae's installer (Inno Setup 6). Made by tools/release/package.py from a finished release build:
;   ISCC /DBuild=<build dir> /DVersion=<x.y.z> /O<output dir> installer.iss
; For the current Windows account only: no administrator rights, no service, nothing started with Windows.
; The profile lives next to fae.exe, as in a folder built from the sources: an update replaces the program's files
; and leaves the profile alone; uninstalling keeps it unless the person says otherwise.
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

[UninstallRun]
; Leaves the registration alone when it belongs to another copy of Fae.
Filename: "{app}\fae.exe"; Parameters: "--unregister-default"; Flags: runhidden waituntilterminated; RunOnceId: "unregister"

[Code]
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
  if CurStep <> ssPostInstall then Exit;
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
