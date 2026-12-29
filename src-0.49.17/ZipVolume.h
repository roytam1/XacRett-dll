#ifndef AFX_ZIPVOLUME_H__6D4E77E1_2B9A_4D0C_9F4E_1A7B5C3D8E10__INCLUDED_
#define AFX_ZIPVOLUME_H__6D4E77E1_2B9A_4D0C_9F4E_1A7B5C3D8E10__INCLUDED_

#include <stdio.h>
#include <stddef.h>
#include <vector>

/* End of central directory fields (all values little-endian on disk). */
struct ZipEndRecord
{
    unsigned short thisDisk;
    unsigned short cdDisk;
    unsigned short entriesThis;
    unsigned short entriesTotal;
    unsigned long  cdSize;
    unsigned long  cdOffset;
    unsigned short commentLen;
};

/* A sequential reader over single-file or split archive volumes.
   Two layouts are handled:
     - PKZIP multi-volume ZIPs (.z01, .z02, ..., .zip), where offsets in
       the central directory and EOCD are disk-relative and translated
       with Translate();
     - 7-Zip split files (.001, .002, ...), which are raw consecutive
       chunks of one archive and therefore use absolute offsets.
   OpenPlain() is the same reader for a non-ZIP archive (used by the 7z
   provider) and only knows the .001 split layout plus single files. */
class ZipVolume
{
public:
    ZipVolume();
    ~ZipVolume();

    bool Open(const char* path);
    bool OpenPlain(const char* path);
    void Close();
    bool IsOpen() const { return vols.size() != 0; }

    int VolumeCount() const { return (int)vols.size(); }
    bool IsRawSplit() const { return rawSplit; }
    long Size() const { return totalSize; }
    long Tell() const { return pos; }
    bool Seek(long offset, int whence);
    size_t Read(void* buf, size_t n);
    int GetChar();

    long Translate(int disk, unsigned long offset) const;
    bool ReadEndRecord(ZipEndRecord* out);
    static bool ParseEocdBuffer(const unsigned char* buf, long len,
                                ZipEndRecord* out);

private:
    struct Vol
    {
        FILE* fp;
        long size;
        long start;
    };

    std::vector<Vol> vols;
    long totalSize;
    long pos;
    int curVol;
    unsigned char getBuf[8192];
    long getBase;
    int getLen;
    int getStart;

    bool rawSplit;
    bool OpenRawParts(const char* firstPath);
    void SyncVol();
    size_t RawRead(void* buf, size_t n);
};

#endif
