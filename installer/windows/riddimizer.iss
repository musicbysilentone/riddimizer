; Inno Setup script for RIDDIMIZER (VST3, 64-bit)
; Build: ISCC.exe /DAppVersion=1.0.0 /DVst3Dir=path\to\RIDDIMIZER.vst3 /Odist riddimizer.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef Vst3Dir
  #define Vst3Dir "..\..\build\Riddimizer_artefacts\Release\VST3\RIDDIMIZER.vst3"
#endif
#ifndef Sq4Dir
  #define Sq4Dir "..\..\build\RiddimizerSQ4_artefacts\Release\VST3\RIDDIMIZER SQ4.vst3"
#endif

[Setup]
AppId={{6C1E0E52-8B7A-4F0E-9A3D-52D1D2A7F0B1}
AppName=RIDDIMIZER
AppVersion={#AppVersion}
AppPublisher=Silent One
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputBaseFilename=RIDDIMIZER-{#AppVersion}-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=RIDDIMIZER + RIDDIMIZER SQ4 (VST3)

[Files]
Source: "{#Vst3Dir}\*"; DestDir: "{commoncf64}\VST3\RIDDIMIZER.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Sq4Dir}\*"; DestDir: "{commoncf64}\VST3\RIDDIMIZER SQ4.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\RIDDIMIZER.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\RIDDIMIZER SQ4.vst3"
