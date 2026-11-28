#ifndef AFX_SITXDEFLATE_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F8__INCLUDED_
#define AFX_SITXDEFLATE_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F8__INCLUDED_

// Raw DEFLATE as used by StuffItX: the dynamic-block HDIST field is 6 bits
// (not 5). Bit order is the standard LSB-first DEFLATE order. Strict mode
// rejects over-subscribed tables and overlong code-length repeats; the
// compatibility mode tolerates them and must be CRC-validated by the caller.

#include "Tool.h"

typedef int (*SitxDefWriteFn)( void *ctx, const BYTE *buf, int len );

// src is the raw deflate bytes (without the one-byte window field).
// maxOut==0 with exact==false decodes to the end of the stream. With exact==
// true, maxOut is an exact output bound, including zero. A nonzero maxOut
// with exact==false stops at that size and succeeds only when exactly maxOut
// bytes were produced. Returns false on malformed/truncated input or writer
// failure.
bool SitxInflate( const BYTE *src, DWORD srclen,
				  SitxDefWriteFn write, void *ctx, DWORD maxOut );
bool SitxInflateEx( const BYTE *src, DWORD srclen,
				    SitxDefWriteFn write, void *ctx, DWORD maxOut,
				    bool strict, bool exact );

#endif
