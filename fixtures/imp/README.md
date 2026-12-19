# IMP (.imp) fixtures

Produced by the `imp112/imp.exe` reconstruction in the workarea root from
the 18340-byte house `LICENCE` text (`fixtures/rar/GPLv2-rar4.rar` member,
sha256 `6c4beace9ad98f65...`).  The plain and multi-volume archives also
list and extract cleanly with the original IMP 1.12 binary
(`imp112/orig/imp.exe`); the encrypted archive is verified with the
reconstruction's own `t -y -ksecret` (the original binary removed cipher
support after IMP 1.0 and reports Error #55).

| archive | made with | what it proves |
|---|---|---|
| `LICENCE-lz.imp` | `imp a -y` | method 1 (LZ77 + Huffman), one solid block, compressed directory block |
| `LICENCE-store.imp` | `imp a -y -0` | method 0 (stored) |
| `LICENCE-bwt.imp` | `imp a -y -2` | method 2 (BWT/MTF/Huffman) |
| `LICENCE-encrypted.imp` | `imp a -y -ksecret` | traditional IMP Blowfish encryption; the password is `secret` |
| `multi.imp` + `multi.i01` + `multi.i02` | `imp a -y -v4000` | three-volume archive: the last volume (`multi.imp`) carries the header, directory and tail; earlier volumes are `.i01`/`.i02` data chunks.  Open `multi.imp`. |

Every member extracts to the 18340-byte `LICENCE` (sha256
`6c4beace9ad98f65...`) on VC6, VC4 and Win64.  The listing reports
method, size and CRC (`BF47A28B`) and works for encryption only when
`-psecret` is supplied (without a password the encrypted archive lists
0 members, matching the house GCA/YZ1 convention).  A wrong or missing
password, a truncated archive, a flipped payload byte, a missing volume
and an earlier volume opened instead of the last all fail loudly with no
output file.

The provider also handles methods 3 (multimedia), solid units spanning
several files, E8 short/long executable filters, comments, error-recovery
tails, SFX prefixes before `IMP\n`, directory entries spanning IMPDE
blocks, and the alternate Blowfish block modes/data-only layout; those
cases were verified against temporary fixtures generated the same way.
