#ifndef AFX_ASKFORMAT_H_INCLUDED_
#define AFX_ASKFORMAT_H_INCLUDED_

#include <string.h>

#define ASK_MAX_OUTPUT_SIZE  0x10000000UL
#define ASK_MAX_ARCHIVE_SIZE 0x7fffffffUL

typedef struct {
    char name[30];
    unsigned long size;
} ASK_APK_ENTRY;

static bool AskOutputSizeOk(unsigned long length, unsigned long file_length)
{
    unsigned long cap;

    if (length < 3 || length > ASK_MAX_OUTPUT_SIZE)
        return false;
    if (file_length >= 0x10000UL)
        return true;
    cap = file_length * 4096UL;
    if (cap < 0x100000UL)
        cap = 0x100000UL;
    return length <= cap;
}

/*
 * Single .ask header checks, matching CAskTool::UnPack and UnPack_ask:
 * the file needs the 4-byte output size, the 3 raw bytes and at least
 * the 8-byte minimum the wrapper requires; the output size is capped at
 * 256 MB and at the 4096:1 expansion bound (computed without overflow).
 */
static bool AskAskHeaderOk(const unsigned char* hdr, unsigned long file_length)
{
    unsigned long length;

    if (!hdr || file_length < 8 || file_length > ASK_MAX_ARCHIVE_SIZE)
        return false;
    length = (unsigned long)hdr[0]
           | ((unsigned long)hdr[1] << 8)
           | ((unsigned long)hdr[2] << 16)
           | ((unsigned long)hdr[3] << 24);
    return AskOutputSizeOk(length, file_length);
}

/*
 * Walk and validate the directory of a Neo_ASK .apk.  Names are 1..29
 * bytes followed by '\n' (no embedded NUL), sizes are big-endian u32
 * and every member's packed data must fit inside the file.  When
 * entries is non-NULL the parsed directory is returned there.
 */
static bool AskApkParseDirectory(const unsigned char* root,
                                 unsigned long file_length,
                                 unsigned long available,
                                 ASK_APK_ENTRY* entries,
                                 unsigned int* entry_count,
                                 unsigned long* data_offset)
{
    unsigned long p;
    unsigned long total;
    unsigned int num;
    unsigned int i;

    if (!root || file_length < 1 || file_length > ASK_MAX_ARCHIVE_SIZE
        || available < 1)
        return false;
    if (available > file_length)
        available = file_length;

    num = (unsigned int)root[0];
    if (num == 0) {
        if (file_length != 1)
            return false;
        if (entry_count)
            *entry_count = 0;
        if (data_offset)
            *data_offset = 1;
        return true;
    }

    p = 1;
    total = 0;
    for (i = 0; i < num; i++) {
        unsigned long name_start;
        unsigned int len;
        unsigned long size;

        name_start = p;
        len = 0;
        while (p < available && root[p] != '\n' && len < 29) {
            if (root[p] == '\0')
                return false;
            p++;
            len++;
        }
        if (len == 0 || p >= available || root[p] != '\n')
            return false;
        if (entries) {
            memcpy(entries[i].name, root + name_start, len);
            entries[i].name[len] = '\0';
        }
        p++;
        if (p > available || available - p < 4)
            return false;
        size = ((unsigned long)root[p] << 24)
             | ((unsigned long)root[p + 1] << 16)
             | ((unsigned long)root[p + 2] << 8)
             | (unsigned long)root[p + 3];
        p += 4;
        if (size < 7 || size > file_length)
            return false;
        if (total > file_length - size)
            return false;
        total += size;
        if (entries)
            entries[i].size = size;
    }
    if (total > file_length - p)
        return false;
    if (entry_count)
        *entry_count = num;
    if (data_offset)
        *data_offset = p;
    return true;
}

#endif
