#ifndef SITX_PPMD_H
#define SITX_PPMD_H

#include <windows.h>

// Rearchitected C++ decoder for the XADMaster PPMd Variant G / Brimstone
// algorithm. Model constants and update logic are reference-derived; this
// is not a clean-room implementation. See StuffIt/KI.README for notices.
//
// src/srclen describe the range-coded body only: the container's two-byte
// [allocation exponent, order] prefix must already have been removed.
//
// The four-argument entry point is the requested convenience API.  Because
// that signature has no room for the two model parameters, it uses the normal
// 64 KiB / order-16 Brimstone settings (also the settings of the catalog in
// freshDragInstall.img.sitx).  Use SitxPpmdDecodeEx for other headers.
//
// allocsize is in BYTES, not the on-disk exponent.  It controls Brimstone's
// 12-byte unit budget; the independent typed bookkeeping is additional,
// bounded overhead.  order is 1..255.  The decoder never reads beyond srclen
// or writes beyond outlen. Success writes exactly outlen bytes; failure may
// leave a decoded prefix and returns false for invalid parameters, detected
// structural/model errors, or model-budget exhaustion. Brimstone has no
// checksum, so success is not an integrity guarantee for damaged input.

#define SITX_PPMD_DEFAULT_ALLOCSIZE 65536
#define SITX_PPMD_DEFAULT_ORDER 16

#ifdef __cplusplus
extern "C" {
#endif

bool SitxPpmdDecode( const BYTE *src, DWORD srclen, DWORD outlen, BYTE *out );
bool SitxPpmdDecodeEx( const BYTE *src, DWORD srclen, DWORD outlen, BYTE *out,
                       DWORD allocsize, DWORD order );

// Test-only instrumentation.  Built solely when SITX_PPMD_DEBUG is defined.
#ifdef SITX_PPMD_DEBUG
DWORD SitxPpmdDebugCollapseCount();
#endif

#ifdef __cplusplus
}
#endif

#endif
