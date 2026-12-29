#include "stdafx.h"
#include "ZipVolume.h"
#include <string.h>

#define ZIPVOL_MAX_VOLUMES 1000

static bool ZipVolIsDigit(char c)
{
    return c >= '0' && c <= '9';
}

static bool ZipVolIsVolumeExt(const char* ext)
{
    int i;
    if ((ext[0] != 'z' && ext[0] != 'Z') || !ZipVolIsDigit(ext[1]))
        return false;
    for (i = 1; ext[i] != '\0'; i++)
        if (!ZipVolIsDigit(ext[i]))
            return false;
    return true;
}

/* Find the last dot after the last path separator.  Returns NULL when the
   path has no extension. */
static const char* ZipVolFindExt(const char* path)
{
    const char* slash = NULL;
    const char* dot = NULL;
    const char* p;
    for (p = path; *p != '\0'; p++)
    {
        if (*p == '\\' || *p == '/')
        {
            slash = p;
            dot = NULL;
        }
        else if (*p == '.')
            dot = p;
    }
    if (dot == NULL || (slash != NULL && dot < slash))
        return NULL;
    return dot;
}

static bool ZipVolAppendName(const char* base, const char* suffix,
                             char* out, size_t outSize)
{
    size_t blen = strlen(base);
    size_t slen = strlen(suffix);
    if (blen + slen + 1 > outSize)
        return false;
    memcpy(out, base, blen);
    memcpy(out + blen, suffix, slen + 1);
    return true;
}

/* Build ".001", ".002", ... for 7-Zip split parts. */
static bool ZipVolPartSuffix(int num, char* out, size_t outSize)
{
    char digits[16];
    int nd = 0;
    int x = num;
    int k = 0;
    if (outSize < 6)
        return false;
    if (num < 1000)
    {
        out[0] = '.';
        out[1] = (char)('0' + (num / 100));
        out[2] = (char)('0' + ((num / 10) % 10));
        out[3] = (char)('0' + (num % 10));
        out[4] = '\0';
        return true;
    }
    while (x > 0 && nd < (int)sizeof(digits))
    {
        digits[nd++] = (char)('0' + (x % 10));
        x /= 10;
    }
    out[k++] = '.';
    while (nd > 0 && (size_t)k + 1 < outSize)
        out[k++] = digits[--nd];
    out[k] = '\0';
    return true;
}

/* Build ".z01", ".z02", ... for PKZIP multi-volume parts. */
static bool ZipVolZipSuffix(int num, char* out, size_t outSize)
{
    char digits[16];
    int nd = 0;
    int x = num;
    int k = 0;
    if (outSize < 6)
        return false;
    out[k++] = '.';
    out[k++] = 'z';
    if (num < 100)
    {
        out[k++] = (char)('0' + (num / 10));
        out[k++] = (char)('0' + (num % 10));
        out[k] = '\0';
        return true;
    }
    while (x > 0 && nd < (int)sizeof(digits))
    {
        digits[nd++] = (char)('0' + (x % 10));
        x /= 10;
    }
    while (nd > 0 && (size_t)k + 1 < outSize)
        out[k++] = digits[--nd];
    out[k] = '\0';
    return true;
}

static bool ZipVolFileSize(FILE* f, long* size)
{
    long s;
    if (fseek(f, 0, SEEK_END) != 0)
        return false;
    s = ftell(f);
    if (s < 0 || s > 0x7FFFFFFFL)
        return false;
    *size = s;
    return true;
}

static unsigned long ZipVolLE32(const unsigned char* p)
{
    return (unsigned long)p[0] |
           ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) |
           ((unsigned long)p[3] << 24);
}

static unsigned short ZipVolLE16(const unsigned char* p)
{
    return (unsigned short)(p[0] | (p[1] << 8));
}

ZipVolume::ZipVolume()
{
    totalSize = 0;
    pos = 0;
    curVol = 0;
    getBase = 0;
    getLen = 0;
    getStart = 0;
    rawSplit = false;
}

ZipVolume::~ZipVolume()
{
    Close();
}

void ZipVolume::Close()
{
    size_t i;
    for (i = 0; i < vols.size(); i++)
    {
        if (vols[i].fp != NULL)
        {
            fclose(vols[i].fp);
            vols[i].fp = NULL;
        }
    }
    vols.clear();
    totalSize = 0;
    pos = 0;
    curVol = 0;
    getBase = 0;
    getLen = 0;
    getStart = 0;
    rawSplit = false;
}

bool ZipVolume::ParseEocdBuffer(const unsigned char* buf, long len,
                                ZipEndRecord* out)
{
    long i;
    if (buf == NULL || out == NULL || len < 22)
        return false;
    for (i = len - 22; i >= 0; i--)
    {
        if (buf[i + 0] == 'P' && buf[i + 1] == 'K' &&
            buf[i + 2] == 0x05 && buf[i + 3] == 0x06)
        {
            unsigned short comment = ZipVolLE16(buf + i + 20);
            if ((long)comment > len - i - 22)
                continue;
            out->thisDisk = ZipVolLE16(buf + i + 4);
            out->cdDisk = ZipVolLE16(buf + i + 6);
            out->entriesThis = ZipVolLE16(buf + i + 8);
            out->entriesTotal = ZipVolLE16(buf + i + 10);
            out->cdSize = ZipVolLE32(buf + i + 12);
            out->cdOffset = ZipVolLE32(buf + i + 16);
            out->commentLen = comment;
            return true;
        }
    }
    return false;
}

/* Open <base>.001, <base>.002, ... until a part is missing (7-Zip split
   files).  The archive data is the raw concatenation of the parts. */
bool ZipVolume::OpenRawParts(const char* firstPath)
{
    char base[1024];
    char suffix[32];
    char volName[1024];
    const char* dot;
    int n;
    size_t plen;

    plen = strlen(firstPath);
    if (plen >= sizeof(base))
        return false;
    dot = ZipVolFindExt(firstPath);
    if (dot == NULL)
        return false;
    if ((size_t)(dot - firstPath) >= sizeof(base))
        return false;
    memcpy(base, firstPath, (size_t)(dot - firstPath));
    base[dot - firstPath] = '\0';

    for (n = 1; n <= ZIPVOL_MAX_VOLUMES; n++)
    {
        FILE* f;
        long sz;
        Vol v;
        if (!ZipVolPartSuffix(n, suffix, sizeof(suffix)) ||
            !ZipVolAppendName(base, suffix, volName, sizeof(volName)))
        {
            Close();
            return false;
        }
        f = fopen(volName, "rb");
        if (f == NULL)
        {
            if (n == 1)
            {
                Close();
                return false;
            }
            break;
        }
        if (!ZipVolFileSize(f, &sz))
        {
            fclose(f);
            Close();
            return false;
        }
        v.fp = f;
        v.size = sz;
        v.start = 0;
        vols.push_back(v);
    }
    if (vols.size() == 0)
    {
        Close();
        return false;
    }
    {
        long start = 0;
        size_t i;
        for (i = 0; i < vols.size(); i++)
        {
            if (vols[i].size > 0x7FFFFFFFL - start)
            {
                Close();
                return false;
            }
            vols[i].start = start;
            start += vols[i].size;
        }
        totalSize = start;
    }
    pos = 0;
    curVol = 0;
    getBase = 0;
    getLen = 0;
    getStart = 0;
    rawSplit = true;
    return true;
}

bool ZipVolume::OpenPlain(const char* path)
{
    const char* dot;
    const char* ext;
    FILE* f;
    long sz;
    Vol v;

    Close();
    if (path == NULL || *path == '\0')
        return false;
    dot = ZipVolFindExt(path);
    ext = (dot != NULL) ? dot + 1 : path + strlen(path);
    if (stricmp(ext, "001") == 0)
        return OpenRawParts(path);

    f = fopen(path, "rb");
    if (f == NULL)
        return false;
    if (!ZipVolFileSize(f, &sz))
    {
        fclose(f);
        return false;
    }
    v.fp = f;
    v.size = sz;
    v.start = 0;
    vols.push_back(v);
    totalSize = sz;
    pos = 0;
    curVol = 0;
    getBase = 0;
    getLen = 0;
    getStart = 0;
    rawSplit = false;
    return true;
}

bool ZipVolume::Open(const char* path)
{
    char lastPath[1024];
    char base[1024];
    char suffix[32];
    char volName[1024];
    const char* dot;
    const char* ext;
    FILE* lastFile;
    long lastSize;
    ZipEndRecord endrec;
    unsigned char* tail;
    long tailSize;
    int disk;
    int i;
    long start;
    size_t plen;

    Close();
    if (path == NULL || *path == '\0')
        return false;

    plen = strlen(path);
    if (plen >= sizeof(lastPath))
        return false;
    memcpy(lastPath, path, plen + 1);
    dot = ZipVolFindExt(lastPath);
    ext = (dot != NULL) ? dot + 1 : lastPath + plen;

    /* 7-Zip split container: <name>.zip.001, <name>.zip.002, ... */
    if (stricmp(ext, "001") == 0)
        return OpenRawParts(path);

    /* Opening an earlier PKZIP volume (.z01, .z02, ...) resolves to the
       final .zip volume next to it. */
    if (ZipVolIsVolumeExt(ext))
    {
        size_t blen = (size_t)(dot - lastPath);
        if (blen + 5 >= sizeof(lastPath))
            return false;
        memcpy(lastPath, path, blen);
        memcpy(lastPath + blen, ".zip", 5);
        dot = ZipVolFindExt(lastPath);
    }

    lastFile = fopen(lastPath, "rb");
    if (lastFile == NULL)
        return false;
    if (!ZipVolFileSize(lastFile, &lastSize) || lastSize < 22)
    {
        fclose(lastFile);
        return false;
    }

    disk = 0;
    if (lastSize >= 22)
    {
        bool haveEnd = false;
        tailSize = lastSize > 66000 ? 66000 : lastSize;
        tail = new unsigned char[tailSize];
        if (tail != NULL)
        {
            if (fseek(lastFile, lastSize - tailSize, SEEK_SET) == 0 &&
                (long)fread(tail, 1, (size_t)tailSize, lastFile) == tailSize &&
                ParseEocdBuffer(tail, tailSize, &endrec))
                haveEnd = true;
            delete [] tail;
        }
        if (haveEnd)
        {
            disk = (int)endrec.thisDisk;
            if (disk >= ZIPVOL_MAX_VOLUMES || (int)endrec.cdDisk > disk)
            {
                fclose(lastFile);
                return false;
            }
        }
    }

    if (dot != NULL)
    {
        size_t blen = (size_t)(dot - lastPath);
        if (blen >= sizeof(base))
        {
            fclose(lastFile);
            return false;
        }
        memcpy(base, lastPath, blen);
        base[blen] = '\0';
    }
    else
    {
        if (strlen(lastPath) >= sizeof(base))
        {
            fclose(lastFile);
            return false;
        }
        strcpy(base, lastPath);
    }

    for (i = 0; i < disk; i++)
    {
        FILE* f;
        long sz;
        Vol v;
        int num = i + 1;
        if (!ZipVolZipSuffix(num, suffix, sizeof(suffix)) ||
            !ZipVolAppendName(base, suffix, volName, sizeof(volName)))
        {
            fclose(lastFile);
            Close();
            return false;
        }
        f = fopen(volName, "rb");
        if (f == NULL)
        {
            fclose(lastFile);
            Close();
            return false;
        }
        if (!ZipVolFileSize(f, &sz))
        {
            fclose(f);
            fclose(lastFile);
            Close();
            return false;
        }
        v.fp = f;
        v.size = sz;
        v.start = 0;
        vols.push_back(v);
    }

    {
        Vol v;
        v.fp = lastFile;
        v.size = lastSize;
        v.start = 0;
        vols.push_back(v);
    }

    start = 0;
    for (i = 0; i < (int)vols.size(); i++)
    {
        if (vols[i].size > 0x7FFFFFFFL - start)
        {
            Close();
            return false;
        }
        vols[i].start = start;
        start += vols[i].size;
    }
    totalSize = start;
    pos = 0;
    curVol = 0;
    getBase = 0;
    getLen = 0;
    getStart = 0;
    rawSplit = false;
    return true;
}

long ZipVolume::Translate(int disk, unsigned long offset) const
{
    __int64 s;
    if (disk < 0 || disk >= (int)vols.size())
        return -1;
    s = (__int64)vols[disk].start + (__int64)offset;
    if (s > 0x7FFFFFFF)
        return -1;
    return (long)s;
}

void ZipVolume::SyncVol()
{
    int n;
    n = (int)vols.size();
    if (n == 0)
    {
        curVol = 0;
        return;
    }
    if (curVol < 0)
        curVol = 0;
    if (curVol >= n)
        curVol = n - 1;
    while (curVol > 0 && pos < vols[curVol].start)
        curVol--;
    while (curVol + 1 < n &&
           pos >= vols[curVol].start + vols[curVol].size)
        curVol++;
}

size_t ZipVolume::RawRead(void* buf, size_t n)
{
    unsigned char* dst;
    size_t got;
    int nvols;
    dst = (unsigned char*)buf;
    got = 0;
    nvols = (int)vols.size();
    if (nvols == 0)
        return 0;
    while (n > 0 && pos < totalSize)
    {
        const Vol* v;
        long local;
        long avail;
        size_t want;
        size_t r;
        SyncVol();
        if (curVol < 0 || curVol >= nvols)
            break;
        v = &vols[curVol];
        if (pos < v->start)
            break;
        local = pos - v->start;
        if (local >= v->size)
        {
            if (curVol + 1 >= nvols)
                break;
            curVol++;
            continue;
        }
        avail = v->size - local;
        want = n;
        if ((unsigned long)want > (unsigned long)avail)
            want = (size_t)avail;
        if (fseek(v->fp, local, SEEK_SET) != 0)
            break;
        r = fread(dst, 1, want, v->fp);
        if (r == 0)
            break;
        dst += r;
        got += r;
        pos += (long)r;
        n -= r;
    }
    return got;
}

size_t ZipVolume::Read(void* buf, size_t n)
{
    getLen = 0;
    getStart = 0;
    return RawRead(buf, n);
}

int ZipVolume::GetChar()
{
    int c;
    if (getLen > 0 && getStart < getLen && getBase + getStart == pos)
    {
        c = (int)getBuf[getStart++];
        pos++;
        return c;
    }
    if (pos < 0 || pos >= totalSize)
    {
        getLen = 0;
        return EOF;
    }
    {
        long save = pos;
        size_t want = (size_t)(totalSize - save);
        int got;
        if (want > sizeof(getBuf))
            want = sizeof(getBuf);
        getLen = 0;
        getStart = 0;
        got = (int)RawRead(getBuf, want);
        pos = save;
        getBase = save;
        getLen = got;
        if (got <= 0)
            return EOF;
        getStart = 0;
        c = (int)getBuf[getStart++];
        pos++;
        return c;
    }
}

bool ZipVolume::Seek(long offset, int whence)
{
    __int64 base;
    __int64 np;
    if (whence == SEEK_SET)
        base = 0;
    else if (whence == SEEK_CUR)
        base = pos;
    else if (whence == SEEK_END)
        base = totalSize;
    else
        return false;
    np = base + (__int64)offset;
    if (np < 0 || np > 0x7FFFFFFF)
        return false;
    pos = (long)np;
    getLen = 0;
    getStart = 0;
    return true;
}

bool ZipVolume::ReadEndRecord(ZipEndRecord* out)
{
    long save;
    long tailSize;
    unsigned char* tail;
    long got;
    bool ok;
    if (out == NULL || totalSize < 22)
        return false;
    save = pos;
    tailSize = totalSize > 66000 ? 66000 : totalSize;
    tail = new unsigned char[tailSize];
    if (tail == NULL)
        return false;
    ok = false;
    if (Seek(totalSize - tailSize, SEEK_SET))
    {
        got = (long)Read(tail, (size_t)tailSize);
        if (got > 0)
            ok = ParseEocdBuffer(tail, got, out);
    }
    delete [] tail;
    Seek(save, SEEK_SET);
    return ok;
}
