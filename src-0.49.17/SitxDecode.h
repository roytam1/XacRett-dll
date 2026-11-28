#ifndef AFX_SITXDECODE_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F7__INCLUDED_
#define AFX_SITXDECODE_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F7__INCLUDED_

// Independently rearchitected StuffItX container reader. Format facts were
// studied from newtua-stuffit and XADMaster; no reference source is vendored.
// See StuffIt/KI.README.

#include "Tool.h"

#define SITX_MAX_ENTRIES       65536
#define SITX_MAX_FORKS         65536
#define SITX_MAX_FORK_SLOTS    65536
#define SITX_MAX_STREAMS       4096
#define SITX_MAX_CATALOG       (64*1024*1024)
#define SITX_MAX_PACKED        (1024*1024*1024)
#define SITX_MAX_ARCHIVE       (512*1024*1024)
#define SITX_MAX_TOTAL_OUTPUT  ((unsigned __int64)4*1024*1024*1024)
#define SITX_MAX_CACHE_BYTES   ((unsigned __int64)2*1024*1024*1024)
#define SITX_MAX_COMPONENT     1024
#define SITX_MAX_PPMD_ALLOC    (64*1024*1024)

typedef int (*SitxWriteFn)( void *ctx, const BYTE *buf, int len );

typedef struct SitxStream
{
	DWORD       dataoffset;
	DWORD       packed_size;
	DWORD       compressed_size;
	DWORD       actualsize;
	DWORD       datacrc;
	bool        has_crc;
	int         compression;
	int         checksum;
	int         preprocess;
	int         crypto;
} SitxStream;

typedef struct SitxEntry
{
	char        name[MAX_PATH];
	DWORD       size;
	DWORD       compressed_size;
	DWORD       solid_offset;
	int         stream;
	bool        resource;
	bool        directory;
	bool        link;
	unsigned __int64 mtime;
	unsigned __int64 ctime;
	bool        has_mtime;
	bool        has_ctime;
} SitxEntry;

typedef struct SitxArchive
{
	BYTE*       img;
	DWORD       len;
	DWORD       parsed_end;
	bool        complete;
	SitxEntry*  entries;
	int         count;
	SitxStream* streams;
	int         stream_count;
} SitxArchive;

// Parse the element tree and catalog. Data elements are exposed as solid
// stream descriptors; entries point at the stream and their range in it.
// logfile may be NULL. Returns false on malformed or unsupported catalogs.
bool SitxOpen( const char *fname, SitxArchive *arc, const char *logfile );
void SitxClose( SitxArchive *arc );

// Extraction support is deliberately narrower than listing: unknown codecs,
// encryption, English preprocessing and unsupported filters are refused.
// On failure the callback may already have received a decoded prefix (for
// example before a solid-stream CRC mismatch); callers must discard it.
bool SitxEntryNameAnsi( const SitxEntry *entry, char *out, DWORD cap );
bool SitxEntrySupported( const SitxArchive *arc, const SitxEntry *entry );
bool SitxDecodeStream( const SitxArchive *arc, int stream,
					  SitxWriteFn write, void *ctx );
bool SitxDecodeEntry( const SitxArchive *arc, const SitxEntry *entry,
					  SitxWriteFn write, void *ctx );

#endif
