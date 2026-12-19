# BlakHole (.bh) fixtures

Produced with the original **ARCCOMP.EXE 1.0b** (the ZipTV `ztvBlakHole`
component, from the `BlakHole/decomp-orig/` tree) from the 18340-byte
`LICENCE` text of the house oracle (`fixtures/rar/GPLv2-rar4.rar`,
sha256 `6c4beace...`), a zero-byte `EMPTY.TXT`, and a small
`sub/note.txt`.

| archive | made with | what it proves |
|---|---|---|
| `LICENCE-store.bh` | `ARCCOMP -a -c0` | stored member, header and CRC-32 |
| `LICENCE-deflate.bh` | `ARCCOMP -a -c2` | raw DEFLATE member at the maximal level |
| `LICENCE-deflate1.bh` | `ARCCOMP -a -c1` | raw DEFLATE member at the normal level |
| `LICENCE-encrypted.bh` | `ARCCOMP -a -c2 -ssecret` | traditional PKZIP encryption (password `secret`); the header stays plaintext, the 12-byte verifier and the raw DEFLATE payload are encrypted |
| `multi.bh` | `ARCCOMP -a -c2 -r -p *.*` | three members: `LICENCE`, `EMPTY.TXT` (0 bytes), and `sub/note.txt`; the stored path uses `/` separators and `note.txt` is 31 bytes, sha256 `00a43d3d...` (kept in `expected/note.txt` for the harness) |

The original `ARCEXT.EXE 1.0b` regenerates the same members from all five
archives: `-t` reports `--> OK` for every member (feeding `secret` for the
encrypted archive), and extracting `multi.bh` with `-d` creates
`sub/note.txt` with the same bytes.  Our DLL lists the same names, sizes,
CRCs and modes (`stored`/`deflate`), extracts every member byte-exact on
VC6, VC4 and Win64, and rejects a wrong password without leaving a file.
The test harness flattens paths with `-j`, so the harness compares `note.txt`
by base name.
