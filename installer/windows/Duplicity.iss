; Duplicity Windows installer (Inno Setup 6)
; The CI passes /DBuildRoot=... (application folder) and /DRedist=... (WebView2 bootstrapper).

#define MyAppName "Duplicity"
#define MyAppVersion "0.1.0"
#define MyAppPublisher "Altar of Wisdom"
#ifndef BuildRoot
  #define BuildRoot "..\..\build\Duplicity_artefacts\Release"
#endif
#ifndef Redist
  #define Redist "..\..\build\deps"
#endif

[Setup]
AppId={{76FE9D43-3155-4D0A-8B97-DB56F3C075F3}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\Altar of Wisdom\Duplicity
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=.
OutputBaseFilename=Duplicity-V{#MyAppVersion}-Win64-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Files]
Source: "{#BuildRoot}\Duplicity.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildRoot}\duplicity-worker.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\THIRD_PARTY_LICENSES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Redist}\MicrosoftEdgeWebview2Setup.exe"; DestDir: "{tmp}"; Flags: deleteafterinstall

[Icons]
Name: "{autoprograms}\Duplicity"; Filename: "{app}\Duplicity.exe"

[Run]
; The interface needs the WebView2 runtime: install it when it is missing.
Filename: "{tmp}\MicrosoftEdgeWebview2Setup.exe"; Parameters: "/silent /install"; StatusMsg: "Installing Microsoft Edge WebView2..."; Check: not HasWebView2
Filename: "{app}\Duplicity.exe"; Description: "Launch Duplicity"; Flags: nowait postinstall skipifsilent

[Code]
function HasWebView2: Boolean;
var
  Version: String;
  Key: String;
begin
  Key := 'Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}';
  Result := (RegQueryStringValue(HKLM, 'SOFTWARE\WOW6432Node\' + Key, 'pv', Version)
             or RegQueryStringValue(HKCU, 'Software\' + Key, 'pv', Version))
            and (Version <> '') and (Version <> '0.0.0.0');
end;
