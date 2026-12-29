# LBR (.lbr) fixtures

| file | what it proves |
|---|---|
| `crlzh20.lbr` | CP/M CrLZH v2 (`76 FD`) members and stored members (30/30 byte-exact vs the 80un oracle). |

`ARC-UTL.LBR` is an authentic CP/M library from the workarea root with
seven SQ-squeezed members.  Their LBR directory names use the `.CQM`
compression marker (`ARCADD.CQM`, etc.), while each SQ header carries the
original filename (`ARCADD.CPM`, etc.); the provider uses that embedded
name for listing and extraction.  The matching `ARC-UTL.ZIP` in the same
directory holds the original `.COM` binaries (plus `ARCS.HLP`, which the
LBR does not carry); after the SQ RLE90 post-filter fix every corresponding
LBR member matches its ZIP member byte for byte (sizes 3072, 2048, 1664,
1920, 2048, 1664, 2304).
