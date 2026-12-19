#ifndef AFX_BLAKHOLEDECODE_H__BLAKHOLE_ENGINE_INCLUDED__
#define AFX_BLAKHOLEDECODE_H__BLAKHOLE_ENGINE_INCLUDED__

#include "Tool.h"

// A reader for BlakHole (.bh) archives, the format used by ZipTV's
// ztvBlakHole / ztvUnBH components in ARCCOMP.EXE / ARCEXT.EXE.
//
// A .bh archive is a sequence of file records with no central directory:
//
//   +0    4   magic 42 48 05 07 ("BH", version 5/7)
//   +4    2   little-endian total header+name length (37 + name_len)
//   +6    2   header size (37)
//   +8    1   reserved (0)
//   +9    1   flags: bit0 encrypted; bits1/2 deflate level
//   +10   1   method: 0 stored, 8 raw DEFLATE
//   +11   2   DOS time
//   +13   2   DOS date
//   +15   4   packed size (includes the 12-byte encryption header if set)
//   +19   4   unpacked size
//   +23   4   CRC-32
//   +27   2   DOS file attributes
//   +29   2   reserved
//   +31   2   reserved
//   +33   2   file name length
//   +35   2   reserved (extra field size)
//   +37   n   file name bytes, not NUL terminated, '/' or '\' separators
//   ...  12   optional traditional PKZIP encryption header
//   ...       raw DEFLATE stream or stored bytes
//
// Encrypted entries use the classic PKZIP stream cipher with the fixed
// initial keys 0x12345678 / 0x23456789 / 0x34567890.  The 12-byte header
// contains 10 random bytes followed by CRC-32 bytes 2 and 3; the payload
// continues with the same key state.

#define BH_HEADER_SIZE 37
#define BH_MAX_MEMBER (256UL*1024*1024)
#define BH_MAX_NAME 2048

#define BH_FLAG_ENCRYPTED 0x01
#define BH_FLAG_EXTRA_CHECK 0x08

#define BH_METHOD_STORE 0
#define BH_METHOD_DEFLATE 8

struct BhMember
{
	char	path[MAX_PATH];	// the member path, backslash separated
	DWORD	dataoff;		// offset of the payload (after the 12-byte header)
	DWORD	csize;			// packed size, including the encryption header
	DWORD	payload;		// payload bytes (csize minus the 12-byte header)
	DWORD	orig;			// unpacked size
	DWORD	crc;			// CRC-32 of the original data
	WORD	dtime;
	WORD	ddate;
	WORD	attr;
	BYTE	flags;
	BYTE	method;
	BYTE	encrypted;
};

struct BhArchive
{
	FILE*		fp;
	BhMember*	files;
	int			nfile;
};

// Return true when the 4-byte magic appears in the first `siz` bytes of
// `buf` and the header at that offset is structurally valid for a file of
// `fsize` bytes.  On success *offset is the magic position.
bool BhCheckBuffer( const unsigned char* buf, unsigned long siz,
                    unsigned long fsize, unsigned long* offset );

// Open the archive and walk its records.  Nothing is decoded yet.
bool BhOpen( const char* fname, BhArchive* arc );

// Release the memory and close the file.
void BhClose( BhArchive* arc );

// Decode one member, check its size and CRC, and write it to outpath.
// password is needed only when the member is encrypted; it is never
// consulted for a plain member.
bool BhExtract( BhArchive* arc, int index, const char* outpath,
                const char* password );

#endif
