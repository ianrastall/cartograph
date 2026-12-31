; Installs Cartograph for the current user. Made by build.ps1, which supplies Version and Payload.
; With /DTest it has a name and identity of its own and keeps its shortcut in its own folder,
; so that a trial never touches the real one or the Start menu.
#ifdef Test
  #define Name "Cartograph Test"
  #define Id "5C1D0C6E-3B0E-4C0B-9B57-6E4C6D1D2F90"
  #define Model "Oberon.Cartograph.Test"
  #define Former "Oberon.Cartograph.C17.Test"
  #define Start "{app}\start"
#else
  #define Name "Cartograph"
  #define Id "E2A4B7D3-91C6-4F0E-8D35-0A7C2B9F6E14"
  #define Model "Oberon.Cartograph"
  #define Former "Oberon.Cartograph.C17"
  #define Start "{userprograms}"
#endif

[Setup]
; The AppId never changes, so that a new version updates the one that is there.
AppId={{{#Id}}
AppName={#Name}
AppVersion={#Version}
AppVerName={#Name} {#Version}
AppPublisher=Oberon
VersionInfoVersion={#Version}
UninstallDisplayName={#Name}
UninstallDisplayIcon={app}\Cartograph.exe
DefaultDirName={localappdata}\Programs\{#Name}
DisableProgramGroupPage=yes
DisableDirPage=auto
DisableReadyPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputBaseFilename={#StringChange(Name, " ", "")}Setup
SetupIconFile=..\app\AppIcon.ico
WizardStyle=modern dark windows11
; The program holds this while it is open. Setup and removal ask to close it first.
AppMutex={#Model},{#Former}
CloseApplications=no
SolidCompression=yes
Compression=lzma2/max

; What an earlier version had and this one has not
[InstallDelete]
Type: filesandordirs; Name: "{app}\atlas"
Type: filesandordirs; Name: "{app}\licences"

[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{#Start}\{#Name}"; Filename: "{app}\Cartograph.exe"; WorkingDir: "{app}"; AppUserModelID: "{#Model}"; Comment: "Atlas and geography practice"

[Run]
Filename: "{app}\Cartograph.exe"; Description: "Open {#Name}"; Flags: postinstall nowait skipifsilent

; Settings stay in %LOCALAPPDATA%\Cartograph when the program is removed.

[Code]
const
  Listed = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\';
  Own = '{{#Id}}_is1';

function Removed(Which: String): Boolean;
var
  Program_: String;
  Code, I: Integer;
begin
  Result := True;
  if not RegQueryStringValue(HKCU, Listed + Which, 'UninstallString', Program_) then exit;
  Program_ := RemoveQuotes(Program_);
  if not FileExists(Program_) then exit;
  Exec(Program_, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, Code);
  { It ends a moment before its own file is gone. }
  for I := 1 to 100 do
    if FileExists(Program_) then Sleep(100);
  Result := not RegKeyExists(HKCU, Listed + Which);
end;

{ Up to 0.2.1 the program was called "Cartograph C17", and so was its folder. }
procedure InitializeWizard;
var
  Folder: String;
begin
  Folder := ExtractFileName(RemoveBackslash(WizardForm.DirEdit.Text));
  if StringChangeEx(Folder, 'Cartograph C17', 'Cartograph', True) > 0 then
    WizardForm.DirEdit.Text := AddBackslash(ExtractFileDir(RemoveBackslash(WizardForm.DirEdit.Text))) + Folder;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Called: String;
begin
  Result := '';
  if RegQueryStringValue(HKCU, Listed + Own, 'DisplayName', Called) and (Pos(' C17', Called) > 0) and not Removed(Own) then
    Result := 'The earlier version could not be removed. Please remove it under Installed apps in Windows Settings, then try again.';
end;
