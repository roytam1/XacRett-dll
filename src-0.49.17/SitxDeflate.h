#ifndef AFX_SITXDEFLATE_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F8__INCLUDED_
#define AFX_SITXDEFLATE_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F8__INCLUDED_

// Raw DEFLATE as used by StuffItX: the dynamic-block HDIST field is 6 bits
// (not 5). Over-subscribed code lengths and an overlong final code-length
// repeat are tolerated for compatibility with real archives. Bit order is
// the standard LSB-first DEFLATE order.

#include "Tool.h"

typedef void (*SitxDefWriteFn)( void *ctx, const BYTE *buf, int len );

// src is the raw deflate bytes (without the one-byte window field).
// maxOut==0 decodes to the end of the stream. A nonzero maxOut stops at
// that size and succeeds only when exactly maxOut bytes were produced.
// Returns false on a malformed or truncated stream.
bool SitxInflate( const BYTE *src, DWORD srclen,
				  SitxDefWriteFn write, void *ctx, DWORD maxOut );

#endif
