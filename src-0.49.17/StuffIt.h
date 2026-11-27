#ifndef AFX_STUFFIT_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F1__INCLUDED_
#define AFX_STUFFIT_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F1__INCLUDED_

// Clean-room reader for classic StuffIt (.sit, "SIT!" + "rLau").
// Format facts were studied from the LGPL-3.0 newtua-stuffit crate; this
// is an independent C implementation.  See StuffIt/KI.README.
//
// Both forks of a file are catalogued as separate entries with the same
// path, resource fork first.  Extraction writes the resource fork to
// <name>.rsrc so the two never overwrite each other on Windows.

#include "Tool.h"
#include "StuffItCodec.h"

#define SIT_MAX_ENTRIES 8192
#define SIT_HEADER_SIZE 22

struct SitEntry
{
	char		name[MAX_PATH];
	BYTE		method;			// raw method byte (low nibble selects the codec)
	bool		resource;		// resource fork (vs data fork)
	bool		isdir;
	DWORD		length;			// uncompressed
	DWORD		complen;		// compressed
	DWORD		offset;			// file offset of the compressed bytes
	WORD		crc;
	WORD		date;
};

struct SitArchive
{
	BYTE*		img;
	DWORD		len;
	SitEntry*	entries;
	int			n;
};

bool SitOpen( const char *fname, SitArchive *arc );
void SitClose( SitArchive *arc );

// Decode one fork.  Returns false on a short/corrupt stream or CRC mismatch.
bool SitDecodeFork( SitArchive *arc, const SitEntry *e, BYTE *out );

#endif
