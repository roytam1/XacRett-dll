# StuffIt fixtures

Authentic archives made with registered retail StuffIt versions by Stephan
Sokolow's [`stuffit-test-files`](https://github.com/ssokolow/stuffit-test-files)
repository, released under CC0 (public-domain dedication).  The password for
every password-protected file is `password`.

| Fixture | Format | What it proves |
|---|---|---|
| `testfile.stuffit45_dlx.mac9.sit` | Classic StuffIt 4.5 (Mac) | `SIT!` + `rLau` container, Mac resource forks |
| `testfile.stuffit651_dlx.mac9.sit` | StuffIt 5 banner (Mac 6.5) | `StuffIt (c)1997-` banner container |
| `testfile.stuffit7_dlx.mac9.sit` | StuffIt 5 banner (Mac 7) | same container, newer methods |
| `testfile.stuffit7.win.sit` | StuffIt 5 banner (Windows 7) | Windows-originated member names |
| `testfile.stuffit7.win.password.sit` | StuffIt 5, encrypted | RC4+MD5 password path (`-ppassword`) |
| `testfile.stuffit7_dlx.mac9.sitx` | StuffItX (Mac 7) | `StuffIt!\xA1` container |
| `sitx-deflate.sitx` | synthetic StuffItX, Deflate | complete container, solid-stream CRC, transactional extraction |
| `sitx-brimstone.sitx` | synthetic StuffItX, Brimstone/PPMd | rearchitected, reference-derived variant-G decoder, allocation/order header, exact output |
| `sitx-x86.sitx` | synthetic StuffItX, x86 preprocessor | E8/E9 inverse filter, including reset after a converted branch |

The expected member contents are the same public-domain test files used by
the upstream RAR test suite; the AppleDouble `.bin` companions in the source
repository hold the original data forks and can be used as byte-level
oracles once extraction works.

## Synthetic method-5 fixtures

`method5-small.sit` (35 B) and `method5-reconstruct.sit` (50,000 B) are
classic `.sit` archives with **method 5 (LZAH)** payloads built by a
Python mirror encoder derived from the reference format description.
They cover literals, a match into the pre-filled history with distance
extra bits, an overlapping run, and the adaptive-tree reconstruction at
frequency `0x8000` (the large fixture).  `.expected` holds the exact
decompressed bytes; both decode byte-exact.  These are the only method-5
fixtures available — the authentic CC0 archives use methods 0, 13 and 15.

## Synthetic StuffItX fixtures

`sitx-deflate.sitx` (99 B), `sitx-brimstone.sitx` (136 B), and
`sitx-x86.sitx` (83 B) are small complete containers generated from the
studied format description. Their `.expected` companions hold the exact
member bytes. All three are accepted and extracted byte-for-byte by the
official `lsar`/`unar` 1.8.1 tools as well as by XacRett.

The authentic `testfile.stuffit7_dlx.mac9.sitx` remains a negative fixture:
both official `unar` and the reference Rust parser reject its catalog with
`unknown catalog tag 63`. It is not evidence of a successful extraction.

The authentic 492803417-byte `freshDragInstall.img.sitx` remains a listing-only
prefix: its validated Deflate stream ends at 181403648 output bytes, then
unsupported recovery/redundancy data begins. Extraction is refused rather
than leaving a partial `frshDrag.img`.
