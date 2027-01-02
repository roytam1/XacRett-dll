#include "stdafx.h"
#include "ZooFormat.h"
#include <string.h>

static unsigned short zf_crctab0[256];
static unsigned short zf_crctab1[256];
static unsigned short zf_crctab2[256];
static unsigned short zf_crctab3[256];
static int zf_crc_ready = 0;

static unsigned short zf_le16(const unsigned char* p)
{
    return (unsigned short)((unsigned short)p[0] |
                            ((unsigned short)p[1] << 8));
}

static unsigned long zf_le32(const unsigned char* p)
{
    return (unsigned long)p[0] |
           ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) |
           ((unsigned long)p[3] << 24);
}

void ZooFmtCrcInit()
{
    int i;
    if (zf_crc_ready)
        return;
    for (i = 0; i < 256; i++)
    {
        unsigned int r = (unsigned int)i;
        int k;
        for (k = 0; k < 8; k++)
            r = (r & 1) ? ((r >> 1) ^ 0xA001U) : (r >> 1);
        zf_crctab0[i] = (unsigned short)r;
    }
    for (i = 0; i < 256; i++)
    {
        unsigned int t = zf_crctab0[i];
        t = (t >> 8) ^ zf_crctab0[t & 0xff];
        zf_crctab1[i] = (unsigned short)t;
        t = (t >> 8) ^ zf_crctab0[t & 0xff];
        zf_crctab2[i] = (unsigned short)t;
        t = (t >> 8) ^ zf_crctab0[t & 0xff];
        zf_crctab3[i] = (unsigned short)t;
    }
    zf_crc_ready = 1;
}

unsigned short ZooFmtCrcUpdate(unsigned short crc,
                               const unsigned char* data,
                               unsigned long len)
{
    unsigned int localcrc = (unsigned int)crc;
    const unsigned char* p = data;
    if (!zf_crc_ready)
        ZooFmtCrcInit();
    while (len >= 4)
    {
        localcrc = zf_crctab3[(localcrc ^ p[0]) & 0xff] ^
                   zf_crctab2[((localcrc >> 8) ^ p[1]) & 0xff] ^
                   zf_crctab1[p[2]] ^
                   zf_crctab0[p[3]];
        p += 4;
        len -= 4;
    }
    while (len-- > 0)
        localcrc = (localcrc >> 8) ^ zf_crctab0[(localcrc ^ *p++) & 0xff];
    return (unsigned short)localcrc;
}

long ZooFmtFileSize(FILE* fp)
{
    long save;
    long size;
    if (!fp)
        return -1;
    save = ftell(fp);
    if (fseek(fp, 0, SEEK_END) != 0)
        return -1;
    size = ftell(fp);
    if (fseek(fp, save, SEEK_SET) != 0)
        return -1;
    return size;
}

bool ZooFmtReadHeader(FILE* fp, long fsize, ZooFmtHeader* h)
{
    unsigned char b[ZF_SIZ_ZOOH];
    int got;
    int i;
    unsigned long sum;

    if (!fp || !h)
        return false;
    memset(b, 0, sizeof(b));
    if (fseek(fp, 0, SEEK_SET) != 0)
        return false;
    got = (int)fread(b, 1, ZF_SIZ_ZOOH, fp);
    if (got < ZF_MINZOOHSIZ)
        return false;
    for (i = 0; i < ZF_SIZ_TEXT; i++)
        h->text[i] = (char)b[i];
    h->text[ZF_SIZ_TEXT] = '\0';
    h->zoo_tag = zf_le32(b + 20);
    h->zoo_start = (long)(unsigned int)zf_le32(b + 24);
    h->zoo_minus = (long)(unsigned int)zf_le32(b + 28);
    h->major_ver = b[32];
    h->minor_ver = b[33];
    h->type = 0;
    h->acmt_pos = 0;
    h->acmt_len = 0;
    h->vdata = 0;
    if (zf_le32(b + 24) != ZF_FIXED_OFFSET)
    {
        h->type = b[34];
        h->acmt_pos = zf_le32(b + 35);
        h->acmt_len = zf_le16(b + 39);
        h->vdata = b[41];
    }
    if (h->zoo_tag != ZF_ZOO_TAG)
        return false;
    sum = (unsigned long)h->zoo_start + (unsigned long)h->zoo_minus;
    if (sum != 0)
        return false;
    if (h->zoo_start < ZF_MINZOOHSIZ)
        return false;
    if (fsize >= 0 && (unsigned long)h->zoo_start + 4 > (unsigned long)fsize)
        return false;
    return true;
}

bool ZooFmtReadEntry(FILE* fp, long dirpos, long fsize, ZooFmtEntry* e)
{
    unsigned char fixed[51];
    unsigned char hdr2[5];
    unsigned char var[ZF_MAX_DIR_VAR];
    int var_len;
    int l;
    int tail_len;
    const unsigned char* tail;

    if (!fp || !e)
        return false;
    memset(e, 0, sizeof(*e));
    if (dirpos < 0)
        return false;
    if (fsize >= 0 && (unsigned long)dirpos + 51 > (unsigned long)fsize)
        return false;
    if (fseek(fp, dirpos, SEEK_SET) != 0)
        return false;
    if (fread(fixed, 1, 51, fp) != 51)
        return false;

    e->zoo_tag = zf_le32(fixed + 0);
    e->type = fixed[4];
    e->packing_method = fixed[5];
    e->next = (long)(unsigned int)zf_le32(fixed + 6);
    e->offset = (long)(unsigned int)zf_le32(fixed + 10);
    e->date = zf_le16(fixed + 14);
    e->time = zf_le16(fixed + 16);
    e->file_crc = zf_le16(fixed + 18);
    e->org_size = zf_le32(fixed + 20);
    e->size_now = zf_le32(fixed + 24);
    e->major_ver = fixed[28];
    e->minor_ver = fixed[29];
    e->deleted = fixed[30];
    e->struc = fixed[31];
    e->comment = zf_le32(fixed + 32);
    e->cmt_size = zf_le16(fixed + 36);
    memcpy(e->fname, fixed + 38, ZF_FNAMESIZE);
    e->fname[ZF_FNAMESIZE] = '\0';

    e->tz = 127;
    e->system_id = ZF_SYSID_NIX;
    e->lfname[0] = '\0';
    e->dirname[0] = '\0';

    if (e->type == 1)
        return true;
    if (e->type != 2)
        return false;

    if (fsize >= 0 && (unsigned long)dirpos + 56 > (unsigned long)fsize)
        return false;
    if (fread(hdr2, 1, 5, fp) != 5)
        return false;
    var_len = (int)zf_le16(hdr2);
    e->var_dir_len = var_len;
    e->tz = hdr2[2];
    e->dir_crc = zf_le16(hdr2 + 3);
    if (var_len < 0 || var_len > ZF_MAX_DIR_VAR)
        return false;
    if (fsize >= 0 &&
        (unsigned long)dirpos + 56 + (unsigned long)var_len > (unsigned long)fsize)
        return false;
    if (var_len == 0)
        return true;
    if (fread(var, 1, (size_t)var_len, fp) != (size_t)var_len)
        return false;

    if (var_len >= 1)
        e->namlen = var[0];
    if (var_len >= 2)
        e->dirlen = var[1];
    l = (int)e->namlen + (int)e->dirlen;
    if (2 + l > var_len)
        return false;
    memcpy(e->lfname, var + 2, e->namlen);
    e->lfname[e->namlen] = '\0';
    memcpy(e->dirname, var + 2 + e->namlen, e->dirlen);
    e->dirname[e->dirlen] = '\0';

    tail = var + 2 + l;
    tail_len = var_len - (2 + l);
    if (tail_len >= 2)
        e->system_id = zf_le16(tail);
    if (tail_len >= 5)
        e->fattr = (unsigned long)tail[2] |
                   ((unsigned long)tail[3] << 8) |
                   ((unsigned long)tail[4] << 16);
    if (tail_len >= 8)
    {
        e->vflag = tail[5];
        e->version_no = zf_le16(tail + 6);
    }
    return true;
}

const char* ZooFmtEntryName(const ZooFmtEntry* e)
{
    if (!e)
        return "";
    if (e->namlen != 0 &&
        (e->system_id == ZF_SYSID_NIX ||
         e->system_id == ZF_SYSID_MS ||
         e->system_id == ZF_SYSID_PORTABLE))
        return e->lfname;
    return e->fname;
}

void ZooFmtBuildName(const ZooFmtEntry* e, const ZooFmtHeader* h,
                     int withVersion, char* out, int outSize)
{
    const char* name;
    const char* dir;
    int pos = 0;
    int i;
    char verbuf[24];

    if (!out || outSize <= 0)
        return;
    out[0] = '\0';
    if (!e)
        return;

    dir = e->dirname;
    if (dir[0] != '\0')
    {
        for (i = 0; dir[i] != '\0' && pos < outSize - 1; i++)
        {
            char c = dir[i];
            if (c == '/')
                c = '\\';
            out[pos++] = c;
        }
        if (pos > 0 && out[pos - 1] != '\\' && pos < outSize - 1)
            out[pos++] = '\\';
    }

    name = ZooFmtEntryName(e);
    for (i = 0; name[i] != '\0' && pos < outSize - 1; i++)
    {
        char c = name[i];
        if (c == '/')
            c = '\\';
        out[pos++] = c;
    }
    out[pos] = '\0';

    if (withVersion && h && (h->vdata & ZF_VFL_ON) &&
        (e->vflag & ZF_VFL_ON))
    {
        int n = 0;
        unsigned int v = e->version_no;
        char tmp[16];
        int tn = 0;
        if (v == 0)
            tmp[tn++] = '0';
        while (v > 0 && tn < (int)sizeof(tmp))
        {
            tmp[tn++] = (char)('0' + (v % 10));
            v /= 10;
        }
        verbuf[n++] = ';';
        while (tn > 0 && n < (int)sizeof(verbuf) - 1)
            verbuf[n++] = tmp[--tn];
        verbuf[n] = '\0';
        for (i = 0; verbuf[i] != '\0' && pos < outSize - 1; i++)
            out[pos++] = verbuf[i];
        out[pos] = '\0';
    }
}
