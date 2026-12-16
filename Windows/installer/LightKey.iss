; LightKey for Windows installer (Inno Setup 6). Per-user, no admin prompt, so the app can update itself.
;   iscc /DVersion=1.0.14 /DArch=x64 /DSrc=..\build\App LightKey.iss
#ifndef Version
  #define Version "0.0.0"
#endif
#ifndef Arch
  #define Arch "x64"
#endif
#ifndef Src
  #define Src "..\build\App"
#endif

[Setup]
AppId={{7E2B5C1A-9D3F-4C7B-8E61-4C1D9A7B2E5F}
AppName=LightKey
AppVersion={#Version}
AppVerName=LightKey {#Version}
AppPublisher=Typing Technology Company Limited
AppPublisherURL=https://lightkey.app
AppSupportURL=https://lightkey.app/faq
AppUpdatesURL=https://lightkey.app/download
VersionInfoVersion={#Version}
DefaultDirName={localappdata}\Programs\LightKey
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=.\out
OutputBaseFilename=LightKey-{#Version}-{#Arch}-Setup
SetupIconFile=..\App\LightKey.ico
UninstallDisplayIcon={app}\LightKey.exe
UninstallDisplayName=LightKey
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=LightKey.exe
RestartApplications=no
#if Arch == "arm64"
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#else
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#endif

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"

[Messages]
; the few screens people see, in Vietnamese like the app
WelcomeLabel1=Cài đặt LightKey
WelcomeLabel2=LightKey {#Version} sẽ được cài cho tài khoản của bạn, không cần quyền quản trị.%n%nBấm Next để tiếp tục.
FinishedHeadingLabel=Đã cài xong LightKey
FinishedLabel=LightKey nằm ở khay hệ thống (góc dưới bên phải). Bấm Alt+Z để chuyển Anh/Việt.
ConfirmUninstall=Gỡ LightKey khỏi máy?

[Files]
Source: "{#Src}\LightKey.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\LightKey"; Filename: "{app}\LightKey.exe"

[Registry]
; the app's own "Mở LightKey khi đăng nhập" entry goes away with the app
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueName: "LightKey"; Flags: uninsdeletevalue dontcreatekey

[Run]
Filename: "{app}\LightKey.exe"; Description: "Mở LightKey"; Flags: nowait postinstall skipifsilent
; a self-update (LightKey runs the installer silently with /RELAUNCH=1) brings the app back
Filename: "{app}\LightKey.exe"; Flags: nowait; Check: ShouldRelaunch

[UninstallRun]
Filename: "{sys}\taskkill.exe"; Parameters: "/IM LightKey.exe /F"; Flags: runhidden; RunOnceId: "KillLightKey"

[Code]
function ShouldRelaunch: Boolean;
begin
  Result := ExpandConstant('{param:RELAUNCH|0}') = '1';
end;
