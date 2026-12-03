; Inno Setup script for the Meniscus Audio plug-ins (VST3 + Standalone, 64-bit).
;   ISCC /DAppVersion=1.0.0 /DArtefacts=<...\Quicksilver_artefacts\Release> /DOutDir=<dir> quicksilver.iss
;   ISCC /DProduct=Amalgam /DProductGuid=<guid> /DArtefacts=<...\Amalgam_artefacts\Release> ... quicksilver.iss
#ifndef Product
  #define Product "Quicksilver"
#endif
#ifndef ProductGuid
  #define ProductGuid "6E0B5D0C-6A0B-4D0E-9C55-51C7A1D0F2B7"
#endif
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef Artefacts
  #define Artefacts "..\..\build\Quicksilver_artefacts\Release"
#endif
#ifndef OutDir
  #define OutDir "..\..\dist"
#endif

[Setup]
AppId={{{#ProductGuid}}
AppName={#Product}
AppVersion={#AppVersion}
AppPublisher=Meniscus Audio
DefaultDirName={autopf}\Meniscus Audio\{#Product}
DefaultGroupName=Meniscus Audio
DisableProgramGroupPage=yes
DisableDirPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#OutDir}
OutputBaseFilename={#Product}-{#AppVersion}-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#Product}

[Types]
Name: "full"; Description: "VST3 plug-in and standalone app"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plug-in (Common Files\VST3)"; Types: full custom
Name: "standalone"; Description: "Standalone application"; Types: full

[Files]
Source: "{#Artefacts}\VST3\{#Product}.vst3\*"; DestDir: "{commoncf64}\VST3\{#Product}.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Artefacts}\Standalone\{#Product}.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion

[Icons]
Name: "{group}\{#Product}"; Filename: "{app}\{#Product}.exe"; Components: standalone

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\{#Product}.vst3"
