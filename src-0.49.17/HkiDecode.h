#ifndef AFX_HKIDECODE_H__HKI_ENGINE_INCLUDED__
#define AFX_HKIDECODE_H__HKI_ENGINE_INCLUDED__

#include "Tool.h"

// WinHKI (.hki) archive reader.  The container is ZIP-like with modified
// signatures; each member's data is an HKI 50-byte header followed by
// independent chunks (stored, zlib, bzip2 or PPMd var. H).
//
// Local header signatures: 61 5C 04 05 (old) or 48 4B 49 01 (new)
// Central signature:       61 5C 02 03
// End of central dir:      41 41 05 06

#define HKI_MAX_MEMBERS 100000UL
#define HKI_MAX_CHUNK   (64UL * 1024UL * 1024UL)

#define HKI_EXTRACT_OK          0
#define HKI_EXTRACT_NEEDPASS    1
#define HKI_EXTRACT_BADPASS     2
#define HKI_EXTRACT_ERROR       3

struct HkiMember
{
	char     name[MAX_PATH];
	DWORD    crc;
	DWORD    csize;
	DWORD    usize;
	DWORD    local_off;
	DWORD    attr;
	WORD     method;
	WORD     flags;
	WORD     dtime;
	WORD     ddate;
};

struct HkiArchive
{
	FILE*        fp;
	HkiMember*   files;
	unsigned long nfile;
	DWORD        file_size;
};

bool HkiCheckBuffer( const unsigned char* buf, unsigned long siz,
                     unsigned long fsize );
bool HkiOpen( const char* path, HkiArchive* ar );
void HkiClose( HkiArchive* ar );
int  HkiExtractMember( HkiArchive* ar, unsigned long index,
                       const char* outpath, const char* password );
const char* HkiMethodName( WORD method );

#endif
