// tools/installer/install.iss: install, update and removal of the VP64 patch (issue 2603, epic 2600).
//
// Pascal Script for Inno Setup 6.2.2. #include this file INSIDE the [Code] section of the main script; it holds no
// section header of its own. Every name it defines starts with P64. Interface (fixed by lead-2600):
//   P64Install(MyGames, CpDir, PayloadDir, Variant, Config, Release, var Err): Boolean
//   P64Remove(MyGames, RemoveLogs, var Err): Boolean          by the install record
//   P64RemoveAt(MyGames, CpDir, RemoveLogs, var Err): Boolean  by the record when it names CpDir, else a hand install
//   P64FindInstalled(MyGames, var CpDir, Release, Variant): Boolean
//   P64KeptDll(CpDir): String
//   P64CleanStale(MyGames): Boolean                            removes a record whose files are gone (VP reinstalled)
// The design is installer-notes section 4.6; what is built, the record format and the tests: installer-notes section 13.
// Never touched: saves, the EXE, Steam's files, VP's other files. No junction or symlink is created or followed. No
// administrator rights. Every step is written to Inno's log (Log()).

const
  // Proposal to the owner (installer-notes 4.6): a player who switched the patch off (vpproxy.ini mode=off) keeps it off
  // across an update; with the i2 configuration `vp64helper on` is then not run either.
  P64KeepModeOffOnUpdate = True;

  P64RecordFormat = 1;
  P64RecordMagic = 'VP64-INSTALL-RECORD';
  P64ProxyName = 'CvGameCore_Expansion2.dll';
  P64KeptName = 'CvGameCore_Expansion2_x86.dll';
  P64IniName = 'vpproxy.ini';
  P64HelperName = 'vp64helper.exe';
  P64TmpSuffix = '.p64tmp';
  P64MoveReplace = 1;
  P64MoveWriteThrough = 8;
  P64AttrNormal = $80;
  P64AttrReparse = $400;
  // ticket 5162: a file a process held a moment ago (vp64helper.exe just after `vp64helper off` or `terrain-cap off`
  // exited; an antivirus scan of it) may refuse its delete for a short while; P64DeleteOwn tries again this many times,
  // waiting this long before each try: about 2 s in all
  P64DeleteRetries = 20;
  P64DeleteWaitMs = 100;
  // ticket 5233: a rename or replace refused with one of these two codes (another process, a real-time antivirus scan or
  // the search indexer, has the source or the target open for an instant) is tried again this many times, waiting this
  // long before each try: about 5 s in all. Not when the target is read-only (that refusal is permanent).
  P64ErrAccessDenied = 5;
  P64ErrSharingViolation = 32;
  P64MoveRetries = 25;
  P64MoveWaitMs = 200;
  P64AttrReadOnly = $1;
  P64AttrInvalid = -1;   // INVALID_FILE_ATTRIBUTES as a signed 32-bit value
  // ticket 0574: the release's option set in the payload (configuration i3), lines "Section<TAB>Key<TAB>Value"
  P64OptionsSetName = 'VP64\release-options.txt';
  P64OptionsFileName = 'VP64Options.ini';
  // ticket 0638 (D225): the table of Vox Populi's own Lua fixes in the folder P64VpFixDir names
  P64VpFixTable = 'vpfix.tsv';
  // ticket 0984: the game's graphics settings beside config.ini, and the helper's record of the player's Terrain64Chunks
  P64GfxName = 'GraphicsSettingsDX11.ini';
  P64GfxSideName = 'vp64-graphics-side.ini';

type
  // One step of an install, in the order it was done. Kind: dir (a folder created), backup (a backup file written),
  // added (a new file; H1 its SHA-256), ini (vpproxy.ini; H1 its SHA-256, H2 the SHA-256 without its mode= and failed=
  // lines), replaced (H1 the original's SHA-256 = its backup's name, H2 what was put there), saved (a file the helper
  // may change: config.ini, VP64Options.ini and their side files; H1 its SHA-256 before `on`, '-' when absent),
  // options (ticket 0574, configuration i3: VP64Options.ini with the release's option set written into it before `on`;
  // H1 its SHA-256 before = its backup's name, '-' when it did not exist; H2 its SHA-256 after the installer's write;
  // one-off 9081: also the player's choices of the options page, in any configuration; a thin install with choices
  // gets a 'saved' entry for VP64Options.ini too, for the rollback),
  // vpfix (ticket 0638: a file of Vox Populi replaced by Vox Populi's own fixed version; H1 Vox Populi's file = its
  // backup's name, H2 the fixed file. Not counted by P64RecordLive, and put back only while the proxy still holds the
  // place of the recorded VP DLL: after a Vox Populi update the new VP's file is never replaced by the old one;
  // ticket 5295: H1 '-' for a file the install ADDED where Vox Populi has none, deleted again only on H2, same rule).
  TP64Entry = record
    Kind: String;
    Path: String;
    H1: String;
    H2: String;
  end;
  TP64Entries = array of TP64Entry;

  TP64Head = record
    MyGames: String;
    CpDir: String;
    Release: String;
    Variant: String;
    Config: String;
    Form: String;
    Complete: Boolean;
  end;

var
  P64FaultAt: Integer;     // tests only (tools/installer/tests/p64test.iss): N > 0 makes the N-th install step fail
  P64StepCount: Integer;
  P64Head: TP64Head;
  P64Steps: TP64Entries;   // the journal of the install in progress
  P64Notes: String;        // files left alone during a removal, for Err
  P64HelperSaid: String;   // ticket 5564: what the last P64RunHelper's helper printed ('' = nothing), for Err
  // ticket 0638 (D225): set by the main script before P64Install. P64VpFixDir = the extracted folder of Vox Populi's
  // own Lua fixes ('' = none are placed); P64VpFixOffNote = why not, for vpproxy.ini (which every error report copies).
  // P64VpFixSummary is what the install did with them (for the finished page and the log).
  P64VpFixDir: String;
  P64VpFixOffNote: String;
  P64VpFixSummary: String;
  P64VpFixLines: TArrayOfString;
  // ticket 5158: the game folder, set by the main script before P64Install ('' = unknown): the one fix row whose mod
  // folder is UI_bc1 (vp_own_fixes.GAME_FILES, MC #28561) is placed under <game folder>\Assets\DLC, not under MODS.
  P64VpFixGameDir: String;
  // one-off 9081: the player's choices of the installer's options page (or /P64OPT in a silent run), set by the main
  // script before P64Install: [P64OptSecs[i]] P64OptKeys[i] = P64OptVals[i], P64OptDefs[i] the table's default of that
  // option. Empty = no choices (the behaviour before 9081). P64Install writes into VP64Options.ini the release's option
  // set overridden by the choices, plus every choice that differs from its default or that the player's file already
  // sets on an uncommented line (P64MergeChoices). Ticket 0745: a text option's value and default are quoted texts
  // ('""', '"[VP64] "'), written as they are (P64OptQuoted).
  P64OptSecs, P64OptKeys, P64OptVals, P64OptDefs: TArrayOfString;
  // ticket 0733: set by P64Install while it updates over an earlier install (by its record, a stale record or a hand
  // install). The removal for an update leaves VP64Options.ini as `vp64helper off` gives it back (the player's file,
  // never the file as it was before the first install), and the release's option set does not override a value the
  // player's file already sets (P64KeepPlayerValues). P64CarryOpt: the earlier record's 'options' entry is carried into
  // the new record, so that the final removal still gives back the file as it was before the FIRST install:
  // P64CarrySha its SHA-256 ('' = there was no file), P64CarryBytes its bytes (read from the earlier backup).
  P64ForUpdate: Boolean;
  P64CarryOpt: Boolean;
  P64CarrySha: String;
  P64CarryBytes: AnsiString;

function P64MoveFileEx(lpExistingFileName, lpNewFileName: String; dwFlags: Cardinal): BOOL;
  external 'MoveFileExW@kernel32.dll stdcall';  // export-check: allow=e-mail (an Inno Setup import, function@dll)
function P64SetFileAttributes(lpFileName: String; dwFileAttributes: Cardinal): BOOL;
  external 'SetFileAttributesW@kernel32.dll stdcall';  // export-check: allow=e-mail (an Inno Setup import)
// ticket 5162: the delete itself, so that DLLGetLastError gives its error code for the retry's log line
function P64DeleteFileW(lpFileName: String): BOOL;
  external 'DeleteFileW@kernel32.dll stdcall';  // export-check: allow=e-mail (an Inno Setup import)
// ticket 5233: a read-only target is not retried by P64MoveFileRetry
function P64GetFileAttributes(lpFileName: String): Integer;
  external 'GetFileAttributesW@kernel32.dll stdcall';  // export-check: allow=e-mail (an Inno Setup import)

// ---------------------------------------------------------------------------------------------------------------
// Small helpers

procedure P64Log(const S: String);
begin
  Log('P64: ' + S);
end;

procedure P64Note(const S: String);
begin
  P64Log('NOTE: ' + S);
  if P64Notes <> '' then P64Notes := P64Notes + '; ';
  P64Notes := P64Notes + S;
end;

function P64Norm(const Dir: String): String;
begin
  Result := RemoveBackslashUnlessRoot(ExpandFileName(Trim(Dir)));
end;

function P64StartsText(const S, Prefix: String): Boolean;
begin
  Result := (Length(S) >= Length(Prefix)) and (CompareText(Copy(S, 1, Length(Prefix)), Prefix) = 0);
end;

function P64SameText(const A, B: String): Boolean;
begin
  Result := CompareText(A, B) = 0;
end;

// True for the configurations whose install runs `vp64helper on`: i2 (issue 2602) and i3 (ticket 0574: i2 and an
// option set written into VP64Options.ini).
function P64UsesHelper(const Config: String): Boolean;
begin
  Result := (Config = 'i2') or (Config = 'i3');
end;

// SHA-256 of a file in lower case, '' when it is missing or cannot be read.
function P64Sha(const FileName: String): String;
begin
  Result := '';
  if not FileExists(FileName) then Exit;
  try
    Result := Lowercase(GetSHA256OfFile(FileName));
  except
    P64Log('cannot hash ' + FileName + ': ' + GetExceptionMessage);
    Result := '';
  end;
end;

function P64IsHex64(const S: String): Boolean;
var
  i: Integer;
begin
  Result := Length(S) = 64;
  if not Result then Exit;
  for i := 1 to 64 do
    if Pos(S[i], '0123456789abcdefABCDEF') = 0 then begin
      Result := False;
      Exit;
    end;
end;

// Deletes a file the installer wrote itself (clears read-only first: copies keep their source's attributes).
// Ticket 5162: a refused delete is tried again P64DeleteRetries times, P64DeleteWaitMs apart (about 2 s), one log line
// per retry, because a process that has just exited (the helper) or an antivirus scan may still hold the file; after
// the last try the file is logged as before and the caller goes on as before (False).
function P64DeleteOwn(const FileName: String): Boolean;
var
  Tries, Code: Integer;
begin
  Result := True;
  if not FileExists(FileName) then Exit;
  P64SetFileAttributes(FileName, P64AttrNormal);
  Tries := 0;
  repeat
    Result := P64DeleteFileW(FileName);
    if Result then Break;
    Code := DLLGetLastError;
    if not FileExists(FileName) then begin   // gone meanwhile: what the caller wanted
      Result := True;
      Break;
    end;
    if Tries >= P64DeleteRetries then Break;
    Tries := Tries + 1;
    P64Log('cannot delete yet (error ' + IntToStr(Code) + ': ' + SysErrorMessage(Code) + '), retry ' + IntToStr(Tries) +
      ' of ' + IntToStr(P64DeleteRetries) + ' in ' + IntToStr(P64DeleteWaitMs) + ' ms: ' + FileName);
    Sleep(P64DeleteWaitMs);
  until False;
  if Result then P64Log('deleted ' + FileName) else P64Log('cannot delete ' + FileName);
end;

// Ticket 5233: MoveFileEx(Src, Dest, Flags), tried again when it is refused with ERROR_ACCESS_DENIED or
// ERROR_SHARING_VIOLATION: another process (a real-time antivirus scan or the search indexer) may hold the file just
// written, or the target, for an instant (an install failed at step 40 on c5h-new-b, 2026-12-05: the 40th rewrite of
// record.partial refused with Access is denied). Up to P64MoveRetries more tries, P64MoveWaitMs apart (about 5 s), with
// one LOUD log line per retry. No retry when the target is read-only (permanent) or for any other code. Code is the
// error code of the last try (0 on success), for the caller's message, which is the same as before 5233.
function P64MoveFileRetry(const Src, Dest: String; Flags: Cardinal; var Code: Integer): Boolean;
var
  Tries: Integer;
  A: Integer;
begin
  Code := 0;
  Tries := 0;
  repeat
    Result := P64MoveFileEx(Src, Dest, Flags);
    if Result then Break;
    Code := DLLGetLastError;
    if (Code <> P64ErrAccessDenied) and (Code <> P64ErrSharingViolation) then Break;
    if Code = P64ErrAccessDenied then begin
      A := P64GetFileAttributes(Dest);
      if (A <> P64AttrInvalid) and ((A and P64AttrReadOnly) <> 0) then begin
        P64Log('rename refused (error ' + IntToStr(Code) + '), not retried: the target is read-only: ' + Dest);
        Break;
      end;
    end;
    if Tries >= P64MoveRetries then begin
      P64Log('LOUD: rename still refused after ' + IntToStr(P64MoveRetries) + ' retries (error ' + IntToStr(Code) +
        ': ' + SysErrorMessage(Code) + '): ' + Src + ' -> ' + Dest);
      Break;
    end;
    Tries := Tries + 1;
    P64Log('LOUD: rename refused (error ' + IntToStr(Code) + ': ' + SysErrorMessage(Code) + '; another process ' +
      'holds the file for a moment, an antivirus scan or the indexer?), retry ' + IntToStr(Tries) + ' of ' +
      IntToStr(P64MoveRetries) + ' in ' + IntToStr(P64MoveWaitMs) + ' ms: ' + Src + ' -> ' + Dest);
    Sleep(P64MoveWaitMs);
  until False;
  if Result and (Tries > 0) then
    P64Log('LOUD: rename done at retry ' + IntToStr(Tries) + ': ' + Src + ' -> ' + Dest);
end;

// Copies Src to Dest+'.p64tmp', checks the copy's SHA-256 against WantSha, then renames it over Dest (MoveFileEx,
// replace existing, write through). Dest is never left half written.
function P64PlaceFile(const Src, Dest, WantSha: String; var Err: String): Boolean;
var
  Tmp, H: String;
  Code: Integer;
begin
  Result := False;
  Tmp := Dest + P64TmpSuffix;
  if not P64DeleteOwn(Tmp) then begin
    Err := 'cannot remove the old temporary file ' + Tmp;
    Exit;
  end;
  if not FileCopy(Src, Tmp, False) then begin
    Err := 'cannot copy ' + Src + ' to ' + Tmp;
    Exit;
  end;
  H := P64Sha(Tmp);
  if H <> WantSha then begin
    P64DeleteOwn(Tmp);
    Err := 'the copy ' + Tmp + ' has SHA-256 ' + H + ', expected ' + WantSha;
    Exit;
  end;
  if not P64MoveFileRetry(Tmp, Dest, P64MoveReplace or P64MoveWriteThrough, Code) then begin
    Err := 'cannot rename ' + Tmp + ' to ' + Dest + ': ' + SysErrorMessage(Code);
    P64DeleteOwn(Tmp);
    Exit;
  end;
  P64Log('placed ' + Dest + ' (' + WantSha + ')');
  Result := True;
end;

// The text of vpproxy.ini without its mode= and failed= lines and without empty lines, joined by LF: what the
// helper's on/off/failed never change. Its SHA-256 recognises our ini after the player or the helper switched it.
function P64IniNormHash(const FileName: String): String;
var
  S: AnsiString;
  Line, Low, Acc: String;
  i, Start: Integer;
begin
  Result := '';
  if not LoadStringFromFile(FileName, S) then Exit;
  Acc := '';
  Start := 1;
  for i := 1 to Length(S) + 1 do
    if (i > Length(S)) or (S[i] = #10) then begin
      Line := Copy(S, Start, i - Start);
      Start := i + 1;
      Line := Trim(Line);
      Low := Lowercase(Line);
      if (Line <> '') and not P64StartsText(Low, 'mode=') and not P64StartsText(Low, 'failed=') then
        Acc := Acc + Line + #10;
    end;
  Result := Lowercase(GetSHA256OfString(Acc));
end;

// mode= of vpproxy.ini in lower case ('' when the file or the line is missing).
function P64IniMode(const FileName: String): String;
var
  S: AnsiString;
  Line: String;
  i, Start: Integer;
begin
  Result := '';
  if not LoadStringFromFile(FileName, S) then Exit;
  Start := 1;
  for i := 1 to Length(S) + 1 do
    if (i > Length(S)) or (S[i] = #10) then begin
      Line := Trim(Copy(S, Start, i - Start));
      Start := i + 1;
      if P64StartsText(Line, 'mode=') then begin
        Result := Lowercase(Trim(Copy(Line, 6, Length(Line))));
        Exit;
      end;
    end;
end;

// Writes Src to Dest+'.p64tmp' with its mode= line set to mode=off (line ends kept), then renames it over Dest.
function P64PlaceIniModeOff(const Src, Dest: String; var Err: String): Boolean;
var
  S, Outp: AnsiString;
  Line: String;
  i, Start, Code: Integer;
  Tmp: String;
  Done: Boolean;
begin
  Result := False;
  if not LoadStringFromFile(Src, S) then begin
    Err := 'cannot read ' + Src;
    Exit;
  end;
  Outp := '';
  Start := 1;
  Done := False;
  for i := 1 to Length(S) do
    if S[i] = #10 then begin
      Line := Copy(S, Start, i - Start + 1);
      if not Done and P64StartsText(Trim(Line), 'mode=') then begin
        if (Length(Line) >= 2) and (Line[Length(Line) - 1] = #13) then Line := 'mode=off' + #13#10
        else Line := 'mode=off' + #10;
        Done := True;
      end;
      Outp := Outp + Line;
      Start := i + 1;
    end;
  if Start <= Length(S) then begin
    Line := Copy(S, Start, Length(S) - Start + 1);
    if not Done and P64StartsText(Trim(Line), 'mode=') then begin
      Line := 'mode=off';
      Done := True;
    end;
    Outp := Outp + Line;
  end;
  if not Done then Outp := Outp + 'mode=off' + #13#10;
  Tmp := Dest + P64TmpSuffix;
  P64DeleteOwn(Tmp);
  if not SaveStringToFile(Tmp, Outp, False) then begin
    Err := 'cannot write ' + Tmp;
    Exit;
  end;
  if not P64MoveFileRetry(Tmp, Dest, P64MoveReplace or P64MoveWriteThrough, Code) then begin
    Err := 'cannot rename ' + Tmp + ' to ' + Dest + ': ' + SysErrorMessage(Code);
    P64DeleteOwn(Tmp);
    Exit;
  end;
  P64Log('placed ' + Dest + ' with mode=off kept from the earlier install');
  Result := True;
end;

// ---------------------------------------------------------------------------------------------------------------
// The manifest: a careful scan of VP64\manifest.json for format, release and x86_dlls[].sha256 (tools/release/README.md
// section 5). Strings are read with their escapes; only keys of the right object at the right depth count.

function P64ManifestX86(const FileName: String; var Shas: TArrayOfString; var Release, Err: String): Boolean;
var
  S: AnsiString;
  i, n, Depth, ArrDepth, k: Integer;
  c: Char;
  Tok, Key, Pending, Format: String;
  HavePending, ExpectVal, InArr: Boolean;
begin
  Result := False;
  SetArrayLength(Shas, 0);
  Release := '';
  Format := '';
  if not LoadStringFromFile(FileName, S) then begin
    Err := 'cannot read the manifest ' + FileName;
    Exit;
  end;
  n := Length(S);
  i := 1;
  Depth := 0;
  ArrDepth := -1;
  InArr := False;
  HavePending := False;
  ExpectVal := False;
  Key := '';
  while i <= n do begin
    c := S[i];
    if c = '"' then begin
      Tok := '';
      i := i + 1;
      while (i <= n) and (S[i] <> '"') do begin
        if S[i] = '\' then begin
          if i + 1 > n then break;
          Tok := Tok + S[i + 1];
          i := i + 2;
        end else begin
          Tok := Tok + S[i];
          i := i + 1;
        end;
      end;
      if i > n then begin
        Err := 'the manifest ' + FileName + ' has an unterminated string';
        Exit;
      end;
      i := i + 1;
      if ExpectVal then begin
        if (Depth = 1) and (Key = 'release') then Release := Tok;
        if InArr and (Depth = ArrDepth + 1) and (Key = 'sha256') then begin
          if not P64IsHex64(Tok) then begin
            Err := 'the manifest ' + FileName + ' has an x86_dlls sha256 that is not 64 hex digits';
            Exit;
          end;
          k := GetArrayLength(Shas);
          SetArrayLength(Shas, k + 1);
          Shas[k] := Lowercase(Tok);
        end;
        ExpectVal := False;
      end else begin
        Pending := Tok;
        HavePending := True;
      end;
    end else begin
      if c = '{' then begin
        Depth := Depth + 1;
        ExpectVal := False;
        HavePending := False;
      end else if c = '[' then begin
        Depth := Depth + 1;
        if ExpectVal and (Depth = 2) and (Key = 'x86_dlls') then begin
          InArr := True;
          ArrDepth := Depth;
        end;
        ExpectVal := False;
        HavePending := False;
      end else if (c = '}') or (c = ']') then begin
        if InArr and (c = ']') and (Depth = ArrDepth) then InArr := False;
        Depth := Depth - 1;
        ExpectVal := False;
        HavePending := False;
      end else if c = ':' then begin
        if not HavePending then begin
          Err := 'the manifest ' + FileName + ' is not valid JSON (":" without a key)';
          Exit;
        end;
        Key := Pending;
        HavePending := False;
        ExpectVal := True;
      end else if c = ',' then begin
        ExpectVal := False;
        HavePending := False;
      end else if (c <> ' ') and (c <> #9) and (c <> #13) and (c <> #10) then begin
        Tok := '';
        while (i <= n) and (Pos(S[i], ',}] '#9#13#10) = 0) do begin
          Tok := Tok + S[i];
          i := i + 1;
        end;
        if ExpectVal and (Depth = 1) and (Key = 'format') then Format := Tok;
        ExpectVal := False;
        continue;
      end;
      i := i + 1;
    end;
  end;
  if Depth <> 0 then begin
    Err := 'the manifest ' + FileName + ' is not valid JSON (unbalanced brackets)';
    Exit;
  end;
  if Format <> '1' then begin
    Err := 'the manifest ' + FileName + ' has format "' + Format + '", expected 1';
    Exit;
  end;
  if GetArrayLength(Shas) = 0 then begin
    Err := 'the manifest ' + FileName + ' lists no x86_dlls';
    Exit;
  end;
  Result := True;
end;

function P64InList(const S: String; const L: TArrayOfString): Boolean;
var
  i: Integer;
begin
  Result := False;
  for i := 0 to GetArrayLength(L) - 1 do
    if L[i] = S then begin
      Result := True;
      Exit;
    end;
end;

// ---------------------------------------------------------------------------------------------------------------
// The record: <MyGames>\VP64\install\record.txt (complete) and record.partial (the journal of an install in progress).
// UTF-8 lines, fields separated by TAB. Paths are written relative to CpDir (CP\...) or MyGames (MG\...), absolute
// otherwise (AB\...). Format: installer-notes section 13.2.

function P64InstallDir(const MyGames: String): String;
begin
  Result := AddBackslash(MyGames) + 'VP64\install';
end;

function P64BackupDir(const MyGames: String): String;
begin
  Result := P64InstallDir(MyGames) + '\backup';
end;

function P64RecordFile(const MyGames: String): String;
begin
  Result := P64InstallDir(MyGames) + '\record.txt';
end;

function P64PartialFile(const MyGames: String): String;
begin
  Result := P64InstallDir(MyGames) + '\record.partial';
end;

function P64Encode(const Path, MyGames, CpDir: String): String;
begin
  if (CpDir <> '') and P64StartsText(Path, AddBackslash(CpDir)) then
    Result := 'CP\' + Copy(Path, Length(AddBackslash(CpDir)) + 1, Length(Path))
  else if P64StartsText(Path, AddBackslash(MyGames)) then
    Result := 'MG\' + Copy(Path, Length(AddBackslash(MyGames)) + 1, Length(Path))
  else
    Result := 'AB\' + Path;
end;

function P64Decode(const S, MyGames, CpDir: String): String;
begin
  if P64StartsText(S, 'CP\') then Result := AddBackslash(CpDir) + Copy(S, 4, Length(S))
  else if P64StartsText(S, 'MG\') then Result := AddBackslash(MyGames) + Copy(S, 4, Length(S))
  else if P64StartsText(S, 'AB\') then Result := Copy(S, 4, Length(S))
  else Result := '';
end;

function P64Dash(const S: String): String;
begin
  if S = '' then Result := '-' else Result := S;
end;

function P64Undash(const S: String): String;
begin
  if S = '-' then Result := '' else Result := S;
end;

function P64WriteRecord(const FileName: String; const H: TP64Head; const E: TP64Entries; Complete: Boolean;
  var Err: String): Boolean;
var
  L: TArrayOfString;
  i, n, Code: Integer;
  Tmp, Mode: String;
begin
  Result := False;
  n := GetArrayLength(E);
  SetArrayLength(L, 7 + n + 1);
  L[0] := P64RecordMagic + #9 + IntToStr(P64RecordFormat);
  L[1] := 'release' + #9 + H.Release;
  L[2] := 'variant' + #9 + H.Variant;
  L[3] := 'config' + #9 + H.Config;
  L[4] := 'form' + #9 + H.Form;
  L[5] := 'cpdir' + #9 + P64Encode(H.CpDir, H.MyGames, '');
  L[6] := 'mygames' + #9 + H.MyGames;
  for i := 0 to n - 1 do
    L[7 + i] := E[i].Kind + #9 + P64Dash(E[i].H1) + #9 + P64Dash(E[i].H2) + #9 +
      P64Encode(E[i].Path, H.MyGames, H.CpDir);
  if Complete then Mode := 'end' else Mode := 'partial';
  L[7 + n] := Mode + #9 + IntToStr(n);
  Tmp := FileName + P64TmpSuffix;
  P64DeleteOwn(Tmp);
  if not SaveStringsToUTF8File(Tmp, L, False) then begin
    Err := 'cannot write ' + Tmp;
    Exit;
  end;
  if not P64MoveFileRetry(Tmp, FileName, P64MoveReplace or P64MoveWriteThrough, Code) then begin
    Err := 'cannot rename ' + Tmp + ' to ' + FileName + ': ' + SysErrorMessage(Code);
    P64DeleteOwn(Tmp);
    Exit;
  end;
  Result := True;
end;

// Field Idx (0-based) of a TAB-separated line.
function P64Field(const Line: String; Idx: Integer): String;
var
  i, f, Start: Integer;
begin
  Result := '';
  f := 0;
  Start := 1;
  for i := 1 to Length(Line) + 1 do
    if (i > Length(Line)) or (Line[i] = #9) then begin
      if f = Idx then begin
        Result := Copy(Line, Start, i - Start);
        Exit;
      end;
      f := f + 1;
      Start := i + 1;
    end;
end;

// Reads record.txt, else record.partial. MyGames is the folder the record was found in (the record's own mygames line
// is informational: a moved Documents folder still resolves).
function P64ReadRecord(const MyGames: String; var H: TP64Head; var E: TP64Entries; var Err: String): Boolean;
var
  L: TArrayOfString;
  FileName, Line, Kind: String;
  i, n, k, Count: Integer;
  SeenEnd: Boolean;
begin
  Result := False;
  SetArrayLength(E, 0);
  H.MyGames := MyGames;
  H.CpDir := '';
  H.Release := '';
  H.Variant := '';
  H.Config := '';
  H.Form := '';
  H.Complete := False;
  FileName := P64RecordFile(MyGames);
  if not FileExists(FileName) then FileName := P64PartialFile(MyGames);
  if not FileExists(FileName) then begin
    Err := 'no install record in ' + P64InstallDir(MyGames);
    Exit;
  end;
  if not LoadStringsFromFile(FileName, L) then begin
    Err := 'cannot read ' + FileName;
    Exit;
  end;
  n := GetArrayLength(L);
  if n > 0 then begin
    Line := L[0];
    if (Length(Line) > 0) and (Ord(Line[1]) = $FEFF) then L[0] := Copy(Line, 2, Length(Line));
  end;
  if (n < 1) or (P64Field(L[0], 0) <> P64RecordMagic) or (P64Field(L[0], 1) <> IntToStr(P64RecordFormat)) then begin
    Err := FileName + ' is not an install record of format ' + IntToStr(P64RecordFormat);
    Exit;
  end;
  SeenEnd := False;
  Count := -1;
  for i := 1 to n - 1 do begin
    Line := L[i];
    if Line = '' then continue;
    Kind := P64Field(Line, 0);
    if Kind = 'release' then H.Release := P64Field(Line, 1)
    else if Kind = 'variant' then H.Variant := P64Field(Line, 1)
    else if Kind = 'config' then H.Config := P64Field(Line, 1)
    else if Kind = 'form' then H.Form := P64Field(Line, 1)
    else if Kind = 'cpdir' then H.CpDir := P64Decode(P64Field(Line, 1), MyGames, '')
    else if Kind = 'mygames' then begin end
    else if (Kind = 'end') or (Kind = 'partial') then begin
      SeenEnd := True;
      H.Complete := Kind = 'end';
      Count := StrToIntDef(P64Field(Line, 1), -1);
    end else if (Kind = 'dir') or (Kind = 'backup') or (Kind = 'added') or (Kind = 'ini') or (Kind = 'replaced')
      or (Kind = 'saved') or (Kind = 'options') or (Kind = 'vpfix') then begin
      if H.CpDir = '' then begin
        Err := FileName + ': a step before the cpdir line';
        Exit;
      end;
      k := GetArrayLength(E);
      SetArrayLength(E, k + 1);
      E[k].Kind := Kind;
      E[k].H1 := P64Undash(P64Field(Line, 1));
      E[k].H2 := P64Undash(P64Field(Line, 2));
      E[k].Path := P64Decode(P64Field(Line, 3), MyGames, H.CpDir);
      if E[k].Path = '' then begin
        Err := FileName + ': a path that is not CP\, MG\ or AB\: ' + Line;
        Exit;
      end;
    end else begin
      Err := FileName + ': a line not understood: ' + Line;
      Exit;
    end;
  end;
  if not SeenEnd or (Count <> GetArrayLength(E)) then begin
    Err := FileName + ' is cut short (no end line, or a step count that does not match)';
    Exit;
  end;
  if H.CpDir = '' then begin
    Err := FileName + ' names no cpdir';
    Exit;
  end;
  P64Log('read ' + FileName + ': release ' + H.Release + ', variant ' + H.Variant + ', config ' + H.Config +
    ', form ' + H.Form + ', cpdir ' + H.CpDir + ', ' + IntToStr(GetArrayLength(E)) + ' steps');
  Result := True;
end;

// ---------------------------------------------------------------------------------------------------------------
// The journal of the install in progress (P64Head, P64Steps). Each step is appended and the journal written to
// record.partial (once the install folder exists), so an install stopped from outside can still be removed.

procedure P64Checkpoint(const What: String);
begin
  P64StepCount := P64StepCount + 1;
  if (P64FaultAt > 0) and (P64StepCount = P64FaultAt) then
    RaiseException('injected fault at step ' + IntToStr(P64StepCount) + ' (' + What + '; tests only)');
end;

procedure P64Step(const Kind, Path, H1, H2: String);
var
  k: Integer;
  Err: String;
begin
  k := GetArrayLength(P64Steps);
  SetArrayLength(P64Steps, k + 1);
  P64Steps[k].Kind := Kind;
  P64Steps[k].Path := Path;
  P64Steps[k].H1 := H1;
  P64Steps[k].H2 := H2;
  P64Log('step ' + IntToStr(k + 1) + ': ' + Kind + ' ' + Path);
  if DirExists(P64InstallDir(P64Head.MyGames)) then
    if not P64WriteRecord(P64PartialFile(P64Head.MyGames), P64Head, P64Steps, False, Err) then
      RaiseException(Err);
  P64Checkpoint(Kind + ' ' + Path);
end;

procedure P64MakeDir(const Dir: String);
begin
  if DirExists(Dir) then Exit;
  if not CreateDir(Dir) then RaiseException('cannot create the folder ' + Dir);
  P64Step('dir', Dir, '', '');
end;

// Backs a file up into the backup folder under its SHA-256 (once per content) and returns that SHA-256.
function P64Backup(const FileName: String): String;
var
  B, Err: String;
begin
  Result := P64Sha(FileName);
  if Result = '' then RaiseException('cannot read ' + FileName + ' to back it up');
  B := AddBackslash(P64BackupDir(P64Head.MyGames)) + Result;
  if P64Sha(B) = Result then begin
    P64Log('backup of ' + FileName + ' already there: ' + B);
    Exit;
  end;
  if not P64PlaceFile(FileName, B, Result, Err) then RaiseException('backup of ' + FileName + ': ' + Err);
  P64Step('backup', B, Result, '');
end;

// Ticket 0733: the bytes Data (SHA-256 Sha) as a backup of this install, as P64Backup does for a file: written to a
// temporary file, checked, renamed into place and recorded; nothing is written when that backup is already there.
procedure P64BackupBytes(const Sha: String; const Data: AnsiString; const What: String);
var
  B, Tmp: String;
  Code: Integer;
begin
  B := AddBackslash(P64BackupDir(P64Head.MyGames)) + Sha;
  if P64Sha(B) = Sha then begin
    P64Log('backup of ' + What + ' already there: ' + B);
    Exit;
  end;
  Tmp := B + P64TmpSuffix;
  P64DeleteOwn(Tmp);
  if not SaveStringToFile(Tmp, Data, False) then RaiseException('backup of ' + What + ': cannot write ' + Tmp);
  if P64Sha(Tmp) <> Sha then begin
    P64DeleteOwn(Tmp);
    RaiseException('backup of ' + What + ': ' + Tmp + ' does not have the SHA-256 ' + Sha);
  end;
  if not P64MoveFileRetry(Tmp, B, P64MoveReplace or P64MoveWriteThrough, Code) then begin
    P64DeleteOwn(Tmp);
    RaiseException('backup of ' + What + ': cannot rename ' + Tmp + ' to ' + B + ': ' + SysErrorMessage(Code));
  end;
  P64Log('placed ' + B + ' (' + Sha + ', ' + What + ')');
  P64Step('backup', B, Sha, '');
end;

// ---------------------------------------------------------------------------------------------------------------
// Going back. Mode 0 = rollback of a failed install (P64Steps), 1 = removal by the record, 2 = clean-up of a stale
// record (only the backups, the record and the folders), 3 = removal by the record for an update (ticket 0733: as 1,
// but VP64Options.ini's 'options' entry is not put back; the file stays as `vp64helper off` left it, the player's).
// Returns False when something could not be put back.

// Ticket 0638: True while the proxy still holds the place of VP's DLL that the record replaced (the 'replaced' line of
// <CpDir>\CvGameCore_Expansion2.dll and the file still hashes to what the install put there). A 'vpfix' file is put back
// only then: once Vox Populi was updated or changed over the patch, its files are the new VP's, never the old ones.
function P64DllLive(const H: TP64Head; const E: TP64Entries): Boolean;
var
  i: Integer;
begin
  Result := False;
  for i := 0 to GetArrayLength(E) - 1 do
    if (E[i].Kind = 'replaced') and P64SameText(E[i].Path, AddBackslash(H.CpDir) + P64ProxyName) then begin
      Result := (E[i].H2 <> '') and (P64Sha(E[i].Path) = E[i].H2);
      Exit;
    end;
end;

function P64Revert(const H: TP64Head; const E: TP64Entries; Mode: Integer): Boolean;
var
  i, j: Integer;
  Cur, B, Err: String;
  KeepBackups: TArrayOfString;
  DllLive: Boolean;
begin
  Result := True;
  SetArrayLength(KeepBackups, 0);
  DllLive := (Mode <> 2) and P64DllLive(H, E);   // once, before the proxy's own line is reverted below
  for i := GetArrayLength(E) - 1 downto 0 do begin
    if Mode = 2 then begin
      // stale: nothing of the patch is in CpDir any more; only our own files under MyGames go
    end else if (E[i].Kind = 'vpfix') and (E[i].H1 = '') then begin
      // ticket 5295 (MC #34915): a file the install ADDED (VPUI\FrontEnd\LoadMenu.lua, which Vox Populi 5.5 does not
      // have): deleted only while it is ours (H2) and the proxy holds the recorded place (as a replaced file below:
      // after a Vox Populi update a file of that name is the new VP's)
      Cur := P64Sha(E[i].Path);
      if Cur = '' then
        P64Log('already gone: ' + E[i].Path)
      else if Cur <> E[i].H2 then
        P64Note('left as it is (changed since the install, SHA-256 ' + Cur + '): ' + E[i].Path)
      else if not DllLive then
        P64Note('left as it is: ' + E[i].Path + ' (the patch''s DLL is not in Vox Populi''s place any more: Vox ' +
          'Populi was changed after the install)')
      else if not P64DeleteOwn(E[i].Path) then begin
        P64Note('cannot delete ' + E[i].Path);
        Result := False;
      end else
        P64Log('removed the added file ' + E[i].Path);
    end else if E[i].Kind = 'vpfix' then begin
      // ticket 0638: Vox Populi's file back only while the proxy holds the recorded place and the file is ours
      Cur := P64Sha(E[i].Path);
      B := AddBackslash(P64BackupDir(H.MyGames)) + E[i].H1;
      if Cur = E[i].H1 then
        P64Log('already Vox Populi''s own file: ' + E[i].Path)
      else if Cur = '' then
        P64Note('Vox Populi''s file is gone, not put back: ' + E[i].Path)
      else if Cur <> E[i].H2 then
        P64Note('left as it is (changed since the install, SHA-256 ' + Cur + '): ' + E[i].Path)
      else if not DllLive then
        P64Note('left as it is: ' + E[i].Path + ' (the patch''s DLL is not in Vox Populi''s place any more: Vox ' +
          'Populi was changed after the install, and its files are not put back to the old ones)')
      else if not P64PlaceFile(B, E[i].Path, E[i].H1, Err) then begin
        P64Note('NOT restored: ' + E[i].Path + ': ' + Err);
        Result := False;
        j := GetArrayLength(KeepBackups);
        SetArrayLength(KeepBackups, j + 1);
        KeepBackups[j] := E[i].H1;
      end else
        P64Log('restored Vox Populi''s own ' + E[i].Path + ' from its backup (' + E[i].H1 + ')');
    end else if E[i].Kind = 'replaced' then begin
      Cur := P64Sha(E[i].Path);
      B := AddBackslash(P64BackupDir(H.MyGames)) + E[i].H1;
      if Cur = E[i].H1 then
        P64Log('already the original: ' + E[i].Path)
      else if (Cur = E[i].H2) or (Cur = '') then begin
        if not P64PlaceFile(B, E[i].Path, E[i].H1, Err) then begin
          P64Note('NOT restored: ' + E[i].Path + ': ' + Err);
          Result := False;
          j := GetArrayLength(KeepBackups);
          SetArrayLength(KeepBackups, j + 1);
          KeepBackups[j] := E[i].H1;
        end else
          P64Log('restored ' + E[i].Path + ' from its backup (' + E[i].H1 + ')');
      end else begin
        P64Note('left as it is (changed since the install, SHA-256 ' + Cur + '): ' + E[i].Path +
          '; its original is kept as ' + B);
        j := GetArrayLength(KeepBackups);
        SetArrayLength(KeepBackups, j + 1);
        KeepBackups[j] := E[i].H1;
      end;
    end else if (E[i].Kind = 'added') or (E[i].Kind = 'ini') then begin
      if not FileExists(E[i].Path) then
        P64Log('already gone: ' + E[i].Path)
      else begin
        Cur := P64Sha(E[i].Path);
        if (Cur = E[i].H1) or ((E[i].Kind = 'ini') and (P64IniNormHash(E[i].Path) = E[i].H2)) then begin
          if not P64DeleteOwn(E[i].Path) then begin
            P64Note('cannot delete ' + E[i].Path);
            Result := False;
          end;
        end else
          P64Note('left as it is (changed since the install): ' + E[i].Path);
      end;
    end else if (E[i].Kind = 'options') and (Mode = 3) then begin
      // ticket 0733: an update keeps the player's file; P64Install carried this entry's backup into the new install
      P64Log('update: ' + E[i].Path + ' kept as it is now (SHA-256 ' + P64Sha(E[i].Path) + '), not put back to the ' +
        'file before the install; the new install takes over its record of that file')
    end else if (E[i].Kind = 'options') and (Mode = 1) then begin
      // ticket 0574: VP64Options.ini as the installer found it, when it still holds what the installer wrote (after
      // `vp64helper off`, which gives back the bytes `on` found); a rollback (mode 0) leaves it to its 'saved' entry
      Cur := P64Sha(E[i].Path);
      if Cur = E[i].H1 then
        P64Log('already as before the install: ' + E[i].Path)
      else if Cur <> E[i].H2 then begin
        P64Note('left as it is (changed since the install, SHA-256 ' + Cur + '): ' + E[i].Path +
          '; the patch had set the keys of ' + P64OptionsSetName);
        if E[i].H1 <> '' then begin
          j := GetArrayLength(KeepBackups);
          SetArrayLength(KeepBackups, j + 1);
          KeepBackups[j] := E[i].H1;
          P64Note('your file as it was before the install is kept as ' +
            AddBackslash(P64BackupDir(H.MyGames)) + E[i].H1);
        end;
      end else if E[i].H1 = '' then begin
        if not P64DeleteOwn(E[i].Path) then begin
          P64Note('cannot delete ' + E[i].Path);
          Result := False;
        end;
      end else begin
        B := AddBackslash(P64BackupDir(H.MyGames)) + E[i].H1;
        if not P64PlaceFile(B, E[i].Path, E[i].H1, Err) then begin
          P64Note('NOT restored: ' + E[i].Path + ': ' + Err);
          Result := False;
          j := GetArrayLength(KeepBackups);
          SetArrayLength(KeepBackups, j + 1);
          KeepBackups[j] := E[i].H1;
        end else
          P64Log('restored ' + E[i].Path + ' from its backup (' + E[i].H1 + ')');
      end;
    end else if (E[i].Kind = 'saved') and (Mode = 0) then begin
      // rollback only: a failed `vp64helper on` may have changed these; a removal leaves them to `vp64helper off`
      Cur := P64Sha(E[i].Path);
      if E[i].H1 = '' then begin
        if FileExists(E[i].Path) then begin
          if not P64DeleteOwn(E[i].Path) then begin
            P64Note('cannot delete ' + E[i].Path);
            Result := False;
          end;
        end;
      end else if Cur <> E[i].H1 then begin
        B := AddBackslash(P64BackupDir(H.MyGames)) + E[i].H1;
        if not P64PlaceFile(B, E[i].Path, E[i].H1, Err) then begin
          P64Note('NOT restored: ' + E[i].Path + ': ' + Err);
          Result := False;
        end else
          P64Log('restored ' + E[i].Path + ' from its backup (' + E[i].H1 + ')');
      end;
    end;
  end;
  // the backups, then the record, then the folders; after a failure above all of them stay, so that the record can
  // be used again
  if not Result then begin
    P64Note('the install record and its backups stay in ' + P64InstallDir(H.MyGames) + ' for another attempt');
    Exit;
  end;
  for i := GetArrayLength(E) - 1 downto 0 do
    if E[i].Kind = 'backup' then begin
      if P64InList(E[i].H1, KeepBackups) then
        P64Log('backup kept: ' + E[i].Path)
      else if not P64DeleteOwn(E[i].Path) then begin
        P64Note('cannot delete the backup ' + E[i].Path);
        Result := False;
      end;
    end;
  if GetArrayLength(KeepBackups) = 0 then begin
    P64DeleteOwn(P64RecordFile(H.MyGames));
    P64DeleteOwn(P64PartialFile(H.MyGames));
    P64DeleteOwn(P64RecordFile(H.MyGames) + P64TmpSuffix);
    P64DeleteOwn(P64PartialFile(H.MyGames) + P64TmpSuffix);
  end else
    P64Note('the install record and the kept backups stay in ' + P64InstallDir(H.MyGames));
  for i := GetArrayLength(E) - 1 downto 0 do
    if E[i].Kind = 'dir' then begin
      if DirExists(E[i].Path) then begin
        if RemoveDir(E[i].Path) then P64Log('removed the folder ' + E[i].Path)
        else P64Log('folder not empty, left: ' + E[i].Path);
      end;
    end;
end;

// ---------------------------------------------------------------------------------------------------------------
// The helper

// Ticket 5564 (fork #88): the text a helper run printed, its non-empty lines joined by ' / ' ('' = none).
function P64HelperOutput(const OutFile: String): String;
var
  L: TArrayOfString;
  i: Integer;
  S: String;
begin
  Result := '';
  if not LoadStringsFromFile(OutFile, L) then Exit;
  for i := 0 to GetArrayLength(L) - 1 do begin
    S := Trim(L[i]);
    if S <> '' then begin
      if Result <> '' then Result := Result + ' / ';
      Result := Result + S;
    end;
  end;
end;

// Ticket 5564 (fork #88): ': <the helper's own line>' for an error message, or a note that it printed none.
function P64HelperReason: String;
begin
  if P64HelperSaid <> '' then Result := ': ' + P64HelperSaid
  else Result := ' (the helper printed no reason)';
end;

// The helper prints its result, and the reason of a refusal, only as one line on stdout (vp64helper.cpp Out); it
// writes no log file. Until ticket 5564 (fork #88) the installer ran it hidden with that output going nowhere, so a
// refusal reached the player as a bare exit code and a pointer to Logs\VP64, where nothing had been written. Now it
// runs through cmd.exe (/D: no AutoRun commands; /S: the outer quotes stripped as they are) with its stdout and
// stderr in a file in {tmp}; P64HelperSaid holds that text for the error message, and the setup log gets it. The exit
// code is the helper's (cmd /C returns its command's). A helper file that is missing counts as not started (code 2),
// as Exec gave it before.
function P64RunHelper(const Helper, Verb, MyGames, CpDir: String; var Code: Integer): Boolean;
var
  Params, OutFile: String;
begin
  Params := Verb + ' --config "' + AddBackslash(MyGames) + 'config.ini" --options "' + AddBackslash(CpDir) +
    P64IniName + '" --vp64-options "' + AddBackslash(MyGames) + 'VP64Options.ini"';
  P64Log('run ' + Helper + ' ' + Params);
  P64HelperSaid := '';
  Code := -1;
  if not FileExists(Helper) then begin
    Code := 2;
    Result := False;
    P64Log('helper ' + Verb + ' could not be started: ' + SysErrorMessage(Code));
    Exit;
  end;
  OutFile := ExpandConstant('{tmp}\p64-helper-' + Verb + '.txt');
  DeleteFile(OutFile);
  Result := Exec(ExpandConstant('{cmd}'), '/D /S /C ""' + Helper + '" ' + Params + ' > "' + OutFile + '" 2>&1"',
    CpDir, SW_HIDE, ewWaitUntilTerminated, Code);
  if Result then begin
    P64HelperSaid := P64HelperOutput(OutFile);
    P64Log('helper ' + Verb + ' exit code ' + IntToStr(Code) + '; it said: ' + P64HelperSaid);
  end else
    P64Log('helper ' + Verb + ' could not be started: ' + SysErrorMessage(Code));
end;

// Ticket 5564 (fork #88): config.ini as `vp64helper on` needs it (proxy_cfgini.cpp Parse and On): writable, a text
// file (not UTF-16, no NUL byte), with a [DisableSystems] section (a line that is "[DisableSystems]" once trimmed, in
// any letter case). '' when it is so, else the refusal with its remedy. P64InstallCore checks it before any change, so
// that such a file is no longer found by the helper after the whole copy ("refused with exit code 1", then undone).
function P64ConfigIniProblem(const MyGames: String): String;
var
  F: String;
  Raw: AnsiString;
  A, B, E, N: Integer;
  Found: Boolean;
begin
  Result := '';
  F := AddBackslash(MyGames) + 'config.ini';
  A := P64GetFileAttributes(F);
  if (A <> -1) and ((A and 1) <> 0) then begin   // FILE_ATTRIBUTE_READONLY
    Result := F + ' is read-only, so the patch cannot write its settings into it. Clear its Read-only box (right-click ' +
      'the file, Properties), then run this installer again; nothing was changed';
    Exit;
  end;
  if not LoadStringFromFile(F, Raw) then begin
    Result := 'cannot read ' + F + '; nothing was changed';
    Exit;
  end;
  if (Length(Raw) >= 2) and (((Ord(Raw[1]) = $FF) and (Ord(Raw[2]) = $FE)) or
                             ((Ord(Raw[1]) = $FE) and (Ord(Raw[2]) = $FF))) then begin
    Result := F + ' is saved as UTF-16 ("Unicode"), which the patch cannot edit. Save it again as ANSI or UTF-8 (or ' +
      'delete it and start the game once, so that the game writes it again), then run this installer again; nothing ' +
      'was changed';
    Exit;
  end;
  if Pos(#0, Raw) > 0 then begin
    Result := F + ' is not a text file (it holds NUL bytes). Delete it and start the game once with Vox Populi, so ' +
      'that the game writes it again, then run this installer again; nothing was changed';
    Exit;
  end;
  // the helper's line rule exactly (proxy_cfgini.cpp SplitLines, SectionName): lines end at LF, one CR before it is
  // not part of the line, a UTF-8 BOM before the first line is skipped, only spaces and tabs are trimmed. So a file
  // with CR CR LF line ends (written in text mode by another program; installer-notes 17.4's fixture trap) has no
  // section for the helper although the text holds "[DisableSystems]".
  Found := False;
  B := 1;
  if (Length(Raw) >= 3) and (Ord(Raw[1]) = $EF) and (Ord(Raw[2]) = $BB) and (Ord(Raw[3]) = $BF) then B := 4;
  while (B <= Length(Raw)) and not Found do begin
    E := B;
    while (E <= Length(Raw)) and (Raw[E] <> #10) do E := E + 1;
    N := E;                                        // the line is Raw[B .. N-1]
    if (E <= Length(Raw)) and (N > B) and (Raw[N - 1] = #13) then N := N - 1;
    while (B < N) and ((Raw[B] = ' ') or (Raw[B] = #9)) do B := B + 1;
    while (N > B) and ((Raw[N - 1] = ' ') or (Raw[N - 1] = #9)) do N := N - 1;
    if CompareText(String(Copy(Raw, B, N - B)), '[DisableSystems]') = 0 then Found := True;
    B := E + 1;
  end;
  if not Found then begin
    if Pos('[disablesystems]', Lowercase(String(Raw))) > 0 then
      Result := F + ' has a [DisableSystems] line the patch cannot read: its line ends are not the game''s own (CR LF), ' +
        'for example after another program edited it. Delete the file and start the game once with Vox Populi, so ' +
        'that the game writes it again, then run this installer again; nothing was changed'
    else
      Result := F + ' has no [DisableSystems] section (an empty or damaged file). Start the game once with Vox ' +
        'Populi, so that the game writes it again, then run this installer again; nothing was changed';
  end;
end;

function P64SideFilesExist(const MyGames: String): Boolean;
begin
  Result := FileExists(AddBackslash(MyGames) + 'vp64-config-side.ini') or
    FileExists(AddBackslash(MyGames) + 'vp64-options-side.ini');
end;

// `vp64helper off` before a removal. HelperSha '' = no hash to check (a hand install). False = refuse the removal.
function P64HelperOff(const MyGames, CpDir, HelperSha: String; var Err: String): Boolean;
var
  Helper: String;
  Code: Integer;
  Runnable: Boolean;
begin
  Result := False;
  // Issue 2602 (2026-11-16): `off` has something to put back only when `on` ran, i.e. when its side files are beside
  // config.ini / VP64Options.ini (installer-notes 9, 11.4: without them `off` changes neither file). A thin install never
  // runs `on`, and the helper of a layout older than issue 0030 (e.g. the pinned x64-04b1211b-pfdee656's b8ac9a64)
  // refuses the --vp64-options argument with its usage exit 2 [L, installer-notes 12.8], which made every removal of
  // such a thin install fail. So without side files `off` is skipped.
  if not P64SideFilesExist(MyGames) then begin
    P64Log('no side files beside config.ini (vp64-config-side.ini, vp64-options-side.ini): `vp64helper off` has ' +
      'nothing to put back, skipped');
    Result := True;
    Exit;
  end;
  Helper := AddBackslash(CpDir) + P64HelperName;
  Runnable := FileExists(Helper) and ((HelperSha = '') or (P64Sha(Helper) = HelperSha));
  if not Runnable then begin
    if P64SideFilesExist(MyGames) then begin
      Err := 'the patch''s helper ' + Helper + ' is missing or changed, and the patch''s settings are still in ' +
        'config.ini (side files vp64-config-side.ini / vp64-options-side.ini in ' + MyGames + '); nothing was removed';
      Exit;
    end;
    P64Log('helper missing or changed and no side files: `off` not needed, skipped');
    Result := True;
    Exit;
  end;
  if not P64RunHelper(Helper, 'off', MyGames, CpDir, Code) then begin
    if P64SideFilesExist(MyGames) then begin
      Err := 'the patch''s helper ' + Helper + ' could not be started (' + SysErrorMessage(Code) +
        '), and the patch''s settings are still in config.ini; nothing was removed';
      Exit;
    end;
    P64Log('helper could not be started and no side files: skipped');
    Result := True;
    Exit;
  end;
  if Code <> 0 then begin
    Err := '`vp64helper off` failed with exit code ' + IntToStr(Code) + P64HelperReason + '; nothing was removed';
    Exit;
  end;
  Result := True;
end;

// ---------------------------------------------------------------------------------------------------------------
// Ticket 0984 (route A of ticket 0871): GraphicsSettingsDX11.ini's Terrain64Chunks capped at 16 by `vp64helper
// terrain-cap`, so that Terrain Detail Minimum does not run the game out of texture slots (the interface's icons black).
// The helper keeps the player's value in vp64-graphics-side.ini beside the ini. The install runs `on` as its last step in
// every configuration (thin included: the fault is the game's own and hits the 32-bit game too); a failure there is a
// note, never a failed install (the helper writes nothing on a refusal). The removal runs `off` before anything else
// changes, and only when the side file exists (so the helper of a layout older than 0984, which has no such verb, is never
// asked). `vp64helper off` (the player's off switch) keeps the cap; research/02-exe-internals/terrain-detail-0-interface-
// icons.md section 6.

function P64GfxSideExists(const MyGames: String): Boolean;
begin
  Result := FileExists(AddBackslash(MyGames) + P64GfxSideName);
end;

function P64RunTerrainCap(const Helper, Verb, MyGames, WorkDir: String; var Code: Integer): Boolean;
var
  Params: String;
begin
  Params := 'terrain-cap ' + Verb + ' --graphics "' + AddBackslash(MyGames) + P64GfxName + '"';
  P64Log('run ' + Helper + ' ' + Params);
  Code := -1;
  Result := Exec(Helper, Params, WorkDir, SW_HIDE, ewWaitUntilTerminated, Code);
  if Result then P64Log('helper terrain-cap ' + Verb + ' exit code ' + IntToStr(Code))
  else P64Log('helper terrain-cap ' + Verb + ' could not be started: ' + SysErrorMessage(Code));
end;

// The install's last step; never fails the install.
procedure P64TerrainCapOn(const MyGames, CpDir: String);
var
  Code: Integer;
begin
  if not P64RunTerrainCap(AddBackslash(CpDir) + P64HelperName, 'on', MyGames, CpDir, Code) then
    P64Note('Terrain64Chunks in ' + AddBackslash(MyGames) + P64GfxName + ' was not capped (the helper could not be ' +
      'started); choose Terrain Detail Low or higher in the game''s video options')
  else if Code <> 0 then
    P64Note('Terrain64Chunks in ' + AddBackslash(MyGames) + P64GfxName + ' was not capped (`vp64helper terrain-cap on` ' +
      'exit code ' + IntToStr(Code) + '); choose Terrain Detail Low or higher in the game''s video options');
end;

// Before a removal. HelperSha '' = no hash to check (a hand install). False = refuse the removal (nothing changed).
function P64TerrainCapOff(const MyGames, CpDir, HelperSha: String; var Err: String): Boolean;
var
  Helper: String;
  Code: Integer;
begin
  Result := False;
  if not P64GfxSideExists(MyGames) then begin
    P64Log('no ' + P64GfxSideName + ' beside ' + P64GfxName + ': `vp64helper terrain-cap off` has nothing to put back, ' +
      'skipped');
    Result := True;
    Exit;
  end;
  Helper := AddBackslash(CpDir) + P64HelperName;
  if not FileExists(Helper) or ((HelperSha <> '') and (P64Sha(Helper) <> HelperSha)) then begin
    Err := 'the patch''s helper ' + Helper + ' is missing or changed, and your own Terrain64Chunks value is kept only in ' +
      AddBackslash(MyGames) + P64GfxSideName + '; nothing was removed';
    Exit;
  end;
  if not P64RunTerrainCap(Helper, 'off', MyGames, CpDir, Code) then begin
    Err := 'the patch''s helper ' + Helper + ' could not be started (' + SysErrorMessage(Code) + ') to put your own ' +
      'Terrain64Chunks value back; nothing was removed';
    Exit;
  end;
  if Code <> 0 then begin
    Err := '`vp64helper terrain-cap off` failed with exit code ' + IntToStr(Code) + ' (is ' + AddBackslash(MyGames) +
      P64GfxName + ' read-only?); nothing was removed';
    Exit;
  end;
  Result := True;
end;

// A stale record (Vox Populi installed over the patch: the patch's helper is gone with its files). The installer gives
// the player's Terrain64Chunks back itself, by the helper's rules (proxy_cfgini.h TerrainCapOff): the recorded value only
// where the first Terrain64Chunks line of [GraphicsDetailSettings] still reads 16 (any other value is the player's and
// stays), only the value's bytes change, the file is replaced through a temporary file; then the side file goes. An
// unreadable side file, or a file that cannot be written, leaves both as they are with a note. Never fails a removal.
procedure P64TerrainCapStaleOff(const MyGames: String);
var
  Side, Gfx, Tmp, Tr: String;
  S, T, Rec, Line, Body, Res, CrLf: AnsiString;
  i, j, k, p, n, Code: Integer;
  InSec, Done, Changed: Boolean;
begin
  Side := AddBackslash(MyGames) + P64GfxSideName;
  Gfx := AddBackslash(MyGames) + P64GfxName;
  if not FileExists(Side) then Exit;
  if not LoadStringFromFile(Side, S) then begin
    P64Note('cannot read ' + Side + '; ' + P64GfxName + ' left as it is');
    Exit;
  end;
  p := Pos('[PlayerValues]', S);
  k := Pos('Terrain64Chunks=', S);
  Rec := '';
  if (p > 0) and (k > p) then begin
    k := k + Length('Terrain64Chunks=');
    while (k <= Length(S)) and (S[k] >= '0') and (S[k] <= '9') do begin
      Rec := Rec + S[k];
      k := k + 1;
    end;
  end;
  if (Rec = '') or (Length(Rec) > 9) then begin
    P64Note(Side + ' is not the patch''s record; ' + P64GfxName + ' left as it is');
    Exit;
  end;
  if not FileExists(Gfx) then begin
    P64Log('stale: no ' + Gfx + ': nothing to put back; ' + Side + ' removed');
    P64DeleteOwn(Side);
    Exit;
  end;
  if not LoadStringFromFile(Gfx, T) then begin
    P64Note('cannot read ' + Gfx + '; your own Terrain64Chunks value (' + Rec + ') stays in ' + Side);
    Exit;
  end;
  Res := '';
  InSec := False;
  Done := False;
  Changed := False;
  i := 1;
  n := Length(T);
  while i <= n do begin
    j := i;
    while (j <= n) and (T[j] <> #10) do j := j + 1;
    Line := Copy(T, i, j - i);
    Body := Line;
    CrLf := '';
    if (Length(Body) > 0) and (Body[Length(Body)] = #13) then begin
      Body := Copy(Body, 1, Length(Body) - 1);
      CrLf := #13;
    end;
    Tr := Trim(String(Body));
    if (Length(Tr) >= 2) and (Tr[1] = '[') and (Tr[Length(Tr)] = ']') then
      InSec := CompareText(Copy(Tr, 2, Length(Tr) - 2), 'GraphicsDetailSettings') = 0
    else if InSec and not Done and (Length(Tr) > 0) and (Tr[1] <> ';') and (Tr[1] <> '#') and (Pos('=', Tr) > 1) and
      (CompareText(Trim(Copy(Tr, 1, Pos('=', Tr) - 1)), 'Terrain64Chunks') = 0) then begin
      Done := True;
      if Trim(Copy(Tr, Pos('=', Tr) + 1, Length(Tr))) = '16' then begin
        p := Pos('=', Body);
        k := p + 1;
        while (k <= Length(Body)) and ((Body[k] = ' ') or (Body[k] = #9)) do k := k + 1;
        Line := Copy(Body, 1, k - 1) + Rec + Copy(Body, k + 2, Length(Body)) + CrLf;
        Changed := True;
      end else
        P64Log('stale: Terrain64Chunks in ' + Gfx + ' was changed since the cap; kept');
    end;
    Res := Res + Line;
    if j <= n then Res := Res + #10;
    i := j + 1;
  end;
  if Changed then begin
    Tmp := Gfx + P64TmpSuffix;
    Changed := SaveStringToFile(Tmp, Res, False);
    if Changed then
      if not P64MoveFileRetry(Tmp, Gfx, P64MoveReplace or P64MoveWriteThrough, Code) then Changed := False;
    if not Changed then begin
      P64DeleteOwn(Tmp);
      P64Note('cannot write ' + Gfx + ' (read-only?); your own Terrain64Chunks value (' + Rec + ') stays in ' + Side);
      Exit;
    end;
    P64Log('stale: Terrain64Chunks ' + Rec + ' put back in ' + Gfx);
  end;
  P64DeleteOwn(Side);
end;

// ---------------------------------------------------------------------------------------------------------------
// Folders of logs and reports (RemoveLogs): files and empty folders only; a reparse point is never followed.

procedure P64DelTreeSafe(const Dir: String);
var
  F: TFindRec;
  P: String;
begin
  if not DirExists(Dir) then Exit;
  if FindFirst(AddBackslash(Dir) + '*', F) then begin
    try
      repeat
        if (F.Name <> '.') and (F.Name <> '..') then begin
          P := AddBackslash(Dir) + F.Name;
          if (F.Attributes and P64AttrReparse) <> 0 then
            P64Note('a link (reparse point) left as it is, not followed: ' + P)
          else if (F.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0 then
            P64DelTreeSafe(P)
          else if not P64DeleteOwn(P) then
            P64Note('cannot delete ' + P);
        end;
      until not FindNext(F);
    finally
      FindClose(F);
    end;
  end;
  if RemoveDir(Dir) then P64Log('removed the folder ' + Dir) else P64Log('folder left: ' + Dir);
end;

// Ticket 0623: the compositor writes its log, its rotated logs and its per-frame records into Logs itself (beside the
// game's own logs, outside Logs\VP64): shell_composite.log, shell_composite.<stamp>.log, shell_composite.<name>.csv.
// Only files whose whole name has that form are deleted (the name is checked here, not by a wildcard: FindFirst also
// matches short 8.3 names); every other file and every folder of Logs stays; a reparse point is never touched.
function P64IsCompositeLog(const Name: String): Boolean;
var
  N, Ext: String;
begin
  N := Lowercase(Name);
  Ext := Copy(N, Length(N) - 3, 4);
  Result := (Length(N) >= 19) and (Copy(N, 1, 16) = 'shell_composite.') and ((Ext = '.log') or (Ext = '.csv'));
end;

procedure P64DelCompositeLogs(const Dir: String);
var
  F: TFindRec;
  P: String;
begin
  if not DirExists(Dir) then Exit;
  if FindFirst(AddBackslash(Dir) + '*', F) then begin
    try
      repeat
        P := AddBackslash(Dir) + F.Name;
        if ((F.Attributes and FILE_ATTRIBUTE_DIRECTORY) = 0) and ((F.Attributes and P64AttrReparse) = 0)
           and P64IsCompositeLog(F.Name) then
          if not P64DeleteOwn(P) then P64Note('cannot delete ' + P);
      until not FindNext(F);
    finally
      FindClose(F);
    end;
  end;
end;

procedure P64RemoveLogs(const MyGames: String);
begin
  P64Log('removing the patch''s logs, reports and options file');
  P64DeleteOwn(AddBackslash(MyGames) + 'VP64Options.ini');
  P64DelCompositeLogs(AddBackslash(MyGames) + 'Logs');   // ticket 0623
  P64DelTreeSafe(AddBackslash(MyGames) + 'Logs\VP64');
  P64DelTreeSafe(AddBackslash(MyGames) + 'VP64\reports');
  if DirExists(AddBackslash(MyGames) + 'VP64') and RemoveDir(AddBackslash(MyGames) + 'VP64') then
    P64Log('removed the folder ' + AddBackslash(MyGames) + 'VP64');
end;

// Ticket 5199 (fork #15 / upstream #13717): with the logs box unticked the compositor's files of 0623's rule stayed
// directly in Logs, where the game never clears a file it does not write, so a Logs folder zipped for a bug report after
// the removal showed the last patched session's shell_composite.log (whose first line names MODS\(1) Community Patch)
// and read as the patch being loaded. They are moved (not deleted: D240 keeps diagnostics) into a new folder
// Logs\VP64\old\<yyyymmdd-hhnnss>\ (a suffix -2, -3, ... when it exists) beside a note that says so; nothing is made
// when there is nothing to move. A file that cannot be moved stays and is named in the notes.
const
  P64OldNote = 'VP64-removed.txt';

procedure P64MoveCompositeLogs(const MyGames: String);
var
  F: TFindRec;
  Logs, Old, Dest, P, Stamp, Moved: String;
  N, Count, Code: Integer;
begin
  Logs := AddBackslash(MyGames) + 'Logs';
  if not DirExists(Logs) then Exit;
  Dest := '';
  Moved := '';
  Count := 0;
  if FindFirst(AddBackslash(Logs) + '*', F) then begin
    try
      repeat
        P := AddBackslash(Logs) + F.Name;
        if ((F.Attributes and FILE_ATTRIBUTE_DIRECTORY) = 0) and ((F.Attributes and P64AttrReparse) = 0)
           and P64IsCompositeLog(F.Name) then begin
          if Dest = '' then begin
            Old := AddBackslash(Logs) + 'VP64\old';
            Stamp := GetDateTimeString('yyyymmdd-hhnnss', '-', ':');
            Dest := AddBackslash(Old) + Stamp;
            N := 1;
            while DirExists(Dest) or FileExists(Dest) do begin
              N := N + 1;
              Dest := AddBackslash(Old) + Stamp + '-' + IntToStr(N);
            end;
            if not ForceDirectories(Dest) then begin
              P64Note('the compositor''s logs were left in ' + Logs + ': cannot make the folder ' + Dest);
              Dest := '';
              Break;
            end;
          end;
          if P64MoveFileRetry(P, AddBackslash(Dest) + F.Name, P64MoveWriteThrough, Code) then begin
            Count := Count + 1;
            Moved := Moved + F.Name + #13#10;
          end else
            P64Note('cannot move ' + P + ' to ' + Dest + ' (error ' + IntToStr(Code) + ')');
        end;
      until not FindNext(F);
    finally
      FindClose(F);
    end;
  end;
  if Dest = '' then Exit;
  SaveStringToFile(AddBackslash(Dest) + P64OldNote,
    'The 64-bit patch (VP64) was removed on ' + GetDateTimeString('yyyy-mm-dd hh:nn:ss', '-', ':') + '.' + #13#10 +
    'These logs of its compositor (shell_composite.dll) were moved here from the Logs folder at that removal.' + #13#10 +
    'They are from patched sessions before it; they do not mean that the patch is still installed.' + #13#10 + #13#10 +
    Moved, False);
  P64Log('moved ' + IntToStr(Count) + ' of the compositor''s logs from ' + Logs + ' to ' + Dest);
end;

// The logs after a removal: RemoveLogs deletes the patch's logs, reports and options file; without it the compositor's
// files are moved out of Logs (ticket 5199), except for an update, whose install goes on with the patch in place.
procedure P64RemovalLogs(const MyGames: String; RemoveLogs: Boolean);
begin
  if RemoveLogs then P64RemoveLogs(MyGames)
  else if not P64ForUpdate then P64MoveCompositeLogs(MyGames);
end;

// ---------------------------------------------------------------------------------------------------------------
// Finding an install

// True when some file of the record still holds what the install put there. False = stale (VP reinstalled over it).
function P64RecordLive(const H: TP64Head; const E: TP64Entries): Boolean;
var
  i: Integer;
begin
  Result := False;
  if not DirExists(H.CpDir) then Exit;
  for i := 0 to GetArrayLength(E) - 1 do
    if ((E[i].Kind = 'added') or (E[i].Kind = 'ini')) and FileExists(E[i].Path) then begin
      Result := True;
      Exit;
    end;
  for i := 0 to GetArrayLength(E) - 1 do
    if (E[i].Kind = 'replaced') and (P64Sha(E[i].Path) = E[i].H2) then begin
      Result := True;
      Exit;
    end;
end;

function P64RecordExists(const MyGames: String): Boolean;
begin
  Result := FileExists(P64RecordFile(MyGames)) or FileExists(P64PartialFile(MyGames));
end;

function P64KeptDll(const CpDir: String): String;
var
  Cp: String;
begin
  Result := '';
  Cp := P64Norm(CpDir);
  if FileExists(AddBackslash(Cp) + P64KeptName) and FileExists(AddBackslash(Cp) + P64IniName) then
    Result := AddBackslash(Cp) + P64KeptName;
end;

function P64FindInstalled(const MyGames: String; var CpDir, Release, Variant: String): Boolean;
var
  H: TP64Head;
  E: TP64Entries;
  Err: String;
begin
  Result := False;
  CpDir := '';
  Release := '';
  Variant := '';
  if not P64RecordExists(P64Norm(MyGames)) then Exit;
  if not P64ReadRecord(P64Norm(MyGames), H, E, Err) then begin
    P64Log('FindInstalled: ' + Err);
    Exit;
  end;
  if not P64RecordLive(H, E) then begin
    P64Log('FindInstalled: the record names files that are all gone (VP reinstalled?): counts as not installed');
    Exit;
  end;
  CpDir := H.CpDir;
  Release := H.Release;
  Variant := H.Variant;
  if not H.Complete then P64Log('FindInstalled: an install that did not finish (record.partial)');
  Result := True;
end;

function P64CleanStale(const MyGames: String): Boolean;
var
  H: TP64Head;
  E: TP64Entries;
  Err, MG: String;
begin
  Result := False;
  MG := P64Norm(MyGames);
  if not P64RecordExists(MG) then Exit;
  if not P64ReadRecord(MG, H, E, Err) then begin
    P64Log('CleanStale: ' + Err);
    Exit;
  end;
  if P64RecordLive(H, E) then Exit;
  P64Log('the record of ' + H.Release + ' names files that are all gone (VP reinstalled over the patch?): ' +
    'removing the record and its backups');
  if P64UsesHelper(H.Config) and P64SideFilesExist(MG) then
    P64Note('config.ini may still hold the patch''s settings (side files in ' + MG + '), and the patch''s helper ' +
      'is gone with the patch''s files');
  // ticket 0984: the patch's helper is gone, so the installer gives the player's Terrain64Chunks back itself
  P64TerrainCapStaleOff(MG);
  P64Revert(H, E, 2);
  Result := True;
end;

// Issue 2602 (2603's open point 13.7, lead-2600 2026-11-16): a stale i2 record (Vox Populi reinstalled over an i2
// install: the patch's files are gone, its record is left) while the patch's side file vp64-config-side.ini is still
// beside config.ini. config.ini then still holds the patch's settings and the patch's own helper is gone with its files,
// so the NEW payload's helper runs `off` with every path named before anything is installed, and config.ini and
// VP64Options.ini go back to the player's values. Its --options is a scratch copy of the payload's vpproxy.ini in
// {tmp}, so the payload stays as built. True when nothing was needed or `off` ended with exit 0; False (Err set,
// nothing installed) otherwise.
function P64StaleHelperOff(const MyGames, PayloadDir: String; var Err: String): Boolean;
var
  H: TP64Head;
  E: TP64Entries;
  MG, Pay, E2, Scratch: String;
  Code: Integer;
begin
  Result := True;
  MG := P64Norm(MyGames);
  Pay := P64Norm(PayloadDir);
  if not P64RecordExists(MG) then Exit;
  if not P64ReadRecord(MG, H, E, E2) then Exit;     // an unreadable record: P64Install refuses it below
  if P64RecordLive(H, E) then Exit;                 // a live record: an update, its own helper runs `off`
  if not P64UsesHelper(H.Config) or not FileExists(AddBackslash(MG) + 'vp64-config-side.ini') then Exit;
  P64Log('stale i2 record of ' + H.Release + ' and the side file vp64-config-side.ini in ' + MG +
    ': the new payload''s helper runs `off` first');
  Scratch := ExpandConstant('{tmp}\p64-stale-off');
  if not ForceDirectories(Scratch) or
     not FileCopy(AddBackslash(Pay) + P64IniName, AddBackslash(Scratch) + P64IniName, False) then begin
    Err := 'cannot prepare ' + Scratch + ' for `vp64helper off`; nothing was installed';
    Result := False;
    Exit;
  end;
  if not P64RunHelper(AddBackslash(Pay) + P64HelperName, 'off', MG, Scratch, Code) or (Code <> 0) then begin
    Err := 'the patch''s settings of an earlier install are still in ' + AddBackslash(MG) + 'config.ini, and ' +
      '`vp64helper off` could not put your own values back (exit ' + IntToStr(Code) + P64HelperReason +
      '); nothing was installed';
    Result := False;
    Exit;
  end;
  P64Log('stale i2: `vp64helper off` done; config.ini holds the player''s values again');
end;

// ---------------------------------------------------------------------------------------------------------------
// Removal

function P64Remove(const MyGames: String; RemoveLogs: Boolean; var Err: String): Boolean;
var
  H: TP64Head;
  E: TP64Entries;
  MG, Cur, B, HelperSha: String;
  i, Mode: Integer;
  DllLive, CapTaken: Boolean;
begin
  Result := False;
  Err := '';
  P64Notes := '';
  MG := P64Norm(MyGames);
  P64Log('remove: My Games ' + MG);
  if not P64ReadRecord(MG, H, E, Err) then Exit;
  if not P64RecordLive(H, E) then begin
    P64CleanStale(MG);
    P64RemovalLogs(MG, RemoveLogs);   // ticket 5199
    Err := P64Notes;
    if Err <> '' then Err := Err + '; ';
    Err := Err + 'the patch''s files were already gone (Vox Populi reinstalled?); its record was removed';
    Result := True;
    Exit;
  end;
  // 1. every backup needed for a restore must be there and intact, before anything changes
  HelperSha := '';
  DllLive := P64DllLive(H, E);
  for i := 0 to GetArrayLength(E) - 1 do begin
    if (E[i].Kind = 'vpfix') and (E[i].H1 <> '') and DllLive and (P64Sha(E[i].Path) = E[i].H2) then begin
      // ticket 0638: a Vox Populi file that will be put back
      B := AddBackslash(P64BackupDir(MG)) + E[i].H1;
      if P64Sha(B) <> E[i].H1 then begin
        Err := 'the backup ' + B + ' of Vox Populi''s ' + E[i].Path + ' is missing or damaged; nothing was changed';
        Exit;
      end;
    end;
    if E[i].Kind = 'replaced' then begin
      Cur := P64Sha(E[i].Path);
      if (Cur = E[i].H2) or (Cur = '') then begin
        B := AddBackslash(P64BackupDir(MG)) + E[i].H1;
        if not FileExists(B) then begin
          Err := 'the backup ' + B + ' of ' + E[i].Path + ' is missing; nothing was changed';
          Exit;
        end;
        if P64Sha(B) <> E[i].H1 then begin
          Err := 'the backup ' + B + ' of ' + E[i].Path + ' is damaged (its SHA-256 is not its name); ' +
            'nothing was changed';
          Exit;
        end;
      end;
    end;
    if (E[i].Kind = 'added') and P64SameText(ExtractFileName(E[i].Path), P64HelperName) then HelperSha := E[i].H1;
    // ticket 0733: for an update the options file is not put back; its record (the file before the first install) is
    // carried into the new install, by its bytes when its backup is intact (else the new install starts a new record)
    if (E[i].Kind = 'options') and P64ForUpdate then begin
      P64CarryOpt := False;
      P64CarrySha := E[i].H1;
      P64CarryBytes := '';
      if E[i].H1 = '' then
        P64CarryOpt := True
      else begin
        B := AddBackslash(P64BackupDir(MG)) + E[i].H1;
        if (P64Sha(B) = E[i].H1) and LoadStringFromFile(B, P64CarryBytes) then
          P64CarryOpt := True
        else
          P64Log('update: the backup ' + B + ' of ' + E[i].Path + ' is missing or damaged; the new install records ' +
            'the file as it is now');
      end;
      if P64CarryOpt then
        P64Log('update: ' + E[i].Path + ' before the first install (SHA-256 ' + P64Dash(E[i].H1) + ') carried over');
    end else
    // ticket 0574: the options file's backup, checked the same way (it is put back after `vp64helper off`)
    if (E[i].Kind = 'options') and (E[i].H1 <> '') then begin
      B := AddBackslash(P64BackupDir(MG)) + E[i].H1;
      if P64Sha(B) <> E[i].H1 then begin
        Err := 'the backup ' + B + ' of ' + E[i].Path + ' is missing or damaged; nothing was changed';
        Exit;
      end;
    end;
  end;
  // 2. vp64helper off (config.ini and VP64Options.ini back, mode=off); first (ticket 0984) the player's Terrain64Chunks
  // back, so that a refusal there leaves everything as it was
  if HelperSha = '' then HelperSha := 'none recorded';
  CapTaken := P64GfxSideExists(MG);
  if not P64TerrainCapOff(MG, H.CpDir, HelperSha, Err) then Exit;
  if not P64HelperOff(MG, H.CpDir, HelperSha, Err) then begin
    if CapTaken then P64TerrainCapOn(MG, H.CpDir);   // a refused removal leaves the cap as it was
    Exit;
  end;
  // 3. files back, files removed, backups, record and folders (ticket 0733: mode 3 for an update)
  if P64ForUpdate then Mode := 3 else Mode := 1;
  if not P64Revert(H, E, Mode) then begin
    Err := 'the removal could not put everything back: ' + P64Notes;
    Exit;
  end;
  P64RemovalLogs(MG, RemoveLogs);   // ticket 5199
  Err := P64Notes;
  P64Log('remove: done');
  Result := True;
end;

// A hand install (INSTALL-FIRST-PLAYABLE.md 3: VP's DLL renamed to CvGameCore_Expansion2_x86.dll, the patch's files
// copied beside it, no record).
function P64RemoveHand(const MG, Cp: String; RemoveLogs: Boolean; var Err: String): Boolean;
var
  Kept, Proxy, KeptSha, Rel, Release: String;
  Shas: TArrayOfString;
  F: TFindRec;
  CapTaken: Boolean;
begin
  Result := False;
  Kept := AddBackslash(Cp) + P64KeptName;
  Proxy := AddBackslash(Cp) + P64ProxyName;
  P64Log('remove a hand install in ' + Cp);
  KeptSha := P64Sha(Kept);
  if KeptSha = '' then begin
    Err := 'cannot read ' + Kept + '; nothing was changed';
    Exit;
  end;
  if P64ManifestX86(AddBackslash(Cp) + 'VP64\manifest.json', Shas, Release, Rel) then begin
    if P64InList(KeptSha, Shas) then P64Log('the kept DLL ' + KeptSha + ' is the manifest''s (' + Release + ')')
    else P64Log('the kept DLL ' + KeptSha + ' is not in the manifest''s x86_dlls (a local or other VP DLL)');
  end else
    P64Log('no readable manifest beside the hand install: ' + Rel);
  CapTaken := P64GfxSideExists(MG);   // ticket 0984
  if not P64TerrainCapOff(MG, Cp, '', Err) then Exit;
  if not P64HelperOff(MG, Cp, '', Err) then begin
    if CapTaken then P64TerrainCapOn(MG, Cp);   // a refused removal leaves the cap as it was
    Exit;
  end;
  // VP's DLL back under its own name first (copy, check, rename over the proxy), then the kept copy goes
  if not P64PlaceFile(Kept, Proxy, KeptSha, Err) then begin
    Err := 'VP''s DLL could not be put back: ' + Err;
    Exit;
  end;
  P64DeleteOwn(Kept);
  P64DeleteOwn(AddBackslash(Cp) + P64HelperName);
  P64DeleteOwn(AddBackslash(Cp) + P64IniName);
  P64DeleteOwn(AddBackslash(Cp) + 'shell_composite.dll');
  P64DeleteOwn(AddBackslash(Cp) + 'shell_composite.sha256');
  P64DeleteOwn(AddBackslash(Cp) + 'shell_composite.ini');   // ticket 0490
  P64DeleteOwn(AddBackslash(Cp) + 'VP64-LICENSE.txt');
  P64DeleteOwn(AddBackslash(Cp) + 'VP64-NOTICE.txt');
  if DirExists(AddBackslash(Cp) + 'VP64') then begin
    if FindFirst(AddBackslash(Cp) + 'VP64\*', F) then begin
      try
        repeat
          if (F.Attributes and (FILE_ATTRIBUTE_DIRECTORY or P64AttrReparse)) = 0 then
            P64DeleteOwn(AddBackslash(Cp) + 'VP64\' + F.Name)
          else if (F.Name <> '.') and (F.Name <> '..') then
            P64Note('left as it is: ' + AddBackslash(Cp) + 'VP64\' + F.Name);
        until not FindNext(F);
      finally
        FindClose(F);
      end;
    end;
    if not RemoveDir(AddBackslash(Cp) + 'VP64') then P64Note('folder not empty, left: ' + AddBackslash(Cp) + 'VP64');
  end;
  P64RemovalLogs(MG, RemoveLogs);   // ticket 5199
  Err := P64Notes;
  Result := True;
end;

function P64RemoveAt(const MyGames, CpDir: String; RemoveLogs: Boolean; var Err: String): Boolean;
var
  H: TP64Head;
  E: TP64Entries;
  MG, Cp, E2: String;
begin
  Result := False;
  Err := '';
  P64Notes := '';
  MG := P64Norm(MyGames);
  Cp := P64Norm(CpDir);
  if P64RecordExists(MG) and P64ReadRecord(MG, H, E, E2) and P64SameText(P64Norm(H.CpDir), Cp) then begin
    Result := P64Remove(MG, RemoveLogs, Err);
    Exit;
  end;
  if P64KeptDll(Cp) = '' then begin
    Err := 'the patch is not installed in ' + Cp + ' (no ' + P64KeptName + ' and ' + P64IniName + ' there)';
    Exit;
  end;
  Result := P64RemoveHand(MG, Cp, RemoveLogs, Err);
end;

// ---------------------------------------------------------------------------------------------------------------
// Install

procedure P64ListFiles(const Root, Rel: String; var Files, Dirs: TArrayOfString);
var
  F: TFindRec;
  Sub: String;
  k: Integer;
begin
  if FindFirst(AddBackslash(Root) + Rel + '*', F) then begin
    try
      repeat
        if (F.Name <> '.') and (F.Name <> '..') then begin
          Sub := Rel + F.Name;
          if (F.Attributes and P64AttrReparse) <> 0 then
            RaiseException('the payload holds a link (reparse point): ' + Sub)
          else if (F.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0 then begin
            k := GetArrayLength(Dirs);
            SetArrayLength(Dirs, k + 1);
            Dirs[k] := Sub;
            P64ListFiles(Root, Sub + '\', Files, Dirs);
          end else begin
            k := GetArrayLength(Files);
            SetArrayLength(Files, k + 1);
            Files[k] := Sub;
          end;
        end;
      until not FindNext(F);
    finally
      FindClose(F);
    end;
  end;
end;

// ---------------------------------------------------------------------------------------------------------------
// The option set of configuration i3 (ticket 0574, D195/D197): the payload's VP64\release-options.txt names the keys of
// VP64Options.ini the release sets; the installer writes them before `vp64helper on`, so that `off` gives back the
// file with them and the removal (record kind 'options') puts the player's own file back by SHA-256.

// A section or key name: a letter, then letters, digits or _ (at most 64).
function P64OptName(const S: String): Boolean;
var
  i: Integer;
begin
  Result := (Length(S) >= 1) and (Length(S) <= 64);
  if not Result then Exit;
  for i := 1 to Length(S) do
    if not (((S[i] >= 'A') and (S[i] <= 'Z')) or ((S[i] >= 'a') and (S[i] <= 'z')) or
            ((i > 1) and (((S[i] >= '0') and (S[i] <= '9')) or (S[i] = '_')))) then begin
      Result := False;
      Exit;
    end;
end;

// An integer as the options file takes it: an optional '-' and 1 to 9 digits.
function P64OptInt(const S: String): Boolean;
var
  i, f: Integer;
begin
  f := 1;
  if (Length(S) >= 1) and (S[1] = '-') then f := 2;
  Result := (Length(S) >= f) and (Length(S) - f + 1 <= 9);
  if not Result then Exit;
  for i := f to Length(S) do
    if (S[i] < '0') or (S[i] > '9') then begin
      Result := False;
      Exit;
    end;
end;

// Ticket 0745 (D255 G1): a text option's choice, as written after "Key = ": a double quote, at most 64 characters
// without a double quote or a control character, a double quote ('""' = the empty text). The options page makes it
// (patch64.iss OptToChoices); the release's option set never holds one (whole numbers only).
function P64OptQuoted(const S: String): Boolean;
var
  i: Integer;
begin
  Result := (Length(S) >= 2) and (Length(S) <= 66) and (S[1] = '"') and (S[Length(S)] = '"');
  if not Result then Exit;
  for i := 2 to Length(S) - 1 do
    if (S[i] = '"') or (Ord(S[i]) < 32) or (Ord(S[i]) = 127) then begin
      Result := False;
      Exit;
    end;
end;

// Ticket 0745: a choice's value or default: a whole number or a quoted text.
function P64OptValue(const S: String): Boolean;
begin
  Result := P64OptInt(S) or P64OptQuoted(S);
end;

// Ticket 0745: whether a choice's value differs from its default: as numbers for a whole number, else as text.
function P64OptDiffers(const V, D: String): Boolean;
begin
  if P64OptInt(V) and P64OptInt(D) then
    Result := StrToIntDef(V, 0) <> StrToIntDef(D, 0)
  else
    Result := V <> D;
end;

// The option set: rows "Section<TAB>Key<TAB>Value" ('#' lines and empty lines skipped). False with Err on a bad row,
// [Renderer] ServerRenderer (vp64helper on sets it), a key given twice, or no row at all.
function P64ReadOptionSet(const FileName: String; var Secs, Keys, Vals: TArrayOfString; var Err: String): Boolean;
var
  L: TArrayOfString;
  i, j, n: Integer;
  Line, S, K, V: String;
begin
  Result := False;
  SetArrayLength(Secs, 0);
  SetArrayLength(Keys, 0);
  SetArrayLength(Vals, 0);
  if not LoadStringsFromFile(FileName, L) then begin
    Err := 'cannot read the option set ' + FileName;
    Exit;
  end;
  for i := 0 to GetArrayLength(L) - 1 do begin
    Line := L[i];
    if (Length(Line) > 0) and (Ord(Line[1]) = $FEFF) then Line := Copy(Line, 2, Length(Line));
    if (Trim(Line) = '') or (Trim(Line)[1] = '#') then continue;
    S := Trim(P64Field(Line, 0));
    K := Trim(P64Field(Line, 1));
    V := Trim(P64Field(Line, 2));
    if not P64OptName(S) or not P64OptName(K) or not P64OptInt(V) or (P64Field(Line, 3) <> '') then begin
      Err := 'the option set ' + FileName + ' has a row that is not "Section<TAB>Key<TAB>integer": ' + Line;
      Exit;
    end;
    if P64SameText(S, 'Renderer') and P64SameText(K, 'ServerRenderer') then begin
      Err := 'the option set ' + FileName + ' names [Renderer] ServerRenderer, which `vp64helper on` sets';
      Exit;
    end;
    n := GetArrayLength(Keys);
    for j := 0 to n - 1 do
      if P64SameText(Secs[j], S) and P64SameText(Keys[j], K) then begin
        Err := 'the option set ' + FileName + ' names [' + S + '] ' + K + ' twice';
        Exit;
      end;
    SetArrayLength(Secs, n + 1);
    SetArrayLength(Keys, n + 1);
    SetArrayLength(Vals, n + 1);
    Secs[n] := S;
    Keys[n] := K;
    Vals[n] := V;
  end;
  if GetArrayLength(Keys) = 0 then begin
    Err := 'the option set ' + FileName + ' is empty';
    Exit;
  end;
  Result := True;
end;

// Whether Line is a section header; Name its name.
function P64IniSection(const Line: String; var Name: String): Boolean;
var
  T: String;
begin
  T := Trim(Line);
  Result := (Length(T) >= 2) and (T[1] = '[') and (T[Length(T)] = ']');
  if Result then Name := Trim(Copy(T, 2, Length(T) - 2));
end;

// Whether Line sets Key: 'Key = v' (Commented False) or the patch's commented default '; Key = <whole number>' with
// nothing after the number (Commented True). One-off 9081: before, any comment line that began "Key =" counted, so a
// help line such as ServerPath's "; ServerRenderer = 1)." was taken for a commented default line (installer-notes 16.6;
// P64IniSet takes the first commented line of a section, and in today's default file every key's own line comes
// first, so no wrong line was written; a reordered or older file could have had its help line replaced).
function P64IniKeyLine(const Line, Key: String; var Commented: Boolean): Boolean;
var
  T: String;
  p: Integer;
begin
  Result := False;
  T := Trim(Line);
  Commented := (T <> '') and (T[1] = ';');
  if Commented then T := Trim(Copy(T, 2, Length(T)));
  p := Pos('=', T);
  if p = 0 then Exit;
  Result := P64SameText(Trim(Copy(T, 1, p - 1)), Key);
  if Result and Commented then Result := P64OptInt(Trim(Copy(T, p + 1, Length(T))));
end;

// Key = Val in Section of the lines L: the section's last uncommented line of the key, else its first commented one
// (the form the patch writes its defaults in), else a new line after the last non-empty line of the section's first
// block; a missing section is appended with the line.
procedure P64IniSet(var L: TArrayOfString; const Section, Key, Val: String);
var
  i, n, SecLine, LastIn, Unc, Com, At: Integer;
  Cur: String;
  InSec, InFirst, C: Boolean;
begin
  n := GetArrayLength(L);
  SecLine := -1;
  LastIn := -1;
  Unc := -1;
  Com := -1;
  InSec := False;
  InFirst := False;
  for i := 0 to n - 1 do begin
    if P64IniSection(L[i], Cur) then begin
      InSec := P64SameText(Cur, Section);
      InFirst := InSec and (SecLine < 0);
      if InFirst then begin
        SecLine := i;
        LastIn := i;
      end;
    end else if InSec then begin
      if InFirst and (Trim(L[i]) <> '') then LastIn := i;
      if P64IniKeyLine(L[i], Key, C) then begin
        if not C then Unc := i
        else if Com < 0 then Com := i;
      end;
    end;
  end;
  if Unc >= 0 then At := Unc else At := Com;
  if At >= 0 then begin
    L[At] := Key + ' = ' + Val;
    Exit;
  end;
  if SecLine >= 0 then begin
    SetArrayLength(L, n + 1);
    for i := n downto LastIn + 2 do L[i] := L[i - 1];
    L[LastIn + 1] := Key + ' = ' + Val;
    Exit;
  end;
  if (n > 0) and (Trim(L[n - 1]) <> '') then begin
    SetArrayLength(L, n + 1);
    L[n] := '';
    n := n + 1;
  end;
  SetArrayLength(L, n + 2);
  L[n] := '[' + Section + ']';
  L[n + 1] := Key + ' = ' + Val;
end;

// Writes the option set into the options file FileName (created with a short header when missing), through a
// temporary file. Lines end as the file's did (CRLF when it had any, else LF; a new file CRLF). A file that is not
// plain text the patch wrote (a UTF-16 byte order mark, a NUL byte) is refused and left as it is.
// The lines of the options file FileName (without line ends) and its line end (CRLF when it had any, else LF); a
// missing file gives no lines and CRLF. A file that is not plain text the patch wrote (a UTF-16 byte order mark, a NUL
// byte) is refused (False, Err).
function P64ReadOptLines(const FileName: String; var L: TArrayOfString; var Eol: AnsiString; var Err: String): Boolean;
var
  Raw: AnsiString;
  i, n, Start: Integer;
begin
  Result := False;
  SetArrayLength(L, 0);
  Eol := #13#10;
  if FileExists(FileName) then begin
    if not LoadStringFromFile(FileName, Raw) then begin
      Err := 'cannot read ' + FileName;
      Exit;
    end;
    if (Length(Raw) >= 2) and (((Raw[1] = #$FF) and (Raw[2] = #$FE)) or ((Raw[1] = #$FE) and (Raw[2] = #$FF))) or
       (Pos(#0, Raw) > 0) then begin
      Err := FileName + ' is not a plain text file (UTF-16 or binary); the release''s options were not written. ' +
        'Delete it (the patch writes a fresh one) and run the installer again';
      Exit;
    end;
    if (Pos(#10, Raw) > 0) and (Pos(#13#10, Raw) = 0) then Eol := #10;
    n := 0;
    Start := 1;
    for i := 1 to Length(Raw) + 1 do
      if (i > Length(Raw)) or (Raw[i] = #10) then begin
        if (i <= Length(Raw)) or (Start <= Length(Raw)) then begin
          SetArrayLength(L, n + 1);
          L[n] := Copy(Raw, Start, i - Start);
          if (Length(L[n]) > 0) and (L[n][Length(L[n])] = #13) then L[n] := Copy(L[n], 1, Length(L[n]) - 1);
          n := n + 1;
        end;
        Start := i + 1;
      end;
  end;
  Result := True;
end;

// One-off 9081: whether the lines L set Key in Section on an uncommented line (a section of that name, any of its
// blocks; the file's own case of the names does not matter).
function P64OptUncommented(const L: TArrayOfString; const Section, Key: String): Boolean;
var
  i: Integer;
  Cur: String;
  InSec, C: Boolean;
begin
  Result := False;
  InSec := False;
  for i := 0 to GetArrayLength(L) - 1 do begin
    if P64IniSection(L[i], Cur) then
      InSec := P64SameText(Cur, Section)
    else if InSec and P64IniKeyLine(L[i], Key, C) and not C then begin
      Result := True;
      Exit;
    end;
  end;
end;

// Ticket 0733: the value the lines L give Key in Section, as the proxy reads it: the last uncommented line of the key
// in any block of that section, with an inline ' ;' or ' #' comment cut. True only when that value is a whole number
// (P64OptInt); Val is then the number's text.
function P64OptPlayerValue(const L: TArrayOfString; const Section, Key: String; var Val: String): Boolean;
var
  i, p: Integer;
  Cur, T: String;
  InSec, C, Seen: Boolean;
begin
  Seen := False;
  InSec := False;
  Val := '';
  for i := 0 to GetArrayLength(L) - 1 do begin
    if P64IniSection(L[i], Cur) then
      InSec := P64SameText(Cur, Section)
    else if InSec and P64IniKeyLine(L[i], Key, C) and not C then begin
      T := Trim(L[i]);
      T := Trim(Copy(T, Pos('=', T) + 1, Length(T)));
      p := Pos(' ;', T);
      if p = 0 then p := Pos(' #', T);
      if p > 0 then T := Trim(Copy(T, 1, p - 1));
      Val := T;
      Seen := True;
    end;
  end;
  Result := Seen and P64OptInt(Val);
end;

// Ticket 0733: on an update the player's file wins over the release's option set. Every row of the set (Secs, Keys,
// Vals) whose key the options file FileName already sets to a whole number on an uncommented line is dropped, so that
// the player's line stays as it is; the other rows are written as before. Only [Renderer] ServerRenderer is set
// whatever the file says, and not here: by `vp64helper on`. A choice of the options page or of /P64OPT for a dropped
// key is still written (P64MergeChoices runs after this). False with Err on an options file that is not plain text.
function P64KeepPlayerValues(const FileName: String; var Secs, Keys, Vals: TArrayOfString; var Err: String): Boolean;
var
  L: TArrayOfString;
  Eol: AnsiString;
  i, n: Integer;
  V: String;
begin
  Result := False;
  if not P64ReadOptLines(FileName, L, Eol, Err) then Exit;
  n := 0;
  for i := 0 to GetArrayLength(Keys) - 1 do begin
    if P64OptPlayerValue(L, Secs[i], Keys[i], V) then begin
      if StrToIntDef(V, 0) = StrToIntDef(Vals[i], 0) then
        P64Log('options: [' + Secs[i] + '] ' + Keys[i] + ' = ' + V + ' already in ' + FileName + ' (update)')
      else
        P64Log('options: [' + Secs[i] + '] ' + Keys[i] + ': the player''s ' + V + ' kept over the release''s ' +
          Vals[i] + ' (update)');
      continue;
    end;
    Secs[n] := Secs[i];   // kept rows move up in place (n <= i)
    Keys[n] := Keys[i];
    Vals[n] := Vals[i];
    n := n + 1;
  end;
  SetArrayLength(Secs, n);
  SetArrayLength(Keys, n);
  SetArrayLength(Vals, n);
  Result := True;
end;

// One-off 9081: the rows to write, from the release's option set (Secs, Keys, Vals; empty for thin and i2) and the
// player's choices (P64OptSecs, P64OptKeys, P64OptVals, P64OptDefs): a choice overrides the set's row of the same key;
// any other choice is added when it differs from the table's default or when the options file FileName already sets
// it uncommented. False with Err on a malformed choice, [Renderer] ServerRenderer (`vp64helper on` sets it), a key
// chosen twice, or an options file that is not plain text.
function P64MergeChoices(const FileName: String; var Secs, Keys, Vals: TArrayOfString; var Err: String): Boolean;
var
  L: TArrayOfString;
  Eol: AnsiString;
  i, j, n, Found: Integer;
begin
  Result := False;
  n := GetArrayLength(P64OptKeys);
  if (GetArrayLength(P64OptSecs) <> n) or (GetArrayLength(P64OptVals) <> n) or (GetArrayLength(P64OptDefs) <> n) then
  begin
    Err := 'the options page''s choices are incomplete (internal)';
    Exit;
  end;
  for i := 0 to n - 1 do begin
    if not P64OptName(P64OptSecs[i]) or not P64OptName(P64OptKeys[i]) or not P64OptValue(P64OptVals[i]) or
       not P64OptValue(P64OptDefs[i]) or (P64OptInt(P64OptVals[i]) <> P64OptInt(P64OptDefs[i])) then begin
      Err := 'a choice is not "[Section] Key = integer" or "[Section] Key = "text"": [' + P64OptSecs[i] + '] ' +
        P64OptKeys[i] + ' = ' + P64OptVals[i] + ' (default ' + P64OptDefs[i] + ')';
      Exit;
    end;
    if P64SameText(P64OptSecs[i], 'Renderer') and P64SameText(P64OptKeys[i], 'ServerRenderer') then begin
      Err := 'a choice names [Renderer] ServerRenderer, which `vp64helper on` sets';
      Exit;
    end;
    for j := 0 to i - 1 do
      if P64SameText(P64OptKeys[j], P64OptKeys[i]) then begin
        Err := 'the choices name ' + P64OptKeys[i] + ' twice';
        Exit;
      end;
  end;
  if n = 0 then begin
    Result := True;
    Exit;
  end;
  if not P64ReadOptLines(FileName, L, Eol, Err) then Exit;
  for i := 0 to n - 1 do begin
    Found := -1;
    for j := 0 to GetArrayLength(Keys) - 1 do
      if P64SameText(Secs[j], P64OptSecs[i]) and P64SameText(Keys[j], P64OptKeys[i]) then Found := j;
    if Found >= 0 then begin
      if Vals[Found] <> P64OptVals[i] then
        P64Log('options: [' + Secs[Found] + '] ' + Keys[Found] + ': the player''s ' + P64OptVals[i] +
          ' instead of the release''s ' + Vals[Found]);
      Vals[Found] := P64OptVals[i];
    end else if P64OptDiffers(P64OptVals[i], P64OptDefs[i]) or
                P64OptUncommented(L, P64OptSecs[i], P64OptKeys[i]) then begin
      j := GetArrayLength(Keys);
      SetArrayLength(Secs, j + 1);
      SetArrayLength(Keys, j + 1);
      SetArrayLength(Vals, j + 1);
      Secs[j] := P64OptSecs[i];
      Keys[j] := P64OptKeys[i];
      Vals[j] := P64OptVals[i];
      P64Log('options: [' + Secs[j] + '] ' + Keys[j] + ' = ' + Vals[j] + ': the player''s choice (default ' +
        P64OptDefs[i] + ')');
    end;
  end;
  Result := True;
end;

function P64WriteOptions(const FileName, Release: String; const Secs, Keys, Vals: TArrayOfString;
  var Err: String): Boolean;
var
  Outp, Eol: AnsiString;
  L: TArrayOfString;
  i, Code: Integer;
  Tmp: String;
begin
  Result := False;
  if not P64ReadOptLines(FileName, L, Eol, Err) then Exit;
  if not FileExists(FileName) then begin
    SetArrayLength(L, 3);
    L[0] := '; VP64Options.ini - options of the Vox Populi 64-bit patch, written by its installer (' + Release + ').';
    L[1] := '; Every option is described in OPTIONS.md, shipped with the patch. Delete this file to get the full';
    L[2] := '; file with every option at the next start (this also drops the settings the installer made).';
  end;
  for i := 0 to GetArrayLength(Keys) - 1 do
    P64IniSet(L, Secs[i], Keys[i], Vals[i]);
  Outp := '';
  for i := 0 to GetArrayLength(L) - 1 do
    Outp := Outp + L[i] + Eol;
  Tmp := FileName + P64TmpSuffix;
  P64DeleteOwn(Tmp);
  if not SaveStringToFile(Tmp, Outp, False) then begin
    Err := 'cannot write ' + Tmp;
    Exit;
  end;
  if not P64MoveFileRetry(Tmp, FileName, P64MoveReplace or P64MoveWriteThrough, Code) then begin
    Err := 'cannot rename ' + Tmp + ' to ' + FileName + ': ' + SysErrorMessage(Code);
    P64DeleteOwn(Tmp);
    Exit;
  end;
  for i := 0 to GetArrayLength(Keys) - 1 do
    P64Log('options: [' + Secs[i] + '] ' + Keys[i] + ' = ' + Vals[i] + ' in ' + FileName);
  Result := True;
end;

// ---------------------------------------------------------------------------------------------------------------
// Ticket 0638 (D225): Vox Populi's own Lua fixes. P64VpFixDir holds vpfix.tsv (lines "release<TAB>R", "dll<TAB>sha",
// "file<TAB><mod folder>\<path><TAB>sha VP's<TAB>sha fixed<TAB>modpack UI copy or -<TAB>pull requests", or "own" for a
// change of the patch's own making, ticket 0917, placed and put back the same way) and the fixed
// files at <mod folder>\<path>. A file is replaced only where it is exactly VP's (its installed SHA-256); in the modpack
// form a file the Modpack Maker also copied into <pack>\UI\ is replaced in both places or in neither. Any other hash is
// left and named. The VP DLL must be one the table names, else nothing is touched (MC #9044 (b)-(d)). Ticket 5158 (MC
// #28561, a narrow exception to #9044 (2)): the one row UI_bc1\GameSetup\PopulateUniques.lua goes to the game folder's
// Assets\DLC (P64VpFixGameDir), on the same rules; any other UI_bc1 row is left and named. Ticket 5295 (MC #34915, the
// same exception widened by one file): the row VPUI\FrontEnd\LoadMenu.lua, sha VP's "-" (Vox Populi 5.5 has no such
// file), is ADDED to the game folder's Assets\DLC\VPUI\FrontEnd only where no file is there yet; one with the fixed
// hash counts as already fixed, any other file there is left and named; the removal deletes it only on the fixed hash.
// Any other VPUI row, or a "-" on any other row, is not understood or left. Ticket 5476 (D411): the game-folder
// exception widened by one more file, UI_bc1\Options\OptionsMenu.lua (the same rules as PopulateUniques.lua), and a new
// kind of row, a file of the player's My Games folder: "VPUI Text\VPUI_tips_en_us.xml" goes to <My Games>\Text (where
// Vox Populi's installer puts its VPUI Text files in both forms), replaced only on Vox Populi's hash, backed up, put
// back by hash on removal; any other "VPUI Text" row is left and named.

procedure P64VpFixLine(const S: String);
var
  k: Integer;
begin
  k := GetArrayLength(P64VpFixLines);
  SetArrayLength(P64VpFixLines, k + 1);
  P64VpFixLines[k] := '# ' + S;
  P64Log('vpfix: ' + S);
end;

procedure P64PlaceVpFixes(const Cp, Form, VpSha: String);
var
  L, Dlls: TArrayOfString;
  i, k, Total, Placed, Already, Absent, Left, Added: Integer;
  Line, Rel, Orig, Fixed, Ui, Prs, AllPrs, ModsRoot, P, U, Src, Sp, Su, E2, LeftNames: String;
  HasU, HasOwn: Boolean;
begin
  HasOwn := False;
  SetArrayLength(P64VpFixLines, 0);
  P64VpFixSummary := '';
  if P64VpFixDir = '' then begin
    if P64VpFixOffNote <> '' then begin
      P64VpFixSummary := P64VpFixOffNote;
      P64VpFixLine('Vox Populi''s own Lua fixes: ' + P64VpFixOffNote);
    end;
    Exit;
  end;
  if not LoadStringsFromFile(AddBackslash(P64VpFixDir) + P64VpFixTable, L) then
    RaiseException('cannot read ' + AddBackslash(P64VpFixDir) + P64VpFixTable);
  SetArrayLength(Dlls, 0);
  for i := 0 to GetArrayLength(L) - 1 do
    if P64Field(L[i], 0) = 'dll' then begin
      k := GetArrayLength(Dlls);
      SetArrayLength(Dlls, k + 1);
      Dlls[k] := Lowercase(P64Field(L[i], 1));
    end;
  if not P64InList(Lowercase(VpSha), Dlls) then begin
    P64VpFixSummary := 'not applied: this Vox Populi DLL (SHA-256 ' + VpSha + ') is not one the fixes are for; no ' +
      'Vox Populi file was touched';
    P64VpFixLine('Vox Populi''s own Lua fixes: ' + P64VpFixSummary);
    Exit;
  end;
  ModsRoot := ExtractFileDir(Cp);    // <My Games>\MODS, or <pack>\Mods in the modpack form
  Total := 0; Placed := 0; Already := 0; Absent := 0; Left := 0; Added := 0;
  AllPrs := '';
  LeftNames := '';
  for i := 0 to GetArrayLength(L) - 1 do begin
    Line := L[i];
    if P64Field(Line, 0) <> 'file' then continue;
    Total := Total + 1;
    Rel := P64Field(Line, 1);
    Orig := Lowercase(P64Field(Line, 2));
    Fixed := Lowercase(P64Field(Line, 3));
    Ui := P64Field(Line, 4);
    Prs := P64Field(Line, 5);
    if (Pos('..', Rel) > 0) or (Pos(':', Rel) > 0) or P64StartsText(Rel, '\') or
       not (P64IsHex64(Orig) or ((Orig = '-') and P64SameText(Rel, 'VPUI\FrontEnd\LoadMenu.lua'))) or
       not P64IsHex64(Fixed) then
      RaiseException(P64VpFixTable + ': a line not understood: ' + Line);
    Prs := Prs + ',';
    while Pos(',', Prs) > 0 do begin
      E2 := Copy(Prs, 1, Pos(',', Prs) - 1);
      Delete(Prs, 1, Pos(',', Prs));
      if E2 = 'own' then
        HasOwn := True    // ticket 0917: a change of the patch's own making, not one of Vox Populi's pull requests
      else if (E2 <> '') and (Pos(',' + E2 + ',', ',' + AllPrs + ',') = 0) then begin
        if AllPrs <> '' then AllPrs := AllPrs + ',';
        AllPrs := AllPrs + E2;
      end;
    end;
    Src := AddBackslash(P64VpFixDir) + Rel;
    if P64Sha(Src) <> Fixed then RaiseException('the fixed file ' + Src + ' is not the one the table names');
    if P64StartsText(Rel, 'VPUI\') then begin
      // ticket 5295 (MC #34915): Vox Populi's interface folder in the game install (VP's installer puts it into
      // Assets\DLC in both forms; the front end loads its FrontEnd folder before any mod is active). Exactly ONE file
      // may be ADDED there, upstream #13809's VPUI\FrontEnd\LoadMenu.lua, and only where none is; nothing is replaced.
      if not P64SameText(Rel, 'VPUI\FrontEnd\LoadMenu.lua') or (Orig <> '-') then begin
        Left := Left + 1;
        if LeftNames <> '' then LeftNames := LeftNames + '; ';
        LeftNames := LeftNames + Rel;
        P64VpFixLine('vpfix left (a file of the game folder that the installer does not change): ' + Rel);
        continue;
      end;
      if P64VpFixGameDir = '' then begin
        Absent := Absent + 1;
        P64Log('vpfix: not placed (the game folder is not known): ' + Rel);
        continue;
      end;
      P := AddBackslash(P64VpFixGameDir) + 'Assets\DLC\' + Rel;
      if not DirExists(ExtractFileDir(P)) then begin
        Absent := Absent + 1;
        P64Log('vpfix: not installed (no folder ' + ExtractFileDir(P) + ': Vox Populi''s interface files are not ' +
          'there): ' + P);
        continue;
      end;
      if not FileExists(P) then begin
        if not P64PlaceFile(Src, P, Fixed, E2) then RaiseException('Vox Populi''s fix ' + Rel + ': ' + E2);
        P64Step('vpfix', P, '', Fixed);
        Placed := Placed + 1;
        Added := Added + 1;
      end else begin
        Sp := P64Sha(P);
        if Sp = Fixed then begin
          Already := Already + 1;
          P64Log('vpfix: already the fixed file: ' + P);
        end else begin
          Left := Left + 1;
          if LeftNames <> '' then LeftNames := LeftNames + '; ';
          LeftNames := LeftNames + Rel;
          P64VpFixLine('vpfix left (a file the installer did not put there: another mod''s or a newer Vox ' +
            'Populi''s): ' + Rel + ' SHA-256 ' + Sp);
        end;
      end;
      continue;
    end;
    if P64StartsText(Rel, 'UI_bc1\') then begin
      // ticket 5158: EUI's own folder in the game install (Vox Populi's installer puts it into Assets\DLC in both forms;
      // the front end runs it before any mod is active); never a modpack UI copy. The MC's narrow exception to #9044 (2)
      // (#28561): exactly these game-folder files may be replaced, only on Vox Populi's hash; any other row is left.
      // Ticket 5476 (D411): OptionsMenu.lua, EUI's options (Highlight Building Bonuses on by default).
      if not P64SameText(Rel, 'UI_bc1\GameSetup\PopulateUniques.lua') and
         not P64SameText(Rel, 'UI_bc1\Options\OptionsMenu.lua') then begin
        Left := Left + 1;
        if LeftNames <> '' then LeftNames := LeftNames + '; ';
        LeftNames := LeftNames + Rel;
        P64VpFixLine('vpfix left (a file of the game folder that the installer does not change): ' + Rel);
        continue;
      end;
      if P64VpFixGameDir = '' then begin
        Absent := Absent + 1;
        P64Log('vpfix: not placed (the game folder is not known): ' + Rel);
        continue;
      end;
      P := AddBackslash(P64VpFixGameDir) + 'Assets\DLC\' + Rel;
      HasU := False;
    end else if P64StartsText(Rel, 'VPUI Text\') then begin
      // ticket 5476 (D411): a text file of Vox Populi's interface in the player's My Games\Text (VP's installer puts
      // its VPUI Text files there in both forms). Exactly ONE such file, VPUI_tips_en_us.xml, on Vox Populi's hash.
      if not P64SameText(Rel, 'VPUI Text\VPUI_tips_en_us.xml') then begin
        Left := Left + 1;
        if LeftNames <> '' then LeftNames := LeftNames + '; ';
        LeftNames := LeftNames + Rel;
        P64VpFixLine('vpfix left (a file of the My Games folder that the installer does not change): ' + Rel);
        continue;
      end;
      P := AddBackslash(P64Head.MyGames) + 'Text\' + Copy(Rel, Length('VPUI Text\') + 1, Length(Rel));
      HasU := False;
    end else begin
      P := AddBackslash(ModsRoot) + Rel;
      HasU := (Form = 'modpack') and (Ui <> '-') and (Ui <> '');
    end;
    if HasU then U := AddBackslash(ExtractFileDir(ModsRoot)) + 'UI\' + Ui else U := '';
    if not FileExists(P) then begin
      Absent := Absent + 1;
      P64Log('vpfix: not installed (an optional part of Vox Populi, or another form): ' + P);
      continue;
    end;
    Sp := P64Sha(P);
    if HasU then Su := P64Sha(U) else Su := '';
    if (Sp = Orig) and (not HasU or (Su = Orig)) then begin
      P64Backup(P);
      if not P64PlaceFile(Src, P, Fixed, E2) then RaiseException('Vox Populi''s fix ' + Rel + ': ' + E2);
      P64Step('vpfix', P, Orig, Fixed);
      if HasU then begin
        if not P64PlaceFile(Src, U, Fixed, E2) then RaiseException('Vox Populi''s fix ' + U + ': ' + E2);
        P64Step('vpfix', U, Orig, Fixed);
      end;
      Placed := Placed + 1;
    end else if (Sp = Fixed) and (not HasU or (Su = Fixed)) then begin
      Already := Already + 1;
      P64Log('vpfix: already the fixed file: ' + P);
    end else begin
      Left := Left + 1;
      if LeftNames <> '' then LeftNames := LeftNames + '; ';
      LeftNames := LeftNames + Rel;
      if (Sp <> Orig) and (Sp <> Fixed) then
        P64VpFixLine('vpfix left (not Vox Populi''s own file: changed by another mod or by hand): ' + Rel +
          ' SHA-256 ' + Sp)
      else if Su = '' then
        P64VpFixLine('vpfix left (the modpack''s copy UI\' + Ui + ' is missing; both or neither): ' + Rel)
      else
        P64VpFixLine('vpfix left (the modpack''s copy UI\' + Ui + ' is another file, SHA-256 ' + Su +
          '; both or neither): ' + Rel);
    end;
  end;
  if HasOwn then
    P64VpFixSummary := IntToStr(Placed) + ' of ' + IntToStr(Total) + ' files replaced by the changed versions'
  else
    P64VpFixSummary := IntToStr(Placed) + ' of ' + IntToStr(Total) + ' files replaced by Vox Populi''s fixed versions';
  if Added > 0 then   // ticket 5295: placed files that Vox Populi did not have
    P64VpFixSummary := P64VpFixSummary + ' (' + IntToStr(Added) + ' of them added: Vox Populi has no such file)';
  if Already > 0 then P64VpFixSummary := P64VpFixSummary + ', ' + IntToStr(Already) + ' already fixed';
  if Absent > 0 then P64VpFixSummary := P64VpFixSummary + ', ' + IntToStr(Absent) + ' not installed (not used by ' +
    'this Vox Populi)';
  if Left > 0 then P64VpFixSummary := P64VpFixSummary + ', ' + IntToStr(Left) + ' left as they are (changed by ' +
    'another mod or by hand: ' + LeftNames + ')';
  if not HasOwn then
    P64VpFixLine('Vox Populi''s own Lua fixes (pull requests ' + AllPrs + '): ' + P64VpFixSummary)
  else if AllPrs = '' then
    P64VpFixLine('the patch''s own Lua changes to Vox Populi: ' + P64VpFixSummary)
  else
    P64VpFixLine('Vox Populi''s own Lua fixes (pull requests ' + AllPrs + ') and the patch''s own Lua changes: ' +
      P64VpFixSummary);
end;

// Appends the lines about Vox Populi's fixes to vpproxy.ini (comment lines; the proxy and the helper skip them, and
// every error report copies vpproxy.ini whole, so a report says which VP files the patch replaced).
procedure P64AppendVpFixLines(const Ini: String);
var
  i: Integer;
  S: String;
begin
  S := '';
  for i := 0 to GetArrayLength(P64VpFixLines) - 1 do
    S := S + P64VpFixLines[i] + #13#10;
  if S = '' then Exit;
  if not SaveStringToFile(Ini, S, True) then RaiseException('cannot write the fixes'' lines into ' + Ini);
end;

function P64InstallCore(const MG, Cp, Pay, Variant, Config, Release: String; KeepModeOff: Boolean;
  var Err: String): Boolean;
var
  Shas, Files, Dirs, Saved, OSecs, OKeys, OVals: TArrayOfString;
  ManRelease, VpDll, VpSha, Kept, ProxySha, Src, Dest, Sha, BackSha, E2, OptFile, OptBefore: String;
  i, Code: Integer;
  RunOn, WriteOpts: Boolean;
begin
  Result := False;
  // checks; nothing has changed yet
  if not DirExists(MG) then begin Err := 'the My Games folder ' + MG + ' does not exist'; Exit; end;
  if not DirExists(Cp) then begin Err := 'the folder ' + Cp + ' does not exist'; Exit; end;
  if not DirExists(Pay) then begin Err := 'the payload folder ' + Pay + ' does not exist'; Exit; end;
  if (Variant <> 'std') and (Variant <> 'm43') then begin Err := 'unknown variant "' + Variant + '"'; Exit; end;
  if (Config <> 'thin') and not P64UsesHelper(Config) then begin
    Err := 'unknown configuration "' + Config + '"';
    Exit;
  end;
  if Release = '' then begin Err := 'no release named'; Exit; end;
  if (Pos(#9, Cp) > 0) or (Pos(#9, MG) > 0) then begin Err := 'a folder name holds a TAB'; Exit; end;
  VpDll := AddBackslash(Cp) + P64ProxyName;
  Kept := AddBackslash(Cp) + P64KeptName;
  if not FileExists(VpDll) then begin Err := 'no ' + P64ProxyName + ' in ' + Cp; Exit; end;
  if P64KeptDll(Cp) <> '' then begin
    Err := 'the patch is already installed in ' + Cp + ' (' + P64KeptName + ' and ' + P64IniName + ')';
    Exit;
  end;
  if P64RecordExists(MG) then begin
    Err := 'an install record is already in ' + P64InstallDir(MG);
    Exit;
  end;
  for i := 0 to 3 do begin
    if i = 0 then Src := P64ProxyName else if i = 1 then Src := P64HelperName
    else if i = 2 then Src := P64IniName else Src := 'VP64\manifest.json';
    if not FileExists(AddBackslash(Pay) + Src) then begin Err := 'the payload has no ' + Src; Exit; end;
  end;
  if FileExists(AddBackslash(Pay) + P64KeptName) then begin
    Err := 'the payload holds ' + P64KeptName + ' (VP''s DLL is never shipped)';
    Exit;
  end;
  // ticket 0490: and the compositor's configuration, shell_composite.ini
  if P64UsesHelper(Config) and not (FileExists(AddBackslash(Pay) + 'shell_composite.dll') and
    FileExists(AddBackslash(Pay) + 'shell_composite.sha256') and
    FileExists(AddBackslash(Pay) + 'shell_composite.ini')) then begin
    Err := 'the ' + Config + ' configuration needs shell_composite.dll, shell_composite.sha256 and ' +
      'shell_composite.ini in the payload';
    Exit;
  end;
  // ticket 0574: i3 carries its option set; read and checked before anything changes
  OptFile := AddBackslash(MG) + P64OptionsFileName;
  if Config = 'i3' then begin
    if not FileExists(AddBackslash(Pay) + P64OptionsSetName) then begin
      Err := 'the i3 configuration needs its option set ' + P64OptionsSetName + ' in the payload';
      Exit;
    end;
    if not P64ReadOptionSet(AddBackslash(Pay) + P64OptionsSetName, OSecs, OKeys, OVals, Err) then Exit;
  end else if FileExists(AddBackslash(Pay) + P64OptionsSetName) then begin
    Err := 'the payload holds an option set (' + P64OptionsSetName + ') but its configuration is ' + Config;
    Exit;
  end else begin
    SetArrayLength(OSecs, 0);
    SetArrayLength(OKeys, 0);
    SetArrayLength(OVals, 0);
  end;
  // ticket 0733: on an update the player's own values over the set
  if P64ForUpdate and (GetArrayLength(OKeys) > 0) then
    if not P64KeepPlayerValues(OptFile, OSecs, OKeys, OVals, Err) then Exit;
  // one-off 9081: the player's choices of the options page over the set (nothing changes when there are none)
  if not P64MergeChoices(OptFile, OSecs, OKeys, OVals, Err) then Exit;
  WriteOpts := GetArrayLength(OKeys) > 0;
  if P64UsesHelper(Config) and not FileExists(AddBackslash(MG) + 'config.ini') then begin
    Err := 'no config.ini in ' + MG + ': start the game once with Vox Populi, then run this installer again';
    Exit;
  end;
  // ticket 5564 (fork #88): config.ini as `vp64helper on` needs it, checked before any change (not when `on` is not
  // run: a thin install, or the player's mode=off kept on an update)
  if P64UsesHelper(Config) and not KeepModeOff then begin
    Err := P64ConfigIniProblem(MG);
    if Err <> '' then Exit;
  end;
  if not P64ManifestX86(AddBackslash(Pay) + 'VP64\manifest.json', Shas, ManRelease, Err) then Exit;
  VpSha := P64Sha(VpDll);
  if VpSha = '' then begin Err := 'cannot read ' + VpDll; Exit; end;
  if not P64InList(VpSha, Shas) then begin
    Err := 'the Vox Populi DLL ' + VpDll + ' (SHA-256 ' + VpSha + ') is not one the pack was made for (' +
      ManRelease + ')';
    Exit;
  end;
  ProxySha := P64Sha(AddBackslash(Pay) + P64ProxyName);
  SetArrayLength(Files, 0);
  SetArrayLength(Dirs, 0);

  P64Head.MyGames := MG;
  P64Head.CpDir := Cp;
  P64Head.Release := Release;
  P64Head.Variant := Variant;
  P64Head.Config := Config;
  if P64StartsText(Cp, AddBackslash(MG) + 'MODS\') then P64Head.Form := 'mods' else P64Head.Form := 'modpack';
  P64Head.Complete := False;
  SetArrayLength(P64Steps, 0);
  P64StepCount := 0;
  P64Log('install ' + Release + ' (' + Variant + ', ' + Config + ', ' + P64Head.Form + ' form) into ' + Cp +
    '; VP DLL ' + VpSha + ' is in the manifest of ' + ManRelease);
  try
    P64ListFiles(Pay, '', Files, Dirs);
    // 1. the install folder, the journal, the backups of every file replaced
    P64MakeDir(AddBackslash(MG) + 'VP64');
    P64MakeDir(P64InstallDir(MG));
    P64MakeDir(P64BackupDir(MG));
    if not P64WriteRecord(P64PartialFile(MG), P64Head, P64Steps, False, E2) then RaiseException(E2);
    BackSha := P64Backup(VpDll);
    for i := 0 to GetArrayLength(Files) - 1 do
      if not P64SameText(Files[i], P64ProxyName) and FileExists(AddBackslash(Cp) + Files[i]) then
        P64Backup(AddBackslash(Cp) + Files[i]);
    if FileExists(Kept) then P64Backup(Kept);
    // 2. VP's DLL kept as CvGameCore_Expansion2_x86.dll, checked against the manifest; then the proxy in its place
    if FileExists(Kept) then Sha := P64Sha(Kept) else Sha := '';
    if not P64PlaceFile(VpDll, Kept, VpSha, E2) then RaiseException('keeping VP''s DLL: ' + E2);
    if Sha <> '' then P64Step('replaced', Kept, Sha, VpSha) else P64Step('added', Kept, VpSha, '');
    if not P64InList(P64Sha(Kept), Shas) then RaiseException('the kept copy ' + Kept + ' is not in the manifest');
    if not P64PlaceFile(AddBackslash(Pay) + P64ProxyName, VpDll, ProxySha, E2) then RaiseException('the proxy: ' + E2);
    P64Step('replaced', VpDll, BackSha, ProxySha);
    // 2b. ticket 0638 (D225): Vox Populi's own Lua fixes, after the proxy's line (their removal depends on it)
    P64PlaceVpFixes(Cp, P64Head.Form, VpSha);
    // 3. the rest of the payload
    for i := 0 to GetArrayLength(Dirs) - 1 do
      P64MakeDir(AddBackslash(Cp) + Dirs[i]);
    for i := 0 to GetArrayLength(Files) - 1 do
      if not P64SameText(Files[i], P64ProxyName) then begin
        Src := AddBackslash(Pay) + Files[i];
        Dest := AddBackslash(Cp) + Files[i];
        if FileExists(Dest) then BackSha := P64Sha(Dest) else BackSha := '';
        if P64SameText(Files[i], P64IniName) and KeepModeOff then begin
          if not P64PlaceIniModeOff(Src, Dest, E2) then RaiseException(E2);
        end else begin
          Sha := P64Sha(Src);
          if Sha = '' then RaiseException('cannot read ' + Src);
          if not P64PlaceFile(Src, Dest, Sha, E2) then RaiseException(E2);
        end;
        if P64SameText(Files[i], P64IniName) then P64AppendVpFixLines(Dest);   // ticket 0638
        Sha := P64Sha(Dest);
        if BackSha <> '' then P64Step('replaced', Dest, BackSha, Sha)
        else if P64SameText(Files[i], P64IniName) then P64Step('ini', Dest, Sha, P64IniNormHash(Dest))
        else P64Step('added', Dest, Sha, '');
      end;
    // 4. i2, i3: the files the helper changes, saved for a rollback
    RunOn := P64UsesHelper(Config) and not KeepModeOff;
    if P64UsesHelper(Config) then begin
      SetArrayLength(Saved, 4);
      Saved[0] := AddBackslash(MG) + 'config.ini';
      Saved[1] := OptFile;
      Saved[2] := AddBackslash(MG) + 'vp64-config-side.ini';
      Saved[3] := AddBackslash(MG) + 'vp64-options-side.ini';
      for i := 0 to 3 do
        if FileExists(Saved[i]) then P64Step('saved', Saved[i], P64Backup(Saved[i]), '')
        else P64Step('saved', Saved[i], '', '');
    end else if WriteOpts or P64CarryOpt then begin
      // one-off 9081: thin with the player's choices: the options file saved for a rollback as above (ticket 0733: and
      // when an update carries the earlier record of the file)
      if FileExists(OptFile) then P64Step('saved', OptFile, P64Backup(OptFile), '')
      else P64Step('saved', OptFile, '', '');
    end;
    // 4b. i3 (ticket 0574): the release's option set into VP64Options.ini, before `vp64helper on` (also when the
    // player's mode=off is kept: the keys then wait for the next `on`); the file as it was is the 'saved' backup above.
    // One-off 9081: with the player's choices merged in (P64MergeChoices), and in every configuration that has rows
    // Ticket 0733: an update carries the earlier record's 'options' entry: the file as it was before the FIRST install
    // (its backup written again into this install's backups), so that the removal still gives that file back; the entry
    // is then recorded even when no row is written.
    if WriteOpts or P64CarryOpt then begin
      OptBefore := P64Sha(OptFile);
      if WriteOpts then
        if not P64WriteOptions(OptFile, Release, OSecs, OKeys, OVals, E2) then RaiseException(E2);
      if P64CarryOpt then begin
        if P64CarrySha <> '' then P64BackupBytes(P64CarrySha, P64CarryBytes, OptFile + ' before the first install');
        OptBefore := P64CarrySha;
        P64Log('update: the removal gives back ' + OptFile + ' as it was before the first install (SHA-256 ' +
          P64Dash(OptBefore) + ')');
      end;
      P64Step('options', OptFile, OptBefore, P64Sha(OptFile));
    end;
    // 5. the record, last
    P64Head.Complete := True;
    if not P64WriteRecord(P64RecordFile(MG), P64Head, P64Steps, True, E2) then RaiseException(E2);
    P64DeleteOwn(P64PartialFile(MG));
    P64Log('record written: ' + P64RecordFile(MG));
    P64Checkpoint('record written');
    // 6. i2: vp64helper on
    if RunOn then begin
      if not P64RunHelper(AddBackslash(Cp) + P64HelperName, 'on', MG, Cp, Code) then
        RaiseException('`vp64helper on` could not be started: ' + SysErrorMessage(Code));
      if Code <> 0 then
        RaiseException('`vp64helper on` refused with exit code ' + IntToStr(Code) + P64HelperReason);   // ticket 5564
      P64Checkpoint('helper on');
    end else if P64UsesHelper(Config) then
      P64Log('`vp64helper on` not run: the player''s mode=off is kept (P64KeepModeOffOnUpdate)');
    // 7. ticket 0984: Terrain64Chunks capped, in every configuration and also with mode=off kept; never a failure
    P64TerrainCapOn(MG, Cp);
    Result := True;
  except
    Err := GetExceptionMessage;
    P64Log('install FAILED: ' + Err + '; undoing ' + IntToStr(GetArrayLength(P64Steps)) + ' steps');
    P64Notes := '';
    if not P64Revert(P64Head, P64Steps, 0) then
      Err := Err + '; the rollback could not put everything back: ' + P64Notes
    else
      P64Log('rollback complete');
  end;
end;

// P64Install's body after its checks (ticket 0733 split it off so that the update flags are always cleared after it).
function P64InstallUpdate(const MG, Cp, Pay, Variant, Config, Release: String; var Err: String): Boolean;
var
  OldCp, OldRel, OldVar, E2: String;
  KeepOff: Boolean;
begin
  Result := False;
  KeepOff := False;
  // an earlier version: removed by its own record (or as a hand install) first
  if P64RecordExists(MG) then begin
    if P64FindInstalled(MG, OldCp, OldRel, OldVar) then begin
      if P64KeepModeOffOnUpdate and (P64IniMode(AddBackslash(OldCp) + P64IniName) = 'off') then KeepOff := True;
      P64Log('update: removing ' + OldRel + ' (' + OldVar + ') from ' + OldCp + ' by its record first; mode=off kept: ' +
        IntToStr(Ord(KeepOff)));
      if not P64Remove(MG, False, E2) then begin
        Err := 'the installed ' + OldRel + ' could not be removed first: ' + E2;
        Exit;
      end;
      if E2 <> '' then P64Log('update: the removal says: ' + E2);
    end else if not P64CleanStale(MG) then begin
      Err := 'an install record in ' + P64InstallDir(MG) + ' cannot be read; remove the patch first';
      Exit;
    end;
  end;
  if P64KeptDll(Cp) <> '' then begin
    if P64KeepModeOffOnUpdate and (P64IniMode(AddBackslash(Cp) + P64IniName) = 'off') then KeepOff := True;
    P64Log('update: removing a hand install from ' + Cp + ' first');
    P64Notes := '';
    if not P64RemoveHand(MG, Cp, False, E2) then begin
      Err := 'the hand-installed patch in ' + Cp + ' could not be removed first: ' + E2;
      Exit;
    end;
  end;
  P64Notes := '';
  Result := P64InstallCore(MG, Cp, Pay, Variant, Config, Release, KeepOff, Err);
end;

function P64Install(const MyGames, CpDir, PayloadDir, Variant, Config, Release: String; var Err: String): Boolean;
var
  MG, Cp, Pay: String;
begin
  Result := False;
  Err := '';
  P64Notes := '';
  MG := P64Norm(MyGames);
  Cp := P64Norm(CpDir);
  Pay := P64Norm(PayloadDir);
  P64Log('P64Install: My Games ' + MG + ', CpDir ' + Cp + ', payload ' + Pay + ', ' + Variant + ', ' + Config + ', ' +
    Release);
  P64ForUpdate := False;
  P64CarryOpt := False;
  P64CarrySha := '';
  P64CarryBytes := '';
  if not P64StaleHelperOff(MG, Pay, Err) then begin   // issue 2602: a stale i2 record's settings out of config.ini
    P64Log('P64Install: refused: ' + Err);
    Exit;
  end;
  // ticket 0733: over an earlier install (a record, live or stale, or a hand install) this is an update: the player's
  // VP64Options.ini is kept (P64Remove's mode 3) and wins over the release's option set (P64KeepPlayerValues)
  P64ForUpdate := P64RecordExists(MG) or (P64KeptDll(Cp) <> '');
  if P64ForUpdate then P64Log('update: the player''s ' + P64OptionsFileName + ' is kept; the release''s option set ' +
    'does not override a value it sets');
  try
    Result := P64InstallUpdate(MG, Cp, Pay, Variant, Config, Release, Err);
  finally
    P64ForUpdate := False;
    P64CarryOpt := False;
    P64CarrySha := '';
    P64CarryBytes := '';
  end;
  if Result then P64Log('P64Install: done') else P64Log('P64Install: failed: ' + Err);
end;
