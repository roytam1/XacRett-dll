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
