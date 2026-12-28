# LZX (.lzx) fixtures

Produced with **LZXa 1.21** (the clean-room LZX implementation of the
amigazen project, `../LZXa`) from the 18340-byte house `LICENCE` text
(`fixtures/rar/GPLv2-rar4.rar` member `LICENCE`, sha256
`6c4beace9ad98f65...`).

| archive | contents | what it proves |
|---|---|---|
| `license.lzx` | one member `LICENCE.txt`, original 18340, packed 7000, data CRC `BF47A28B`, attrs `0f`, mode 2, dated 21-Dec-2026 23:38:11 | standalone Amiga LZX container: 10-byte `LZX` info header, 31-byte entry header + name + comment, header CRC, data CRC and packed date/time, plus the LZX pack-mode-2 decoder |

The reference `../LZXa` source was used to check the format and build a
temporary oracle in TEMP (never vendored).  The DLL lists `LICENCE.txt` with
the same sizes, CRC and attributes, extracts the 18340 bytes byte-exact with
the archive timestamp restored at DOS 2-second resolution, and rejects
corrupted/truncated archives without leaving the failed member.  Additional
TEMP-only LZXa-generated archives covered store/quick/normal/max modes, empty
members (alone/first/last/mixed), a merged group, comments and subdirectory
paths.
