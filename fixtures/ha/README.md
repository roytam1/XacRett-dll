# HA / LGHA (.ha) fixtures

Produced with the `lgha/lgha.exe` v1.1g reconstruction in the workarea root
from the 18340-byte house `LICENCE` text (`fixtures/rar/GPLv2-rar4.rar`
member, sha256 `6c4beace9ad98f65...`).  The mixed archive also contains an
empty file and a nested directory/file pair (`SUB/NOTE.TXT`, 542 bytes, CRC
`DD28E045`).

| archive | made with | what it proves |
|---|---|---|
| `LICENCE-cpy.ha` | `lgha a /q /0` | HA version-2 CPY (stored) method; member `LICENCE.TXT` 18340 bytes, CRC `BF47A28B` |
| `LICENCE-asc.ha` | `lgha a /q /1` | ASC arithmetic-coded LZ method; member extracts byte-exact |
| `LICENCE-hsc.ha` | `lgha a /q /2` | HSC context-model arithmetic method; member extracts byte-exact |
| `LICENCE-mixed.ha` | `lgha a /q /d /r *.*` | directory entries, empty stored file, nested `SUB\NOTE.TXT` (ASC), and method selection; all entries byte-exact |

Every archive lists and extracts identically with `lgha/lgha.exe x`; the
`LICENCE.TXT` member always has the SHA-256 above.  Temporary tests also
cover large ASC/HSC members over the 32 KB ASC window (up to 479,480 bytes),
zero/pattern/random inputs, ASC tuning (`/c16 /l4096`), non-`-j` path
extraction, forced 8.3 output names, and malformed/truncated archives with
no partial output, crash, hang, or path escape.
