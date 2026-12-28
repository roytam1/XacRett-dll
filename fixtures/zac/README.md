# ZAC fixtures

`WNX4110.ZAC` is a Zaurus ArChiver archive found in the wild, produced on a
Sharp Zaurus PDA.  It is a version 2 ZAC container (`FF 00 26 02`) whose
seven stored members include Zaurus ArChiver itself in the SH-3 processor
Zaurus binary layout (`WNX4.BIN`), plus `WNX4.APL` and five Japanese `.JPN`
resource/data files:

| member | size (bytes) |
|---|---:|
| `WNX4.APL` | 80 |
| `WNX4FM00.JPN` | 2896 |
| `WNX4ST00.JPN` | 5808 |
| `WNX4IC00.JPN` | 11040 |
| `WNX4IM00.JPN` | 6432 |
| `WNX4DM00.JPN` | 192 |
| `WNX4.BIN` | 50992 |

Each entry is a 36-byte `D1` header (31-byte name, LE32 data length) followed
by the stored bytes and the version 2 16-bit checksum; the archive ends with
the `ED` terminator byte.  The stored checksums equal the low 16 bits of the
byte sum of the 36-byte entry header plus the member data.

The existing provider needs no code changes: it lists all seven members and
extracts every member byte-exact on VC6, VC4 and Win64.  The checksum values
are shown in the listing as `crc`; extraction copies the stored payloads
verbatim.
