; patch64.iss - the installer of the Vox Populi 64-bit patch (epic 2600, issue 2602).
;
; Built only by tools/installer/build_installer.py, which stages the payload, writes the generated include
; <out>\payload.iss (the release, the Vox Populi version, the configuration, the variants' accepted 32-bit DLLs, the
; payload's file list with SHA-256, the version table) and compiles this script with Inno Setup 6.2.2:
;   ISCC.exe /O<out> /F<name> /DP64PayloadInc=<out>\payload.iss [/DP64InstallInc=install_stub.iss] patch64.iss
; The design is research/06-tooling-and-workflows/installer-notes.md sections 3 and 4; the build and its findings are
; section 12; parameters and exit codes: tools/installer/README.md.
;
; Pages: welcome; Windows on ARM (ticket 5084; only on ARM64 Windows: the patch is untested there, Next goes on, Cancel
; stops; a silent run logs one WARNING line and goes on); the notice; what to do (install/update or remove); the My Games folder (Inno's destination page);
; the game folder (both pre-filled with the folders of the last successful install when they still hold the game: ticket
; 5161, "the remembered folders"); which Vox Populi (ticket 0955; install only, and only when Vox Populi is found both in MODS and in
; exactly one modpack: the modpack or the mods; silent: /VPFORM=modpack|mods); the options (one-off 9081; install only:
; VP64Options.ini's options from the build's own table, payload.iss P64OptData); the checks; Vox Populi's interface files
; (ticket 5096; install only, and only when Assets\DLC\VPUI\Core\Highlights.xml is older than the Vox Populi found, or
; missing: Next goes on, Cancel stops; a silent run logs one WARNING line and goes on); ready; install; finished.
; The install and removal themselves are the routines of install.iss (issue 2603): P64Install, P64Remove,
; P64FindInstalled, P64KeptDll.
;
; Exit codes (Inno Setup's own, plus GetCustomSetupExitCode): 0 done; 1 InitializeSetup refused (a bad /ACTION or
; /VPFORM, test mode without /DIR, /GAMEDIR or /P64PROCROOT); 2 cancelled before the install; 7 a check refused (PrepareToInstall: the
; text is in the log); 20 the install failed (P64Install returned False, its error text in the log); 21 the removal
; failed; 22 the extracted payload did not match its SHA-256 list.

#ifndef P64PayloadInc
  #error P64PayloadInc is not defined: build with tools/installer/build_installer.py
#endif
#include P64PayloadInc
#ifndef P64InstallInc
  #define P64InstallInc "install.iss"
#endif

#if P64TestBuild
  #define P64TestMark " (TEST BUILD)"
#else
  #define P64TestMark ""
#endif

[Setup]
; The patch's home, the one place its address is written (D393/D394, ticket 5382, 2026-12-08: the repository in the
; VoxPopuliTeam organisation; it was the owner's fork). Players find updates on its releases page (D263) and report on
; its new-issue page (D337): AppPublisherURL, AppSupportURL, ReportLink and ExeBuildCheck below. These comment lines
; stay under [Setup]: the included payload.iss ends in its [Code] section, where a ';' line does not compile.
#define P64Repo "https://github.com/VoxPopuliTeam/VP64"
#define P64Releases P64Repo + "/releases"
#define P64Issues P64Repo + "/issues/new"
AppId=VoxPopuli64BitPatch
AppName=Vox Populi 64-bit patch
AppVersion={#P64Release}
AppVerName=Vox Populi 64-bit patch {#P64Release} for Vox Populi {#P64VPVersion}{#P64TestMark}
AppPublisher=c5-64bit-patch
; D263 (C) (ticket 0775, 2026-11-25): where players find an update of the patch is its releases page (here and in
; ExeBuildCheck below)
AppPublisherURL={#P64Releases}
; ticket 0574 (D195), D337 (ticket 0950): players report on the patch's new-issue page
AppSupportURL={#P64Issues}
DefaultDirName={userdocs}\My Games\Sid Meier's Civilization 5
AppendDefaultDirName=no
DirExistsWarning=no
UsePreviousAppDir=no
DisableWelcomePage=no
DisableDirPage=no
DisableProgramGroupPage=yes
DisableReadyPage=no
InfoBeforeFile={#P64NoticeFile}
PrivilegesRequired=lowest
Uninstallable=no
CreateUninstallRegKey=no
; ticket 5084 (fork #24): x64 and Windows on ARM. Inno Setup 6.2.2 compares this with the NATIVE processor (its
; ProcessorArchitecture), so "x64" alone refused Windows 11 on ARM before the first page. 6.2.2 has no "x64compatible"
; (that name came with 6.3); "x64 arm64" is its form. On ARM64 the page ArmPage says the patch is untested there.
ArchitecturesAllowed=x64 arm64
CloseApplications=no
RestartApplications=no
Compression=lzma
SolidCompression=yes
TimeStampsInUTC=yes
WizardStyle=modern
; one-off 9081: room for the options page's tree and its description; ticket 6121: higher by the row of preset buttons
WizardSizePercent=120,133
OutputBaseFilename={#P64OutputBase}

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"

[Messages]
WelcomeLabel1=Vox Populi 64-bit patch {#P64Release}{#P64TestMark}
WelcomeLabel2=This installs the Vox Populi 64-bit patch {#P64Release} as an add-on to an installed Vox Populi {#P64VPVersion}, or removes it again.%n%nThe patch runs Vox Populi's game DLL in a separate 64-bit program, so that large and long games no longer run out of the game's 32-bit memory. Your own Vox Populi DLL is kept beside the patch as the off switch and the fallback.%n%nClose Civilization V before you continue.{#P64TestMark}
SelectDirDesc=Where is your My Games folder of Civilization V?
SelectDirLabel3=Setup looks for Vox Populi and writes the patch's install record under this folder. It is the "My Games\Sid Meier's Civilization 5" folder in your Documents.
SelectDirBrowseLabel=To continue, click Next. If your Documents folder is elsewhere, click Browse.

[Files]
Source: "{#P64Payload}\std\*"; DestDir: "{tmp}\payload\std"; Flags: recursesubdirs createallsubdirs ignoreversion; Check: P64ShouldExtract('std')
#if P64HasM43
Source: "{#P64Payload}\m43\*"; DestDir: "{tmp}\payload\m43"; Flags: recursesubdirs createallsubdirs ignoreversion; Check: P64ShouldExtract('m43')
#endif
#if P64HasVpFix
; ticket 0638 (D225): Vox Populi's own Lua fixes, extracted only when they apply and the player left the box ticked
Source: "{#P64Payload}\vpfix\*"; DestDir: "{tmp}\payload\vpfix"; Flags: recursesubdirs createallsubdirs ignoreversion; Check: P64ShouldExtractFix
#endif

[Code]
{ install.iss (issue 2603) or install_stub.iss: P64Install, P64Remove, P64RemoveAt, P64FindInstalled, P64KeptDll,
  P64CleanStale. It has no section header of its own and is included here, at the start of [Code]. }
#include P64InstallInc

const
  VpDll = 'CvGameCore_Expansion2.dll';
  CpFolder = '(1) Community Patch';
  RuntimeKey = 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64';
  RuntimeLink = 'https://aka.ms/vs/17/release/vc_redist.x64.exe';
  ExitRefused = 7;
  ExitInstallFailed = 20;
  ExitRemoveFailed = 21;
  ExitPayloadBad = 22;
  { ticket 5161 (fork #38): the remembered folders' file, its first line ("the remembered folders" below) }
  RememberMagic = 'VP64-INSTALLER-FOLDERS';
  RememberFormat = '1';

var
  X86Std, X86M43, VerRows, FileRows, VpFixDlls: TStringList;
  ActionPage: TInputOptionWizardPage;
  RemoveLogsBox: TNewCheckBox;
  { ticket 0638 (D225): Vox Populi's own Lua fixes: the box (ticked by default; /VPFIXES=0 unticks it in a silent run)
    and whether they apply to the Vox Populi found (its DLL is one the fix table names) }
  VpFixBox: TNewCheckBox;
  VpFixText: TNewStaticText;
  VpFixApplies: Boolean;
  GameDirPage: TInputDirWizardPage;
  ChecksPage: TOutputMsgMemoWizardPage;
  TestMode: Boolean;
  ActionParam: String;
  { ticket 5456 (fork #74): the folder of the Start-menu entry "make a bug report" (StartMenuPut): the player's
    per-user Programs folder (Inno's userprograms constant); in test mode /P64STARTMENU=<folder>, '' (none given) = no
    entry is made or removed, so that a test never touches the real Start menu }
  StartMenuDir: String;
  { what the checks found }
  Found: Boolean;
  FoundCpDir, FoundRelease, FoundVariant: String;
  VpForm, CpDir, VpHash, Variant, VpSeen: String;
  RuntimeContinue: Boolean;
  { ticket 0872 (K15): another game DLL in MODS that the game may load instead of the patch's ('' = none) }
  GreyWarn: String;
  { ticket 5096: Vox Populi's interface files (Assets\DLC\VPUI) older than the Vox Populi found, or missing: the warning
    ('' = none) and the page that shows it (install only; Next goes on, Cancel stops) }
  VpuiWarn, VpuiFix: String;
  VpuiPage: TOutputMsgMemoWizardPage;
  { ticket 5493 (fork #81): Vox Populi's data files are not those of the release its DLL belongs to (development data
    that carries a release's DLL): the warning ('' = none) and its page (install only; Next goes on, Cancel stops) }
  VpDataWarn, VpDataFix: String;
  VpDataPage: TOutputMsgMemoWizardPage;
  { ticket 5084 (fork #24): Windows on ARM (ArmOn: native ARM64, or /P64ARCH=arm64 in test mode), and its page (right
    after the welcome; Next goes on, Cancel stops) }
  ArmOn: Boolean;
  ArmPage: TOutputMsgWizardPage;
  { ticket 0955 (fork #16): Vox Populi both in MODS and in one modpack: the page that chooses (install only), /VPFORM of
    a silent run ('', 'mods' or 'modpack'), the folder the page was last filled for, the Vox Populi not chosen
    (OtherForm, OtherCp; '' when Vox Populi was found once), and the place of a recorded install that this install
    removes first because it goes elsewhere ('' = none) }
  VpFormPage: TInputOptionWizardPage;
  VpFormPaths: TNewStaticText;
  VpFormParam, VpFormFilledFor: String;
  OtherForm, OtherCp, MovedFrom: String;
  { the outcome }
  P64Exit: Integer;
  FailText: String;
  { one-off 9081 (the owner, 2026-11-27): the finished page's details, in a box that scrolls (the label alone cut them off) }
  FinishedMemo: TNewMemo;
  { one-off 9081: the options page (its data: payload.iss P64OptData; its code: "the options page" below) }
  OptOpts, OptHelp, OptVals, OptItems, OptPresets: TStringList;
  OptPage: TWizardPage;
  OptList: TNewCheckListBox;
  OptDesc: TNewMemo;
  OptNumLabel: TNewStaticText;
  OptNumBox: TNewEdit;
  OptPresetButtons: array of TNewButton;   { ticket 6121 }
  OptPresetLine: TNewStaticText;   { ticket 6121: the line under the preset buttons }
  OptValue, OptItemOpt, OptItemVal: array of Integer;
  OptRowText: array of String;
  { ticket 0745 (D255 G1): a text option (kind T): OptTxtOwn = the player's file sets its own non-empty text, which a
    ticked box keeps (no choice is written for it) }
  OptTxtOwn: array of Boolean;
  OptNumRow: Integer;
  OptLoadedFor: String;
  { ticket 5161 (fork #38): the My Games folder and the game folder of the last successful install, still valid ('' =
    none: today's detection) }
  RemMyGames, RemGameDir: String;

{ ---------------------------------------------------------------- helpers }

function IsRemove: Boolean;
begin
  if ActionPage = nil then
    Result := (ActionParam = 'remove')
  else
    Result := (ActionPage.SelectedValueIndex = 1);
end;

function MyGames: String;
begin
  Result := RemoveBackslashUnlessRoot(WizardDirValue);
end;

function GameDir: String;
begin
  Result := RemoveBackslashUnlessRoot(Trim(GameDirPage.Values[0]));
end;

function Sha(const Path: String): String;
begin
  try
    Result := Lowercase(GetSHA256OfFile(Path));
  except
    Result := '';
  end;
end;

function VariantName(const V: String): String;
begin
  if V = 'm43' then
    Result := 'the 43-civilization variant'
  else
    Result := 'the standard variant (22 major civilizations)';
end;

function ConfigName: String;
begin
  if '{#P64Config}' = 'i3' then
    Result := 'the 64-bit server draws the map and the units'
  else if '{#P64Config}' = 'i2' then
    Result := 'increment 2 (i2): the server draws the map'
  else
    Result := 'thin client: the game draws the map';
end;

{ ticket 0574 (D195): where players report a problem; the patch's new-issue page (D337; P64Issues, ticket 5382) }
function ReportLink: String;
begin
  Result := '{#P64Issues}';
end;

{ the off switch as the configuration has it: i2 and i3 change config.ini through vp64helper (installer-notes 9) }
function OffSwitchText: String;
begin
  if ('{#P64Config}' = 'i2') or ('{#P64Config}' = 'i3') then
    Result := 'The off switch: close the game and run "vp64helper.exe off" in ' + CpDir + ' (it puts your own game settings back; "vp64helper.exe on" switches the patch on again).'
  else
    Result := 'The off switch: vpproxy.ini in ' + CpDir + ' (mode=off, mode=on).';
end;

{ ticket 0861: the diagnostic report on demand (vp64helper report), for a problem that is not a failure }
function DiagReportText: String;
begin
  { ticket 5456: the bug report zip (it was the diagnostic report of ticket 0861) }
  Result := 'To report a problem (the map draws wrong, the game stutters, it crashed): close the game, then start "Vox Populi 64-bit patch - make a bug report" from the Start menu (or double-click vp64helper.exe in ' + CpDir + ') and answer Yes. It packs the patch''s logs, the newest saves and the game''s logs into one zip under ' + AddBackslash(MyGames) + 'VP64\reports; look it over, then attach it to your report.';
end;

{ The row of the version table for a hash: 'release|major|link', or ''. }
{ ticket 0638: the finished page's line on Vox Populi's own Lua fixes ('' when the build carries none) }
function VpFixFinished: String;
begin
  Result := '';
  if P64VpFixSummary <> '' then
    Result := '{#P64VpFixFinished}: ' + P64VpFixSummary + '.' + #13#10#13#10;   { ticket 0917: the words from payload.iss }
end;

function VersionRow(const Hash: String): String;
var
  I: Integer;
begin
  Result := '';
  for I := 0 to VerRows.Count - 1 do
    if Pos(Hash + '|', VerRows[I]) = 1 then
    begin
      Result := Copy(VerRows[I], Length(Hash) + 2, Length(VerRows[I]));
      Exit;
    end;
end;

function RowField(const Row: String; N: Integer): String;
var
  S: String;
  P: Integer;
begin
  S := Row;
  while N > 0 do
  begin
    P := Pos('|', S);
    if P = 0 then
    begin
      S := '';
      Break;
    end;
    S := Copy(S, P + 1, Length(S));
    N := N - 1;
  end;
  P := Pos('|', S);
  if P > 0 then
    S := Copy(S, 1, P - 1);
  Result := S;
end;

function ReleaseVersion(const Release: String): String;
begin
  Result := Release;
  if Pos('Release-', Result) = 1 then
    Result := Copy(Result, 9, Length(Result));
end;

procedure OpenLink(const Link: String);
var
  Code: Integer;
begin
  if not WizardSilent then
    ShellExec('open', Link, '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;

{ Shows a refusal that carries a link and offers to open it (interactive only). }
procedure ShowRefusalWithLink(const Msg, Link: String);
begin
  if WizardSilent then
    Exit;
  if MsgBox(Msg + #13#10#13#10 + 'Open ' + Link + ' in your browser now?', mbError, MB_YESNO) = IDYES then
    OpenLink(Link);
end;

{ ---------------------------------------------------------------- the game folder }

function GameFolderOk(const Dir: String; var Msg: String): Boolean;
begin
  Result := False;
  if Dir = '' then
  begin
    Msg := 'Choose the Civilization V folder (in Steam: right-click Civilization V, Manage, Browse local files).';
    Exit;
  end;
  if not DirExists(AddBackslash(Dir) + 'Assets\DLC\Expansion2') then
  begin
    Msg := Dir + ' is not the Civilization V folder: it has no Assets\DLC\Expansion2 (Brave New World).';
    Exit;
  end;
  if not FileExists(AddBackslash(Dir) + 'CivilizationV_DX11.exe') then
  begin
    Msg := Dir + ' has no CivilizationV_DX11.exe: the patch is for the DirectX 11 version of the game.';
    Exit;
  end;
  Result := True;
end;

{ ---------------------------------------------------------------- the game EXE's build (ticket 0588, epic 0590) }

{ The little-endian 32-bit number at S[I..I+3] (1-based). }
function Le32(const S: AnsiString; I: Integer): Cardinal;
var
  B0, B1, B2, B3: Cardinal;
begin
  B0 := Ord(S[I]); B1 := Ord(S[I + 1]); B2 := Ord(S[I + 2]); B3 := Ord(S[I + 3]);
  Result := B0 or (B1 shl 8) or (B2 shl 16) or (B3 shl 24);
end;

{ The PE TimeDateStamp and SizeOfImage of a 32-bit program file, read as exebuild/include/vp_exe_build.h
  VpExeBuildOfImage reads them (headers in the first 4 KB). False when the file cannot be read or is not a 32-bit PE
  (then both are 0). The whole file is read (LoadStringFromFile; about 16 MB for the game's EXE): a first version that
  read 4 KB with TFileStream.ReadBuffer into an AnsiString found no header in a valid fixture (Inno Setup 6.2.2,
  2026-11-19; cause not looked into). }
function ExeHeader(const Path: String; var Stamp, SizeOfImage: Cardinal): Boolean;
var
  H: AnsiString;
  E: Integer;
begin
  Result := False;
  Stamp := 0;
  SizeOfImage := 0;
  if not LoadStringFromFile(Path, H) then
    Exit;
  if Length(H) < $40 then
    Exit;
  if (H[1] <> 'M') or (H[2] <> 'Z') then
    Exit;
  if Le32(H, $3C + 1) > 4096 then
    Exit;
  E := Le32(H, $3C + 1);
  { PE signature (4) + IMAGE_FILE_HEADER (20) + IMAGE_OPTIONAL_HEADER32 up to SizeOfImage (56 + 4) }
  if (E < $40) or (E + 84 > Length(H)) then
    Exit;
  if (H[E + 1] <> 'P') or (H[E + 2] <> 'E') or (Ord(H[E + 3]) <> 0) or (Ord(H[E + 4]) <> 0) then
    Exit;
  if (Ord(H[E + 25]) <> $0B) or (Ord(H[E + 26]) <> $01) then
    Exit;
  Stamp := Le32(H, E + 8 + 1);
  SizeOfImage := Le32(H, E + 24 + 56 + 1);
  Result := True;
end;

{ The Steam build of a DX11 EXE by stamp and SizeOfImage together, or '' when it is not one the patch knows. The list
  is exebuild/include/vp_exe_build.h's VPEXE_KNOWN_BUILDS (and tools/exebuild/builds.py); keep the three equal. }
function KnownExeBuild(Stamp, SizeOfImage: Cardinal): String;
begin
  Result := '';
  if (Stamp = $546CD0A8) and (SizeOfImage = $06519000) then
    Result := '4390913'
  else if (Stamp = $6AF3837D) and (SizeOfImage = $063A2000) then
    Result := '26577625';
end;

{ A known build the product may run the 64-bit path on: vp_exe_build.h VpExeBuildProductReady (and
  tools/exebuild/builds.py PRODUCT_READY); the lead of epic 0590 flips a build there and here together. }
function ProductReadyExeBuild(const Build: String): Boolean;
begin
  Result := (Build = '4390913') or (Build = '26577625');
end;

{ Ticket 0588: the game folder's CivilizationV_DX11.exe must be a build the patch knows; on any other the proxy would
  switch the patch off at the game's start. '' when it is; else the refusal. Test mode (/P64TEST=1) accepts a fixture
  that is not a program file at all (the hermetic tests' fixture EXE), with its own report line; a real 32-bit PE of an
  unknown build is refused in test mode too. }
function ExeBuildCheck(const Dir: String; Report: TStringList; var Link: String): String;
var
  Exe, Build, Msg: String;
  Stamp, Size: Cardinal;
begin
  Result := '';
  Link := '';
  Exe := AddBackslash(Dir) + 'CivilizationV_DX11.exe';
  if not ExeHeader(Exe, Stamp, Size) then
  begin
    if TestMode then
    begin
      Report.Add('Test mode: ' + Exe + ' is not a program file (a test fixture): the EXE build check is skipped.');
      Exit;
    end;
    Result := Exe + ' cannot be read as the game''s program (not a 32-bit program file, or no access). Check the game''s files in Steam (right-click Civilization V, Properties, Installed Files, Verify integrity), then run this installer again.';
    Exit;
  end;
  Build := KnownExeBuild(Stamp, Size);
  if Build = '' then
  begin
    Result := 'Civilization V was updated: its CivilizationV_DX11.exe is a build this version of the 64-bit patch does not know (PE stamp 0x' + Format('%.8x', [Stamp]) + ', SizeOfImage 0x' + Format('%.8x', [Size]) + '; it knows Steam builds 4390913 and 26577625). The patch would switch itself off at the game''s start, so it is not installed. Look for a version of the patch that supports this build among the releases, {#P64Releases}, then run that installer.';
    Link := '{#P64Releases}';
    Exit;
  end;
  Report.Add('Game EXE: CivilizationV_DX11.exe is Steam build ' + Build + ' (PE stamp 0x' + Format('%.8x', [Stamp]) + ', SizeOfImage 0x' + Format('%.8x', [Size]) + ').');
  { a known build the product does not support yet (vp_exe_build.h VpExeBuildProductReady): a warning, the player may stop }
  if not ProductReadyExeBuild(Build) then
  begin
    Msg := 'Civilization V was updated: its CivilizationV_DX11.exe is Steam build ' + Build + ', which this version of the 64-bit patch does not support yet. Installed now, the patch switches itself off at the game''s start (with a message) and the game runs as the normal 32-bit Vox Populi game until a version that supports this build is installed (look among the releases, {#P64Releases}).';
    if not WizardSilent then
      if MsgBox(Msg + #13#10#13#10 + 'Install anyway (Yes), or stop here (No)?', mbConfirmation, MB_YESNO) <> IDYES then
      begin
        Result := Msg + ' Stopped at your choice.';
        Link := '{#P64Releases}';
        Exit;
      end;
    if WizardSilent then
      Report.Add('Warning: ' + Msg + ' Installed anyway (silent install).')
    else
      Report.Add('Warning: ' + Msg + ' Installed anyway at your choice.');
  end;
end;

function GameUnder(const Lib: String): String;
begin
  Result := '';
  if Lib = '' then
    Exit;
  if DirExists(AddBackslash(Lib) + 'steamapps\common\Sid Meier''s Civilization V\Assets\DLC') then
    Result := AddBackslash(Lib) + 'steamapps\common\Sid Meier''s Civilization V';
end;

{ Every Steam library's game folder: SteamPath, then the "path" lines of steamapps\libraryfolders.vdf. }
function SteamLibraryGame: String;
var
  SteamPath, Line, P: String;
  Lines: TArrayOfString;
  I, Q: Integer;
begin
  Result := '';
  if not RegQueryStringValue(HKCU, 'Software\Valve\Steam', 'SteamPath', SteamPath) then
    Exit;
  StringChangeEx(SteamPath, '/', '\', True);
  Result := GameUnder(SteamPath);
  if Result <> '' then
    Exit;
  if not LoadStringsFromFile(AddBackslash(SteamPath) + 'steamapps\libraryfolders.vdf', Lines) then
    Exit;
  for I := 0 to GetArrayLength(Lines) - 1 do
  begin
    Line := Trim(Lines[I]);
    if Pos('"path"', Line) = 1 then
    begin
      P := Trim(Copy(Line, 7, Length(Line)));
      if (Length(P) >= 2) and (P[1] = '"') then
      begin
        P := Copy(P, 2, Length(P));
        Q := Pos('"', P);
        if Q > 0 then
          P := Copy(P, 1, Q - 1);
        StringChangeEx(P, '\\', '\', True);
        Result := GameUnder(P);
        if Result <> '' then
          Exit;
      end;
    end;
  end;
end;

{ VP's own pre-fill (VPSetupData.iss of Release-5.4.8, NextButtonClick), then the Steam libraries. }
function PrefillGameDir: String;
var
  Def: String;
begin
  Result := '';
  Def := ExpandConstant('{commonpf32}\Steam\steamapps\common\Sid Meier''s Civilization V');
  if DirExists(AddBackslash(Def) + 'Assets\DLC') then
  begin
    if not RegQueryStringValue(HKCU, 'SOFTWARE\Firaxis\Civilization5', 'LastKnownPath', Result) then
      Result := Def;
    Result := RemoveBackslashUnlessRoot(Result);
  end;
  if Result = '' then
    Result := SteamLibraryGame;
end;

{ ---------------------------------------------------------------- the remembered folders (ticket 5161, fork #38) }

{ The My Games folder and the game folder of the last successful install are offered first on the next run, on Windows
  and under Wine/Proton alike (fork #38: a player under Proton browsed to a Steam library on Z:\ and to the Proton
  prefix's Documents at every update). They are kept in a file of their own,
  %LOCALAPPDATA%\Vox Populi 64-bit patch\installer-folders.txt (Inno's localappdata constant; UTF-8 with a BOM, one "key<TAB>value" per line after
  the first line "VP64-INSTALLER-FOLDERS<TAB>1"): not in the install record, which lies under the very My Games folder
  it would have to name, and not in Inno's previous data (UsePreviousAppDir, GetPreviousData), which lives in the
  uninstall key this installer does not create (Uninstallable=no, CreateUninstallRegKey=no). Nothing is written to the
  registry. Written after a successful install only; a removal with "also remove logs, reports and your settings"
  deletes it. Test mode reads and writes only /P64REMEMBERFILE=<file> (none given: nothing is read or written). }
function RememberFile: String;
begin
  if TestMode then
    Result := ExpandConstant('{param:P64REMEMBERFILE|}')
  else
    Result := ExpandConstant('{localappdata}\Vox Populi 64-bit patch\installer-folders.txt');
end;

{ The value of the line "Key<TAB>value" ('' = no such line). }
function RememberValue(const L: TArrayOfString; const Key: String): String;
var
  I, P: Integer;
begin
  Result := '';
  for I := 1 to GetArrayLength(L) - 1 do
  begin
    P := Pos(#9, L[I]);
    if (P > 1) and (Copy(L[I], 1, P - 1) = Key) then
    begin
      Result := Trim(Copy(L[I], P + 1, Length(L[I])));
      Exit;
    end;
  end;
end;

{ A remembered My Games folder still holds the game's files: it exists, with the game's config.ini or a MODS folder. }
function MyGamesHoldsGame(const Dir: String): Boolean;
begin
  Result := DirExists(Dir) and (FileExists(AddBackslash(Dir) + 'config.ini') or DirExists(AddBackslash(Dir) + 'MODS'));
end;

{ Reads the file (InitializeWizard) into RemMyGames and RemGameDir. A remembered folder that no longer exists or no
  longer holds the game is dropped with one log line, and the run offers today's detection for it. }
procedure RememberLoad;
var
  F, S, Msg: String;
  L: TArrayOfString;
begin
  RemMyGames := '';
  RemGameDir := '';
  F := RememberFile;
  if F = '' then
    Exit;
  if not FileExists(F) then
  begin
    Log('folders: none remembered (no ' + F + '): today''s detection');
    Exit;
  end;
  if not LoadStringsFromFile(F, L) then
  begin
    Log('folders: ' + F + ' cannot be read: today''s detection');
    Exit;
  end;
  if GetArrayLength(L) > 0 then
  begin
    S := L[0];
    if (Length(S) > 0) and (Ord(S[1]) = $FEFF) then
      L[0] := Copy(S, 2, Length(S));
  end;
  if (GetArrayLength(L) < 1) or (L[0] <> RememberMagic + #9 + RememberFormat) then
  begin
    Log('folders: ' + F + ' is not a file of remembered folders of format ' + RememberFormat + ': today''s detection');
    Exit;
  end;
  S := RemoveBackslashUnlessRoot(RememberValue(L, 'mygames'));
  if S <> '' then
  begin
    if MyGamesHoldsGame(S) then
    begin
      RemMyGames := S;
      Log('folders: the My Games folder of the last install is offered: ' + S);
    end
    else
      Log('folders: the remembered My Games folder ' + S + ' no longer exists or holds neither config.ini nor MODS: today''s detection');
  end;
  S := RemoveBackslashUnlessRoot(RememberValue(L, 'gamedir'));
  if S <> '' then
  begin
    if GameFolderOk(S, Msg) then
    begin
      RemGameDir := S;
      Log('folders: the game folder of the last install is offered: ' + S);
    end
    else
      Log('folders: the remembered game folder no longer holds the game (' + Msg + '): today''s detection');
  end;
end;

{ Puts the remembered folders into the wizard's fields: the My Games folder (Inno's destination page) when TakeDir, the
  game folder when TakeGame. A folder not remembered leaves its field as it is (the destination page's default; the game
  folder page fills an empty field by detection when it is shown). }
procedure RememberApply(TakeDir, TakeGame: Boolean);
begin
  if TakeDir and (RemMyGames <> '') then
    WizardForm.DirEdit.Text := RemMyGames;
  if TakeGame and (RemGameDir <> '') then
    GameDirPage.Values[0] := RemGameDir;
end;

{ After a successful install: the folders it used, for the next run. A failure to write is one log line; the install
  stands. }
procedure RememberSave;
var
  F: String;
  L: TArrayOfString;
begin
  F := RememberFile;
  if F = '' then
    Exit;
  SetArrayLength(L, 4);
  L[0] := RememberMagic + #9 + RememberFormat;
  L[1] := 'mygames' + #9 + MyGames;
  L[2] := 'gamedir' + #9 + GameDir;
  L[3] := 'release' + #9 + '{#P64Release}';
  if ForceDirectories(ExtractFileDir(F)) and SaveStringsToUTF8File(F, L, False) then
    Log('folders: remembered for the next run in ' + F + ': My Games ' + MyGames + '; game ' + GameDir)
  else
    Log('folders: ' + F + ' could not be written (the next run offers today''s detection; the install is not affected)');
end;

{ After a successful removal with "also remove logs, reports and your settings": the file goes too (its folder when
  empty). }
procedure RememberForget;
var
  F: String;
begin
  F := RememberFile;
  if (F = '') or not FileExists(F) then
    Exit;
  if DeleteFile(F) then
  begin
    RemoveDir(ExtractFileDir(F));
    Log('folders: ' + F + ' removed (the remembered folders)');
  end
  else
    Log('folders: ' + F + ' could not be removed');
end;

{ test mode only (/P64TEST=1 /P64FOLDERTEST=<file>, written at InitializeWizard): what a run without /DIR and /GAMEDIR
  would offer. The fields are set as such a run has them (the destination page's default, an empty game folder),
  RememberApply runs on them, and they are read back: "mygames|<folder>|remembered|detection" and
  "gamedir|<folder>|remembered|detection" (an empty game folder: the page fills it by detection when shown), in UTF-8.
  The test's /DIR and /GAMEDIR are put back afterwards. The default is DefaultDirName's text (a static test keeps the
  two the same). }
procedure RememberSelfTest(const OutFile: String);
var
  DirKeep, GameKeep, Src: String;
  L: TArrayOfString;
begin
  DirKeep := WizardForm.DirEdit.Text;
  GameKeep := GameDirPage.Values[0];
  WizardForm.DirEdit.Text := ExpandConstant('{userdocs}\My Games\Sid Meier''s Civilization 5');
  GameDirPage.Values[0] := '';
  RememberApply(True, True);
  SetArrayLength(L, 2);
  if (RemMyGames <> '') and (MyGames = RemMyGames) then Src := 'remembered' else Src := 'detection';
  L[0] := 'mygames|' + MyGames + '|' + Src;
  if (RemGameDir <> '') and (GameDir = RemGameDir) then Src := 'remembered' else Src := 'detection';
  L[1] := 'gamedir|' + GameDir + '|' + Src;
  WizardForm.DirEdit.Text := DirKeep;
  GameDirPage.Values[0] := GameKeep;
  SaveStringsToUTF8File(OutFile, L, False);
end;

{ ---------------------------------------------------------------- the checks }

{ A running game: CivilizationV.exe, CivilizationV_DX11.exe, CivilizationV_Tablet.exe, or the patch's server whose path
  has a VP64 folder: VP64Server.exe (ticket 5135, D366), or server.exe of a release before it. In test mode only
  processes whose path lies under /P64PROCROOT count (the workstation runs other test games). Returns the first one found as text, or ''. }
function RunningGame: String;
var
  Locator, Service, Set_, Obj: Variant;
  I: Integer;
  Name, Path, Root: String;
begin
  Result := '';
  Root := '';
#if P64TestBuild
  { Epic 0673 (the project owner's order, 2026-11-22): a dev-only switch, compiled into TEST builds only (a release
    installer has no such code): /P64IGNORERUNNING=1 skips this check, for a developer's own game on a machine whose
    test instances run their own copies of the EXE. Said in the log. }
  if ExpandConstant('{param:P64IGNORERUNNING|0}') = '1' then
  begin
    Log('checks: /P64IGNORERUNNING=1 (test build, dev only): the running-game check is SKIPPED');
    Exit;
  end;
#endif
  if TestMode then
    Root := Lowercase(AddBackslash(ExpandConstant('{param:P64PROCROOT|}')));
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Set_ := Service.ExecQuery('SELECT Name, ExecutablePath, ProcessId FROM Win32_Process WHERE Name = ''CivilizationV.exe'' OR Name = ''CivilizationV_DX11.exe'' OR Name = ''CivilizationV_Tablet.exe'' OR Name = ''VP64Server.exe'' OR Name = ''server.exe''');
    for I := 0 to Set_.Count - 1 do
    begin
      Obj := Set_.ItemIndex(I);
      Name := Lowercase(Obj.Name);
      Path := '';
      if not VarIsNull(Obj.ExecutablePath) then
        Path := Obj.ExecutablePath;
      if (Root <> '') and (Pos(Root, Lowercase(Path)) <> 1) then
        Continue;
      if ((Name = 'vp64server.exe') or (Name = 'server.exe')) and (Pos('\vp64\', Lowercase(Path)) = 0) then
        Continue;
      Result := Obj.Name + ' (process ' + IntToStr(Obj.ProcessId) + ')';
      Exit;
    end;
  except
    Log('checks: the process list could not be read: ' + GetExceptionMessage);
  end;
end;

{ Every CvGameCore_Expansion2.dll of Vox Populi: the mods form under My Games, every modpack under the game's
  Assets\DLC. Lines 'form|folder'. }
procedure FindVp(Hits: TStringList);
var
  F: TFindRec;
  Dlc, Cp: String;
begin
  Cp := AddBackslash(MyGames) + 'MODS\' + CpFolder;
  if FileExists(AddBackslash(Cp) + VpDll) then
    Hits.Add('mods|' + Cp);
  if (GameDir = '') or not DirExists(AddBackslash(GameDir) + 'Assets\DLC') then
    Exit;
  Dlc := AddBackslash(GameDir) + 'Assets\DLC\';
  if FindFirst(Dlc + '*', F) then
  try
    repeat
      if ((F.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0) and (F.Name <> '.') and (F.Name <> '..') then
      begin
        Cp := Dlc + F.Name + '\Mods\' + CpFolder;
        if FileExists(AddBackslash(Cp) + VpDll) then
          Hits.Add('modpack|' + Cp);
      end;
    until not FindNext(F);
  finally
    FindClose(F);
  end;
end;

{ ticket 0955 (fork #16): Vox Populi found exactly twice, once in MODS and once in a modpack (the case the installer lets
  the player choose; two modpacks stay refused). ModsCp and PackCp are set when True. }
function TwoForms(var ModsCp, PackCp: String): Boolean;
var
  Hits: TStringList;
begin
  Result := False;
  ModsCp := '';
  PackCp := '';
  Hits := TStringList.Create;
  try
    FindVp(Hits);
    if (Hits.Count = 2) and (RowField(Hits[0], 0) = 'mods') and (RowField(Hits[1], 0) = 'modpack') then
    begin
      ModsCp := RowField(Hits[0], 1);
      PackCp := RowField(Hits[1], 1);
      Result := True;
    end;
  finally
    Hits.Free;
  end;
end;

{ ticket 0955: the folder of a modpack's Mods\(1) Community Patch, as the player knows the modpack: its DLC folder's name }
function PackName(const Cp: String): String;
begin
  Result := ExtractFileName(ExtractFileDir(ExtractFileDir(RemoveBackslashUnlessRoot(Cp))));
end;

{ ticket 0955: the form the patch goes into when Vox Populi is in MODS and in one modpack: /VPFORM in a silent run, the
  page's choice otherwise; '' when none was made }
function ChosenForm: String;
begin
  Result := '';
  if WizardSilent then
    Result := VpFormParam
  else if VpFormPage <> nil then
  begin
    if VpFormPage.SelectedValueIndex = 0 then
      Result := 'modpack'
    else if VpFormPage.SelectedValueIndex = 1 then
      Result := 'mods';
  end;
end;

{ ticket 0872 (K15, the grey world): every CvGameCore_Expansion2.dll in Dir and its sub-folders down to Depth levels,
  except in the folder Skip (no links followed; at most 32). With the modpack form, a Vox Populi or another mod with a
  DLL of its own in MODS is loaded instead of the patch's when its mods are activated [I: 0860's finding 4]; FindVp
  sees only MODS\(1) Community Patch. vp64helper.cpp FindGameDlls does the same at status. }
procedure OtherGameDlls(const Dir: String; Depth: Integer; const Skip: String; Hits: TStringList);
var
  F: TFindRec;
begin
  if Hits.Count >= 32 then
    Exit;
  if (CompareText(RemoveBackslashUnlessRoot(Dir), RemoveBackslashUnlessRoot(Skip)) <> 0) and
     FileExists(AddBackslash(Dir) + VpDll) then
    Hits.Add(AddBackslash(Dir) + VpDll);
  if Depth <= 0 then
    Exit;
  if FindFirst(AddBackslash(Dir) + '*', F) then
  try
    repeat
      if ((F.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0) and ((F.Attributes and $400) = 0) and   { $400: FILE_ATTRIBUTE_REPARSE_POINT }
         (F.Name <> '.') and (F.Name <> '..') then
        OtherGameDlls(AddBackslash(Dir) + F.Name, Depth - 1, Skip, Hits);
    until not FindNext(F);
  finally
    FindClose(F);
  end;
end;

{ ticket 5096: the highlight styles of a Highlights.xml, by the rule of tools/installer/vpui_check.py count_styles: the
  XML comments removed, then every "<style" (any case) followed by a space, tab, CR or LF. S is the file's text, its
  comments already removed (VpuiNoComments). }
function VpuiNoComments(const S: String): String;
var
  Rest: String;
  P, E: Integer;
begin
  Result := '';
  Rest := S;
  repeat
    P := Pos('<!--', Rest);
    if P = 0 then
      Break;
    Result := Result + Copy(Rest, 1, P - 1);
    Rest := Copy(Rest, P + 4, Length(Rest));
    E := Pos('-->', Rest);
    if E = 0 then
      Rest := ''
    else
      Rest := Copy(Rest, E + 3, Length(Rest));
  until False;
  Result := Result + Rest;
end;

function VpuiStyleCount(const S: String): Integer;
var
  L: String;
  I: Integer;
  C: Char;
begin
  Result := 0;
  L := Lowercase(S);
  for I := 1 to Length(L) - 6 do
    if (L[I] = '<') and (Copy(L, I, 6) = '<style') then
    begin
      C := L[I + 6];
      if (C = ' ') or (C = #9) or (C = #13) or (C = #10) then
        Result := Result + 1;
    end;
end;

{ ticket 5096 (fork #26/#27): the map highlights of the Vox Populi found need its own Assets\DLC\VPUI\Core\Highlights.xml; with
  an older Vox Populi's copy (or none) the game's style lookup builds the missing styles from garbage memory and the game
  crashes, with or without the patch. Read only: one report line, and VpuiWarn when the file is older or missing. Both
  forms (mods and modpack) read the same folder: Vox Populi's installer puts VPUI into the game's Assets\DLC for both. }
procedure VpuiCheck(Report: TStringList);
var
  Dir, F, Why, Head: String;
  A: AnsiString;
  S: String;
  N: Integer;
  Marker: Boolean;
begin
  VpuiWarn := '';
  VpuiFix := '';
  if {#P64VpuiStyles} = 0 then
  begin
    Report.Add('Vox Populi''s interface files (Assets\DLC\VPUI): not checked (this installer has no reference for Vox Populi {#P64VPVersion}).');
    Exit;
  end;
  Dir := AddBackslash(GameDir) + 'Assets\DLC\VPUI';
  F := Dir + '\Core\Highlights.xml';
  Head := 'are missing';
  if not FileExists(F) then
  begin
    if DirExists(Dir) then
      Why := F + ' is missing'
    else
      Why := 'the folder ' + Dir + ' is missing';
  end
  else if not LoadStringFromFile(F, A) then
    Why := F + ' cannot be read'
  else
  begin
    S := VpuiNoComments(String(A));
    N := VpuiStyleCount(S);
    Marker := ('{#P64VpuiMarker}' = '') or (Pos('name="{#P64VpuiMarker}"', S) > 0);
    if (N >= {#P64VpuiStyles}) and Marker then
    begin
      Report.Add('Vox Populi''s interface files: ' + F + ' has ' + IntToStr(N) + ' highlight styles (Vox Populi {#P64VPVersion}''s has {#P64VpuiStyles}).');
      Exit;
    end;
    Head := 'are older than your Vox Populi {#P64VPVersion}';
    Why := F + ' has ' + IntToStr(N) + ' highlight styles, Vox Populi {#P64VPVersion}''s has {#P64VpuiStyles}';
    if not Marker then
      Why := Why + ', and none named {#P64VpuiMarker}';
  end;
  VpuiWarn := 'Vox Populi''s interface files in ' + Dir + ' ' + Head + ': ' + Why + '. Vox Populi {#P64VPVersion} shows map highlights that only its own copy of these files defines; with an older copy, or none, the game crashes when it shows one';
  if '{#P64VpuiWhere}' <> '' then
    VpuiWarn := VpuiWarn + ' ({#P64VpuiWhere})';
  VpuiWarn := VpuiWarn + ', with or without this patch.';
  VpuiFix := 'To fix it, run Vox Populi {#P64VPVersion}''s own installer once (it puts these files in place), or copy the VPUI folder of Vox Populi {#P64VPVersion} into ' + AddBackslash(GameDir) + 'Assets\DLC, replacing the old one.';
  { ticket 5384: the LoadMenu.lua sentence only for a build whose Lua fixes add that file (5.5's; ticket 5381: and
    5.5.1's, by pull request 13827, MC 37589). No line here may start with the hash sign: ISPP reads it as a directive. }
#if P64VpFixAddsFile
  VpuiFix := VpuiFix + ' This installer does not change that folder, except that its Lua fixes may add one file to it, VPUI\FrontEnd\LoadMenu.lua (Vox Populi''s fix of the load menu), where there is none. The only other files of the game folder it may change are EUI''s Assets\DLC\UI_bc1\GameSetup\PopulateUniques.lua and Assets\DLC\UI_bc1\Options\OptionsMenu.lua, each only when it is Vox Populi''s own, as one of its Lua fixes.';
#else
  VpuiFix := VpuiFix + ' This installer does not change that folder. The only files of the game folder it may change are EUI''s Assets\DLC\UI_bc1\GameSetup\PopulateUniques.lua and Assets\DLC\UI_bc1\Options\OptionsMenu.lua, each only when it is Vox Populi''s own, as one of its Lua fixes.';
#endif
  { ticket 5476 (D411): OptionsMenu.lua named too (EUI's options, Highlight Building Bonuses on by default) }
  if WizardSilent then
    Report.Add('WARNING: ' + VpuiWarn + ' ' + VpuiFix + ' (Silent install: installed anyway.)')
  else
    Report.Add('WARNING: ' + VpuiWarn + ' ' + VpuiFix + ' (The next page asks whether to go on.)');
end;

{ ticket 5493: the .modinfo files directly in Dir, as "path|sha256" lines }
procedure VpDataModinfo(const Dir: String; Found: TStringList);
var
  F: TFindRec;
begin
  if FindFirst(AddBackslash(Dir) + '*.modinfo', F) then
  try
    repeat
      if (F.Attributes and FILE_ATTRIBUTE_DIRECTORY) = 0 then
        Found.Add(AddBackslash(Dir) + F.Name + '|' + Sha(AddBackslash(Dir) + F.Name));
    until not FindNext(F);
  finally
    FindClose(F);
  end;
end;

{ ticket 5493 (fork #81): Vox Populi commits its 32-bit DLL only at a release, so its development data between two
  releases carry the last release's DLL: the DLL's hash alone takes them for that release, and a game saved on the
  release's data does not load on them. The version table's sixth column (the row's fourth field here) names the release's .modinfo files of (1) and
  (2) by SHA-256 (tools/installer/vp_releases.py); every .modinfo file directly in CpDir and in its sibling "(2) ..."
  folders must be one of them. Read only: one report line, and VpDataWarn when one is not (a warning, never a
  refusal). Row: the version table's row of the DLL ('' = none). Ticket 5682 (fork #99): the comparison stays byte for
  byte; the table's set holds each release file with LF and with CR LF line endings (vp_releases.modinfo_hashes), so
  the release's own files with Windows line endings pass and any other change is still named. }
procedure VpDataCheck(Report: TStringList; const Row: String);
var
  Want, Rel, Bad: String;
  Found: TStringList;
  F: TFindRec;
  Parent: String;
  I, NBad: Integer;
begin
  VpDataWarn := '';
  VpDataFix := '';
  Want := RowField(Row, 3);   { the row without its hash: release|major|link|modinfo }
  if (Row = '') or (Want = '') or (Want = '-') then
  begin
    Report.Add('Vox Populi''s data files: not checked (this installer has no reference for the files of your Vox Populi).');
    Exit;
  end;
  Rel := ReleaseVersion(RowField(Row, 0));
  Found := TStringList.Create;
  try
    VpDataModinfo(CpDir, Found);
    Parent := ExtractFileDir(RemoveBackslashUnlessRoot(CpDir));
    if FindFirst(AddBackslash(Parent) + '(2) *', F) then
    try
      repeat
        if (F.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0 then
          VpDataModinfo(AddBackslash(Parent) + F.Name, Found);
      until not FindNext(F);
    finally
      FindClose(F);
    end;
    if Found.Count = 0 then
    begin
      Report.Add('Vox Populi''s data files: not checked (no .modinfo file in ' + CpDir + ').');
      Exit;
    end;
    Bad := '';
    NBad := 0;
    for I := 0 to Found.Count - 1 do
      if Pos(RowField(Found[I], 1), Want) = 0 then
      begin
        if Bad <> '' then
          Bad := Bad + ' and ';
        Bad := Bad + RowField(Found[I], 0);
        NBad := NBad + 1;
      end;
    if NBad = 0 then
    begin
      Report.Add('Vox Populi''s data files: those of the Vox Populi ' + Rel + ' release (' + IntToStr(Found.Count) + ' .modinfo files checked).');
      Exit;
    end;
    if NBad = 1 then
      Bad := Bad + ' is'
    else
      Bad := Bad + ' are';
    VpDataWarn := 'Vox Populi''s data files are not those of the Vox Populi ' + Rel + ' release: ' + Bad + ' not the release''s, although Vox Populi''s DLL is. This is development data, not a release (for example Vox Populi''s files taken from its source repository between two releases), or files changed by hand. A game saved with the release''s files may not load with these files, and a game saved with these files may not load with the release''s, with or without this patch.';
    VpDataFix := 'To play the Vox Populi ' + Rel + ' release, install it from ' + RowField(Row, 2) + ' (its own installer puts the release''s files in place), then run this installer again. To keep these files, go on: the patch runs them with the game DLL of Vox Populi ' + Rel + ', as Vox Populi''s own DLL here does. This installer does not change them.';
  finally
    Found.Free;
  end;
  if WizardSilent then
    Report.Add('WARNING: ' + VpDataWarn + ' ' + VpDataFix + ' (Silent install: installed anyway.)')
  else
    Report.Add('WARNING: ' + VpDataWarn + ' ' + VpDataFix + ' (The next page asks whether to go on.)');
end;

{ ticket 0872: the configurations that write the patch's settings into config.ini (vp64helper on: i2 and i3) }
function ConfigWritesConfigIni: Boolean;
begin
  Result := ('{#P64Config}' = 'i2') or ('{#P64Config}' = 'i3');
end;

{ ticket 0872 (K15): the finished page's paragraph on the grey world, for the configurations that change config.ini }
function GreyWorldText: String;
begin
  Result := '';
  if not ConfigWritesConfigIni then
    Exit;
  Result := 'If every game shows a grey or flat red map without terrain, the game has loaded another DLL than the patch''s while config.ini keeps the patch''s settings: Vox Populi was installed again over the patch, or, with Vox Populi as a modpack, mods were activated in MODS. Run this installer again after every Vox Populi install, and with the modpack form activate nothing in MODS. "vp64helper.exe status" in ' + CpDir + ' says which DLL the game will load; "vp64helper.exe off" there puts your own game settings back.';
  if GreyWarn <> '' then
    Result := 'WARNING: ' + GreyWarn + #13#10#13#10 + Result;
end;

{ The folder of a patch installed by hand (INSTALL-FIRST-PLAYABLE.md: no record; a kept CvGameCore_Expansion2_x86.dll and
  vpproxy.ini beside VP's DLL), in the mods form or a modpack of the game folder given so far; '' when none. }
function HandInstall: String;
var
  Hits: TStringList;
  I: Integer;
begin
  Result := '';
  Hits := TStringList.Create;
  try
    FindVp(Hits);
    for I := 0 to Hits.Count - 1 do
      if P64KeptDll(RowField(Hits[I], 1)) <> '' then
      begin
        Result := RowField(Hits[I], 1);
        Exit;
      end;
  finally
    Hits.Free;
  end;
end;

{ The installed runtime's version 'major.minor.build' and whether it is installed; test mode: /P64RUNTIME=ok|missing|old. }
function RuntimeState(var Have: String): Boolean;
var
  Inst, Maj, Min, Bld: Cardinal;
  Fake: String;
begin
  Result := False;
  Have := '';
  if TestMode then
  begin
    Fake := Lowercase(ExpandConstant('{param:P64RUNTIME|ok}'));
    if Fake = 'missing' then
      Exit;
    if Fake = 'old' then
    begin
      Have := '14.0.24215';
      Result := ({#P64MinVCMajor} < 14) or (({#P64MinVCMajor} = 14) and ({#P64MinVCMinor} <= 0));
      Exit;
    end;
    Have := '{#P64MinVC} (test mode)';
    Result := True;
    Exit;
  end;
  if not IsWin64 then
    Exit;
  if not RegQueryDWordValue(HKLM64, RuntimeKey, 'Installed', Inst) or (Inst <> 1) then
    Exit;
  if not RegQueryDWordValue(HKLM64, RuntimeKey, 'Major', Maj) then
    Exit;
  if not RegQueryDWordValue(HKLM64, RuntimeKey, 'Minor', Min) then
    Min := 0;
  if not RegQueryDWordValue(HKLM64, RuntimeKey, 'Bld', Bld) then
    Bld := 0;
  Have := IntToStr(Maj) + '.' + IntToStr(Min) + '.' + IntToStr(Bld);
  Result := (Maj > {#P64MinVCMajor}) or ((Maj = {#P64MinVCMajor}) and (Min >= {#P64MinVCMinor}));
end;

function CanWrite(const Dir: String): Boolean;
var
  T: String;
begin
  T := AddBackslash(Dir) + 'vp64-write-test.tmp';
  Result := SaveStringToFile(T, 'vp64 write test', False);
  if Result then
    DeleteFile(T);
end;

function ConfigIniOk: Boolean;
var
  S: AnsiString;
begin
  Result := LoadStringFromFile(AddBackslash(MyGames) + 'config.ini', S) and (Pos('[DisableSystems]', String(S)) > 0);
end;

{ Ticket 5564 (fork #88): a read-only config.ini (a common Civilization V tweak) made `vp64helper on` refuse with exit
  code 1 after the whole copy, and the install was undone with no reason the player could see. }
function PageGetFileAttributes(lpFileName: String): Integer;
  external 'GetFileAttributesW@kernel32.dll stdcall';  // export-check: allow=e-mail (an Inno Setup import)

function ConfigIniReadOnly: Boolean;
var
  A: Integer;
begin
  A := PageGetFileAttributes(AddBackslash(MyGames) + 'config.ini');
  Result := (A <> -1) and ((A and 1) <> 0);   { FILE_ATTRIBUTE_READONLY }
end;

{ ticket 0955: after this install, the Vox Populi not chosen has Vox Populi's own DLL: it has no copy of the patch, or
  its copy is the recorded install that this install removes first }
function OtherWithoutPatch: Boolean;
begin
  Result := (OtherCp <> '') and ((P64KeptDll(OtherCp) = '') or
    (CompareText(RemoveBackslashUnlessRoot(OtherCp), RemoveBackslashUnlessRoot(MovedFrom)) = 0));
end;

{ ticket 0955: on Remove, every other copy of the patch beside a Vox Populi DLL (the mods or a modpack; a modpack that
  Vox Populi's Modpack Maker made from mods with the patch holds one) is named: one removal takes one copy }
procedure NameOtherCopies(Report: TStringList; const Removed: String);
var
  Hits: TStringList;
  I: Integer;
  Cp: String;
begin
  Hits := TStringList.Create;
  try
    FindVp(Hits);
    for I := 0 to Hits.Count - 1 do
    begin
      Cp := RowField(Hits[I], 1);
      if (CompareText(RemoveBackslashUnlessRoot(Cp), RemoveBackslashUnlessRoot(Removed)) <> 0) and (P64KeptDll(Cp) <> '') then
        Report.Add('Another copy of the patch is in ' + Cp + ' (' + RowField(Hits[I], 0) + ' form; a modpack that Vox Populi''s Modpack Maker made from mods with the patch, or a patch installed by hand): this removal leaves it; run this installer again and choose Remove to remove it too.');
    end;
  finally
    Hits.Free;
  end;
end;

{ All checks of installer-notes 4.2-4.5 in their order. Report gets one line per check. Returns '' when all pass,
  else the refusal text; LinkOut is set when the refusal carries a link the player may open. AskRuntime: interactive
  Continue/Stop for a missing runtime. }
function RunChecks(Report: TStringList; AskRuntime: Boolean; var LinkOut: String): String;
var
  Hits: TStringList;
  Msg, Have, Row, Kept, VpVer, Names: String;
  I: Integer;
begin
  Result := '';
  LinkOut := '';
  VpForm := ''; CpDir := ''; VpHash := ''; Variant := ''; VpSeen := ''; GreyWarn := ''; VpuiWarn := ''; VpuiFix := ''; VpDataWarn := ''; VpDataFix := '';
  OtherForm := ''; OtherCp := ''; MovedFrom := '';
  VpFixApplies := False;
  { 4.2: the game must not run (install and remove) }
  Msg := RunningGame;
  if Msg <> '' then
  begin
    Result := 'Civilization V is running (' + Msg + '). Close the game, then click Next again.';
    Exit;
  end;
  Report.Add('Civilization V is not running.');
  Found := P64FindInstalled(MyGames, FoundCpDir, FoundRelease, FoundVariant);
  if IsRemove then
  begin
    if not Found then
    begin
      FoundCpDir := HandInstall;
      FoundRelease := 'installed by hand';
      FoundVariant := '';
      if FoundCpDir = '' then
      begin
        Result := 'The patch is not installed under ' + MyGames + ' (no install record, and no patch installed by hand beside Vox Populi''s DLL): there is nothing to remove.';
        { ticket 0872 (K15): the patch's files are gone (Vox Populi installed again over it) while config.ini keeps the
          patch's settings: vp64-config-side.ini beside config.ini exists exactly while the switch is on }
        if FileExists(AddBackslash(MyGames) + 'vp64-config-side.ini') then
          Result := Result + ' But ' + AddBackslash(MyGames) + 'config.ini still holds the patch''s settings (the patch''s vp64-config-side.ini is beside it), so every game shows a grey or flat red map without terrain. To put your own settings back, choose Install (it puts the patch back in place and keeps your own settings recorded), then run this installer again and choose Remove: the removal puts your own settings back.';
        Exit;
      end;
      Report.Add('The patch, installed by hand (no install record), is in ' + FoundCpDir + ': it will be removed.');
      NameOtherCopies(Report, FoundCpDir);
      Exit;
    end;
    Report.Add('The patch ' + FoundRelease + ' (' + VariantName(FoundVariant) + ') is installed in ' + FoundCpDir + ': it will be removed.');
    NameOtherCopies(Report, FoundCpDir);
    Exit;
  end;
  if not GameFolderOk(GameDir, Msg) then
  begin
    Result := Msg;
    Exit;
  end;
  Report.Add('Game folder: ' + GameDir);
  { ticket 0588: the game EXE must be a build the patch knows (install only; a removal works on any build) }
  Msg := ExeBuildCheck(GameDir, Report, LinkOut);
  if Msg <> '' then
  begin
    Result := Msg;
    Exit;
  end;
  { 4.3.1: find Vox Populi, exactly once; or (ticket 0955) once in MODS and once in a modpack, with the player's choice }
  Hits := TStringList.Create;
  try
    FindVp(Hits);
    if Hits.Count = 0 then
    begin
      Result := 'Vox Populi was not found in ' + AddBackslash(MyGames) + 'MODS or in a modpack under ' + AddBackslash(GameDir) + 'Assets\DLC. This patch is an add-on to Vox Populi {#P64VPVersion}: install it from {#P64VPLink}, start the game once with it, then run this installer again.';
      LinkOut := '{#P64VPLink}';
      Exit;
    end;
    Names := '';
    for I := 0 to Hits.Count - 1 do
      Names := Names + #13#10 + '  ' + RowField(Hits[I], 1) + ' (' + RowField(Hits[I], 0) + ' form)';
    if (Hits.Count = 2) and (RowField(Hits[0], 0) = 'mods') and (RowField(Hits[1], 0) = 'modpack') then
    begin
      { ticket 0955: the mods and one modpack (a multiplayer player keeps the mods to make modpacks): the player chooses }
      VpForm := ChosenForm;
      if VpForm = '' then
      begin
        Result := 'Vox Populi is installed more than once:' + Names + #13#10 + 'The patch goes into one of them: choose the modpack (recommended for multiplayer) or the mods on the page "Which Vox Populi", or in a silent run with /VPFORM=modpack or /VPFORM=mods.';
        Exit;
      end;
      if VpForm = 'modpack' then
      begin
        CpDir := RowField(Hits[1], 1);
        OtherForm := 'mods';
        OtherCp := RowField(Hits[0], 1);
      end
      else
      begin
        CpDir := RowField(Hits[0], 1);
        OtherForm := 'modpack';
        OtherCp := RowField(Hits[1], 1);
      end;
      if WizardSilent then
        Msg := '/VPFORM=' + VpForm
      else
        Msg := 'chosen on the page "Which Vox Populi"';
      Report.Add('Vox Populi is in the mods (' + RowField(Hits[0], 1) + ') and in the modpack ' + PackName(RowField(Hits[1], 1)) + ' (' + RowField(Hits[1], 1) + '): the patch goes into the ' + VpForm + ' (' + Msg + '); the other Vox Populi stays as it is.');
      if (P64KeptDll(OtherCp) <> '') and not (Found and (CompareText(RemoveBackslashUnlessRoot(FoundCpDir), RemoveBackslashUnlessRoot(OtherCp)) = 0)) then
        Report.Add('The other Vox Populi holds a copy of the patch: ' + OtherCp + ' has CvGameCore_Expansion2_x86.dll and vpproxy.ini beside Vox Populi''s DLL (a modpack that Vox Populi''s Modpack Maker made from mods with the patch, or a patch installed by hand). This install does not change it; to update or remove it, run this installer again and choose the ' + OtherForm + '.');
    end
    else if Hits.Count > 1 then
    begin
      Result := 'Vox Populi is installed more than once:' + Names + #13#10 + 'Keep one, then run this installer again.';
      if Hits.Count > 2 then
        Result := Result + ' (The installer offers a choice only between the mods and one modpack.)';
      Exit;
    end
    else
    begin
      VpForm := RowField(Hits[0], 0);
      CpDir := RowField(Hits[0], 1);
      if (VpFormParam <> '') and (VpFormParam <> VpForm) then
      begin
        Result := '/VPFORM=' + VpFormParam + ' was given, but Vox Populi was found only in the ' + VpForm + ' form (' + CpDir + '). Leave /VPFORM out, or name the form that is there.';
        Exit;
      end;
    end;
  finally
    Hits.Free;
  end;
  { ticket 0955: one install at a time (one install record per My Games folder): a recorded install elsewhere goes first }
  if Found and (CompareText(RemoveBackslashUnlessRoot(FoundCpDir), RemoveBackslashUnlessRoot(CpDir)) <> 0) then
  begin
    MovedFrom := FoundCpDir;
    Report.Add('The patch ' + FoundRelease + ' installed in ' + FoundCpDir + ' is removed from there first: the patch is installed in one place at a time.');
  end;
  { ticket 0955: a copy of the patch without this installer's record where the patch goes (a modpack made by the Modpack
    Maker from mods with the patch, or a hand install): install.iss replaces it (P64RemoveHand, then the install) }
  if (P64KeptDll(CpDir) <> '') and not (Found and (MovedFrom = '')) then
    Report.Add(CpDir + ' holds a copy of the patch without an install record (a modpack that Vox Populi''s Modpack Maker made from mods with the patch, or a patch installed by hand): this install replaces it with ' + '{#P64Release}' + ' and records it, so that a removal gives Vox Populi''s own DLL back.');
  { ticket 0872 (K15): another game DLL in MODS is named, not refused (a mod of the player's may carry one) }
  Hits := TStringList.Create;
  try
    if DirExists(AddBackslash(MyGames) + 'MODS') then
      OtherGameDlls(AddBackslash(MyGames) + 'MODS', 2, CpDir, Hits);
    for I := 0 to Hits.Count - 1 do
      Report.Add('Another game DLL is in MODS: ' + Hits[I] + ' (when its mods are activated, the game loads it instead of the patch''s).');
    if Hits.Count > 0 then
    begin
      GreyWarn := 'Another game DLL is in your MODS folder (' + Hits[0];
      if Hits.Count > 1 then
        GreyWarn := GreyWarn + ' and ' + IntToStr(Hits.Count - 1) + ' more';
      GreyWarn := GreyWarn + '). When the mods that hold it are activated, the game loads that DLL instead of the patch''s';
      if ConfigWritesConfigIni then
        GreyWarn := GreyWarn + ', and every game shows a grey or flat red map without terrain';
      if VpForm = 'modpack' then
        GreyWarn := GreyWarn + '. With Vox Populi as a modpack, activate nothing in MODS: start games from the main menu, not from the Mods menu, or remove the copy in MODS.'
      else
        GreyWarn := GreyWarn + '. Keep only one Vox Populi in MODS, and activate only that one.';
      { ticket 0955: the patch chosen for the modpack while Vox Populi stays in MODS to make modpacks from }
      if (OtherForm = 'mods') and OtherWithoutPatch then
      begin
        GreyWarn := GreyWarn + ' To make a new modpack from the mods with Vox Populi''s Modpack Maker';
        if ConfigWritesConfigIni then
          GreyWarn := GreyWarn + ', run "vp64helper.exe off" in ' + CpDir + ' first (so that the map is drawn while you make it), make the modpack,'
        else
          GreyWarn := GreyWarn + ', make it,';
        GreyWarn := GreyWarn + ' then run this installer again and choose the modpack: the Modpack Maker replaces the modpack''s folder, and the patch with it.';
      end;
    end;
  finally
    Hits.Free;
  end;
  { ticket 0955: the patch chosen for the mods while a modpack keeps Vox Populi's own DLL: a game with that modpack (a
    multiplayer game) loads the modpack's DLL, and with the patch's settings in config.ini (i2, i3) its map is grey (K15) }
  if (OtherForm = 'modpack') and OtherWithoutPatch then
  begin
    Report.Add('The modpack ' + PackName(OtherCp) + ' keeps Vox Populi''s own 32-bit DLL: a game with that modpack (a multiplayer game) runs without the patch.');
    if ConfigWritesConfigIni then
    begin
      if GreyWarn <> '' then
        GreyWarn := GreyWarn + #13#10#13#10;
      GreyWarn := GreyWarn + 'The modpack ' + PackName(OtherCp) + ' keeps Vox Populi''s own DLL: a game with that modpack loads it while config.ini holds the patch''s settings, and shows a grey or flat red map without terrain. For multiplayer, run this installer again and choose the modpack; or run "vp64helper.exe off" in ' + CpDir + ' before a game with the modpack, and "vp64helper.exe on" after it.';
    end;
  end;
  { ticket 0872 (K15): an earlier install's settings in config.ini with its files gone (Vox Populi installed again over it) }
  if not Found and (HandInstall = '') and FileExists(AddBackslash(MyGames) + 'vp64-config-side.ini') then
    Report.Add('config.ini still holds the settings of an earlier install of the patch whose files are gone (Vox Populi was installed again over it; every game shows a grey or flat red map without terrain until then). This install puts the patch back in place; your own settings stay recorded, and a removal puts them back.');
  { 4.3.2: identify it by the SHA-256 of its DLL, or of the kept DLL when the patch is installed there }
  Kept := P64KeptDll(CpDir);
  if Kept <> '' then
    VpSeen := Kept
  else
    VpSeen := AddBackslash(CpDir) + VpDll;
  VpHash := Sha(VpSeen);
  Report.Add('Vox Populi (' + VpForm + ' form): ' + VpSeen + ', SHA-256 ' + VpHash);
  { 4.3.3: the variant by the hash }
  if X86Std.IndexOf(VpHash) >= 0 then
    Variant := 'std'
  else if X86M43.IndexOf(VpHash) >= 0 then
    Variant := 'm43'
  else
  begin
    Row := VersionRow(VpHash);
    if Row <> '' then
    begin
      VpVer := ReleaseVersion(RowField(Row, 0));
      if RowField(Row, 1) = '43' then
        VpVer := VpVer + ' (43 civilizations)';
      if ReleaseVersion(RowField(Row, 0)) = '{#P64VPVersion}' then
        Result := 'Your Vox Populi is ' + VpVer + ', and this installer has no variant for it. This patch is for Vox Populi {#P64VPVersion}: {#P64VPLink}'
      else
      begin
        Result := 'This patch is for Vox Populi {#P64VPVersion}. Your Vox Populi is ' + VpVer + '. Install Vox Populi {#P64VPVersion} from {#P64VPLink} and run this installer again.';
        { ticket 0767: a Vox Populi release that cannot load the saves of the one found (build_installer.py SAVE_NOTES) }
        if ('{#P64VPSaveFrom}' <> '') and (ReleaseVersion(RowField(Row, 0)) = '{#P64VPSaveFrom}') then
          Result := Result + ' {#P64VPSaveNote}';
      end;
    end
    else
      Result := 'Your Vox Populi DLL is not one of a Vox Populi release (a newer release, a modified DLL, or a DLL of another mod). This patch is for Vox Populi {#P64VPVersion}: {#P64VPLink}';
    LinkOut := '{#P64VPLink}';
    Exit;
  end;
  Report.Add('Vox Populi {#P64VPVersion}: ' + VariantName(Variant) + ' of the patch fits it.');
  { ticket 5493: Vox Populi's data files are the release's (by its .modinfo files): a warning, never a refusal }
  VpDataCheck(Report, VersionRow(VpHash));
  { ticket 5096: Vox Populi's interface files for this Vox Populi: a warning, never a refusal }
  VpuiCheck(Report);
  { ticket 0638 (D225): Vox Populi's own Lua fixes apply when its DLL is one the fix table names }
  VpFixApplies := ({#P64HasVpFix} = 1) and (VpFixDlls.IndexOf(VpHash) >= 0);
  if VpFixApplies then
    Report.Add('{#P64VpFixReport}');
  { 4.5: write access to the folder of the VP DLL }
  if not CanWrite(CpDir) then
  begin
    Result := 'The installer cannot write into ' + CpDir + '. Make the folder writable for your Windows user (it needs no administrator rights when the game is in a Steam library you own), then run this installer again.';
    Exit;
  end;
  Report.Add('The folder can be written: ' + CpDir);
  { 4.5: i2 and i3 only, config.ini with [DisableSystems] }
  if ('{#P64Config}' = 'i2') or ('{#P64Config}' = 'i3') then
  begin
    if not ConfigIniOk then
    begin
      Result := 'Start the game once with Vox Populi, then run this installer again (' + AddBackslash(MyGames) + 'config.ini with its [DisableSystems] section is needed).';
      Exit;
    end;
    Report.Add('config.ini has its [DisableSystems] section.');
    if ConfigIniReadOnly then   { ticket 5564 (fork #88) }
    begin
      Result := AddBackslash(MyGames) + 'config.ini is read-only, so the patch cannot write its settings into it. Clear its Read-only box (right-click the file, Properties), then run this installer again.';
      Exit;
    end;
    Report.Add('config.ini can be written.');
  end;
  { 4.4: the runtime, last: Continue or Stop }
  if RuntimeState(Have) then
    Report.Add('Microsoft Visual C++ x64 runtime ' + Have + ' (at least {#P64MinVC} is needed).')
  else
  begin
    Msg := 'The patch needs the Microsoft Visual C++ 2015-2022 x64 runtime, version {#P64MinVC} or later';
    if Have <> '' then
      Msg := Msg + ' (this computer has ' + Have + ')';
    Msg := Msg + '. Download it from Microsoft: ' + RuntimeLink;
    if not RuntimeContinue then
    begin
      if AskRuntime and not WizardSilent then
      begin
        if MsgBox(Msg + #13#10#13#10 + 'Continue now and install the runtime later (Yes), or stop here (No)?', mbConfirmation, MB_YESNO) = IDYES then
          RuntimeContinue := True
        else
          OpenLink(RuntimeLink);
      end;
      if not RuntimeContinue then
      begin
        Result := Msg + '. Install it, then run this installer again.';
        Exit;
      end;
    end;
    Report.Add(Msg + ' (continued: install it before you play).');
  end;
end;

{ ---------------------------------------------------------------- the options page (one-off 9081) }

{ The data is payload.iss's P64OptData, written by build_installer.py from the staged server.exe's own option table
  (tools/installer/options_schema.py; installer-notes 16): OptOpts 'section|key|default|min|max|kind|start|locked|parent|title'
  (kind B = a checkbox, R = radio buttons, T = a text option as one checkbox with its default text in an eleventh field,
  ticket 0745: unticked writes Key = "", ticked keeps the player's own text or writes the default), OptHelp the help, OptVals 'option|lo|hi|caption' per radio button
  (ticket 5388: '...|caption|offer' on the "a to b" button that holds the release's offer for its number box), OptItems
  'S|section' or 'O|depth|option' in display order, OptPresets (ticket 6121) 'P|id|name|text' per preset button, each
  followed by its values 'V|option|value'. OptValue holds what the page shows; a box under a parent that is
  off is greyed but keeps its own tick. The list's State property cannot be written from a script (ISCC 6.2.2: "Read-only
  property", although the help lists it read write), and its Checked makes a parent's tick from its children's, so every
  option line is a sibling at level 1 and the tree is drawn by indenting the captions (OptionsPageCreate). }

function OptKey(I: Integer): String;
begin
  Result := RowField(OptOpts[I], 1);
end;

{ one-off 9081: the option's short title (Def::title) and the line's label, the title with the ini key beside it }
function OptTitle(I: Integer): String;
begin
  Result := RowField(OptOpts[I], 9);
end;

function OptLabel(I: Integer): String;
begin
  Result := OptTitle(I) + '   (' + OptKey(I) + ')';
end;

function OptNum(I, F: Integer): Integer;
begin
  Result := StrToIntDef(RowField(OptOpts[I], F), 0);
end;

function OptIsRadio(I: Integer): Boolean;
begin
  Result := RowField(OptOpts[I], 5) = 'R';
end;

{ ticket 0745 (D255 G1): a text option, shown as one checkbox: ticked (1) = its text in force, unticked (0) = "" }
function OptIsText(I: Integer): Boolean;
begin
  Result := RowField(OptOpts[I], 5) = 'T';
end;

{ a text option's default text (its row's eleventh field) }
function OptTextDefault(I: Integer): String;
begin
  Result := RowField(OptOpts[I], 10);
end;

{ the value of a text option's line after its '=' (S trimmed): between the double quotes when it starts with one (an
  unclosed quote: all of it), else up to an inline ' ;' or ' #' comment, trimmed (the rules of docs/OPTIONS.md) }
function OptTextOfLine(const S: String): String;
var
  P: Integer;
begin
  if (Length(S) >= 1) and (S[1] = '"') then
  begin
    Result := Copy(S, 2, Length(S));
    P := Pos('"', Result);
    if P > 0 then
      Result := Copy(Result, 1, P - 1);
    Exit;
  end;
  Result := S;
  P := Pos(' ;', Result);
  if P = 0 then P := Pos(' #', Result);
  if P > 0 then
    Result := Copy(Result, 1, P - 1);
  Result := Trim(Result);
end;

{ the choice a text option's value gives: '""' for 0, the default text quoted for 1 }
function OptTextChoice(I, V: Integer): String;
begin
  if V = 0 then
    Result := '""'
  else
    Result := '"' + OptTextDefault(I) + '"';
end;

function OptLocked(I: Integer): Boolean;
begin
  Result := RowField(OptOpts[I], 7) = '1';
end;

function OptParent(I: Integer): Integer;
begin
  Result := StrToIntDef(RowField(OptOpts[I], 8), -1);
end;

{ the option of a key (case-insensitive), or -1 }
function OptFind(const Key: String): Integer;
var
  I: Integer;
begin
  Result := -1;
  for I := 0 to OptOpts.Count - 1 do
    if CompareText(OptKey(I), Key) = 0 then
    begin
      Result := I;
      Exit;
    end;
end;

{ whether the option is usable: every option above it is on }
function OptEnabled(I: Integer): Boolean;
var
  P: Integer;
begin
  Result := True;
  P := OptParent(I);
  while P >= 0 do
  begin
    if OptValue[P] = 0 then
    begin
      Result := False;
      Exit;
    end;
    P := OptParent(P);
  end;
end;

{ ticket 6121: the line under the preset buttons until one is clicked }
function OptPresetHelp: String;
begin
  Result := 'A preset sets many options at once. You can still change single options after it.';
end;

{ The starting values: the table's default with the release's option set (OptOpts' start field), then every
  uncommented "Key = value" line of the player's VP64Options.ini that the patch would take (a known key, a whole
  number in its range; the last one counts, as the proxy reads it). The option `vp64helper on` owns keeps its start. }
procedure OptLoad(const MG: String);
var
  L: TArrayOfString;
  I, J, P, V: Integer;
  T, K, S: String;
begin
  SetArrayLength(OptValue, OptOpts.Count);
  SetArrayLength(OptTxtOwn, OptOpts.Count);
  for I := 0 to OptOpts.Count - 1 do
  begin
    OptValue[I] := OptNum(I, 6);
    OptTxtOwn[I] := False;
  end;
  SetArrayLength(OptRowText, OptVals.Count);
  for J := 0 to OptVals.Count - 1 do
    OptRowText[J] := '';
  OptLoadedFor := MG;
  OptPresetLine.Caption := OptPresetHelp;   { ticket 6121: no preset has set these values }
  if LoadStringsFromFile(AddBackslash(MG) + 'VP64Options.ini', L) then
    for J := 0 to GetArrayLength(L) - 1 do
    begin
      T := Trim(L[J]);
      if (T = '') or (T[1] = ';') or (T[1] = '#') or (T[1] = '[') then
        Continue;
      P := Pos('=', T);
      if P = 0 then
        Continue;
      K := Trim(Copy(T, 1, P - 1));
      S := Trim(Copy(T, P + 1, Length(T)));
      I := OptFind(K);
      if (I >= 0) and OptIsText(I) then
      begin
        { ticket 0745: "" unticks the box; any other text ticks it, and a text of the player's own is kept }
        S := OptTextOfLine(S);
        OptTxtOwn[I] := (S <> '') and (S <> OptTextDefault(I));
        if S = '' then
          OptValue[I] := 0
        else
          OptValue[I] := 1;
        Log('options page: ' + OptKey(I) + ' = "' + S + '" from ' + AddBackslash(MG) + 'VP64Options.ini');
        Continue;
      end;
      P := Pos(' ;', S);
      if P = 0 then P := Pos(' #', S);
      if P > 0 then
        S := Trim(Copy(S, 1, P - 1));
      if (Length(S) >= 2) and (S[1] = '"') and (S[Length(S)] = '"') then
        S := Trim(Copy(S, 2, Length(S) - 2));
      I := OptFind(K);
      if (I < 0) or OptLocked(I) or (S = '') then
        Continue;
      V := StrToIntDef(S, -2147483647);
      if (V = -2147483647) or (V < OptNum(I, 3)) or (V > OptNum(I, 4)) then
        Continue;
      OptValue[I] := V;
      Log('options page: ' + OptKey(I) + ' = ' + IntToStr(V) + ' from ' + AddBackslash(MG) + 'VP64Options.ini');
    end;
  { the number boxes start at the value when it lies in their range; else (ticket 5388, D392) at the release's offer,
    the row's fifth field when it has one, so that choosing the range writes the offered value }
  for J := 0 to OptVals.Count - 1 do
  begin
    I := StrToIntDef(RowField(OptVals[J], 0), 0);
    if (StrToIntDef(RowField(OptVals[J], 1), 0) < StrToIntDef(RowField(OptVals[J], 2), 0)) and
       (OptValue[I] >= StrToIntDef(RowField(OptVals[J], 1), 0)) and (OptValue[I] <= StrToIntDef(RowField(OptVals[J], 2), 0)) then
      OptRowText[J] := IntToStr(OptValue[I])
    else if RowField(OptVals[J], 4) <> '' then
      OptRowText[J] := RowField(OptVals[J], 4);
  end;
end;

{ the list's ticks and greying from OptValue }
procedure OptRefresh;
var
  K, I, J: Integer;
  On, En: Boolean;
begin
  for K := 0 to OptList.Items.Count - 1 do
  begin
    I := OptItemOpt[K];
    if I < 0 then
      Continue;
    En := OptEnabled(I) and not OptLocked(I);
    J := OptItemVal[K];
    if J >= 0 then
      On := (OptValue[I] >= StrToIntDef(RowField(OptVals[J], 1), 0)) and (OptValue[I] <= StrToIntDef(RowField(OptVals[J], 2), 0))
    else
      On := OptValue[I] <> 0;
    if OptIsRadio(I) and (J < 0) then
    begin
      OptList.ItemEnabled[K] := En;   { the radio option's own line: a group, no tick }
      Continue;
    end;
    OptList.ItemEnabled[K] := En;
    if OptList.Checked[K] <> On then
      OptList.Checked[K] := On;
  end;
end;

{ the description and the number box for the selected line }
procedure OptShow;
var
  K, I, J: Integer;
begin
  K := OptList.ItemIndex;
  OptNumRow := -1;
  OptNumLabel.Visible := False;
  OptNumBox.Visible := False;
  if (K < 0) or (K >= OptList.Items.Count) then
    Exit;
  I := OptItemOpt[K];
  if I < 0 then
  begin
    OptDesc.Lines.Text := 'The options of the patch''s ' + OptList.ItemCaption[K] + ' section in VP64Options.ini. Select an option to read what it does.';
    Exit;
  end;
  if OptIsText(I) then
    OptDesc.Lines.Text := OptTitle(I) + ': ' + OptKey(I) + ' ([' + RowField(OptOpts[I], 0) + '] in VP64Options.ini; default "' + OptTextDefault(I) + '"; unticked writes "")' + #13#10 + OptHelp[I]
  else
    OptDesc.Lines.Text := OptTitle(I) + ': ' + OptKey(I) + ' ([' + RowField(OptOpts[I], 0) + '] in VP64Options.ini; default ' + RowField(OptOpts[I], 2) + ')' + #13#10 + OptHelp[I];
  J := OptItemVal[K];
  if (J >= 0) and (StrToIntDef(RowField(OptVals[J], 1), 0) < StrToIntDef(RowField(OptVals[J], 2), 0)) then
  begin
    OptNumRow := J;
    OptNumLabel.Caption := OptKey(I) + ', a value from ' + RowField(OptVals[J], 1) + ' to ' + RowField(OptVals[J], 2) + ':';
    OptNumBox.Text := OptRowText[J];
    OptNumLabel.Visible := True;
    OptNumBox.Visible := True;
    OptNumBox.Enabled := OptEnabled(I) and not OptLocked(I);
  end;
end;

{ a tick, or a radio button chosen: the clicked line's option takes the new value; then the list is redrawn from the
  values }
procedure OptClickCheck(Sender: TObject);
var
  K, I, J, Lo, Hi, V: Integer;
begin
  K := OptList.ItemIndex;
  if (K < 0) or (K >= OptList.Items.Count) then
    Exit;
  I := OptItemOpt[K];
  if (I < 0) or OptLocked(I) then
  begin
    OptRefresh;
    Exit;
  end;
  J := OptItemVal[K];
  if J >= 0 then
  begin
    if OptList.Checked[K] then
    begin
      Lo := StrToIntDef(RowField(OptVals[J], 1), 0);
      Hi := StrToIntDef(RowField(OptVals[J], 2), 0);
      V := StrToIntDef(OptRowText[J], Lo);
      if (V < Lo) or (V > Hi) then
        V := Lo;
      if Lo < Hi then
        OptRowText[J] := IntToStr(V);
      OptValue[I] := V;
    end;
  end
  else if not OptIsRadio(I) then
  begin
    if OptList.Checked[K] then
      OptValue[I] := 1
    else
      OptValue[I] := 0;
  end;
  OptRefresh;
  OptShow;
end;

{ ticket 6121: the preset in row P of OptPresets, as the game's options menu applies it: its values into the page, every
  option it does not name left as it stands. Nothing is written before the install. }
procedure OptPresetApply(P: Integer);
var
  K, I, J, V, N: Integer;
  Name, Did: String;
begin
  Name := RowField(OptPresets[P], 2);
  N := 0;
  K := P + 1;
  while (K < OptPresets.Count) and (RowField(OptPresets[K], 0) = 'V') do
  begin
    I := StrToIntDef(RowField(OptPresets[K], 1), 0);
    V := StrToIntDef(RowField(OptPresets[K], 2), 0);
    if OptValue[I] <> V then
    begin
      OptValue[I] := V;
      N := N + 1;
    end;
    { the number box of the "a to b" button that holds the value (OptCheck reads the value from it) }
    for J := 0 to OptVals.Count - 1 do
      if (StrToIntDef(RowField(OptVals[J], 0), -1) = I) and
         (StrToIntDef(RowField(OptVals[J], 1), 0) < StrToIntDef(RowField(OptVals[J], 2), 0)) and
         (V >= StrToIntDef(RowField(OptVals[J], 1), 0)) and (V <= StrToIntDef(RowField(OptVals[J], 2), 0)) then
        OptRowText[J] := IntToStr(V);
    K := K + 1;
  end;
  OptRefresh;
  OptShow;   { the selected line's number box; the description is the preset's }
  if N = 0 then
    Did := 'every option it sets already had its value.'
  else if N = 1 then
    Did := '1 option changed.'
  else
    Did := IntToStr(N) + ' options changed.';
  OptPresetLine.Caption := Name + ' applied: ' + Did;
  OptDesc.Lines.Text := Name + #13#10 + RowField(OptPresets[P], 3) + #13#10#13#10 +
    'You can still change single options in the list. An option the preset does not name keeps the value it had. ' +
    'Nothing is written before you install.';
  Log('options page: preset ' + RowField(OptPresets[P], 1) + ' applied, ' + IntToStr(N) + ' options changed');
end;

procedure OptPresetClick(Sender: TObject);
begin
  OptPresetApply(TNewButton(Sender).Tag);
end;

procedure OptClick(Sender: TObject);
begin
  OptShow;
end;

{ the number box: its text is kept for its radio button, and is the value while that button is chosen }
procedure OptNumChange(Sender: TObject);
var
  I, V: Integer;
begin
  if OptNumRow < 0 then
    Exit;
  OptRowText[OptNumRow] := Trim(OptNumBox.Text);
  I := StrToIntDef(RowField(OptVals[OptNumRow], 0), 0);
  V := StrToIntDef(OptRowText[OptNumRow], -2147483647);
  if (V >= StrToIntDef(RowField(OptVals[OptNumRow], 1), 0)) and (V <= StrToIntDef(RowField(OptVals[OptNumRow], 2), 0)) and
     (OptValue[I] >= StrToIntDef(RowField(OptVals[OptNumRow], 1), 0)) and (OptValue[I] <= StrToIntDef(RowField(OptVals[OptNumRow], 2), 0)) then
    OptValue[I] := V;
end;

{ '' when every chosen "a to b" button has a whole number in its range in its box, else the message }
function OptCheck: String;
var
  J, I, Lo, Hi, V: Integer;
begin
  Result := '';
  for J := 0 to OptVals.Count - 1 do
  begin
    I := StrToIntDef(RowField(OptVals[J], 0), 0);
    Lo := StrToIntDef(RowField(OptVals[J], 1), 0);
    Hi := StrToIntDef(RowField(OptVals[J], 2), 0);
    if (Lo >= Hi) or (OptValue[I] < Lo) or (OptValue[I] > Hi) or not OptEnabled(I) then
      Continue;
    V := StrToIntDef(OptRowText[J], -2147483647);
    if (V < Lo) or (V > Hi) then
    begin
      Result := OptKey(I) + ': type a whole number from ' + IntToStr(Lo) + ' to ' + IntToStr(Hi) + ' in the box below the list (it says "' + OptRowText[J] + '").';
      Exit;
    end;
    OptValue[I] := V;
  end;
end;

{ The page's choices into install.iss's arrays: every option but the one `vp64helper on` owns, with its value and the
  table's default. }
procedure OptToChoices;
var
  I, N: Integer;
begin
  SetArrayLength(P64OptSecs, 0);
  SetArrayLength(P64OptKeys, 0);
  SetArrayLength(P64OptVals, 0);
  SetArrayLength(P64OptDefs, 0);
  for I := 0 to OptOpts.Count - 1 do
  begin
    if OptLocked(I) then
      Continue;
    { ticket 0745: a ticked text box over the player's own text leaves that line as it is }
    if OptIsText(I) and (OptValue[I] <> 0) and (GetArrayLength(OptTxtOwn) = OptOpts.Count) and OptTxtOwn[I] then
      Continue;
    N := GetArrayLength(P64OptKeys);
    SetArrayLength(P64OptSecs, N + 1);
    SetArrayLength(P64OptKeys, N + 1);
    SetArrayLength(P64OptVals, N + 1);
    SetArrayLength(P64OptDefs, N + 1);
    P64OptSecs[N] := RowField(OptOpts[I], 0);
    P64OptKeys[N] := OptKey(I);
    if OptIsText(I) then
    begin
      P64OptVals[N] := OptTextChoice(I, OptValue[I]);
      P64OptDefs[N] := OptTextChoice(I, 1);
    end
    else
    begin
      P64OptVals[N] := IntToStr(OptValue[I]);
      P64OptDefs[N] := RowField(OptOpts[I], 2);
    end;
  end;
end;

{ Silent runs: /P64OPT=Section.Key=V;Section.Key=V (tests and test instances) into install.iss's arrays, checked
  against the data. '' when good (or absent), else why not. }
function OptFromParam(const Spec: String): String;
var
  S, Item, Sec, Key, Val: String;
  P, Q, I, V, N: Integer;
begin
  Result := '';
  SetArrayLength(P64OptSecs, 0);
  SetArrayLength(P64OptKeys, 0);
  SetArrayLength(P64OptVals, 0);
  SetArrayLength(P64OptDefs, 0);
  S := Spec;
  while S <> '' do
  begin
    P := Pos(';', S);
    if P = 0 then
      P := Length(S) + 1;
    Item := Trim(Copy(S, 1, P - 1));
    S := Copy(S, P + 1, Length(S));
    if Item = '' then
      Continue;
    Q := Pos('.', Item);
    P := Pos('=', Item);
    if (Q < 2) or (P < Q + 2) then
    begin
      Result := '/P64OPT: "' + Item + '" is not Section.Key=value';
      Exit;
    end;
    Sec := Copy(Item, 1, Q - 1);
    Key := Copy(Item, Q + 1, P - Q - 1);
    Val := Copy(Item, P + 1, Length(Item));
    I := OptFind(Key);
    V := StrToIntDef(Val, -2147483647);
    if (I < 0) or (CompareText(RowField(OptOpts[I], 0), Sec) <> 0) then
      Result := '/P64OPT: [' + Sec + '] ' + Key + ' is not an option of this build'
    else if OptLocked(I) then
      Result := '/P64OPT: [' + Sec + '] ' + Key + ' is set by `vp64helper on`, not by a choice'
    else if (V < OptNum(I, 3)) or (V > OptNum(I, 4)) then
      Result := '/P64OPT: ' + Key + ' = ' + Val + ' is not a whole number from ' + RowField(OptOpts[I], 3) + ' to ' + RowField(OptOpts[I], 4);
    if Result <> '' then
      Exit;
    { ticket 0745: a text option takes 0 (writes "") or 1 (leaves the player's file as it is: no choice) }
    if OptIsText(I) and (V = 1) then
      Continue;
    N := GetArrayLength(P64OptKeys);
    SetArrayLength(P64OptSecs, N + 1);
    SetArrayLength(P64OptKeys, N + 1);
    SetArrayLength(P64OptVals, N + 1);
    SetArrayLength(P64OptDefs, N + 1);
    P64OptSecs[N] := RowField(OptOpts[I], 0);
    P64OptKeys[N] := OptKey(I);
    if OptIsText(I) then
    begin
      P64OptVals[N] := OptTextChoice(I, V);
      P64OptDefs[N] := OptTextChoice(I, 1);
    end
    else
    begin
      P64OptVals[N] := IntToStr(V);
      P64OptDefs[N] := RowField(OptOpts[I], 2);
    end;
  end;
end;

{ the ready page's lines: the choices that differ from the table's defaults }
function OptReadyMemo(Space, NewLine: String): String;
var
  I: Integer;
begin
  Result := '';
  if GetArrayLength(OptValue) <> OptOpts.Count then
    Exit;
  for I := 0 to OptOpts.Count - 1 do
    if not OptLocked(I) and (OptValue[I] <> OptNum(I, 2)) then
    begin
      if OptIsText(I) then   { ticket 0745: unticked: "" }
        Result := Result + Space + '[' + RowField(OptOpts[I], 0) + '] ' + OptKey(I) + ' = ' + OptTextChoice(I, OptValue[I]) + NewLine
      else
        Result := Result + Space + '[' + RowField(OptOpts[I], 0) + '] ' + OptKey(I) + ' = ' + IntToStr(OptValue[I]) + NewLine;
    end;
  if Result = '' then
    Result := Space + 'every option at its default' + NewLine;
  Result := 'Options written into VP64Options.ini (with the release''s own settings):' + NewLine + Result + NewLine;
end;

{ THE PAGE'S LAYOUT: everything the page shows is made here, so that the look can be changed in one place. The preset
  buttons in one row with a line under them (ticket 6121), the list (a tree: sections, options, radio buttons under
  their option), the number box under it, the description below. }
procedure OptionsPageCreate(AfterID: Integer);
var
  K, I, J, Depth, N: Integer;
  DescH, NumH, PreH, Gap, Count: Integer;
  Indent: String;
  Button: TNewButton;
begin
  OptPage := CreateCustomPage(AfterID, 'Options', 'Choose the patch''s options. You can change them later in VP64Options.ini.');
  DescH := ScaleY(92);
  NumH := ScaleY(24);

  PreH := ScaleY(48);

  OptList := TNewCheckListBox.Create(OptPage);
  OptList.Parent := OptPage.Surface;
  OptList.Left := 0;
  OptList.Top := PreH;
  OptList.Width := OptPage.SurfaceWidth;
  OptList.Height := OptPage.SurfaceHeight - PreH - DescH - NumH - ScaleY(8);
  OptList.Anchors := [akLeft, akTop, akRight, akBottom];
  OptList.Flat := True;
  OptList.OnClickCheck := @OptClickCheck;
  OptList.OnClick := @OptClick;

  OptNumLabel := TNewStaticText.Create(OptPage);
  OptNumLabel.Parent := OptPage.Surface;
  OptNumLabel.Left := 0;
  OptNumLabel.Top := OptList.Top + OptList.Height + ScaleY(7);
  OptNumLabel.Anchors := [akLeft, akBottom];
  OptNumLabel.Visible := False;

  OptNumBox := TNewEdit.Create(OptPage);
  OptNumBox.Parent := OptPage.Surface;
  OptNumBox.Left := OptPage.SurfaceWidth - ScaleX(90);
  OptNumBox.Top := OptList.Top + OptList.Height + ScaleY(4);
  OptNumBox.Width := ScaleX(90);
  OptNumBox.Anchors := [akRight, akBottom];
  OptNumBox.OnChange := @OptNumChange;
  OptNumBox.Visible := False;

  OptDesc := TNewMemo.Create(OptPage);
  OptDesc.Parent := OptPage.Surface;
  OptDesc.Left := 0;
  OptDesc.Top := OptPage.SurfaceHeight - DescH;
  OptDesc.Width := OptPage.SurfaceWidth;
  OptDesc.Height := DescH;
  OptDesc.Anchors := [akLeft, akRight, akBottom];
  OptDesc.ReadOnly := True;
  OptDesc.WordWrap := True;
  OptDesc.ScrollBars := ssVertical;
  OptDesc.Lines.Text := 'Select an option to read what it does.';

  { made after the list, so that the page opens with the list in focus and Enter applies no preset }
  Count := 0;
  for K := 0 to OptPresets.Count - 1 do
    if RowField(OptPresets[K], 0) = 'P' then
      Count := Count + 1;
  Gap := ScaleX(8);
  N := 0;
  for K := 0 to OptPresets.Count - 1 do
    if RowField(OptPresets[K], 0) = 'P' then
    begin
      Button := TNewButton.Create(OptPage);
      Button.Parent := OptPage.Surface;
      Button.Width := (OptPage.SurfaceWidth - (Count - 1) * Gap) div Count;
      Button.Left := N * (Button.Width + Gap);
      Button.Top := 0;
      Button.Height := WizardForm.NextButton.Height;
      Button.Caption := RowField(OptPresets[K], 2);
      Button.Hint := RowField(OptPresets[K], 3);
      Button.ShowHint := True;
      Button.Tag := K;
      Button.OnClick := @OptPresetClick;
      SetArrayLength(OptPresetButtons, N + 1);
      OptPresetButtons[N] := Button;
      N := N + 1;
    end;
  OptPresetLine := TNewStaticText.Create(OptPage);
  OptPresetLine.Parent := OptPage.Surface;
  OptPresetLine.Left := 0;
  OptPresetLine.Top := WizardForm.NextButton.Height + ScaleY(5);
  OptPresetLine.Caption := OptPresetHelp;

  { the lines: OptItemOpt = the option of each line (-1 for a section), OptItemVal = its radio row (-1 otherwise) }
  SetArrayLength(OptItemOpt, 0);
  SetArrayLength(OptItemVal, 0);
  for K := 0 to OptItems.Count - 1 do
  begin
    N := GetArrayLength(OptItemOpt);
    SetArrayLength(OptItemOpt, N + 1);
    SetArrayLength(OptItemVal, N + 1);
    OptItemVal[N] := -1;
    if RowField(OptItems[K], 0) = 'S' then
    begin
      OptList.AddGroup('[' + RowField(OptItems[K], 1) + ']', '', 0, nil);
      OptItemOpt[N] := -1;
      Continue;
    end;
    { every option line sits at level 1 under its section, and an option under another is shown indented: the list's
      own parent/child ticking (a parent's tick made from its children's) never applies, so each box keeps its own
      tick; OptRefresh greys the boxes under one that is off }
    Depth := StrToIntDef(RowField(OptItems[K], 1), 1);
    Indent := '';
    while Length(Indent) < (Depth - 1) * 6 do
      Indent := Indent + ' ';
    I := StrToIntDef(RowField(OptItems[K], 2), 0);
    OptItemOpt[N] := I;
    if not OptIsRadio(I) then
      OptList.AddCheckBox(Indent + OptLabel(I), '', 1, OptNum(I, 6) <> 0, not OptLocked(I), False, False, nil)
    else
    begin
      OptList.AddGroup(Indent + OptLabel(I), '', 1, nil);
      for J := 0 to OptVals.Count - 1 do
        if StrToIntDef(RowField(OptVals[J], 0), -1) = I then
        begin
          N := GetArrayLength(OptItemOpt);
          SetArrayLength(OptItemOpt, N + 1);
          SetArrayLength(OptItemVal, N + 1);
          OptItemOpt[N] := I;
          OptItemVal[N] := J;
          OptList.AddRadioButton(Indent + RowField(OptVals[J], 3), '', 2, False, True, nil);
        end;
    end;
  end;
end;

{ Test mode only (/P64TEST=1 /P64PAGETEST=<file>, hermetic tests): the page's logic without a window. Loads the values
  for /DIR, clicks the lines /P64PAGECLICKS names ("Key" toggles a checkbox, "Key=V" chooses the radio button holding V
  and, for an "a to b" button, types V into its box; ticket 5388: "Key@V" chooses that button without typing, as a
  player who only clicks it; ticket 6121: "preset:id" clicks that preset's button) as a click does (the list's own
  toggle, then the page's handler), and writes one line per list line ("line|level|caption|state|enabled"), the number
  boxes as they stand after the clicks ("box|Key|lo|hi|text", ticket 5388), the choices
  ("choice|Section|Key|V|default") and, ticket 6121, the preset buttons ("preset|id|name|text") and the line under
  them ("presetline|text"). }
procedure OptPageSelfTest(const OutFile: String);
var
  Clicks, Item, Key, Out_: String;
  P, K, I, V, J: Integer;
  NoType: Boolean;
  Lines: TStringList;
begin
  OptLoad(RemoveBackslashUnlessRoot(ExpandConstant('{param:DIR|}')));
  OptRefresh;
  Clicks := ExpandConstant('{param:P64PAGECLICKS|}');
  while Clicks <> '' do
  begin
    P := Pos(';', Clicks);
    if P = 0 then
      P := Length(Clicks) + 1;
    Item := Trim(Copy(Clicks, 1, P - 1));
    Clicks := Copy(Clicks, P + 1, Length(Clicks));
    if Item = '' then
      Continue;
    if Copy(Item, 1, 7) = 'preset:' then   { ticket 6121 }
    begin
      for K := 0 to GetArrayLength(OptPresetButtons) - 1 do
        if RowField(OptPresets[OptPresetButtons[K].Tag], 1) = Copy(Item, 8, Length(Item)) then
          SendMessage(OptPresetButtons[K].Handle, $00F5 { BM_CLICK }, 0, 0);
      Continue;
    end;
    P := Pos('=', Item);
    NoType := False;
    if P = 0 then
    begin
      P := Pos('@', Item);   { ticket 5388: choose the button, type nothing }
      NoType := P > 0;
    end;
    if P > 0 then
    begin
      Key := Copy(Item, 1, P - 1);
      V := StrToIntDef(Copy(Item, P + 1, Length(Item)), 0);
    end
    else
      Key := Item;
    I := OptFind(Key);
    for K := 0 to OptList.Items.Count - 1 do
      if OptItemOpt[K] = I then
      begin
        J := OptItemVal[K];
        if (P = 0) and (J < 0) then
        begin
          OptList.ItemIndex := K;
          OptShow;
          if OptList.ItemEnabled[K] then
          begin
            OptList.Checked[K] := not OptList.Checked[K];
            OptClickCheck(OptList);
          end;
          Break;
        end;
        if (P > 0) and (J >= 0) and (V >= StrToIntDef(RowField(OptVals[J], 1), 0)) and (V <= StrToIntDef(RowField(OptVals[J], 2), 0)) then
        begin
          OptList.ItemIndex := K;
          OptShow;
          if OptList.ItemEnabled[K] then
          begin
            OptList.Checked[K] := True;
            OptClickCheck(OptList);
            if OptNumBox.Visible and not NoType then
            begin
              OptNumBox.Text := IntToStr(V);
              OptNumChange(OptNumBox);
            end;
          end;
          Break;
        end;
      end;
  end;
  Lines := TStringList.Create;
  try
    for K := 0 to OptList.Items.Count - 1 do
    begin
      Out_ := 'line|' + IntToStr(OptList.ItemLevel[K]) + '|' + OptList.ItemCaption[K] + '|';
      if OptList.State[K] = cbChecked then Out_ := Out_ + 'checked'
      else if OptList.State[K] = cbGrayed then Out_ := Out_ + 'grayed'
      else Out_ := Out_ + 'unchecked';
      if OptList.ItemEnabled[K] then Out_ := Out_ + '|enabled' else Out_ := Out_ + '|disabled';
      Lines.Add(Out_);
    end;
    for J := 0 to OptVals.Count - 1 do   { ticket 5388: each "a to b" button's number box }
      if StrToIntDef(RowField(OptVals[J], 1), 0) < StrToIntDef(RowField(OptVals[J], 2), 0) then
        Lines.Add('box|' + OptKey(StrToIntDef(RowField(OptVals[J], 0), 0)) + '|' + RowField(OptVals[J], 1) + '|' +
          RowField(OptVals[J], 2) + '|' + OptRowText[J]);
    for K := 0 to OptPresets.Count - 1 do   { ticket 6121 }
      if RowField(OptPresets[K], 0) = 'P' then
        Lines.Add('preset|' + RowField(OptPresets[K], 1) + '|' + RowField(OptPresets[K], 2) + '|' + RowField(OptPresets[K], 3));
    Lines.Add('presetline|' + OptPresetLine.Caption);
    Out_ := OptCheck;
    Lines.Add('check|' + Out_);
    OptToChoices;
    for I := 0 to GetArrayLength(P64OptKeys) - 1 do
      Lines.Add('choice|' + P64OptSecs[I] + '|' + P64OptKeys[I] + '|' + P64OptVals[I] + '|' + P64OptDefs[I]);
    Lines.SaveToFile(OutFile);
  finally
    Lines.Free;
  end;
end;

{ ---------------------------------------------------------------- Windows on ARM (ticket 5084, fork #24) }

{ The one sentence of what is unknown (research/06-tooling-and-workflows/windows-arm64.md): the page says it, a silent
  run logs it. Civilization V and Vox Populi run there (the reporter of fork #24); the patch's own parts were never run. }
function ArmNotice: String;
begin
  Result := 'The 64-bit patch was never tested on Windows on ARM: Civilization V and Vox Populi are known to run ' +
    'there, but whether the patch''s 64-bit program (run by Windows'' x64 emulation) and the picture it shares with ' +
    'the game work on this computer is not known.';
end;

function ArmHelp: String;
begin
  Result := 'If you go on and the game fails or looks wrong, please tell us: attach the error report (its popup''s ' +
    '"Open folder"), or a diagnostic report (close the game, then double-click vp64helper.exe in Vox Populi''s ' +
    '"(1) Community Patch" folder), to an issue at {#SetupSetting("AppSupportURL")}. ' +
    'To play without the patch again, run this installer and choose Remove.';
end;

{ test mode only (/P64TEST=1 /P64ARMPAGETEST=<file>, written at InitializeWizard): whether the page would be shown
  ("skip|0" or "skip|1") and, when shown, its text and the line under its title, one "text|<line>" per line }
procedure ArmPageSelfTest(const OutFile: String);
var
  Out_: String;
  Lines: TStringList;
  I: Integer;
begin
  Out_ := 'skip|' + IntToStr(Ord(not ArmOn)) + #13#10;
  if ArmOn then
  begin
    Lines := TStringList.Create;
    try
      Lines.Text := ArmPage.MsgLabel.Caption + #13#10 + ArmPage.Description;
      for I := 0 to Lines.Count - 1 do
        Out_ := Out_ + 'text|' + Lines[I] + #13#10;
    finally
      Lines.Free;
    end;
  end;
  SaveStringToFile(OutFile, Out_, False);
end;

{ ---------------------------------------------------------------- Inno events }

function InitializeSetup: Boolean;
var
  I: Integer;
begin
  Result := False;
  X86Std := TStringList.Create;
  X86M43 := TStringList.Create;
  VerRows := TStringList.Create;
  FileRows := TStringList.Create;
  VpFixDlls := TStringList.Create;
  P64Data(X86Std, X86M43, VerRows, FileRows, VpFixDlls);
  OptOpts := TStringList.Create;
  OptHelp := TStringList.Create;
  OptVals := TStringList.Create;
  OptItems := TStringList.Create;
  P64OptData(OptOpts, OptHelp, OptVals, OptItems);   { one-off 9081 }
  OptPresets := TStringList.Create;   { ticket 6121 }
  P64PresetData(OptPresets);
  OptNumRow := -1;
  OptLoadedFor := #0;
  TestMode := ExpandConstant('{param:P64TEST|}') = '1';
  ActionParam := Lowercase(ExpandConstant('{param:ACTION|}'));
  if (ActionParam <> '') and (ActionParam <> 'install') and (ActionParam <> 'remove') then
  begin
    Log('refused: /ACTION=' + ActionParam + ': install or remove');
    SuppressibleMsgBox('/ACTION= takes install or remove.', mbCriticalError, MB_OK, IDOK);
    Exit;
  end;
  { ticket 0955: which Vox Populi gets the patch when it is in MODS and in one modpack }
  VpFormParam := Lowercase(Trim(ExpandConstant('{param:VPFORM|}')));
  if (VpFormParam <> '') and (VpFormParam <> 'mods') and (VpFormParam <> 'modpack') then
  begin
    Log('refused: /VPFORM=' + VpFormParam + ': modpack or mods');
    SuppressibleMsgBox('/VPFORM= takes modpack or mods.', mbCriticalError, MB_OK, IDOK);
    Exit;
  end;
  if TestMode and ((ExpandConstant('{param:DIR|}') = '') or (ExpandConstant('{param:GAMEDIR|}') = '') or
                   (ExpandConstant('{param:P64PROCROOT|}') = '')) then
  begin
    Log('refused: test mode (/P64TEST=1) needs /DIR, /GAMEDIR and /P64PROCROOT: it never uses the real Documents or game');
    Exit;
  end;
  { ticket 5456: the Start-menu entry's folder (test mode: only the one the test names) }
  if TestMode then
    StartMenuDir := ExpandConstant('{param:P64STARTMENU|}')
  else
    StartMenuDir := ExpandConstant('{userprograms}');
  { one-off 9081: a silent run takes its choices from /P64OPT only (none = the release's option set alone) }
  if WizardSilent then
  begin
    FailText := OptFromParam(ExpandConstant('{param:P64OPT|}'));
    if FailText <> '' then
    begin
      Log('refused: ' + FailText);
      Exit;
    end;
    for I := 0 to GetArrayLength(P64OptKeys) - 1 do
      Log('options: /P64OPT [' + P64OptSecs[I] + '] ' + P64OptKeys[I] + ' = ' + P64OptVals[I] + ' (default ' + P64OptDefs[I] + ')');
  end
  else if ExpandConstant('{param:P64OPT|}') <> '' then
    Log('options: /P64OPT is for silent runs; ignored (the options page decides)');
  Log('release {#P64Release}, Vox Populi {#P64VPVersion}, configuration {#P64Config}, test build {#P64TestBuild}, test mode ' + IntToStr(Ord(TestMode)) + ', ' + IntToStr(OptOpts.Count) + ' options on the options page');
  { ticket 5084 (fork #24): Windows on ARM goes on, with the notice (a silent run: this line only) }
  ArmOn := IsARM64 or (TestMode and (Lowercase(ExpandConstant('{param:P64ARCH|}')) = 'arm64'));
  if ArmOn then
  begin
    if WizardSilent then
      Log('WARNING: untested platform: Windows on ARM (ARM64). ' + ArmNotice + ' (Silent install: going on.)')
    else
      Log('WARNING: untested platform: Windows on ARM (ARM64). ' + ArmNotice + ' (The page after the welcome asks whether to go on.)');
  end;
  P64Exit := 0;
  Result := True;
end;

procedure InitializeWizard;
begin
  { ticket 5084 (fork #24): Windows on ARM, right after the welcome, shown only there (ShouldSkipPage) }
  ArmPage := CreateOutputMsgPage(wpWelcome, 'Windows on ARM: an untested platform',
    'Click Next to go on anyway, or Cancel to stop here: nothing has been changed yet.',
    ArmNotice + #13#10#13#10 + ArmHelp);
  if TestMode and (ExpandConstant('{param:P64ARMPAGETEST|}') <> '') then
    ArmPageSelfTest(ExpandConstant('{param:P64ARMPAGETEST|}'));

  ActionPage := CreateInputOptionPage(wpInfoBefore, 'What to do', 'Install, update or remove the patch.',
    'Choose what the installer does, then click Next.', True, False);
  ActionPage.Add('Install the patch (or update it, when an earlier version is installed)');
  ActionPage.Add('Remove the patch (offered when it is found installed)');
  if ActionParam = 'remove' then
    ActionPage.SelectedValueIndex := 1
  else
    ActionPage.SelectedValueIndex := 0;
  RemoveLogsBox := TNewCheckBox.Create(ActionPage);
  RemoveLogsBox.Parent := ActionPage.Surface;
  RemoveLogsBox.Top := ActionPage.CheckListBox.Top + ActionPage.CheckListBox.Height + ScaleY(8);
  RemoveLogsBox.Width := ActionPage.SurfaceWidth;
  RemoveLogsBox.Caption := 'When removing: also remove logs, reports and your settings (VP64Options.ini)';
  RemoveLogsBox.Checked := ExpandConstant('{param:REMOVELOGS|0}') = '1';

  GameDirPage := CreateInputDirPage(wpSelectDir, 'Select the Civilization V folder',
    'Where is Civilization V installed?',
    'Select the folder of Civilization V, then click Next. (In Steam: right-click Civilization V, Manage, Browse local files.)',
    False, '');
  GameDirPage.Add('');
  GameDirPage.Values[0] := ExpandConstant('{param:GAMEDIR|}');
  { ticket 5161 (fork #38): the folders of the last successful install, offered first where /DIR and /GAMEDIR name
    none (test mode always names both: its runs only read and write /P64REMEMBERFILE, and /P64FOLDERTEST shows what a
    run without them would offer) }
  RememberLoad;
  if not TestMode then
    RememberApply(ExpandConstant('{param:DIR|}') = '', GameDirPage.Values[0] = '');
  if TestMode and (ExpandConstant('{param:P64FOLDERTEST|}') <> '') then
    RememberSelfTest(ExpandConstant('{param:P64FOLDERTEST|}'));

  ChecksPage := CreateOutputMsgMemoPage(GameDirPage.ID, 'Checks', 'What the installer found.',
    'Nothing has been changed yet.', '');
  { ticket 0638 (D225, MC #9044 (a)): the installer says what it will do with Vox Populi's files, with one box to
    leave them untouched; shown below the checks when the fixes apply to the Vox Populi found }
  VpFixBox := TNewCheckBox.Create(ChecksPage);
  VpFixBox.Parent := ChecksPage.Surface;
  VpFixBox.Caption := '{#P64VpFixCaption}';   { ticket 0917: the words of the build's fixes, from payload.iss }
  VpFixBox.Checked := ExpandConstant('{param:VPFIXES|1}') <> '0';
  VpFixText := TNewStaticText.Create(ChecksPage);
  VpFixText.Parent := ChecksPage.Surface;
  VpFixText.AutoSize := False;
  VpFixText.WordWrap := True;
  VpFixText.Width := ChecksPage.SurfaceWidth;
  VpFixText.Height := ScaleY(42);
  VpFixText.Caption := '{#P64VpFixText}';
  ChecksPage.RichEditViewer.Height := ChecksPage.SurfaceHeight - ScaleY(70);
  VpFixBox.Top := ChecksPage.RichEditViewer.Top + ChecksPage.RichEditViewer.Height + ScaleY(6);
  VpFixBox.Width := ChecksPage.SurfaceWidth;
  VpFixText.Top := VpFixBox.Top + VpFixBox.Height + ScaleY(2);
  VpFixBox.Visible := False;
  VpFixText.Visible := False;

  { ticket 5096: right after the checks, shown only when Vox Populi's interface files are older than the Vox Populi
    found, or missing (VpuiFill; ShouldSkipPage) }
  VpuiPage := CreateOutputMsgMemoPage(ChecksPage.ID, 'Vox Populi''s interface files',
    'They are older than your Vox Populi, or missing.',
    'Click Next to install the patch anyway, or Cancel to stop here: nothing has been changed yet.', '');

  { ticket 5493: right after the checks, shown only when Vox Populi's data files are not those of the release its DLL
    belongs to (VpDataFill; ShouldSkipPage) }
  VpDataPage := CreateOutputMsgMemoPage(ChecksPage.ID, 'Vox Populi''s data files',
    'They are not those of a Vox Populi release.',
    'Click Next to install the patch anyway, or Cancel to stop here: nothing has been changed yet.', '');

  { one-off 9081: the options page, between the game folder and the checks (made after the checks page, both after the
    game folder page, so that it comes first) }
  OptionsPageCreate(GameDirPage.ID);
  if TestMode and (ExpandConstant('{param:P64PAGETEST|}') <> '') then
    OptPageSelfTest(ExpandConstant('{param:P64PAGETEST|}'));

  { ticket 0955 (fork #16): which Vox Populi, when it is in MODS and in one modpack (made last, after the game folder
    page, so that it comes right after it); its captions name the folders found (VpFormFill) }
  VpFormPage := CreateInputOptionPage(GameDirPage.ID, 'Which Vox Populi', 'Vox Populi is installed twice: in your mods and in a modpack.',
    'The patch goes into one of them; the other stays as it is. A multiplayer game uses the modpack, so choose the modpack for multiplayer. Choose the mods for games you start from the Mods menu. The installer puts the patch in one place at a time: when it is installed in the other one now, it is removed from there first.',
    True, False);
  VpFormPage.Add('Into the modpack (recommended for multiplayer)');
  VpFormPage.Add('Into the mods in MODS');
  VpFormPaths := TNewStaticText.Create(VpFormPage);
  VpFormPaths.Parent := VpFormPage.Surface;
  VpFormPaths.AutoSize := False;
  VpFormPaths.WordWrap := True;
  VpFormPaths.Width := VpFormPage.SurfaceWidth;
  VpFormPaths.Top := VpFormPage.CheckListBox.Top + VpFormPage.CheckListBox.Height + ScaleY(8);
  VpFormPaths.Height := VpFormPage.SurfaceHeight - VpFormPaths.Top;
  VpFormPaths.Caption := '';
  VpFormFilledFor := #0;

  { one-off 9081 (the owner, 2026-11-27): the finished page's label held every paragraph and showed only its first lines;
    it now holds the first sentence and this box the rest, placed by FinishedFill }
  FinishedMemo := TNewMemo.Create(WizardForm.FinishedPage);
  FinishedMemo.Parent := WizardForm.FinishedPage;
  FinishedMemo.Left := WizardForm.FinishedLabel.Left;
  FinishedMemo.Width := WizardForm.FinishedLabel.Width;
  FinishedMemo.ReadOnly := True;
  FinishedMemo.WordWrap := True;
  FinishedMemo.ScrollBars := ssVertical;
  FinishedMemo.Visible := False;
end;

{ The finished page: its first sentence in the label (grown to fit it), the rest in FinishedMemo below it, down to the
  page's foot. }
procedure FinishedFill;
var
  Lead, Details: String;
begin
  Details := '';
  if P64Exit <> 0 then
  begin
    WizardForm.FinishedHeadingLabel.Caption := 'The installer did not finish';
    Lead := 'Nothing is left half installed. What went wrong:';
    Details := FailText;
  end
  else if IsRemove then
    Lead := 'The patch was removed: Vox Populi''s own DLL is back in its place, checked byte for byte.'
  else
  begin
    Lead := 'The patch is installed (' + VariantName(Variant) + ', ' + ConfigName + ').';
    Details :=
      'How to tell it runs: while a game is set up or running, Task Manager lists VP64Server.exe, and the game window''s title does not end with "VP64 64-bit patch OFF".' + #13#10#13#10 +
      OffSwitchText + #13#10#13#10 +
      'When something goes wrong, the patch writes a report under ' + AddBackslash(MyGames) + 'VP64\reports. Please report problems at ' + ReportLink + ' and attach that report.' + #13#10#13#10 +
      DiagReportText + #13#10#13#10 +
      VpFixFinished;
    if GreyWorldText <> '' then
      Details := Details + GreyWorldText + #13#10#13#10;   { ticket 0872 (K15) }
    if VpuiWarn <> '' then
      Details := Details + 'WARNING: ' + VpuiWarn + #13#10#13#10 + VpuiFix + #13#10#13#10;   { ticket 5096 }
    if VpDataWarn <> '' then
      Details := Details + 'WARNING: ' + VpDataWarn + #13#10#13#10 + VpDataFix + #13#10#13#10;   { ticket 5493 }
    Details := Details +
      'The install record and the backups are in ' + AddBackslash(MyGames) + 'VP64\install.';
  end;
  WizardForm.FinishedLabel.Caption := Lead;
  WizardForm.AdjustLabelHeight(WizardForm.FinishedLabel);
  FinishedMemo.Lines.Text := Details;
  FinishedMemo.Top := WizardForm.FinishedLabel.Top + WizardForm.FinishedLabel.Height + ScaleY(12);
  FinishedMemo.Height := WizardForm.FinishedPage.Height - FinishedMemo.Top - ScaleY(12);
  FinishedMemo.Visible := Details <> '';
end;

{ Test mode only (/P64TEST=1 /P64FINISHTEST=<file>): the finished page as FinishedFill lays it out, without a window:
  "page|width|height", "label|left|top|width|height|caption", "memo|left|top|width|height|visible" and the memo's
  lines as "text|<line>". }
procedure FinishedSelfTest(const OutFile: String);
var
  Out_: String;
  I: Integer;
begin
  FinishedFill;
  Out_ := 'page|' + IntToStr(WizardForm.FinishedPage.Width) + '|' + IntToStr(WizardForm.FinishedPage.Height) + #13#10 +
    'label|' + IntToStr(WizardForm.FinishedLabel.Left) + '|' + IntToStr(WizardForm.FinishedLabel.Top) + '|' +
    IntToStr(WizardForm.FinishedLabel.Width) + '|' + IntToStr(WizardForm.FinishedLabel.Height) + '|' +
    WizardForm.FinishedLabel.Caption + #13#10 +
    'memo|' + IntToStr(FinishedMemo.Left) + '|' + IntToStr(FinishedMemo.Top) + '|' + IntToStr(FinishedMemo.Width) + '|' +
    IntToStr(FinishedMemo.Height) + '|' + IntToStr(Ord(FinishedMemo.Visible)) + #13#10;
  for I := 0 to FinishedMemo.Lines.Count - 1 do
    Out_ := Out_ + 'text|' + FinishedMemo.Lines[I] + #13#10;
  SaveStringToFile(OutFile, Out_, False);
end;

{ ticket 0955: the page "Which Vox Populi" for the folders found: the modpack's name in the first button, both folders
  below the buttons; the button chosen first (once per pair of folders, so that Back and Next keep the player's choice):
  /VPFORM, else where the patch is installed now (its record, else a copy of the patch), else the modpack. Logged. }
procedure VpFormFill;
var
  ModsCp, PackCp, RecCp, D1, D2: String;
  Idx: Integer;
begin
  if not TwoForms(ModsCp, PackCp) then
    Exit;
  VpFormPage.CheckListBox.ItemCaption[0] := 'Into the modpack ' + PackName(PackCp) + ' (recommended for multiplayer)';
  VpFormPage.CheckListBox.ItemCaption[1] := 'Into the mods in MODS (games started from the Mods menu)';
  VpFormPaths.Caption := 'The modpack: ' + PackCp + #13#10 + 'The mods: ' + ModsCp;
  if P64KeptDll(PackCp) <> '' then
    VpFormPaths.Caption := VpFormPaths.Caption + #13#10 + 'The modpack holds a copy of the patch (a modpack made from mods with the patch, or a patch installed by hand).';
  if P64KeptDll(ModsCp) <> '' then
    VpFormPaths.Caption := VpFormPaths.Caption + #13#10 + 'The patch is in the mods now.';
  if VpFormFilledFor <> ModsCp + '|' + PackCp then
  begin
    VpFormFilledFor := ModsCp + '|' + PackCp;
    RecCp := '';
    if not P64FindInstalled(MyGames, RecCp, D1, D2) then
      RecCp := '';
    if VpFormParam = 'mods' then
      Idx := 1
    else if VpFormParam = 'modpack' then
      Idx := 0
    else if (RecCp <> '') and (CompareText(RemoveBackslashUnlessRoot(RecCp), RemoveBackslashUnlessRoot(ModsCp)) = 0) then
      Idx := 1
    else if (RecCp <> '') and (CompareText(RemoveBackslashUnlessRoot(RecCp), RemoveBackslashUnlessRoot(PackCp)) = 0) then
      Idx := 0
    else if (P64KeptDll(ModsCp) <> '') and (P64KeptDll(PackCp) = '') then
      Idx := 1
    else
      Idx := 0;
    VpFormPage.SelectedValueIndex := Idx;
  end;
  Log('which Vox Populi: page shown; [0] ' + VpFormPage.CheckListBox.ItemCaption[0] + '; [1] ' +
    VpFormPage.CheckListBox.ItemCaption[1] + '; chosen [' + IntToStr(VpFormPage.SelectedValueIndex) + ']; ' +
    VpFormPaths.Caption);
end;

{ ticket 5096: the page on Vox Populi's interface files: the warning, the fix, and the choice (Next goes on, Cancel stops
  before anything is changed). Logged when the wizard is shown. }
function VpuiPageText: String;
begin
  Result := VpuiWarn + #13#10#13#10 + VpuiFix;
end;

procedure VpuiFill;
begin
  { in a box that scrolls (a game folder's path can be long; a label would cut the text off) }
  VpuiPage.RichEditViewer.Lines.Text := VpuiPageText;
  { a silent run passes the hidden pages too (CurPageChanged): its one line is the checks' WARNING line }
  if not WizardSilent then
    Log('vpui: page shown: ' + VpuiWarn + ' ' + VpuiFix);
end;

{ ticket 5096, test mode only (/P64TEST=1 /P64VPUIPAGETEST=<file>, at PrepareToInstall of a silent run): whether the
  page would be shown ("skip|0" or "skip|1") and, when shown, the text VpuiFill puts in its box, then the line above the
  box, one "text|<line>" per line. }
procedure VpuiPageSelfTest(const OutFile: String);
var
  Out_: String;
  Lines: TStringList;
  I: Integer;
begin
  Out_ := 'skip|' + IntToStr(Ord(IsRemove or (VpuiWarn = ''))) + #13#10;
  if VpuiWarn <> '' then
  begin
    VpuiFill;
    Lines := TStringList.Create;
    try
      Lines.Text := VpuiPageText + #13#10#13#10 + VpuiPage.SubCaptionLabel.Caption;
      for I := 0 to Lines.Count - 1 do
        Out_ := Out_ + 'text|' + Lines[I] + #13#10;
    finally
      Lines.Free;
    end;
  end;
  SaveStringToFile(OutFile, Out_, False);
end;

{ ticket 5493: the page on Vox Populi's data files, as VpuiFill; logged when the wizard is shown }
function VpDataPageText: String;
begin
  Result := VpDataWarn + #13#10#13#10 + VpDataFix;
end;

procedure VpDataFill;
begin
  VpDataPage.RichEditViewer.Lines.Text := VpDataPageText;
  if not WizardSilent then
    Log('vpdata: page shown: ' + VpDataWarn + ' ' + VpDataFix);
end;

{ ticket 5493, test mode only (/P64TEST=1 /P64VPDATAPAGETEST=<file>, at PrepareToInstall of a silent run): as
  VpuiPageSelfTest, for the page on Vox Populi's data files }
procedure VpDataPageSelfTest(const OutFile: String);
var
  Out_: String;
  Lines: TStringList;
  I: Integer;
begin
  Out_ := 'skip|' + IntToStr(Ord(IsRemove or (VpDataWarn = ''))) + #13#10;
  if VpDataWarn <> '' then
  begin
    VpDataFill;
    Lines := TStringList.Create;
    try
      Lines.Text := VpDataPageText + #13#10#13#10 + VpDataPage.SubCaptionLabel.Caption;
      for I := 0 to Lines.Count - 1 do
        Out_ := Out_ + 'text|' + Lines[I] + #13#10;
    finally
      Lines.Free;
    end;
  end;
  SaveStringToFile(OutFile, Out_, False);
end;

procedure CurPageChanged(CurPageID: Integer);
var
  Report: TStringList;
  Refusal, Link, Dummy1, Dummy2, Dummy3: String;
begin
  if (CurPageID = ActionPage.ID) and not WizardSilent then
  begin
    { Remove is offered only when the patch is found installed under the My Games folder chosen so far }
    if not P64FindInstalled(MyGames, Dummy1, Dummy2, Dummy3) then
    begin
      Dummy1 := HandInstall;
      Dummy2 := 'installed by hand';
      Dummy3 := '';
    end;
    if Dummy1 = '' then
    begin
      ActionPage.CheckListBox.ItemEnabled[1] := False;
      ActionPage.SelectedValueIndex := 0;
    end
    else
    begin
      ActionPage.CheckListBox.ItemEnabled[1] := True;
      ActionPage.CheckListBox.ItemCaption[0] := 'Update the patch (found: ' + Dummy2 + ', ' + VariantName(Dummy3) + ')';
    end;
  end
  else if (CurPageID = GameDirPage.ID) and (GameDirPage.Values[0] = '') and not TestMode then
    GameDirPage.Values[0] := PrefillGameDir
  else if CurPageID = VpFormPage.ID then
    VpFormFill   { ticket 0955 }
  else if CurPageID = VpuiPage.ID then
    VpuiFill     { ticket 5096 }
  else if CurPageID = VpDataPage.ID then
    VpDataFill   { ticket 5493 }
  else if CurPageID = OptPage.ID then
  begin
    { one-off 9081: the values for the My Games folder chosen (again when it changed) }
    if OptLoadedFor <> MyGames then
      OptLoad(MyGames);
    OptRefresh;
    if OptList.ItemIndex < 0 then
      OptList.ItemIndex := 0;
    OptShow;
  end
  else if CurPageID = ChecksPage.ID then
  begin
    Report := TStringList.Create;
    try
      Refusal := RunChecks(Report, False, Link);
      if Refusal <> '' then
        Report.Add('REFUSED: ' + Refusal);
      ChecksPage.RichEditViewer.Lines.Text := Report.Text;
      VpFixBox.Visible := VpFixApplies and (Refusal = '') and not IsRemove;   { ticket 0638 }
      VpFixText.Visible := VpFixBox.Visible;
    finally
      Report.Free;
    end;
  end
  else if CurPageID = wpFinished then
    FinishedFill;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
var
  ModsCp, PackCp: String;
begin
  { the game folder is asked on Remove too: a patch installed by hand into a modpack is found through it; the options
    page (one-off 9081) only on install; "Which Vox Populi" (ticket 0955) only on install with Vox Populi in MODS and in
    one modpack }
  Result := (PageID = OptPage.ID) and IsRemove;
  if PageID = VpFormPage.ID then
    Result := IsRemove or not TwoForms(ModsCp, PackCp);
  { ticket 5096: Vox Populi's interface files, only on install and only when the checks (run on leaving the checks
    page) found them older than the Vox Populi found, or missing }
  if PageID = VpuiPage.ID then
    Result := IsRemove or (VpuiWarn = '');
  if PageID = VpDataPage.ID then
    Result := IsRemove or (VpDataWarn = '');
  { ticket 5084: Windows on ARM, only there (on install and on remove: it is the first page after the welcome) }
  if PageID = ArmPage.ID then
    Result := not ArmOn;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  Msg, Link: String;
  Report: TStringList;
begin
  Result := True;
  if WizardSilent then
    Exit;   { a silent run is checked once, in PrepareToInstall, with a defined exit code }
  if (CurPageID = GameDirPage.ID) and not GameFolderOk(GameDir, Msg) then
  begin
    MsgBox(Msg, mbError, MB_OK);
    Result := False;
  end
  else if CurPageID = OptPage.ID then
  begin
    Msg := OptCheck;   { one-off 9081: the number box of a chosen "a to b" button }
    if Msg <> '' then
    begin
      MsgBox(Msg, mbError, MB_OK);
      Result := False;
    end;
  end
  else if CurPageID = ChecksPage.ID then
  begin
    Report := TStringList.Create;
    try
      Msg := RunChecks(Report, True, Link);
      ChecksPage.RichEditViewer.Lines.Text := Report.Text;
    finally
      Report.Free;
    end;
    if Msg <> '' then
    begin
      if Link <> '' then
        ShowRefusalWithLink(Msg, Link)
      else
        MsgBox(Msg, mbError, MB_OK);
      Result := False;
    end;
  end;
end;

{ ticket 0638 (D27, MC #9044 (a)): the ready page says what will happen to Vox Populi's files before it happens }
function VpFixMemo(Space, NewLine: String): String;
begin
  Result := '';
  if not VpFixApplies then
    Exit;
  if VpFixBox.Checked then
    Result := '{#P64VpFixMemoOn1}' + NewLine + Space +
      '{#P64VpFixMemoOn2}' + NewLine + Space +
      '{#P64VpFixMemoOn3}' + NewLine + NewLine
  else
    Result := '{#P64VpFixMemoOff}' + NewLine + Space +
      'not put in: no file of Vox Populi is changed (the box was unticked)' + NewLine + NewLine;
end;

{ ticket 0955: the ready page names the place a recorded install leaves, and the other Vox Populi that stays as it is }
function VpFormMemo(Space, NewLine: String): String;
begin
  Result := '';
  if MovedFrom <> '' then
    Result := 'Removed first (the patch is installed in one place at a time):' + NewLine + Space + MovedFrom + NewLine + NewLine;
  if (OtherCp <> '') and (CompareText(RemoveBackslashUnlessRoot(OtherCp), RemoveBackslashUnlessRoot(MovedFrom)) <> 0) then
    Result := Result + 'Left as it is (Vox Populi, ' + OtherForm + ' form):' + NewLine + Space + OtherCp + NewLine + NewLine;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo, MemoComponentsInfo,
  MemoGroupInfo, MemoTasksInfo: String): String;
begin
  if IsRemove then
    Result := 'Remove the patch ' + FoundRelease + NewLine + Space + 'from ' + FoundCpDir + NewLine + NewLine +
      'My Games folder:' + NewLine + Space + MyGames
  else
    Result := 'Install the patch {#P64Release}{#P64TestMark}' + NewLine + NewLine +
      'Vox Populi {#P64VPVersion}, ' + VpForm + ' form:' + NewLine + Space + CpDir + NewLine + NewLine +
      VpFormMemo(Space, NewLine) +
      'Variant:' + NewLine + Space + VariantName(Variant) + NewLine + NewLine +
      'Configuration:' + NewLine + Space + ConfigName + NewLine + NewLine +
      VpFixMemo(Space, NewLine) +
      OptReadyMemo(Space, NewLine) +
      'Folders written:' + NewLine + Space + CpDir + NewLine + Space + AddBackslash(MyGames) + 'VP64\install';
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Report: TStringList;
  Link: String;
  I: Integer;
begin
  Report := TStringList.Create;
  try
    Result := RunChecks(Report, False, Link);
    for I := 0 to Report.Count - 1 do
      Log('checks: ' + Report[I]);
  finally
    Report.Free;
  end;
  if Result <> '' then
  begin
    Log('REFUSED: ' + Result);
    if Link <> '' then
      ShowRefusalWithLink(Result, Link);
  end
  else if IsRemove then
    Log('action: remove ' + FoundRelease + ' from ' + FoundCpDir)
  else
    Log('action: install, variant ' + Variant + ', configuration {#P64Config}, into ' + CpDir);
  if TestMode and (ExpandConstant('{param:P64VPUIPAGETEST|}') <> '') then
    VpuiPageSelfTest(ExpandConstant('{param:P64VPUIPAGETEST|}'));   { ticket 5096 }
  if TestMode and (ExpandConstant('{param:P64VPDATAPAGETEST|}') <> '') then
    VpDataPageSelfTest(ExpandConstant('{param:P64VPDATAPAGETEST|}'));   { ticket 5493 }
end;

function P64ShouldExtract(const V: String): Boolean;
begin
  Result := (not IsRemove) and (V = Variant);
end;

{ ticket 0638: the fixes' folder only when they apply and the box is ticked }
function P64ShouldExtractFix: Boolean;
begin
  Result := (not IsRemove) and VpFixApplies and VpFixBox.Checked;
end;

{ The extracted payload against the SHA-256 list of the build ('variant|relpath|sha256'); V = the variant, or 'vpfix'
  for the folder of Vox Populi's own Lua fixes (ticket 0638). }
function PayloadOk(const Dir, V: String; var Msg: String): Boolean;
var
  I, N: Integer;
  Rel, Want, Got: String;
begin
  Result := False;
  N := 0;
  for I := 0 to FileRows.Count - 1 do
    if RowField(FileRows[I], 0) = V then
    begin
      Rel := RowField(FileRows[I], 1);
      Want := RowField(FileRows[I], 2);
      Got := Sha(AddBackslash(Dir) + Rel);
      if Got <> Want then
      begin
        Msg := 'the extracted file ' + Rel + ' has SHA-256 ' + Got + ', the build recorded ' + Want;
        Exit;
      end;
      N := N + 1;
    end;
  Log('payload: ' + IntToStr(N) + ' files of ' + V + ' checked by SHA-256');
  Result := N > 0;
  if not Result then
    Msg := 'the payload of ' + V + ' is empty';
end;

{ ticket 5456 (fork #74): the Start-menu entry "Vox Populi 64-bit patch - make a bug report", per user (no
  administrator rights), runs the installed helper's `bundle --ask` with the My Games folder of this install named
  explicitly. Made after every successful install (an update makes it again, over the old one); removed by every
  successful removal, and after a failed install whose patch folder no longer holds the helper. A failure here is one
  log line: the install or removal stands. Only this one file name is ever made or deleted. }
function StartMenuLink: String;
begin
  Result := '';
  if StartMenuDir <> '' then
    Result := AddBackslash(StartMenuDir) + 'Vox Populi 64-bit patch - make a bug report.lnk';
end;

procedure StartMenuPut(const MG, Cp: String);
var
  Link, Made: String;
begin
  Link := StartMenuLink;
  if Link = '' then
  begin
    Log('start menu: no entry (test mode without /P64STARTMENU)');
    Exit;
  end;
  try
    ForceDirectories(StartMenuDir);
    Made := CreateShellLink(Link, 'Packs the patch''s logs, the newest saves and the game''s logs into one zip for a bug report',
      AddBackslash(Cp) + 'vp64helper.exe', 'bundle --ask --config "' + AddBackslash(MG) + 'config.ini"', Cp, '', 0,
      SW_SHOWNORMAL);
    Log('start menu: entry made: ' + Made);
  except
    Log('WARNING: start menu: the entry ' + Link + ' could not be made: ' + GetExceptionMessage);
  end;
end;

procedure StartMenuDrop;
var
  Link: String;
begin
  Link := StartMenuLink;
  if (Link = '') or not FileExists(Link) then
    Exit;
  if DeleteFile(Link) then
    Log('start menu: entry removed: ' + Link)
  else
    Log('WARNING: start menu: the entry ' + Link + ' could not be deleted');
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Err, Payload: String;
  Ok: Boolean;
begin
  if CurStep <> ssPostInstall then
    Exit;
  Err := '';
  if IsRemove then
  begin
    if Found then
      Ok := P64Remove(MyGames, RemoveLogsBox.Checked, Err)
    else
      Ok := P64RemoveAt(MyGames, FoundCpDir, RemoveLogsBox.Checked, Err);
    if not Ok then
    begin
      P64Exit := ExitRemoveFailed;
      FailText := 'The removal failed: ' + Err;
    end
    else
    begin
      Log('removed: ' + FoundRelease + ' from ' + FoundCpDir);
      StartMenuDrop;   { ticket 5456 }
      if RemoveLogsBox.Checked then
        RememberForget;   { ticket 5161 }
    end;
  end
  else
  begin
    Payload := ExpandConstant('{tmp}\payload\') + Variant;
    { ticket 0638 (D225): Vox Populi's own Lua fixes, when they apply and the box is ticked }
    P64VpFixDir := '';
    P64VpFixOffNote := '';
    { ticket 5158: a fix of EUI's own file (UI_bc1) goes under the game folder's Assets\DLC; ticket 5295: so does
      the one file added to Vox Populi's interface folder (VPUI\FrontEnd\LoadMenu.lua) }
    P64VpFixGameDir := GameDir;
    if P64ShouldExtractFix then
      P64VpFixDir := ExpandConstant('{tmp}\payload\vpfix')
    else if VpFixApplies then
      P64VpFixOffNote := 'not put in: the box was unticked, no file of Vox Populi was changed'
    else if {#P64HasVpFix} = 1 then
      P64VpFixOffNote := 'not put in: this Vox Populi (DLL SHA-256 ' + VpHash + ') is not one the fixes are for, no file of Vox Populi was changed';
    { one-off 9081: the options page's choices (a silent run has them from /P64OPT already) }
    if not WizardSilent and (GetArrayLength(OptValue) = OptOpts.Count) then
      OptToChoices;
    if not PayloadOk(Payload, Variant, Err) or ((P64VpFixDir <> '') and not PayloadOk(P64VpFixDir, 'vpfix', Err)) then
    begin
      P64Exit := ExitPayloadBad;
      FailText := 'The installer''s own files are damaged (' + Err + '). Download the installer again.';
    end
    else if not P64Install(MyGames, CpDir, Payload, Variant, '{#P64Config}', '{#P64Release}', Err) then
    begin
      P64Exit := ExitInstallFailed;
      FailText := 'The install failed and was undone: ' + Err;
      if not FileExists(AddBackslash(CpDir) + 'vp64helper.exe') then
        StartMenuDrop;   { ticket 5456: an update that removed the old patch first, then failed }
    end
    else
    begin
      Log('installed: {#P64Release}, ' + Variant + ', {#P64Config}, into ' + CpDir);
      StartMenuPut(MyGames, CpDir);   { ticket 5456 }
      if P64VpFixSummary <> '' then
        Log('vpfix: ' + P64VpFixSummary);
      RememberSave;   { ticket 5161 }
    end;
  end;
  if P64Exit <> 0 then
  begin
    Log('FAILED (exit ' + IntToStr(P64Exit) + '): ' + FailText);
    SuppressibleMsgBox(FailText, mbCriticalError, MB_OK, IDOK);
  end;
  if TestMode and (ExpandConstant('{param:P64FINISHTEST|}') <> '') then
    FinishedSelfTest(ExpandConstant('{param:P64FINISHTEST|}'));
end;

function GetCustomSetupExitCode: Integer;
begin
  Result := P64Exit;
end;

procedure DeinitializeSetup;
begin
  if X86Std <> nil then X86Std.Free;
  if X86M43 <> nil then X86M43.Free;
  if VerRows <> nil then VerRows.Free;
  if FileRows <> nil then FileRows.Free;
  if VpFixDlls <> nil then VpFixDlls.Free;
  if OptOpts <> nil then OptOpts.Free;
  if OptHelp <> nil then OptHelp.Free;
  if OptVals <> nil then OptVals.Free;
  if OptItems <> nil then OptItems.Free;
  if OptPresets <> nil then OptPresets.Free;
end;
