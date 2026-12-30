; Installs Cartograph C17 for the current user. Made by build.ps1, which supplies Version and Payload.
; With /DTest it has a name and identity of its own and keeps its shortcut in its own folder,
; so that a trial never touches the real one or the Start menu.
#ifdef Test
  #define Name "Cartograph C17 Test"
  #define Id "5C1D0C6E-3B0E-4C0B-9B57-6E4C6D1D2F90"
  #define Model "Oberon.Cartograph.C17.Test"
  #define Start "{app}\start"
#else
  #define Name "Cartograph C17"
  #define Id "E2A4B7D3-91C6-4F0E-8D35-0A7C2B9F6E14"
  #define Model "Oberon.Cartograph.C17"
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
UninstallDisplayIcon={app}\CartographC17.exe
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
AppMutex={#Model}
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
Name: "{#Start}\{#Name}"; Filename: "{app}\CartographC17.exe"; WorkingDir: "{app}"; AppUserModelID: "{#Model}"; Comment: "Atlas and geography practice"

[Run]
Filename: "{app}\CartographC17.exe"; Description: "Open {#Name}"; Flags: postinstall nowait skipifsilent

; Settings stay in %LOCALAPPDATA%\Cartograph C17 when the program is removed.
