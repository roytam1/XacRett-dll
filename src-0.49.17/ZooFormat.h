#ifndef AFX_ZOO_FORMAT_H__9F4B6D2A_7C11_4B5E_A1D3_5E8F0C2B7A64__INCLUDED_
#define AFX_ZOO_FORMAT_H__9F4B6D2A_7C11_4B5E_A1D3_5E8F0C2B7A64__INCLUDED_

#include <stdio.h>

/* ZOO 2.x archive constants (from the published ZOO format). */
#define ZF_H_TYPE       1
#define ZF_MAJOR_VER    2
#define ZF_MINOR_VER    0
#define ZF_MAJOR_EXT    1
#define ZF_MINOR_EXT    0
#define ZF_MAJOR_LZH    2
#define ZF_MINOR_LZH    1

#define ZF_ZOO_TAG      ((unsigned long)0xFDC4A7DCUL)
#define ZF_SIZ_TEXT     20
#define ZF_PATHSIZE     256
#define ZF_FNAMESIZE    13
#define ZF_LFNAMESIZE   256
#define ZF_FIXED_OFFSET 34
#define ZF_MINZOOHSIZ   34
#define ZF_SIZ_ZOOH     42

#define ZF_VFL_ON       0x80
#define ZF_VFL_GEN      0x0f
#define ZF_VFL_LAST     0x40

#define ZF_SYSID_NIX     0
#define ZF_SYSID_MS      1
#define ZF_SYSID_PORTABLE 2

#define ZF_MAX_DIR_VAR  (2 + 255 + 255 + 8 + 16)

struct ZooFmtHeader
{
    char text[ZF_SIZ_TEXT + 1];
    unsigned long zoo_tag;
    long zoo_start;
    long zoo_minus;
    unsigned char major_ver;
    unsigned char minor_ver;
    unsigned char type;
    unsigned long acmt_pos;
    unsigned short acmt_len;
    unsigned char vdata;
};

struct ZooFmtEntry
{
    unsigned long zoo_tag;
    unsigned char type;
    unsigned char packing_method;
    long next;
    long offset;
    unsigned short date;
    unsigned short time;
    unsigned short file_crc;
    unsigned long org_size;
    unsigned long size_now;
    unsigned char major_ver;
    unsigned char minor_ver;
    unsigned char deleted;
    unsigned char struc;
    unsigned long comment;
    unsigned short cmt_size;
    char fname[ZF_FNAMESIZE + 1];

    int var_dir_len;
    unsigned char tz;
    unsigned short dir_crc;
    unsigned char namlen;
    unsigned char dirlen;
    char lfname[ZF_LFNAMESIZE + 1];
    char dirname[ZF_PATHSIZE + 1];
    unsigned short system_id;
    unsigned long fattr;
    unsigned char vflag;
    unsigned short version_no;
};

bool ZooFmtReadHeader(FILE* fp, long fsize, ZooFmtHeader* h);
bool ZooFmtReadEntry(FILE* fp, long dirpos, long fsize, ZooFmtEntry* e);
const char* ZooFmtEntryName(const ZooFmtEntry* e);
void ZooFmtBuildName(const ZooFmtEntry* e, const ZooFmtHeader* h,
                     int withVersion, char* out, int outSize);
long ZooFmtFileSize(FILE* fp);

/* ZOO CRC-16 (reflected polynomial 0xA001, initial value 0), with the
   slicing-by-4 update used by the current reference implementation. */
void ZooFmtCrcInit();
unsigned short ZooFmtCrcUpdate(unsigned short crc,
                               const unsigned char* data,
                               unsigned long len);

#endif
