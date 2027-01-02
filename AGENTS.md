# AGENTS.md — XacRett.dll 0.49.17 reconstruction notes

Session memory for coding agents. Read this first; it records constraints
and verified findings that cost real debugging time. Do not re-derive them.

## What this is

Reconstructing `XacRett.dll` 0.49.17 from the incomplete `src-0.49.11/`
tree plus `XacRett.lst` (IDA disassembly, 2527 procs) plus `XacRett.c`
(Hex-Rays, 124630 lines). Goals, in order: version/exports/behavior match
against the official 0.49.17 binary, reproducible `src-0.49.17/` tree,
no binary-only dependencies (AMD64 port preparation).

**STATUS: the original goal is COMPLETE** (recorded 2026-10-18).
"Re-create the missing parts so the incomplete source builds" is done:
all 220 `XacRett.dsp` units plus the 49 vendored UnRAR units build
from a clean tree with no binary-only dependencies, under BOTH VC6 and
MSVC 4.x, and the result matches the official 0.49.17 binary on
version (`FileVersion 0.49.17`) and on all 11 exports.  Behavior has
been verified member-for-member against official across RAR, ZIP,
SQX, 7z, ACE, LBR, YZ1 and the tar family.  Do not re-open the
reconstruction; work here is now ADDITIVE (new formats), and each
new provider is verified against an authentic fixture the same way.

Two policies came out of that work and still decide every judgement
call, so keep applying them:

- **Deliberate divergence where official is broken.**  We FIX official
  and say so in the per-format notes, rather than copying a defect:
  ARC methods 4-11 (official yields nothing/0-byte), YZ1 (official faults with
  0xC0000005, and a gauge-index crash of ours was fixed), the 8.3
  output-name fallback, `-p<password>` for headless runs, and the
  whole `.lz`/`.xz`/`.zst`/`.tar.*` provider family.  Match official
  only where official is actually correct.
- **Do not import a symbol just to match the import table.**  Official
  imports IMAGEHLP/WINMM for exactly one symbol each, both of which
  we have already replaced or never needed; adding them would only
  widen our dependency surface.  `GetProcAddress` conversion is
  warranted only for OUR OWN call sites to post-95 APIs (the
  `VC6_GSPN` / `VC6_AFAA` cases), never for CRT startup (see the
  `FreeEnvironmentStrings*` note below).

## Environment

- Windows, Visual C++ 6.0 at
  `C:\Program Files (x86)\Microsoft Visual Studio\VC98`.
  Use `VCVARS32.BAT` via `cmd /c` with a `.bat` file. The `bash` tool host
  is PowerShell 5.1: no `call`, no `&&`, no `rg`/`python3` aliases.
  Python 3.13 lives at `C:\Program Files\Python313\python.exe`
  (invoke by absolute path).
- MSVC 4.x (CL 10.10.6038) also installed, at
  `C:\MSDEV4\BIN\VCVARS32.BAT`. All `XacRett.dsp` units AND the
  49-unit vendored UnRAR lib are VC4 compile-clean, and the VC4 DLL
  links and extracts correctly (measured, not guessed - see
  "MSVC4 compatibility" below).
- Workarea root (also the git repo): `\\Roy-xp\c\devel\XacRett-dll`.
- The sample archives the providers are verified against are tracked
  under `fixtures/` (one directory per format, with a README that
  says where each one came from).  The harnesses that drive them
  are in TEMP, not in the tree.
- Git: pass `-c user.name=roytam1 -c user.email=roytam@gmail.com` on every
  command. Never touch git config. Never push unless asked. Commit per
  logical part with short messages (see `git log --oneline` for style).

## Build

- Generators (in TEMP, not the repo):
  `C:\Users\Roy\AppData\Local\Temp\opencode\genbuild.ps1` writes
  `%TEMP%\dlbuild\build.bat`; `genlink.ps1` writes `link.bat`.
- **`genlink.ps1` must run AFTER `build.bat`, never straight after
  `genbuild.ps1`.**  `genbuild.ps1` begins with
  `Remove-Item -Recurse -Force $tmp`, so it WIPES
  `%TEMP%\dlbuild` including the `obj` directory.  Run `genlink`
  at that point and it globs an EMPTY obj dir and writes a
  `link.bat` with no objects at all (578 bytes).  The symptom is
  deeply misleading: the link then fails with
  `LNK1120: 11 unresolved externals` naming the 11 **exports**,
  which reads like a missing-exports problem, not a
  missing-object-list problem -- and it is the SAME symptom as a
  genuinely broken export table, so it invites the wrong
  investigation.  Correct order is `genbuild` -> `build.bat` ->
  `genlink` -> `link.bat`, and the cheap tell is the size of
  `link.bat`: ~15 KB (224 inputs) when it is right, 578 bytes
  when the object list is empty.  Always check that count.
- **Removing an unused object can change the DLL's bytes without
  changing its size.**  `/OPT:REF` discards unreferenced
  *functions* but KEEPS external-linkage *data*, and adding or
  removing an input object shifts the linker's layout and even
  `e_lfanew` (0x100 vs 0x108).  So a byte-diff of two builds is
  meaningless unless you first control for it: link the SAME
  object set twice and diff those (that is only 2 bytes, the PE
  timestamp) to establish the noise floor, and compare
  per-section sizes, not file size.  Verify a change by BEHAVIOUR
  (extract and compare) -- never by size or hash.
- Compile per file (cmd 8191-char limit forbids batching). Flags:
  `/nologo /MT /W3 /GX /O2 /c /D WIN32 /D NDEBUG /D _WINDOWS /D _MBCS
  /D _USRDLL /D XACRETT_EXPORTS /D NO_GZCOMPRESS /I"."`,
  plus `/I"lhasa"`, plus `/D __SQX_OS_WIN32__` for `unsqx/`,
  `/Fd"%TEMP%\dlbuild\vc6.pdb"`.
- **Obj naming is `<dir>_<file>.obj`** (e.g. `OpenArchive_OpenCab.obj`).
  `link.bat` references these exact names. Ad-hoc rebuild scripts MUST use
  the same `/Fo` names or the link silently consumes stale objects
  (this has bitten before — always verify with a behavior probe, never
  by DLL size/date alone).
- Current output `%TEMP%\dlbuild\XacRett.dll`: 1015808 bytes, i386,
  `FileVersion 0.49.17`, 11/11 exports identical to the 724992-byte
  target (checked with `dumpbin /exports`).  Imports are only
  KERNEL32/USER32/LZ32/ADVAPI32 -- SHLWAPI was dropped in `8345737`.
  The target alone still imports SHLWAPI, IMAGEHLP and WINMM, but
  those two are **one symbol each** and are NOT a gap for us:
  IMAGEHLP is only `MakeSureDirectoryPathExists`, which `pathMake`
  already does itself with `CreateDirectory` (`kiutil.cpp:535,561`),
  and WINMM is only `timeGetTime`, confined to a single official
  function that brackets the command-line phase to record a
  centisecond (`/0xA`) duration for the gauge.  Neither symbol is
  in any of our 224 objects or in the vendored `UnRAR.lib`, so
  importing them would only widen our dependency surface for no
  gain.  The real floor is the `EnvironmentStringsW` pair below.
- Test harness `%TEMP%\lha\dlltest.exe` (source
  `opencode\dlltest.c`, build via `opencode\mkdlltest.bat`):
  `dlltest <dll> <archive> <outdir> <member> <expcrc> <exptype>`,
  `dlltest list <dll> <archive>` (also prints `attr=`/`mode=`).
  ALWAYS pass absolute archive paths (MeltArchive chdirs to the outdir
  before opening the archive, so relative paths fail with 0x801A).
  ALWAYS pass `-o1` in the harness command (it is baked into dlltest.c):
  `-o0` raises a modal Yes/No overwrite prompt per existing file.

## SHIFT-JIS — READ THIS FIRST

- Every repo source file is Shift-JIS, not UTF-8.
- The Read/Edit/Write tools corrupt SJIS bytes on write. Proven twice
  (see commits `2f7e931` and the szMode repair + audit scripts).
- **NEVER use Edit/Write/shell-redirection on repo files.**
  Make ALL source edits with byte-level Python scripts: ASCII-only
  patterns against raw bytes, CRLF-aware, assert occurrence counts
  (and remember append-style patches are not idempotent — never run
  an apply script twice without `git checkout` first).
- Pure-ASCII files are safe to edit normally; verify with a byte scan.
- **Before EVERY commit, run a byte-diff audit**: every `+`/`-` line must
  be an intended ASCII change; any byte >= 0x80 in a changed line must be
  pre-existing and preserved. Templates in TEMP opencode/:
  `auditszmode.py`, `auditbytes.py`, `auditar.py`.
- `OpenJak.cpp`/`OpenRez.cpp` contain corrupted (non-SJIS) bytes from
  upstream. Leave them alone (explicit user decision).

## References and samples (mostly TEMP, not repo)

- `hyc/arc` mirror (`opencode\arc-ref`): authoritative for ARC methods
  1-9 (`arclzw.c` crunch/compress, `arcusq.c` squeeze, `arcunp.c`
  dispatch, `arcpack.c` encoder side).
- `../xarc7` (`xarc.c`, `FORMAT.md`, `gen_test_arc.c`, sample archives,
  `xarc_c.exe`, `PAK.EXE.lst`): SEA XARC 7.12/PKUNPAK/NoGate PAK
  reconstruction, reference for ARC methods 2-11, archive metadata
  headers, CRC-16 and SFX behavior; study only, never vendored.
- LZH samples: `fixtures/lzh/archives` (all methods incl. pm0-2), with
  the oracle's own expected output in `fixtures/lzh/output`.
  CAB: `opencode\cabtest`, `opencode\isbisect`. SQX: `opencode\sqxtest`.
  ZIP: `opencode\ismedia`.  (`LIBCMT.LIB` and `cpmshar.lbr` are
  referenced by older notes but are not in the tree any more.)
- The fixture files are named by their bare name in the notes below;
  they live under `fixtures/`, one directory per format, and
  `fixtures/README.md` says where each one came from and what it
  proves.
- The GCA format is described in `src-0.49.17/GcaSDK/GCA_FORMAT.md`,
  which was reverse engineered from `gcac.exe` 0.9k and marks every
  point that was verified by running the tool.
- Vendored sources and their commits: `unrar-7.2.7`, `yz32lib`,
  `ZData-recon`, `src-0.49.17/lhasa`, `src-0.49.17/unsqx`,
  `src-0.49.17/fdi`, `src-0.49.17/jcalg1lib`, `src-0.49.17/ZData`.
- Bundled decompression libs are version-pinned deliberately: `zlib`
  1.2.13 + `libbzip2` 1.0.8, both with compression sources stripped
  (`NO_GZCOMPRESS`, `#ifdef XACRETT_BZ_COMPRESSION`; see
  `libbzip2/KI.README`, `zlib/KI.README`). The 1.0.8 bump fixes
  CVE-2019-12900 (`nSelectors` clamp in `decompress.c`, verified
  present). The 1.2.2->1.2.13 bump carries all upstream security fixes
  (incl. the inftrees/inflate hardening); the xsrc51 Deflate64 patch
  (`XACRETT_DEFLATE64`, `MAX_WBITS` 16, dual lbase/lext/dbase/dext in
  `inftrees.c`, op-mask hunks in `inflate.c`/`inffast.c`) was ported hunk
  by hunk, with `gzio.c` replaced by the 1.2.13 gz split
  (`gzlib.c`/`gzread.c`/`gzclose.c` + `gzguts.h`, read side only).
  Port traps: `#endif`-glued code lines never compile (broke LENEXT/
  DISTEXT slow path); `inflateReset2` grew a `windowBits < -15` floor
  (patch to `-MAX_WBITS` for `-16` raw Deflate64); the `#else` branches
  are dead code in our build (dispatch is always 32-based, tables switch
  at runtime). Verified: tar.gz 278 list + 171/171 extract MATCH, ZIP
  124/124, crafted method-9 ZIP PASS (= official). ZIP legacy methods
  verified on authentic PKZIP fixtures: `PKZ080.ZIP` 10/10 CRC-OK
  (method 6 implode, incl. binaries), `pkz090.zip` 10/10 CRC-OK
  (method 1 shrink x5 + method 4 reduce x5). Reduce factors 1-3 and
  higher members untested; the fixtures are in `fixtures/zip/`.
  ZIP fixes (vs Xtro-ZIP unzip60 comparison): small-file ZIP64 via
  0x0001 extra parse in both `read_header` copies (refuse >2GB-1 instead
  of hanging); bit-11 UTF-8 names convert via hand-rolled decoder +
  `CP_ACP` (`kiutil::utf8toAnsi`, no `CP_UTF8` dependency for retro
  Windows); `fopen` failure aborts the extract (except dirs/empty
  stripped names) instead of silently skipping with rc=0.
  Data descriptors via central-dir size resolve (matched by local
  offset + bit 3, so stale-offset SFX can't inject garbage).
  Listing now covers methods 0, 8, 9, 10, 12, 14, 18, 95, 98, 99;
  everything else is refused (7/11/13 are reserved; 93 needs a
  full zstd decoder, see below). Unsupported-method members are
  skipped-and-continued via the `doHeader` resync scan (both
  listing and extraction): verified (good,bad,good),
  (bad,good), descriptor-hole and 5 MB-hole sandwiches - members
  after a hole list and extract byte-exact, holes never appear in
  listings (matches official behavior), all-exotic archives fail
  `Check` honestly with no crash. No ZIP64 central-dir attrs;
  no spans.
- ZIPs with a **rearranged central directory** (Mozilla JAR / `omni.ja`)
  are already handled: the workarea `omni.ja` puts its 2268-entry CEN at
  offset 4 (after a 4-byte prefix), a second EOCD right behind it, and all
  local member records AFTER that, starting at 208445. `dlltest list`
  shows all 2268 members with the right sizes/CRCs, and a full extraction
  matches 7-Zip 25.01 byte for byte (2268 files) as well as every CRC-32
  and size recorded in the CEN (2268/2268). Six more real `omni.ja` files
  in the workarea (Basilisk x86/x64, Icedove, Mailnews, Pale Moon;
  2191..4796 members) also match 7-Zip exactly. Three synthetic variants
  with the CEN records reversed / shuffled / rotated, and one with the
  local member records physically reversed and every CEN local offset
  repointed, all extract to the identical tree. 7-Zip reports
  `Headers Error` and `Unconfirmed start of archive` on this layout but
  still extracts; ours returns rc=0 with no warnings. No code change was
  needed. (WinRAR is not installed here; 7-Zip plus the CEN CRCs are the
  oracles.)
- ZIP method **0x81** (`MOZ_JAR_BROTLI`, Mozilla's private ID) is decoded
  with the vendored Brotli 1.2.0 decoder (`src-0.49.17/brotli/`, MIT,
  decoder subset; KI.README has the two VC6 shims). `CZipTool::UnBrotli`
  uses the **streaming** API - the one-shot `BrotliDecoderDecompress`
  failed in the DLL even though the same objects worked standalone.
  Gate exemptions were added in `CZipTool::Check`, both `read_header`
  copies, the AES-inner allow-list and the `OpenZip` mode switch
  (`mode='brotli'`). Fixture `fixtures/zip/platform.ja` (1481 members,
  1325 Brotli + 156 stored): all files match an independent Python
  brotli/zlib oracle byte for byte; `omni.ja` and `runnewmatrix.py` are
  unchanged; VC4 compiles all 15 touched units.  The 122784-byte RFC 7932
  dictionary is NOT linked: `dictionary.c` defines Brotli's own
  `BROTLI_EXTERNAL_DICTIONARY_DATA` switch, and a 58168-byte RAW-deflate
  blob in `brotli/common/dictionary_blob.h` is inflated once on first use
  with `inflateInit2(-15)` and passed to `BrotliSetDictionaryData`.  Raw
  deflate is mandatory here - the tree's Deflate64 patch sets `MAX_WBITS`
  to 16, so `uncompress()` (which calls `inflateInit`) returns Z_DATA_ERROR
  on a normal zlib stream.  DLL: 1794048 -> 1732608 bytes (61 KB saved),
  with all 1481 files still byte-exact.
- VC6 optimizer trap: `brotli/dec/huffman.c` needs `#pragma optimize("",
  off)` under `_MSC_VER == 1200`.  At `/O2` VC6 miscompiles the Huffman
  table builder and valid streams fail with `FORMAT_CL_SPACE` (-6).
  Narrowed: only `BrotliBuildCodeLengthsHuffmanTable` needs /Od;
  `optimize("", on)` before `BrotliBuildHuffmanTable` restores
  optimization for the remaining functions (moving the off line past
  the first function breaks `platform.ja`; optimizing only the second/
  third passes).  VC6 DLL 1,609,728 -> 1,605,632 (-4,096) with all
  1481 `platform.ja` files byte-exact and `fixtures/brotli/` unchanged.
  The first working cross-check was a standalone harness linked against
  the exact DLL objects, which isolated the fault to the optimizer, not
  the glue.
- ZIP method 10 (DCL Implode) is implemented via vendored `pkdcl.c`/
  `pkdcl.h` (`src-0.49.17/pkdcl/`, PKDCLX 1.1.2, MIT-0, taken from
  the Xtro-Zip `unzip60` reference tree). `CZipTool::UnDcl` feeds
  `csz` bytes through `dclRead`/`dclWrite` wrappers over
  `zipread`/`zipwrite`; an empty member (exactly 4 bytes) uses
  `pkdcl_explode_ex` because the legacy entry point rejects a first
  fill of <=4 bytes. `szMode` is `dcl`. Three traps, all cost
  real debugging time: (1) `pkdcl_read_func` returns the BYTE
  COUNT, not a boolean - returning 1 silently truncates the
  stream; (2) PKWARE's original `blast.c` was vendored first and
  discarded - it keeps its Huffman tables in file-scope statics
  (`litcnt`/`litsym`/...), so it is unsafe for repeated or
  concurrent calls in a long-lived DLL, whereas pkdcl keeps all
  decoder state in a stack-local `struct dec_state`; (3) a
  hand-rolled Python DCL encoder produces streams that `blast`
  decodes but that are NOT spec-conformant - `pkdcl` rejects
  them, which proves the FIXTURE was wrong, not the decoder.
  Always build DCL fixtures with pkdcl's own `pkdcl_implode_ex`
  (`PKDCL_DICT_AUTO`). The ZIP payload is the raw DCL stream
  INCLUDING its 3-byte prologue (ctype, dict-size bits, initial
  bit buffer); there is no ZIP framing. Verified 3/3 PASS
  (`%TEMP%\zipcmp\fix\m10_dcl.zip`: litonly 31 B, matches 234 B,
  binary 3000 B, all CRC-exact) plus repeated-call decode in one
  process (4x, deterministic). `PKDCL_ENABLE_LEGACY_API` stays
  undefined so the legacy `crc32` symbol cannot collide with
  zlib's.
- ZIP method 14 (LZMA) is implemented via the vendored 7-Zip
  `LzmaDec.c`/`LzmaDec.h` decoder subset (`src-0.49.17/lzma/`,
  public domain) plus a minimal VC6 `Precomp.h` shim. Only
  `LzmaDec.c` is compiled in; `Alloc.c` is skipped in favour of
  a tiny malloc-backed `ISzAlloc` in `ZipTool.cpp`. `CZipTool::
  UnLzma` accepts the Xtro/PKZIPC framing (`ver0 ver1 props_size
  props stream`, GP bit 1 = EOS marker present) and tolerates a
  bare 5-byte-props prefix. Output is capped at `usz`, dicts are
  clamped to 4KB..64MB pre-allocation, and a no-progress guard
  keeps corrupt streams from spinning. `szMode` is `lzma`.
  Three gates must agree for a new method: `CZipTool::Check`'s
  header scan (`> 12` refuses 14 unless exempted), the `ZipTool::
  read_header` gate, and the `OpenZip::read_header` gate - the
  scan was missed on the first pass and the whole archive failed
  to open (`OpenArchive failed`). Verified 6/6 PASS
  (`%TEMP%\zipcmp\fix\m14_lzma.zip`: 31 B .. 300 KB, incl. a
  64 KB-dictionary wrap case, an 8 MB-dict case, and a no-prefix
  member, all CRC-exact). `Lzma2Dec.c/.h` are vendored but unused
  so far (reserved for XZ-95).
- ZIP method 99 (WinZip AES) is implemented via vendored `wzaes.c`/
  `izsha1.c` (`src-0.49.17/wzaes/`, wzaes public domain + SHA-1 MIT-0,
  from the Xtro-Zip `unzip60` reference tree). `CZipTool::aes_init`
  parses extra field `0x9901` (AE-1/AE-2 + `AE` vendor + strength
  1/2/3 + real method), reads salt + 2-byte verifier, derives via
  PBKDF2 and compares the verifier; `zipread` gains a CTR-decrypt
  hook so every inner decoder (0/8/12/14/95/98 verified, 1-6 by
  construction, 10 untested - no DCL+AES writer obtainable) works
  unchanged, and the trailing 10-byte auth tag
  is verified after decode (mismatch deletes the output and fails
  loudly). Unsupported inner methods are skipped-and-continued.
  `szMode` is `aes128`/`aes192`/`aes256`. Passwords reuse the modal
  dialog (headless runs hang - verify with a temp seed/stub, both
  reverted before commit). VC6 port traps, all real: `iz_arm_caps.h`
  was missing from the vendor set (copy from upstream, inert on
  x86); `izsha1_ni.h` is absent upstream (local stub, NI path never
  enabled); VC6's `windows.h` pulls an EMPTY `wincrypt.h` and
  poisons `__WINCRYPT_H__`, so `NOCRYPT` + explicit include with
  `_WIN32_WINNT=0x0400` default (`wzaes.c` only, never global
  flags); `CRYPT_SILENT` postdates VC6 headers (local define).
  CryptoAPI stays GetProcAddress-based: `dumpbin /imports` shows no
  new dependency (KERNEL32/USER32/LZ32/ADVAPI32 only). Verified 9/9
  PASS against authentic 7-Zip fixtures (128/192/256 x stored/
  deflate/bzip2/lzma inners, CRC-exact) plus verifier-reject,
  rewind-and-retry, and bad-auth-tag negative paths.
- ZIP method 98 (PPMd) is implemented via vendored `ppmd8.c`/
  `ppmd8dec.c` (`src-0.49.17/ppmd8/`, public-domain 7-Zip lineage
  via Xtro-Zip `unzip60`). `ppmd.h` + `ppmd8dec.c` were missing
  from the first vendor pass (nothing links without them). Glue
  lives in its own `ZipPpmd.cpp` because `ppmd.h` redefines
  `ISzAlloc`/`UInt32` that `7zTypes.h` already gives `ZipTool.cpp`;
  the header keeps only `UnPpmd(DWORD,DWORD)` plus a forward-
  declared `ppmdRead` callback. Framing is a 2-byte LE props word
  (order/mem/restore) + range stream ending in END; mem is
  clamped to 1..64 MB pre-allocation, output is exactly `usz`
  symbols, and a corrupt tail truncates short so the size check
  fails loudly. `szMode` is `ppmd`. Fixtures: authentic 7-Zip
  (orders 4/6/8, RESTART only) plus a TEMP-only encoder driver
  around zip30's `ppmd8enc.c` for CUT_OFF/FREEZE members (never
  vendored; FREEZE needs SetLegacyFreeze). Verified 8/8 PASS
  CRC-exact (234 B .. 300 KB) plus a corrupt-stream negative.
- ZIP method 18 (Xceed BWT) is implemented via vendored `xceedbwt.c`
  (`src-0.49.17/xceedbwt/`, MIT-0, from the Xtro-Zip `unzip60`
  reference tree). Callback API (`iz_xceedbwt_decode` validates size
  + CRC internally, so no CRC callback is passed); `CZipTool::UnBwt`
  bounds reads by `csz` and forwards ZIP size/CRC. `szMode` is
  `bwt`. Only `<stddef.h>` is needed, so the glue lives in
  `ZipTool.cpp` directly (no TU split needed). Fixture trap: the
  Huffman length stream terminates EVERY symbol incl. k=0 (bzip2
  sendMTFValues convention) - the hand encoder first omitted it
  and the strict decoder rejected everything, which proves the
  FIXTURE was wrong (same DCL lesson). Verified 6/6 PASS
  CRC-exact (0 B .. 120 KB, multi-block/RLE-heavy/empty).
  AES-inner-BWT is refused (decoder forces a CRC-vs-header check
  but AE-2 stores no CRC); plain BWT is fully supported.
- ZIP method 95 (XZ) is one complete XZ stream per member, decoded
  via a hand-parsed container over the vendored `Lzma2Dec` chunk
  layer (`src-0.49.17/lzma/`, public domain; no liblzma vendored).
  Single LZMA2 filter only; None/CRC32/CRC64 checks (own bitwise
  CRC64); dicts clamped to 4KB..64MB; output capped at `usz` with
  an end-marker path that cannot stall; index/footer/CRC/exact-
  consumption all validated. `szMode` is `xz`. Traps, all earned:
  block-header padding sits BEFORE its CRC (not after); `Unpadded
  Size` excludes data padding (proven against liblzma sources, not
  memory); producers omit block sizes, so blocks decode to the
  LZMA2 marker; `LzmaDec_Allocate` reads dic/probs pointers, so
  `Construct` before `Allocate` is mandatory (`UnLzma` shipped
  without it on zero-stack luck - fixed here too). A second
  `UnLzma` trap in the same family: full input-buffer consumption
  (`slen==inlen`) must reset `inlen` to 0 or refill stalls and
  consumed bytes re-decode (invisible while every fixture stayed
  single-fill; proven by a 3 MB multi-fill member failing at the
  1 MB boundary, `m14_big3m.zip`). BCJ chains,
  SHA-256 checks and oversized dicts are refused. Verified 8/8
  PASS (7-Zip CRC32 incl. 300 KB, Python CRC32/CRC64/None/empty,
  hand-assembled 2-block, AES-inner-XZ) plus corrupt/truncated/
  SHA256 negatives (all loud, none hang).
- ZIP method 93 (Zstd) is implemented via vendored zstd 1.5.6
  decompression subset (`src-0.49.17/zstd/`, BSD/GPL, see
  `zstd/KI.README`). The first attempt (from-scratch Go port)
  failed on three spec traps (prevOffset repeat, FSE bitCount
  end, LE bit-reader order) and was abandoned for the official
  C source + mechanical VC6 shims (no ULL/long long/variadic
  macros/`declspec(deprecated|noinline)`/`_BitScan*`/intrin.h;
  clean-room `xxhash64.h` verified vs canonical vectors).
  Member data is one raw zstd frame; `CZipTool::UnZstd` reads
  exactly `csz` via zipread (AES-inner works via the CTR hook)
  and one-shots into a `usz` buffer (short fails loudly).
  `szMode` is `zstd`. Gates: Check scan + both read_header
  copies + AES-inner refusal all exempt 93; `Zstd=93` lives in
  both ZipMethod enums (ZipTool.h + OpenZip.h).
  Verified 8/8 PASS (`%TEMP%\zstdfix\m93_zstd.zip` 5 +
  `m93_mixed.zip` 3, CRC-exact, mode=`zstd`) plus trunc loud-
  fail, skip-prefix/dict/level-19 edge proofs in-harness, and
  27/27 cross-method regression (0/8/10/12/14/18/98).
  AES-inner-Zstd untested (no writer obtainable, same as DCL).
- Standalone `.lzma` (LZMA Alone) is a full provider (`CLzmaTool`/
  `COpenLzma`, `ARCHIVETYPE_LZMA` 65): `Check` validates the props
  byte (no magic exists), `Extract` strips `.lzma` (else appends
  `unlzma`), listing shows the true output name (NOT GzTool's
  `.ungzip`-append quirk), sizes from the 8-byte field (0 when
  unknown), no CRC in the format. The LZMA drive loop lives in
  shared `LzmaDecode.h/.cpp` (`LzmaDecodeStream` over fill/write
  callbacks, exact/uncapped modes); `CZipTool::UnLzma` was rewired
  onto it with full m14-matrix equivalence proof (7/7 incl. the
  multi-fill `m14_big3m.zip`, which also forced the `inlen=0`
  reset fix). Fixtures in `%TEMP%\lzmafix\` (EOS-marker + patched
  known-size; no authentic known-size writer obtainable, and the
  marker-kept variant exercises the identical code path).
  Verified 5/5 PASS CRC-exact.
- Standalone `.xz` is a full provider (`CXzTool`/`COpenXz`,
  `ARCHIVETYPE_XZ` 66): `Check` reads the XZ magic, `Extract`
  strips `.xz` (else appends `unxz`), listing parses the trailer
  (footer backward-size + index) for exact sizes without decoding,
  CRC shown as 0 (none upfront). The XZ container lives in shared
  `XzDecode.h/.cpp` (`XzDecodeStream` over fill/write callbacks,
  exact/uncapped modes); `CZipTool::UnXz` was rewired onto it with
  full m95-matrix equivalence proof (8/8 incl. twoblock). Two traps
  caught by standalone testing (the ZIP path masks engine-bool
  failures behind its size check): the index accumulator must stop
  BEFORE taking the stored CRC itself, and `indexLen` must be
  captured before the footer take (else +12 skew breaks backward).
  Fixtures in `%TEMP%\xzalone\` (CRC32/CRC64/None/big) plus the
  `%TEMP%\xzfix\` ZIP-method set. Verified 5/5 PASS CRC-exact.
- `.tar.lzma` (incl. `.tlz`) is `CTlzmaTarTool`/`COpenTlzma`
  (`ARCHIVETYPE_TLZMA` 67) subclassing the tar providers: decode
  the whole stream to a fixed-name temp file, then run base tar
  over it (inherited Check/Extract/List just work, full validation
  reused). Temp is self-healing (removed on open/close; at most one
  stale file, deleted on next open). Traps: base `TarOpen` calls
  virtual `TarClose` first, which would delete the just-decoded
  temp - guarded by a live flag; `CTarTool(const char*)` never
  initialised `fp` (all tar subclasses shared it; `fclose` on
  garbage on first open in a reused heap - fixed with `fp=NULL`).
  Fixtures in `%TEMP%\tarfix\` (Python tarfile + lzma, incl. a
  subdir; `-j` flattening matches `.tgz` parity). Verified 3/3
  PASS plus `.tlz` alias and plain-`.lzma`-stays-standalone.
- `.tar.xz` (incl. `.txz`) is `CTxzTool`/`COpenTxz`
  (`ARCHIVETYPE_TXZ` 68), same temp-delegation design over
  `XzDecodeFile` (full XZ validation reused, incl. index/footer).
  Fixtures in `%TEMP%\tarfix\` (Python tarfile + XZ CRC32, incl.
  a subdir). Verified 3/3 PASS plus `.txz` alias and plain-`.xz`-
  stays-standalone.
- Standalone `.zst` is a full provider (`CZstdTool`/`COpenZstd`,
  `ARCHIVETYPE_ZSTD` 69): `Check` reads the LE32 magic number
  `0xFD2FB528` (on-disk bytes `28 B5 2F FD` - the hex rendering
  is NOT the byte order; a first cut compared `FD 2F B5 28`
  and every `.zst` fell through to the LZMA provider, whose
  lax props-byte `Check` (`hdr[0] <= 224`) accepts anything),
  `Extract` strips `.zst` (else appends `unzst`) via a new
  streaming `ZstdDecodeFile` (multi-frame tolerant, strict tail:
  trailing garbage/truncation fails), listing walks frames for
  exact sizes without decoding (unknown size -> 0, multi-frame
  sums). Two routing traps, both real: the new pairs must be
  registered BEFORE `CLzmaTool` (same lax `Check` beats any
  later-registered provider in the fallback sweep), and
  `FindFirst` must rewind `fp` to 0 after the magic read (else
  the full-file `fread` comes up short and every file refuses).
  Fixtures in `%TEMP%\zstalone\` (7: empty..300KB + no-content-
  size + 2-frame). Verified 7/7 PASS CRC-exact.
- `.tar.zst` (incl. `.tzst`) is `CTzstTool`/`COpenTzst`
  (`ARCHIVETYPE_TZST` 70), same temp-delegation design over
  `ZstdDecodeFile`. Fixtures in `%TEMP%\tarzst\` (basic +
  subdir + `.tzst` alias). Verified 3/3 extracts + listings
  PASS; tar-content-named-`.zst` routes to tar (house rule).
  Negatives: truncated/fake-magic `.zst` refuse loudly, none hang.
  All six file formats (`.lzma`/`.xz`/`.zst`/`.tar.lzma`/
  `.tar.xz`/`.tar.zst`) are now covered end to end.
- `.cpio.lzma`/`.cpio.xz`/`.cpio.zst` are `CCpioLzmaTool`/
  `CCpioXzTool`/`CCpioZstTool` + `COpenCpioLzma`/`COpenCpioXz`/
  `COpenCpioZst` (`ARCHIVETYPE_CPIOLZMA` 77 / `CPIOXZ` 78 /
  `CPIOZST` 79), the same temp-delegation design over the tar
  providers' decode helpers (`LzmaDecodeFile`/`XzDecodeFile`/
  `ZstdDecodeFile`): decode the whole stream to a fixed-name temp
  file, then run base cpio over it (inherited Check/Extract/List
  just work, full validation reused). Registration sits right
  after each tar twin and before the plain single-file provider
  (`CTxzTool`->`CCpioXzTool`->`CTzstTool`->`CCpioZstTool`->
  `CZstdTool`, `CTlzmaTarTool`->`CCpioLzmaTool`->`CLzmaTool`), so
  pass-1/fallback routing is unchanged: `.tar.*` still hits tar
  first, a non-cpio stream still falls through to the plain
  provider (a valid `.lzma` that is not cpio extracts as LZMA,
  type 65). Also fixed the matching `CCpioTool(const char*)`
  uninitialised-`fp` bug (same class as the `CTarTool` one:
  `fclose` on garbage on first open) -- `fp=NULL` now.
  Fixtures in `%TEMP%\cpiofix\` (hand-rolled newc `tree.cpio`
  over text/binary/zeros/empty-file/subdir + the three compressed
  forms; the cpio tiles exactly per cpio(5) and the non-empty
  members match 7-Zip's own extraction, whose "Headers Error"
  on the zero-size member is its own quirk). Verified 4/4 PASS
  (type 15/77/78/79, every member byte-exact incl. the 0-byte
  file); tar/zip routing spot checks unchanged (`.tar.lzma` 67,
  `.tar.xz` 68, `.tgz` 47, ZIP m10 43); 8 truncation/flip/garbage
  negatives refuse loud with no output and no hang.
- UnRAR 7.3.3 (RAR 1.5-5.x; deliberate divergence, official does 2.x/3.x
  only): stable `RAR*` API made it a source drop-in (`Rar3Tool.cpp` glue
  untouched); VC6 port via `vc6compat/` shims (`stdint.h`, SDK headers)
  + `patchunrar7*.py` (`wchar_t`, `constexpr`/NSDMI/`auto`/range-for/
  `nullptr`=`NULL`, `override` shim, enum-hack in-class consts,
  `vector::data()`->`&[0]`, `string::clear/back/pop_back` rewrites,
  `_snwprintf`+NUL, `USE_SSE` off, `nullptr` caveat: overload risk);
  `/MT` (not `/ML`) to avoid LIBC/LIBCMT clash; `motw.cpp`+`isnt.cpp`
  added (lib omits them, our link needs them); `TzSpecific...`/
  `CheckTokenMembership` via GetProcAddress (XP load safety);
  `SetSuspendState` stubbed (tool-only). RAR5 listing is a new
  `FindSub5` path in `COpenRar` (Ex API; dirs skipped, volumes refused,
  UTF-8 names pass through, >4GB sizes truncate to DWORD).
  Port traps: `#define wchar_t` rewrites system headers (use raros
  typedef stanza); `#endif`-glued lines; `for`-scope (rename inner or
  brace-wrap); `T var{}` -> `T var`/`memset` per POD-ness; `T var()` on
  POD leaves garbage (use memset); `explicit member-template<T>()`
  calls (use plain new/delete, RARDLL has large pages off anyway).
  Verified: RAR4 list+extract PASS (byte-identical vs official),
  RAR5 list+extract PASS (same bytes via unpack50), RAR 1.5/2.0/2.9
  list+extract PASS (same 48959-byte RAR.DOC, CRC 0753067E, identical
  across all three; official PASSes 2.0/2.9 identically but fails 1.5).
  Fixtures: `fixtures/rar/GPLv2-rar4.rar`, `fixtures/rar/GPLv2-rar5.rar`
  and `fixtures/rar/rar15.rar`, `fixtures/rar/rar20.rar`,
  `fixtures/rar/rar29.rar` and `fixtures/rar/RAR13.RAR` (all tracked).
  Passworded fixtures (`-psecret`): `GPLv2-rar5-pw.rar`,
  `GPLv2-rar5-pw-ef.rar` (encrypted file names), `RAR15-PW.RAR`,
  `RAR20-PW.RAR`, `rar29-pw.rar`; all five extract the 18340-byte
  LICENCE on VC6/VC4/Win64.  A wrong password now deletes the
  pre-created empty output and fails (was rc=0 with a 0-byte file).
  Encrypted RAR5 names list only with `-psecret`: `rar5_callback`
  answers UCM_NEEDPASSWORD from `GetPasswordArg` (never prompts).
  `RAR13.RAR` (RAR 1.40.2) has no `Rar!` mark: its first block is
  `RE~^`, which UnRAR calls RARFMT14.  `check_archive` now accepts it
  and `COpenRar::FindFirst` routes it to the UnRAR API lister
  (`rar5_state >= 2`), giving the same 18340-byte LICENCE on VC6,
  VC4 and Win64.  The 1.4 listing CRC is the stored 16-bit value
  (`0000F840`), not a CRC-32.
  Retro-Windows load safety (95/NT4 floor = official's import table):
  post-95 static imports converted to GetProcAddress with fallbacks
  (`CreateHardLinkW`, `GetLongPathNameW`, `SetThreadExecutionState`,
  `AllocateAndInitializeSid`/`FreeSid`/`LookupPrivilegeValueW`,
  `GetProcessAffinityMask`, `FoldStringW`,
  `SystemTimeToTzSpecificLocalTime`, `PathSetDlgItemPathA` (fallback
  `SetDlgItemTextA`; drops the whole SHLWAPI.dll dependency, which
  stock 95/NT4 lack entirely); `SetSuspendState` stubbed).
- **The last two post-NT4 static imports are gone.**  Both came
  from the vendored **unrar**, not from our own code, so a byte scan of
  the 221 build objects finds neither -- look in `unrar/UnRAR.lib`:
    - `AreFileApisANSI` (2000+) in `unrar/dll.cpp:54`.
    - `GetShortPathNameW` (2000+) in `unrar/filcreat.cpp`.
  `GetShortPathNameW` is the exact same case as `GetLongPathNameW`
  six lines above it, which was already converted -- it was simply
  overlooked; the fix mirrors that block (`VC6_GSPN`).  `AreFileApisANSI`
  becomes a local `RarFileApisANSI()` (`VC6_AFAA`) that resolves it
  dynamically and, when absent, decides locally: the file APIs are ANSI
  exactly when we are not on NT (`GetVersion` high bit set), which is
  what `AreFileApisANSI` reports on those systems.  KERNEL32 drops from
  136 imports to 134 and the import table now matches official's for
  every symbol that is Windows 95/NT4 or older.  RAR is unaffected:
  all 6 fixtures (incl. the 72-member `aida64.rar`) extract byte-for-byte
  identically to the pre-fix DLL, and `runnewmatrix.py` is unchanged.
  **Rebuild `UnRAR.lib` after touching ANY unrar source or header**
  (the lib is tracked and the DLL links it statically):
  `%TEMP%\opencode\buildunrar7repo.bat`, which mirrors the upstream
  7.x lib OBJECT list minus `rar.cpp` plus `motw.cpp`.  An edit alone
  changes nothing until that runs and the DLL relinks.  **This bites
  headers hardest**: `327feb9` (the Win95 ANSI gate) touched
  `unrar/win32scompat.h` only, and because the VC6 DLL links the
  PREBUILT lib the header edit reached the VC4 build (which compiles
  unrar from source) but NOT the VC6 DLL, which silently kept the
  old gate.  Nothing in the tree reports this; compare the lib mtime
  against the header, or just always rebuild after an unrar edit.
- **The `FreeEnvironmentStrings*` pair is NOT a gap -- leave it alone.**
  Those, plus `GetEnvironmentStrings{,W}`, come from the CRT
  (`libc.lib`/`libcmt.lib`, i.e. `/MT` startup), **not from our code**,
  and the official 0.49.17 binary imports all four as well.  The W
  variants exist on NT and the A variants on Win95, so the combined
  set simply pins the floor at **NT4** -- which is where official sits
  anyway (it imports `SHLWAPI.dll`, `IMAGEHLP.dll` and `WINMM.dll`,
  none of which Win95 has).  Dropping them would mean dropping the
  CRT, which is not a trade worth making.  Useful way to tell the
  three cases apart: scan the build `.obj`s first (a hit there is our
  code), then the tracked `.lib`s (`UnRAR.lib` hit = vendored), then
  the VC98 `LIB` dir (a hit in `libc.lib` = CRT, leave it).
  Verify with `dumpbin /imports` diff vs official after any unrar change.
- bzip2 fixtures: upstream `sample1/2/3.bz2` + `.ref` (in TEMP
  `bz2test/`), plus generated multi-block + ZIP-method-12 fixtures
  (`mkbz2.py`, `runbz2matrix.ps1` — 6/6 MATCH).
- Standalone `.bz2` was misrouted to the LZMA provider and is now
  FIXED (found while dropping blocksort.c; the drop was innocent).
  The routing logic is worth stating because it is NOT a single
  sweep: `XacRettGetArchiveType` takes a first pass over the tool
  list for the first tool whose `IsType(ext)` matches, and
  **only if that yields nothing** a second pass takes the first
  tool whose `Check()` passes.  A `.bz2` file got no first-pass
  candidate at all -- `CBz2Tool` does not override `IsType` and
  the base returns false, while `CTbzTool::IsType` matches only
  `"tar"` -- so the answer came from the second pass, where
  `CLzmaTool::Check` (nothing but `hdr[0] <= 224`) accepted a
  bzip2 stream's `'B'` = 0x42 = 66.  Fix: register
  `CBz2Tool`/`COpenBz2` immediately BEFORE `CLzmaTool` in
  `DllSub`.  `CBz2Tool::Check` is strict (`"BZh"` plus a real
  `BZ2_bzread`), so registration order was the only thing wrong.
  Verified: `.bz2` now reports `type=11` and extracts byte-exact;
  `runbz2matrix.ps1` went 5 MISSING -> **6/6 MATCH**; `.lzma`
  still routes to 65, `tree.tar.bz2`/`.tbz` to 46, ZIP m12 to
  43, all unchanged; VC4 (`VC4_RC=0`) agrees byte-for-byte.
  Known limit: a **multi-stream** `.bz2` (two concatenated
  streams, legal per bzip2) yields only the first, because
  `CBz2Tool::Extract` loops on `BZ2_bzread`, which is
  single-stream.  Real `bzip2` keeps reading past the first
  stream footer; matching that needs `BZ2_bzReadOpen` /
  `BZ2_bzReadGetUChar`, or a concatenated-stream loop.  The
  matrix does not cover it (single-stream fixtures only).
- ARC fixtures: `opencode\mkarc1/2/3.ps1` generate `%TEMP%\arctest`
  (18 fixtures + manifest + `plain/` originals). `runarcwatch.ps1` runs
  the matrix with a 60s watchdog per case (modal dialogs block headless
  runs — a hang usually means a dialog, not a loop).

## Verified findings (do not re-derive)

- **Official 0.49.17 cannot extract ARC methods 4-9** (always yields
  nothing; its crunch decoder returns immediately for any non-empty file
  — inverted `if (lzsize--) return`, see `XacRett.lst:1000BA80`). Our tree
  deliberately FIXES this (diverges from the official binary, matches the
  reference sources). m1-m3 are official-verified; m4-m7 reference-
  verified; m8 streams carry the RLE (NCR) layer like m6/m7; block-mode
  width bumps use the pre-add free count; PowerShell `@{}` is
  case-insensitive (use `Dictionary[string,int]` for match tables).
- oldh/newh in the official binary are bit-identical to hyc/arc
  (strength-reduced by the compiler; verified in disassembly).
- ARC methods 10 (squashed/crushed) and 11 (distilled): previously
  official and ours both kept 0-byte files (CRC 0==0); now deliberately
  FIXED (see "ARC: xarc7 reference sync" and "ARC: PAK crushed and
  distilled" below). The old "do not fix" note is retired.
- `szMode`: official leaves it empty everywhere. We set readable names
  in all providers (user decision; `lh5`, `stored`/`deflate`, `m0`-`m5`,
  `crunch`, `MSZIP`, `GCA`/`SQX`/`YZ1`, ...). CAB reads per-folder
  `typeCompress` into `COpenCab::folderComp`.
- LBR has no provider (type 0 is correct). `CArgTool::Check` and
  `COpenArg::FindSub` require a non-blank entry name so CP/M LBR
  directory padding is rejected.
- MSVC LIB is ar with `/` linker members (skip), `//` NUL-terminated
  string table (capture, never list), `/offset` long names (resolve),
  trailing-`/` strip. 659/659 members list and extract byte-exact on
  `LIBCMT.LIB` (official extracts a single mangled file).
- CP/M LBR support (`ARCHIVETYPE_LBR` 63, `CLbrTool`/`COpenLbr`):
  128-byte sectors, 32-byte entries (status 0/0xFE/0xFF, 8.3 blank-padded
  names, LE index/length/CRC, LU86 date layout, pad count at [26]).
  Detection = directory control-entry fatal rule (active + blank name +
  index 0 + non-zero length fitting the file) + 128-byte-multiple size.
  Members are stored verbatim (CCITT CRC over full sectors + CRC
  high-first must be zero) or SQ-squeezed (`76 FF` + BE16 checksum +
  NUL name + Huffman tree/bits; note the old code comment in LbrTool.cpp is
  stale: SQ output DOES have the RLE90 post-filter, see 2026-12-29 below).
  `cpmshar.lbr`: 3/3 members list and extract byte-exact. Crunched
  (`76 FE`) members are v2.x adaptive LZW (9-12 bit MSB-first codes,
  EOF 256 / RESET 257 / filler 258-259 / dict from 260, RLE90 layer,
  table-full victim replacement — NOT the fixed-12-bit hash scheme of
  ARC m5): header is magic + NUL-terminated name + ref/sig/err/spare
  (sig >= 0x20 selects v2; the name runs to the first 00, then data;
  checksum only when errdetect != 0). `crunch28.lbr`: 8/8 members
  (6 crunched + 2 stored) list and extract byte-exact, verified against
  80un's `uncrunch` (`TEMP\ref80un\crunch.py`, GPL, reference use only —
  never vendor; our `LbrTool.cpp` port is clean-room). V1 crunch
  (sig < 0x20) is rejected, not decoded. CrLZH (`76 FD`,
  ext middle `Y`) members are LHArc-lh1-lineage LZSS + adaptive
  Huffman (2K window, spaces init, stop symbol 256, NO RLE layer,
  LE16 byte-sum checksum after the codes when errdetect == 0;
  `used` >= 0x21 refused, >= 0x20 selects the v2 11-bit position
  code else v1 12-bit, both via d_code/d_len tables, MSB-first).
  `76 FD` used to be misrouted to the crunch path (always failed
  loudly); it is now exclusive to CrLZH, `76 FE` to crunch.
  `fixtures/lbr/crlzh20.lbr`: 30/30 members
  (26 v2 CrLZH + 4 stored) list and extract byte-exact vs the
  80un oracle; v1 path proven by 21/21 on TEMP `crlzh11.lbr`
  plus a 3/3 v2-crunch synthetic-LBR regression (authentic 80un
  samples re-wrapped with valid directory CRCs) and a correct
  v1-crunch refusal. Traps, all real: zstd-style LE confusion
  does not apply here (magic is a byte string, not a number);
  the checksum sits at the first byte boundary after the final
  code (NOT at member end - 1A pad follows; a ceil-based skip
  overshoots by one when codes end byte-aligned, caught by the
  47/47 LE16 probe); the reference zero-pads reads at EOF, ours
  fails loudly on overrun instead (identical on valid inputs).
  Whole-compressed libraries (`.lqr`/`.lzr`/`.lyr`) are NOT
  supported (explicit decision): `Check` needs the raw directory
  control entry at offset 0, so they refuse up front. They were
  rare even in-period (members, not archives, were compressed),
  and no authentic fixture exists in squsq/80un/format wikis;
  without one the temp-delegation path + SQ whole-file checksum
  semantics cannot be proven, so this stays a documented gap. CP/M dates convert to DOS dates (pre-1980 → 0);
  `uOSType` 15 matches LZH `C`.
- Command line: `XacRett()` takes `-n1` (no dialog), `-o1` (keep
  existing files) and `-j` (flatten paths). **`-p<password>` was added
  here**: it sets a non-interactive password, so `CTool::GetPassword()`
  returns it and never opens the modal dialog. That makes batch/headless
  extraction work for every provider that asks - 7zAES, ZIP WinZip-AES,
  RAR, ARC, ACE, SQX, GCA - instead of hanging on the dialog (which is
  what a headless run does today). A GCA key file is given as
  `-p#<file>`, which is hashed with SHA-1 and the hex digest is used as
  the password - the same thing `gcac.exe`'s `-k` does. Verified with
  `%TEMP%\aesfix\` and
  `m93_aes.7z`; a wrong password still fails per-member exactly as the
  dialog path does. Implementation notes:
  - `CSplitCmdLine::Analysis` takes everything after the option letter as
    the password, so `-psecret` and `-p secret` both work;
  - a token is a switch when it starts with `-`, or with `/` followed by
    one of `nNoOjJpP` ONLY. Do not treat every `/` token as a switch or
    absolute paths like `/tmp/x` get swallowed as unknown options;
  - the password lives in `CTool::m_pPassArg` (a static), so it applies to
    every tool in the chain, not just the one that parsed it. It is visible
    in the process command line, same as every other archiver; `-p` is
    opt-in and the dialog remains the default when it is absent.
- Adding a new provider requires: `XxxTool.h/.cpp` + `OpenArchive/OpenXxx.h
  /.cpp`, `SOURCE=` blocks in `XacRett.dsp` (pure ASCII, Edit-safe;
  `genbuild.ps1` picks them up automatically, `genlink.ps1` globs the
  obj dir), `ARCHIVETYPE_*` + `NUM_ARCHIVETYPE` in `XacRett.h`, includes
  + `DllSub` pair + `ArcNameToNum` branch in `XacRett.cpp`
  (byte-script only — SJIS file; routine names end with the SJIS suffix
  `93 57 8A 4A`, same as every other tool).
- DllTest command parsing: `XacRett()` needs `-n1 -o1 -j`; `type` numbers
  are `ARCHIVETYPE_*` in `XacRett.h` (AR=5, ARC=2).
- AIN support (`ARCHIVETYPE_AIN` 64, `CAinTool`/`COpenAin` + shared
  `AinCodec` Huffman session engine): 24-byte header (`21` magic, method
  `11`-`14`, `(sum[0..21] ^ 5555)` checksum — all verified), solid
  LZ77+Huffman data stream sliced by `orig_size`, M1-compressed index,
  whole-stream checksum on the last entry (strict: mismatch fails the
  extract). M1/M2/M3 share one decode path (they differ only on encode);
  M4 is verbatim. `szMode` is `ultra`/`normal`/`fast`/`store` (user
  decision). 9/9 fixtures byte-exact vs upstream corpus (HELLO/ENG
  x M1-M4 + CODE.AIN). Multi-volume/SFX/2.2-fragments deferred.
  Reference is seb3773/AIN (`TEMP\aintest\src_ain.c`, no explicit code
  license — reference use only, never vendor; our port is clean-room).
  Samples live in TEMP (`aintest\packed_corpus_*` + `corpus_*`), not the
  repo.
- 7z support (DONE): clean-room container parser
  (`SevenZDecode.cpp`) over the vendored SDK cores (`sevenz/`,
  public domain, Pavlov; AES/SHA-256, Bcj2, Bra+Bra86, Delta,
  Ppmd7). Signature + start-header CRC + header CRC, plain and
  `kEncodedHeader`, PackInfo/UnPackInfo/SubStreamsInfo/FilesInfo,
  folder coder graph with bind pairs, one-entry folder decode cache
  for solid archives, UTF-16LE names, attributes, FILETIME, dirs,
  empty-file bit vector, zip-slip path sanitising. Coders: Copy,
  LZMA, LZMA2, Delta, BCJ/ARM/ARMT/PPC/SPARC/IA64/RISCV, BCJ2,
  PPMd7, Deflate, BZip2, **ZSTD (`04F71101`, 5-or-3 props
  `[major,minor,level,0,0]`, plain zstd frame)** and 7zAES.
  `ARCHIVETYPE_7Z` 71; registered BEFORE the LZMA/XZ providers so
  their lax `Check` cannot steal `.7z`.
  `sevenz/7zTypes.h` and `lzma/7zTypes.h` share the include guard
  `ZIP7_7Z_TYPES_H`, so the TU split is mandatory: `SevenZCore.cpp`
  = sevenz only, `SevenZDecode.cpp` = lzma+zlib+bzip2+zstd via a
  plain-byte `SevenZCore.h`.
  The two real SDK port bugs are unchanged: upstream enables SHA-NI on
  `_MSC_VER >= 1200` and AES-NI on a bare `#elif defined(_MSC_VER)`, but
  **VC6 reports _MSC_VER == 1200**, so both match and then reference
  assembly-only `*_HW` symbols (LNK2001); narrowed both to `> 1200`.
  Traps recorded in `sevenz/KI.README`: `Sha256Prepare()` once first;
  AES key schedule at `Aes()+4`, buffer `AES_NUM_IVMRK_WORDS + 3`
  words; decrypt needs `Aes_SetKey_Dec`; X86 branch lives in `Bra86.c`
  only; Delta is not self-inverse per call pair; **`IByteIn` in this
  SDK vintage is a direct-call interface (`IByteIn_Read(p)` is
  `p->Read(p)`), so a PPMd buffer descriptor cast straight to
  `IByteInPtr` gets its `buf` pointer CALLED -> 0xC0000005 under both
  /Od+/RTC1 and /O2 - embed `IByteIn` as the first member of the
  wrapper instead**; and a 7z PPMd stream has **no end marker** (the
  encoder only flushes the range coder), so requiring
  `PPMD7_SYM_END` / `IsFinishedOK` / `pos==len` rejects every valid
  archive - check only the exact output length and that the coder
  never read past the packed stream.
  Verified 25/25 fixtures byte-exact in `%TEMP%\7zfix\`: 17 from the
  real 7-Zip 26.04 CLI (lzma2, lzma, copy, bzip2, deflate, delta,
  ppmd, bcj, bcj2, aes, hdr on/off, non-solid, bigdict, mx0/mx9,
  multi-solid) + 8 py7zr-written zstd fixtures (level 1/3/19, 3-byte
  and 5-byte props, zstd+bzip2, zstd+copy, x86+zstd, arm+zstd) + the
  authentic 7-Zip 19.00+zstd archive in `fixtures/7z/7z-zstd.7z` (BCJ +
  ZSTD, `7z.exe` byte-exact vs py7zr). Five corruption negatives
  (payload byte, zstd magic, truncated pack, deep entropy bit, header
  CRC) all fail loudly and fast; a corrupt 7z is then claimed by the
  lax standalone-LZMA provider (same house behaviour as `.xz`/`.zst`)
  but fails fast without the 0xFFFFFFFF size allocation.
  7zAES needs three things that are all silent when wrong (no crash, no
  error, just a key that decrypts nothing): the KDF hashes the password
  as **UTF-16LE** (`MultiByteToWideChar(CP_ACP,...)` at the call site -
  hashing `strlen()` ANSI bytes gives a valid-looking key that opens
  nothing); the CBC decrypt works IN PLACE so the ciphertext must be
  memcpy'd out of `src[0]` into the freshly `new`ed `dst` first; and a
  7zAES payload carries **no embedded digest** - the encoder rounds the
  plaintext up to 16 with ZEROS and the header records that padded
  size, so any tail-digest check is meaningless (integrity comes from
  the entry CRCs instead). With all three fixed the key matches
  py7zr's `calculate_key` bit for bit; m93_aes.7z/"secret" and
  aes4.7z/"testpw" extract byte-exact and a wrong password fails loudly
  one stage later.
- YZ1 (`.yz1`, `ARCHIVETYPE_YZ1` 45) password support is DONE. The
  format is trivial once decoded, and the official 0.49.17 binary simply
  **cannot** open these - it faults with 0xC0000005 on both listing and
  extraction - so we deliberately FIX it. Format taken from `yzdec.c`
  (Hex-Rays) and verified byte-exactly against `yzenc.exe -p<PASSWORD>`:
  - `hdr[6]` bit 2 (`& 4`) set = payload is encrypted. `hdr[6..7]` is the
    ASCII literal "00" on a plain archive.
  - `hdr[7]` = check byte = `(strlen(pw) + sum(pw[k]^k)) & 0xFF`. `v33` is
    an **8-bit** quantity in the original; that is what makes multi-char
    passwords work, and it is the trap here (naive 32-bit arithmetic gives
    the wrong answer).
  - `hdr[0..19]` is never encrypted. `hdr[20..]` is XOR with a repeating
    4-byte key indexed by `(offset - 20) & 3`, the key being the
    big-endian bytes of `v37 = i + v34 + v99*v98` where
    `v34=v99=v98=i=len(pw)` and, per byte with `c=pw[k]`, `v36 = k ^ c`
    then `v33=(BYTE)(v33+(c^k)); v99+=v36; v98-=v36; v34*=v36; i^=v36`.
    The wider accumulators wrap at 32 bits.
  - Implemented as `YzDeriveKey`/`YzApplyPassword` in
    `yz32lib/yz32lib_v1.cpp`, called from both `LoadArchive` call sites.
    It uses the `MessINPUT` hook the engine already declared but never
    called, so no new plumbing: extraction reaches `CTool::GetPassword()`
    (so `-p<pw>` works and headless runs do not hang), while
    `COpenYz1::CYzEv::MessINPUT` returns the password that came in on
    the command line (and "" when there is none) so **listing never
    prompts**, and a password archive lists as 0 members unless the
    password was given with -p.
  - **The password is asked exactly ONCE per extraction.**
    `yzFileDecode::DecodeFile` parses the header and then extracts, and each
    step runs its own `LoadArchive` -> `YzApplyPassword`, so an unguarded
    hook prompts TWICE (measured with an instrumented
    `CTool::GetPassword`: 2 calls on success, 1 on a wrong password - the
    wrong case already aborted on the header parse). Both loads share one
    `V2Bridge` (it is the `yzFileEv` they are both constructed with), so
    `V2Bridge::MessINPUT` caches a non-empty password for the session.
    An EMPTY result is deliberately NOT cached: the listing event returns
    `""` and must keep asking. Measured after: 1 call, 1 call.
  - A wrong/absent password fails with -1 at the check byte rather than
    decoding to garbage. Official `yzdec.exe` instead accepts a wrong
    password and emits a garbage name and negative size
    (`TestFile(1/1):  (-318767104 byte)`) before failing on `fopen`.
  - **Also fixed a pre-existing crash that hit EVERY successful YZ1
    extraction**, with or without a password: the engine calls
    `GaugeSetOutputValue(i+1)`, so `gauge_WriteInfo`'s `no` is 1-based, but
    the body indexed `m_file_name_tbl[no]` directly - one past the end for
    the last member. The garbage `std::string`'s `c_str()` reached
    `kiutil::StrMatch` and faulted (+0x2c into that function, i.e.
    `mov dl,byte ptr [ecx]`). It now uses the `yzFileStat&` the bridge
    already builds from the correct 0-based index. Official does not have
    this bug. Worth remembering: it was hiding because the YZ1 extraction
    checks compared content and ignored the harness exit code.
  - Verified: 3-member archives (text/binary/70k) plain and passworded,
    8 single-member password variants (case, punctuation, digits, 21
    chars, 1 char), 4 negatives (wrong/empty/case-mangled/absent) all
    clean with no crash, hang or partial output, and the `yzenc.yz1`
    workarea sample (password `yzenc`) extracting `yzenc.txt` byte-exact.
    Every member also matches `yzdec.exe`. Re-checked on the VC4 build.
  - Reference is the shipped `yzenc.exe`/`yzdec.exe` plus `yzdec.c` /
    `yzdec.lst` in the workarea root - never vendored.
  - **Re-synced 2026-10-24** from the `yz32lib/` tree in the workarea
    root, which is the other recon project's rewrite of the SDK (it
    targets the ORIGINAL vendor header, so only the decoder *behaviour*
    was taken, never its files).  Two real decoder gaps came out of
    comparing the two implementations over the 176 `.yz1` files in the
    workarea (their `sdktest.exe` is an independent decoder, and
    `yzdec.exe` 1.05a is the oracle):
    - **an archive whose members are ALL empty was rejected outright.**
      `CYz1Tool::Check` demanded `all_size > head_size`, so `yzenc`'s
      `total == head_size` case never even routed to the provider and
      extracted nothing.  `yzdec.exe` writes the empty files.  The test
      is `all_size >= head_size` now (and the file count's third byte
      was read from `head[16]` instead of `head[18]` - a typo that only
      bites a count >= 65536).
    - **a declared `all_size` larger than the members is tolerated by
      both `yzdec.exe` and their SDK** (a mutated header still extracts
      its members).  `YZDecodeImage` now sizes the image by
      `head_size + sum(sizes)` and only requires the members to fit
      inside `all_size`; equality is no longer demanded.  Measured on
      `%TEMP%\opencode\yzbighdr\big.yz1` (all_size says 512 MB, the
      members are 2x1000 bytes): identical output to `yzdec.exe`.
    - Verified: 176 archives, our DLL vs their SDK, 0 differ (7 differed
      before); the 6 key cases (empty, 100 empty, mixed, big, alice,
      yzenc/yzencpw) match `yzdec.exe` file for file.  Two authentic
      `yzenc.exe` 1.05a fixtures were added for this:
      `fixtures/yz1/yzenc-empty.yz1` (2 empty members) and
      `fixtures/yz1/yzenc-mixed.yz1` (5 byte member + 2 empty ones, one
      in a subdirectory).
    - **Not taken, on purpose**: `YZ_MsgTbl.*` (a different message table;
      ours is the small original one), the `pub-` password convention
      (`pub-xxxxxxxx-xx` carries the 4 key bytes and the check byte
      directly - that is a cracker/tooling aid, not a format feature, and
      it would make `-p` ambiguous), the streaming `StreamDecoder` and the
      whole-file API split (architecture, no behaviour gain - their SDK
      reads the file into memory too), the encoder, and their path
      handling: `normalize_path` only maps `/` to `\` and does NOT strip
      `..`, while our `CleanRelName` does (so a hostile member name
      cannot escape the output directory here).
- YZ1 (`.yz1`, `ARCHIVETYPE_YZ1` 45, `Yz1Tool` + `COpenYz1` over
  `yz32lib`) listing was silently broken: the listing constructor
  `yzFileDecode(InEv&, yzFileEv*, const char*)` only REMEMBERS the archive
  path - it never opens the file or reads the header - so
  `dec_file_count` stayed 0 and every `.yz1` listed as empty while the
  official binary listed its members. Extraction always worked, because
  `CYz1Tool::Extract` calls `DecodeFile(0)`; the listing path is now
  `YzFile_DecodeHeader(COpenYz1::szArcFileName)` (the call that is what
  actually fills `dec_file_count`). `alice.yz1` now lists 1 member at
  152089 bytes and extracts byte-identical to the official binary.
  Trap worth keeping: `dec.DecodeFile(0)` is NOT a substitute here -
  it is the v1 entry point and leaves `dec_file_count` at 0, and
  `m_arc_name` is private anyway.
- Known gaps: `OpenDummy` has no live listing path (`COpenCompactC`
  lists since 2026-10-26: one member, the `getOriginalName` output
  name, `orig=0` like PackZ -- the format stores no size, so there
  is nothing to resolve; `fixtures/compact/LICENCE.txt.C` lists as
  `LICENCE.txt` and extracts to the 18340-byte `LICENCE`).
  (The GCA formats older than `GCAX`/`GCA3` are decoded since the
  2026-10-24 SDK re-sync - see the GCA section.)
- **8.3 fallback for file systems with no long names** (Win32s on
  Windows 3.1, Win95 with `lfn=off`). Reported symptom: the VC4 build on
  Win32s returns **0x8013 `ERROR_CANNOT_WRITE`** for any archive with a
  member whose name does not fit 8.3 - `fopen("...","wb")` simply fails,
  the provider returns false, and `XacRett.cpp:1129` maps that to 0x8013.
  That is an OS limit, not a bug (the official binary fails the same way),
  so the fix is deliberate divergence: `kiutil::longNameOK()` +
  `kiutil::pathMake83()` in `kiutil.cpp` mangle such names the way the
  era's short-name generators did (`LongFileName.txt` -> `LongFi~1.txt`,
  `short.LONGEXTENSION` -> `short.LON`, `CON.txt` -> `CON~1.txt`,
  DBCS-aware, base 6 chars + `~N` with N counted up from 1 and the last
  component probed against the disk).
  Design points that matter:
  - **the probe is lazy**: `XACRETT_8DOT3` unset, `p83need()` decides from
    the string alone whether anything needs mangling, and only then is
    `longNameOK()` asked (it creates+deletes `XacRettLongNameProbe.tmp` in
    the CWD, i.e. the output dir, once per process). On any system with
    long names there is no probe, no rename and no extra syscall - proven
    by a base-vs-new DLL diff on the whole regression set.
    `XACRETT_8DOT3=1` forces the mangling on and is how the fallback is
    tested on a machine that does have long names.
  - **the probe re-opens the file it just created.** Create-only is not
    enough: a 16 bit file system driver can accept the create and then
    keep the file under some mangled name, which would make the probe
    answer "long names work" when they do not. `OPEN_EXISTING` on the
    same name is the check that cannot lie that way - and neither can
    a driver that truncates *consistently* (create and re-open both
    succeed on the truncated name), so the probe also reads the name
    back with `FindFirstFile` and requires it to match: only the exact
    long name counts as long-name support.
  - **the probe is DIFFERENTIAL, and the error code is never read.**
    Do not go back to deciding from `GetLastError`: the whole point of
    the four "cannot tell" codes (ACCESS_DENIED / SHARING_VIOLATION /
    WRITE_PROTECT / DISK_FULL) was to protect a read-only output dir
    from renaming, but a 16 bit FAT driver is free to report a
    too-long name as any of them, and every such code has to answer
    "long names are fine" - so the fallback silently switched itself
    back off on exactly the platform that needs it. Reported as
    "only 8.3 names extract" on `aida64.7z`. Instead: create the long
    probe name; if that is refused, create a SHORT 8.3 control name
    (`XPRB~1.TMP`) in the same directory - if the control lands, the
    directory is writable and only the name was refused, so mangle.
    Both failing still means "cannot write here at all", which keeps
    the old read-only behaviour for free. Proven with
    `proveprobe.py`: a directory squatting the long probe name (so
    CreateFile on it fails for a reason unrelated to LFN) makes
    `aida64.exe.manifest` -> `aida64~1.man` and `kerneld.ia64` ->
    `kerneld.ia6`; the pre-fix DLL keeps both long and drops the
    other 50. `probereadonly.py` covers case C with an ACL.
  - **intermediate path components are mangled from the string only**,
    never probed. Probing them would split one archive across two
    directories: the first member creates `LONGDI~1`, the second sees
    `LONGDI~1` taken and picks `~2`.
  - `pathMake` now creates its directories AFTER `pathMake83`, otherwise
    the unmangled directory name is what gets created and the mangled file
    has nowhere to go. Same for `-j`, which still runs last.
  - Call sites: `pathMake` covers ~45 providers. The 12 single-file tools
    that build the name themselves (AtoB, Bel, Blz, Bz2, CompactC,
    CompressZ, Frz, Gz, Jam, Mime, Packz, UnixDecoder, and the
    COMPRESS.EXE provider) get an explicit `kiutil::pathMake83()` before
    their `fopen`; the derived-name branch
    matters there because `.gz`->`""` etc. still leaves things like
    `LONGNAME.DATA.ungzip`, which is not 8.3 either.
  - **RAR**: `CRar3Tool` (unrar 7.3.3) IS the registered provider -
    `XacRett.cpp:20` defines `RAR_3X`, so the `#ifndef RAR_3X` branch
    that registers `CRarTool` (RarTool.cpp, the in-house reader) is
    never taken; RarTool.cpp is compiled but dead. So every RAR
    extract goes through `pathMake` + `RARProcessFile`, and the
    mangled name did reach unrar - `pathMake` rewrites `hdr.FileName`
    in place - but that was implicit, so `Rar3Tool::Extract` now
    passes the returned `name` to `RARProcessFile` explicitly. That
    also fixes a crash on the same lines: `fclose(out)` ran BEFORE
    the `if(out)` NULL test, so any `fopen` failure (which is
    exactly what happens on Win32s) was `fclose(NULL)`.
    Trap: a member called `CON.txt` (any device name) still breaks
    the RAR chain on a modern OS - `fopen` succeeds and writes to
    the device, and every later member is then skipped. Under the
    8.3 fallback the name becomes `CON~1.txt` and the chain holds.
  - **YZ1 and GCA are now covered too** (DMG is the last holdout).
    YZ1 builds its own output path in `yz32lib` (`yzDecHead::FileWrite`
    plus two sites in `yz32lib_v1.cpp`): each does
    `MakePathForFile(out)` then `fopen(out,"wb")`, so the fix is one
    `kiutil::pathMake83(out);` **immediately before** `MakePathForFile`
    -- mangle first or the unmangled directory names get created and the
    mangled file has nowhere to go.  GCA builds a `std::string` in
    `GcaSDK/gca_api.cpp:gcaWriteOne`; the call goes after the `/`->`\`
    conversion and before the `mkdir -p`, and the mangled string is
    assigned back with `out.assign(tmp83)` (`assign`, not a
    `std::string(buf,n)` temporary, which is a most-vexing-parse on VC6)
    so the later `fopen`/`CreateFileA`/`SetFileAttributesA` all use the
    mangled name.  Both files already pull `<windows.h>`, so the added
    `#include "../kiutil.h"` needs nothing else.
  - YZ1/GCA 8.3 verified with fresh fixtures built by the period tools
    (`yzenc.exe` takes a FOLDER, `gcac.exe a <arc> <folder>`), both over
    the same tree (`OK.TXT`, `LongFileName.txt`, `LongFileName2.txt`,
    `short.LONGEXTENSION`, `with space.txt`, `A.B.C`, and two nested
    long dirs).  Forced runs give 8/8 files, every path component legal
    8.3 (`LongFi~1.txt`/`LongFi~2.txt`, `short.LON`, `A_B~1.C`, and the
    directory `dir with long name` -> `dir wi~1`), contents identical to
    the baseline run, and the member paths are reproduced verbatim when
    the fallback is off.  All 20 pre-existing GCA fixtures re-extract
    identically with the fallback forced on, and the password-protected
    `yzenc.yz1` (`yzenc`) is byte-identical both ways.  VC4 and VC6 agree
    on both name and bytes.
  - **The fallback can write MORE than the baseline, and that is the
    point**: three GCA fixtures (`b_none/b_norm/b_solid.gca`, 306 members)
    contain one DBCS-named member whose name has no legal Win32 path, so
    the plain run drops it (305 files) while the forced run materialises
    it as `_____y~1.txt` (306).  A regression harness must therefore
    assert the forced run is a SUPERSET, never that it is equal.
  - **DMG was never actually a gap** -- the note above was wrong.
    `DmgTool.cpp:548` already calls `kiutil::pathMake( outname )` before
    its `fopen`, and there is no conditional compilation anywhere in that
    file, so the fallback applies.  `OpenDmg.cpp` writes only to a
    `GetTempFileName` name (`XacXXXX.tmp`), which is 8.3-legal by
    construction.  An audit of every `fopen(...,"wb")` /
    `CreateFile(...CREATE_ALWAYS)` in the tree now leaves nothing
    uncovered: 70 write sites, all either guarded or machine-named.
  - **`pathMake` passed the WRONG pointer to the 8.3 helper, and it cost
    real data.**  It advanced `st` past the drive, then called
    `pathMake83( st )` -- so the collision probe inside
    `pathMake83`->`p83fit`->`p83taken` was a `GetFileAttributes` on a
    *drive-relative* `prefix+candidate`, which resolves against the CWD
    and fails with ERROR_PATH_NOT_FOUND.  A candidate therefore always
    looked free.  With `-j` (which flattens to a bare basename) two
    members whose mangled names collide silently overwrite each other:
    `long83.sqx` yielded 6 files for 7 members, with `LongFi~1.txt`
    holding the *second* member.  Fixed by passing the full path
    (`pathMake83( path )`); `pathMake83` keeps a leading `X:` intact and
    rewrites in place, so `st` stays valid for the directory loop and for
    the callers that use the returned pointer.  Behaviour where long
    names work is unchanged (`longNameOK()` short-circuits all
    mangling), proven by a baseline-vs-fixed A/B: `runnewmatrix.py`
    output is byte-identical, ARC 18/18 MATCH, SQX matrix still 202, and
    the forced-8.3 harness goes from SQX 6/7 to 7/7.
  - Verified on Windows (VC6 and VC4 DLLs behave identically): a
    long-name ZIP (`OK.TXT`, `LongFileName.txt`, `LongFileName2.txt`,
    `short.LONGEXTENSION`, `CON.txt`, `with space.txt`,
    `dir with long name/nested file.txt`,
    `dir with long name/deeper/deep file here.bin`, `A.B.C`, a DBCS name)
    extracts 10/10 rc=0 under `XACRETT_8DOT3=1` with every component a
    legal 8.3 name and the bytes unchanged; the same archive without the
    variable is byte-for-byte the old behaviour; a second run into the
    same directory bumps `~N` instead of overwriting; `-j` still
    flattens. `tar.gz` gives `a very~1/deeper~1/leaf.dat`. RAR needs a
    hand-built fixture (no RAR writer is available): a store-only
    RAR 4.x written from the layout in `unrar/arcread.cpp` plus
    `RarTool.h`, and the authentic `GPLv2-rar4.rar` with its member
    name rewritten (NameSize/HeadSize/head CRC recomputed; the head
    CRC is the LOW 16 bits of a PLAIN crc32 over header[2:], NOT
    inverted - getting that wrong makes unrar list the archive but
    extract nothing from it, which is how it was found). Both give
    8/8 rc=0 with byte-identical content under `XACRETT_8DOT3=1`
    (`LONGNA~1.txt`, `dir wi~1/deeper/deep f~1.bin`). 7z was checked the
    same way and needs no special case (SevenZTool goes through
    pathMake like everything else): py7zr-written fixtures with long
    names, nested long dirs, empty files, solid folders, 8/3 boundary
    names, plus all 25 authentic fixtures under `XACRETT_8DOT3=1` -
    30 trees / 166 files, zero names outside 8.3 in every forced run
    (and the 13 long names all appear in the *unforced* control runs,
    which is the point). Regressions:
    ARC 18/18 MATCH, 7z 25 fixtures OK (118/157 members, the documented
    baseline), ZIP matrix and the 33-case sweep identical to a DLL built
    from the pre-change tree (the 6 zstd-sandwich failures in
    `runnewmatrix.py` are stale TEMP expectations, present before too).
- JCALG1 (`.jc1`, `ARCHIVETYPE_JC1` 59, `Jc1Tool` + the clean-room
  `jcalg1lib/jcalg1.cpp` decompressor) is now correct. Two bugs had been
  hiding in it and BOTH were silent:
  - **the 10-byte block header was read at the wrong offsets.** The real
    layout is `+0 WORD 'J','C'` / `+2 DWORD uncompressed size` /
    `+6 DWORD checksum` / `+10 bitstream`. The port checked the signature
    at +8 and read the size at +4, so `JCALG1_GetUncompressedSizeOf...`
    returned 0, `CJc1Tool::Check()` failed and the file was misrouted to
    the much laxer standalone-LZMA provider (`jcalg1_test.jc1` listed as
    `jcalg1_test.jc1.unlzma` with orig=0xFFFFFFFF). Authority is
    `JCALG1_gusocb.asm` ("cmp word ptr [eax],'CJ' / mov eax,[eax+2]")
    plus `CompressedData.cpp`, which starts its bit reader at
    `pSource+10`. Note the revision note says the signature is 'JC' while
    the asm compares 'CJ' - the FILE is 'JC', and the size DWORD is at
    +2 either way.
  - **`CopyMatch` never advanced the output pointer.** It pushed bytes
    into a private 64K history ring and threw them away, so every phrase
    match produced ZERO bytes: 53248 came out as 12168. The reference
    uses the destination buffer itself as the history
    (`TransferMatch`: `s = p - MatchOffset`), which is also what lets
    JCALG1 support 4K..1M windows - a 64K ring silently truncates any
    stream compressed with a bigger window. The port now writes through
    the output pointer, with a `SafeDist` clamp so a corrupt stream can
    never read before the destination, and a hard stop at the size in
    the header.
  Reference is jeremycollake/jcalg1 (r5.32) - TEMP only, NEVER vendored:
  `jcalg1_static.lib` is MASM and the repo ships both the lib and
  `jcalg1_test.exe`, which makes it a perfect oracle. `%TEMP%\jc1fix\`
  holds 20 fixtures built with it at window levels 1/5/6/9 (4K..1M) over
  exe/dll/text/zeros/1-byte inputs; all 20 extract byte-exact, and
  `jcalg1_test.jc1` is byte-identical to both the official DLL and the
  reference `jcalg1_test.exe`. Five corruption negatives (truncated, bad
  signature, mangled size field, 0x7FFFFFFF size field, flipped payload
  bit) produce no hang and no crash. The reference compressor REFUSES
  incompressible input (random data), so there is no such fixture.
- SQX method 6 (`SQX_C1_EX_NORMAL`, on-disk `0x06` = `text(PPMd)`, fmt 2.0
  only) is DONE (`SqxPpmd.h/.cpp` + dispatch in `ExtractArcFile`, session
  reset per archive from `CSqxTool::Extract`). PPMd variant I over the SQX
  carryless range coder, driven through the tree's vendored `ppmd8/` model
  core (same 7-Zip lineage the reference was ported from); only the SQX
  front end (word-swapped bit reader, TOP/BOT range layer, cont/order/mem
  header) and the symbol loop live here, mirrored against our core's model
  API (`Update1/Update1_0/Update2/UpdateModel/MakeEscFreq`). Reference is
  seb3773/Squeez-c (`TEMP\sqxref`, MIT - reference use only, never
  vendored). Two transliteration traps, both caught before they ever ran:
  the escape-miss tail masks only the counted `low_states` window
  (masking the whole context undercounts later orders and diverges), and
  the escape-hit walk is a plain subtract over the pre-filtered list (no
  mask check). `Ppmd8_UpdateModel` is global in `ppmd8.c` but absent from
  `ppmd8.h`, so it is declared in `SqxPpmd.cpp` (link fails loudly if it
  ever goes away). `szMode` is unset (matches official, which yields
  nothing here). The old "no method-6-specific decode path" note is
  retired; the `SQX_EX_FILE_HEAD` trap stands (`ReadNextArcFHDR()` only
  uses it with `SQX_FILE64_FLAG`, i.e. the >4GB extension sharing
  `cHeadType == SQX_FILE_HEAD_ID` - reading it as "the method-6 header"
  gives the wrong name/size offsets).
  Verified: `2.sqx` byte-exact; full `packed_corpus` pass 135 members
  byte-exact incl. every method-6 member (hello/eng/code/nested, fmt 2.0),
  all v1.1 LZ and all stored; 12/12 generated fixtures (orders
  2/4/6/8/12/16, mems 1/4/32 incl. 1 MB arena recycle, 637 KB rescale
  workout, solid two-file session persistence, binary input, all
  CRC-exact); VC4 DLL byte-identical on `2.sqx` + 45 KB `code.c`.
  Corruption negatives (truncations, payload bit flips, garbage/empty,
  damaged archive) all fail loudly in <0.1 s, none hang or crash.
  Format facts worth keeping: the header file CRC is standard CRC32
  WITHOUT the final xor (the harness must expect the std CRC of the
  reference bytes, not the header value); `sqx.exe create` emits method 6
  only as fmt 2.0; `cont=1` (solid continuation) comes only from the
  oracle `sqc`, never from `sqx.exe create` - every obtainable stream has
  cont=0, so the 3-line cont path (refuse without a live model, else
  continue) mirrors the reference but is untested. The other gap
  noted here -- fmt-2.0 LZ methods 1-4 failing -- is now FIXED; see
  the "SQX format-2.0 LZ" section below. Method 7 Ultra is DONE
  too; see the "SQX method 7 (Ultra)" section below.
  Plumbing fixes this required (both pre-existing, both hit every SQX
  harness run with `-j` + absolute outdir, proven by the whole matrix):
  `CSqxTool::Extract` now uses `pathMake`'s adjusted pointer (house
  pattern, cf. `ZipTool`) - ignoring it left a `"C:\name"` stub that
  `CreateFile` refuses with ACCESS_DENIED - gated on `-j` and never for
  UNC, so all previously-working paths are byte-identical; and
  `os_create_ouput_file` skips dir creation for an empty dir (bare
  basename = CWD, which `MeltArchive` already chdir'd to).
  Harness trap: `dlltest` checks `outdir\member`, but `-j` flattens
  subdir members to `outdir\basename` - compare the flattened path.
  TEMP-side trap fixed along the way: `vc4check.py:objname()` stripped 2
  chars (`[:-2]`), naming every `.cpp` object `X.c.obj`; those strays
  share `%TEMP%\vc4build\obj` with nmake and the link glob eats both
  copies (LNK2005). Strip the real extension instead.
- ACE unpacker (`CAceTool`, UNACE v1.2b lineage) handles STORE + LZ1
  (`TYPE 0/1`); ACE 2.0 blocked mode (`TYPE 2`) is decoded by the
  clean-room `AceBlock` engine (bitstream/Huffman/LZ77 core + EXE/DELTA/
  SOUND/PIC inverse filters, solid-dictionary support, per-member CRC
  verify with delete-on-mismatch). 9/9 authentic WinACE samples verify
  (`testdata/winace`: stored/m1 byte-exact incl. HELLO.TXT vs corpus,
  m2-plain cross-validated vs the m1 member with identical header CRC,
  EXE/DELTA/SOUND/PIC by header-CRC32 match). Encrypted members are
  refused up front (`ACE_PASSW`); multi-volume gates on vol 0.
  Reference is seb3773/ace-c (`TEMP\aceref`, BSD — reference use only,
  never vendor; our port is clean-room). LZ1↔blocked cross-registration
  for mixed-solid archives is skipped (no sample; stored→blocked is
  registered).

## Win64 (AMD64) build -- MSVC 2003 SDK toolset

`src-0.49.17/Makefile.win64` builds the whole DLL for Win64: 269
`XacRett.dsp` units plus the 49 vendored UnRAR units, into
`%TEMP%\x64build` by default.  `nmake -f Makefile.win64` does everything
(objects, resource, `UnRAR.lib`, DLL); `clean` and `link` work as in
`Makefile.vc4`.  The architecture is selected with `ARCH=amd64` (the
default) or `ARCH=ia64`; the SDK specific parts of the build (the /GS
cookie library, the wchar_t option and the intrin.h shim) are isolated
in `SECLIB`, `ZCHAR` and `COMPATFLAG`, all of which can be given on the
command line for a different toolset.  The x86 builds are untouched:
they never see `x64compat/` or the widened guards below, and every
Win64-specific code change is either inside `#ifdef _WIN64` or a guard
whose numeric bound was moved past 1400 (VC6 is 1200 and VC4 is 1000,
so both keep the branch they had).  `src-0.49.17/Makefile.x64` is an
untracked alias of the same makefile that the local build batch uses;
regenerate both with TEMP `opencode/genmakewin64.py` when sources are
added (never re-run `genmakevc4.py`, see the lzip note).

**Toolchain, three traps, all measured:**

- `C:\AMD64sdk\bin\Win64` cannot run at all: its `c1xx.dll` needs
  `MSVCP70.dll`, which the package does not ship.  `bin\Win64-03sp1`
  (CL 14.00.40310.41) is complete and is the compiler used here; put it
  first on `PATH` after `SetWin64.Bat`.
- **`SetWin64.Bat` points `LIB` at the wrong CRT.**  `Lib\Win64` is the
  Beta-1 x64 CRT and mangles C++ names the OLD way (`??2@YAPAXI@Z`,
  `??0_Lockit@std@@QAE@XZ`), so every C++ symbol fails to resolve against
  objects from the 03sp1 compiler -- the link reports dozens of
  `unresolved external operator new(unsigned __int64)` / `_Lockit`.
  `Lib\Win64-03sp1` matches that compiler and must come first:
  `set LIB=C:\AMD64sdk\Lib\Win64-03sp1;C:\AMD64sdk\Lib\Win64`.
  A one-line C++ test program reproduces it, so it is the environment,
  not the tree.
- For the 2003 Platform SDK toolset the link line needs
`bufferoverflowu.lib` (also in `Lib\Win64-03sp1`):
  that is where this SDK keeps `__security_cookie` /
  `__security_check_cookie`, which `/GS` (on by default) expects.
  `libcmt.lib libcpmt.lib oldnames.lib` are named explicitly as well.
  The AMD64 razzle compiler needs neither that library nor
  `/Zc:wchar_t-`, so `SECLIB` and `ZCHAR` are commented out in the
  makefile by default.  A 2003 SDK build has to put them back on
  the command line: `nmake -f Makefile.win64
  "ZCHAR=/Zc:wchar_t-" SECLIB=bufferoverflowu.lib` (the quotes around
  `ZCHAR` matter: NMAKE otherwise reads `/Z` as its own option).
- The SDK ships **no `dumpbin.exe`**, and VC6's cannot read x64 objects
  (`LNK4048: Invalid format file`), so use TEMP `opencode/peinfo.py` to
  check machine type, exports and the version resource.

**Vendored guard widening.**  CL 14.00 is `_MSC_VER` 1400: it still has
no C++11, no C99 variadic macros, no `_O_U16TEXT`, no `<intrin.h>`.
61 guards in 25 files moved from `_MSC_VER < 1300` / `< 1400` to
`< 1500` (unrar 55, zstd 5, sevenz 1).  Two rules came out of doing it:

- **Widen only the language/CRT-feature guards, never an SDK-declaration
  shim.**  `unrar/os.hpp`'s `typedef ULONG DWORD_PTR` (for VC6, whose
  SDK has no `basetsd.h`) had to stay at `< 1300`: 1400's SDK does have
  it and widening is `C2371 redefinition`.  This is the tell that
  separates the two families.
- `unrar/consio.cpp`'s `_O_U16TEXT` guard moved from `>= 1400` to
  `>= 1500` for the same reason in the other direction (1400 has no
  `_O_U16TEXT`).

**IA64.**  The tree has one 64 bit guard in `Tool.h` that used to
test `_WIN64` only: the progress dialog stores its object pointer
in the window user data, and `SetWindowLong`/`GWL_USERDATA` are
32 bits wide on both 64 bit targets, so the guard is now
`defined(_WIN64) || defined(_M_IA64)`.  Everything else is
already pointer sized (`ULONG_PTR`, `WPARAM`, `LPARAM`, the
`gmtime32`/`localtime32` path).  The IA64 build could not be
tested here (no IA64 toolchain is installed): it needs the IA64
edition of the compiler, `ARCH=ia64` and the SDK specific
variables of the makefile (SECLIB, ZCHAR, COMPATFLAG) set to
whatever that toolset wants -- the defaults are the ones of the
VC6 era, which has no /GS and no /Zc:wchar_t.  `x64compat/intrin.h`
is AMD64 only and is not on the include path for IA64, so a
toolset whose compiler is 14.00 needs the SDK intrin.h instead.

`sevenz/Aes.c` (`_MSC_VER > 1200` -> `> 1500`) and `sevenz/Sha256.c`
(`Z7_MSC_VER_ORIGINAL > 1200` -> `> 1500`) had to be narrowed: the NI
paths reference `AesCbc_Decode_HW` / `Sha256_UpdateBlocks_HW`, which is
assembly this tree does not vendor, so 1400 has to take the C path.
`x64compat/intrin.h` is a declaration-only shim for `_BitScanForward/
Reverse[64]`, `__cpuid`, `__cpuidex`, `__readgsqword` (zstd's
`common/compiler.h` includes `<intrin.h>` for `_MSC_VER >= 1400`, and
that header is missing from the 2003 SDK CRT).  The UnRAR units also need
`/Zc:wchar_t-`, because the 2003 SDK's `ComDef.h` assumes `wchar_t` is
`unsigned short`, which is also the path `unrar/vc6compat/stdint.h`
already provides for VC6.

**Own-code x64 fixes -- five real pointer bugs, all loud once you hit
them:**

- `localtime((long*)&dword)` / `gmtime((long*)&dword)`: `time_t` is 64
  bits on Win64 while archives store 32, so the value goes through a
  `time_t` first -- `kiutil::gmtime32` / `kiutil::localtime32` (8 call
  sites in 7 files).  `c_ftime`-style casts write 8 bytes into a 4-byte
  source otherwise.
- `GWL_USERDATA` is 32 bits: storing the progress dialog's object pointer
  there truncated it.  `Tool.h` now has `XR_SET_USERDATA` /
  `XR_GET_USERDATA`, which use `SetWindowLongPtr`/`GWLP_USERDATA` under
  `_WIN64` and the old calls on x86.
- `ARCHIVERPROC`'s third parameter was `UINT`, but it carries the
  progress window's `DLGPROC`; it is `WPARAM` now (on x86 `WPARAM` *is*
  `UINT`, so nothing changes there).
- `CGca::SetUser`/`GetUser` took a `DWORD`, so `(DWORD)this` came back
  truncated -- a real x64 crash.  `ULONG_PTR` now (`GcaSDK.h`,
  `GcaTool.cpp`).  On x86 `ULONG_PTR` is `DWORD`.
- the UnRAR callbacks: `dll.hpp` declares
  `int (CALLBACK *UNRARCALLBACK)(UINT, LPARAM, LPARAM, LPARAM)`, so
  `unrar_callback` (`Rar3Tool.cpp/.h`) and `rar5_callback`
  (`OpenArchive/OpenRar.cpp`) take `LPARAM` and `this` is passed as
  `(LPARAM)this`.  The password buffer arrives in `p1`, so `LONG` would
  truncate it.
- `strcmpi` -> `stricmp` in `JakTool.cpp` / `OpenJak.cpp`: the 2003 SDK
  CRT has `_stricmp` but not `_strcmpi`, and `OLDNAMES.lib(strcmpi.obj)`
  is unresolvable there.

**Shift-JIS: literals are code-page independent, comments are not.**
CL 14.00 decodes narrow string literals with the host's ANSI code page,
so on a cp950 machine `"  \x81\x9b  "` compiled to `20 20 3F 3F 20 20`
while `"Ace \x93W\x8aJ"` survived (valid cp950); VC6 passes
everything through.  That was not cosmetic: **`FishTool.cpp`'s
`fish[]`/`nish[]` byte tables** (64 SJIS pairs each -- the whole SJIS
layer of the Fish decoder) came out as `3F 3F 3F ...` in the x64 build,
and so did the Japanese twin of the BinHex header line.
`#pragma setlocale("japanese")` was measured and **rejected**: it makes
the compiler decode the source as 932 but still encodes to the machine
code page, turning `93 57 8A 4A` into `F8 9A 3F`, i.e. mangling
literals that used to survive.

So the literals are gone instead (TEMP `opencode/sjislit.py`):

- the 141 **tool identity strings** are English now -- `"Ace
  Extract"`, `"Jack Join"`, `"Ascii to Binary Convert"`.  Both sides
  of the pair were rewritten: the `CTool("...")` in each `XxxTool.h`
  and the `ArcNameToNum` comparison in `XacRett.cpp`.  That string is
  an INTERNAL key (only `ArcNameToNum` reads it, no export returns a
  name), so nothing user visible changed and all 399 fixture types are
  identical before and after.  `Rar Extract` is deliberately
  duplicated by the dead `CRarTool` in `RarTool.h`; both map to the
  same type.
- every other high-bit literal is written with `\xNN` escapes, which
  the compiler passes through: the fish/nish tables, the two BinHex
  header match strings (the ASCII line has a Japanese twin), and the
  JAK/REZ `szMode` marks (`"  \x81\x9b  "` = the circle).  An escape
  followed by a hex digit is split as `""` (`"\x83""C"`), otherwise
  `\x83C` would be one over-long escape.

Verified: the `fish[]`/`nish[]` bytes in `FishTool.obj` (VC6) and
`FishTool_cpp.obj` (x64) are identical to each other AND to the
pre-change VC6 table (including the `83 5C` pair, which used to rely
on an invalid escape being passed through); **0 high-bit literals
remain anywhere in the tree**, vendored trees included, and there are
no high-bit char constants or wide literals either; the comments are
still Shift-JIS and untouched (audited by blanking every literal and
comparing the remaining bytes in all 63 files); the x86/x64 A/B is now
**372/372 with zero differences**; VC4 compiles every touched unit;
both full builds are 0 FAIL.

**Verified**: 250/250 `XacRett.dsp` units and 49/49 UnRAR units compile
for AMD64.  The DLL is 1582080 bytes, machine AMD64, has the same 11
exports **with the same ordinals** as the x86 build and the official
binary, `FileVersion 0.49.17`, and imports KERNEL32 145 / USER32 35 /
ADVAPI32 3 -- no new DLL dependency, the only name changes being
`GetWindowLongA`/`SetWindowLongA` -> `...PtrA` plus the x64 CRT's own
imports.  A/B harness `%TEMP%\opencode\x64ab.py` runs both DLLs over a
fixture tree and compares the listing text and the extracted trees by
sha256 (`x64ab.py <root>`): over `fixtures/` **370 archives identical**
of the 372 that both open (27 more are skipped: neither DLL opens them,
e.g. the LZH expected-output texts), over the TEMP corpora (7z 25,
zip methods, lzma/xz/zst/tar/cpio/aes/ain/jc1) **158 more identical**.
The 2 that used to differ (`JAK` `LICENCE1/2.jak`, whose `szMode` is
a SJIS label) were fixed by the literal rewrite below: the sweep is
clean now, **372/372 with zero differences**.

Two harness rules, both learned the hard way: every call passes
`-p...`, so an encrypted fixture fails loudly on both sides instead of
opening the password dialog (a headless run that reaches it HANGS, and
a hung child needs `taskkill /T`, not `TerminateProcess`); and the
cases must run SERIALLY or at least be re-checked serially -- the
tar/cpio delegation providers decode through a FIXED temporary file
name, so two cases in parallel delete each other's temp and report a
spurious routing difference (`arch.tar.xz` as type 65 vs 67, a tar
member list instead of a single member, and so on).  All 10 such
"failures" reproduced as `ok` when rerun one at a time
(`x64ab_serial.py <files...>`).

VC4 still compiles every touched unit (16 dsp units, 49 unrar
units, `sevenz/Aes.c`, `sevenz/Sha256.c`), and the x86 full build
stays at 0 FAIL with the same 11 exports and the same import set.

Five traps worth keeping:

- **`cmd /c "prog.exe & echo RC=%errorlevel%"` does not report the
  program's exit code.**  `%errorlevel%` is expanded when the line is
  parsed, i.e. before `prog.exe` runs, so it echoes whatever the code
  was on entry -- usually 0, which reads as a pass.  Run the program
  and read `$LASTEXITCODE` (PowerShell) or put `%ERRORLEVEL%` on a
  line of its own.  The same session produced a false "RC=0" this way
  for a binary that actually exits 1.
- **A test `.exe` is not rebuilt when only its linked `.obj` is.**
  `SitxPpmdTest_vc4.exe` (15:04) still contained the pre-fix
  `SitxPpmd_vc4.obj` that was rebuilt at 15:35, and faulted with
  0xC0000005; the relinked `SitxPpmdTestNew_vc4.exe` passed.  Compare
  the exe timestamp against the objects it links, not just the source.
- **`Makefile.x64` (like every nmake here) tracks timestamps only.**
  After changing a *flag* (`/FI`, `/D`, `/Zc:`) or a header, delete
  `$(OUTDIR)\obj` and `$(OUTDIR)\unrar` or the old objects are silently
  reused -- a stale `OpenJak.obj` kept the non-SJIS literals through two
  rebuilds while the pragma was being chased.
- `/FI"<dir>\<file>.h"` resolves relative to the **source file's**
  directory, so it works for root units and fails with
  `C1083` for `unrar\*.cpp`; use the bare file name plus `/I`.
- With the 03sp1 set, `cl file.c /Fe:out.exe` compiled but did **not**
  link (no output, rc 0).  Compile with `/c` and call `link` (or pass
  `/link ...`).
- The 49 UnRAR units are the same set as the VC6 lib: `model.cpp`,
  `suballoc.cpp` and `compress.cpp` are **not** units (they are included
  by `unpack.cpp`), so do not add them to the list.

One shared-code fix came out of the port's A/B: `COpenZip::get_cdhead`
kept the previous -- never initialised -- `ZipCDHeader` when the stored
central-directory offset points past the end of the file (`pkz090.zip`
stores one), and pushed it into `cdhead`, so the listing printed stack
garbage as the attribute string, differently per architecture.  It now
zeroes the header and stops on a short `fread`, which leaves the listing
on the existing `"A---W"` fallback.  Deliberate `-` only for archives
whose offset is already broken.

## MSVC4 compatibility (full build + link + extract, all green)

Question answered by experiment: **can this tree build under MSVC 4.x?**
Compile-clean: yes, and it **links and runs**. **All 220 compile units
in `XacRett.dsp` (148 .cpp + 72 .c) plus all 49 units of the vendored
UnRAR lib compile clean under CL 10.10.6038**, with zero change to VC6
behavior (full build + relink + 25/25 7z matrix + ZIP-AES/XZ/JCALG1/YZ1
spot checks after every fix). `nmake -f Makefile.vc4 link` produces a
working `XacRett.dll` (1030144 bytes) from scratch.
NOTE: `arccmt.cpp` hangs the VC4 compiler outright and is NOT in the 49;
nor are `rar.cpp`/`int64.cpp`/`recvol.cpp`/`rs.cpp`/`savepos.cpp`/
`ulinks.cpp`, which the checked-in VC6 `unrar\UnRAR.lib` also omits.

Re-measure (TEMP harness, nothing in the repo; one file per `cl` with
a 120 s timeout each, `<dir>_<file>.obj` naming, flags mirroring
`genbuild.ps1` plus `/FI vc4compat.h /I STL /I vc4compat`):
  `python C:\Users\Roy\AppData\Local\Temp\opencode\vc4check.py`

Or build it declaratively (checked in): `src-0.49.17/Makefile.vc4`
is a plain NMAKE makefile generated from the same `XacRett.dsp`
SOURCE lines (generator: TEMP `genmakevc4.py`; re-run it when sources
are added or removed). After `VCVARS32.BAT` (MSDEV4):
  `nmake -f Makefile.vc4` (default OUTDIR `%TEMP%\vc4build`)
  `nmake -f Makefile.vc4 OUTDIR=C:\vc4out` (redirect outputs)
  ONE command does EVERYTHING: 220 + 49 objects, `UnRAR.lib`,
  `XacRett.dll`.  `unrar` (lib only) and `link` (alias of the DLL
  target) remain as explicit spellings.
Proven: full 220-unit + 49-unit + .res build, zero errors, then a
successful DLL link; an incremental re-run recompiles nothing and just
relinks. `$(UNRARLIB)` deliberately builds into `$(OUTDIR)` - the
checked-in `unrar\UnRAR.lib` is VC6-generated and must NOT be reused.
Both `lib` and `link` glob their objects into a response file: 49 (or
220) literal paths overflow the VC4 command-line limit (U1095).
NMAKE traps hit while adding this: no line continuation inside a macro
or recipe (put each on ONE line), `if not exist` must be tab-prefixed,
macro definitions must appear BEFORE the first rule that uses them
(1.61 evaluates in file order), and `link`/`unrar` must depend on
`dirs` or the obj dirs do not exist yet. `STL/` (STLport 2.033, Nov 1997, SGI-STL-2.03 lineage,
permissive license) is committed at the workarea root so the VC4
path is self-contained; it stays unconfigured and untouched.

Landed in `src-0.49.17/vc4compat/`, all `#if _MSC_VER < 1200`-guarded
and reached only via `/FI`, so VC6 never sees them:
- `vc4compat.h`: `bool`/`true`/`false` as `unsigned char`, AFTER
  windows.h/ole2.h/objidl.h (`#define bool int` collides with
  STLport's `operator[]`); `ULONG_PTR` family; empty `__forceinline`
  (vendored zstd/sevenz C sources use it, C2054 otherwise); STL
  includes under `#ifdef __cplusplus` (without it every .c file
  dies C2282 - C has no namespaces).
- `string`: the subset of `std::string` the tree uses (STLport v2
  ships no `<string>`). Exactly ONE `erase` overload, and NO implicit
  `const char*` conversion (real std::string has none either) - with
  it, every `s[i]` is a 3-way C2666 on VC4 (two member `[]`s plus
  convert-then-builtin-`[]`).
- `basetsd.h`: VC4 ships none (fdi/Fdi.h needs it), `INT_PTR` and
  `UINT_PTR` included (MS FDI.H names them).
- `wincrypt.h`: VC4 ships none (wzaes.c needs it); only the
  GetProcAddress-era types/constants, no link dependency (same as
  the VC6 path).

Portable source fixes this forced (each verified VC6-clean):
- declarations in `if`/`while` conditions hoisted (VC4 C2062;
  `for`-init is fine): IshTool, YncTool, OpenYnc x3.
- `using std::vector;` is ill-formed (C2955 on VC4) - made
  conditional, 12 bare uses qualified (yz32lib).
- `std::string` uses qualified where a TU also has `using namespace
  std;` (XacRett.cpp:17 plus yz32lib.h's `using std::string;` reads
  as C2872 ambiguous on VC4).
- DEC Alpha MSVC4 reports C2593 `operator +` ambiguous for
  `std::string + std::string` (GcaSDK/gca_crypt.cpp:178; the
  `+ "Header"` form is fine).  Build the key into a named
  `std::string` and use `+=` instead of `operator+` -- same bytes
  on every toolchain (VC6/VC4/Win64 GCA fixtures still match).
- The general Alpha C2593 in the VC4 shim was NOT fixed by making the
  operators members.  Measured on the Alpha compiler (`_MSC_VER` 1000,
  `_M_ALPHA`, `_WCHAR_T_DEFINED`, no `_NATIVE_WCHAR_T_DEFINED`), C2593
  persisted for `s == s`, `s != s` and `s + s` even as member operators.
  The remaining candidates were the namespace-scope "literal on the
  left" forms (`"x" + s`, `"x" == s`): they only disappear if they are
  removed outright.  `vc4compat/string` and `wstring` now declare only
  member `==`/`!=`/`+` (plus `+=` and friends), and the eight unrar
  call sites that used a wide literal on the left (`pathfn`, `uicommon`,
  `ulinks`, `win32lnk`, `win32stm`) construct a temporary `std::wstring`
  explicitly.  Alpha probe with `a==b`, `a!=b`, `a+b`, `a+"x"` now
  compiles; VC6/VC4/Win64 builds and fixtures still pass.  Do NOT
  convert `<`/`>`/`<=`/`>=` to members: VC4 x86 then fails to resolve
  unrar's `starts_with(wstring, L"...")` with C2665, so those stay
  namespace-scope.
- SHA-256 now has one core too: `wzaes/xtrsha.c` (MIT-0, C89).  AE-3's
  private SHA-256 core was removed and its HMAC/HKDF call the shared
  functions; `sevenz/Sha256.c` and `unrar/sha256.cpp` are thin wrappers
  that keep their old APIs (`Sha256Prepare()` is now a no-op), so neither
  `SevenZCore.cpp` nor `crypt5.cpp`/`arcread.cpp` changed.  Verified:
  NIST vectors, all three old cores vs xtrsha over 0..4096 random bytes,
  AE-3 init/encrypt/final old-vs-new, 7zAES and all passworded RAR5
  fixtures on VC6/VC4/Win64.  Build units added to `.dsp`, `Makefile.vc4`
  and `Makefile.win64`; `UnRAR.lib` rebuilt after the unrar change.
- The upstream zstd 1.6.0 checkout in the workarea root was NOT copied
  into `zstd/`: 14 of our 29 vendored files have local VC6 shims and
  upstream touches 26 of them.  Only the decoder robustness hunks were
  ported (NULL/OOB pointer arithmetic, stale literals after wrap, split
  literal overrun, unrepresentable bounds, empty-block validation,
  forced-X2 Huffman table, zero-byte output history); DDict/streaming
  DCtx/allocator fixes are unused here.  The 1.6.0 prefetch guard was
  re-guarded with `_MSC_VER >= 1400` because VC6 lacks `_MM_HINT_T1`.
  Version macros stay 1.5.6; see `zstd/KI.README`.  Upstream UnRAR was
  not copied wholesale either: 72 of 151 vendored files carry local
  patches, so the 7.30 and 7.3.3 updates used 3-way merges of those
  patches with the upstream revisions, never a checkout copy.
- DEC Alpha MSVC4 also hits C1056 (macro expansion space) on
  `unsqx/crypt/aes/aestab.c:229`, where `isb_data(v3)` expands four
  256-entry formula lists in one declaration.  The five enabled
  four-table declarations (`ft_tab`, `fl_tab`, `it_tab`, `il_tab`,
  `im_tab`) are now literal `uint32_t` values; regenerate by
  compiling a tiny program that includes `aestab.c` and prints the
  arrays, then diff against the old macros (verified byte-identical,
  both 66930 bytes, sha256 `6A7B96DA..`).  VC6/VC4/Win64 compile
  clean and the SQX matrix has no MISSING/BYTES-DIFFER.
- All AES code now shares one cipher: `iz_aesblk` in `wzaes/wzaes.c`
  (public domain).  It gives AES-128/192/256 key expansion and both
  directions of the 16-byte block primitive; the KDF, authentication and
  mode glue stay per format:
    - ZIP AE-1/2 and EGG keep `iz_wzaes` (CTR from 1, PBKDF2-HMAC-SHA1,
      1000 rounds, 10-byte HMAC-SHA1) with `iz_aes_encrypt_block` now
      calling the same core function as `iz_aesblk_encrypt`.
    - SQX: `unsqx/crypt/aes/aes.h`/`aes_c.c` are thin aliases over
      `iz_aesblk` (the `aes_dec_key`/`aes_dec_blk` names stay so
      `sqx_dec.c`/`arcio.c` and `ArcStruct` do not change); `aescrypt.c`,
      `aeskey.c`, `aestab.c` are no longer compiled, which also retires the
      DEC Alpha C1056 workaround in `aestab.c`.
    - 7zAES: `SevenZCore.cpp` runs CBC around `iz_aesblk`; `sevenz/Aes.c`
      is no longer compiled.  The UTF-16LE KDF and the "no embedded
      digest" rule in the 7zAES section above still apply.
    - RAR3/RAR5: `unrar/rijndael.cpp` is a thin CBC adapter over
      `iz_aesblk`; `Init` still takes the key length in BITS and the IV
      must still carry over between `blockDecrypt` calls.  The AES-NI
      path is gone on Win64 (wzaes's NI path is GCC/Clang only),
      correctness is unaffected.  Rebuild `unrar/UnRAR.lib` after any
      unrar edit (the DLL links it statically).
  Verified: NIST AES-128/192/256 vectors, 1000 random old-Gladman-vs-new
  vectors in both directions, old-Rijndael-vs-new-CBC adapter (3 key
  sizes plus IV carry-over), old-vs-new wzaes verifier/tag/ciphertext
  (128/192/256), ZIP AES fixtures, 7zAES `m93_aes.7z`, all twelve RAR
  fixtures (RAR 1.4 and the five passworded ones), SQX 191 member-pass
  matrix, VC6/VC4/Win64 builds.  No authentic encrypted SQX fixture
  exists here, so SQX alone is certified by old-vs-new cipher
  equivalence; RAR now has authentic passworded fixtures.
- Vendored UnRAR was updated from 7.23 to upstream 7.30 (commit
  `cacdcb8`, two version bumps).  147 of the 159 upstream files merged by
  3-way merge; the five conflicts (motw.hpp, os.hpp, pathfn.cpp,
  rijndael.cpp, ulinks.cpp) kept our local shims.  Re-applied for VC6/VC4/Win64:
  `constexpr` -> enum/`#define`, braced struct init -> `memset`, range-for ->
  indexed loops, `vector::data()` -> `&v[0]`, 3-arg `swprintf` -> 2-arg,
  literal-on-left `wstring +` -> `std::wstring(L"...")`; the 7.3.2 threaded
  Reed-Solomon rewrite was kept at our proven 7.23 version (RAR volumes are
  refused anyway).  `dll.hpp` gained new callback messages and wider
  open-data fields, so both glue files (`Rar3Tool.cpp`, `OpenRar.cpp`) were
  recompiled: the wide password request is answered from the command-line
  password and `RARSetPassword` is called explicitly.  `UnRAR.lib` rebuilt.
  Verified on VC6, VC4 and Win64: full RAR matrix, all five passworded
  fixtures, `RAR13.RAR` and `aida64.rar` byte-exact.  Upstream then moved to 7.3.3 (final 7.30, commit `b0aa947`): only 29
  files changed, applied on top of our patched 7.30 tree; the six rejects
  were resolved by hand and the 7.3.3 `etoupperw` renames, allocation
  constant/accounting and new link-type message were ported.  VC4 also
  needs `<limits.h>` instead of `<climits>`, and `INT64_MAX` is defined
  locally in `smallfn.cpp`.  All three toolchains still pass the RAR
  matrix.  Note: `unrar` upstream release numbering and the internal
  `RARVER_*` macros differ (7.3.3 == 7.30 final).
  A failed Win64 bisect
  was traced to a contaminated hybrid experiment tree, not upstream 7.30.
- SHA-1 now has one core too: `wzaes/izsha1.c`.  `GcaSDK/gca_sha1.cpp`
  is a one-shot/lower-case-hex wrapper over `iz_sha1_oneshot`; `unrar/
  sha1.cpp` keeps only its `sha1_context` API, `sha1_done`, and the RAR3
  message mutation: `sha1_process_rar29` writes the LAST 16 expanded words
  (W[64..79], what unrar's cyclic workspace holds) back into the input.
  `SHA1Transform` delegates to `iz_sha1_block_with_w`, which forces the
  portable path whenever w16 is requested (the SHA-NI/ARM paths do not
  materialise w[]).  Do not replace that loop with a standard SHA-1
  stream - RAR3's KDF depends on the mutation.  Verified with NIST
  vectors, 55 old-vs-new GCA digests, the full 0x40000-round RAR3 KDF
  old-vs-new, the GCA key-file fixture, and VC6/VC4/Win64 builds.
- `std::vector<yzFileStat>` needs a default ctor under STLport's
  eager member instantiation (C2512): trivial ones added (yz32lib,
  yz32lib_v1.h).
- `map<K,V>` needs the 3rd arg with this STLport (C2976, its adaptor
  has no defaults): `std::less<K>` spelled out (DmgTool, OpenDmg,
  XacRett).
- this STLport's `search`/`min` take ONE iterator/type (C2665):
  pattern pairs cast to `const BYTE*` (all-ASCII patterns,
  behavior-identical), `min` sides cast to `UINT64`.
- member functions in local classes lifted to file scope (C2601:
  the Dmg/OpenDmg RAII tmp-file structs, same behavior everywhere).
- `__declspec(align(16))` replaced by over-allocate-and-round-up
  (SevenZCore AES state; VC4 has no align).
- `<stdio.h>` where VC6 got it transitively (yz32lib.cpp).
- `<shlwapi.h>` + pragma guarded out (XacRett.cpp; used only via
  GetProcAddress anyway) and a `(DLGPROC)` cast on the info-dialog
  proc (VC4 STRICT-era headers spell HWND incompatibly; ABI equal).
- `::yzDecHead` vs `nsYZ32v2::yzDecHead`: VC4 emits one `__delDtor`
  identity for both when deleted in one TU (C2084, proven by
  TEMP-copy bisection); the v1 delete moved to `yzDestroyDecHead`
  in yz32lib_v1.cpp.
- `std::deque<INDIVIDUALINFO>` needs element comparison (this
  STLport's deque has a MEMBER `operator<`, eagerly instantiated;
  vector's is a non-member and stays lazy): by-filename `==`/`!=`
  `/<` added as MEMBERS (OpenArchive.h) - VC4 has no
  argument-dependent lookup, so globals stay invisible inside STL.
- sevenz `CpuArch.c`: VC4 takes the existing no-cpuid stub branch
  (naked `__asm` is C2400 there); feature queries report 0, handled.

`STL/` stays unconfigured and untouched: `stl_config.h` has no MSVC++
section (SGI default) and `README.VC++` warns about VC++ 4.0
namespaces. Every workaround above lives in our own headers/sources.
UnRAR VC4 port notes (all measured, none guessed):
- the 49-unit set is what `Makefile.vc4` builds; it differs from the
  43 lines in `UnRAR.dsp` (adds blake2s/hash/headers/largepage/motw/
  qopen/rs16/secpassword/sha256/smallfn/threadpool/ui, drops
  rar/int64/recvol/rs/savepos/ulinks).
- `/D UNICODE /D _UNICODE` are MANDATORY on the command line: `os.hpp`
  includes windows.h before its own defines.
- `os.hpp`: VC4 lacks several post-95 SDK headers, so those includes
  are guarded; `crypt.cpp` resolves CryptoAPI via GetProcAddress;
  `filefn.cpp`/`pathfn.cpp` do the same for
  `GetDiskFreeSpaceExW`/`SHGetPathFromIDListW`.
- `vc4compat/new` (forwards extensionless `<new>` to VC4 `new.h`),
  `vc4compat/stdexcept`, and `vc4compat/wstring` (generated from
  `string`, `wchar_t` flavour) were all required by UnRAR.
- **`vc4compat/string` and `wstring`: an empty string leaves `p_`
  NULL, and `operator[]`/`at`/`erase` must all tolerate that.** UnRAR
  does `Cmd->Command[0]` on a default-constructed `std::wstring`; the
  unguarded version is a NULL dereference that showed up as
  `CmdExtract::ExtractArchiveInit` + 14 = `mov ax,word ptr [eax]`.
  VC4 port traps: a ternary yielding a pointer cannot bind to a
  reference return (C2446/C2616), and VC4 will not bind a non-lvalue
  to `T&` (C2616) - use an explicit
  `if (p_) return p_[i]; return nul();` with a function-local static
  null char.
  - **`MainHeader::Reset()` left every POD uninitialised on VC6.**
    `*this=MainHeader()` does not zero POD members when the struct also
    holds members with constructors (`std::wstring`/`RarTime`) - the
    same `T var()` trap as the `yzDestroyDecHead` note above, but here
    it bit upstream code: `QOpenOffset`/`RROffset`/`Locator` and friends
    are only assigned when the corresponding extra records exist. A
    locator record with a zero quick-open offset (like `aida64.rar`)
    never assigns `QOpenOffset`, so `QOpen.Load()` ran on stack garbage
    and the archive listed 0 members with `ERAR_BAD_DATA` - while
    `GPLv2-rar5.rar` worked by luck (its nonzero offset overwrote the
    garbage). Proven with a traced TEMP unrar build (`QOPEN LOAD at
    30`, inside the main header itself) after byte-swap bisection
    against the working fixture. `Reset()` now zeroes the PODs
    explicitly, in the style of `FileHeader::Reset()` (which was already
    safe). The only `*this=T()` left in unrar; `EndArcHeader::Reset`
    and friends use explicit assignments. Rebuild `UnRAR.lib`
    (`buildunrar7repo.bat`, TEMP) after touching any unrar source -
    the lib is tracked, the DLL links it statically.
  - **RAR on Win32s needs an ANSI fallback in two layers.** `os.hpp`
    forces `UNICODE` for the whole unrar build, so every `CreateFile`/etc.
    is really the W entry point - which resolves to a dead stub on
    Win32s. RAR was the only format affected because everything else
    goes through ANSI CRT calls. Two independent gaps, both ASCII-safe:
    - file layer (`unrar/win32scompat.h`, header-only so no build-list
      change): `Win32NoUnicode()` gates on GetVersion high bit SET
      (non-NT) plus major/minor, plus a `CreateFileW`-not-exported
      check, then converts to ACP and calls the A entry point.
      **Win95 belongs in the fallback too** (high bit set, major 4,
      minor 0): it also chokes on the Unicode file APIs.  This was
      believed otherwise here ("Win95 (set/4) and all NT keep the W
      path, whose file APIs work there") and that wrong assumption is
      what made every RAR open fail on Win95 with `ERAR_EREAD` (18,
      i.e. `RARX_FATAL`/`RARX_READ`) while listing nothing.  Fixed in
      `327feb9` by adding the `major==4 && minor==0` arm; the minor
      check deliberately leaves Win98+ on the W path, whose W APIs do
      work.  A note on the two log lines that pointed at it: they came
      out because `Makefile.vc4` had `/D XACRETT_RAR_DEBUG` on
      `CFLAGS` but **not** on `UNRAR_CFLAGS`, so every unrar-side
      `DbgLog` compiled away and the log stopped at our own two lines.
      Keep the flag on both lines when debugging (it is runtime-gated
      on the `XACRETT.DBG` file, so it is safe to leave on).
      GetVersion high bit clear means NT, which keeps the W path (an
      earlier high-bit-clear formulation never fired on the test box).
      The ANSI path itself is proven on modern Windows
      via `XACRETT_NOUNICODE=1` (`runansi.ps1`: all 6 RAR fixtures
      list+extract identically through it). Proven by `win32sprobe.exe` (TEMP-built VC4
      binary, workarea root while needed) whose T1/T7 read `highbit=1
      major=3` and `CreateFileW short -> 120
      ERROR_CALL_NOT_IMPLEMENTED`.
      Pure-ASCII names never touch any NLS API (byte copy).
      Patched call sites: `File::Open`/
      `File::Create` (file.cpp), `MakeDir`/`GetFileAttr`/`SetFileAttr`/
      `RenameFile`/`DelFile`/`DelDir`/`SetDirTime`/`SetFileCompression`/
      `ResetFileCache` (filefn.cpp), `ConvertNameToFull`/`SetCurDir`/
      `GetCurDir` (pathfn.cpp). `find.cpp`/`win32lnk.cpp` are not built.
  - Sequenced debug logging lives behind `XACRETT_RAR_DEBUG`
    (compile-time, default off = zero code emitted; `dbglog.h`). With
    it defined, logging is further gated at runtime on the
    `XACRETT.DBG` flag file in the run directory (env vars are hard
    on Win32s), appending `[#seq] ...` lines to `XacRett.log` in the
    CWD - sequence numbers tell lost writes apart from code that never
    ran. Covers the whole RAR open chain (`Win32NoUnicode` decision,
    `WinCreateFileA` results, `longNameOK` probe, `FindSub5` headers,
    `Rar3Tool::Extract`, `RAROpenArchiveEx` stages + catches).
  - **The thread pool is constructed eagerly and fatally.**
    `CmdExtract::CmdExtract` runs `Unp->SetThreads()` which does `new
    ThreadPool(...)` immediately - inside `new DataSet`, before any
    file is touched. Its constructor `Exit(RARX_FATAL)`ed when the
    semaphore/event creation failed, so on Win32s every RAR open died
    with `ERAR_EREAD` while listing nothing (proven by the sequenced
    debug log: `enter`, then `caught RAR_EXIT 2 Data=NULL`). The pool
    now degrades to inline single-threaded execution instead (`AddTask`
    runs the proc directly, `WaitDone` is a no-op, `NULL` handles are
    never waited on or released meaningfully) - no behavior change
    where creation works. `XACRETT_NOMT=1` forces degraded mode so the
    fallback is verifiable without Win32s (`pooltest.exe`: 100 tasks
    PASS threaded and inline; full RAR battery identical both ways).
      Import delta is exactly `GetFullPathNameA`/`MoveFileA`/`RemoveDirectoryA`
      (everything else was already imported); all exist on Win32s.
    - NLS layer (`unicode.cpp`, `_WIN_ALL` branches only): a dead
      `MultiByteToWideChar` zeroes the output, so the archive path came
      back empty and the open failed before any file call. `CharToWide`/
      `WideToChar` now bypass the OS for pure-ASCII strings (exact: ASCII
      maps 1:1 in every ACP); `wcsicomp`/`wcsnicomp` fall back to the
      manual compare when `CompareStringW` returns 0; `toupperw`/`tolowerw`
      fold A-Z/a-z without `CharUpperW`. Behaviour on NLS-working systems
      is provably identical (ASCII paths are exact, OS path otherwise kept).
  - VC6 port traps hit by the above (all real): `std::string` has no
    `clear()` on VC6 (use `resize(0)`); `std::string FA(buf, n)` is a
    most-vexing-parse function declaration (use `assign`); never name
    a variable `small` (`rpcndr.h` does `#define small char`); the VC4
    `string` shim has `clear`/`assign`/`reserve`/`+=` but exactly one
    `erase` - only `clear()`/`resize()`/`+=`/`assign()` were used.
  - **VC4 miscompiles(?) a >260-byte stack array in `win32scompat.h`.**
    A `char buf[261+]` local inside `WinGetFullPathName` deterministically
    broke overload resolution 500 lines away in `pathfn.cpp`
    (`IsDriveLetter(&Name[4])`, `atoiw(&Name[VerPos+1])` suddenly
    C2664, while `char buf[260]` and every other shape compiled clean -
    bisected down to the array bound, name-independent. Heap (`vector`)
    instead of stack for the 520/1040-byte buffers; do not put big
    locals in headers compiled by VC4.
    `clear()` on VC6 (use `resize(0)`); `std::string FA(buf, n)` is a
    most-vexing-parse function declaration (use `assign`); never name
    a variable `small` (`rpcndr.h` does `#define small char`); the VC4
    `string` shim has `clear`/`assign`/`reserve`/`+=` but exactly one
    `erase` - only `clear()`/`resize()`/`+=`/`assign()` were used.
  - **NMAKE does not track header dependencies.** After editing
    `win32scompat.h`/`kiutil.h`/etc., the VC4 `UnRAR.lib` and DLL kept
    stale objects (`file.obj` older than the header) and silently linked
    the old code. Touch the including TUs (timestamp-only) and rebuild.
  - **`COpenRar::FindSub5` never skipped past file data.** The UnRAR
    API leaves the position at the start of the just-read members
    data, so the next `RARReadHeaderEx` parsed data as a header and
    only single-member RAR5 archives listed correctly. It now calls
    `RARProcessFile(rar5_h, RAR_SKIP, NULL, NULL)` before returning
    each member (a pure seek in `RAR_OM_LIST` mode, so solid archives
    stay fast to list). `aida64.rar`: 0 -> 72 members.
- **yz32lib: v1 and v2 both declare a class called `yzFileDecode`, and
  VC4 mangles enclosing namespaces inconsistently** - the v1 out-of-
  line definitions in `nsYZ32v1` still decorated as GLOBAL, colliding
  with the v2 copies (4x LNK2005). Fixed by renaming the v1 class to
  `yzFileDecodeV1` (3 files: `yz32lib_v1.h/.cpp`, `yz32lib.cpp`), which
  gives the two link identities that differ even namespace-stripped.
  The v1 destroy helper `yzDestroyDecHead` additionally took
  `yzDecHead*`, whose back-reference numbering differed per TU, so it
  never resolved (LNK2001); it now takes `void*` and its definition is
  `YZV1::`-qualified (VC4 also mis-scopes a global-scope free-function
  definition against a namespaced declaration).
- Verified end to end against the VC6 DLL on the same fixtures:
  RAR 1.5/2.0/2.9/4/5 all byte-identical (5/5), the 7z matrix
  118/157 members byte-exact, and a 33-case cross-format sweep
  (YZ1, ZIP m08/09/10/12/14/18/93/98/99, XZ, AES, PPMd, PKZ080,
  pkz090, CrLZH, 7z-zstd) 33/33 pass with 8/8 corrupt-archive negatives
  agreeing and none crashing or hanging.
Its import table can never match official: VC4 has no SHLWAPI.LIB, but
our SHLWAPI use is already GetProcAddress-based, so the VC4 build stays
95/NT4-loadable by design.

**The VC4 link fails in this environment with "Internal error during
Pass1".**  It is a limit of this `link.exe`, not a code problem, and it
is not caused by any change of ours:

- it fails the same way at HEAD with the working tree stashed;
- it fails the same way with and without the objects of the newest
  provider, and it names a DIFFERENT object on every run;
- the same `cl` command, run by hand, always succeeds (five runs in a
  row for the file it names);
- 60 objects link fine (only the expected `LNK2001: XacRett`), 120 and
  more fail, so it is a scale limit.

So the per-file check is the meaningful one here: compile every new
unit with the VC4 flags and confirm the errorlevel is 0, which is how
`DgdDecode.cpp`, `DgdTool.cpp`, `OpenArchive\OpenDgd.cpp` and
`DgcDecode.cpp` were verified.  The full VC4 link works on the
maintainer's machine.

## SQX method 7 (Ultra) -- DONE

`SqxUltra.h/.cpp` + dispatch in `ExtractArcFile` (`sqx_dec.c`), session
reset per archive from `CSqxTool::Extract`. Reference is the `Squeez/`
tree in the workarea root (MIT, never vendored -- the port below is a
clean-room VC6/C89 transcription of its `ultra.c`, verified against
`Squeez/packed_corpus`).

Format (on-disk `0x07`, SQX 2.0 only; see Squeez `FORMAT.md` SS3.6):
LZ77 driven by a probabilistic range coder (TOP `0x1000000` / BOT
`0x10000`, and the range init reads 4 code bytes straight -- NOT the
GFL dummy-byte skip). Binary `is_match` (64 = 4x4x4 state planes) then
`is_rep` (16 = 4x4), both incr 8 / maxf 1023. Repeat path
`RC(len_rep` alphabet 6: `4` = copy 1 byte at current distance, `5` =
repeat last match, `0..3` = reuse MRU slot k = g+1 with length from
`RC(len_sub` alphabet 9 (length base table 2,3,4,6,10,18,34,66,130 with
secondary alphabets 2,4,8,16,32,64,128; `257` escapes to `257 +
raw(14)`, max match 16640). Fresh path: length from `RC(len_new` (same
9-group table), distance class by length (2/3/4/other select the 4
`len_dist` models, alphabet 50), distance symbol (base from
dword_420B70, ebits from dword_420C38; `ebits < 4` appends raw bits,
else `dist = base + (raw(ebits-4) << 4) + RC(dist_low)` nibble model).
Literals: 2 planes x 256 prev-byte contexts, each a 17 x 16-symbol
nibble model (`hi = RC(16)`, `byte = 16*hi + RC(lo[hi])`; plane 0 after
a literal, plane 1 after a match). After any match the prev-byte
context reloads as `dict[(curr-pos - dist) & mask]` (the next source
byte, NOT the last output byte); a solid archive keeps the probability models across members (MRU,
distances, state, prev byte) AND the dictionary position -- the
window position continues across solid members (matches the LZH
path and the original UnSqueez.exe); only the per-member range
coder state and repeat queues reset per file.

Traps, all real:
- **the `*_ultra.sqx` file names lie for small files.** The Squeez
  creator names files by the *requested* method but falls back per
  file, so `hello/code/eng` (+ `nested` member 1) are really method
  **6** (PPMd) and the old path already decoded them -- that is why
  "ultra" looked half working before the port (3/13 rc=0, byte-exact).
  Only 8 members are true method 7 (`biased/zeros/mixed/records/
  pattern/random/image/image24` + 6 more inside `nested`): all failed
  loud (`rc=0x8013`, 0 bytes, no hang) before, all byte-exact after.
  Always check the `cArcMethod` byte, never the file name.
- **`sqx_bits` is the SqxPpmd reader.** The reference `bitio.h` (LE
  word, `>> (32-n)` peek, zero-pad past end) is semantics-identical to
  the `SqxBits*` reader already in `SqxPpmd.cpp`, and `sqx_crc32_raw`
  is the house `crc32` (reflected 0xEDB88320, init 0xFFFFFFFF, no final
  xor -- `WriteOutBuf` already maintains it). The port reuses both and
  streams through `WriteOutBuf` (CRC/progress/volumes/split handling
  come free) instead of buffering the member like the reference.
- Port traps: no `stdint.h` / `static inline` / C99 for-init / mixed
  declarations under VC6 C (house `UWORD32`, plain `static` helpers,
  C89 block-top declarations); `unsigned __int64` is never needed
  because csz/usz above 0x7FFFFFFF are refused up front (house cap, cf.
  `SqxUnPpmd`); the reference `rc_raw` divides by a range that can be
  0 on corrupt input (0xC0000094), so the port returns -1 instead
  (loud refusal, same class as the ARC/YZ1/DGC hardenings).
- The dispatch passes the per-FILE solid bit (`ALNode->lFlags &
  SQX_SOLID_FILE_FLAG`, the same value LZH gets -- Squeez keys its
  model persistence on `b.flags & 0x0004`, not the archive bit), and
  the dictionary needs the 2.0 extended formula (0x0800 set means
  8MB<<idx, else 32KB<<idx; the old LZH call site ignores the ext
  bit, Ultra does not, and anything above 32 MB is refused).

Verified: all 13 `Squeez/packed_corpus/*_ultra.sqx` extract rc=0 and
byte-exact vs `Squeez/corpus` (12 single + the 7-member `nested`; its
`hello.txt` is the 67 B `corpus/nested/dir1/` one, NOT the 63 B
top-level one -- the `-j` harness flattens, so compare by content).
`runmatrix2.py` stays at its 202 baseline with ZERO BYTES-DIFFER and
ZERO MISSING (ultra members remain REF-AMBIG there only because that
harness's old `sqx.exe` reference cannot extract them -- the direct
corpus comparison is the real proof). Corruption negatives
(truncations, payload flips, garbage, a 1 GB-dict header) all fail
loud (rc=1), none hang or crash; a flip inside unconsumed trailing
padding still extracts byte-exact (correct: only `orig_size` worth is
consumed, same trailing-data policy as lzip). VC4 compiles all three
TUs clean (`VC4_RC=0`).

## SQX format-2.0 LZ (methods 1-4) -- DONE

`ctab.h/.c`, `uarde.h/.c`, `mm_coder.c`, `sqx_dec.c`.  Verified against
`packed_corpus` with `runmatrix2.py`: **202 member passes, ZERO
BYTES-DIFFER and ZERO MISSING**.  The only non-passes are 15 `REF-AMBIG`
(every `*_v2.0_ultra` = method 7 -- REF-AMBIG only because that
harness's old `sqx.exe` reference cannot extract them; ours are
proved byte-exact against the corpus directly, see the Ultra
section) and 10 `REF-REFUSES` (`sqxtest/DamagedArchive`).

Format facts (reference is seb3773/Squeez-c, TEMP only):
- fmt-2.0 litlen alphabet is `NC2`=311 and the groups SHIFT: `LEN2_START2`
  262, `LEN3_START2` 270, `LEN_START2` 286.  Symbol 257 (`SYM_COPY1`)
  copies 1 byte at the current distance, and there are 16 length-3
  codes (`Len3Offsets2`/`Len3EBits2`, 0..16384) instead of 15.
- fmt-2.0 has **no symbol shift**: `sym == raw_code`.  v1.1 shifts by
  +1 above 256 and +1 more above 283.  Getting this wrong costs you the
  whole stream, so it is worth stating.
- Length-2 / length-3 matches are fixed lengths (2 and 3), no +1.  The
  repeated-offset group is 258..261 with `k = sym - 257`, and adds +1 to
  the length only when the distance is `> 0x7FFF` (v1.1 uses
  `MIN_LEN3`/`MIN_LEN4` instead).
- Per-block `have16` bit introduces a 16-code low-distance Huffman table
  whose lengths are read with a 4-bit width field.  A dist code with
  `ebits >= 4` reads `ebits-4` raw high bits, then a `low16` Huffman
  symbol, and the distance is `base + (hi << 4) + low + 1`.
- **Dist alphabet is 54 codes and the base table is the 8 MB set, not the
  4 MB set.**  The reference picks base tables from `dic_size` in BYTES
  (`>= 8192` -> 8m), so fmt-2.0's 54 codes line up with the 54-entry
  table.  Pairing the 54 fmt-2.0 codes with our 52-entry 4 MB table
  indexes out of bounds past code 51; `SetBaseDistTabs` now selects
  `BaseDTable_8M`/`BaseDBits_8M` for `uFmt20`.  Codes >= 42 have
  different base/bits in the two tables, so this only shows up on large
  distances (>= ~1.5 MB) -- i.e. not on any current fixture, which is
  exactly why it needs saying out loud.
- MM range-coder initial frequency is **8** for fmt-2.0 (1 for v1.1).
- `DecodeFile` took a 4th arg `lArcerVer`; `uFmt20 = (lArcerVer >= 20)`
  and `sqx_dec.c` passes `ALNode->lVersion`.  All v1.1 len/dist tables in
  our tree are bit-identical to the reference's.

**The actual bug was a macro, not the tables.**  `NEEDBITS(NumBits)` and
`DUMPBITS(NumBits)` in `arcio.h` had no inner parens around the
parameter, so a compound argument reassociated:
`NEEDBITS(uEBits - 4)` expanded to `uBitBuf >> (32 - uEBits - 4)` --
**12 bits instead of 4**.  That silently ate 8 extra bits and corrupted
every fmt-2.0 distance code with `ebits > 4`, and the desync only became
visible ~6000 ops later as a wrong byte at offset 21504.  Fixed at the
call site (route the count through a local) AND the macros plus both
`PEEKCODE` forms in `ctab.h` were parenthesised.  An audit of the whole
`unsqx` tree showed these were the **only** compound-argument call
sites, so the macro hardening is behaviour-preserving for everything
else -- but any future `NEEDBITS(a - b)` would have been silently wrong,
so prefer an identifier.

Traps worth keeping:
- `NEEDBITS(n)` is `(uBitBuf >> (INBUF_BIT_SIZE - n))`, so it silently
  returns far too many bits rather than failing.  When a shift-derived
  value looks impossible, log the shift amount before suspecting tables.
- Bisecting with the reference is fast: `SQX_TRACE=1` makes it print
  `[trace] op: sym=N (bt=..., remaining R bytes)` and, for long matches,
  `[trace] match dist=.. len=.. code=.. ebits=.. base=..`.  Log our own
  `(origsize_left, code)` per op and align on `origsize_left` to find the
  first divergent op -- here op 6180 had the right length but a wrong
  distance, and one op later the `> 0x7FFF` length bump turned the error
  visible.  Trace files are UTF-16.
- `dlltest` extracts **0 bytes and still prints `rc=0`** if the outdir
  does not exist.  Create it first or you will chase a phantom
  regression.
- The matrix harness flattens with `-j`, so nested members collide on
  basename and are reported `REF-AMBIG`; that label also appears for
  every `REF-AMBIG` archive the reference declines to unpack.  Treat
  `BYTES-DIFFER`/`MISSING` as the only real failures.
- Left open on purpose: for **v1.1** the reference would also want the
  8 MB base table for dictionaries >= 8 KB, but v1.1 declares
  `DIST_CODES`=56 against a 54-entry table, and no fixture reaches dist
  code 42, so that change cannot be validated here.  v1.1 keeps the old
  exact-size switch.

## lzip (`.lz`) and `.tar.lz` -- DONE

`ARCHIVETYPE_LZIP` 72 / `ARCHIVETYPE_TLZ` 73 (`NUM_ARCHIVETYPE` 73).  New
files `LzDecode.h/.cpp`, `LzTool.h/.cpp`, `OpenArchive/OpenLz.h/.cpp`,
plus a `CLzTarTool`/`COpenTlz` pair in `TarTool`/`OpenTar` for the tar
form (`.tar.lz`, and the `.tlz` alias lzip itself uses).  Registration
order matters and mirrors LZMA: the tar variant is added **before** the
plain one, because `.tar.lz` is really a tar and the sweep picks the first
`IsType` match whose `Check()` passes.

Format facts (from the lzip spec, cross-checked against an authentic
`nicfix.tar.lz`):
- member = `"LZIP"` | VN(1) | DS(1) | LZMA stream | CRC32(4) | DataSize(8) |
  MemberSize(8) -- **6-byte header, 20-byte trailer**, all little-endian.
- There is **no properties byte and no size in the header**.  lzip always
  uses the default LZMA parameters (lc=3, lp=0, pb=2 -> props byte 0x5D,
  "LZMA-302eos") and always terminates the stream with an End Of Stream
  marker.  Passing the wrong props byte decodes nothing at all.
- DS holds the dictionary size: bits 4-0 are the base-2 log of the base
  size (legal 12..29), bits 7-5 a numerator subtracted as
  `frac * 2^(base-4)`.  Spec example: 0xD3 = 2^19 - 6*2^15 = 320 KiB.
- **The CRC is the ordinary reflected 0xEDB88320 CRC-32 (i.e. zlib's)**;
  lzip only stores it little-endian.  Verified by decoding a real lzip
  file: `zlib.crc32(output)` equals the trailer field exactly.  That check
  matters -- writing and reading your own CRC would happily validate a
  wrong variant, which is the fixture-validates-the-fixture trap.
- Trailing data after the last member is ignored, as lzip does by
  default.  Multimember files are supported.

**Why a dedicated engine instead of reusing `LzmaDecodeStream`:** the
container needs the EXACT compressed-stream length, because the trailer
cannot be located without it -- the member's compressed size is stored
nowhere; only the member size is, in the trailer at the END of the
member.  `LzmaDecodeStream` buffers internally and does not report bytes
consumed, which is also what makes multimember files and trailing data
untractable through it.  `LzDecodeStream` therefore keeps its own buffer
and advances its cursor by the `slen` that `LzmaDec_DecodeToDic` reports.

Traps worth keeping:
- `LzmaDec_DecodeToDic( p, limit, inbuf, &inPos, ...)` takes the available
  input count **IN** through `inPos` and returns the consumed count in it.
  Initialising it to 0 (as one naturally would) makes the decoder see an
  empty input and every member fails; assign `LzAvail()` first.  This cost
  real debugging time and is the same family of bug as the ZIP m95
  `inlen` note below.
- `ULONGLONG` does not exist in the VC4 SDK, so `LzDecode.h` typedefs
  `LzU64` as `unsigned __int64` (the `XzDecode.cpp`/`vc4compat/basetsd.h`
  precedent).  Using `ULONGLONG` compiles under VC6 and breaks VC4.
- **Do not regenerate `Makefile.vc4` with `genmakevc4.py`.**  It emits a
  much smaller makefile that loses the hand-tuned unrar object list, the
  response-file rules and the `clean` section (232 lines dropped).  Add new
  units by hand: one line in the object list plus one rule, mirroring
  `XzTool.obj`.  That is the only divergence from the documented
  "re-run the generator" advice.
- Listing reads the sizes from the **trailer index** (walking backwards
  from EOF, lzip's own distributed index) so it never decompresses; an
  index that does not tile the file exactly (trailing data, corruption)
  reports 0 rather than a guess.  The CRC cannot be shown up front
  because lzip stores it per member, so `dwCRC` stays 0.
- Dictionaries are clamped to 4 KiB..64 MiB, the same house cap as
  `LzmaDecodeStream`.  lzip allows up to 512 MiB, so a stream needing
  more than 64 MiB is a documented gap; it fails loudly via the CRC
  check rather than emitting wrong bytes.

Verified (`lztest.py`, TEMP): an authentic `nicfix.tar.lz` plus generated
fixtures -- empty, 31 B, 3000 B, 346 KB, 2-member, text -- every payload
byte-exact against a liblzma oracle; `.tar.lz` lists identically to the
equivalent plain `.tar` (12/12 entries); 9 corruption negatives (bad
magic/version/DS, truncated, flipped bit, bad CRC, bad data size, bad
member size, header-only) all refused with no output and no hang; VC4 and
VC6 byte-identical; `runnewmatrix.py` unchanged.

## Provider routing: the two-pass sweep (audit of all 73 providers)

**Read this before adding or reordering any provider.**  The routing rule
is NOT what it looks like, and one provider's `Check` was silently
stealing a dozen others.

`XacRettGetArchiveType` / `XacRettOpenArchive` / `XacRettCheckArchive`
each make **two** passes over `g_pToolList`:

1. first pass: take the first tool whose `IsType(ext)` matches, then
   `break` -- only ONE candidate ever gets its `Check` called;
2. only if that yields nothing: scan the whole list and take the first
   tool whose `Check()` passes.

Two traps follow, both measured:

- **`CTool::IsType` is declared in the base and returns `false`.**  So a
  provider is invisible to pass 1 unless it *overrides* `IsType` --
  and the usual way to find out is wrong, because a naive scan of the
  class body finds the base's declaration and reports every provider as
  visible.  Resolve inheritance and ask whether the NEAREST
  `IsType`-declaring ancestor is `CTool` itself.
- **Doing extension dispatch inside `Check` instead of `IsType` makes a
  provider pass-1-invisible.**  `CSharTool`, `CBelTool`, `CJamTool`,
  `CBooTool`, `CAskTool`, `CUnixDecoderTool` (uue/xxe) all gate on
  `pathExt` *inside* `Check`.  Same test, wrong method: it only runs in
  pass 2, where position decides the winner.

Audit result over the 73 live registrations (74 minus `CPmdTool`, which
is commented out at `XacRett.cpp:649`): **14 are pass-1-invisible, and
12 of them were unreachable.**  `CLzmaTool::Check` was
`hdr[0] <= 224` (nothing but the props byte, because LZMA-Alone has no
magic) and sat at line 568 -- ahead of 12 of them.  Every one of those
12 files started with a byte <= 224, so LZMA claimed them first:

    COMPRESSZ(576) PACKZ(600) MIME(655) UUDECODE(659) XXDECODE(663)
    SHAR(667) AtoB(671) FISH(675) BEL(679) JAM(682) BOO(685) ASK(688)

Measured with the same fixtures against the OFFICIAL binary: official
routes uu/xxe/shar/jam/boo/compressZ correctly and we sent all of them
to LZMA.  **This was a regression WE introduced by adding LZMA** --
official 0.49.17 has no LZMA support at all (it returns UNKNOWN for a
`.lzma`), so there was no upstream behaviour to inherit.  Only
`CGzTool` and `CBz2Tool` escaped, purely because they happen to sit at
532/564, i.e. before 568.

The general lesson: **do not judge a provider's safety by how strict its
own `Check` is.**  What matters is whether some *earlier* lax `Check`
matches its files first.  My first pass got this wrong for CompressZ
and Packz -- their `Check`s are strict (2-byte magic) and it did not
matter, because LZMA's one-byte test matched first.

## LZMA-Alone detection: the real header test (fixes the 12)

`CLzmaTool::Check` now requires a well-formed LZMA-Alone header, not
just a props byte:

    siz >= 13
    hdr[0] <= 224                       ((pb*5+lp)*9+lc)
    dict = LE32(hdr+1);  dict >= 4096 && (dict & (dict-1)) == 0

The power-of-two dictionary is the discriminator, and it is safe
because **the LZMA SDK / 7-Zip encoder rejects a non power-of-two dict**
(`LzmaEncProps_Init`), so no genuine `.lzma` can fail it.  Verified
before shipping, because over-tightening here would be self-inflicted:

- 18 genuine `.lzma`/`.tlz` payloads scanned: all 18 pass (props 0x5D,
  dicts 4096 / 65536 / 8 MB).
- The only rejects are correctly NOT bare LZMA-Alone: `tree.tlz` is a
  *lzip* stream (`"LZIP"|VN|DS` -> dict 0x0150495A) and the six
  `m14_lzma.zip` members are Xtro/PKZIPC-framed (`ver0 ver1 props_size
  props`).  Neither path ever reaches `CLzmaTool`.
- End-to-end against the **authentic xz-5.8.2 test suite** plus our own
  `lzmafix` fixtures and a Python `FORMAT_ALONE` file: 8/8 byte-exact.
  BEL is verified separately against an authentic sample (below).
  The upstream `good-*` files carry their uncompressed size at bytes
  5..12, which gives a free oracle: every one matched that size exactly.

Result: 13 of the 12 previously-unreachable providers now route
correctly and match official.  Note the standalone `.bz2` reorder (see
the "Standalone `.bz2`" note) turns out to be belt-and-braces -- the
Check tightening alone would have fixed `.bz2` too, since a bzip2
stream's bytes 1..4 are `Z`,`h`,9,.. and never a power of two.

**Authentic-fixture confirmation.**  Synthetic probes only prove the
route, so four real files were placed under `fixtures/` and checked
against an independent oracle (the `LICENCE` member of
`GPLv2-rar4.rar`, 18340 bytes, sha256 `6c4beace9ad98f65`, itself proven
equal to `LICENCE.bel`'s output):

| fixture | before this fix | after | result |
|---|---|---|---|
| `fixtures/uu/LICENCE.uue` | type 65 (LZMA), 0 files | type 40 UUDECODE | 18340 B, MATCH |
| `fixtures/uu/LICENCE.xxe` | type 65 (LZMA), 0 files | type 53 XXDECODE | 18340 B, MATCH |
| `fixtures/shar/LICENCE-text.shar` | type 65 (LZMA), 0 files | type 37 SHAR | 18340 B, MATCH |
| `fixtures/shar/LICENCE-uu.shar` | type 65 (LZMA), 0 files | type 37 SHAR | no output |

All three agree **byte-for-byte in VC6, VC4 and official**.  The
"before" column is the whole bug in one line each: every one of these
files used to be claimed by LZMA and yield nothing, and each is now
byte-identical to the oracle.

`LICENCE-uu.shar` (a shar whose payload is uudecode) yields nothing --
but **so does official**, in all three builds.  We decode it anyway
(see the shar section below), which is a deliberate divergence: it is
a feature rather than a defect fix, and the official still produces
nothing.  Recorded so nobody reads the empty official output as the
expected behaviour.

**A second batch of authentic fixtures closed three more.**  Same
oracle (the `LICENCE` member of `GPLv2-rar4.rar`), same three builds:

| fixture | made by | route | result |
|---|---|---|---|
| `fixtures/jak/LICENCE1.jak` / `fixtures/jak/LICENCE2.jak` | Jack32 | 26 JAK | 18340 B, MATCH |
| `fixtures/b2a/LICENCE.B2A` | `BTOA.EXE` | 39 ATOB | 18340 B, MATCH |
| `fixtures/boo/LICENCE.BOO` | `MSBMKB.COM` | 10 BOO | 18342 B, 18340 exact + 2 |

`LICENCE.B2A` matters more than it looks: it starts `xbtoa Begin`, which
is exactly the marker `CAtoBTool` looks for, so **ATOB is verified
end-to-end even though no `.atob` file exists** -- BTOA output *is* the
xbtoa format.  A provider can therefore be certified through a sibling
format that shares its encoding, which is worth remembering before
concluding a format is unprovable.

**JAK is a file SPLITTER, and `CJakTool::Extract` implements the
combine, not a plain extract.**  Given either half it derives the base
name, then walks `1.jak`, `2.jak`, ... appending each part's payload
until a part is missing.  That is why `LICENCE1.jak` and `LICENCE2.jak`
both produce the identical complete 18340-byte file, and it is correct
behaviour -- worth knowing before "fixing" it as a duplicate-output bug.
All three builds agree.

BOO is off by exactly two trailing bytes (`90 90`), identical in ours,
VC4 and official, with the first 18340 bytes byte-exact.  It comes from
the final group `2Y2@`, which the decoder turns into 3 bytes where only
1 is wanted.  **Left unfixed on purpose**: the obvious rule -- leading
character is the group byte count -- is disproved by the *first* group
of the same file, which also starts `2` and does need 3 bytes, so
patching it would need a second sample to avoid breaking valid files.
Documented rather than guessed.

Still routing-only (no authentic sample available anywhere): `JAM`,
`BOO`, `ASK`.  `AtoB`/`Fish`/`Mime` report UNKNOWN, which matches
official, so there is nothing to close there.


## PACKZ: unbounded output on malformed input (disk-fill DoS)

`CPackzTool::Extract` looped `while( s=P_read(...) )` with no bound.
`P_read` only stops when the end-of-block symbol decodes
(`P_readonce` sets `m_eof`), which never happens on a corrupt tree, so
a 62-byte junk `.pkz` wrote **~6 MB/s until the disk filled** --
measured 55 MB in 10 s under VC6 and 56 MB in 10 s under the OFFICIAL
binary, i.e. a shared defect.  Observed as a hang under any watchdog.

This is a *masked* bug, not one the LZMA fix created: PACKZ and CompressZ
both start with `0x1f`, so LZMA's lax `Check` stole every PACKZ file and
the provider was unreachable for any input until this change.

Fix: `PFILE::orig_len` holds the original length, read big-endian by
`read_tree` (`complib.cpp:203-205`), so the loop is bounded exactly
rather than by a guessed compression ratio.  If `total != cap` the
partial file is removed, so a failed extract never leaves a truncated
lie.  Deliberate divergence, same class as the ARC and YZ1 fixes.
Result: `packz.pkz` / `packz_alt.pz` / `xpk3.pk3` now finish in 0.03 s
with rc=0; official still times out on all three.  VC4 agrees.

Remaining, pre-existing and NOT regressions:
- A **synthetic** `.bel` (I wrote `beg^IaGVsbG8=` by hand) returns
  0xC0000005 under **both** ours and official.  That is my fixture's
  fault, not a defect: an authentic `fixtures/bel/LICENCE.bel`
  extracts cleanly and **byte-identically in all three builds** --
  ours (VC6 and VC4) and official all give 18340 bytes, sha256
  `6c4beace9ad98f65...`, matching the `LICENCE` member of
  `GPLv2-rar4.rar`.  So BEL is now verified end to end against an
  authentic sample, and it is one of the 12 providers the LZMA
  `Check` fix brought back; before that it was unreachable.
- A corrupt `.lzma` used to leave a partial file behind, and is now
  FIXED: `CLzmaTool::Extract` calls `DeleteFile` when
  `LzmaDecodeFile` fails, which is what the two tar callers
  (`OpenTar.cpp:301`, `TarTool.cpp:352`) already did -- the standalone
  provider was the only one that forgot.  Measured before/after on
  the `xz-5.8.2` suite: `bad-unknown_size-without_eopm` and
  `bad-too_big_size-with_eopm` go 13 B -> nothing on disk.
  Worth stating precisely, because the other three `bad-*` files
  (`too_small_size` 1/2/3) still produce 12/3/9 bytes and that is
  CORRECT: they decode successfully to their declared size and only
  "fail" upstream because trailing data follows, which we ignore by
  the same trailing-data policy lzip uses.  So "produced bytes" is
  not by itself a failure signal -- compare against the size field.

## BEL: the decoder crashes on malformed input (FIXED)

`CBelTool::Extract` validated **nothing**.  The 8-byte header is
`0..2` uncompressed size (LE24), `3..4` offset of the RLE data (LE16),
`5..7` output extension, `8..` control bytes -- and the code derived
pointers from it immediately:

    int fs2 = bf1[0]+(bf1[1]<<8)+(bf1[2]<<16);
    BYTE *p1 = bf1+8, *p2 = bf1+bf1[3]+(bf1[4]<<8);

`doff` indexes straight into `bf1`, so a corrupt header walked `p2`
arbitrarily far past the allocation.  A **14-byte** junk `.bel`
declaring `doff=18814` therefore read ~18 KB out of bounds ->
**0xC0000005**.  `fs2==0` was equally fatal: `new BYTE[0]` and then an
unconditional `*(p)=*p2` wrote out of bounds.  The loop advanced `p1`
and `p2` with no end-of-input guard at all, and the RLE repeat count was
never clamped to the output buffer.

Fix: reject `fs1<8`, `fs2<=0`, `fs2>16 MB` and `doff<8 || doff>=fs1`;
give `p1`/`p2` an end pointer; clamp the repeat so it can never pass
`bf2[fs2-1]`; clamp `p` before the final store; and check `fread`.
Note `p-bf2` tracks `i` exactly (both advance by the same amounts), so
bounding `i` bounds the write pointer too.

Measured with a 30-case fuzz set (empty, 1-7 bytes, `fs2` 0 / max / 16 MB,
`doff` 7 / == size / past end / 65535, truncated, all-00, all-FF, 12
random blobs, plus the authentic file): **6 cases crashed with
0xC0000005 before, 0 after**, and the authentic `LICENCE.bel` still
gives 18340 bytes.

Worth remembering: three of the `bad` cases still produce output (12/3/9
bytes) because they decode successfully to their declared size.  That is
correct, not a leftover -- the same "produced bytes are not a failure
signal" trap as the corrupt-`.lzma` note above.

## shar: uudecode payloads (FIXED, deliberate divergence)

GNU shar stores a binary member as a heredoc piped into a decoder:

    sed 's/^X//' << 'SHAR_EOF' | uudecode &&
    begin 600 LICENCE.txt
    ...
    `
    end
    SHAR_EOF

`CSharTool::Extract` only understood `sed`/`gres`/`cat`, so this was
silently skipped and **official 0.49.17 produces nothing either** --
matching it was correct, but it is a feature gap, and supporting it means
the extractor recognises the form (not running shell code; the payload
is decoded directly).  Two traps, both hit:

- **The branch must be tested BEFORE the `sed` branch**, because the line
  literally starts with `sed` and was being parsed as a plain sed
  redirection.
- **`SHAR_EOF` appears twice** in the archive: the payload terminator and
  later the `md5sum -c` heredoc.  Stopping at the first is correct.

`getheredoc()` must skip the quote: shar writes `<< 'SHAR_EOF'`, and a
parser that treats `'` as the terminator start returns empty and the
branch never runs.

The decode is a new additive `UnixDecodeUueToFile()` in
`UnixDecoderTool.{h,cpp}`; `CUnixDecoderTool::Extract` is untouched, so
the standalone `.uue`/`.xxe` providers cannot regress.  One trap worth
keeping: `sscanf("begin %o %4999s", ...)` makes **two** conversions and
returns 2, so testing for 1 silently rejected every payload (found by
instrumenting, not by reading).

Verified: `LICENCE-uu.shar` extracts 18340 bytes, sha256
`6c4beace9ad98f65`, matching the `GPLv2-rar4.rar` oracle, in VC6 and
VC4.  Official still produces nothing.

## PACKZ negatives live outside the all-formats sweep

Official 0.49.17 fills the disk on a junk `.pkz` -- we left a **10.5 GB**
`packz.pkz.unpack` behind during the audit, while ours produced 0 bytes.
Any test that runs packz MUST have a hard timeout and a size guard.
The packz fixtures therefore live in `%TEMP%\packzneg\` and are only
scanned by the dedicated watchdog tests (`hangprobe.py`,
`packzgrowth.py`); `%TEMP%\magicprobe\`, which the all-formats routing
sweep walks, no longer contains them.

## ASK/APK: stack overflow and disk fill on malformed input (FIXED)

Fuzzing the three providers the LZMA `Check` fix made reachable found
that **ASK is a memory-safety hole**, and every one of its failures is
**shared with official** (identical exit codes).  `JamTool` and
`BooTool` survived 14 cases each unchanged.

Measured on 42 crafted `.jam`/`.boo`/`.ask`/`.apk` files: **16 problem
cases before, 0 after** -- 15 crashes (13x `0xC0000005`, one
`0xC00000FD`, one `0xC00000FD` **stack overflow**) plus one 39 MB
runaway.  All identical in official except `ask_hdr4.ask`.

The defects, all in `AskTool.cpp`:

- **`Cut()` did `sscanf((char*)(root+p),"%[^\n]",fd_[i].name)` with no
  width limit, into a `char[30]`, on a buffer that had been `malloc`ed
  and `fread` with no NUL terminator at all.**  So the scan read off
  the heap and smashed the stack -- that is the `0xC00000FD`.
- `Cut()` advances `p` by a file-supplied name length and then by a
  file-supplied size, never checking either against `file_length`, so
  every later `root[p]` read is out of bounds.  `fd_` also leaked, and
  the `m_Endflg` early return leaked both `fd_` and `root`.
- **`UnPack()` took `length` straight from the first four bytes of the
  file** and handed it to `malloc`: a **1-byte** `.ask` asked for 4 GB
  and then wrote 39 MB of output.
- `UnPack()` wrote `buffer[0..2]` before knowing `length>=3`.
- `UnPack()` read `root[pr]` with no `file_length` check, let
  `buffer[pb+j]` run past the end, and let `buffer[pb-d+j]` index
  *before* the buffer when the back-reference distance exceeded what had
  been decoded.
- `UnPack()` called `free(root)` on its own failure path while the
  caller freed it too: a **double free**, and in `Cut()` a free of the
  interior pointer `root+p`.

Fix: NUL-terminate `root` (`malloc(file_length+1)`), bound every index,
give `sscanf` a width and bound the copy by hand, validate the
back-reference distance, require `file_length>=7`, drop the inner
`free`, and free `fd_`.  The length is now checked both absolutely
(`<=256 MB`) and against the input (`file_length*4096`, floor 1 MB) --
an absolute ceiling alone still let a 2 KB file write 249 MB.  Same
reasoning as the PACKZ bound.

Also hardened `Extract()`'s extension sniffing, which read
`buffer[8..11]` regardless of `len`.

Verified: 42/42 fuzz cases clean, VC4 `VC4_RC=0` and the formerly
crashing cases now return rc=0/1 with no output.  No authentic `.ask`
or `.apk` sample exists anywhere, so this is verified as *no longer
crashing*, not as *still decoding correctly* -- if one turns up, that is
the remaining gap.

## LZH: the lhasa upstream corpus (209 archives)

`fixtures/lzh/archives\` is the full fragglet/lhasa test corpus
and it is the real oracle for this decoder -- no hand-made fixtures.
lhasa records its OWN expected output per archive:
`test/output/<dir>/<arc>-e.txt` lists the exact member names (first
tab-delimited field) and `-l.txt` gives the uncompressed sizes.  Harness:
`%TEMP%\opencode\lhacase.py` (case-sensitive then case-insensitive),
`lha_ab.py` (ours vs official per case), `lha_size.py` (sizes).

Result, ours vs OFFICIAL over all 209 archives:

Scores AFTER adding OS/2 LV3 + OS/9 LV2 (see the section below);
the "before" column is the same `lha_ab.py` run against the HEAD DLL,
so the delta is like-for-like.

| `lhacase.py` | before | after |
|---|---|---|
| exact member-name match vs lhasa | 137 | **143** |
| + match ignoring case | 52 | **53** |
| genuinely different | 13 | 13 |
| **no output at all** | **7** | **0** |

| `lha_ab.py` (ours vs OFFICIAL) | before | after |
|---|---|---|
| identical to official | 196 / 209 | 189 / 209 |
| differing | 13 | 20 |
| ours matches lhasa, official does not | 0 | **6** |
| **official matches lhasa, ours does not** | **0** | **0** |

The 13 that differ are unchanged by this work, and all of them are
cases where we are **better**:

- **9 `.pma` archives extract fully for us and produce NOTHING for
  official** (rc=1).  PMA support is ours, not upstream's.
- **4 LH4/LHX archives (`lha_amiga_122/lh4*.lzh`,
  `unlha32/*lhx*.lzh`) decode correctly for us and produce 0-BYTE
  files for official** -- sha `e3b0c442...`, the hash of an empty file.
  lhasa's own expected sizes are 18092 and 1241658, which is exactly
  what we produce.  This is an official silent-corruption bug we fix.

The 7 that moved from "identical to official" into "differing" are
exactly the 7 OS/2 LV3 + OS/9 LV2 archives, which official cannot
open at all.  **Zero** cases where official matches lhasa and we do
not, before or after.

Two scoring traps, both worth knowing before reading those numbers:

- **Never compare member names case-sensitively.**  lhasa's expected
  text is lowercase, but the archives store MS-DOS names UPPERCASE --
  verified in the raw header of `lha213/lh5.lzh`, which contains
  `05 47 50 4C 2D 32` (len 5, "GPL-2") and zero lowercase occurrences.
  That alone accounts for 52 of the apparent mismatches.
- **lhasa's own harness skips the symlink archives on non-Unix**
  (`test_extract.sh`: `if [ "$build_arch" != "unix" ] && echo "$1" |
  grep -q symlink; then return; fi`).  We cannot create symlinks, so we
  materialise the target as a real file; 10 of the 13 "genuinely
  different" are that, and they are identical in ours and official.

The 7 OS/2 level-3 (`lha_os2_208/h3_*`) and OS/9 level-2
(`lha_os9_211c/h2_*`) no-output cases are now **DONE** -- see below.
Official still cannot open any of them.

## LZH level-3 (OS/2) and OS/9 level-2 -- DONE

The last 7 corpus gaps.  Both are in `CLzhTool::ReadHeader`
(`LzhTool.cpp`), which is our own parser -- the vendored `lhasa/` is a
**decoder-only** subset (no `lha_file_header.c`, no `ext_header.c`), so
the header layout had to come from the lhasa checkout under TEMP
`lhasa/lib` (the upstream checkout in the workarea root).

Format facts, all verified numerically against the fixtures before a
line of C was written (`%TEMP\opencode\verify_hdr.py` = 9/9 MATCH):

- **Header CRC = CRC-16/ARC (poly `0xA001`, init `0`) over
  `raw_data[0:hdrlen]` with the 2 common-CRC bytes zeroed.**  That is
  lhasa's rule verbatim (`lha_file_header.c:137-144` `check_common_crc`
  plus `ext_header.c:94-102`).  lhasa's `crc16_table` is bit-identical
  to our `crctable` in `LzhTool.h:16-25`, and its init is `0` --
  **`LzhTool.cpp:119` is `sum=0,crc=0`, NOT `crc=0xffffffff`.**  Getting
  that init wrong makes a correct parser reject everything; it cost real
  time here.  The zeroing is handled by the existing
  `crc=tmpcrc; buf[1]=buf[2]=0; UpdateCRC(buf,ehs)` in the `0x00` case.
- **level 1/2**: `hdrlen` = `LE16(buf[0..1])`, ext chain starts at
  offset 24 with 16-bit length fields, base header 26 bytes.
- **level 3 (OS/2)**: `LE16(buf[0..1])` is a *word size* and must be
  4; base header is **32** bytes; `hdrlen` = `LE32(buf[24..27])`;
  ext chain starts at offset **28** with **32-bit** length fields
  (`lha_file_header.c:780-847`, `decode_extended_headers` switches
  `field_size` on `header_level == 3`).  Method/sizes/timestamp/crc/os
  sit at the SAME offsets as level 2 (2/7/11/15/21/23), and byte 20 is
  still the level -- so only the base length, the chain origin, the
  length-field width and the name/path payload size actually differ.
  Name/path payload is `ehs-5` for level 3 vs `ehs-3` for level 1/2.

Three traps, all of which cost real debugging time here:

- **The declared `hdrlen` is a WORD at `buf[0..1]` for level 2 ONLY.**
  In level 0/1, byte 0 is the *base* header size and byte 1 the header
  *checksum* -- `LE16(buf[0..1])` there is garbage.  The first cut
  applied it to all levels and **broke every level 0/1 archive in the
  corpus** (`lhark04d/lh0.lzh`, `maclha_224/l1_lh0.lzh`,
  `lhmelt_16536/h1_lh5.lzh` all went `type=28` -> `type=0`).  The
  `hdrlen-consumed` trailing fold then read garbage.  Worth stating
  plainly: a change that only ever *adds* a format can still break
  unrelated ones, so the 209-archive corpus -- not the 7 fixtures -- is
  the acceptance test.
- **OS/9 headers are one byte longer than their ext chain**, and the
  extra byte IS counted in `hdrlen` (`h2_lh0`: chain ends at 56,
  `hdrlen` 57).  The chain walk alone therefore under-reads by one and
  the header CRC fails.  `Extract` positions with
  `long base = ftell(lzh)` (`LzhTool.cpp:37`), so this is also a
  **payload misalignment**, not just a CRC issue -- the fold is
  required, not cosmetic.
- **Do not trust C instrumentation read through a truncating stderr
  pipe.**  Two rounds of trace probes produced confident, completely
  wrong conclusions here (they appeared to show the tail read failing,
  and then showed a previously-working archive failing).  PowerShell's
  `Select-Object -First N` plus `NativeCommandError` text was eating
  the lines, and one probe crashed the harness (`rc=0xC0000005`) because
  it passed the not-yet-NUL-terminated `buf[2]` to `%s`.  The decisive
  move was to reimplement `ReadHeader` exactly in Python
  (`%TEMP\opencode\lzhmodel.py`) where every byte is visible, and to
  A/B against a stashed pre-patch DLL before believing anything.

Verified: all 7 extract with the exact sizes lhasa records in
`test/output/<dir>/*-l.txt` (6829, 18092, 14, 14, 6829, 18092, 12);
`lhacase.py` no-output 7 -> **0** with no new REAL-DIFF; VC4
(`Makefile.vc4`, `VC4_RC=0`) agrees byte for byte.  Byte-diff audit
clean -- the only touched non-ASCII is the pre-existing SJIS comment
`// LV3 ???` on the `h_Level` line, unchanged.

Note `h3_lh5` scores `ours=DIFF` in `lha_ab.py` purely on the
case trap below (we write `GPL-2`, lhasa's expected text says
`gpl-2`); the size and content are right.

Three further cases (`lha_amiga_122/level1.lzh`, `level2.lzh`,
`sfx.run`) look wrong -- a `-j` flattening artefact produces
`subdir2hello.txt`, and `sfx.run` yields `SFXUsage.txt` instead of
`gpl-2` -- but they are **byte-identical to official**, i.e. shared
behaviour rather than a regression.  Likely an artifact of the `-j`
that dlltest bakes in, so don't "fix" it without checking that first.

## JAM: stored + encrypted (May/96), and what Aug/96 really is

`CJamTool` was a faithful port of `jam/SOURCE/UNJAM0.C` (May/96).  The
`jam/` tree in the workarea root is the upstream package: DOS binaries
in `MAY96/` and `AUG96/`, full C source in `SOURCE/`, the 4k-dictionary
JAMKIT library, and `JAM.DOC` / `SOURCE.DOC` / `CRYPTION.DOC`.

**The `AUG96/*.lst` files are IDA listings of the UNPACKED programs.**
The shipped `.COM` files are PKLite-packed, so their bytes do NOT match
the listing addresses -- searching them for the transform constants
finds nothing.  The mapping is `segment offset = file offset + 0x100`
and it checks out exactly (`add di,0x100` sits at file 0xCE7 =
seg000:0DE7 in `JAM.lst`; `add di,0x101` at file 0xC44 = seg000:0D44 in
`UNJAM.lst`).  `msdos.exe` in the workarea root runs the DOS binaries,
which turns them into an oracle.

Authentic fixtures, all round-tripping exactly under the reference
tools (`%TEMP\jamdos`):

| fixture | made by | header | size |
|---|---|---|---|
| `M_PLAIN.JAM` | MAY96/JAM.COM | `00 00 00` | 946 |
| `M_STORED.JAM` | MAY96/JAM.COM, incompressible input | `01 00 00` | 3003 |
| `M_ENC.JAM` | MAY96/JAM.COM, key `secretpw` | `02 2a 7f` | 946 |
| `fixtures/jam/LICENCE-may96.jam` | shipped sample | `00 00 00` | 8841 |
| `fixtures/jam/LICENCE-aug96.jam` | shipped sample | `00 00 00` | 8835 |

**Stored (header bit 0) and encrypted (header bit 1) are now supported.**
Neither was supported before, in ours or in official 0.49.17, which
emitted 3 and 2 bytes of garbage respectively -- so this is a
deliberate divergence.  `CRYPTION.DOC` is exact, and its 16-bit key CRC
is confirmed by the fixture: `secretpw` yields `0x7f2a`, i.e. bytes
`2a 7f`, precisely `M_ENC.JAM`'s header.  Encryption is a byte-wise XOR
over the bytes leaving the code refiner (`veil` = XOR of key bytes;
per byte `p = ct ^ prev ^ veil ^ key[i]`, then `key[i] += i+1`,
`i = (i+1) % n`, `prev = p`), so it is applied inside `read_bits`
through a new `jam_getc()`.  The password comes from
`CTool::GetPassword()`, so `-p<pw>` works and headless runs do not
hang.  A wrong password fails on the key CRC and deletes the partial
output, which matches the reference tool exactly -- `UNJAM.COM` prints
"Invalid password.", writes nothing, and the key is case-sensitive.
7/7 cases byte-exact against the real tools' output, VC6 and VC4
agreeing, with `LICENCE-may96.jam` still 18340 / sha256
`6c4beace9ad98f65`.  Extract() now parses the 3-byte header instead of
blindly retrying at offsets 0 and 3, and deletes the output on failure.

**Aug/96 is not May/96-compatible and remains unsupported.**  Both
official and we silently emitted 19324 bytes of garbage for
`LICENCE-aug96.jam` while reporting `rc=0`, and that is unchanged: the
format carries **no checksum and no version tag**, so both variants
have header `00 00 00` and both decode to a clean EOF under either
model.  "Fail loudly" is therefore not implementable as a reliable
per-file detector.  What is established:

- May/96 is exact: `SOURCE/JAM0.C` compiled with VC6 reproduces
  `LICENCE-may96.jam` **byte for byte**.
- Aug/96 changes only the LZ78 -> refiner stage; the refiner body is
  bit-identical to May/96 (the `0xFE01` vs `0xFF01` difference in the
  listings cancels against the missing `+base`).  The added layer picks
  a complement using two 32-bit accumulators, both halved when either
  exceeds `0x1170`.
- `JAM0.C:20` starts the ENCODER's `available` at `fst_code` (257)
  while `UNJAM0.C:21` starts the DECODER's at `fst_code-1` (256).  That
  `+1` is why `JAM.COM` computes `comp = available - code + 0x100` and
  `UNJAM.COM` computes `available - raw + 0x101`: both are the same
  quantity, `available_dec + 257 - code` (confirmed in every observable
  case).
- Transcribing `sub_10DCA` / `sub_10C1E` faithfully reproduces the
  first 152 bytes of `LICENCE-aug96.jam` and then diverges by exactly
  **one** accumulator decision.  Against byte-exact oracles (the real
  `JAM.COM` and `UNJAM.COM`, plus an oracle-guided decoder that
  recovers the true code sequence from the known plaintext) no
  variation of comparison direction, complement base `0x0FC-0x104`,
  gate, update mode, halving limit `0x200-0x40000`, halving trigger,
  halving position, or reset policy reproduces it.  Two steps with an
  identical `acc_code - acc_comp` (both -5, at idx 54 and idx 133)
  require opposite decisions, so the deciding state is provably not
  just those two accumulators.  The shipped unpacker *does* read its
  own packer's output correctly -- `msdos.exe AUG96\UNJAM.COM`
  reproduces the 18340-byte original -- so the remaining piece is a
  genuine unknown, not a broken format.

Do not "fix" this by shipping a variant that merely decodes further: a
partial Aug/96 decode still writes wrong bytes.  Treat it as an open
gap, like the LBR whole-compressed libraries.

## UI strings: ARCEXTRACT_WRITEFILE_OPEN moved to a resource

The overwrite prompt in `XacRett.cpp`'s `ARCEXTRACT_WRITEFILE_OPEN`
handler had its message and caption as inline SJIS literals.  They now
live in `XacRett.rc` as a dual-language STRINGTABLE, loaded with
`LoadString(Instance, ...)` -- `Instance` being the `DllMain` global the
tree already uses for dialogs, NOT `AfxGetResourceHandle`.

    IDS_OVERWRITE_MSG      106   "%s\n<jp>"      "%s\nAlready exists. Overwrite?"
    IDS_OVERWRITE_CAPTION  107   "<jp>"          "Overwrite"

Both language blocks carry the same IDs, so Windows resolves per the
user's UI language and falls back to the other.  Measured with a probe
(`TEMP\opencode\strprobe.c`, TEMP only): a 0404 / Traditional Chinese
box resolves to 0409 and `LoadStringA` returns
`"%s\nAlready exists. Overwrite?"` / `"Overwrite"` byte-clean; forcing
`SetThreadUILanguage(0x0411)` resolves to 0411 and returns the Japanese
text.  VC6 and VC4 `rc` invocations are byte-identical
(`/l 0x411 /d NDEBUG` in both), verified by SHA256 of the loaded
resource data.  If `LoadString` returns 0 both call sites fall back to
`"%s"` / `"XacRett"` rather than showing an empty box.

Four traps, all of them real:

- **`resource.h` is included at `XacRett.rc:3`, but the APS "next value"
  defines live inside `#ifdef APSTUDIO_INVOKED`**, which is never
  defined in a build.  Adding an ID next to `_APS_NEXT_RESOURCE_VALUE`
  therefore compiles in Resource Editor and then fails the real build
  with `RC2104: undefined keyword`.  New IDs must go ABOVE that block.
- **A `STRINGTABLE` cannot be named.**  `STRINGTABLE DISCARDABLE "X"`
  is rejected with `RC2105: BEGIN expected in string table`, so the two
  language blocks MUST both be unnamed and be told apart by `LANGUAGE`
  alone.
- **RC stores STRINGTABLEs as Unicode** (length in characters, `len*2`
  bytes), even when every character is ASCII.  Read them as ANSI and the
  first NUL high byte truncates the string to one character.
- **`LoadStringA` converts the Unicode table through the SYSTEM ACP.**
  On a Japanese ACP (932) that is lossless and byte-identical to the old
  SJIS literals, so nothing changes on the intended platform; on a
  non-Japanese ACP the Japanese variant degrades to `?`.  Accepted
  deliberately: the caller is `MessageBoxA` in an MBCS build, and the
  old inline literals were equally unreadable under a non-Japanese ACP
  (as raw mojibake rather than `?`).

## ASD 0.2.0 support (LZ77 + dual adaptive Huffman) -- DONE

`CAsdTool` used to handle **only** ASD 0.1.x, and 0.1.x turned out to
be plain LZSS.  ASD 0.2.0 uses a completely different scheme, so this
was a new decoder, not a tweak.

**Format.**  Header is `"ASD"` + two version bytes (`"01"` / `"02"`) +
`0x1A`.  The **member count is 2 bytes wide in 0.1.x and 3 bytes wide
in 0.2.x** (`asd.c:316`, `unasd.c:121`); that shifts every member
header by one byte, so both the extractor and the lister are
version-aware now.  A member header is `name_len(1) + name +
size(4) + crc(4) + time(4) + attributes(2)`, all little endian.

**0.2.x compression** is LZ77 with a window plus TWO adaptive
Huffman trees (one for literals, one for offsets), not LZSS:

    bit-packed parameter block, MSB first:
      window_bits(4) buffer_bits(5)
      offset_huff_rescale(7) offset_huff_rehuff(7)
      literal_huff_rescale(7) literal_huff_rehuff(7)
    LITERAL_NUM_CODES = 256 + (window_bits-1)*4
    OFFSET_NUM_CODES  = buffer_bits*2
    minhit = 2   (0.1.x uses 3)

The Huffman code is the reference's own two-tree layout: counts start
at 1, the tree is rebuilt by repeatedly merging the two smallest
counts, and the decoder walks down from node `2*NUM_CODES-2` choosing
`high_tree`/`low_tree` on each bit.  A literal code > 255 is a match:
`256..263` give the length directly, `> 263` means a 2-bit selector
plus extra bits; the offset code gives the distance the same way.
`window_bits` and `buffer_bits` are **clamped** (1..15 and 2..24) --
the format allows `buffer_bits` up to 31, which would ask for a 2 GB
window, so a hostile file is refused instead.

**The 0.2.x path verifies every member CRC** (zlib's `crc32`, the same
function the reference uses) and fails loudly on a mismatch, so a
corrupted payload no longer produces silently wrong bytes.  The 0.1.x
path still does not verify -- pre-existing, and it matches official.

Traps, all real:

- **`fread(buf, 1, n, f)` returns the number of ITEMS read, not 1.**
  A guard written as `1!=fread(...)` therefore always fires; it has to
  be `n!=fread(...)`.  This one cost the most time here: the first
  build failed with no output at all and the header parse looked
  perfect.
- **The `version` byte is read at offset 4 but the member count is at
  offset 6**, so the sniff must not consume the 6 header bytes twice --
  the 0.1.x path then has to seek with `SEEK_SET`, not `SEEK_CUR`.
- **`#pragma code_page` / RC are irrelevant here; the ASD streams are
  byte oriented**, but the *0.2.x* stream is bit packed, so the file
  position after a member is NOT byte aligned and the members cannot
  be located by seeking: the whole stream has to be decoded in one
  pass, switching output files at the member boundaries.  The 0.1.x
  path can seek per member because its stream is byte aligned.
- `kiutil::pathMake` rewrites the name buffer IN PLACE, so each member
  needs its own copy of the name.

**Verified** against the reference `unasd.exe` 0.2.0 (built from
`asd_src/`, untracked) and the archiver `asd.exe` 0.2.0:

| fixture | ours | reference |
|---|---|---|
| `fixtures/asd/LICENCE-015.asd` (0.1.5) | 18340 B, sha `6c4beace` | identical |
| `fixtures/asd/LICENCE-020.asd` (0.2.0) | 18340 B, sha `6c4beace` | identical |
| `fixtures/asd/multi.asd` (0.2.0, 5 members) | 480/256/200000/1/700 B | identical, all 5 sha256 match |

The listing matches the reference member for member (names, sizes and
CRCs, e.g. `C60F157A / 29058C73 / 42C68D3F / 8CDC1683 / 098DB714`).
VC6 and VC4 agree byte for byte.

Negatives (all fail, none hang, none crash): truncated archive, header
only, magic only, bad version byte, `buffer_bits` overflow (refused
before any big allocation), a flipped payload bit (caught by the CRC),
trailing garbage (ignored, as the reference does).

## ASD decoder speed sync (asd_015/asd_src, 2026-12-22)

Ported the decoder-side speed changes from `asd_015` `0e78afb` and `asd_src`
`c47cebc` into `AsdTool.cpp`; encoder and ratio commits were not taken.

- ASD 0.1.x: the archive input gets a 64 KB stdio buffer, each output file a
  32 KB buffer, and `expand_data` flushes the 4 KB ring in contiguous
  `fwrite` runs instead of one `fputc` per byte.  The provider still does not
  verify the 0.1.x CRC (same deliberate pre-existing behaviour).  The
  reference `AsdReader`/slicing CRC were not needed for that path.
- ASD 0.2.x: `Asd20Bits` now has its own 32 KB input buffer and a 32-bit bit
  accumulator with `peek`/`consume`/`bits`, so Huffman and raw extra bits are
  not read one bit at a time through `fgetc`.  `Asd20Huff` has an 11-bit
  literal and 8-bit offset lookup table built from the tree; `asd20_build`
  uses the reference sorted-leaf + parent-queue `O(N log N)` builder with the
  same lowest-index tie break as the old scan, and `asd20_get` takes the LUT
  fast path with the bit-by-bit tree walk as fallback.  The window index uses
  the power-of-two mask instead of `%`; the existing 16 KB output block and
  zlib CRC-32 are retained.

Verified old vs new DLL byte-exact on 147 ASD archive cases (the 3 tracked
`fixtures/asd` archives plus 144 across the `asd_015`/`asd_src`/TEMP corpora; 0.1.x and
0.2.x, including rehuff/rescale-heavy large files), 80 truncated/flipped/
random malformed inputs with no crash or hang, VC4 and Win64 fixture output
identical to VC6, and clean VC6/VC4/Win64 compile/link.  VC6 timings old ->
new: `multi.asd` 0.075 -> 0.018 s, `base_default.asd` 0.131 -> 0.081 s,
`big_bdefault.asd` 1.235 -> 0.615 s; the 0.1.x fixture `LICENCE-015.asd`
0.015 -> 0.011 s.

## LZH: the -lz5- initial history buffer (upstream lhasa 37a20c6)

`CLzhDecoder2` (our own port of "LHa for UNIX 1.14d") handles -lz5-,
and it fills the 4 KB history window with a fixed pattern that archives
in the wild copy from.  The pattern was **almost** right: the first 18
bytes were left as spaces instead of zeros, so any archive that copies
from the very start of the history decoded wrongly.

The reference decoder (lhasa, commit 37a20c6 "lz5: Fill initial
history buffer correctly", upstream issue #13) fills its 4096 byte
**ring buffer** as: 13 copies of each byte value, then all values
ascending, then all descending, then 128 zeros, then 110 spaces, then
**18 zeros**.  Our decoder uses a **linear** window that is rotated by
`START_OFFSET` (18) relative to that ring buffer, so the ring buffer's
trailing 18 zeros belong at the **FRONT** of our window -- the port
left them as spaces.  Proven exactly: with that one line the window
becomes byte-identical to lhasa's ring buffer (0 differing bytes out
of 4096; before, exactly 18 differed, at indices 0..17, 0x20 vs
0x00).

Verified against lhasa's own crafted test archive
`test/archives/larc333/initial.lzs`, which exists precisely to dump
the initial history buffer (lhasa's expected CRC is 6005):

| fixture | before | after | expected |
|---|---|---|---|
| `larc333/initial.lzs` | C81A | **6005** | 6005 |
| `larc333/lz5.lzs` | A33A | A33A | A33A |
| `larc333/long.lzs` | 6A7C | 6A7C | 6A7C |
| `larc333/lz4.lzs`, `sfx.com` | B6D5 | B6D5 | B6D5 |

The 209 archive corpus is unchanged (`lhacase.py`: 143 exact / 53
case-insensitive / 13 different / **0** no-output) and so is the
ours-vs-official comparison (`lha_ab.py`: 189 identical / 20 differing,
and still **0** cases where official matches lhasa and ours does not).
VC6 and VC4 agree byte for byte.

Two traps worth keeping:

- **The -lzs- sibling really is all spaces.**  lhasa's `lha_lzs_init`
  does `memset(ringbuf, ' ', RING_BUFFER_SIZE)` with no pattern, so
  the blanket `memset(text,' ',dicsiz)` in our port is correct there.
  Only -lz5- has a pattern, and only its trailing 18 zeros were wrong.
  Do not "fix" -lzs- on the strength of the -lz5- finding.
- **The LZH header CRC is 16 bits (CRC-16/ARC), but `dlltest` compares
  a 32-bit zlib CRC.**  So `dlltest` reports FAIL for *every* LZH
  member, including ones that decode perfectly: for
  `lzsfx33.lzs`/`LZSFX.PAS` the extracted file's zlib crc32 is
  E3796208 while the archive's stored CRC-16 is 7CBA, and our output
  matches the stored CRC exactly.  Check the CRC-16, not the harness.

## JAM: Aug/96 support (the reflection layer) and the auto-detect

`CJamTool` implemented only the **May/96** variant of the JAM format.
**Aug/96** is a different scheme and is now supported as well.

**What the difference is.**  The two formats share the header, the
member table and the LZ78 dictionary coder; they differ only by a
**reflection layer** in the dictionary decoder.  When the Aug/96
decoder reads a dictionary code `val` it may replace it with
`available - val + 257` instead, and it decides that with two
accumulated costs: the alternate is taken while the accumulated cost of
the alternatives stays below the accumulated cost of the codes actually
used.  The two costs are halved once either grows past **0x11170**.

That 0x11170 is worth spelling out, because the disassembly does not
show it: `AUG96\UNJAM.lst` has `cmp word_119B4, 1170h`, which is the
**low word** comparison, and separately `cmp word_119B6, 1` on the high
word.  Together they are a 32 bit limit of 0x11170, not 0x1170.  Using
0x1170 scores 4 of 7 archives where 0x11170 scores 7 of 7, so the
distinction is real.

**The auto-detect is a heuristic, and it has to be.**  Nothing in the
archive says which variant was used: both variants write the same
three byte header (`00 00 00` for an unencrypted archive), the two
real DOS tools (`MAY96\UNJAM.COM` and `AUG96\UNJAM.COM`) are not
interchangeable, and every other signal was measured and found
useless:

| signal | result |
|---|---|
| header bytes | identical |
| bytes of input consumed | identical (both read the whole stream) |
| how the decode ends | always a clean EOF |
| output length | the wrong variant can be longer **or** shorter |
| byte entropy of the output | picks the right one 8 times out of 12 |
| share of reflected codes | the two ranges overlap |
| "repeat the last match" codes | fires on a **garbled** decode, so it breaks working archives |

The last one is a trap: it looks decisive on Aug/96 archives
(99% against 1% for a highly repetitive file) but it also fires on the
*garbled* decode of a May/96 archive, because garbage is full of repeat
codes.  Measured on 78 archives it broke 12 May/96 archives, so it was
removed.

What is left is the share of reflected codes, with a threshold of 75%
that sits above every May/96 rate that has been measured, so a May/96
archive is never turned into a broken one.  Measured over 78 archives:
**70 correct, 8 wrong, and every one of the 8 is an Aug/96 archive
that stays undetected** (it keeps the wrong May/96 result it has
always had).  No May/96 archive regresses.

**The limit is worth stating plainly:** the share is not a reliable
discriminator.  For one and the same content the Aug/96 stream can
score *lower* than the May/96 one -- LICENCE.txt compressed by both
gives 36.2% for Aug/96 against 41.6% for May/96 -- so
`LICENCE-aug96.jam` (36.2%) sits inside the May/96 range and is **not**
detected.  The formats are simply not distinguishable from the bytes;
supporting both reliably needs the variant to be selected rather than
guessed.

**Also fixed: `CJamTool` had no `IsType()` override.**  The base
`CTool::IsType` returns false, so the provider was invisible to the
first pass of the routing sweep and a `.jam` file could be taken by
another provider's lax `Check()` -- the LZMA-Alone check accepts
`hdr[0] <= 224` with a power of two dictionary, which `spaces.jam`
happens to satisfy (it was reported as an LZMA archive).  This is the
"pass-1-invisible" trap recorded above.  `IsType("jam")` is now
implemented, so the routing is deterministic.

Verified against the authentic `AUG96\JAM.COM` encoder and
`AUG96\UNJAM.COM` decoder (both buildable from `jam/AUG96`, and
`msdos.exe` runs them): ten Aug/96 archives were generated and each one
was round trip verified with the authentic decoder.  The Aug/96 decode
is byte identical to the authentic `AUG96\UNJAM.COM` output, and the
May/96 path is unchanged.  VC6 and VC4 agree byte for byte.

## JAM: picking the variant with the file extension

The two JAM variants are mutually incompatible and nothing in the
archive says which one was used, so the variant has to be **selected**
rather than guessed.  A library user cannot pass a switch, but a file
can be renamed, so the extension carries the choice:

| extension | meaning |
|---|---|
| `.jam`  | detect it (May/96 first, then the Aug/96 layer) |
| `.jam5` | force **May/96** |
| `.jam8` | force **Aug/96** |

The digit is the month of the JAM release.  `jam/JAM.DOC` gives the
release history and says so in as many words:

    Feb/96:  The debut of jam/unjam. ... Not compatible with the
              previous release.
    May/96:  First public, independent release. ...
    Aug/96:  Slightly better compression rate. Not compatible with
              previous releases.

So the three variants are Feb/96, May/96 and Aug/96, and `.jam2`,
`.jam5` and `.jam8` name them.  Only May/96 and Aug/96 are supported:
the Feb/96 release was "designated to use within its host system,
CCDB", there is no reference implementation of it in `jam/`, and
nothing in the tree claims the extension, so a `.jam2` archive is left
unclaimed rather than mis-decoded.

**The output name does not change when the archive is renamed**, so
`LICENCE-aug96.jam` and `LICENCE-aug96.jam8` both extract to
`LICENCE-aug96`.  `kiutil::getOriginalName` is called with a NULL
extension for the three JAM extensions, which strips the whole
suffix; anything else keeps the old `.unjam` fallback.

Verified on the shipped samples and on the generated corpus:

| archive | `.jam` | `.jam5` | `.jam8` |
|---|---|---|---|
| `fixtures/jam/LICENCE-may96.jam` | match | match | 19058 (forced, as asked) |
| `fixtures/jam/LICENCE-aug96.jam` | 19324 | 19324 | **match** (18340) |

`.jam8` reproduces all seven compressed Aug/96 archives byte for byte,
including `text1k`, which the automatic detection misses.  The stored
archives (the Aug/96 encoder stores small and incompressible files
rather than compressing them) are the same under all three
extensions, because the stored flag is variant independent.  VC6 and
VC4 agree byte for byte.

## LZH: the LArc 7 methods -lz1-, -lz2-, -lz3- and -lz8-

LArc 7 (the overlay that LArc 3.33 loads with OVRINIT) writes members
with four method IDs that this tree did not know:

| method | algorithm |
|---|---|
| `-lz8-` | the same as `-lz5-` |
| `-lz1-` | bit oriented LZSS, 2 KiB window (11 bit position, 4 bit length) |
| `-lz2-` | bit oriented LZSS, 4 KiB window (12 bit position, 4 bit length) |
| `-lz3-` | bit oriented LZSS, 2 KiB window (11 bit position, 5 bit length) |

All four store a two byte **"level field"** where the CRC-16 normally
is, and for them **there is no CRC-16 to check**.

**The header layout differs from the standard LZH level 0 header.**
The level field comes after the file name, and the CRC-16 follows the
level field:

    21        name length
    22- n     file name
    22+n      LArc 7 level field (2 bytes)
    24+n      CRC-16 (2 bytes)
    26+n      the compressed data

so the data starts at `26+name_length` and not at `24+name_length`.
The header size byte still says `len(header)-2`, so the existing
`bshdr = buf[0]+2` arithmetic finds the right place.

**The parameters always come from the level field, never from the
method name.**  The field holds the number of bits used for the
position and the length of a copy operation, and the decoder is
parameterised accordingly:

    size      = 1 << pos_bits
    ce2       = (pos_bits + len_bits + 1) / 9
    threshold = ce2 + 1
    rotation  = (1 << len_bits) + ce2

The classic `-lzs-` is the `pos_bits=11, len_bits=4` case, which gives
size 2048, ce2 1, threshold 2 and rotation 17 -- exactly what the
existing code hardcodes, so the parameterised decoder is a strict
generalisation of it.  The rotation is the same offset the reference
decoder gets from where its ring buffer starts, so the source index is
`(position + rotation) & (size-1)`.

Only one method value is used for the three parameterised methods:
the method name selects the *algorithm*, the level field supplies the
parameters.

Verified against the four archives in the lhasa fork's
`test/archives/larc333/` (generated by its
`test/make_larc7_test_archives.py`, which is a reference encoder and
so the authoritative description of the bit stream).  All four decode
to the same two members and match the generator's payloads exactly:

| archive | HELLO.TXT | DATA.BIN |
|---|---|---|
| `lz1.lzs` | 79 B, sha `9b9c8d77138b` | 1500 B, sha `9c67837e79dc` |
| `lz2.lzs` | same | same |
| `lz3.lzs` | same | same |
| `lz8.lzs` | same | same |

The listing reports `crc: 0000` for them, as the reference does, and
the real CRC-16 for `-lz5-` and friends.  VC6 and VC4 agree byte for
byte, and the 209 archive corpus is unchanged (`lhacase.py`: 143 exact
/ 53 case-insensitive / 13 different / **0** no-output, and `lha_ab.py`
189 identical / 20 differing with still **0** cases where official
matches lhasa and ours does not).

Two traps, both real:

- **A new method value needs `init_getbits()`.**  The decoder's
  prologue initialises the bit reader per method, and a case that is
  not listed simply never initialises it, so the decode reads
  uninitialised bits and produces garbage of the right length.  This
  is the same shape as the "new provider needs an `IsType()`" trap
  above.
- **The LArc 7 header is not the standard LZH header.**  Reading the
  level field from where the CRC-16 normally is, or starting the
  compressed data two bytes early, gives a decode that is the right
  length and completely wrong content -- no error, no crash.

## LZH: -lx1- (UNLHA32) -- DONE

`-lx1-` is UNLHA32.DLL's experimental format, and it is NOT `-lh6-`
under a different name. The literal/length coding is identical to
`-lh6-` (510 codes) over a 32 KiB window, but the offset coding is
completely different: every block starts with a 2-bit mode selecting
one of four offset coders -- mode 0 raw 15-bit offsets, mode 1 a
fixed 128-symbol Huffman table (code lengths from a breakpoint list),
mode 2 128 offset lengths as raw 4-bit values (three leading 1s mean
a single code follows in 7 bits), mode 3 a 16-symbol Huffman table
decoded like `-lh6-`. Feeding the bytes to either `-lh6-` decoder
truncates cleanly at 11526 of 18340 bytes (both the Lhasa `-lh6-`
decoder and, with the method string alone swapped, the in-house one
-- the in-house LH7 path instead crashed the harness with
0xC0000005, so the offset coding really is a different stream).

Reference is `lhasa/lib/lx1_decoder.c` in the workarea root (Roy Tam
2026, reverse engineered from UNLHA32.DLL v2.50: decode triple
`sub_10013960`/`sub_10013A70`/`sub_10013B40`, block header
`sub_100138EA`). It is vendored as
`src-0.49.17/lhasa/lx1_decoder.c` plus the 2-line `lha_decoder.c`
registration (`extern` + `{ "-lx1-", &lha_lx1_decoder }`, between the
lh6 and lh7 entries, same as upstream). Use-it-directly was the
right call and it needed exactly one mechanical change: the shared
framework files (`bit_stream_reader.c`, `tree_decode.c`,
`lha_decoder.h`) are byte-identical between the workarea `lhasa/`
and the vendored subset, the `LHADecoderType` initializer shape
matches every other decoder, and the only VC6-hostile lines in the
new file are two mid-block declarations in `read_mode3_offset`
(`int k`, `int hi`), now hoisted to the function top. `XacRett.dsp`
and `Makefile.vc4` each gain one unit + rule by hand (never
re-run `genmakevc4.py`; see the lzip note). Routing is the
`FindHeader` scan accepting `hdr[i+4]=='x'` in both `LzhTool.cpp`
and `OpenLzh.cpp`, plus `-lx1-` in the `LhasaDecode` condition --
no method-name normalization, the table lookup is by name.

Trap worth keeping: a synthetic probe made by overwriting the
method string in place fails to OPEN, not to decode -- the level-2
header CRC covers the method bytes, so it must be recomputed (zero
bytes 75-76, CRC-16/ARC over the whole header) after any edit.

Verified: `fixtures/lzh/unlha32-lx1.lzh` lists 1 member at 18340
bytes and extracts byte-exact vs the house `LICENCE`
(sha256 `6c4beace...` full match); 8 truncation/flip/garbage
negatives refuse loud with no output and no hang; the 209-archive
corpus is unchanged (`lhacase.py` 143/53/13/0, `lha_ab.py` zero
cases where official beats ours); VC6 full build 0 FAIL; VC4
compiles all four touched TUs (`LX1_RC=0`, `LHADEC_RC=0`,
`LZH_RC=0`, `OPENLZH_RC=0`; the C4761s are the pre-existing
`set_tree_single(int)` pattern).

## tar: GNU sparse files (old-GNU 'S' + GNU 1.0) -- DONE

Two sparse layouts are decoded, old-GNU 'S' (4 inline pairs of
12-byte octal at raw offset 386 + realsize at 483 + cont flag at
482; continuation blocks carry 21 pairs + flag at 504) and GNU 1.0
(PAX 'x' header with GNU.sparse.name / GNU.sparse.realsize, then a
GNUSparseFile.0/name type-0 member whose data starts with a decimal
inline map whose first value is the pair count). Reference is
toybox-master/toys/posix/tar.c (this tree's study notes live in
%TEMP%/opencode, not the repo): the 'S' branch reads inline +
continuation pairs, the "obsolete" reader eats the decimal map out
of the data stream (any non-digit separates, NUL ends -- which is why
it also accepts the 1.0 newline map), and sendfile_sparse seeks holes
/ truncates on zero-length runs. The writer emits old-GNU 'S' only.

Three findings that cost real debugging time:

- **every data run starts on a 512-byte boundary of the packed
  stream.** A run's leftover tail bytes are NOT the next run's data;
  the reader discards up to the next boundary. Proven by crafting an
  unaligned fixture and watching GNU tar itself shift every run
  (our first back-to-back implementation produced the identical
  shifted garbage -- and matched GNU byte-for-byte doing it).
  Conformant writers pad per run (proved against a GNU-written
  fixture), so this only bites hand-made archives; ours mirrors GNU
  exactly either way.
- **a trailing zero-length pair extends the file.** Both GNU and we
  ftruncate/set-EOF to max(last pair end, realsize): that is how the
  5 GiB 3790.img materialises from a 1.88 GiB stream (17 pairs, last
  one (5368709120, 0)), and how the 100 MB all-zero probe does.
- **GNU tar 1.32 only honours the 1.0 inline map under POSIX magic.**
  The identical member under GNU `ustar  \0` magic extracts dense
  and then hits EOF. Our reader keys on type+name+realsize and
  accepts either magic; the fixtures use the POSIX form to match
  the authentic sample.

Implementation (TarTool.cpp + OpenArchive/OpenTar.cpp, shared with
every .tar.* twin through the virtual TarRead): 'x'/'g' headers are
consumed (never listed); the pending name (`path=` or
GNU.sparse.name) and realsize attach to the next non-x/g/L/N member;
'S' headers decode inline + continuation pairs; 1.0 members decode
the streaming inline map (1M-pair cap, loud refusal past it or on
truncated input); data is written with SetFilePointer seeks (64-bit,
via _get_osfhandle on the CRT FILE*, fflush before every seek) plus
a best-effort FSCTL_SET_SPARSE (spelled out as 0x900C4 so no
winioctl.h is needed; failures ignored), and the file is always
SetEndOfFile'd to the apparent size. A sparse member lists as
`sparse` with the apparent size truncated to DWORD (the house-wide
limit, cf. the 4.4 GB 7z member). Output failures delete the partial
file and fail the whole extraction loudly (no silent desync, unlike
the dense path's skip-on-garbage).

Two traps worth keeping: `GNU.sparse.realsize` is 19 chars, not 18,
and `path` is 4 chars before the `=` -- both key-length off-by-ones
were caught only because the name key (15, correct) worked while the
size key silently never matched. A changed header field needs its
header CRC recomputed (the level-2 rule: zero the common-CRC bytes,
CRC-16/ARC over the whole header) or ReadHeader rejects the synthetic.

Verified: `ia64-3790-firstboot.tar` (workarea root, 2 GB) lists
3790.img at 1073741824/`sparse` and extracts byte-identical to GNU
(cmp EXIT=0 over the full 5 GiB); `fixtures/tar/sparse-oldgnu.tar`
(old-GNU + continuation + trailing zero) and `sparse-1.0.tar`
(1.0 + inline map + trailing zero) and `sparse-xpath.tar`
(`path=` rename) all byte-identical to GNU incl. layout; the
zero-length-pair probe `fixtures/tar/gnusparse.tar` (pre-existing,
untracked) gives a 100 MB zero file both ways; 4 truncation/flip/
absurd-count negatives refuse loud with no output and no hang;
plain `.tar`/`.tgz` regressions pass; VC4 compiles all touched TUs
(`VC4_RC=0`); full VC6 build 0 FAIL.

## BSA/BSN -- DONE

`ARCHIVETYPE_BSA` 80 (`CBsaTool` / `COpenBsa`, with `BsaCodec.cpp` for
the three decompressors and `BsaDecode.cpp` for the container).  One
provider covers BOTH containers, like LZH does for lzh+pma, because
they share the methods and only differ in the directory layout.

Format, as reverse engineered in the `bsabsn/` project in the workarea
root (`bsn_unpack.c` is the reference decoder; its `bsa32.exe` find was
from the 1997 BSA 2.3 tool):

  BSN  global header `FF 42 53 47` + BE16 flags (bit 0x0100 = a NUL
       terminated comment follows), then entries: `FF 42 53 41` +
       BE16 block length + that many bytes of metadata + BE32 CRC-32
       OF THE BLOCK, and the packed data follows the block.  Metadata:
       BE16 flags, 2 bytes method/format (not validated), BE32 time,
       NUL terminated name, [BE32 extra size when flags & 8], BE32
       original, BE32 packed, BE32 file CRC, [BE16 + comment when
       flags & 0x20].  Method from the flags: 0x4000 -> 9 (PPM, and
       bit 0 makes it a "text" member whose LF are written as CR LF),
       0x8000 -> unsupported, else 7.  Sizes 0/0 with flags 0x0A00 is
       a DIRECTORY entry.

  BSA  no global header.  Entry: LE16 header length (0 terminates; a
       lone trailing 00 at EOF also ends the older archives), `AE`,
       method byte, LE32 packed, LE32 original, LE32 time, LE16 w1
       (byte-sum), LE16 w2, LE16 w3, u8 name length, name, NUL, data.
       The header length repeats 22 + the name length, which is what
       `Check` validates.

Methods: 0 stored, 2/3/5/6 the BSA200 LZSS + dynamic Huffman family,
7 LZ77 + dynamic canonical Huffman, 9 PPM.

Traps and findings, all measured:

- **A BSA entry's flag byte is not a method number.**  `BX/BSA.EXE l`
  prints it as a FLAGS bitfield (`7--B---`, `9--B---`), and the same
  writer stores `7` for every compressed flavor, so a PPM stream
  arrives marked 7.  Hence method 7 is tried first and method 9 second,
  which is what the original dispatch does; the original TOOLS cannot
  read those files at all (a `samplep.bsa` from the tool extracts for
  us and is `CRC error` for `BSA.EXE x`).  `flag 9` is NOT PPM: the one
  probe that has it (`bx/gpp9.bsa`) also fails with `CRC error` in the
  real tool, so it stays unsupported and lists as `09?`.
- **Which method produced a stream is only decidable by the checksum.**
  A wrong LZ variant still runs to the requested length and yields
  garbage, so probing "does it produce orig bytes" is not enough --
  m2/m3/m5/m6 all "succeed" on a flag-2 member, and only m2 matches the
  byte-sum.  Use the checksum.
- **The LZ windows are persistent across the entries of ONE archive**
  (both the 128 KiB method-7 window and the 64 KiB method-2/3/5/6 one:
  the originals never clear them), so `BsaCodecReset` runs once per
  archive in `BsaOpen`.  Without it a second archive decoded in the
  same process matches against the previous archive's bytes.
- **The PPM range decoder and the method-2/3/5/6 bit reader over-read
  past the packed end** and expect the following archive bytes, so both
  get a trail buffer (up to 64 KiB of the file after the member, from
  the in-memory image).
- **Trailing data after the last BSA entry is common** (`pk/base3.bsa`
  has 414 junk bytes).  The recon tool calls that "bad entry magic" and
  errors out after extracting everything; we stop parsing cleanly, but
  only once at least one entry has parsed, so a broken FIRST entry is
  still fatal.
- Two off-by-ones of the same family as the tar `realsize` one, both
  caught by fixtures: the BSA name advance must use the raw length byte
  (not `img[pos-1]` after the copy), and the byte-sum is modulo 2^16.

Safety: names are sanitised like the 7z provider (drive letter and
`..` components dropped, separators normalised), members are capped at
256 MB and archives at 512 MB with a loud refusal, and a decode or
checksum failure deletes the member and fails the archive.  Checksums
are verified when the stored field is non-zero (a zero byte-sum is legal
for all-zero members, so it is not treated as "unset"); `szMode` is
`stored`/`m2`/`m3`/`m5`/`m6`/`m7`/`m9`, or `<hex>?` for an unknown BSA
flag.

Verified: **all 86 archives** of the recon corpus in
`%TEMP%\opencode\bsatest` extract byte-identical to `bsn_unpack`
(built from `bsabsn/` as an independent oracle; it covers
`bx/` (incl. the real `PTSDOS.BSN`, 131 members with directory entries
and the m2/m3/PPM variants), `bx2/`, `fall/`, `g0..g4`, `gp`, `m0..m9`,
`ma1`, `mm`, `mp`, `mpb`, `mr1`, `mt2b`, `mt3`, `mt3b`, `new`, `pk/`,
`pts`, `v230` and `xreg`), with the 5 `corrupt/` archives and the two
path-traversal probes (`../evil.txt` and `C:\win\evil.txt`) refusing
loudly with no output and no crash.  Nine of them are tracked under
`fixtures/bsa/`, including the real `PTSDOS.BSN`.  VC6 full build
0 FAIL; VC4 compiles the four new units and `XacRett.cpp` clean; the
zip/7z/rar/lzh/tar/cpio/gca/dgc routing spot checks are unchanged.

## MSCompress (SZDD/KWAJ) and the Cabinet FDI shim

Two independent things were sorted out here, both about the formats
that used to be handed to a system DLL.

**The Cabinet shim now also tries FDI.DLL.**  `fdi/fdi.cpp` is a
runtime shim: it resolves the `FDI*` entry points at run time so that
`CabTool.cpp` stays written against the FDI interface and nothing is
imported statically.  It used to load **`cabinet.dll` only**, but the
Cabinet interface was first shipped as **`FDI.DLL`** (the Windows 95
era name) and later renamed `cabinet.dll`; both export the same entry
points.  The retro targets have no `cabinet.dll`, so the shim found
nothing there and `.cab` support was dead on them.  It now falls back
to `FDI.DLL`.

**The KWAJ variant was being silently mis-extracted.**  `lz32.dll`
only implements the LZ/SZDD variant.  Handed a KWAJ file it does
*not* fail: `LZCopy` treats the input as uncompressed and copies the
bytes straight through, so the "extracted" file was the *compressed*
data and the extraction still reported success.  `MSCompressTool` now
checks the `LZCopy` result and refuses the KWAJ signature outright,
so the failure is honest instead of a corrupt file.  KWAJ is now
implemented as well: see "MSCompress: our own COMPRESS.EXE decoder"
below.

**SZDD fixtures, cross-validated.**  There were none in the tree, so
five were generated from the format description (COMPRESS.EXE's SZDD
and KWAJ formats) and then decoded through **Microsoft's own
`lz32.dll`**, which makes them an independent oracle rather than a
self-made fixture:

| fixture | raw | packed | result |
|---|---|---|---|
| `fixtures/mscompress/SMALL.TX_` | 26 | 44 | match |
| `fixtures/mscompress/TEXT.TX_` | 672 | 195 | match |
| `DATA.BI_` | 1500 | 1511 | match |
| `fixtures/mscompress/REPEAT.TX_` | 6000 | 728 | match |
| `fixtures/mscompress/ONE.TX_` / `fixtures/mscompress/EMPTY.TX_` | 1 / 0 | 16 / 14 | match |

They are tracked under `fixtures/mscompress/`, each with a
`.expected` file holding the original bytes.  The name derivation works
too: `SMALL.TX_` extracts to `SMALL.TXT`, because the character
missing from the compressed name is stored in the header.

**The format facts the clean-room work needs** (from the format
description, and confirmed by the fixtures):

    SZDD header (14 bytes)
      0..7    "SZDD" signature 53 5A 44 44 88 F0 27 33
      8       compression mode, only "A" (0x41) is valid
      9       the character missing from the end of the file name
      10..13  the length of the file when unpacked (32 bit LE)

    the data is LZSS: a control byte with eight flags, LSB first;
    a set flag is a literal byte, a clear flag is a two byte match
    (absolute window position, 4 bit length).  The window is 4096
    bytes of spaces and the write position starts at 4096-16 (4096-18
    for the QBasic variant).  A match is encoded as
    pos low byte then (pos high nibble << 4) | (length - 3).

    KWAJ header: the same 8 byte "KWAJ" signature, then the
    compression method (0-4), the offset of the compressed data and
    the header extension flags.  The methods are: 0 stored, 1 stored
    and XORed with 0xFF, 2 the QBasic LZSS, 3 the LZ+Huffman scheme
    and 4 MS-ZIP, which is DEFLATE in 32 KB blocks with a shared
    history -- and therefore zlib's problem, not ours.

## MSCompress: our own COMPRESS.EXE decoder (no lz32.dll)

`lz32.dll` is gone from the import table: the SZDD and KWAJ formats
are now decoded by `src-0.49.17/MsCompress.cpp` (with the header in
`MsCompress.h`), a clean-room engine written from the published format
description.  It is used by both the extract path
(`MSCompressTool.cpp`) and the listing path
(`OpenArchive/OpenMSCompress.cpp`), so the two can never disagree.

Why: `lz32.dll` only implements the LZ/SZDD variant, is missing on
the retro targets (NT 3.51 has neither `cabinet.dll` nor `FDI.DLL`
either), and copies unknown input through unchanged -- so a KWAJ file
used to be "extracted" to the *compressed* bytes with a success code.

**The formats.**

    SZDD header (14 bytes)
      0..7    "SZDD" signature 53 5A 44 44 88 F0 27 33
      8       compression mode, only "A" (0x41) is valid
      9       the character missing from the end of the file name
      10..13  the length of the file when unpacked (32 bit LE)

    SZDD QBasic variant (12 bytes)
      0..7    53 5A 20 88 F0 27 33 D1
      8..11   the length of the file when unpacked (32 bit LE)

    KWAJ header (14 bytes)
      0..7    "KWAJ" signature 4B 57 41 4A 88 F0 27 D1
      8..9    the compression method (0-4)
      10..11  the offset of the compressed data
      12..13  the header extension flags
      the extensions follow in the order the flags give: the unpacked
      length (4 bytes), an unknown field (2 bytes), a length + data
      block, the file name (8 characters), the file extension (3
      characters) and a second length + data block.
      Methods: 0 stored, 1 stored and XORed with 0xFF, 2 the QBasic
      LZSS, 3 the LZ+Huffman scheme, 4 MS-ZIP (DEFLATE in 32 KB
      blocks with a shared history, which is zlib's problem).

**KWAJ method 3** is the hard one, and two things about it are worth
writing down because both cost real time:

- The data starts with **six nybbles**; the first five are the
  encoding type of the five Huffman length lists and the sixth is
  padding.  **All six have to be read**, even though only five are
  used -- reading five leaves the whole stream misaligned by four
  bits, which shows up as a plausible looking length list and then
  nothing at all.
- The nybbles all come **before** the length lists, not one nybble
  per list.

The five trees, in order, are 16 match run lengths, 16 match run
lengths after a short literal run, 32 literal run lengths, 64
offsets and 256 literals.  Each length list is encoded in one of four
ways (the "type" nybble): type 0 is a fixed length for every symbol,
type 1 is a one bit selector with a delta of 0 or +1, type 2 is a two
bit selector with a delta of -1, 0 or +1, and type 3 is four bits per
symbol.  The first length of a type 1/2/3 list is always four bits.

A match length symbol of 0 means "a literal run follows": the next
symbol from the literal run length tree gives the number of literals
(plus one), and a run of 32 ends the run.  A match is the offset
symbol (six bits) shifted left by six and ORed with six more bits,
and the length is the match length symbol plus two.

**Traps, all of them real:**

- The name derivation had an **off by one on the extension**: `ext`
  points at the dot, so the two characters of the extension are
  `ext[1]` and `ext[2]` and the name ends at `ext[3]`.  The check
  `!ext[2]` therefore tested the *second* extension character against
  zero and the two character extension table never fired: `SMALL.TX_`
  listed as `SMALL.TX` while the extract produced `SMALL.TXT`.  The
  listing and the extract now share one function
  (`MsCompressMakeName`), so they cannot drift apart again.
- **The QBasic header also starts with 'S'**, so the old code
  (`if( head[0]=='S' )` -> append the missing character) appended a
  byte of the *length* as a file name character.  The missing
  character now comes from the header parser, which only sets it for
  the real SZDD signature.
- `MsCompressReadHeader` leaves the file positioned at the
  compressed data and the extract path uses that position instead of
  re-reading the file.

**Verified** against real files, in both VC6 and VC4, byte for byte:

| fixture | format | result |
|---|---|---|
| `fixtures/mscompress/licence-szdd.tx_` | SZDD | 18340 B, sha `6C4BEACE9AD98F65` |
| `fixtures/mscompress/LICENCE-kwaj2.tx_` | KWAJ method 2 | 18340 B, sha `6C4BEACE9AD98F65` |
| `fixtures/mscompress/LICENCE-kwaj3.tx_` | KWAJ method 3 | 18340 B, sha `6C4BEACE9AD98F65` |
| `fixtures/mscompress/APPS.IN_` | SZDD mode **B** (byte 8 = `B`) | 14729 B, byte-identical to the reference `EXPAND.EXE` |
| `fixtures/mscompress/kwaj4-twoblock.da_` | KWAJ 4, two MS-ZIP blocks | 40000 B, byte-identical to the reference `EXPAND.EXE` |
| `SMALL/TEXT/DATA/REPEAT/ONE/EMPTY.TX_` | SZDD | match |

The oracle is the `LICENCE` member of `GPLv2-rar4.rar` (18340 bytes,
sha `6C4BEACE9AD98F65`), so all three real formats are decoded
against a file this tree has already proven.  The SZDD fixtures were
additionally decoded through Microsoft's own `lz32.dll`.

`szMode` is now the real thing: `SZDD`, `SZDD-QB`, `KWAJ-STO`,
`KWAJ-XOR`, `KWAJ-LZ`, `KWAJ-HUF`, `KWAJ-ZIP` (it has to fit in the
eight bytes `INDIVIDUALINFO::szMode` has).

**Two real gaps were found by the `mscompress-expand/` reverse
engineering (see below), both fixed:**

- **SZDD mode B was refused.**  The byte at offset 8 of a real SZDD
  header can be `B` (`0x42`) as well as `A`; the published
  description says only `A` is valid, and our parser rejected `B`
  outright.  `APPS.IN_` is such an archive.  It is the same LZSS
  stream with the write pointer starting at `4096-18` instead of
  `4096-16`, like the QBasic variant and KWAJ method 2.  Both modes
  are now accepted, the method is kept in the header, and the
  listing shows `SZDD-B` for the B variant.
- **KWAJ method 4 only worked for a single block.**  The 16 bit
  length at the start of an MS-ZIP block counts the two `CK` bytes,
  so the raw DEFLATE stream that follows is `clen-2` bytes.  We
  read `clen` bytes, which consumed two bytes of the next block
  header; that is invisible when the archive fits in one block and
  breaks every archive over 32 KB.  The `Z_FINISH` call was wrong
  too: it makes zlib mark the stream finished without copying the
  output into the shared window, so the next block cannot reach
  back into the previous one.  Both use the same pattern as the
  Cabinet MSZIP reader now (`clen-2` bytes and a `Z_NO_FLUSH`
  loop with `inflateResetKeep`).

All four KWAJ methods, both SZDD modes and the QBasic variant are
decoded now, and a fixture for each variant is under
`fixtures/mscompress/`.  The Cabinet format is decoded by our own
code as well, so a `.cab` also works on a target that has neither
`cabinet.dll` nor `FDI.DLL` (NT 3.51); see the Cabinet sections
below.

The reference for the two fixes is the `mscompress-expand/`
project in the workarea root: a C89 `COMPRESS.EXE`/`EXPAND.EXE`
reconstruction that covers SZDD A/B, SZDD-QBasic and KWAJ 0-4 and
was verified against the original DOS programs.  Its `msinflate.c`
is a self-contained raw-DEFLATE reader for KWAJ 4; the tree keeps
using zlib with the shared window, which is the same algorithm.

## Cabinet: our own decoder (the container, and the none and the MSZIP methods)

`src-0.49.17/CabDecode.cpp` (with the header in `CabDecode.h`) is a
clean-room decoder for the Microsoft Cabinet format, so that a cabinet
can be opened on the targets that have neither `cabinet.dll` nor
`FDI.DLL` (NT 3.51 has neither).  The container, the `none` method and
the MSZIP method are done; the Quantum and the LZX methods are not yet,
so a cabinet that uses one of them is still left to the system decoder
when the target has one at all.

**The container.**  All the multibyte fields are little-endian:

    CFHEADER   the fixed part (36 bytes), then, when the reserve flag
               is set, the sizes of the three reserve areas and the
               header reserve area itself, then the names of the
               previous and of the next cabinet of the set
    CFFOLDER   coffCabStart(4), cCFData(2), typeCompress(2) and the
               reserve area of the folder
    CFFILE     cbFile(4), uoffFolderStart(4), iFolder(2), date(2),
               time(2), attribs(2) and the NUL terminated name
    CFDATA     csum(4), cbData(2), cbUncomp(2), the reserve area of
               the block and the data

The header flags are 1 (the previous cabinet of the set is named), 2
(the next one is) and 4 (the reserve areas are there).  The names come
**after** the header reserve area, not inside it -- a cabinet with the
reserve flag set and no names in the set is the normal case, and the
reserve area is then just vendor data.

**The checksum of a data block** is not a CRC: the 32 bit words of the
data are XORed together, the bytes that are left over are packed into
the last word, and the four bytes of the block header that hold the
two sizes are XORed in as well.

**MSZIP** is a raw deflate stream per block, with the two byte "CK"
signature in front of it, and **the window is shared by the blocks of
a folder** -- that is the whole point of the method, and it is where
the first attempt failed:

- **zlib's `inflateReset` drops the window.**  In zlib 1.2.13 it
  clears `wsize`, `whave` and `wnext`, so the second block of a
  folder cannot reach back into the first one and the decoder stops
  with "invalid distance too far back".  `inflateResetKeep` is the
  one that keeps the history, and that is the one to use.
- Every block is a **complete deflate stream of its own**, so the
  state is reset between the blocks but the window is kept.  (Python's
  `zlib.decompressobj` cannot be used to look at this: it cannot be
  reused after a stream has ended, so it returns nothing at all for
  the second block, which is a property of the Python class and not
  of the format.)

**The system decoder is kept as a fallback**, so nothing that worked
before stops working.  It is only reached when our own decoder refuses
the cabinet.

Verified against Microsoft's own decoder and against the files that
`makecab.exe` produced:

| cabinet | method | result |
|---|---|---|
| `CbsPersist_20261014113909.cab` (Windows) | MSZIP | 20746185 B, byte for byte the same as `expand.exe` |
| `Appraiser_AlternateData.cab` (Windows) | MSZIP | three files, byte for byte the same as Microsoft's `cabinet.dll` |
| `test_MSZIP.cab` (`makecab`) | MSZIP | three files, byte for byte the originals |
| `test_LZX.cab` (`makecab`) | LZX | three files, byte for byte the originals (the system decoder still does this one) |

**Still open:** nothing.  All four methods (none, MSZIP, LZX and
Quantum) are decoded by our own code now; see the two sections below.

**The listing had a parser of its own**, and it only accepted an
archive whose `cbCabinet` field was exactly the size of the file, so
every cabinet that is not exactly one cabinet long listed as empty:
the `Appraiser`, the `DesktopTargetCompDB` and the `FoDMetadata`
cabinets of this machine all listed 0 members while the extraction
worked.  The listing now uses the same parser as the extraction
(`CabReadHeader`), so the two can never disagree.

The window sizes are covered by the fixtures: `fixtures/cab/` has one
cabinet per LZX window size (15 to 21) and one per Quantum window size
(15 to 21), and all of them give the same 18340 bytes as the `LICENCE`
member of `GPLv2-rar4.rar`.

## Cabinet: the LZX method (our own decoder)

`src-0.49.17/CabLzx.cpp` (with the header in `CabLzx.h`) is a
clean-room decoder for the LZX method of the Cabinet format.  The
stream is a bit stream divided into frames of 32 KB, and each frame is
divided into blocks, and every block starts with its type (1 is the
plain one, 2 is the one with its own little tree for the offsets and 3
is the one that is stored as it is) and its length.

The trees are read with a "pre tree", whose twenty code lengths are
stored in four bits each, and which then says how the code lengths of
the real tree are coded: a symbol of 17 is a run of zeros, 18 a longer
run of zeros and 19 a run of the length of the symbol before.

Match offsets are not coded as they are: a "position slot" and a few
extra bits give the offset, and the three offsets that were used last
are kept for the three first slots.  The base of every slot is worked
out from the rule in the reference, so the table of 290 numbers does
not have to be a list.

The "intel" translation of the x86 call instructions is undone a frame
at a time, and the last ten bytes of a frame are left alone.

**Two traps, and both of them cost real debugging time:**

- **The bits of the stream come from the top of sixteen bit words, and
  the two bytes of a word are in the file in the other order.**  The
  first byte of the file is the LOW byte of the word, so the word has
  to be put together as `(second << 8) | first`.  Reading the bytes
  as they are shifts the whole stream by eight bits, and then every
  block header reads as a type that does not exist (5) with a length
  of twelve million.  The Quantum method reads its words the other way
  round, so the two methods cannot share the reader.
- **The window position has to be moved on by the length of the
  match, and the copy loop has to use a copy of that length.**  Using
  the length after the copy loop has counted it down to zero makes
  every match produce nothing, and the frame then comes out far too
  short.

Verified against Microsoft's own decoder and against the files that
`makecab.exe` produced:

| cabinet | result |
|---|---|
| `fixtures/cab/LICENCE-lzx.cab` | 18340 bytes, the same as the `LICENCE` member of `fixtures/rar/GPLv2-rar4.rar` |
| `DesktopTargetCompDB_Neutral.xml.cab` (Windows) | 422698 bytes, the same as Microsoft's `cabinet.dll` |
| `FoDMetadata_Client.cab` (Windows) | 338 files, 2677274 bytes, the same as Microsoft's `cabinet.dll` |
| `test_LZX.cab` (`makecab`) | three files, the same as the originals |

## Cabinet: the Quantum method (our own decoder)

`src-0.49.17/CabQuantum.cpp` (with the header in `CabQuantum.h`) is a
clean-room decoder for the Quantum method, the last of the four.

Quantum is an arithmetic coder: a symbol is read from one of eight
models, and the models are kept up to date as the symbols come.  A
literal is coded with one of four models of 64 symbols each, and a
match with one of three models, the last of which codes the length as
well.  The models are halved and put in order again when their
frequencies have grown too big, which is the part that has to be done
exactly the same way as the writer did it, or the stream goes out of
step.

The bits come from the top of sixteen bit words here too, but the two
bytes of a word are in the file in the same order, so a word is read
as they are.

The data of a folder is a series of frames of 32 KB.  At the end of a
frame the bits are put back in line with the bytes, and the padding
that follows is skipped by looking for the byte 0xFF, which the writer
puts at the end of every block.  That is why the Quantum path of the
folder reader has to hand the decoder that byte.

| cabinet | result |
|---|---|
| `fixtures/cab/LICENCE-quantum.cab` | 18340 bytes, the same as the `LICENCE` member of `fixtures/rar/GPLv2-rar4.rar` |
| `fixtures/cab/LICENCE-mzsip.cab` | 18340 bytes, the same |

## CAB: a Windows Update "delta" container, and 7-Zip equivalence

`Windows11.0-KB5127690-x64-NDP481.cab` (96,721,052 B) is a Windows Update
container: one folder, `typeCompress` 0x1503 (LZX, window bits 21), 4240
CFDATA blocks, 2733 members named `0`..`2731` plus `_manifest_.cix.xml`,
and 10,648 bytes of trailing data past `cbCabinet` (7-Zip warns about the
tail and extracts anyway; so do we).

**Our decoder is equivalent to 7-Zip on it: 2733/2733 members are
byte-identical, total 138,921,528 B.** Measured against an authentic
`7za.exe` 25.01 (the `-extra` package's standalone build, itself unpacked
with our own 7z provider). Both list the same names and sizes and report
`LZX:21`; `comp` and `crc` are 0 in both, because a CAB stores neither per
member.

Independent second proof, needing no external archiver: the manifest
records a SHA-256 for every **source** payload, and our extraction matches
**2732/2732** of them, so the LZX decode is byte-exact against the
packager's own hashes.

**What the manifest is, and why `expand.exe` output looks different.**
Each `<File>` carries `<Delta><Source type="RAW|PA30" name="N">`, where
`N` is the numeric CAB member and the type says what to do with it. Of the
2732 entries **1605 are `RAW`** (member == final file) and **1127 are
`PA30`** (a delta that `expand.exe` applies before renaming to the
manifest path). `expand.exe` yields all 2732 final files, verified against
the manifest SHA-256 (2732/2732). A plain archiver - 7-Zip and ours -
never reads the manifest: it emits the 2733 raw members under their
stored numeric names. That is the expected behaviour, not a decode
defect, and it is why a name-based compare against `expand.exe` reports
~1127 "mismatches" while a source-hash compare reports 0. `expand.exe`
also does not write `_manifest_.cix.xml` into its output, so an oracle run
must take the manifest from our extraction. PA30 is an update-patching
feature, not an archive format: deliberately NOT implemented.

Routing note: for this file the system decoder is never reached.
`CabCanDecode` accepts `CAB_COMP_LZX`, so `CabExtractAll` (our own
`CabLzx`) does the work, and the DLL imports neither `cabinet.dll` nor
`FDI.DLL`.

## GCA: the new SDK (the GCA3 format and the encrypted archives)

`src-0.49.17/GcaSDK/` now holds a decoder that was written from the
format description in `GcaSDK/GCA_FORMAT.md` (the reverse engineering
of `gcac.exe` 0.9k, with the verified points marked as such).

What it brought:

- **The `GCA3` container.**  The old SDK only knew the `GCAX` one, so
  **90 of the 145 sample archives now extract** where none of them did
  before -- and none of the 55 that worked changed (0 regressions).
- **The encrypted archives**: the cipher, the key derivation and the
  encrypted directory.

The password is taken the same way as everywhere else: `-p<password>`
on the command line, and a key file as `-p#<file>` (the key file is
hashed with SHA-1 and the lower case hex digest is used as the
password, which is exactly what `gcac.exe`'s `-k` switch does;
`-p##text` means the literal text).

The SDK does **not** ask for the password: it reports that the archive
needs a key and stops, so the provider has to hand the password over
*before* the archive is read.  The order is the same as the YZ1
provider uses, and it matters: the archive is first read **without** a
password, so that a plain archive never opens the password dialog; only
when it turns out to be encrypted is the password that came in on the
command line tried (it never opens the dialog either), and only when
that is missing or wrong is the user asked.

The check that decides whether a file is a GCA archive at all uses only
the password that came in on the command line (never the dialog,
because the check runs while the archive is being routed) and falls
back to the signature, since an encrypted archive has no readable file
list at all.  The listing behaves like the YZ1 one: it uses the
password that came in on the command line and never asks, so an
encrypted archive lists as 0 members unless the password was given
with -p.

A wrong password fails loudly: the provider remembers that the archive
was encrypted and the extraction returns false instead of quietly
producing nothing.

Two things were needed to make it build:

- `GcaSDK/gca_crypt.cpp` and `GcaSDK/gca_sha1.cpp` had to be added to
  `XacRett.dsp` and `Makefile.vc4`; without them the link failed with
  seven unresolved externals.
- `gca_arc.cpp` used `vector::assign` with an iterator range, which the
  1997 STLport of the VC4 build does not have; the copy is done by
  hand now.

Verified: the plain, the password and the key file archives of the
`ctest` corpus give the same 2537600 bytes in the VC6 and the VC4
build, and the whole corpus of 145 archives shows 0 regressions against
the old SDK.

**Re-synced on 2026-10-24** from the `gca` project, which owns this SDK
(the copy in the workarea root `GcaSDK/` is that project's tree).
`gca_arc.cpp` and `gca_api.cpp` gained:

- **the legacy `GCA0`/`GCA1` containers**, header variants 2 and 3: the
  rotated 32 byte entries (an entry carries the metadata of the
  *previous* member and the CRC/sizes of the *next* one), the 12 byte
  first-member record, the trailer CRC over everything up to its four
  zero bytes, and **encrypted version 6** (`+0x10..hdr-1` under
  `<password>Header`, a member's payload under `<password><stored
  name>`, a solid payload under `<password>`);
- **directory members are created as directories** - a member with
  attribute bit `0x10` used to be written as an empty file;
- the **`GCA3` directory CRC is validated**
  (`gcaDirCrc(hdr, flags, body, bodyLen, numFiles)` against `+0x14`);
- a **solid archive whose first member is empty** decodes, which is why
  the guard in `gcaDecodeFile` is `e.expSize == 0 && !solid` and not
  the plain `e.expSize == 0`.

Measured on the legacy fixtures (now in `fixtures/gca/`):
`gcatxt.gca` (GCA0), `gcasdk_v09d.gca` (GCA1 solid) and
`gcacv09e_{plain,solid,none}.gca` already decoded before the re-sync,
but `gcacv09e_encrypted.gca` (`-p fixture`),
`gcacv09e_encrypted_solid.gca` and `gcacv09e_encrypted_key.gca`
(`-p#gcacv09e_key.bin`) produced **0 files**.  All eight now extract
byte-identically to `gcac.exe` (and the modern side is unchanged: the
17 extractable `fixtures/gca` archives plus the two key-file ones match
`gcac.exe`, `gca_compare2.py` reports 0 regressions).  An empty
directory member now comes out as a directory, checked against
`gcac.exe` on a folder archive.

**When re-syncing, re-apply the VC4 rule**: `std::vector::assign(first,
last)` does not exist in STLport 2.033, and the new code uses it twice
(`out` in `gcaDecryptImage`, `arc.plain` in the version 6 path), so
both are a hand `clear`/`resize` + `memcpy` here.  Nothing else the new
copy needs is VC4-hostile (`VC4_RC=0` for both units).

Do **not** re-apply the old `plainFlags` clearing from
`gcaDecryptImage`: clearing the crypto bits in the decrypted image
changes the input of the new `GCA3` directory CRC, and an encrypted
modern archive then refuses to open.  Measured with a probe build of
the new SDK that has the clearing added: `g_pw.gca` and `e_my.gca`
return `OPEN_FAILED` where the unmodified build returns `EXTRACT_OK`.

## The command line password, and the listings

`-p<password>` on the command line sets one static,
`CTool::m_pPassArg`, and `CTool::GetPassword()` returns it without
opening the modal dialog, so a batch or headless run works for every
provider that asks for a password.

`CTool::GetPasswordArg()` is the same thing without the dialog: it
returns the command line password or NULL, and it never prompts.  The
listing paths use it, because a listing must never block on a dialog:
the YZ1 listing hands it to the engine's `MessINPUT` hook and the GCA
listing hands it to the SDK as the archive password.  So an encrypted
archive lists as 0 members when no password was given, and lists its
members when one was -- with no prompt either way.

The password dialog can now be cancelled with its title-bar Close
button (also Esc / Alt+F4): `PassProc` ends the dialog on
`WM_COMMAND IDCANCEL`, `WM_CLOSE` and `WM_SYSCOMMAND SC_CLOSE`.
Official 0.49.17 only handled `IDOK`/`IDC_MASK`, so DefDlgProc's
close-button `IDCANCEL` notification fell through and the dialog
stayed open.  `GetPassword()` now clears `m_pPass` before
`DialogBoxParam` (it used to leave a dangling pointer) and allocates
an empty string for any non-`IDOK` result, preserving the existing
empty-password semantics for callers such as ZIP's and ALZ's 3-try
loops.  A file-static `s_passCancelled` latch (cleared by
`SetPasswordArg()` at every new `XacRett()` call) makes later
`GetPassword()` calls in the same operation return the empty string
without reopening the dialog, so clicking X once discards the
prompt instead of showing it up to three times.  Verified with a
live-dialog harness posting `WM_SYSCOMMAND SC_CLOSE`, `WM_CLOSE` and
`WM_COMMAND IDCANCEL` to HKI, RAR5 and ZIP/AES dialogs on VC6 and
VC4: each closes and aborts the operation without a crash or hang,
a second `XacRett()` call in the same process prompts again, and
typing `secret` + `IDOK` still extracts byte-exactly.  VC6/VC4/Win64
builds pass.

## DGC (the ".dgc" archives of the DGC Archiver)

`ARCHIVETYPE_DGC` 74 (`DgcTool.cpp` + `OpenArchive/OpenDgc.cpp`, with
the engine in `DgcDecode.cpp`).  The format is described in
`dgca/NOTES-dgca-format.md`, which was reverse engineered from
`dgcac.exe` 0.9k.

The container is a tree of chunks: a 32 byte header (the id, the
header size, the payload size, two reserved words, the flags, the
alignment, the CRC-32 of the payload and the CRC-32 of the header with
the last field zeroed) and a payload that is the concatenation of the
children, each padded to the next 16 byte boundary.  The tree is

    DGCA
    +- DATA    the file payloads
    |   +- DGCC   the compressed blocks
    +- INFO    the metadata
        +- IARC   the archive index (80 bytes)
        +- IFDT -> DGCC   the index table (64 bytes per entry, transposed)
        +- IFNM -> DGCC   the name list

The compressed blocks are a context mixing entropy coder, an LZ stage
that permutes the token buffer and an LZ77 with an implicit distance,
in that order; the "column" method splits the data into interleaved
columns that are delta transformed and compressed one by one.

**Two things are worth knowing about the index.**

- The **"compressed size" and the offset of the index are not to be
  used**: they differ between a stored and a compressed archive of the
  same files.  The records are laid out one after the other in the
  data area and every one of them is as long as the entry's original
  size, so that is how the data is found.  The index's own fields are
  still shown in the listing, because that is what the tool prints.
- The **CRC-32 in the index is the oracle**.  The reference unpacker
  that comes with the recon is an older build and it decodes the
  compressed blocks wrongly -- it prints `MISMATCH` against the index
  for every compressed archive -- so the index is what the extraction
  is checked against.

The names are UTF-8 and the paths use backslashes, so they go through
`kiutil::utf8toAnsi` and `kiutil::pathMake` like the other providers.

**The encryption is supported** (`src-0.49.17/DgcCrypt.cpp`).  An
encrypted archive has every `DGCC` record encrypted - the 32 byte chunk
header AND the payload - while the outer chunk headers (the `DGCA`, the
`DATA`, the `INFO`, the `IARC`, the `IFDT` and the `IFNM`) are in the
clear, so the tree can still be walked and only the records have to be
decrypted one by one.  Two keys are used, and both are stretched over
39 rounds before they seed the MT19937 of the key stream:

    the chunk headers:  SHA-512( 8 zero bytes | password )
    the payloads:       SHA-512( the plaintext header | password )

The cipher is a self inverse XOR stream with one feedback byte.  Three
traps, all of them real:

- **the SHA-512 is the standard one, but its state is byte reversed.**
  `getState` returns the 64 raw bytes of the state with every 64 bit
  word's low dword first, so the digest comes out reversed per 8 byte
  group.  The padding's length field is **16** bytes wide (the high
  dword is zero), which for a short message is the same as the
  standard 8 byte field.
- **the "scratch" buffer of the key stream overlaps the upper half of
  the 128 byte rolling state**, so every feedback byte is stored
  TWICE and the hash of the rolling state sees it twice.  Getting this
  wrong breaks the key stream from the third prng call on - the first
  32 data bytes still match.
- **the decrypt's feedback byte is the ORIGINAL byte, not the
  decrypted one.**  The encrypt feeds back `plaintext ^ k1` and the
  decrypt feeds back `ciphertext ^ k2`, and those are the same value,
  so the cipher is its own inverse - but only if the feedback is taken
  from the input, not from the output.

The password comes from `-p<password>`, and a key file from
`-p#<file>`: the file's content is hashed with SHA-512 and the hex
digest of the hash is the password (the same thing the archiver's `-k`
switch does).  The listing uses the command line password only and
never asks, so an encrypted archive lists 0 members without one; the
extraction asks for it (like the YZ1 and the GCA do) and a wrong
password fails loudly with 0x8003.

**The recovery data is supported too** (a `DGCR` chunk).  A `.dgcr`
file is an archive with the recovery data appended, so the provider
takes it as an archive (`IsType` knows the extension) and uses the
recovery data on the fly.  The `DGCR` chunk holds an `INFO` chunk (the
parameters) and a `DATA` chunk with a 2 dimensional parity code over
the archive's 4 byte words:

    the archive = pages x rows x 256 columns of 4 byte words
    part 1 (rows*cols words): for every (row, column) the XOR of the
            words of all the pages
    part 2 (pages*rows words): for every (page, row) the XOR of the
            words of all the columns

The column parity locates the damaged words and the row parity says
which page they are in; the `INFO` chunk holds the archive's checksum
(the bytes in front of the `DGCR` chunk), which is the final check.  The
parity table is encrypted with the fixed key of the cipher (the
password `SecureCryptograph` and 8 zero bytes) and the three parts are
encrypted one after the other with the same cipher object, so the key
stream runs over the whole recovery data.

Two things are worth knowing:

- **the recovery data covers the archive AS IT IS STORED**, i.e. the
  encrypted bytes of an encrypted archive, so the repair has to happen
  BEFORE the decryption.
- **the repair runs before the checksums are read**, because a damaged
  word can be a checksum field - the `DGCA` chunk's own CRC is checked
  right after the repair and passes again.

**The column method** (the tag 2 blocks) is supported, and it hides a
trap that cost a real bug here: the block is split into `stride`
interleaved columns (column k = the bytes at k, k+stride, ...), every
column is delta transformed on its own (order 0/1/2, the flags' bits
16..19) and coded as its own tag 1 block with its own flags and
params.  **The columns of the last row are SHORTER when the size is
not a multiple of the stride** - the tool gives stride 12 to a 131072
byte block, which is 8 columns of 10923 bytes and 4 of 10922 - so the
de-interleave has to walk every column to its own length:

    out[i*stride + k] = col_k[i]      while i*stride + k < total

Walking `total/stride` rows instead drops the tail of the longer
columns: the output is `total % stride` bytes short and those bytes
stay zero, so the member's CRC fails.  It stayed hidden because the
tool's 1441792 byte blocks end on all-zero data (`zero.bin`), where
dropping zeros into zeros is invisible.  `fixtures/dgc/dgca110-column.dgc`
is the minimal authentic case: one 131072 byte `mat16.bin`, stride 12,
`total % stride` = 8, made with `dgcac.exe a dgca110-column.dgc mat16.bin`.

**The match coder** (the params' bit 1, `DgcCmMatch`) is implemented
too, so an older note here that called it "not implemented" is
retired.  The tool switches it on for very uniform columns
(`spread(delta1) < 5`); it walks the same 9 bit tree as the literal
coder but updates `lit[]` in the main loop instead of using the
prepare/restore passes.  It is exercised by the recon's `all.dgc` /
`fl2.dgc` blocks (`params` `46443322`), which decode byte exact.

One more correction to the format notes: **the recovery table's part 3
is not used by either reader**, and the recon's own notes disagree
about what the writer puts there (the row block offsets in section 7.1,
the CRC-32 of every row in section 12.5).  Nothing depends on it.

**Malformed input is refused, not followed.**  A corrupt chunk header
could declare a payload far larger than the file, and the walk (and its
CRC-32) followed it straight out of the image: an 1808 byte `.dgc` whose
root payload size says `0x7FFFFFF0` crashed the DLL with 0xC0000005 in
BOTH listing and extraction.  A chunk is now required to fit inside its
parent (and the parent inside the file) before it is recorded, the chunk
CRC refuses a chunk that runs past the image, the DGCC child walk
bounds its payload the same way, and the recovery table's
`rows*cols + pages*rows + rows` size check is done in 64 bits so a
corrupt `DGCR` header cannot overflow it.  A one byte truncation used to
extract "successfully" from a one byte out-of-bounds read (the `IFNM`'s
trailing padding) and is now refused as well.

Two more of the same family, both worth remembering because the check
looks right when you read it:

- **a size check of the form `p + 32 + ps > end` can be defeated by the
  wrap.**  With `ps = 0xFFFFFFE0` the sum comes back to `p`, the loop
  never advances and the DLL spins forever - the top level `DGCR` scan
  and the `.dgd` chunk walk both did this on a 1808 byte file.  The
  comparison has to be the subtraction form, `ps > end - p - 32`, which
  cannot wrap.
- **the `.dgd` part count is a file value** and `DgdCombos` indexes
  `g_combo[ncombo][part]`, whose row is `DGD_MAX_PART` (64) long, so a
  `.dgd` claiming more parts wrote past the row; it is refused now.

**The spanning files are supported too** (`ARCHIVETYPE_DGD` 75,
`DgdDecode.cpp` + `DgdTool.cpp` + `OpenArchive/OpenDgd.cpp`).  A file
that is too big for a single archive is split into parts, and every part
is a chunk tree of its own:

    DGCD  (the root)
    |-- INFO  (116 bytes)
    |     +0x00 u32  the flags, bit 0 = encrypted
    |     +0x04 u32  the index of this part
    |     +0x08 u32  the number of the parts
    |     +0x10 u32  the size of this part
    |     +0x18 u32  the size of the whole file
    |     +0x20 64B  the SHA-512 of the whole file
    |     +0x60 u32  the length of the name
    |     +0x64      the name (UTF-8)
    |-- DFDT  (32 bytes)  the date and the time of the file
    `-- DATA  (this part's bytes, not compressed)

The parts are named `<base>%04d.dgd` and a `.dgdr` has the same
structure with a `DGCR` chunk (the recovery data) appended.  The parts of
two different files can lie in the same directory, so the parts are
told apart by the SHA-512 of the whole file and by the number of the
parts, and the combinations whose part sizes add up to the size of the
whole file are tried one after the other until the SHA-512 of the
reassembled file matches.

The encryption is the one of the archives, but the keys come from the
material of the INFO chunk:

    the 92 bytes of the material at INFO+4: SHA-512( 8 zeros | password )
    the name, the DFDT and the DATA:
            SHA-512( the plaintext 96 byte material | password )

and the name region, the DFDT and the DATA each get their own key
stream.  The password comes from `-p<password>` and a key file from
`-p#<file>` (the hex text of the SHA-512 of the file, like the GCA).

The recovery data of a `.dgdr` covers the bytes of the `.dgdr` in front
of its `DGCR` chunk, so a damaged part is repaired before it is used.

Verified: the six files in `fixtures/dgd/` (the plain pair, the pair
with the recovery data and the encrypted pair) all give the same
86016 byte file, byte for byte, in the VC6 and the VC4 build.  The
control: the same damage in a `.dgd` is NOT repaired (the extraction
fails with 0x8003 and writes nothing) while the same damage in a
`.dgdr` is repaired by the parity table and gives the byte-exact file.

Verified: the twelve archives in `fixtures/dgc/` give every file
byte for byte identical to the one the recon's `dgcunp.c` writes,
`names.dgc` included (5981 entries and their Japanese names), in the
VC6 and the VC4 build.  `dgca110-column.dgc` is the column method case
above: before the de-interleave fix it extracted NOTHING while `dgcunp`
gave the 131072 byte file.  The encrypted one
(`dgca110-password.dgc`, the password `password`) gives a file that is
byte identical to the one of the plain archive of the same tree, and
the archives that the archiver's command line tool makes with `-p` and
with `-k` decrypt the same way.

The recovery data is verified with a control: the same damage in the
data area, the index table, the name list, the archive index and a
chunk header is repaired by the `.dgcr` file (all five give the
byte-exact file) and is NOT repaired without it (all five fail), in
the VC6 and the VC4 build.

## ALZ (ALZip) -- the 8.0 container, split volumes and ZipCrypto

The ALZ provider was re-cut onto a shared chain reader.  `AlzDecode.h/.cpp`
(ASCII, new) owns the volume stack and the member walk; `CAlzTool::Extract`
(`AlzTool.cpp`) and `COpenAlz` (`OpenArchive/OpenAlz.cpp`) both drive it, so
listing and extraction can never disagree.  Reference is seb3773/alzgg
(`alzgg/`, external tree, never vendored) plus its `FORMAT-ALZ.md`; the 86
archives of `alzgg/packed_alz_8.0/` are the fixtures.

**Format, verified byte by byte on the corpus:**

    8   "ALZ\001" + 4 bytes (byte 6 = volume index, not used)
        member: "BLZ\001" | name_len u16 | attr u8 | dos_time u32 |
                fd u8 | 1 unknown (0)            <- 9 fixed bytes
        when fd & 0xF0:  method u8 | 1 unknown | crc32 u32 |
                         csize nb | usize nb      (nb = fd>>4, 1/2/4/8)
        name (code-page bytes, NOT NUL terminated)
        12-byte ZipCrypto verifier when fd & 1, then csize bytes of data
    16  "CLZ\001" + 8 zero + "CLZ\002" (last volume) / "CLZ\003"

Data region is `[8, filesize-16)` per volume; continuations are
`<base>.a00`, `.a01`, ... (`.a00` is volume 2) and are not named in the
archive.  `fd` bit 0 = encrypted; high nibble 0 means no optional part, no
data, and the name starts right after the fixed part (empty files and
directory entries).

* `crc32` is over the UNCOMPRESSED data, and `csize` EXCLUDES the 12-byte
  verifier -- `Extract` does `csz += 12` before `read_init`, which subtracts
  it back on success (same as the old code and the format doc).
* The verifier's last two bytes, low first, are `crc >> 16`, i.e.
  `plain[10] = crc>>16`, `plain[11] = crc>>24`.  The cipher is plain
  ZipCrypto, so the tree's decrypt_byte/update_keys/zdecode is reused.
* ALZ 8.0 passwords in the corpus are `secret` (`-psecret`).  Do NOT reuse
  the EGG passphrase `password` -- different lot, and it fails ALZ.
* Attr bits map to the house string as `"----W"` with `[4]='R'` (0x01),
  `[2]='H'` (0x02), `[3]='S'` (0x04), `[1]='D'` (0x10), `[0]='A'` (0x20).
  Directory entries are `fd` hi = 0 + attr 0x10 and become
  `CreateDirectory(pathMake(name))`.

**Three traps, all measured here:**

* **`read_init` must RETURN.**  It is `bool` and the first splice lost
  `return ans;`, so it fell off the end and returned stack garbage: every
  encrypted archive failed with `rc=0x8013`, wrote nothing, and the
  password path looked broken.  Same class as the `T var()` traps above --
  after any splice, check that every non-void function still ends with a
  return.
* **A lister must skip the member's data.**  `AlzNextMember` expects to be
  at a header, so returning a member without `AlzSkipMember` makes the next
  call read member data as a header: `meta_alz_m1.alz` listed 1 of 10
  members.  Extraction was unaffected only because the decoder consumes
  exactly `csize` bytes, which hid the bug from the extract path.
* **The optional part starts one byte later than it looks.**  The fixed
  part is NINE bytes (one unknown byte after `fd`), so method/crc sit at
  fixed+9/+11, not fixed+8/+10.  Reading crc one byte early gives
  `0x575A2400` where the header says `0x50575A24`, and the member stops
  listing as deflate.

Behaviour decisions (deliberate, consistent with the ZIP house pattern):
unsupported methods 1/3 (bzip2 / deflate3) are skipped and never listed
(the CLI aborts); a CRC mismatch deletes the output, continues, and makes
the archive fail; a wrong password is three `GetPassword()` tries and then
delete + fail (the old code returned true with no file); a structural error
or a missing continuation volume fails with no output.

**Verified:** every archive in `packed_alz_8.0` gives the corpus content
byte for byte -- 78 pass the full list+extract+hash check; 2 need more than
20 MiB and were verified separately (50 MB and 4.4 GB of zeros; the 4.4 GB
one shows `dwOriginalSize` truncating to a DWORD, a house-wide limit); 2
use a `euro` password that is fed as ANSI `0x80` and cannot be typed on a
cp950 ACP; 2 (`unicode_basic*`) store cp1252 single-byte accents that this
ACP cannot represent -- 2 of their 3 members still extract byte-exact and
the third is `?`-mangled by the WRITER itself (the stored name is literally
`???`).  Negatives: truncated, bad magic, header-only, junk after the
magic, flipped payload byte, missing `.a05` of a 16-volume chain -- all fail
loudly, no partial file, no hang, no crash.  VC6 and VC4 compile the three
units clean.

The old `BLZ`/`size_len` parser (`read_header`/`doHeader`, `FILE *zip`) is
left in place but is unreachable: it describes a different (pre-8.0) header
layout for which no fixture exists.

## EGG (ALZip) -- the 8.0 container and the five block methods

`ARCHIVETYPE_EGG` 76 (`EggTool.cpp`, `OpenArchive/OpenEgg.cpp`), with the
container and the codecs in `EggDecode.h/.cpp` and the AZO decoder in
`EggAzo.h/.cpp`.  Reference is seb3773/alzgg (`alzgg/src/egg.c`,
`egg_azo.c`, `egg_lzma.c`, `egg_bzip2.c`, `FORMAT-EGG.md`); the AZO file is
a decode-only port, the rest are clean-room rewrites of the observed
format.  Registered right after ALZ, and `IsType("egg")` is implemented so
the extension always wins pass 1.

**Format.**  `EGGA` + 14 bytes, then a prefix section (`Split`, `Solid`,
`Dummy`, `Skip`, `Global Encrypt`) closed by an END marker or by the first
FILE header, then members, then archive-level `Comment`s, then a final END
marker that must be the last byte.  A member is `FILE` (file id + u64
size), sub-headers (`Filename`, `Comment`, `Windows File Info` = FILETIME
+ attribute byte, `Encrypt Info`) closed by END, then blocks; sub-headers
may resume between blocks.  A block is an 18-byte header (method, hint,
usize, csize, crc32), a 4-byte END marker, then the payload.  An extra
field is `flags(1) + size(2|4)`; `flags & 1` selects the 32-bit size.
Filename flags: `0x08` = 2-byte locale, `0x10` = 4-byte parent path id.
Attributes are EGG's own bits: 0x01 R, 0x02 H, 0x04 S, 0x08 symlink,
0x80 directory.  The block CRC-32 is over the block's UNcompressed bytes;
there is no member-level CRC.

**Block methods**: 0 store, 1 raw deflate, 2 bzip2, 3 AZO, 4 LZMA.  Store
requires `csize == usize`; deflate is zlib raw (`inflateInit2(-15)`);
bzip2 is `BZ2_bzBuffToBuffDecompress`; LZMA blocks start with 9 bytes
(constant `04 41 05 00` + the 5 SDK props) followed by a raw stream with
**no end marker**, decoded with `LzmaDecodeStream(..., exact=true)`
(the shared engine's 64 MiB dictionary cap applies; the writer uses 16
MiB).  AZO: `'1'`, a flags byte, then 12-byte big-endian slices
(decompressed size, compressed size, size XOR check); `bcs == bus` is a
stored slice; every slice restarts the models/history; flag bit 0 means
the x86 call filter, decoder direction (`addr -= i`, step 5, 0xE8/0xE9
with a 0x00/0xFF high byte).

**Volumes.**  `Split Info` carries the header ids of the previous and the
next volume; the `.egg` files of the directory are indexed by header id,
the chain is walked from the head through `next`, and only the first
volume keeps its header and prefix (later ones contribute from their
payload offset).  Every id-based walk is ambiguous when unrelated archives
share ids -- see the trap below.  The whole logical stream is read into
memory, so a chain over 2 GB-1 is refused, and a member over 2 GB-1 is
refused too (`egg_normal_zero5g.egg`, a 5 GB fixture, fails loudly).

**Solid archives** (`Solid Info` in the prefix): the block payloads of ALL
members form ONE continuous stream in archive order and are decoded once,
then split on the block and member sizes.  Empty files and directories are
created at their position during that walk.  All blocks must share one
method.  Note that a solid member may carry zero blocks (the whole stream
can hang off the last member's blocks), so the listing's `szMode` is the
method of that member's first block, `stored` when it has none.

**Encryption**: ZipCrypto, AES-128/256 and LEA-128/256 are supported --
see the "EGG encryption" section below for the framing, the shared
primitives and the traps.

Traps, all real and all hit here:

- **The block CRC is the ordinary reflected CRC-32, i.e. zlib's.**  The
  first cut used the bare table loop with no initial/final inversion, so
  a correct decode reported `computed` = `raw0(data)` instead of
  `crc32(data)`: two, then seven, archives "failed" on a CRC that was
  right.  `EggCrc32` now inverts the incoming and outgoing state, which
  also makes chained (store) calls behave like `crc32(crc, buf, len)`.
- **Header ids are not unique across unrelated archives.**  The sample
  corpus has `records_compspeed_v100k.vol{1,2}.egg` and the ZipCrypto
  `..._zip.vol{1,2}.egg` with the SAME ids (edf3fdbe / 56ab3820), so the
  directory scan picks the wrong vol2 and the chain decodes to the wrong
  length (153284 instead of 153308).  The reference has the same flaw.
  Fixed with a name-affinity tie-break: on a duplicate id, keep the
  candidate whose file name shares the longest prefix with the requested
  one.  That is a heuristic, but it makes both spools work in place.
- **An inline constructor in the header means a stale `XacRett.obj`.**
  `CEggTool() : CTool("Egg <sjis>")` is defined in `EggTool.h`, so the
  string literal is instantiated in the TU that does `new CEggTool`,
  i.e. `XacRett.cpp`.  After changing the title and rebuilding only
  `EggTool.cpp`, `XacRettGetArchiveType` returned 0 while extraction
  still worked (the sweep itself does not care about the name) --
  `ArcNameToNum` simply never matched.  Same class as the NMAKE
  header-dependency note: rebuild the TU that includes the header.
  Worth knowing because "type 0 but extraction fine" reads like a
  registration bug, not a stale object.
- **A lister must not disturb the walk, and the walk is not seekable.**
  The engine is sequential (volumes concatenated, blocks consumed in
  order), which is why the listing and the extraction share the same
  parsed member table; there is no byte-alignment shortcut to a member.
- **Names are UTF-8 and may be unusable.**  `kiutil::utf8toAnsi` converts
  them; a name that cannot be represented, or that fails to convert, is
  skipped (the ALZ house behaviour).  The corpus contains writer-mangled
  names (`cafe_clair/???/???.txt`), which still extract.
- **AZO distances are validated, and a slice is bounded by 2^19.**  The
  decoder reports failure on `distance == 0 || distance > i`; the caller
  has already checked `bus <= usize - out`, so a corrupt stream cannot
  write past the block buffer.
- **LZMA and AZO are only reachable through correctly-routed blocks.**
  `EggDecode` preflights every member for an unknown encryption method or
  block method BEFORE writing anything, so an unsupported archive fails
  with no partial tree (mirroring the reference's preflight).

`XACRETT_EGG_DBG=1` appends the failure reason to `XacRett.egg.log` in
the current directory (the output dir, since MeltArchive chdirs first);
it was what turned the CRC problem and the volume-id collision from
guesses into facts.  It costs one `getenv` per failed extraction and is
otherwise inert.

Verified: **284 archives** (`alzgg/packed_egg` and `alzgg/packed_egg_8.0`,
everything up to 6 MB) list and extract with `rc=0` and no log line,
except the encrypted ones, which are refused loudly with zero output.
Grouping the results by member set gives **68 content groups with ZERO
hash mismatches** -- that is what proves the five methods agree: e.g. the
`two_*` / `egg_m*_two` / `egg_s_m*_two` families, `probe_*`, the
`nested_*` family, `records_*`, `zeros_*`, `image*`, `mz*` and the 420
member `splitmany_*` chains all produce byte-identical trees across
profiles.  The 16-volume `span_15vol_m0/m1` chains open from ANY volume.
Negatives (empty, header-only, bad magic, truncation at the header, in
the block header and in the payload, corrupted block CRC, block usize
over the member size, member usize 2^63/2^64, missing continuation
volume) all fail loudly, leave no file, and never hang.  VC6 and VC4
compile the four units clean (VC4 via `%TEMP%\opencode\vc4egg.bat`), and
the DLL's 11 exports and its KERNEL32/USER32/ADVAPI32 import set are
unchanged.  Harnesses: `%TEMP%\opencode\eggmatrix2.py` (the matrix and the
grouping) and `eggneg2.py` (the negatives).

## EGG encryption (ZipCrypto, AES-128/256, LEA-128/256) -- DONE

Encrypted EGG archives now extract.  The work also removed the duplicated
ZipCrypto cipher and exposed the primitives the tree already had:

- `ZipCrypto.h/.cpp` is the classic PKZIP stream cipher, now shared by
  `CZipTool`, `CAlzTool` and `EggDecode`.  Its `Crc()` is the ordinary
  reflected CRC-32 (zlib's), so the three providers' output checks and the
  cipher's raw `CrcStep()` use the same table; the 256-entry tables and the
  `calc_crc` macro that were duplicated in ZipTool.cpp/AlzTool.cpp are gone.
- `wzaes/wzaes.h` now exposes `iz_pbkdf2_hmac_sha1()` and
  `iz_hmac_sha1_{init,update,finish}()`; its declarations are inside
  `extern "C"` guards, so a C++ TU can include it directly (the old files
  wrapped the include by hand).  `pbkdf()` gained a rounds argument.
- `Lea.h/.cpp` is the LEA-128/256 forward block function (KS X 3246),
  ported from the reference; CTR only needs the forward direction.
- `EggCrypt.h/.cpp` holds the password encoding and one member's
  decryption state.

**Password encoding.**  ALZip converts the UTF-16 password to CP1252 and
maps anything outside it to `?` (euro -> 0x80, e-acute -> E9, Hangul ->
3F; measured on the oracle).  `EggPwEncode` parses UTF-8 and applies that
mapping; if the input is not valid UTF-8 it passes the bytes through
unchanged, because the modal dialog hands us system-ANSI text.  Without
that fallback an accented password typed in the dialog would be unusable
while ALZip itself accepts it (the reference rejects invalid UTF-8).

**Framing.**  The Encrypt Info data (after the method byte) is
`salt | verifier(2) | HMAC(10)` for AES/LEA with `saltlen = keylen/2`:
PBKDF2-HMAC-SHA1, 1000 rounds, `2*keylen + 2` bytes (enc key, MAC key,
verifier).  That is exactly WinZip AES, so `iz_aes_init` is reused
(strength 128/256) and `iz_aes_mac_update`/`iz_aes_auth`/`iz_aes_decrypt`
do the rest.  AES-CTR starts at counter 1 and increments the 16-byte
counter little-endian; LEA zeroes it and increments big-endian.  The HMAC
covers the CIPHERTEXT and is verified before anything is written.
ZipCrypto's Encrypt Info carries the 12-byte verifier ciphertext, which is
consumed by the key stream; the twelfth plaintext byte must equal
`crc >> 24` of the first block (single-block or empty member) or of the
WHOLE member CRC (multi-block: decoded once without writing, then again
for real, exactly like the reference).

**Provider flow.**  The engine has one password per archive.  A member
whose Encrypt Info exists and no password makes `Extract` fail with
`password required` and `PasswordError()` set BEFORE writing anything; the
provider then calls `CTool::GetPassword()` (so `-p<pw>` works headless) up
to three times and retries.  A wrong password fails on the verifier before
the file is created (or on the HMAC check), and a failed member deletes
its partial file.  Listing never asks for a password.  Solid + encrypted
is refused (ALZip cannot produce it).

Traps, all hit here:

- **`ArchiveListMap` is populated by the line AFTER each pair.**  When the
  EGG pair was appended after ALZ, the `ArchiveListMap[t]=o;` that
  belonged to ALZ ended up after the EGG pair: `CAlzTool` was unmapped,
  so `XacRettOpenArchive` returned NULL (`open failed`) for every ALZ
  while extraction kept working (extraction does not use the map).  Any
  provider insertion must keep the `t=...; o=...; ArchiveListMap[t]=o;`
  group intact, and ALZ listing (10 members on `meta_alz_m1.alz`) is the
  cheap regression that catches it.
- **The ZipCrypto 12-byte verifier is part of the key stream.**  Decrypt
  the 12 info bytes with the password-seeded keys and keep the resulting
  state; a fresh `Init` before the data would desynchronise the member.
  This differs from ALZ, where those 12 bytes sit at the head of the
  member data.
- **AES needs the HMAC over the whole member ciphertext before decoding**,
  and `iz_aes_decrypt()` is in-place (it XORs the buffer and also updates
  the MAC, which is harmless after the tag was taken).
- **LEA's counter is big-endian from byte 15, AES's little-endian from
  byte 0.**  They look alike and are not.
- **Non-ASCII passwords are UTF-8 on the command line but ANSI from the
  dialog** -- hence the fallback above.  `%TEMP%\lha\eggprobe.exe` takes
  the password as hex so the `enc_egg_napw_*` fixtures can be driven from
  a cp950 console: euro `e282ac`, Hangul `ed959c`, acute `c3a9`; raw `e9`
  also works through the ANSI fallback.

Verified: all encrypted fixtures extract byte-identically to their plain
counterparts -- ZipCrypto (single- and multi-block, incl. the 16-volume
`span_15vol_crypt` chain opened from any volume, password `secret`),
AES-128/256 and LEA-128/256 (`password`), across store/deflate/bzip2/AZO/
LZMA and the empty/directory cases, all of the 8.0 corpus plus
`records_compspeed_v100k_zip` and the `enc_egg_napw_*` samples.  The full
EGG matrix is 304 ok / 4 expected failures (the three `napw` fixtures pass
only with their non-ASCII password, verified via the probe;
`names_specials_m1` fails only because its 195-character member name plus
a long TEMP output path exceeds MAX_PATH -- a short outdir extracts 8/8),
68 content groups with zero mismatches.  ALZ: 82 pass / 0 fail, including
the encrypted samples (`secret`).  `runnewmatrix.py` still reports only
the six known-stale zstd-sandwich expectations.  Negatives (wrong password
for each method, flipped AES ciphertext, tampered zip member, truncated
archive) fail loudly with zero output and no hang.  VC6 and VC4 compile
the new units clean.

## BSA/BSN: a response-list subset, and `-j`

Extracting a *subset* of a BSA/BSN member list (`@listfile`, or any
wildcard) used to fail the whole archive with 0x8013 as soon as the
selection skipped a compressed member, and the `-j` runs left stray
directories behind.  Three separate defects, all in `CBsaTool::Extract`:

- **The LZ windows are shared by every entry of one archive, so a member
  that is not written still has to be decoded.**  A stream may refer back
  into the bytes an earlier member produced -- PTSDOS.BSN does -- and
  both `BsaDecodeMethod7`'s 128 KiB ring and the 64 KiB ring of
  `BsaDecodeMethod23` are persistent by design (the original never
  clears them; `BsaCodecReset` runs once per archive in `BsaOpen`).
  Skipping a member therefore desynchronises the window and every later
  member fails its checksum, which the provider reports as 0x8013 with no
  output at all.  This hit BOTH skip paths: a wildcard/response-list
  mismatch AND the existing-file skip of `-o2`/the overwrite prompt.
  `BsaDecodeDiscard` now runs a skipped entry through its decoder with
  nothing written, and `Extract` catches up lazily -- only when a wanted
  member follows, so a selection that matches nothing decodes nothing and
  returns 0 in about 10 ms.  A store entry is not decoded: the store path
  does not touch the window in the original either.
  Measured: `fixtures/bsa/PTSDOS.BSN` with a response file naming only
  `ptsdos\append.com` went 0x8013 / 0 files -> rc=0 and 2234 bytes
  byte-identical to `bsn_unpack`'s output, with and without `-j`; the
  three multi-member archives of the recon corpus (PTSDOS.BSN,
  `pk/mb.bsa`, `pk/multi.bsn`) each match the oracle member for member.
- **`pathMake` now runs before the overwrite callback**, so the name the
  callback tests is the name that is actually written.  With `-j` the old
  code tested `ptsdos\append.com` while writing `append.com`, so `-o2`
  never saw the existing file and overwrote it.  Zip gets this for free
  by going through `CTool::fopen` after `pathMake`.
- **A directory entry is dropped with `-j`** -- there is no directory to
  make once the name is flattened, and zip makes none either -- and
  otherwise it is only created when the entry itself was selected, so
  extracting one file no longer leaves the archive's empty directories
  behind.  PTSDOS.BSN + `-j` used to create four stray top-level
  directories (`ptsdos`, `cp`, `games`, `util`).

No regression: all 86 archives of the recon corpus and the nine
`fixtures/bsa` archives still extract byte-identical to `bsn_unpack`
(`bsacmp2.ps1` in TEMP), `dlltest list` spot checks on RAR/CAB/GCA/LZH
are unchanged, the full VC6 build reports 0 FAIL, and VC4 compiles both
touched units (`vc4one.bat BsaTool` / `BsaDecode`).

## QIP (the .QIP archives of the QEMM386 / QPACK installers)

`ARCHIVETYPE_QIP` 82 (`QipTool.cpp` + `OpenArchive/OpenQip.cpp`, with the
format in `QipDecode.h/.cpp`).  The container is a 16 byte "QP" header, one
16 byte index entry per packed file and then a chain of "QD" blocks; a raw
"QD" archive (the chain from offset 0, no container) is the version 1 form.
A "QD" block is a 10 byte header (version 1) or a 14 byte header (version 2,
with a CRC-32 of the decompressed data); a file block is followed by a 22
byte record (five archive metadata bytes, the original size and the NUL
terminated name) and then the compressed data, a directory block by the NUL
terminated directory name that the following file blocks belong to.  The
compressed data is an LZ77 with static Huffman codes over a 4096 byte
window.

The reference is the reverse engineering of `QUNPCK32.DLL` (the 32 bit
unpacker library of the QIP support library) and of its 16 bit sibling
`QUNPACK.DLL`, in the `qunpack/` project of the workarea root; the
implementation here is an independent one of that description.  The static
tables (the 16 length codes, the 64 distance groups and the 256 literal
codes of mode 1) are the constants of the format and are in
`QipDecode.cpp`; they were extracted from the DLL by the `qunpack/`
project.

Traps, all measured here:

- **the file name of a record is at offset 9, not at offset 0.**  The
  first nine bytes are the five archive metadata bytes plus the original
  size.  The authentic `QEMM386.QIP` really stores a member called
  `4DOS.CMD`, so that name is not an artefact of the offset.
- **the length code 517 is the end of block marker** (the length code 15
  with the eight extra bits all set), so the largest real length is 518.
  The marker may end exactly at the end of the file, so the read of its
  extra bits is allowed to fail - that is the only read failure the
  decoder accepts.
- **a match of length 2 uses a two bit distance field**, so its distance
  is limited to 256; every other length uses the `codebits` field of the
  stream header (4..6).
- **the two DLLs disagree on the mode 1 literal code.**  The 16 bit
  `QUNPACK.DLL` expands the table the self consistent way (the symbol `n`
  uses the word `n`) and decodes all 256 symbols; the 32 bit
  `QUNPCK32.DLL` walks the word table backwards and stores the marker
  outside its table, so it only manages 69 of the 256.  The self
  consistent rule is used here.  Mode 1 is rare: the original packer
  always used mode 0, because the fixed literal table is worse than the
  raw byte for most of the data.
- **the version 1 format has no checksum at all**, so a damaged member of
  a version 1 archive decodes to the right length and the wrong bytes.
  That is the format, not a defect of the decoder.
- **the five archive metadata bytes look like an archive wide DOS
  timestamp** (read big endian they give 1996-02-14 for `WINSYS.QIP` and
  2004-03-13 for `QEMM386.QIP`), but the unpacker library does not use
  them - it hands an uninitialised time stamp to `SetFileTime`.  So no
  time stamp is shown for a QIP member.
- **`qipack -R` writes a broken raw archive**: it writes the version 2
  block header (14 bytes with the CRC) into a container that has no
  version field, so the reader (which reads the 10 byte version 1 header
  of a raw archive, like the authentic `QEMM386.QIP`) lands in the middle
  of the record.  The reference unpacker and this decoder fail on such an
  archive in the same way; the packer needs `-v1` for the raw form.

Verified: `fixtures/qip/WINSYS.QIP` (the "QP" container, version 2, two
members in the directory `SYSTEM`) and `fixtures/qip/QEMM386.QIP` (the raw
version 1 archive, 27 members) list and extract **byte for byte identical
to the reference unpacker** of the `qunpack/` project (29 files compared).
The mode 1 path is covered by the archives that `qipack -m1` builds from
the same files: they extract byte identically to the reference unpacker as
well (the reference implements the 16 bit convention, so it is the oracle
for that path).  The CRC-32 of a version 2 member is verified against the
value in the block header and the original size is verified against the
record; a mismatch deletes the member and fails the archive.

## Quantum (the .Q archives of Cinematronics / Dynamix)

`ARCHIVETYPE_QUANTUM` 83 (`QuantumTool.cpp` +
`OpenArchive/OpenQuantum.cpp`, with the format in
`QuantumDecode.h/.cpp`).  The container is an 8 byte header (the magic
`DS`, the version, the number of the files, the window exponent and the
compression level), the file table (a length prefixed name, a length
prefixed comment, the size and the DOS date and time per file) and then
the compressed data of all the files in one continuous MSB first bit
stream, with the 16 bit CRC of every file behind its data.

The compressed data is an LZ77 with an adaptive binary arithmetic coder,
the carry less ("Subbotin") variant with the 16 bit low/high/code
registers.  The reference is the reverse engineering of `PAQ.EXE` and
`UNPAQ.EXE` in the `paq/` project of the workarea root; the
implementation here is an independent one of that description.

Traps, all measured here:

- **the coder is initialised once for the whole archive**, so the models
  and the coder state carry over from one file to the next.  The files
  therefore have to be decoded in their order, and a member that is not
  wanted still has to be decoded (the provider decodes it without
  writing it).  A response list that names one member of `DOC.Q` gives
  that member byte for byte.
- **the cumulative counts of the models are 16 bit and the arithmetic is
  32 bit unsigned.**  Both widths are load bearing: the light rescale
  rebuilds the counts of the symbols that are not in use, and the
  truncation of `cum[28]` to 0 is what keeps the distance model of a
  small window from running into the symbols above it.  Changing the
  widths breaks the decoder.
- **the CRC of a member is not a CRC-32**: the byte is XORed into a 16
  bit register and the register is shifted left, the bit that falls out
  is fed back in.  It sits in the stream behind the data of its member,
  so it is not known before the member is decoded - the listing shows 0
  for it.
- **only the compressed data is a bit stream.**  The header and the file
  table are ordinary byte fields, but they are read with the same bit
  reader in the original, so the reader has to stay byte aligned - it
  is, because every field of the table is a multiple of eight bits.
- **the stored path is normalised before anything else**: absolute paths,
  drive letters and every ".." component are dropped, so a hostile
  member cannot escape the output directory.  A member whose path is not
  usable is neither listed nor extracted, and it is still decoded (the
  coder state has to advance).

The original `UNPAQ.EXE` extracts only the base name of the stored path
unless it is run with its `-d` switch; this provider uses the whole
stored path, and `-j` flattens it like everywhere else.

Verified: `fixtures/quantum/BIDSAPI.Q` (two members) and
`fixtures/quantum/DOC.Q` (twelve members) list and extract **byte for
byte identical to the original `UNPAQ.EXE`** (14 files compared).  The
negatives (truncations, flipped bits, garbage) fail loudly with no
output, no hang and no crash.

## Quantum: one shared codec core for .Q and Cabinet Quantum

The two Quantum engines use the **same codec**.  The model, the carry-less
arithmetic coder and the length/position tables now live once in
`QuantumCore.cpp/.h`; `QuantumDecode.cpp` (.Q archives) and `CabQuantum.cpp`
(Cabinet method 2) keep only their framing and model sizes.

Evidence that the streams really are identical: a Python transliteration
of the .Q decoder, fed the CAB Quantum bitstream of
`fixtures/cab/LICENCE-quantum.cab`, reproduced all 18,340 output bytes
when the distance-full model had CAB's 42 entries; with the .Q model
cardinality it diverged at byte 34.  So only two things differ:

- **framing**: CAB cuts the data into 32 KB frames with a 16-bit coder
  header and a 0xFF padded tail each; .Q is one continuous stream with a
  16-bit CRC behind every member;
- **model sizes**: CAB caps the 4K/256K distance models at 24/36 and
  sizes the full one at `2*windowBits`; .Q derives all of them with
  `nclasses()`, which yields a 43-entry table for the full model at
  window 21.

The bit readers look different but produce the same bit sequence (CAB
reads 16-bit words big-endian, .Q reads bytes MSB-first), so both now
call `QtmDecodeSymbol` through a `QtmGetBit` callback.  Reading raw
bits between two arithmetic symbols matters: in a token-6 match the
length extras are consumed *before* the distance symbol is decoded.

Verified after the refactor: a 16-file A/B over both .Q fixtures and both
Quantum CAB fixtures is byte-identical to the pre-change DLL; listings
are unchanged; three corruption negatives fail exactly as before
(0x8013, same partial output); `runnewmatrix.py` still shows only the six
known-stale zstd-sandwich failures; VC6 full build/link 0 FAIL and VC4
compiles all three units.  Both new files were added to `XacRett.dsp`,
`Makefile.vc4` and `Makefile.win64`.

## InstallShield 3 (.Z archives) -- DONE

`ARCHIVETYPE_IS3` 84 (`CIs3Tool` / `COpenIs3`, engine `Is3Decode.h/.cpp`).
The container is the ICOMP 3.00.062 "Z" format: magic `13 5D 65 8C`,
a 0x3A header size byte and a 58 byte header, then a directory list and
a file list at the end; the payload region starts at `taken` (255).
Each member is PKWARE DCL implode (ctype 0/1, dict 4..6) decoded with the
vendored `pkdcl` (ZIP method 10 engine), or stored verbatim when file
flag 0x10 is set.  Multi-part archives (`<base>.1`, `.2`, ...; file flag
0x100) are followed across parts.  The provider registers for `.Z` and
`.is3` and overrides `IsType` so pass-1 routing is deterministic.

The reference is the GPLv3 `idecomp.py` / `pwexplode.py` in the `i3comp/`
project of the workarea root -- study only, NEVER vendored; this port is
independent.  Fixtures were made with the original `ICOMP.EXE` 3.00.062.

Traps, all measured here:

- **the file record has WORD fields where bytes look natural**: flags
  is a WORD at +25 (the 0x100 split bit is in its high byte) and attrs
  a DWORD at +19; the header has_password is at +4 and flags at +5.
  A byte-sized flags field silently loses the split bit and a shifted
  header read misparses the directory/file lists.
- **a stored empty member has comp==orig==0** and must create an empty
  file; rejecting comp==0 outright breaks `-sn` archives.
- **changing the shared `Is3File` struct requires rebuilding all three
  TUs** (Is3Decode/Is3Tool/OpenIs3): a stale object uses the old field
  offsets and extracts nothing while rc still looks plausible.
- `pkdcl` is a C library; the C++ engine wraps its header in `extern "C"`
  or the link fails with an unresolved `pkdcl_explode_ex`.

Multipart is covered by `fixtures/is3/multipart/` (the 5-disk `PCCLIN/`
set): opening any of `DATA.1`..`DATA.5` lists all 51 members and
extracts them byte-identically to the oracle.  The fix was to read the
authoritative file list from part 1 (`get_part(1)`) -- other parts
carry rewritten, part-relative offsets -- and to bound each split
member's slice by THAT part's `dirs_list_offset` /
`start_integral_data` (the reference reads them from the part being
read, not from the part that was opened).

Verified: `fixtures/is3/` (all four compression levels plus stored) list
and extract byte-identically to the oracle (`idecomp.py`) and to the
original ICOMP output; negatives (empty, bad magic, bad header size,
truncation, payload flip, junk) refuse loud with no output and no hang;
VC6 full build 0 FAIL and the other providers (ZIP m10 DCL, 7z, RAR,
CAB LZX, UHARC, tar, GCA) still extract.  VC4 compiles all three units.

## InstallShield 5 standalone cabinets -- DONE

The existing type-25 IScab provider (`CIsTool` / `COpenIs`, i5comp/i6comp
lineage) now opens a standalone `DATA1.CAB` without a separate `.hdr`.
`IsType` accepts `hdr` and `cab`; `readHeader` first tries `<base>1.hdr`,
then falls back to the exact input path.  The standard MSCF CAB provider
is unaffected because the IScab `Check` still requires `ISc(`.

Format facts verified on `fixtures/is5/` (the `ICA16` sample, 1998-06-25):

- common header 20 bytes; IS5 volume header 40 bytes at +0x14.  The
  descriptor is at `ofsCabDesc` (0x200 here), and the DFT at
  `ofsCabDesc + ofsDFT`.  IS5 file records are 42 bytes behind a DWORD
  offset list; IS6 records are contiguous 87-byte structures.
- a split member uses the VOLUME header, not the file record: the last
  part is `last_file_offset` / `last_file_size_compressed` at +0x30/+0x38,
  and the next volume's first part is `first_file_offset` /
  `first_file_size_compressed` at +0x24/+0x2C.  `Netcpw.dll` is 5,549
  compressed bytes at the end of DATA1 plus 369 bytes at DATA2+0x200;
  concatenate them before ZData sees the stream.
- `IsCabValidate.h` checks descriptor/DFT ranges, counts, every directory
  and file-record offset, every name offset and the combined path length
  before the legacy parser dereferences anything.  Seven malformed mutants
  (truncation, bad descriptor/DFT/file count, bad file/name offset) refuse
  without a crash or hang.

VC4 trap: CL 10.x at /O2 miscompiles `zlib/inflate.c` on these chunked
raw-Deflate streams -- 28 of 40 members came out short/wrong, while VC6
was exact.  `/Od` on IsTool.cpp and ZData changed nothing.  Narrowed:
only the `inflate()` function needs /Od (`#pragma optimize("", off)`
immediately before it, `optimize("", on)` before `inflateEnd()`);
moving the off line past `inflate()` reproduces the failures, while
every other function in inflate.c stays /O2.  VC4 DLL whole-file /Od
1,773,056 -> 1,772,032 (-1,024) with all 40 members byte-exact and 44
mixed CAB/ZIP/StuffItX/UHARC/HKI/7z fixtures matching VC6.  VC6/x64
never see the pragma.

Verified: all 40 members / 2,890,940 bytes are byte-identical to an
independent Python reader (u16LE chunk length + raw Deflate) on VC6, VC4
and Win64.  Standard CAB LZX, ZIP (`aida64.zip`, `platform.ja`), all nine
`gmud-*` UHARC fixtures and the three tracked StuffItX fixtures still
match.  Reference study used the GPL `unshield` tree in TEMP; no unshield
source is vendored.

## UHARC static tables are compressed too

The UHARC cores carried 269,519 bytes of `const` ROM/DGROUP images and
Huffman/price tables.  Each translation unit now stores its tables as one
raw-deflate blob (zlib level 6, 70,004 bytes total), inflated once into
the original arrays on the first `...Init()` call; the data-only units
export `uha03_dg_init()` / `uha04_seed_init()`.  DLL: 1,732,608 ->
1,531,904 bytes (-200 KB), with the 357-archive UHARC corpus still
357/357 byte-identical to the pre-change DLL.  VC6 build/link 0 FAIL and
VC4 compiles all six touched units.  The same raw-deflate rule as Brotli
applies: this tree's Deflate64 patch makes `uncompress()` unusable, so use
`inflateInit2(-15)` explicitly.  Regenerate with `python src-0.49.17/uharc/
mktables.py`: it reads only `tables_original/` and reproduces all eight
units byte for byte, so it is safe to re-run in place.

### VC4: table inflate needs output headroom (2026-11-28)

VC4's zlib leaves the tail of the inflated output UNWRITTEN when `avail_out`
is exactly the table size, while still counting those bytes in `total_out`.
The first Z_BUF fix dropped the `Z_STREAM_END` requirement but kept the
exact buffer, so `z5_seed`'s last 128 bytes and most of `z5_distseed`
stayed zero and every ver-3 core-5 member failed its CRC.  The decoded
length was still exact, which made it look like a split/CRC bug.  Dumping
the restored arrays against the pre-compression build found it at once:
the blob itself was correct (`zlib.decompress(blob, -15)` matched the old
`const` tables), the runtime buffer was not.  Fix: allocate/copy with
`len+4096` headroom and still check `s.total_out == len`.  Never re-add
`Z_STREAM_END`: VC6 and VC4 disagree on that return code.
Core 3 and core 4 (`UhaDec4_03.cpp`, `UhaDec4_04.cpp`) start with
`#pragma optimize("", off)` under `_MSC_VER < 1200`, then a SINGLE
`#pragma optimize("", on)` before `d3uc_lookup_model_entry` /
`d4vc_ppm_list_update_32` respectively.  CL 10.x at /O2 crashes on the
`gmud-*x` archives, a pre-existing bug unrelated to table compression.
Per-function off/on pairs do NOT work in VC4 (even every function /Od
crashes), and `optimize("x", on)` does not restore optimization; only
the single off->on transition is usable.  Bisection on the prefix: 46
functions /Od CRASHES, 47 PASSES in each unit.  All nine `gmud-*` fixtures
extract rc=0 with the same 44-file tree, including from a clean build.
Core 6 (`UhaDec4_06.cpp`) needs no pragma, nor do the two generated C
table-init wrappers (`uha03_dec4_dg.c`, `uha04_dec4_seed.c`, /Od
dropped there in the same narrowing pass; their only function just
calls zlib inflate with headroom).  `mktables.py` now emits the single
off->on boundary for cores 3/4 and reproduces all eight generated
units byte-for-byte.  VC4 DLL: 1,811,968 -> 1,755,136 (-56,832).
VC6/x64 never see the guards.  Do NOT track the large fixtures.

## UHARC core-4 decoder performance sync (unuharc 9ec4b5e)

Ported the applicable non-encoder changes from `unuharc/` 9ec4b5e into
the three core-4 decoders.  `UhaDec4_03.cpp` and `UhaDec4_04.cpp` now
define `D3U_INLINE`/`D4V_INLINE`, collapse the pointer-region checks to
unsigned offset tests and add `d3u_ptr_span`/`d4v_ptr_span` fast paths to
the 16/32-bit load/store helpers (the monolithic 0.4 file has no block-local
`d4v_u16_in` helper from the newer modular split, so the generic helpers
carry the equivalent optimisation; `d3u_ptr`/`d4v_ptr` themselves stay
non-inline to avoid code expansion).  `UhaDec4_06.cpp` gets the full
9ec4b5e hot-path set: `dec4c_rom8`/`dec4c_rom32` with slow fallback,
`dictlim`, direct dictionary accesses where indexes are proved in range,
precomputed `dec4c_cost_tab` via `dec4c_cost_init`, direct delta lookups,
`memcpy` in `dec4c_de`, branchless `dec4c_masked_sum`, small helpers,
and geometric input-buffer realloc growth (the old +8 KB growth
was quadratic on large packed streams).  The two MSVC warning casts from
89ad1ce are included; encoder-only changes and the 0.4 modular refactor
were not taken.  The VC4 `#pragma optimize` off->on boundaries in
`UhaDec4_03.cpp`/`UhaDec4_04.cpp` are unchanged.

Verified byte-exact across VC6/VC4/Win64: 256 archive cases (tracked
fixtures plus the `unuharc` 0.2/0.3/0.4 corpora) old DLL vs new DLL;
8/8 tracked `fixtures/uharc` sources on all three builds; and the large
`gmud-03x`/`gmud-04x`/`gmud-06x` archives (44 files each) identical on
VC6, VC4 and Win64.  VC6 extraction time: `03x` 42.7 -> 30.4 s,
`04x` 32.5 -> 25.8 s, `06x` 38.8 -> 20.6 s.  95 truncated/flipped/random
mutations finished with no crash, hang or odd return code.  Full VC6
build 0 FAIL; VC4 and Win64 compile/link clean.  Do NOT track the large
`gmud-*` archives.

Follow-up inlining benchmark (VC6, `gmud-03x/04x/06x.uha`, two alternating
runs, full extraction): keeping `D3U_INLINE`/`D4V_INLINE` in `UhaDec4_03`/
`_04` is worth it (inline vs out-of-line: `03x` 34.8 vs 38.8 s, +11.4%;
`04x` 27.7 vs 31.2 s, +12.5%; costs ~72 KiB DLL).  In `UhaDec4_06.cpp`
inlining had no measurable gain (`06x` inline 21.8 vs out-of-line 21.6 s
within noise), so `DEC4C_INLINE` was removed: object `.text` 37,520 ->
32,848 bytes and DLL 1,699,840 -> 1,695,744 bytes.  Variant sizes measured
at the time: all-inline 1,699,840; 03/04 out-of-line 1,626,112; all
out-of-line 1,622,016.

## Reference decoder speed sync (2026-12-21)

Ported the decoder-side speed improvements from the refreshed reference projects in the
workarea root (cabarc, dgca, gca, imp112, mscompress-expand, paq, pts-bsa, qunpack,
UNUHARC, yz1).  No reference source was vendored; the optimizations were adapted to
the existing clean-room provider units.  Encoder-only / ratio-only commits were not
taken (cabarc mszip/lzx/quantum encoders, dgcpk, cgca, imp LZ/BWT encoders, mscompress
compressors, paq qpack, bsn packer, qipack, UHARC pack06, yzenc).

- cabarc: `CabLzx.cpp` gets the 12-bit Huffman prefix table with canonical slow
  fallback, the fast match copy (`memcpy` / `memset` / period doubling) and the
  zero-offset guard.  `CabQuantum.cpp` now uses the shared fast Quantum decoder and
  fast copy; `QuantumCore.cpp` gained the byte-source fast API (local bit accumulator,
  local arithmetic state, no per-bit callback).  CAB MSZIP keeps zlib.
- dgca: `DgcDecode.cpp` inlines the range byte/renorm helpers, uses the branchy bsr32,
  caches `pair`/`lit` pointers in the CM literal/match coders, uses `memset` for run
  fills and hoists the literal loops in `DgcPretransformInverse`.  Packer-side LZ
  suffix-array / stride changes were not applicable.
- gca: `GcaSDK/` is synced to commit `089b675` (slicing CRC-32 in `gca_api`/`gca_arc`,
  cached solid decode, local range state in `decodeNumB*`/`decodeLargeNum*`, the
  default GCF2 fast loop, bulk `memset` runs and bulk keystream in `gca_crypt`).  The
  local VC4 patches (manual `vector`/`string` copies instead of iterator-range
  `assign`, and the named-string key build instead of `operator+`) were re-applied.
- imp112: `ImpTool.h/.cpp` get the slicing-by-4 CRC table/`calc_crc`, the fast
  `expand_lz` match copy (overlap-safe), `memmove` MTF / `memset` run fills in
  `expand_bwt`, and the `memchr`-based E8 filter paths.  The reference `unit_cache`
  refactor was not needed: this provider already keeps the current decoded
  block/unit buffer across sequential entries.
- mscompress-expand: `MsCompress.cpp` gained local buffered `MsIn`/`MsOut`, unbuffered
  LZSS/stored paths replaced, reusable MSZIP buffers, the 11-bit KWAJ Huffman lookup
  table and the KWAJ trailing-padding early stop.  KWAJ4 still uses zlib rather than
  the reference `msinflate.c`.
- paq: the shared `QuantumCore` fast API drives both `.Q` and CAB Quantum; `.Q`
  (`QuantumDecode.cpp`) uses the linear `2*W` window with `memmove` slide, fast match
  copy, unrolled 16-bit CRC and valid-class distance models.  The 2 MB distance-class
  sentinel base is corrected (the forced 43rd class was the old table bug).  The
  reference pair-wise model-count update is not applicable to our `QtmSym` struct
  layout.
- pts-bsa: `BsaCodec.cpp` has buffered bit readers and 10-bit fast Huffman tables for
  method 7 and methods 2/3/5/6, bulk ring copies, the PPM flush/context/symbol loop
  speedups; `BsaDecode.cpp` unrolls the byte-sum.  CRC stays zlib CRC-32.
- qunpack: `QipDecode.cpp` now decodes straight into an output buffer with the 4096
  byte zero history prefix, keeps the bit accumulator and symbol decode in one inline
  loop, copies matches with `memcpy`, and keeps strict bounds guards.  The reference
  slicing-by-8 CRC was not needed (the provider already uses zlib `crc32`).
- UNUHARC: `uharc/UhaDec5.cpp` gets the two branchless masked-sum loops in
  `d5_smcount` and the `d5_ppmdec` escape path; ALZ encoder prefetch changes were
  not applicable.
- yz1: our `yz32lib_v1.cpp` is the Free-Pascal lineage rather than the newer
  yzdecode/yz32lib codec, so the equivalent hot paths were adapted: direct 5-byte
  `RdPeek32`, no recomputation in `RdConsume(0)`, a fast `DecodeExtra` drive through
  the existing 12-bit table with the 0x7F extension helper, and overlap-safe
  `CopyLzMatch` for the LZ block copies.

Verified old DLL vs new DLL byte-exact on 105 tracked fixture cases plus 695 extra
reference-corpus archives (all `.gca`/`.dgc`/`.imp`/BSA/QIP/Quantum/YZ1/UHARC corpora
including ALZ core-5), 400 truncated/flipped/random malformed-input cases without
crash or hang, VC4 identical to VC6 on the 105 fixture cases, and Win64 identical on
105 changed-format fixtures.  Full clean VC6 build: 312 inputs, 0 FAIL; VC4 and Win64
compile/link clean.  Fresh state needed a rebuild of header dependents
(`XacRett.cpp`, `OpenArchive/OpenImp.cpp`, `OpenArchive/OpenQuantum.cpp`,
`QuantumTool.cpp`) after the `ImpTool.h` and `QuantumDecode.h` layout changes.

VC6 timings old -> new (one run, same machine): CAB Windows11 x64 96 MB 2.270 ->
1.937 s (2733 files, 1.17x); QIP enwik8 0.856 -> 0.625 s (1.37x); IMP semi8 0.046 ->
0.036 s (1.29x); BSA PTSDOS.BSN 0.128 -> 0.092 s (1.39x); GCA t3 0.0145 -> 0.0133 s
(1.10x); DGC v100e 0.106 -> 0.100 s; Quantum DOC.Q 0.037 -> 0.026 s (1.40x); YZ1 1 MB
0.172 -> 0.050 s (3.45x); UHARC ALZ core-5 `alz_mm_all.uha` 0.239 -> 0.213 s (1.12x).

## Brotli file providers: .br, .tar.br, .cpio.br

`ARCHIVETYPE_BR` 85 / `TBR` 86 / `CPIOBR` 87 (`BrotliDecode.h/.cpp`,
`BrTool.cpp`, `OpenArchive/OpenBr.cpp`, plus `CTbrTool`/`COpenTbr` in the
tar pair and `CCpioBrTool`/`COpenCpioBr` in the cpio pair).  The three
registration pairs sit at the very END of `DllSub`, after IS3: a `.br`
stream has no magic, so `CBrTool::Check` is a bounded 4 KB decode and must
not preempt any stricter provider in the fallback sweep.  `IsType("br")`
plus that Check is enough: for `.tar.br` / `.cpio.br` the inherited
CTarTool/CCpioTool Check decodes and validates the container, so they win.

`BrotliDecode.cpp` now owns the dictionary blob and `BrotliEnsureDictionary()`;
`CZipTool::UnBrotli` calls it too, so ZIP method 0x81 and the new providers
share one 123 KB buffer.  The stream decoder is multi-stream tolerant and
accepts concatenated members, like `.zst`.  Standalone listing shows one
member with size 0 (no size field in the format) and `mode='brotli'`.

Verified with `fixtures/brotli/` (LICENCE + tar/cpio of text, binary,
empty file, nested path): extraction matches the expected trees byte for
byte, corrupt/truncated streams fail loudly, and `platform.ja`, `omni.ja`,
`runnewmatrix.py` and the 357-archive UHARC corpus are unchanged.  VC6
build/link 0 FAIL; VC4 compiles all nine touched units.

## BlakHole (.bh archives) -- DONE

`ARCHIVETYPE_BLAKHOLE` 91 (`CBlakHoleTool` / `COpenBlakHole`, engine
`BlakHoleDecode.cpp`).  Format from the BlakHole RE project in the workarea
root (`BlakHole/README.md`, clean-room reconstruction of ZipTV's
ztvBlakHole/ztvUnBH): a sequence of 37-byte headers + name + data, no
central directory.  Magic `42 48 05 07`; header fields as documented in
`BlakHoleDecode.h`.  Methods 0 (stored) and 8 (raw DEFLATE via zlib
`inflateInit2(-15)`); optional bit 0 encryption is traditional PKZIP
(ZipCrypto: 12-byte verifier = 10 random + CRC bytes 2/3, key stream
continued over the payload), with the 12-byte header included in `csize`.
`BhCheckBuffer` scans for the first magic (the reference does) and requires
a valid 37-byte header, printable name bytes, the record to fit in the file,
and method 0/8; `BhOpen` keeps the entries in memory so listing and
extraction share one parser.  `CBlakHoleTool::Extract` uses
`CheckStr`/`pathMake` (+ `-j`), calls the overwrite `arcproc` callback, asks
for a password via `GetPassword()` (`-p` works headless), and deletes the
output on a bad password/CRC/truncated stream.  Listing shows DOS date/time,
attributes, sizes, CRC and `stored`/`deflate` mode.  Registered after
StuffItX (type 91, `NUM_ARCHIVETYPE` 91).

Fixtures: `fixtures/bh/` (5 archives produced by the original
`ARCCOMP.EXE 1.0b` from `BlakHole/decomp-orig/` from the house LICENCE,
`EMPTY.TXT` and `sub/note.txt`): `ARCEXT.EXE 1.0b -t` returns OK for every
member, and our DLL lists/extracts them byte-exact on VC6, VC4 and Win64;
a wrong password fails loudly with no output file.  No new source or build
system dependency: `ZipCrypto` and zlib are already in the tree.  (The
reconstruction's `arccomp.exe`/`arcext.exe` and the original tools agree on
the format; the original `ARCEXT.EXE` is the oracle.)

## IMP update: multi-volume, Blowfish encryption, SFX scan, integrity (2026-12-19)

The old IMP provider was the unimp 1.13 lineage: it only opened single-file archives
and rejected `HFLAG_MULTIVOL` and `HFLAG_BLOWFISH` outright.  `ImpTool.cpp` now loads
the archive (or the joined logical archive) into memory and all reads/bitstream refills
come from that image, so the old block decoder is unchanged while the container layer is
new.  `imp112/` in the workarea root is reference only (never vendored).

- **SFX/prefix**: `Check`/`ReadImpHead` scan the first 32768 bytes for `IMP\n` with a valid
  42-byte header CRC, not only offset 0 or `MZ`.  The prefix length is kept as `g_exesize`
  (all logical offsets are relative to the header; the image includes the prefix).
- **Multi-volume**: the last volume (`multi.imp`) carries the header/directory/tail and
  `HFLAG_MULTIVOL|HFLAG_LASTVOL`; earlier volumes are `<base>.i01`..`.i99` then `.100`
  (42-byte header + data chunk).  `joinVolumes()` reads them, concatenates
  `last_header || earlier_data_chunks || last_data_before_dir || last_tail`, shifts
  `diroffset`/`cmoffset`/`ecoffset` by the earlier-data sum, sets `length`, clears the
  multi flags and recomputes the header CRC.  Opening an earlier volume fails cleanly
  (start with the last disk, as the format requires); a missing volume fails cleanly.
- **Blowfish**: flag bit 4; header stays plaintext, bytes after the header are one
  Blowfish stream (key up to 56 bytes), tried as CBC/ECB big/little-endian (modes 0-3).
  The shared block core is the existing `unsqx/crypt/bf/bf_crypt.c` (`Blowfish_Init` /
  `Blowfish_Decrypt`) called through an `extern "C"` declaration and a layout-identical
  `ImpBfCtx { P[18], S[4][256] }`; no new crypto code was added.  Legacy data-only
  encryption (plaintext directory already at `diroffset` starting `IMPDE\0`, only bytes
  42..`diroffset` encrypted) is detected and handled.  Key validation checks the header
  length bounds plus the directory signature, or the archive-comment CRC when there is no
  directory; after success the file is truncated to the logical length, the flag cleared
  and the header CRC recomputed.
- **Password plumbing**: extraction uses `GetPassword()` so `-p<pw>` works headless (with
  `-p` a wrong password fails immediately instead of retrying the same key; interactive
  prompts get up to three tries).  Listing uses `GetPasswordArg()` only and never prompts,
  so an encrypted archive lists 0 members without `-p` (house GCA/YZ1 behaviour).  Wrong
  password fails with no output file.
- **Integrity/hardening**: every member CRC-32 is now verified and the output deleted on
  mismatch or `decomp` error; the decompressor refuses blocks with `csize < 6` or outside
  the image (previously a zero-size block could loop forever), checks `fwrite`, bounds
  directory reading with `dir_read()` (entries may span IMPDE blocks), rejects names
  `>= MAX_PATH`/empty, verifies the directory-entry CRC over the unmodified header, and
  parses `attrib`/`disk`/creation times (previously `attrib` was left uninitialised).
  The image is capped at 1 GiB; internal offsets remain 32-bit as in the format.
- **Listing**: `COpenImp::FindFirst` opens/joins/decrypts (only with `-p`) and shares
  `get_dir_entry` with extraction; attributes now use the house `----W` layout
  (`A`/`H`/`S`/`R`/`D` positions).  Directory entries are created during extraction
  (unless `-j`/`kiutil::m_nodir`).  The error-recovery tail (`ecoffset`) is simply
  ignored on extraction; archive repair is not a provider job.

Verified on VC6, VC4 and Win64: `fixtures/imp/` (method 0/1/2, encrypted, 3-volume) all
list/extract byte-exact to the 18340-byte `LICENCE`; original `imp112/orig/imp.exe` agrees
on plain/multi, `imp112/imp.exe t -y -ksecret` agrees on encrypted.  TEMP checks also cover
method 3, solid multi-file units, multiple blocks/overlaps, 300 KB BWT, E8 on a PE exe,
comments, error-recovery, non-MZ and MZ SFX prefixes, a 180-file directory spanning
multiple IMPDE blocks (including full-path extraction), encrypted multi-volume and
encrypted stored archives, all four Blowfish modes, legacy data-only CBC fixtures,
wrong/absent passwords, truncation/payload-flips/zero-size block/missing volume/premature
volume all failing loudly with no output or hang.  Also fixed the stale `attrib` parse
and the CRC check that were absent from unimp.

## WinHKI (.hki archives) -- DONE

`ARCHIVETYPE_HKI` 92 (`CHkiTool` / `COpenHki`, engine `HkiDecode.cpp`,
crypto `HkiCrypt.cpp`, PPMd `HkiPpmd.cpp`).  Format from the `winhki/`
RE project in the workarea root (WinHKI 1.84 / FlexCompress): ZIP-like
local/central/EOCD records with HKI signatures, a 50-byte per-member
data header and independent chunks compressed with zlib (method 254),
bzip2 (253), PPMd var. H (252) or stored (255); plain ZIP-branch 0/8
stored/deflate are also accepted.  Next type after BlakHole.

- **Reuse**: zlib inflate (standard zlib stream, `inflateInit2(15)`
  rather than `uncompress()` because the Deflate64 patch sets
  `MAX_WBITS=16`) and libbzip2 chunk decoders; `wzaes/wzaes.c` gained
  `iz_aesblk_init_hki256` for the FlexCompress Rijndael-256 key
  schedule (standard AES-128 uses the existing initializer); Blowfish
  uses the shared `unsqx/crypt/bf/bf_crypt.c` core.  New code supplies
  RipeMD-128/256, DES/3TDES (the HKI 24-byte parallel-block variant),
  Twofish (Flex `A + (B >> 1)` key-schedule tweak), Square and the
  FlexCompress feedback mode (state starts at 0xFF; full-block
  decryption P=D(C)^S, partial block XOR E(S); fresh state per verifier
  and per chunk).  `HkiPpmd.cpp` is a decoder-only port of the PPMd
  var. H model/range coder reconstructed in `winhki/ppmd.c` (not a
  vendored source; the reference tree is not tracked).
- **Filenames/passwords**: flags bit 0 marks filenames encrypted with
  Rijndael-256 under the fixed password `101007681`; `HkiOpen` decrypts
  them for listing/extraction without needing the user password.  Entry
  data uses the FlexCompress algorithm ID from header+22 (0..7): the
  16-byte verifier is decrypted and CRC-32 checked before creating
  output; extraction uses `GetPassword()` (`-p` works headless, up to 3
  interactive tries), wrong password fails loudly with no output.  The
  per-chunk compressed output may exceed the header chunk-size field
  (e.g. the one-chunk 1.7 MB bzip2 fixture); decompression capacity is
  the remaining member size, members are capped at 256 MB.
- **Integrity/safety**: CRC-32 is checked for verifier and full output,
  truncation/chunk bounds/central-entry signatures/name bounds/embedded
  NULs are refused, partial output is deleted on failure, paths use
  `pathMake` (+ 8.3 fallback) and `-j`/`arcproc`/directory entries work.
  PPMd model state lives in a per-call struct; file listing is shared
  with extraction.  `Check` requires HKI local/EOCD signatures so plain
  ZIPs are not claimed.

Fixtures: `fixtures/hki/` (five archives from `winhki/hki.exe`: bzip2,
PPMd, deflate, stored and Rijndael-256 encrypted with password `secret`).
All extract the 18340-byte house `LICENCE` on VC6, VC4 and Win64; the
original `winhki/orig/unhki.exe` extracts all four plain fixtures; the
reconstruction `hki.exe t -p secret` accepts all five.  TEMP verification
covered the full 8-cipher x methods 1-3 + stored matrix (including
encrypted filenames, wrong-password negatives), all 40 extractable
hkitest archives (bzip2/PPMd/zlib/stored, multi-chunk up to 2.6 MB,
empty files, subdirectories, `HKI\\x01` new local signature) byte-exact
against `winhki/hki.exe` (the four malformed samples fail in both), synthetic
plain method 0/8 branches, non-`-j` path extraction, 8.3 fallback, and
26 malformed/truncated negative mutations.

## HA / LGHA (.ha archives) -- DONE

`ARCHIVETYPE_HA` 93 (`CHaTool` / `COpenHa`, engine `HaDecode.cpp`).  Format
from the `lgha/` RE project in the workarea root (LGHA v1.1g, HA v0.999c
lineage); only the DOS machine-header form LGHA writes is accepted
(`mdilen=2`, `mdtype=1`, attribute byte).

- **Container**: `HA` + U16 count; sequential 17-byte entry headers
  (`rawtype = 0x20` CPY, `0x21` ASC, `0x22` HSC, `0x2e` DIR, `0x2f`
  reserved), little-endian `clen/olen/crc/ha_time`, NUL-terminated path and
  name strings, then `mdilen=2` + `mdtype=1` + attribute. Path bytes use
  `0xFF` for `\`; lowercase letters are uppercased as LGHA does. Header
  length is `22 + pathlen + namelen`; entries must tile the file exactly.
  Directories carry zero lengths/CRC and are created; empty files are CPY
  with `clen=olen=crc=0`. Special (`0x2f`) entries are refused up front.
- **Timestamps**: HA timestamp = local nominal seconds since 1970 + `0x3840`;
  converted with LGHA's exact `ha_time_to_dos` calendar/leap logic so the
  listing and `timeSet` match LGHA's two-second DOS values.
- **CPY**: raw bytes copied, CRC-32 checked.
- **ASC**: 16-bit HA arithmetic coder and dynamic binary-tree models for
  literal/char/length/position symbols, 32 KiB decoder ring (`swd_dinit`
  equivalent), end marker. Decoding is bounded by declared `olen` and
  output CRC, all model state per call, zero-initialised ring.
- **HSC**: finite-context (lengths 0..4) arithmetic-coded model with hash
  chains, frequency blocks, expiry/refresh logic, escape/masking and
  contraction counters, end marker. Ported into a heap `HaHsc` struct with
  exact original initialisation (Park-Miller hash table, `NUMCON=10000`,
  `NUMCFB=32760`, `MAXCLEN=4`, `MAXTVAL=8000`, etc.), all arrays freed on
  every path; no global state.
- **Arithmetic input**: bounded to `clen`; valid LGHA streams read 1-2
  virtual `0xFF` bytes on final normalization, so up to 8 virtual bytes are
  allowed then `too_far` fails the decoder (prevents corrupt-stream spin).
  Output cannot exceed `olen`; ASC/HSC pay attention to the decoded end
  marker and exact output count, CRC-32 is verified with zlib, partial output
  is deleted on failure.
- **Provider**: `HaOpen` shares header parsing between listing and extraction
  (U16 count bounded against file size first), `szMode` is `stored`/`asc`/
  `hsc`/`dir`/`special`, attrs map to the house `----W` layout, `uOSType` 0,
  `pathMake` + `CheckStr` + `arcproc` + 8.3 fallback + `-j` work like HKI.
  XML/HA SFX loads are not claimed, and machine headers other than DOS
  (`mdilen=2`, `mdtype=1`) are refused.

Verified on VC6, VC4 and Win64 against `lgha/lgha.exe` output and source
files.  Tracked fixtures `fixtures/ha/` (CPY, ASC, HSC, mixed tree with
directory + empty file + nested member): all extract byte-identical and
`lgha.exe x` agrees.  TEMP corpus (forced CPY/ASC/HSC, default, tuned ASC
`/c16 /l4096`, 150 KB pattern, 200 KB zeros, 479,480 B text, 900 KB CPY
archive, nested dirs) matches every source file byte-for-byte.  45
malformed/edge mutations (truncation, signature/count/type/length/CRC/
machine-header faults, corrupt ASC/HSC payloads, special entries, huge
declared sizes, path traversal with literal `\` and `0xFF` separators)
produce no crash, hang, path escape, or partial file; lowercase names are
normalised, and a flipped ASC padding tail byte is accepted exactly as
`lgha.exe t` accepts it.  Forced `XACRETT_8DOT3=1` gives `LONGFI~1.TXT`.
Note `lgha.exe` itself crashes extracting some large ASC members from its
own generated archives (e.g. the 150 KB pattern member); our decoder
matches the source bytes and CRCs there.

## Reproducing the compressed tables

Both table-compression steps are reproducible entirely from the tree:

- Brotli: `python src-0.49.17/brotli/common/mkdictionary.py` regenerates
  `dictionary_blob.h` from the still-tracked `dictionary_inc.h`.
- UHARC: `python src-0.49.17/uharc/mktables.py` regenerates all eight
  compressed files from `src-0.49.17/uharc/tables_original/` (the pristine
  pre-compression sources, kept as provenance and not in `XacRett.dsp`).
  Both scripts were verified to reproduce the committed files byte for
  byte in a scratch copy.  They are one-shot/destructive by design: they
  read only the pristine sources, never their own output, so they are safe
  to re-run.

## StuffIt port

Independent C/C++ port of the LGPL-3.0 `newtua-stuffit` / `newtua-common`
reference (never vendor those crates; they are XADMaster ports).  Classic
`.sit` now works: `StuffIt.h/.cpp` (container), `Sit13.cpp` + generated
data-only `Sit13Tables.h` (method 13), and shared primitives in
`StuffItCodec.cpp` (RC4, RLE90, LZW, inline-tree Huffman, CRC-16/ARC,
prefix codes).  `CSitTool`/`COpenSit` are type 88.  Resource forks are
written as `<name>.rsrc`; classic encryption is unsupported by design
(the key comes from an external Mac 'MKey' resource).

Trap: `Sit13Tables.h` must declare `META_CODES` as `unsigned short` —
several values exceed 255, and truncating them to `unsigned char` made
every dynamic-table member fail with a CRC mismatch while static-table
members still worked.

The StuffIt 5 banner container is in too (`Sit5Decode.cpp`, type 89):
100-byte banner, optional blocks, offset-linked tree, both forks, SFX
stub, RC4+MD5 password check.  It parses `Canfield.sit` and all 18
banner fixtures; store members extract byte-exact, but nearly every
real member is method 15 so full extraction still needs Arsenic.
Traps: heap-allocate the directory table (2 MB stack overflow), skip
phantom directories before the second-block parse, `headersize` excludes
the second block, and exclude the format string's NUL in the banner
compare.

Method 15 (Arsenic) is in (`Sit15.cpp`, `Sit15Tables.h`): carry-less
26-bit arithmetic coder, adaptive models, bijective zero-RLE selectors,
MTF, inverse BWT, final RLE, XOR randomization and the internal CRC32
(read but not verified).  `Canfield.sit` extracts both members byte-exact
and 13/18 StuffIt 5 banner fixtures pass; the other five are the password
ones, which the harness cannot drive (`dlltest_noj.c` ignores `-p`).
Classic fixtures remain 2/3 by the same harness limitation.

Method 5 (LZAH) is in (`SitMethod5.cpp`): 4096-byte pre-filled window,
314-leaf adaptive Huffman tree with promotion/rearrangement and rebuild at
`0x8000`, static 64-symbol distance code + six low bits, MSB-first.
Verified byte-exact on two mirror-encoded fixtures — `fixtures/stuffit/
method5-small.sit` (35 B) and `method5-reconstruct.sit` (50,000 B, forces
a tree rebuild).  The authentic fixtures use methods 0/13/15 and remain
unchanged.

StuffItX codec-ID probe (2026-11-28): built the LGPL-3.0 newtua crates
as an oracle in TEMP with Rust 1.100 + a WinLibs MinGW target (the local
VC6/2003 SDK cannot link modern Rust std).  `freshDragInstall.img.sitx`
contains **one** entry, `frshDrag.img`, 765,460,480 bytes, with
`compression_name() == "Deflate"` and no preprocessor.  So Brimstone /
PPMd variant G is NOT needed for that fixture; the path is SitX container
+ `inflate_sitx` (6-bit `numdistances`) + CRC32.  XADMaster's `PPMd/`
(VariantG.c, Context.c, RangeCoder.c, SubAllocatorVariantG.c/brimstone)
is LGPL-2.1 (see `XADMaster/LICENSE`) — reference-only, never vendor;
an independently rearchitected decoder is now included; the reference sources remain unvendored.
Provenance re-audit (2026-11-28, TEMP `sitx_provenance_audit_committed.py`, run
against the COMMITTED `SitxPpmd.cpp`/`.h`, sha256 `142E5A4C..` / `03773FEF..`):
zero exact comment overlaps with `XADMaster/PPMd/{VariantG,Context,
SubAllocatorBrimstone,RangeCoder}.c`; identifier overlap is only C keywords
and generic names; the longest shared token runs are the format's own
constant tables (36 tokens of VariantG's `0x3CDD,0x1F3F,..` table, 38 tokens
of Context's `{25,14,9,..}`) plus an `#include` line.  Token similarity ratios
0.02-0.09.  That is the intended shape -- reference-derived model constants,
independently written control flow -- and matches the attribution in
`StuffIt/NOTICE`: rearchitected, NOT clean-room.  This is a structural check,
not a legal sign-off.

StuffItX is now type 90 (`SitxDecode.cpp`, `SitxTool.cpp`, `COpenSitx`):
the element tree/catalog, forks, directories, empty files and solid slices;
stored, Brimstone/PPMd variant G, modified Deflate, one-byte-key RC4 and
the x86 E8/E9 filter. Unknown codecs/encryption/English preprocessing and
checksums are refused. Members commit through temp files only after exact
size and optional solid-stream CRC32 validation. Unsupported recovery or
redundancy tails list the validated prefix but refuse extraction.

Brimstone is a rearchitected C++ implementation of XADMaster PPMd Variant G /
Brimstone behavior. Model constants and update logic are reference-derived; it
is not a clean-room implementation. No XADMaster source files are vendored.
Three audit fixes have direct regressions: split remainders are reinserted,
the final 64 MiB unit is reachable, and a null successor cannot return false
success. All three 1-based handle arrays allocate capacity+1, with direct
final-slot regressions. The authentic 68-byte catalog body gives the expected
78 bytes on VC6/VC4; 9/9 mirror vectors and 20000 guard-fuzz cases pass. The TEMP
15-case provider matrix is 15/15, and official `lsar`/`unar` 1.8.1 agree on
all eight successful fixtures. Three small fixtures are tracked under
`fixtures/stuffit/`.

`freshDragInstall.img.sitx` lists `frshDrag.img` at 765460480 bytes, but its
validated Deflate prefix ends at 181403648 bytes and unsupported
recovery/redundancy data follows. Full extraction stays blocked until that
format is independently proven; no partial output is committed.  The file
was REMOVED from the workarea root on 2026-11-29 (not moved: neither TEMP
nor \\roy-xp\c\devel has a copy), so the authentic cases of
`sitx_dll_matrix.py` now report `open failed` for BOTH old and new DLLs;
that is a missing fixture, not a provider regression.  The small
authentic CC0 `.sitx` fixture still fails with `unknown catalog tag 63` in
both our parser and the reference tools. The remaining StuffItX gaps are
the other codecs, English preprocessing and recovery/redundancy.

## Static-table audit (2026-11-27)

After the Brotli dictionary and UHARC tables were compressed, a full-tree
scan of every `.c`/`.cpp`/`.h`/`.inc` found **no other large table worth
compressing**.  Only two arrays >= 4 KB remain and both are our own
compressed blobs.  The biggest genuine tables are Brotli's `kCmdLut`
(704 x 8 B = 5.6 KB), zlib's slice-by-4 CRC braid tables (~9 KB total,
performance-critical), zlib's `lenfix` (6 KB) and SQX's Blowfish `SOURCE_S`
(4 KB); everything else is a 256-entry CRC/S-box/JIS table (~1 KB).  All
132 remaining initialisers together are only ~88 KB of source bytes, many
duplicated across listing/extraction TUs and some discarded by `/OPT:REF`
(e.g. the W=8 braid tables in `zlib/crc32.h` are not compiled on x86).
Do not repeat this optimisation for them - the saving would be a few KB at
the cost of another runtime inflate and more state.

## Pre-commit checklist

1. Byte-diff audit clean (no SJIS churn).
2. Full `build.bat` with zero `FAIL` lines + relink.
3. Regression: `runarcwatch.ps1` 18/18 MATCH when ArcTool changed;
   `dlltest list` spot-checks when providers changed.
4. `git status` shows only intended files; commit with `-c` identity.

## Host ABI: INDIVIDUALINFO is packed (558 bytes) -- settled 2026-11-28

The 64-bit DLL crashed with 0xC0000374 (heap corruption) during Noah's
listing (lst_dll -> operator new), while the dlltest.exe harness never did.
Cause: Noah declared INDIVIDUALINFO under #pragma pack(1) (558 bytes) while
the DLL used default packing (560 bytes) at the time. XacRettFindFirst/Next
do memset(_lpSubInfo, 0, sizeof(INDIVIDUALINFO)), so every entry overran
Noah's array element by 2 bytes and corrupted the heap. Measured with a
packed-struct probe: 1481/1481 entries on platform.ja and 44/44 on
gmud*.uha had the guard byte overwritten.

Settled by roytam1 in b22e298 ("checked 7-zip32 and lychee, both packed"):
the DLL now ships `#pragma pack(1)` around `INDIVIDUALINFO` in
`src-0.49.17/OpenArchive/OpenArchive.h` (558 bytes), matching the hosts
that were already packed.  Do NOT revert it, and do NOT go back to the old
advice that the fix belongs in the host -- that paragraph was written
before the decision.  The load-bearing rule is that the host and the DLL
use the SAME packing; the crash came from them differing, not from either
particular choice.  Keep both sides packed.

## BriefLZ (.blz): BriefLZ 1.00 and 1.30 support

`blzpack` has two block layouts, both with a 24-byte header starting with
magic bytes `62 6C 7A 1A` and version 1:

- **BriefLZ 1.00** (`blzpack.blz`): all six 32-bit fields are
  little-endian, so the magic numeric value is `0x1A7A6C62`; blocks are
  the fixed 56 KiB size; both block CRCs are always present.
- **BriefLZ 1.30** (`blzpack130.blz`): fields are big-endian (network
  order), so the magic numeric value is `0x626C7A1A`; default block size
  is 1 MiB (configurable with `-b`); the two CRC fields are `0` (absent)
  unless `-c` is used, and a nonzero CRC is verified.

The provider originally read big-endian fields unconditionally with a
fixed 56 KiB buffer and unconditional CRC checks, so 1.30 archives with
larger blocks or without checksums failed.  Our earlier 1.00 fix switched
only to little-endian, which broke 1.30.  `BlzTool.cpp` now auto-detects
the version word byte order (`01 00 00 00` = 1.00, `00 00 00 01` = 1.30)
in both extraction and `OpenBlz.cpp` listing, reads fields accordingly,
and caps blocks at 56 KiB for 1.00 and 256 MiB for 1.30.  Blocks are
allocated dynamically per header, so multi-block archives (including
default 1 MiB 1.30 blocks and `-b` sizes) work.  A zero CRC is treated
as absent only in 1.30, matching the reference `-c` semantics.  Both
formats share the same compressed bitstream; our bounded `blz_depack`
decodes both (the 1.30 trailing delimiter is simply past the target
length), still deleting the partial output on any header, CRC or decode
failure.  Official 0.49.17 fails both the 1.00 sample (LE version) and
the 1.30 sample (69 KiB block over its 56 KiB limit); this is a
deliberate divergence fix.

Verified: `blzpack.blz` (1.00, 53248 B, sha256 `ee93c9ae...`) and
`blzpack130.blz` (1.30, 69632 B, sha256 `2ab01203...`) extract
byte-exactly against the reference `blzpack.exe` and Python oracles;
listings show `blzpack orig=53248 comp=28967 crc=E35ED83A` and
`blzpack130 orig=69632 comp=38649 crc=00000000`; fresh 1.30 archives
cover `-c`, `-1`/`-9`, `-b 64k`, `-b 2m`, default 1 MiB multi-block
(3 blocks over 3,040,000 bytes) and a no-checksum sample; fresh 1.00
reference archives still pass; CRC-corrupt, truncated, malformed-version
and oversized-header negatives write nothing with no crash or hang.
VC6 full build 0 FAIL; VC4 DLL and Win64 DLL both list and extract the
1.00 and 1.30 samples and the large multi-block archive byte-exactly.

## aPLib: optimized safe depacker (workarea aplib reference)

The workarea `../aplib` project (aPLib 1.1.1 DLL reconstruction, never
vendored) has a faster safe decoder: macro-inlined bit/gamma readers
(sentinel-tag rotation) and unrolled 4/8/16-byte match copies with an
overlap-safe tail, plus the `R0`/last-offset `-1` initialisation and the
gamma/offset overflow guards that the old provider omitted.  Ported into
`aPLibTool.cpp`: `aP_getbit_safe`/`aP_getgamma_safe` are gone and
`aP_depack_safe` is the single optimized routine.  Extraction now checks
header size/packed/original bounds, supports headers larger than 24 bytes,
verifies both packed and output CRC-32 (zlib), checks the decoded length,
writes only after a successful decode and deletes the output on write
failure.  `Check` accepts `AP32` with header size >= 24 within the file.

Worth it: the reference decode core on a 32 MB mixed APK benchmark
(`appack` packed) measured 69.2 -> 35.9 ms (~1.9x).  Full VC6 provider
extraction (6 alternating runs): 32 MB mixed old median 60.7 ms, new
without CRC 48.0 ms, new with CRC 61.6 ms (the two CRC passes cost ~13 ms
on 32 MB); 4.3 MB literal-heavy `platform.ja` old 30.3 ms, new without
CRC 21.3 ms, new with CRC 24.7 ms (-18%).  Object `.text` is 1,776 ->
2,736 bytes (+960), DLL sizes VC6 unchanged 1,695,744 (section slack),
VC4 1,915,392 -> 1,916,416 (+1 KiB), Win64 2,279,936 -> 2,280,960
(+1 KiB).  CRC validation is retained per the reference safe wrapper.

Verified: 16 `appack`-generated fixtures (1 B..265 KB, offsets
1/2/3/4/5/7/8/15/16/17 and large offsets, zero-fill, incompressible)
plus 32 MB mixed and 4.3 MB `platform.ja` extract byte-exact to the
original and the reference `appack d`; 80 malformed random payloads with
valid packed CRCs and header/CRC/truncation negatives produce no output,
no crash and no hang; an injected 8-byte extended header extracts
correctly; VC4 and Win64 DLLs extract the fixtures byte-exactly.


## ASK/APK: foreign .apk files and the Neo_ASK packer (2026-12-24)

`tools/askpack.c` is a standalone C89 packer for Neo_ASK `.ask`/`.apk`
(usage in its header comment): 4-byte LE original size + 3 raw leading
bytes + LZSS flag groups for `.ask`; count byte + newline-terminated
names (1..29) + BE32 member stream sizes + the member streams for `.apk`.
Inputs must be 3..268435456 bytes (the header holds the first 3 raw
bytes, and UnPack requires the 3-byte minimum).  A 3-byte `.ask` stream
is 7 bytes, so single-file mode adds one ignored pad byte because
`UnPack_ask` requires an 8-byte minimum; APK member chunks go straight to
`UnPack` and keep the 7-byte size.  Verified 73 single-file cases plus
APK cases (6 members, 255 members, nested paths, 3-byte member), and strict
VC6/VC4 `/TC /Za /W4 /O2` builds.

The `.apk` extension is shared with aPLib (`AP32` header).  `CaPLibTool`
owns `.apk` in the first routing pass; a headerless aPLib stream (for
example from `apultra` 1.4.8) has no `AP32`, so the old fallback reached
`CAskTool::Check`, which accepted every `.apk` by extension, and then the
unvalidated APK paths in `OpenAsk.cpp`/`AskTool.cpp` could read OOB or
spin/crash (`dlltest list` on a 7 KB `LICENCE` apultra stream hit
`0xC0000005`; `OpenAsk`'s `sscanf("%[^\n]")` had no width limit and no
NUL-terminated heap, and it `fclose`d `fp` without clearing it).  `Cut`
also checked only `size > file_length` and `p + size < p`, not that the
member fit in the remaining file.

`src-0.49.17/AskFormat.h` now holds the shared validators:
`AskOutputSizeOk` (also fixes the 32-bit `file_length * 4096` overflow
in `UnPack`'s expansion gate), `AskAskHeaderOk`, and
`AskApkParseDirectory` (1..29-byte names with a newline, no embedded NUL,
sizes >= 7 and the directory + sum of member chunks fitting the file;
count 0 is accepted only for a one-byte archive).  `CAskTool::Check`,
`UnPack`, `Cut` and `COpenAsk::FindFirst` use them; `OpenAsk` parses into
`ASK_APK_ENTRY`, bounds every access and clears `fp` after closing.
Headerless aPLib `.apk` files now route as type 0 and fail cleanly
instead of entering the Neo_ASK decoder; AP32 aPLib `.apk` still routes
to `CaPLibTool`/type 60 and extracts byte-exactly.  Valid Neo_ASK `.ask`/`.apk` files (the `askpack` matrix and
255-member tests) still list and extract byte-for-byte.  168 truncated,
mutated, random and crafted `.ask`/`.apk` cases finished with no crash or
timeout (under 2 s each); VC6 compile of the two touched units and the DLL
link, plus VC4/Win64 compile of both units, are clean.  `AskFormat.h` is
listed in `XacRett.dsp`
(no new compiled unit, so no Makefile object change).

## Speed sync from workarea arg / brieflz / jam (2026-12-24)

- **ARG** (`../arg/arg.c`): ported the buffered 16 KiB input state with a
  32-bit LSB-first bit buffer, the 12-bit Huffman decode lookup table and
  16 KiB chunked output.  The old per-bit `fgetc`/`fputc` path is gone.
  `TEST.ARG` (2.45 MB output) full extraction: 65.9 ms -> 18.9 ms
  (~3.5x); `fixtures/arg/LICENCE.ARG` and a 4-file archive (Huffman,
  stored and raw-fill entries) extract byte-exactly.  Tabulated decode
  and padding in the 4 KiB table cost about 1 KiB object text.
- **BriefLZ** (`../brieflz/depack.c`/`depacks.c`): ported the 256-entry
  gamma2 lookup table and the virtual-first-literal safe state (plus the
  32-bit gamma overflow guard).  The 1.00/1.30 header support is
  unchanged; `blzpack.blz`, `blzpack130.blz` and a 32 MB multi-block
  archive extract byte-exactly.  Full extraction 35.7 -> 35.0 ms on the
  32 MB case (the remaining time is file I/O/glue); the reference's new
  `brieflz.c` packer tuning is compression-only and not applicable to
  this extractor.
- **JAM** (`../jam/MAY96|AUG96/SRC/UNJAM.C`, `JAM_ENHANCED` ignored):
  ported the 8 KiB buffered input/output, buffered `write_string` phrase
  construction and bulk `write_out_data`; kept the old dictionary
  son-chain side effects exactly and the stored path now copies in
  chunks.  Full extraction: `MAY-big.bin.jam5` 8 MB 159.7 -> 97.0 ms
  (~1.65x), `AUG-big.bin.jam8` 160.2 -> 99.1 ms, `MAY-big.txt` 135.2 ->
  77.4 ms, `AUG-big.txt` 136.7 -> 80.0 ms; faster than the reference
  console tool (109 ms for `MAY-big.bin`).  May/Aug fixtures, stored,
  password-encrypted (`secretpw`) and auto-detect big archives match old
  output byte-for-byte.  `JamTool.h` gained buffer members, so
  `XacRett.cpp` (which constructs `CJamTool`) must be rebuilt after any
  future layout change; full VC6 build and explicit VC4/Win64 XacRett
  rebuilds were done here.
- **aPLib** (`../aplib/`): no new decoder changes since the port in
  `b18ff15`; its recent `aplib.c` changes are compression-ratio tuning in
  the packer, not extraction speed.

Verified: VC6 full build 0 FAIL; VC4 and Win64 DLLs rebuilt (including
`XacRett.cpp` for the JAM layout) and extract the BriefLZ 1.00/1.30
samples, ARG fixtures and multi-entry archive, aPLib fixture, and JAM
May/Aug/large/encrypted fixtures byte-exactly.  Final DLL sizes: VC6
1,699,840; VC4 1,920,512; Win64 2,286,592 (all three ports together
+4,096 / +4,096 / +5,632 bytes vs the pre-sync builds).

## BELON (.bel): reference validation and copy-path benchmark (2026-12-24)

`../belon/belon.c` differs from our provider decoder in two ways:
stricter stream validation (`ctrl_section_end`/literal bounds, `run == 0`
and no-literal run rejection, truncated control/literal failure) and
`memcpy`/`memset` fast copies.  The validation is worth having and was
ported: the control stream is bounded by `doff`, repeat runs require a
preceding literal byte and `run >= 1`, a run-out of control/literal bytes
returns false before any output file is created, and the output buffer has
the reference's +2 slack.  The allocation size is otherwise unchanged.

The copy change is NOT worth it on the VC6 build and was not retained.
A 200-iteration in-process VC6 `/O2` benchmark gave old byte loops vs the
reference `memcpy`/`memset` version: `literal1m` 0.409 vs 0.524 ms/iter,
`mixed4` 0.734 vs 0.821, `zeros7` 0.764 vs 0.807 (the old byte loops are
already tighter for the small literals/runs this format emits; repeated
full extraction is I/O-dominated and unchanged within noise: 47.7 vs
47.4 ms, 43.3 vs 43.0, 24.3 vs 23.9).  Keep the byte loops.

Verified: `fixtures/bel/LICENCE.bel` (18340 B, sha256 `6c4beace...`) and
three `belon_cli.exe` archives (`literal1m`, `mixed4`, `zeros7`) extract
byte-exactly with old/new; truncated header, bad/oversized `doff`,
truncated control and truncated literal all fail with no output.  VC6
full build 0 FAIL; VC4 and Win64 DLLs rebuilt and unchanged in size
(1,699,840 / 1,920,512 / 2,286,592).


## Dzip v3.1 demo decoder and validation (workarea `dzip` reference)

`DzTool.cpp` was upgraded from the old Dzip 2.5 lineage to the Dzip v3.1
reference decoder (`../dzip/src/decode.c`, `v1code.c`, `main.c`,
`uncompress.c`). The provider still uses the tree's zlib for the container
streams; no reference minizlib or new build units were added.

- Header/directory validation now matches the reference: magic `DZ`,
  `major <= 3` (v3.1 archives `44 5A 03 01` were previously rejected by
  `Check`), `numfiles & 0xF8000000 == 0`, directory offset/size fit,
  entry name length `1..257`, and `TYPE_DEMV1` only in v1 archives.
- Per-entry CRC checks were added: directory CRC is the uncomplemented
  value, so the expected value is `zlib crc32 ^ 0xffffffff` (the provider
  tracks it with `dz_global_crc` while writing, including demo output).
  PAK parents and directories are exempt as in the reference. The listing
  path (`OpenDz.cpp/.h`) validates the same header/directory rules and uses
  a member index instead of a function-static counter.
- Demo decoding (`demDecode`) now uses the v3.1 reference core: `MAX_ENT`
  32768, FitzQuake/Nehahra protocols, new messages (`fog`,
  `spawnstatic2`, `spawnstaticsound2`, `spawnbaseline2`), expanded
  sound/clientdata/spawnbaseline/updateentity forms, literal `0xff` chunks,
  plus the legacy `demv1_*` helpers and shared-zlib v1 path.
- zlib pitfalls: `init_zlib` must initialize the stream before filling
  input, and uses `inflateInit2(&zs, 15)` because this tree's Deflate64
  patch raises `MAX_WBITS` to 16. `read_from_zlib` refills only when
  `avail_in == 0 && ztotal > 0`, and stops at `Z_STREAM_END`.
- `fixtures`/TEMP verification: all 20 unique `dzip-selftest` archives
  match the reference `dzip.exe` on VC6/VC4/Win64 after regenerating the
  stale `mini_block/exact.dz` with current `dzip_msvc6.exe`/`dzip_c89.exe`
  (347 B; current `dzip.exe` makes 348 B; all verify and extract cleanly
  with the reference). The old 1033-byte `exact.dz` had been produced by
  an older encoder and carried a corrupt trailing zlib block; the reference
  tools reported a CRC error and wrote 0 bytes, while our decoder stopped
  at the declared 131072-byte output, verified its CRC, and matched the
  original `exact.txt` byte for byte (so it also tolerates that stale
  archive). 40 `dzip-fuzz` archives extract byte-identical to their
  `in.dat` on all three builds. Synthetic v1 text/binary and minimal v1
  demo archives match `dzip.exe`, and 116 truncated/flipped/crafted
  negatives exit cleanly without crash, hang, or listing overrun.
- VC6 clean build 0 FAIL; VC4 and Win64 rebuilt. Sizes: VC6 1,699,840 ->
  1,716,224; VC4 1,920,512 -> 1,938,432; Win64 2,286,592 -> 2,292,736.
  Shift-JIS audit clean (all high-byte comment lines preserved; moved
  `deflate`/decoder-message/flush comments are byte-identical).


## BGA (.gza/.bza): bga32 reference hardening (2026-12-25)

Re-checked the workarea `../bga32` reconstruction (Bga32.dll 0.37). Its
maintained zlib 1.3.1 / bzip2 1.0.8 are already covered by the tree's
zlib 1.2.13 / bzip2 1.0.8, so no libraries were vendored; the worthwhile
part was its validation and extraction hardening, now ported to
`BgaTool.cpp` / `OpenArchive/OpenBga.cpp`:

- Strict header validation: signature must be exact `GZIP` or `BZ2\0`
  (mixed `GZ2\0` / `BZIP` no longer accepted), `dir_name_len` and
  `file_name_len` are each capped at `0x104`, and checksum is the signed
  byte sum from offset 4. `FindHeader` now tries offset 0 first and only
  scans an appended header for PE/SFX files (`MZ` + `PE\0\0` at
  `e_lfanew`, limit 61439 bytes), matching Bga32.dll. Non-PE files with an
  embedded header (e.g. TEMP `bgasfx2/true_sfx.exe`, a gzip stream) are no
  longer claimed; PE SFX (`bgasfx3/ourtrue.exe`) still extracts. Both
  `Check` and `OpenBga` listing use the same validation.
- Extraction integrity: payload range is checked against file size;
  compressed payload is copied bounded by `stored_size` to a temp file
  (`GetTempPath`/`GetTempFileName`, deleted on all paths) and decoded from
  it (`gzread` / `BZ2_bzRead`) consuming the full stream, checking read
  errors, `gzclose() == Z_OK`, exact output `original_size`, and `fwrite`
  errors. Stored members require `stored_size == original_size`. Failures
  delete the output and cause Extract to return false; clean EOF with <4
  trailing bytes succeeds, while a truncated/bad next header (>=4 bytes)
  fails just like the reference. (`m_Endflg` retains its original early-
  return line and its style comment.)
- Directory entries (`stored_size == 0 && file_name_len == 0`) create the
  directory without opening a file and are skipped under `-j`.
- Legacy method 0 now matches the reference: an external-extension name
  means stored (no `stored_size == original_size` pre-check; a mismatch
  then fails the size check), rather than falling back to compression.
- **Path traversal fixed (real escape found during testing).** BGA now
  runs `BgaSanitizeName` before `kiutil::pathMake`: DBCS-aware backslash
  normalization, drive `C:` -> `C_`, leading separators stripped, every
  dot-only segment (including the final component) rewritten to
  underscores. Before this, `bgatrav/trav.gza`'s `C:/abs/evil2.txt` was
  written outside the output directory as `C:\abs\evil2.txt` because
  `pathMake` skips the drive but leaves its pointer offset stale. Now all
  six `trav.gza` members land inside the output as `__\__\evil1.txt`,
  `C_\abs\evil2.txt`, `ok.txt`, `root\evil4.txt`,
  `server\share\evil3.txt`, `sub\__\evil5.txt` -- matching the bga32
  reference's `check_path` output. Other providers' `pathMake` behaviour
  was not changed in this commit.
- Listing sets `dwCRC = 0`, `uFlag = 0`, `uOSType = 0`, resets `wRatio`,
  and reports `szMode` as `stored` / `gzip` / `bzip2` instead of `BGA`.
- Verified on VC6/VC4/Win64: all 54 unique TEMP BGA fixtures extract
  byte-identically old vs new (existing valid data); crafted valid
  gzip/bzip2/stored/empty/dir/multi/PE-SFX and 3 MB multi-chunk streams
  pass; 14 crafted negative cases (mixed sig, bad checksum, huge/truncated
  second header, truncated/short/extra gzip and bzip2 streams, stored
  mismatch, legacy compressed, non-PE SFX) fail cleanly with no unexpected
  output; 128 mutation fuzz cases have no crash or hang; `trav.gza`
  sanitized tree matches on all builds; listing matches across all builds.
  VC6 clean build 0 FAIL; VC4 1,938,432 -> 1,940,480 bytes; Win64
  2,292,736 -> 2,296,832 bytes; VC6 stays 1,716,224 (section slack).
  Shift-JIS audit clean (all original high-byte comment lines preserved,
  no new high bytes).


## HA (.ha): foreign archive support from lgha 2fa4288 (2026-12-26)

Re-checked the workarea `../lgha` reference after commit `2fa4288` ("Add
flexible HA archive reader and /8 DOS mode"). Ours did need updating:
`HaDecode.{h,cpp}` / `HaTool.cpp` now read foreign `.ha` archives like
`lgha`'s default reader; `OpenHa.cpp` needed no code change (it uses the
updated `HaMember` fields). No reference source is vendored.

- **Flexible machine headers**: after path/name read the `mdilen` byte and
  `mdilen` bytes (`0..255`). `MSDOSMDH` (`mdtype=1`, `mdilen>=2`) takes the
  DOS attr from `mi[1]`; `UNIXMDH` (`mdtype=2`, `mdilen>=7`) reads a U16 LE
  mode/attr word at `mi[1..2]`, UID/GID at `mi[3..6]`, derives DOS attr
  (`0x10` directory / `0x20` file, plus `0x01` read-only when owner-write
  bit `0x80` is clear); unknown types, short headers and `mdilen=0` use
  fallback `0x10` for raw method `0x2E` else `0x20`. Extra machine bytes are
  skipped. `HaMember` gained `attr16`, `mdilen`, `mdtype`.
- **Tombstones**: raw type `0xFF` records are parsed (fixed header + name +
  machine bytes), payload skipped, excluded from the live count and omitted
  from listing/extraction. Leading/interleaved/trailing tombstones work
  (`tomb_test`, `tombedge2`). `HaOpen` scans to EOF, requires live count ==
  archive count and exact file consumption; `HaCheckBuffer` now accepts a
  first-record tombstone and arbitrary machine headers while still rejecting
  bad magic/counts/lengths/truncated headers.
- **Names preserved**: removed the old forced uppercase in `haReadZString`;
  `0xFF` path separators still become `\`; 255 bytes each remain the limit.
  Mixed-case/long foreign names now extract/listed as stored (old `LONG2.HA`
  now yields `LongFileName.txt`, not `LONGFILENAME.TXT`).
- **Timestamps now match lgha default**: replaced the LGHA legacy
  `t - 0x3840` arithmetic with standard HA/Unix `time_t` conversion through
  `kiutil::localtime32` to DOS local date/time (2 s resolution). This is
  correct for Ha32/Linux foreign archives (`readha32_msdos`, `unixarc`, etc.)
  and matches new `lgha` default; the old legacy `/8` interpretation is not
  applied (XacRett has no `/8` switch; old LGHA archives keep identical bytes
  but their displayed/extracted dates shift the same way new `lgha` default
  shifts them).
- **Special entries supported**: method `0x2F` or `UNIXMDH` mode types
  `0x1000` FIFO / `0x2000` char / `0x6000` block / `0xA000` symlink /
  `0xC000` socket are no longer refused up front. On Windows they extract
  best-effort as regular files matching `lgha`'s non-privileged fallback:
  symlink target payload without trailing NUL, FIFO empty, device raw payload,
  unknown Unix type empty, non-UNIX special raw payload. No real symlink/FIFO/
  device nodes are created. Directory detection follows `lgha`: raw method
  `0x2E`, DOS attr `0x10`, or Unix mode `0x4000`; directory takes precedence
  over special (so `special_zero.HA`'s attr-0x10 0x2F entry is a dir).
  Removed the old raw-0x2E zero-size/crc requirement and regular-file
  `attr&0x10` rejection to match lgha (`file_attr_dirbit.HA` and
  `raw_type_dir.HA` now extract as directories; `raw_type_special.HA` writes
  its 18-byte payload).
- Verified: VC6/VC4/Win64 extraction matches `lgha.exe x` content/tree on
  `readha32_msdos/test.ha` (8 entries, mixed case), `unixarc/u.ha` (Unix dir/
  stored/symlink/FIFO/device), `tunix/u.ha` + `tunixx/u.ha` (tombstone +
  unknown mdtype5 dir/special), `tomb_test/T.HA`, `tombedge2/E.HA` (trailing
  tombstone), `mdvar2/M.HA` (mdilen 10/1/0, mdtype 2/9), `legacy8/ARC.HA`,
  `cross_h32_t`/`cross_h32_x`, `h32case_adr`/`h32case_ad`/`h32case_ar`/
  `h32case_a`, `h32_mix`, `ts_h32`, `sfx_h32`, `ha_long/LONG2.HA`/`TRAV.HA`
  and all four tracked `fixtures/ha` archives; extracted timestamps match
  `lgha` within DOS 2-second resolution. `ha_neg/` old malformed cases still
  refuse or behave as lgha expects, except the intentionally newly supported
  foreign/special cases; 123 mutated foreign archives finished with no crash
  or hang. Note `tomb_h32/T.HA` has a dummy B.TXT CRC (`0x12345678`); lgha
  writes the file despite printing CRC Error, while our strict CRC provider
  deletes/fails (use `tomb_test`/`tombedge2` with valid CRCs).
- VC6 clean build 0 FAIL; VC4 1,940,480 -> 1,941,504 bytes; Win64
  2,296,832 -> 2,297,856 bytes; VC6 1,716,224 -> 1,720,320 bytes.
  `HaDecode.*`/`HaTool.cpp` are pure ASCII (no SJIS churn).


## LHARK level-1 -lh7- mapped to -lk7- (lhasa rule, 2026-12-26)

The workarea-root `Lhark04b.exe` is a LHARK-A SFX archive with four `-lh7-`
members. Our provider listed it and extracted files of the right sizes but
the **bytes were wrong**: normal LH7 and LHARK's private `-lh7-` are
incompatible, and our header parser ignored the LHARK OS byte.

- The workarea `../lhasa` reference detects LHARK in `lha_file_header.c`:
  `header_level == 1 && os_type == ' ' (0x20) && method == "-lh7-"` ->
  rename `compress_method[2]` to `'k'` (`-lk7-`). `lha_decoder.c` already
  maps `-lk7-` to `lk7_decoder.c`; both files were already vendored
  unchanged in our tree, so no new decoder source was needed.
- Ported to both header parsers:
  * `LzhTool.cpp:CLzhTool::ReadHeader` captures the level-1 OS byte at
    `buf[24 + buf[21]]` into a local `os_type` and, at the end of the
    header, changes `h_Method[2]='k'` for that condition.
  * `OpenArchive/OpenLzh.cpp:COpenLzh::ReadHeader` already stored `h_OS`
    for level 1 and now applies the same rename.
  The existing `Extract` dispatch already lists `-lk7-` in the
  `LhasaDecode` branch, so LHARK routes to lhasa's lk7 decoder while normal
  `-lh7-` stays in the in-house `CLzhDecoder2::LH7` path (normal level-1
  headers have a different OS byte). Listing reports mode `lk7`.
- Verified:
  * `Lhark04b.exe` extracts 4/4 members byte-identical to the files the SFX
    itself wrote (`LHARK.EXE` 33267 sha `ea006a3a...`, `CHANGES.TXT` 2788
    sha `6d23430c...`, `LHARK.TXT` 12626 sha `733df8a6...`, `FILE_ID.DIZ`
    245 sha `26bdb828...`); old DLL produced wrong bytes for all four.
  * `fixtures/lzh/archives/lhark04d/lh7.lzh` now gives the same `GPL-2`
    payload as `lh5.lzh` (sha `8177f975...`), and `lh7_long.lzh` extracts
    `LONG.TXT` 399527 bytes; `lh0.lzh`/`lh5.lzh` unchanged.
  * Full 209-archive lhasa LZH corpus unchanged: 143 exact + 53
    case-insensitive + 13 expected-different + 0 no-output.
  * All 10 raw samples in `../lhasa/test/compressed/` (`lh0/lh1/lh5/lh6/lh7`
    + `lz4/lzs/lz5/pm0/pm2`) were wrapped in minimal LZH headers and decoded
    through the DLL to their expected lengths/CRC-32s.
  * VC6/VC4/Win64 extraction matches; VC6 clean build 0 FAIL. Sizes: VC6
    1,720,320; VC4 1,941,504; Win64 2,297,856 (unchanged; code fits existing
    object slack). Shift-JIS audit clean (all high bytes preserved).


## ARC: xarc7 reference sync (2026-12-27)

Compared the workarea `../xarc7` XARC 7.12/PKUNPAK reconstruction against
the ARC provider and ported the missing pieces/hardening.  Reference
sources are study-only; no xarc7 source was vendored.  All 19 authentic
xarc7 samples (methods 2/3/4/8/9/10, including `PKSQUEEZ.ARC`,
`ARC.ARC`, `ARCDOS.ARC`, `GUS_140.ARC`, `blktofth.arc`, `fcon200.arc`,
`QNE30.ARC`, `unsit23.arc`) now extract byte-identically to `xarc_c.exe`;
the legacy `%TEMP%\arctest` matrix remains 18/18 MATCH.

- **Archive metadata records `0x14`/`0x15`/`0x20`** are skipped in
  `Check`, extraction `ReadHeader`, listing `ReadHeader` and both
  `SkipSfxStub` scanner paths.  `ARC.ARC` starts with an empty-name `0x14`
  record, and `ARCDOS.ARC` interleaves `0x15` records (with member names
  in the name field); metadata records therefore bypass the normal member
  name-NUL check and their `csize` payload is skipped.  `0x1E` folder
  records also skip their payload now, and `ReadHeader` loops rather than
  recursing on metadata/folder/pop records.  `csize > 0x7FFFFFFF` is
  refused before `fseek` to prevent negative/sign-wrap seeks.
- **Method 4 (`UnSqueeze`) was truncated by the old loop bound.**  The
  decoder stopped after `hdr.usize` *decoded symbols*, but method 4 has an
  RLE post-filter, so the pre-RLE symbol count is larger than the final
  output size (e.g. `PKSQUEEZ.ARC`: 119694 symbols -> 119680 bytes).  It
  now decodes until the EOF/high leaf (normally `0x100`) as the format
  specifies, bounds all reads by `hdr.csize`, rejects malformed tree
  indices, and performs the same `0x90` packed/RLE post-filter.  This fixes
  `PKSQUEEZ.ARC` (previously produced no file because of the CRC failure).
- **Method 10 (squashed / listed as `crush`) is implemented**
  (`CArcTool::UnCrush` + `m10_*` helpers): 8 KiB sliding window with the
  initial 0x3A spaces, adaptive 314-symbol Huffman literals/lengths/EOF,
  static canonical distance tree, 8 KiB ring flush, then the shared
  `0x90` RLE post-filter.  Input is streamed and bounded by `hdr.csize`;
  malformed/truncated streams stop cleanly and fail CRC/deletion.  The
  shared `myfwrite_r` RLE writer no longer decrements the repeat count in
  the caller's buffer (`BYTE cnt=buffer[i]`): mutating the method-10
  sliding window corrupted later matches on larger members (small members
  passed, `ARC.ARC`/`ARCDOS.ARC`/`GUS_140.ARC` failed until fixed).
- **Method 8 maxbits range.**  `UnLzw` accepted only maxbits 12; it now
  accepts the format's 9..13 range.  `complib.cpp:lzw_start` and the
  clear-reset in `lzw_readonce` now initialise `maxcode = 1 << 9` when
  `maxbits == 9` (matching `limit = 1 << width` when `width == maxbits`),
  otherwise 9-bit streams spuriously widened at dictionary full.  Tested
  with synthetic literal-only method-8 archives for maxbits 9, 10, 11,
  12, 13 and a small 9-bit case; all match the reference byte-exactly.
- **Fixtures/verification.**  `xarc7` 19/19 samples byte-identical to
  `xarc_c.exe` (and listing counts match); `gen_test_arc` archive
  (methods 2/3/8/9/10) matches; synthetic `0x20` metadata, folder with
  payload + `0x1f` pop, and 5000-byte `MZ` SFX stub with a `0x14` meta
  first record extract like the reference; 338 mutated/truncated/crafted
  ARC cases (including malformed method4 trees and method10 truncations)
  finish without crash, hang, timeout or leftover output.  VC4 and
  Win64 DLLs give byte-identical results on the 19 xarc7 samples and the
  method8 maxbits matrix.  Final sizes: VC6 1,724,416; VC4 1,945,600;
  Win64 2,305,024 bytes.  (`GSARC.ARC`, which briefly failed CRC in an
  older xarc7 reference, is covered by the updated PAK section below.)
  Shift-JIS audit clean.


## ARC: PAK crushed and distilled (2026-12-27)

The updated `../xarc7` adds NoGate PAK method `0x0A` "crushed" alongside
SEA XARC method `0x0A` "squashed", method `0x0B` "distilled", and PAK sample
archives (`ARC2PAK1.PAK`, `INTRECHO.PAK`; its `GSARC.ARC` now also passes).
Ported into `ArcTool.cpp`; no xarc7 source was vendored.

- **`.pak` extension:** `CArcTool::IsType` now accepts `arc` or `pak`.
  Quake `PACK`/`SPAK` `.pak` files still route to `CQPakTool` (type 34)
  because it is earlier in `DllSub` and its pass-1 Check succeeds; ARC
  `.pak` files still win via the fallback magic check.
- **Method 10 selection:** the same method byte carries two unrelated
  codecs.  `CArcTool::UnCrush` first runs the existing SEA decoder
  (`DecodeSquash10`) with output discarded (`out=NULL`, trial count in
  `arc_out_count`); only if it succeeds with exact `hdr.usize` and
  `hdr.crc` does it rewind the payload and decode SEA for real.  Otherwise
  it rewinds again and runs `DecodeCrushed10` (NoGate PAK).  The trial
  resets the password stream position (`ppos=pass`) and member RLE state
  before each pass; `myfputc` tolerates `out==NULL` while still updating
  CRC/count.
- **Method 10 PAK crushed:** ported the 0x1F00-entry dictionary
  (`link`/`sym`/`count`/`pend`) and 0x1F4 token-kind history ring with the
  1-bit selector/raw-literal mode, `shift`/`limit` width growth, flag
  hysteresis (`hist_count` threshold 0x177), reverse pending-byte drain
  through the 0x90 RLE filter, and cyclic node-replacement scan.  Added a
  guard on positive link indices and output cap at `hdr.usize`.
- **Method 11 PAK distilled:** `CArcTool::UnDistill` reads the u16 node
  count, `bit_width` and packed node table from an LSB-first streaming
  reader, maps leaves to `0x8000 | (raw-count)`, decodes from root pair
  `count-2`, and expands literals / matches (257+, length = sym-254) from
  an 8 KiB space-initialised ring using the static `m11_d_code` /
  `m11_d_len` distance tables and dynamic extra-bit count.  No RLE layer.
  Output is capped at `hdr.usize`; table indices and bitstream bounds are
  checked.
- **Traps worth keeping:** method-10 trial requires rewind because the
  provider streams input from `arc` (unlike xarc's in-memory buffer), and
  must not touch the real output file during the trial; the PAK decoders
  are LSB-first while SEA method 10 is MSB-first; method 11's three header
  bytes are byte-aligned and reading them through the LSB reader lands on
  bit 24; a malformed method 11 table can name huge match lengths, hence
  the `hdr.usize` output cap.

Verified: all 22 `xarc7` reference samples (20 `.arc` incl. `GSARC.ARC`
plus `ARC2PAK1.PAK` and `INTRECHO.PAK`) extract byte-identically to the
updated `xarc_c.exe` on VC6, VC4 and Win64; the updated `gen_test_arc`
8-member archive (TEST2/3/4/8/9/10/10C/11) matches; the legacy
`%TEMP%\arctest` matrix remains 18/18 MATCH; Quake `.pak` spot checks
still report type 34; 144 PAK/method-10/11 mutation cases (truncation,
header flips, payload flips, huge csize, malformed method-11 tables and
random method-10 streams) finish with no crash/hang/leftover.  Final DLL
sizes: VC6 1,724,416; VC4 1,949,184; Win64 2,310,144 bytes.  Shift-JIS
audit clean.


## LZX standalone provider fixed against LZXa (2026-12-28)

Checked the standalone Amiga `.lzx` provider against the supplied
`fixtures/lzx/license.lzx` and the `../LZXa` clean-room LZX 1.21 reference
(BSD-2-Clause; studied only, never vendored; a temporary oracle was built
from a copy of its `Source/` in TEMP).  Extraction of `license.lzx` already
produced the right 18340 bytes, but listing returned 0 members, extracted
timestamps were wrong, data CRC was never checked and malformed/truncated
archives could report success with empty/partial files.  All fixed in
`LzxTool.cpp` / `OpenArchive/OpenLzx.cpp`:

- **Listing (`COpenLzx::FindSub`) had an inverted seek check**:
  `if(!fseek(...)) return false;` returned false on every successful seek past
  a non-zero `compressed_size`, so every normal LZX archive listed 0 members
  (the listing then walked into payload).  Fixed to fail only when `fseek`
  fails (and reject `compressed_size > 2 GB-1`).  Also validate the 10-byte
  `LZX` info header in `FindFirst`, check the comment read, return false on
  header-CRC mismatch, populate `dwCRC`/`wRatio`, map Amiga attributes to the
  house `szAttribute` (`----W` etc.; the old commented 8-char `wsprintf` would
  have overflowed `szAttribute[8]`), and report the old fields.
- **Date/time:** the packed 4-byte date at entry header +18 is a **big-endian**
  word with a *piecewise* year field (`yf <= 7 -> 2034+yf`, `8..29 ->
  1970+yf`, `30..57 -> 1976+yf`, `58..63 -> 1942+yf`) and a zero-based month
  (`+1`); old code used flat `1970+yf` and no month +1 (2026-12-21 displayed
  as 2020-11).  Extraction also fed local wall-clock fields to
  `SystemTimeToFileTime` (UTC), shifting by the local timezone; now listing
  packs DOS date/time directly and extraction converts DOS local ->
  `LocalFileTimeToFileTime` before `kiutil::timeSet` (DOS 2 s truncation:
  `23:38:11` -> `23:38:10`).  `license.lzx` now extracts with mtime
  2026-12-21 23:38:10.
- **Data CRC-32 and failure handling:** `extract_normal`/`extract_store`
  computed the per-member CRC-32 but never compared it to the header; a
  mismatched member is now deleted and the archive fails.  Decoder error
  paths that used to return success were fixed: `read_literal_table()`
  failure, exhausted compressed input (`source >= temp`), output write
  failure, open failure (distinguished from wildcard skip via a
  `lzx_output_skipped` flag), unknown pack mode, and store mode requiring
  `compressed_size == original_size`.
- **Header/container semantics from LZXa:** 10-byte info header (`LZX`), then
  per entry a 31-byte header + filename + comment; header CRC-32 is chained
  over the 31 bytes with bytes 26..29 zeroed, then filename and comment;
  `pack_mode` byte 11 (0 store, 2 LZX), `merged_flag` byte 12, original size
  LE32@2, packed size LE32@6, data CRC LE32@22, header CRC LE32@26, filename
  length byte@30.  Standalone zero-size entries (`merged_flag==0`,
  `pack_size==0`, `usize==0`) are now created as empty files (previously the
  old code treated every zero-pack entry as a merged continuation and never
  created a last empty member).  Merged groups (`merged_flag!=0`, leading
  entries with `compressed_size==0`, tail carrying the stream) are decoded as
  one LZX stream and split by each `original_size`; an EOF with pending
  entries fails as truncated.  The old `extract_archive` ignored `merged_flag`
  and could accept a truncated pending list.
- **Paths:** `open_output` now uses `kiutil::pathMake`'s returned pointer
  (normalizing in place with `memmove`) so drive/root prefixes cannot escape
  the output directory; wildcard-filtered members are still decoded without
  being written and their CRC is not asserted.

Verified: `fixtures/lzx/license.lzx` lists 1 member (`LICENCE.txt`,
orig 18340, comp 7000, CRC `BF47A28B`, attr `----W`, mode `LZX`) and extracts
18340 bytes sha256 `6c4beace9ad98f65...` with timestamp 2026-12-21 23:38:10 on
VC6, VC4 and Win64.  TEMP LZXa-generated archives: store/quick/normal/max
(3 members, 20588 bytes total) byte-exact; empty-only, empty-first,
empty-last and mixed empty/nonempty byte-exact; a 2-entry merged group
(2500+5120 bytes) byte-exact and a truncated mixed/merged archive refused; a
commented/subdirectory archive extracts correctly; corrupt header/payload
and truncation fail with rc 0x8013 and delete the failed member; 116 mutated
and 60 random/crafted archives finish with no crash or hang.  Final DLL sizes:
VC6 1,724,416; VC4 1,950,208; Win64 2,311,168 bytes.  Shift-JIS audit clean.


## ZAC: Zaurus ArChiver wild fixture (2026-12-28)

`fixtures/zac/WNX4110.ZAC` (77711 bytes) is a real ZAC archive found in the
wild and produced with Zaurus ArChiver on a Sharp Zaurus PDA.  It is the
version 2 container (`FF 00 26 02`, 36-byte `D1` entries, trailing `ED`) with
seven stored members, including Zaurus ArChiver itself in SH-3 Zaurus binary
layout (`WNX4.BIN`, 50992 bytes), `WNX4.APL` and five Japanese `.JPN`
resource/data files (sizes 80, 2896, 5808, 11040, 6432 and 192 bytes).  The
existing provider needed no code changes: `dlltest list` reports all seven
members with their stored v2 16-bit checksums, and extraction writes all seven
byte-exact on VC6, VC4 and Win64.  For every member the stored checksum equals
`(sum of the 36-byte D1 entry header + payload) & 0xFFFF`; the extractor copies
the stored payloads verbatim and does not enforce the checksum.  Fixture and
`fixtures/zac/README.md` are tracked; ZAC notes in `docs/` updated.


## ZAC: disassembling WNX4.BIN and `tools/zacpack.c` oracle (2026-12-28)

The Zaurus ArChiver binary inside `fixtures/zac/WNX4110.ZAC` (`WNX4.BIN`,
50992 bytes) is a little-endian **SH-3** Zaurus executable whose file offsets
map linearly to virtual addresses `0x20010000 + offset` (confirmed from literal
pools pointing at the CP932 UI strings around `0xb800`, including
the ZAC add/extract/delete/info-generation UI messages and
`WNX4.TMP`; a data template at file `0xc4c8` starts `FF 00 26 02`).  It can
be disassembled with Python capstone 5 (`CS_ARCH_SH`,
`CS_MODE_SH3|CS_MODE_LITTLE_ENDIAN`); big-endian decoding is invalid.  The
0x30-byte executable header is not part of the interpreted code; literal
references establish the `+0x20010000` mapping.

The ZAC container is fully reconstructed by this binary/fixture combination:
4-byte header `FF 00 26 02` (v2; v1 uses `01` with no per-member checksum),
then 36-byte entries (`D1` + 31-byte NUL-padded name + LE32 length), stored
payload bytes, v2 LE16 checksum = `(sum of 36 header bytes + all data bytes) &
0xFFFF`, and final `ED` terminator.  Rebuilding `WNX4110.ZAC` from its seven
extracted members in archive order returns the original 77711 bytes
byte-for-byte.

Added `tools/zacpack.c` (C89, same standalone style as `tools/askpack.c`):
`zacpack [-1|-2] [-p] [-o out] input...` creates v1/v2 ZAC archives with
basename or preserved-path member names (1..31 bytes).  VC6 and VC4 compile it
clean with `/TC /Za /W3 /O2`.  `zacpack -2 -p -o WNX4110.ZAC ...` reproduces
the wild archive byte-for-byte; generated v1 and v2 7-member test archives
(empty file, 1-byte, 1280-byte binary, 1900-byte text, 31-char name, nested
`subdir\nested.txt`) list and extract byte-exact through the DLL, and missing
input / 32-byte name fail cleanly without leaving an output.  `fixtures/zac/
README.md`, `fixtures/README.md`, `docs/SUPPORTED_FORMATS.md` and
`docs/ALGORITHMS.md` updated.

## 0.49.12-0.49.17 changelog audit (2026-12-28)

Audited every supplied changelog item against the tree and the official
0.49.17 binary (`XacRett.dll` / `XacRett.lst`) and fixed the gaps.

- **0.49.17 BEL `FindFirst` extension** (`COpenBel::FindFirst`): listing
  copied the archive basename (`LICENCE.bel`).  It now mirrors the
  extractor/`PathRenameExtensionA` rule using header bytes 5..7, so
  `fixtures/bel/LICENCE.bel` lists as `LICENCE.txt` like official.
- **0.49.17 BEL arbitrary-path extraction** (`CBelTool::Extract`): it
  only called `pathMake83`, leaving header extension bytes able to carry
  separators/dots.  It now calls full `kiutil::pathMake` and opens the
  returned pointer; a crafted `.bel` with extension bytes `..\x` lands
  under `<out>\__\x` with nothing written to the parent.
- **0.49.17 IMP file attributes** (`OpenImp.cpp`, `ImpTool.cpp`): listing
  used the house `----W` layout and extraction passed the raw 16-bit
  field.  Restored official 0.49.17 `"-----"` columns `A H R D S`
  (archive/hidden/readonly/directory/system) and extraction masks to the
  five valid `FILE_ATTRIBUTE_*` bits.  Verified against official on
  `fixtures/imp` and a TEMP `imp112/imp.exe` archive with R/H/S attrs
  (`AHR--`, `A-R--`, `A----`, `AHR-S`; extracted attributes identical).
- **0.49.16 YZ1 listing**: already fixed by `YzFile_DecodeHeader`; rechecked
  against official on `yzenc-mixed.yz1`/`yzenc.yz1` (names/sizes match;
  all-empty and encrypted safe listings unchanged).
- **0.49.15 relative archive paths** (`SplitCmdLine.cpp`): archive and
  output-directory tokens are resolved to absolute paths with
  `GetFullPathNameA` before MeltArchive's chdir, so relative archive names
  work with relative destinations.
- **0.49.15 nonexistent output directory** (`XacRett.cpp`): `MakeDirPath`
  recursively creates the destination chain (no IMAGEHLP import, keeping
  the 95/NT4 floor) before `SetCurrentDirectory`; failure now restores the
  original CWD and returns `ERROR_CANNOT_WRITE` instead of extracting into
  the CWD.  Verified `new\deep\out` relative and nested extraction.
- **0.49.15 overwrite confirmation dialog** (`XacRett.rc`, `resource.h`,
  `XacRett.cpp`): replaced the Yes/No MessageBox with official-style
  `IDD_OVERWRITE` (dialog 106; controls 1006 current short path, 1007
  target name; buttons `IDC_OVERWRITE_YES=3`, `NO=4`, `YESALL=5`,
  `NOALL=6`, `IDCANCEL=2`), Japanese and English language blocks.  Button
  semantics verified interactively: 3 overwrites, 4 skips, 5 overwrites
  all, 6 skips all, 2 cancels with `ERROR_USER_CANCEL` (0x8020).  ZIP's
  loud-fopen branch now skips existing destinations declined by the
  callback instead of returning 0x8013, matching official for No/NoAll
  and making -o2 work.
- **0.49.14 DCLImplode ZIP extraction / PPMd ZIP** and **0.49.13
  DCLImplode ZIP**: re-verified `m10_dcl.zip` (3 members, incl. empty path
  via `pkdcl_explode_ex`), `ppmd_o4_m1.zip`/PPMd freeze/cutoff fixtures,
  `runzipmatrix.py` all pass.
- **0.49.13 SQX garbage folder**: `CSqxTool::Extract` prepended `ddir`
  after MeltArchive had already chdir'ed there, doubling relative
  destinations (`out\out\...`).  `ArcStruct.szOutPath` is now empty;
  relative destination extraction produces one correct tree with no
  `out/out`.
- **0.49.13 `unrarsrc-3.5.3.tar.gz`**: extracted through the tar.gz
  provider on VC6, VC4 and Win64; all 125 members match Python's tarfile
  oracle byte-for-byte.
- **0.49.12 passworded ZIP / BZip2 / Deflate64**: ZIP `read_init` used
  `hdr->exl` (extra-field length!) to choose the check byte.  Fixed to
  `hdr->flg & 8` and accept both the 1-byte form (7-Zip/upstream 0.51)
  and the official 2-byte little-endian form.  Verified extra-field and
  data-descriptor ZipCrypto fixtures plus authentic 7-Zip `-tzip
  -mem=ZipCrypto`; wrong passwords reject with no output.  BZip2/Deflate64
  fixtures already pass.

Verification: full clean VC6 build (312 inputs, 0 FAIL) and link; full
clean VC4 compile + resource (all touched units clean) and manual wrapped
response-file link (NMAKE inline rsp hits VC4 LNK1170 in this
environment) -> VC4 DLL; clean Win64 AMD64 build -> Win64 DLL (11/11
exports, version 0.49.17).  Sizes: VC6 1,728,512; VC4 1,952,256; Win64
2,314,240.  `runzipmatrix.py` matches baseline; `runnewmatrix.py` shows
only the documented six stale zstd-sandwich expectations.

## LBR SQ-squeezed members: RLE90 post-filter (2026-12-29)

`.?Q?`-style LBR members (e.g. `ARCADD.CQM`) were shorter than the matching
`.COM` originals in `ARC-UTL.ZIP` because `UnSqueezeMember` wrote the raw
Huffman-decoded symbols and explicitly skipped the NCR RLE layer.  SQ
applies the same RLE90 post-filter as Crunch (`0x90 0x00` = literal
`0x90`, `0x90 n` = repeat the previous byte `n-1` times; a dangling
`0x90` at EOF is dropped), confirmed against `mlbr`'s `huff.c`/`outRle`
and by expanding the old raw outputs.  `UnSqueezeMember` now drives
output through the existing `CrPutc`/`CrOut` RLE state (tap disabled),
with bounds checks on tree-node indices and symbols.  Verified:
`ARC-UTL.LBR`'s 7 members match the corresponding `.COM` members extracted
from `ARC-UTL.ZIP` byte-for-byte (sizes 3072/2048/1664/1920/2048/1664/2304,
including the 0x90 literal cases), and `fixtures/lbr/crlzh20.lbr` stays
30/30.  Both sample archives are tracked under `fixtures/lbr/` with a
README.  VC6 full rebuild 0 FAIL.

### SQ embedded original filename (2026-12-29 follow-up)

SQ members carry the original CP/M filename after the checksum
(NUL-terminated); `LbrSqEmbeddedName` parses it (high bit masked, printable
check, fallback to the LBR directory name), and both `COpenLbr::FindSub`
and `CLbrTool::Extract` use it for listing/extraction/wildcard matching.
`ARC-UTL.LBR` therefore lists and extracts `ARCADD.CPM` etc. instead of
the `.CQM` directory names; the RLE90-decoded bytes still match the ZIP
`.COM` members.  Stored/CrLZH/Crunch naming is unchanged (the CrLZH
header can append comment/date text to the field).  VC6/VC4/Win64
rebuilt and verified.

## Split ZIP and 7-Zip split archives (2026-12-29)

`ZipVolume` (`src-0.49.17/ZipVolume.{h,cpp}`, added to `XacRett.dsp`,
`Makefile.vc4` and `Makefile.win64`) is a sequential reader that presents
volume files as one logical archive stream (`Open`, `OpenPlain`,
`OpenRawParts`, `Read`, `Seek`, `GetChar`, `ReadEndRecord`, `Translate`).
It handles both split layouts:

- **PKZIP multi-volume** (`.z01`, `.z02`, ..., `.zip`): the last `.zip`
  is opened, its EOCD's `number of this disk` gives the number of lower
  volumes, and `.z01`... are opened in order before it.  EOCD and central
  directory offsets are disk-relative, so `Translate(disk, offset)` adds
  the volume start; central header `disk_s`/local-offset pairs and data
  descriptor resolution go through it.  `CZipTool::IsType` also accepts
  `.zNN`, and `ZipVolume::Open` resolves `.z01`/`.z02`/... to the sibling
  final `.zip`, so any volume can be opened.  Fixture:
  `fixtures/zip/split.z01` + `split.zip` (Bandizip) lists/extracts
  `LICENCE.txt` (18340 bytes, CRC `BF47A28B`) from either name.
- **7-Zip split container** (`.001`, `.002`, ...): raw consecutive chunks
  of a normal single archive.  `ZipVolume::Open` sees the `.001` extension
  and concatenates `.001`, `.002`, ... until a part is missing; the inner
  ZIP has normal disk=0/global offsets, so `Translate(0, offset)` is the
  identity.  `XacRett.cpp:EffectiveArchiveExt` routes `.zip.001` as `zip`
  and `.7z.001` as `7z`; `ZipVolume::OpenPlain` is the same reader for the
  7z provider (`SevenZDecode` now reads through `m_vol` instead of a
  single `FILE*`).  Fixture: `fixtures/zip/LICENCE.zip.001`/`.002` and
  `fixtures/7z/LICENCE.7z.001`/`.002`, both 18340-byte `LICENCE.txt`.

`CZipTool::Check` requires a raw `.001` split to contain an EOCD (tail or
front buffer), so a missing `.002`/truncated part is refused at routing
instead of being listed/extracted partially.  PKZIP split with a missing
`.z01` already fails at `ZipVolume::Open` (disk count > lower files).
Malformed/truncated fixtures fail loudly with no output and no hang; a
synthetic 3-volume PKZIP split with central-directory entries on different
disks, a CD spanning a volume boundary, and a data-descriptor split archive
all verify byte-exact, as does a 3-part split of `aida64.7z` (74 members).

`COpenArchive::CloseArchive` is now `virtual`; `COpenZip` overrides it to
close its volume handles (it still returns the base class's false-on-success
value so `XacRettCloseArchive` sees the old convention).  `OpenZip.h` now
packs `ZipCDHeader`/`ZipEndCDHeader` with `#pragma pack(1)`: the old
default packing made `sizeof(ZipCDHeader)` 48 with the local-offset field
read two bytes late, which was harmless for attributes but broke
data-descriptor matching; packed they are the exact 46/22 on-disk bytes
and `get_cdhead` advances by `sizeof + fnl + exl + fcl` (no `-2`).
`platform.ja` (rearranged central directory) still lists 1481 members and
extracts byte-exact; `runzipmatrix.py` is unchanged and `runnewmatrix.py`
shows only the documented six stale zstd-sandwich failures.

## ZOO sync with reference `../zoo` (2027-01-02)

Pulled the decoder-relevant updates from the reference `../zoo` branch
(`e4ae98e` Improve packing and unpacking speed and `022a70d` Improve LZH
compression ratio; the encoder-only `encode.c`/`lzc.c`/`huf.c` ratio
changes are not applicable to extraction).  Our provider had been a bare
Zoo 2.10 port with duplicated unsafe header parsers, 8.3-only names, no
CRC checking and no handling of deleted entries; it now matches the
current reference behavior for extraction/listing.

New shared unit `src-0.49.17/ZooFormat.{h,cpp}` (added to `XacRett.dsp`,
`Makefile.vc4`, `Makefile.win64`) owns:

- `ZooFmtReadHeader`: bounds-checked canonical header, old 34-byte and
  new 42-byte forms, header tag, `zoo_start + zoo_minus == 0`, start
  range and file size.
- `ZooFmtReadEntry`: exact fixed 51-byte type-1 / 56-byte + variable
  type-2 parsing (previously it fread a fixed `MAXDIRSIZE` from every
  entry and used uninitialised bytes near EOF).  Reads `namlen`, `dirlen`,
  `lfname`, `dirname`, and the optional 8-byte tail (system id, 3-byte
  attributes, vflag, version) with bounds checks.  Note the reference
  stores `var_dir_len` = 2 + names + 8 (not just names), `dirlen`/`namlen`
  may include a trailing NUL, and `fname[13]` is not guaranteed to be
  NUL-padded (the old `root.txt\0txt` fixture proves this); all names are
  copied and terminated safely.
- `ZooFmtEntryName` / `ZooFmtBuildName`: choose `lfname` for NIX/MS/
  PORTABLE system ids when `namlen != 0`, else `fname`; combine directory
  with the name into a backslash path; append `;version` when
  `header.vdata & VFL_ON` and `entry.vflag & VFL_ON` (listing behavior;
  reference `zoo x` extracts the base name without the suffix, which our
  provider also does).
- `ZooFmtCrcUpdate`: ZOO CRC-16 (reflected polynomial 0xA001, initial 0)
  with the reference slicing-by-4 tables.  ZOO stores the CRC as a
  16-bit field at `CRC_I`; the old code used the signed `to_short`, which
  sign-extended values >= 0x8000 in listings (sample `readme` showed
  `FFFFBA3F` instead of `0000BA3F`).

`CZooTool` now uses `ZooFormat` and a bounded method-1 LZW decoder
(`ZooDecodeLzw`): 9..13-bit little-endian codes, `CLEAR` 256 / `EOF` 257,
dictionary reset/width growth, KwKwK case, compressed size limit, output
size cap and streaming CRC.  Methods 0 and 2 go through
`CLzhDecoder2::Decode` with a new optional output hook
(`LzhWriteProc`/`void*`, default NULL; existing LZH/ARJ callers unchanged)
that updates `ZooOutCtx` (CRC-16 + produced bytes).  Method 2 now uses the
reference's fast match copy (non-wrapping, non-overlapping `memcpy` plus
period doubling; safe source-ahead fallback) in `LzhDecoder2.cpp`, and
that shared decoder now buffers input in 8 KB chunks (`getbyte()`) instead
of `getc(in)` per bit; the LZH corpus result is unchanged
(143 exact / 53 case-insensitive / 13 known-different / 0 no-output, and
the LZH content A/B vs official differs only in the documented known
cases).

Extraction behavior changes:
- deleted directory entries (`deleted != 0`) are skipped (reference
  default); a live+deleted mixed archive lists/extracts only the live
  members.
- unsupported packing methods and corrupted/short input fail loudly:
  CRC-16 mismatch, output size mismatch or unsupported method deletes the
  partial member and returns false (no silent empty/wrong file).  Stored
  method 0 requires `size_now == org_size`; method 1/2 bounded by
  `size_now` and `org_size`.
- path names go through `kiutil::pathMake` (long names, nested dirs, `-j`
  flattening, 8.3 fallback, traversal sanitising).  `OpenZoo` uses the
  same shared parser and loops over deleted entries; `ZooTool.cpp` and
  `OpenZoo.cpp` no longer maintain separate divergent parsers.

Verified against reference `zoo.exe` (built from `../zoo`, MSVC6):
`sample.zoo` (`readme`, 7972 B, CRC 0000BA3F), generated method 0/1/2
archives (4 members each, CRC checked; byte-identical to reference
extraction), 4.4 MB method-1/2 benchmark outputs identical, long-name/
long-directory archives extracted with all directory components and
names identical both with and without `-j`, versioned `v.zoo` lists
`f.txt;1` and extracts `f.txt`, mixed deleted archive lists/extracts only
live members, and a hand-built old type-0 header + type-1 directory entry
archive lists/extracts correctly.  Corrupted payloads for methods 0/1/2
and sample fail with no output file; empty/short/random archives refuse
without hang or crash.  The new LZH decoder paths were recompiled for
VC6/VC4/Win64 and the 209-archive LZH corpus was re-scored clean.


## ARJ: gup method 7, authentic ARJ32 verification, CRC/header hardening (2027-01-02)

The ARJ provider now decodes **method 7** (GNU ARJ / gup mode 7, 64K dictionary) in
addition to methods 0-4.  It is implemented as `ARJ7` in `LzhDecoder2` (same static
Huffman LZ77 as the 26K `ARJ` mode, `dicsiz=65536`); the shared static decoder also
gained a 512-code alphabet (`NC=512`, covering the format's 3..258 match range) and
general table/reader hardening (table-code sum/bounds checks, guard loops, safe
`read_pt_len`/`read_c_len`, bounded truncated input).  For ARJ calls `Decode` takes a
new optional `strict` flag: when the compressed input is exhausted the reader tolerates
64 zero-padded bytes (valid encoders need a little endian padding/prefetch) and then
stops instead of spinning on huge declared output sizes; LZH/ZOO keep the old default
behaviour and their 209-archive lhasa corpus is unchanged (143 exact / 53
case-insensitive / 13 known-different / 0 no-output).

**Authentic tests.**  `ARJ32.EXE` 3.09 is in the workarea root (never vendored) and is
the oracle for methods 0-4: archives with text, binary, zeros, empty, long filenames
and a nested directory extract byte-identically on VC6/VC4/Win64 (`ARJ32 x` agrees on
the tree).  gup 0.0.7 was built for reference in TEMP (`../gup` is study-only, never
vendored) and used for method-7 archives (including a 46 KB far-distance test whose
match distance exceeds 26K and a 131 KB multi-block file); every member extracts
byte-exact on all three builds.  Note the upstream `gup/test/resultok.arj` fixture is
internally corrupt (`compsize` overruns the next header by 1-6 bytes); gup's own
`l`/`x` stops after two entries, so do not use it as the expected oracle.  Tracked
fixtures are now in `fixtures/arj/`: `LICENCE-m1.arj` and `LICENCE-m4.arj` (ARJ32
3.09), `LICENCE-m7.arj` (gup 0.0.7), and `tree-m4.arj` (ARJ32 long filename + nested
long directory).  The expected payload for the three LICENCE archives is the house
18340-byte LICENCE (CRC `BF47A28B`).

**Provider hardening** (`ArjTool.cpp/.h`, `OpenArchive/OpenArj.cpp`):
- Header validation is shared in behaviour between listing/extraction: header CRC,
  `h_Size` bounds (>=30 and <=max), `first_hdr_size` and NUL-terminated filename
  bounds, main/end marker handling, bounded extended-header chain (size cap/guard,
  seek checked).  Listing `FindSub` is a loop (no recursion stack on skipped entries).
- Extraction verifies both exact output size and CRC-32 for every decoded member (via
  `WriteProc` for methods 0-3/7 and `fwrite_crc` for method 4), deletes a failed member
  and returns failure instead of leaving corrupt/0-byte output.  The file pointer is
  always seeked to `data_start + h_Compsize` after a member (including padding) so a
  decoder that does not consume trailing bytes cannot desync the next header.
- Method 4: `Decode_f` returns success/failure, initialises its 26K ring to spaces,
  clips/refuses an overlong match, tracks input exhaustion with the same 64-byte zero
  tolerance and avoids unbounded output; its text-mode writer no longer reverses the
  bytes/drops the first byte (it now writes forward through stdio as before).
- Directory entries (`file_type=3`) are listed (`D` attribute, `m0`) and created on
  extraction; they are still dropped under `-j`, as with BSA/Zip.  Extraction masks
  attributes to the five Win32 file bits.
- `FindHeader` bound-checks candidate size/CRC against the bytes actually present (fixes
  unsigned underflow on short files); oversized compressed sizes (>2GB-1) are refused.
- Known unsupported: ARJ garble/encryption (`flags & 0x01`, skipped as official did),
  multi-volume chains, and gup-private `NI_MODE_*` `0x10-0x19` modes (gup's standard
  method 7 is supported; the private formats are not).

Verified: ARJ fixtures + fresh ARJ32/gup matrices byte-exact on VC6, VC4 (full compile + wrapped response link) and Win64; 90 mutated/truncated ARJ inputs and crafted
huge-original-size/bad-CRC/empty/short cases fail fast with no output or hang; VC6
full build 310+ units 0 FAIL; LZH corpus unchanged; ZOO sample unchanged.


## ARJ pre-0.15 method 4 (ARJ 0.13a / 0.14a) -- DONE (2027-01-02)

`ARJ013A4.ARJ` (49480 byte `ARJ013A.EXE`) and `ARJ014A4.ARJ` (57142 byte
`ARJ014A.EXE`) used a different method 4 from the modern 16K-dictionary
unary codec.  `IsValidFlags` used to reject `(method==4 && arj_nbr==1)` (the
old unarj safety check), which made both archives list as 0 members and extract
nothing.  The format was recovered from the IDA listing `ARJ013a.lst` in the
workarea root (`../arj_old/`, where the authentic 0.13a/0.14a executables and
`msdos.exe` live; reference only, never vendored).  Dispatch chain:
`sub_15CB3` is the old method-4 decoder, `sub_158D8` the encoder; called for
`method==4` from the extraction/test paths.

The old method 4 is simple LZSS over an **8192-byte ring initialised to spaces**
with MSB-first bits and Elias-gamma-style codes:
- length code: count `k` leading 1 bits until a 0; value = `(2^k - 1) + k raw
  bits` (k=0 -> 0).  `0` means an 8-bit literal follows; otherwise match length
  is `value + 2`.
- pointer code (only after a match): starts at width 9; count `k` leading 1
  bits, then read `9+k` raw bits; pointer = `512*(2^k - 1) + raw`; source is
  `(pos - pointer - 1) & 0x1FFF` (distance = pointer+1, max 8192).
- output bytes are written into the ring and flushed in 8192-byte ring blocks;
  CRC-32 is over the raw output.

Implemented as `CArjTool::Decode_old4()` with a bounded local bit reader
(`ArjOld4GetByte/GetBit/GetBits`; stops on exhausted `h_Compsize`, clamps
gamma `k` to 16, refuses a match longer than remaining original size, and
writes through the existing `WriteProc` CRC/size hook).  `Extract` picks it
when `h_Method==4 && h_ArjVer==1`; `h_ArjVer!=1` keeps the modern `Decode_f`;
`OpenArj` no longer rejects old method 4 in listing.  Old methods 1-3 were
also checked with fresh archives from `ARJ013a.EXE`/`ARJ014a.EXE`; they already
decode correctly through `LzhDecoder2` ARJ mode.

Verified: `ARJ013A4.ARJ` extracts byte-exact to the authentic 49480-byte
`ARJ013a.EXE` (CRC `6AAD67BF`); `ARJ014A4.ARJ` to the 57142-byte
`ARJ014a.EXE` (CRC `693CED0A`); fresh 0.13a/0.14a method-1/2/3/4 archives of
the house `LICENCE` all extract byte-exact to CRC `BF47A28B`; old-method-4 edge
archives (empty, 1 byte stored fallback, 250 B text, 70 KB zeros, 80 KB
pattern) extract byte-exact; payload-flip and truncation negatives delete the
partial file and fail fast.  Both old fixtures are tracked under
`fixtures/arj/` (`ARJ013A4.ARJ`, `ARJ014A4.ARJ`); README/docs updated.
