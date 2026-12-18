[Setup]
AppId=EvoBench.ID4.WindowsTools
AppName=EvoBench Windows Tools
AppVersion=1.1
VersionInfoVersion=1.1.0.0
AppPublisher=EvoBench project
UninstallDisplayIcon={app}\EvoBench.exe
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.22000
DefaultDirName={localappdata}\Programs\EvoBench
DefaultGroupName=EvoBench
AllowNoIcons=yes
InfoBeforeFile=WARNING.txt
WizardStyle=modern
CloseApplications=no
RestartApplications=no
OutputDir=..
OutputBaseFilename=EvoBenchSetup
Compression=lzma2
SolidCompression=yes

[Files]
Source: "..\EvoBench.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\EvoPhoneCheck.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\phone-check.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "WARNING.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\EvoBench - Local compatibility check"; Filename: "{app}\EvoBench.exe"; WorkingDir: "{app}"
Name: "{group}\EvoPhoneCheck - Optional phone developer test"; Filename: "{app}\EvoPhoneCheck.exe"; WorkingDir: "{app}"
Name: "{group}\Read first - Safety warning"; Filename: "{app}\WARNING.txt"
Name: "{group}\Phone test instructions"; Filename: "{app}\phone-check.txt"

[Messages]
FinishedLabel=Setup has installed the Windows tools for your account. Your BMW is unchanged. Keep the ENET cable disconnected.
