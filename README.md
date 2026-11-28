# XacRett.dll — Common Archivers Library (0.49.17 reconstruction)

A from-source reconstruction of **XacRett.dll 0.49.17** (2002–2006), a
Windows Common Archivers Library: one DLL that lists and extracts dozens
of archive and compression formats through a single uniform API.
Rebuilt from the incomplete `src-0.49.11` tree plus the IDA disassembly
(`XacRett.lst`) and Hex-Rays output (`XacRett.c`) of the official
binary, with binary-only dependencies eliminated from the link.

## Common Archivers Library: the concept

Instead of shipping one tool per format, a Common Archivers Library puts
every supported format behind the same handful of entry points
([spec](https://www.madobe.net/archiver/lib/main-e.html)). A host
program (filer, viewer, installer) links one DLL and gets uniform
answers to three questions, no matter the format:

1. **What is this file?** — `XacRettGetArchiveType` / `XacRettCheckArchive`
   identify the format by extension first, then by content sniffing.
2. **What is inside?** — `XacRettOpenArchive` + `XacRettFindFirst` /
   `XacRettFindNext` enumerate members into a fixed `INDIVIDUALINFO`
   record (name, sizes, CRC, date/time, attributes, compression method).
3. **Get the bytes out** — `XacRett` runs a command line naming the
   archive, the output directory, and switches (`-n1` hides progress,
   `-o1` overwrites silently), or the host drives extraction itself
   from the listing.

This is the same API family as the UNLHA32/UNZIP32/UNRAR32 archiver
DLLs, so existing hosts work unchanged. Format quirks (solid archives,
multi-volume sets, SFX stubs, OEM filenames, password prompts,
overwrite confirmations) are handled inside the library.

## Common Archivers Library APIs (11 exports)

Command-style extraction:

- `int XacRett(HWND hWnd, LPCSTR szCmdLine, LPSTR szOutput, DWORD dwSize)`
  — runs a command line (`x/e/l/v/t` style verbs with `-n`, `-o`, `-j`
  switches; `-o1` overwrites without prompting, `-o2` skips existing,
  `-n1` hides the progress dialog). Returns `0` on success or an
  `ERROR_*` code (`0x8000` range, see `XacRett.h`).

Identification:

- `int XacRettGetArchiveType(LPCSTR path)` — returns an `ARCHIVETYPE_*`
  number (`XacRett.h`, currently `0`-`90`), or `0` (`UNKNOWN`).
- `BOOL XacRettCheckArchive(LPCSTR path, int mode)` — nonzero if the
  file is a supported archive.
- `BOOL XacRettQueryFunctionList(int func)` — reports which `ISARC_*`
  service numbers are implemented.

Handle-style listing:

- `HARC XacRettOpenArchive(HWND, LPCSTR path, DWORD mode)` — opens an
  archive, `NULL` on failure.
- `int XacRettFindFirst(HARC, LPCSTR wildcards, INDIVIDUALINFO*)` and
  `int XacRettFindNext(HARC, INDIVIDUALINFO*)` — `0` per member,
  nonzero at end. The info struct is zeroed by the callee each call;
  `szMode[8]` carries a readable compression-method name (`lh5`,
  `deflate`, `stored`, `m3`, `crunch`, `MSZIP`, `ultra`, `zstd`, `lz`, `crlzh`, …).
- `int XacRettCloseArchive(HARC)`.

Housekeeping:

- `WORD XacRettGetVersion()` / `XacRettGetSubVersion()` — `49` / `17`.
- `BOOL XacRettGetRunning()` — nonzero while an operation runs.

## Supported formats (90 types)

Multi-file archives: ACE (store/LZ77/blocked+filters), ARC (m1-m9),
ARJ, AR, RAR, CAB (MSZIP/Quantum/LZX), LZH/LZS/PMA (all methods),
ZIP (0/8/9/10/12/14/18/93/95/98/99/129, incl. WinZip AES and Mozilla
JAR method 0x81 = Brotli), 7z, ZOO, GCA, SQX, YZ1, AIN (M1-M4),
LBR (stored/squeezed/crunched/CrLZH), UHA (0.2-0.6), ALZ, EGG,
DGC/DGD, BSA/BSN, QIP, Quantum, IS3 (InstallShield 3 .Z),
StuffIt/SIT5/StuffItX (stored, Brimstone, Deflate, RC4, x86 filter),
TAR + Tbz/Tgz/TaZ/Taz/Tlzma/Txz/Tzst/Tlz/Tbr,
CPIO (+gz/Z/bz2/lzma/xz/zst/brotli), ISO, DMG, JAK, IS (InstallShield),
IMP, ISH, REZ, ZAC, ASD, QPAK, CPT, DZ, BGA, ARG, BEL, JAM, YNC,
ASK, LZX, and more - see `ARCHIVETYPE_*` in `src-0.49.17/XacRett.h`.

Single-stream codecs: GZ (deflate), BZ2, LZMA, XZ, ZSTD, Brotli (`.br`),
lzip (+ `.tar.*` companions), Z/LZW (compress), JCALG1, aPLib,
SZDD (MSCompress), PACKZ, Freeze, Jam, BLZ, SPL (splitter), plus text
encodings (BinHex, Base64, uuencode, yEnc, Boo, AtoB) and plain
containers (MacBinary, shar, Fish, Hqx, Mime).

Notable behaviors: official 0.49.17 cannot extract ARC methods 4–9
(analyzed in `AGENTS.md`; this tree deliberately fixes it);
encrypted ACE/RAR members are refused; multi-volume sets gate on
volume 0; unknown methods yield an empty file rather than an error.

## Command line

`XacRett()` accepts `-n1` (no dialog), `-o1` (keep existing files),
`-j` (flatten paths) and `-p<password>` (non-interactive password).
`-p` suppresses the password dialog for the whole chain, which is what
makes batch extraction of encrypted 7z / ZIP / RAR / ARC / ACE / SQX
archives possible at all; without it the modal dialog is used.

## Building

Visual C++ 6.0 only, via `src-0.49.17\XacRett.dsp` (compile every
`SOURCE=` file with `/MT /W3 /GX /O2` plus `NO_GZCOMPRESS`, then link
per `XacRett.def`). Adding a format means adding its `SOURCE=` blocks
to the `.dsp`. Result: `XacRett.dll`, i386, `FileVersion 0.49.17`,
11/11 exports, linked against system libraries plus in-tree `UnRAR`/
`ZData`/`fdi`/`jcalg1` sources only.

## Verification status

- 11/11 exports identical to the official binary; `FileVersion 0.49.17`.
- 18/18 synthesized ARC fixtures extract byte-exact (methods 1–9).
- LZH/ARC/CAB/SQX/ZIP listings and extractions verified against
  reference corpora (lhasa, hyc/arc, vendor SDK samples).
- 659/659 MSVC LIB members, 30/30 `crlzh20.lbr` members (26 CrLZH +
  4 stored), 21/21 v1-CrLZH (`crlzh11.lbr`), 3/3 v2-crunch regression,
  9/9 AIN corpus members, 9/9 authentic WinACE archives — all byte-exact.
- 8/8 ZIP method-93 members, 7/7 standalone `.zst` (+ multi-frame +
  no-content-size), 3/3 `.tar.zst` (incl. `.tzst` alias), 27/27
  cross-method ZIP regression (0/8/10/12/14/18/98) — all CRC-exact.
- 25/25 `.7z` fixtures byte-exact (LZMA/LZMA2/Copy/BZip2/
  Deflate/Delta/PPMd/BCJ/BCJ2/ZSTD/7zAES, plain and encoded
  headers, non-solid, multi-folder, plus an authentic 7-Zip
  19.00+zstd archive); encrypted fixtures verified through the
  non-interactive `-p` path.
- 20/20 `.jc1` (JCALG1) fixtures byte-exact across window levels
  4K-1M, including a file produced by the reference JCALG1 r5.32
  library; our output is identical to the official binary and to
  the reference `jcalg1_test.exe`.
- YZ1 listing fixed (it silently listed zero members while the
  official binary listed them); `alice.yz1` now matches the
  official listing and extracts byte-identical.
- lzip (`.lz`) and `.tar.lz` (incl. the `.tlz` alias lzip itself
  uses) are supported: multimember files, trailing data ignored the
  way lzip ignores it, and all three integrity factors (CRC32,
  data size, member size) are enforced per member.  Verified against
  an authentic lzip file plus generated fixtures (empty, 31 B,
  3000 B, 346 KB, 2-member, and text) - every payload byte-exact
  against liblzma, `.tar.lz` listing identical to the equivalent
  plain tar, and 9 corruption negatives all refused with no output.
  Note the dictionary size comes from the member header (lzip stores
  no properties byte: the stream is always the default LZMA-302eos).
- MSVC 4.x compatibility: all 220 `XacRett.dsp` compile units AND
  all 49 vendored UnRAR units pass under CL 10.10 via a small
  `vc4compat/` layer, and `nmake -f Makefile.vc4 link` builds a
  working DLL (VC6 untouched). See `AGENTS.md`.
- YZ1 password support: `.yz1` archives made by `yzenc.exe -p<PASSWORD>`
  extract correctly via `-p<password>`. The official 0.49.17 binary
  cannot open them at all (it crashes); a pre-existing off-by-one
  that crashed the host after every successful YZ1 extraction is
  fixed here too.
- Brotli: ZIP method 0x81 (Mozilla JAR `platform.ja`, 1481/1481
  byte-exact) and standalone `.br` / `.tar.br` / `.cpio.br`
  (`fixtures/brotli/`, types 85/86/87). The 122784-byte RFC 7932
  dictionary is stored as a 58168-byte raw-deflate blob, inflated once;
  generators and pristine UHARC tables are tracked for reproducibility.
- UHARC static tables are likewise compressed (269519 -> 70004 bytes,
  DLL -200 KB), with the 357-archive corpus still 357/357 byte-exact.
- CAB: the Windows Update `omni.ja`-style rearranged ZIP container and
  `Windows11.0-KB5127690-x64-NDP481.cab` verified; the latter's 2733
  members match 7-Zip 25.01 byte for byte.
- See `AGENTS.md` for build/encoding constraints, per-format findings,
  reference handling (clean-room ports, reference-use-only sources),
  and the tracked table-compression generators (`uharc/mktables.py`,
  `brotli/common/mkdictionary.py`);
  the pre-commit checklist.

## References and provenance

The sample archives that the verification is done against are tracked
under `fixtures/`, one directory per format; `fixtures/README.md` says
where each one came from and what it proves.

- `XacRett.lst` (disassembly), `XacRett.c` (decompiler output),
  official `XacRett.dll` 0.49.17 — comparison targets, not sources.
- Vendored decode sources live in-tree (`unrar-7.2.7`, `yz32lib`,
  `ZData-recon`, `lhasa`, `unsqx`, `fdi`, `jcalg1lib`, `ZData`,
  `pkdcl`, `lzma`, `wzaes`, `ppmd8`, `xceedbwt`, `zstd`, `brotli`);
  clean-room ports (`LbrTool`, `AinCodec`/`AinTool`, `AceBlock`,
  `jcalg1lib`,
  `complib` glue) were written from reference documents and validated
  against third-party corpora, never copied.
