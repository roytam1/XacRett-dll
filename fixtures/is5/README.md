# InstallShield 5 cabinets (`ICA16`)

These are the two cabinets from the `ICA16` InstallShield 5 sample in the
workarea root (dated 1998-06-25).  They are tracked here so the standalone
`.cab` path and the split-file reader can be checked from a fresh checkout.

* `DATA1.CAB` -- 688,767 bytes, sha256
  `512b6f1b2d31167e6c5abcb2587d48876dec5e3fea33928327b17e41f1d2c49a`
* `DATA2.CAB` -- 350,870 bytes, sha256
  `8f78e71729a70beaebb8b151af431fbd003a3c3e3b08e74b6dac53537db66ba8`
* `ICA16.expected.sha256` -- 40 independently decoded members, 2,890,940
  bytes in total.

## What they prove

The old IScab provider required a separate `.hdr` file.  These cabinets carry
the descriptor themselves (`ISc(`, version `0x01005100`, descriptor at
`0x200`), so opening `DATA1.CAB` alone now lists all 40 members and extracts
both volumes.

`Netcpw.dll` (member 15) is split across the volume boundary: 5,549 compressed
bytes at the end of `DATA1.CAB` plus 369 bytes at `DATA2.CAB+0x200`.  The
provider concatenates those parts before feeding the chunked raw-Deflate
stream to ZData.  The remaining 25 members come from `DATA2.CAB`.

The expected hashes were produced by an independent Python reader of the
format (little-endian 16-bit chunk lengths followed by raw Deflate), not by
XacRett.  VC6, VC4 and Win64 DLLs all extract the same 40 byte-identical files.

The format stores no per-member CRC, so listings show `crc=00000000`.
