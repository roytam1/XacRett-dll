#ifndef AFX_SIT5DECODE_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F4__INCLUDED_
#define AFX_SIT5DECODE_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F4__INCLUDED_

// Clean-room reader for the StuffIt 5 banner container.  Format facts
// were studied from the LGPL-3.0 newtua-stuffit crate (a XADMaster port);
// this is independent C code.  See StuffIt/KI.README.

#include "Tool.h"
#include "StuffItCodec.h"

#define SIT5_MAX_ENTRIES 8192

struct Sit5Entry
{
	char		name[MAX_PATH];
	BYTE		method;
	bool		resource;
	DWORD		length;
	DWORD		complen;
	DWORD		offset;
	WORD		crc;
	WORD		date;
	bool		encrypted;
	BYTE		key[5];			// per-fork RC4 key
};

struct Sit5Archive
{
	BYTE*		img;
	DWORD		len;
	Sit5Entry*	entries;
	int			n;
	BYTE		archivekey[5];
	bool		crypted;
};

// password may be NULL; encrypted forks then fail when decoded.  A wrong
// password makes Open return false (the header hash is checked up front).
bool Sit5Open( const char *fname, Sit5Archive *arc, const char *password );
void Sit5Close( Sit5Archive *arc );
bool Sit5DecodeFork( Sit5Archive *arc, const Sit5Entry *e, BYTE *out );

#endif
