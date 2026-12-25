#ifndef AFX_HADECODE_H__HA_DECODE_INCLUDED__
#define AFX_HADECODE_H__HA_DECODE_INCLUDED__

#include <stdio.h>

#define HA_MAX_NAME   512
#define HA_MAX_MEMBER (256UL * 1024UL * 1024UL)

struct HaMember
{
	char name[HA_MAX_NAME];
	DWORD usize;
	DWORD csize;
	DWORD crc;
	DWORD data_off;
	DWORD ha_time;
	WORD ddate;
	WORD dtime;
	BYTE attr;
	BYTE rawtype;
	BYTE method;
	BYTE version;
	WORD attr16;
	BYTE mdilen;
	BYTE mdtype;
	BYTE isdir;
	BYTE is_special;
	BYTE reserved[3];
};

struct HaArchive
{
	FILE* fp;
	HaMember* files;
	unsigned long nfile;
	DWORD file_size;
};

bool HaCheckBuffer( const unsigned char* buf, unsigned long siz,
                    unsigned long fsize );
bool HaOpen( const char* path, HaArchive* ar );
void HaClose( HaArchive* ar );
bool HaExtractMember( HaArchive* ar, unsigned long index,
                      const char* outpath );
const char* HaMethodName( BYTE rawtype );

#endif
