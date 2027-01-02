# fixtures

The sample archives that the providers are verified against.  They used
to live untracked in the workarea root, which meant that the evidence
for the work was not in the repository; everything here is tracked, so
a fresh checkout can reproduce the measurements.

Every file is a *sample*, not a test harness: the harnesses (the
`dlltest` driver, the matrix scripts) live in TEMP and are described
in `AGENTS.md`.  What is here is the input side of those checks.

## The groups

| directory | what it holds | where it came from | what it proves |
|---|---|---|---|
| `mscompress/` | the `COMPRESS.EXE` samples: `SZDD` (`*.TX_`), `KWAJ` methods 1-4, the authentic SZDD-B sample `APPS.IN_` and the two-block `kwaj4-twoblock.da_`, with the `.expected` files holding the original bytes | made with the format description, by the period tools, and with the `COMPRESS.EXE` of the `mscompress-expand/` project | the SZDD (A and B), QBasic and KWAJ (1-4) decoders give the original bytes back; the two-block KWAJ 4 fixture pins the shared DEFLATE window and the `clen-2` block length |
| `cab/` | one cabinet per compression method and per window size: `LICENCE-mzsip.cab` (MSZIP), `LICENCE-x15.cab` .. `LICENCE-x20.cab` and `LICENCE-lzx.cab` (LZX, window bits 15 to 21), `LICENCE-q15.cab` .. `LICENCE-q20.cab` and `LICENCE-quantum.cab` (Quantum, window bits 15 to 21) | made with `makecab` | the Cabinet decoders (none, MSZIP, LZX, Quantum) all give the same 18340 bytes as the `LICENCE` member of `fixtures/rar/GPLv2-rar4.rar` |
| `rar/` | the RAR 1.40.2/1.5/2.0/2.9/4.x/5.x samples, five passworded `-psecret` variants and the 72 member `aida64.rar` | `rar15.rar` ... `rar29.rar` from the era, `GPLv2-rar4/5.rar` and `aida64.rar` made for this tree; `RAR13.RAR` made with RAR 1.40.2; `GPLv2-rar5-pw.rar`, `GPLv2-rar5-pw-ef.rar` (encrypted names), `RAR15-PW.RAR`, `RAR20-PW.RAR`, `rar29-pw.rar` made with `rar a -psecret` | the RAR provider (including the `RE~^` RAR 1.4 mark with no `Rar!` header) and RAR5 listing, including AES-CBC decryption of RAR3/RAR5 data, encrypted RAR5 file names (only listable with the password) and loud failure on a wrong password |
| `7z/` | `aida64.7z`, `7z-zstd.7z` (the authentic 7-Zip 19.00 + zstd archive), and `LICENCE.7z.001`/`.002` | the 7-Zip command line tool (`.001`/`.002` are a split 7z archive) | the 7z provider, including the zstd coder and 7-Zip split volumes (18340-byte `LICENCE.txt`) |
| `zip/` | `PKZ080.ZIP` and `pkz090.zip` (the old PKZIP samples with the shrink and the reduce methods), `aida64.zip`, plus split fixtures `split.z01`/`split.zip` (Bandizip PKZIP multi-volume) and `LICENCE.zip.001`/`.002` (7-Zip split container) | the PKZIP distribution; Bandizip and 7-Zip for the split pairs | the legacy ZIP methods, long name handling, and split ZIP volumes (both layouts list/extract 18340-byte `LICENCE.txt`) |
| `lzh/` | the whole fragglet/lhasa test corpus: `archives/` and the expected `output/`, plus `unlha32-lx1.lzh` (UNLHA32 `-lx1-` sample, workarea root) | the upstream lhasa checkout | the LZH decoder, member for member, against the oracle's own expected names and sizes; the `-lx1-` sample decodes byte-exact to the 18340-byte `LICENCE` |
| `asd/` | `LICENCE-015.asd` (0.1.5), `LICENCE-020.asd` (0.2.0) and `multi.asd` | the ASD 0.2.0 archiver | the ASD provider, both versions |
| `jam/` | `LICENCE-may96.jam`, `LICENCE-aug96.jam` and `M_PLAIN` | the `jam` package in the workarea root, built with its own `JAM.COM` | the JAM provider: the May/96 and the Aug/96 variants |
| `shar/` | `LICENCE-text.shar` and `LICENCE-uu.shar` | made with GNU shar | the shar provider, including the uudecode payload |
| `uu/`, `bel/`, `boo/`, `jak/`, `b2a/` | `LICENCE.uue`, `LICENCE.xxe`, `LICENCE.bel`, `LICENCE.BOO`, `LICENCE1.jak`, `LICENCE2.jak`, `LICENCE.B2A` | the period encoders (uuencode, `BTOA.EXE`, `MSBMKB.COM`, Jack32) | those providers, and that their output is the same `LICENCE` file |
| `ain/` | `LICENCE.ARG` | the AIN archiver | the AIN provider |
| `lbr/` | `crlzh20.lbr`, `ARC-UTL.LBR`, `ARC-UTL.ZIP` | the 80un CP/M tools; workarea root | the CP/M LBR provider, the CrLZH and SQ-squeezed variants |
| `jcalg1/` | `jcalg1_test.jc1` | the jcalg1 reference compressor | the JCALG1 provider |
| `uharc/` | `uha02.UHA` (0.2, method 25), `03_mz.uha` (0.3, method 53), `img.uha` (0.3, method 78), `snd.uha` (0.3, method 79), `trig_image.uha` (0.3, method 59), `uha04.UHA` (0.4, method 62), `D3X.UHA` (0.6, method 34, core 4), `06-lic.uha` (0.6) | made with the period archivers (`UHARC02.EXE`, `uharc_u.exe`, `UHARC04.EXE`, `UHARC06.EXE`) | the UHARC provider across all container versions and all ported cores: core 2/3 (0.2), core 4 (0.6) and core 5 (0.3/0.4/0.6) extract byte-exact |
| `dgd/` | the six spanning files: the plain pair, the pair with the recovery data and the encrypted pair (all of `16Edit_axp32.exe`, 86016 bytes) | made with the original GUI | the DGD provider: every part set gives the same byte-exact file, the encrypted one with `-ppassword`, and the `.dgdr` repairs a damaged part |
| `dgc/` | the twelve DGCA archives: the plain, the stored, the "one block per file", the "beta" and the "v100e" variants, the 5981 member `names.dgc`, the encrypted one, the `.dgcr` with the recovery data, and `dgca110-column.dgc` (one 131072 byte 16 bit matrix, stored as the "column" method with stride 12) | made with `dgcac.exe` 1.10 (`dgcac a dgca110-column.dgc mat16.bin`) | the DGC provider: every file comes out byte for byte identical to what the recon's `dgcunp.c` writes, the encrypted one decrypts with `-ppassword`, the `.dgcr` repairs a damaged archive, and `dgca110-column.dgc` pins the column method's short last row (`total % stride` = 8, which a `total/stride` de-interleave silently truncates) |
| `gca/` | the plain, the password and the key file archives of the `ctest` corpus plus the `key.bin` they need, and the legacy set shared with the `gca` project: `gcatxt.gca` (GCA0), `gcasdk_v09d.gca` (GCA1 solid), `gcacv09e_{plain,solid,none,encrypted,encrypted_solid,encrypted_key}.gca` and `gcacv09e_key.bin` | `gcac.exe` 0.9k for the modern ones, `gcac_v09e.exe` 0.9e for the legacy ones | the GCA provider: the `GCA3` container and the encrypted archives (`-p secret123`, `-p#key.bin`), the legacy `GCA0`/`GCA1` containers including the encrypted version 6 (`-p fixture`, `-p#gcacv09e_key.bin`), and that a directory member is extracted as a directory |
| `yz1/` | `yzenc.yz1`, `yzencpw.yz1`, `lib.yz1`, and `yzenc-empty.yz1` / `yzenc-mixed.yz1` (an archive whose members are all empty, and one with a 5 byte member plus two empty ones in a subdirectory) | the `yzenc.exe` 1.05a in the workarea root | the YZ1 provider, plain and with a password, and that zero-length members are extracted (the all-empty case has `all_size == head_size` and used to be refused) |
| `lzip/` | `nicfix.tar.lz` and `lzsfx33.lzs` | an upstream lzip file and the lhasa corpus | the lzip provider |
| `compact/` | `LICENCE.txt.C` (Unix `compact` format, `ff 1f` magic) | added for the CompactC provider | the CompactC provider lists it (`LICENCE.txt`, `orig=0` -- the format stores no size) and extracts the 18340-byte `LICENCE` |
| `packz/` | `LICENCE.txt.Z` (PACKZ format, `1f 1e` magic) | added for the Packz provider | the Packz provider lists it (`LICENCE.txt`, `orig=0`) and extracts the 18340-byte `LICENCE` |
| `lzx/` | `license.lzx` (single `LICENCE.txt` member: original 18340, packed 7000, CRC `BF47A28B`, mode 2, dated 21-Dec-2026 23:38:11) | made with LZXa 1.21 (`../LZXa`) from the 18340-byte house `LICENCE` | the standalone Amiga LZX provider: listing fields/date/CRC/attribute, the pack-mode 2 decoder, data CRC and timestamp extraction |
| `zac/` | `WNX4110.ZAC` (Zaurus ArChiver archive: 7 stored members, including the SH-3 Zaurus executable `WNX4.BIN`, `WNX4.APL` and five Japanese `.JPN` resource/data files) | found in the wild; produced with Zaurus ArChiver on a Sharp Zaurus PDA | the ZAC provider lists all seven v2 stored members with their checksums and extracts every payload byte-exact on VC6/VC4/Win64; `tools/zacpack.c` regenerates this archive byte-for-byte |
| `tar/` | `sparse-oldgnu.tar` (old-GNU `S` + continuation + trailing zero pair), `sparse-1.0.tar` (GNU 1.0: PAX `x` header + inline map + trailing zero), `sparse-xpath.tar` (`path=` rename), `sparse-bad.tar` (absurd map count) | hand-built to the GNU writer's layout (verified byte-identical vs GNU tar 1.32) | the tar provider: sparse members list with the apparent size and `sparse` mode, extract sparsely byte-identical to GNU, and corrupt maps are refused loudly |
| `bsa/` | `sample.bsn` (BSN, method 7), `sp.bsn` (BSN, method 9 PPM), `multi.bsn` (three PPM members), `sample0.bsa` (BSA, method 7), `samplep.bsa` (BSA, a PPM stream stored under flag 7 - the fallback case), `m2.bsa` (method 2), `m3.bsa` (method 3, a 491520 byte matrix), `mb.bsa` (stored plus compressed), and `PTSDOS.BSN` (the real-world PTS-DOS archive, 131 members, mixed methods and directory entries) | the BSA 2.3 tool (1997) for the real ones, and the recon tree in `bsabsn/` for the probes | the BSA/BSN provider: every member extracts byte-identical to `bsn_unpack` (the recon decoder) on all of them |

| `arj/` | `LICENCE-m1.arj`, `LICENCE-m4.arj`, `LICENCE-m7.arj`, `tree-m4.arj` (long filename plus `sub long dir/Nested File.txt`), and `ARJ013A4.ARJ`/`ARJ014A4.ARJ` (old method 4 archives) | the three LICENCE ones: m1/m4 made with `ARJ32.EXE` 3.09 from the workarea root, m7 made with gup 0.0.7; tree-m4 also `ARJ32.EXE` 3.09; the two old ones made with the authentic ARJ 0.13a/0.14a alphas in `../arj_old` | the ARJ provider: methods 0-4 and gup/GNU method 7 (64K dictionary) extract the 18340-byte house LICENCE byte-exact; pre-0.15 method 4 (`ARJ013A4.ARJ`/`ARJ014A4.ARJ`) lists and decodes to the exact 49480/57142-byte ARJ 0.13a/0.14a executables; long names and nested directories list/extract correctly, and CRCs are enforced |
| `qip/` | `WINSYS.QIP` (the "QP" container, version 2, two members in the directory `SYSTEM`) and `QEMM386.QIP` (the raw version 1 "QD" archive, 27 members) | the QEMM386 / QPACK installers of the era | the QIP provider: every member extracts byte-identical to the reference unpacker of the `qunpack/` project, the CRC-32 of a version 2 member is verified against the archive, and the mode 1 literal code decodes like the 16 bit `QUNPACK.DLL` does |
| `is3/` | `mixed-sh.Z` / `mixed-sm.Z` / `mixed-sl.Z` / `mixed-sn.Z` (five members with subdirectories: text, binary, empty, nested) and `small.Z` (three members) | made with the original `ICOMP.EXE` 3.00.062 (from `icomp95.zip`, InstallShield File Compressor) | the InstallShield 3 provider: every member extracts byte-identical to the reference unpacker (`idecomp.py` of the `i3comp/` project), across all four compression levels (including stored `-sn`) and with subdirectories |
| `is5/` | `DATA1.CAB` / `DATA2.CAB` from the `ICA16` InstallShield 5 sample (40 members, one split across the two volumes), with an independent SHA-256 manifest | the `ICA16` sample in the workarea root, dated 1998-06-25 | the IScab provider opens a standalone InstallShield 5 `.cab` without a `.hdr`, follows `DATA2.CAB`, and concatenates the two compressed parts of `Netcpw.dll` before decoding |
| `quantum/` | `BIDSAPI.Q` (two members) and `DOC.Q` (twelve members) | the Quantum 0.90 archives of Cinematronics / Dynamix | the Quantum provider: every member extracts byte-identical to the original `UNPAQ.EXE`, and a member that is not wanted is still decoded so that the models of the archive stay in step |
| `bh/` | `LICENCE-store.bh`, `LICENCE-deflate.bh`, `LICENCE-deflate1.bh`, `LICENCE-encrypted.bh` and `multi.bh` (three members incl. `sub/note.txt`) | made with the original `ARCCOMP.EXE` 1.0b in the workarea `BlakHole/` tree from the 18340-byte house `LICENCE` | the BlakHole (.bh) provider: stored/raw DEFLATE, PKZIP encryption (`-psecret`), member listing and byte-exact extraction, and matching `ARCEXT.EXE` 1.0b `-t` |
| `imp/` | `LICENCE-lz.imp` (method 1), `LICENCE-store.imp` (method 0), `LICENCE-bwt.imp` (method 2), `LICENCE-encrypted.imp` (password `secret`), and the three-volume set `multi.imp`/`multi.i01`/`multi.i02` | made with the `imp112/imp.exe` reconstruction in the workarea root from the 18340-byte house `LICENCE`; the original `imp112/orig/imp.exe` also lists/extracts the plain and multi-volume archives | the IMP provider: methods 0/1/2, Blowfish encryption (`-psecret`), multi-volume joining from the last volume, and byte-exact extraction; the encrypted archive lists 0 members without a password and fails loudly on a wrong one |
| `hki/` | `LICENCE-bzip2.hki` (HKI1), `LICENCE-ppmd.hki` (HKI2), `LICENCE-deflate.hki` (HKI3), `LICENCE-stored.hki` (stored), and `LICENCE-encrypted.hki` (Rijndael-256, password `secret`) | made with the `winhki/hki.exe` reconstruction in the workarea root from the 18340-byte house `LICENCE`; the original `winhki/orig/unhki.exe` extracts the four plain archives | the WinHKI provider: bzip2/PPMd var. H/zlib/stored chunk methods, FlexCompress encryption (`-psecret`), fixed-key encrypted filenames, listing without a user password, and byte-exact extraction |
| `ha/` | `LICENCE-cpy.ha`, `LICENCE-asc.ha`, `LICENCE-hsc.ha`, `LICENCE-mixed.ha` | made with the `lgha/lgha.exe` reconstruction from the 18340-byte house `LICENCE` plus a mixed tree (empty file and `SUB/NOTE.TXT`) | HA/LGHA CPY, ASC and HSC methods, directories, empty stored files, method selection, and byte-exact extraction (`lgha.exe x` agrees) |

## The oracle

Most of the samples hold the same file: the `LICENCE` text of the
`GPLv2-rar4.rar` member, 18340 bytes, sha256 `6C4BEACE9AD98F65...`.
That is the point: one file, many formats, so a decoder can be checked
against a known answer without needing a reference implementation of
that format.

## What is NOT here

* The reference tools.  The `jam` package, the `lhasa` checkout, the
  `asd_src` sources, `yzdec.c`, `msdos.exe` and the DOS binaries stay
  untracked in the workarea root: they are upstream sources or
  third party programs, not samples of this tree's formats.
* The generated fixtures.  The ZIP method 10/14/18/93/95/98/99
  matrices, the lzip, xz, zstd, tar and 7z matrices and the ARC
  samples are generated on the fly by the scripts in TEMP, because they
  are large and easy to rebuild.
* The things that are gone.  `LIBCMT.LIB`, `cpmshar.lbr` and
  `jcalg1_test.exe` are referenced by older notes in `AGENTS.md` but
  are not in the tree any more.
* The rest of the GCA corpus.  The `gca/` directory holds the small
  members of the `ctest` corpus, which is what covers the plain, the
  password and the key file cases; the big ones (the same cases with a
  2.5 MB payload) and the wider corpus stay with the project that
  reverse engineered the format, together with its own test driver.
