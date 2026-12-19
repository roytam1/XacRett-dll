# WinHKI (.hki) fixtures

Produced with the `winhki/hki.exe` reconstruction in the workarea root from
the 18340-byte house `LICENCE` text (`fixtures/rar/GPLv2-rar4.rar` member,
sha256 `6c4beace9ad98f65...`).  All four plain archives also extract
byte-identically with the original `UnHKI V1.2a` (`winhki/orig/unhki.exe`);
the reconstruction `hki.exe t -p secret` accepts every archive including
the encrypted one.

| archive | made with | what it proves |
|---|---|---|
| `LICENCE-bzip2.hki` | `hki c -1` | HKI1, method 253, bzip2 chunks |
| `LICENCE-ppmd.hki` | `hki c -2` | HKI2, method 252, PPMd var. H chunks |
| `LICENCE-deflate.hki` | `hki c -3` | HKI3, method 254, zlib/deflate chunks |
| `LICENCE-stored.hki` | `hki c -0` | method 255, stored chunks inside the HKI wrapper |
| `LICENCE-encrypted.hki` | `hki c -3 -p secret -E 1` | FlexCompress encryption with algorithm 1 (Rijndael-256): password `secret`, fixed-key encrypted filenames, encrypted 16-byte verifier and chunks |

Every member extracts to the 18340-byte `LICENCE` (sha256
`6c4beace9ad98f65...`).  The listing reports the member, size, CRC
(`BF47A28B`), attributes and mode (`bzip2`/`ppmd`/`deflate`/`stored`);
encrypted filenames are decrypted with the fixed FlexCompress name key so
listing needs no user password, while extraction requires `-psecret` and a
wrong password fails loudly with no output file.  Temporary matrices also
cover all eight FlexCompress ciphers (Rijndael-128/256, DES, 3TDES,
Blowfish, Twofish-128/256, Square) with methods 1-3 and stored, multi-chunk
members over 1 MB, empty files, subdirectories, the newer `HKI\x01` local
header signature, and malformed/truncated archives.
