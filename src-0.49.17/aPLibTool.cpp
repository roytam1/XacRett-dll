#include "stdafx.h"
#include "aPLibTool.h"
#include "zlib/zlib.h"

//Interface.
bool CaPLibTool::Check( const char* fname, unsigned long fsize ){
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize>XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
	unsigned long hsize;
//--------------------------------------------------------------------//

	if (!( siz>=24 && hdr[0]==0x41 &&
				hdr[1]==0x50 && hdr[2]==0x33 &&
				hdr[3]==0x32))
		return false;
	hsize = (unsigned long)hdr[4]
		| ((unsigned long)hdr[5] << 8)
		| ((unsigned long)hdr[6] << 16)
		| ((unsigned long)hdr[7] << 24);
	return hsize >= 24 && hsize <= fsize;
}

bool CaPLibTool::Extract( const char* packedname, const char* ddir ){
	char szOutFile[MAX_PATH];
	kiutil::getOriginalName( szOutFile,packedname,
		!strcmp(kiutil::pathExt(packedname),"apk") ? NULL : "unapk" );
	if (m_Endflg) return true;//追加 By Bonty
	//ワイルドカード処理
	if (!CheckStr(szOutFile))//追加 By Bonty
		return true;
	kiutil::pathMake(szOutFile);

	APKHEAD hdr;
	FILE* in=fopen(packedname,"rb");
	if(!in) return false;
	if(fseek(in,0,SEEK_END)!=0)
	{
		fclose(in);
		return false;
	}
	long filelen=ftell(in);
	if(filelen < (long)sizeof(APKHEAD) || fseek(in,0,SEEK_SET)!=0)
	{
		fclose(in);
		return false;
	}
	if(fread(&hdr,sizeof(APKHEAD),1,in)!=1)
	{
		fclose(in);
		return false;
	}
	//一応チェック
	if(!(hdr.sig[0]==0x41 &&
				hdr.sig[1]==0x50 && hdr.sig[2]==0x33 &&
				hdr.sig[3]==0x32) ||
		hdr.ver < sizeof(APKHEAD) ||
		(unsigned long)filelen < (unsigned long)hdr.ver ||
		hdr.d > ((unsigned long)filelen - (unsigned long)hdr.ver) ||
		hdr.o_size == 0)
	{
		fclose(in);
		return false;
	}
	unsigned int srclen=hdr.d;
	unsigned int dstlen=hdr.o_size;
	unsigned char* source=(unsigned char*)malloc(srclen ? srclen : 1);
	if(!source)
	{
		fclose(in);
		return false;
	}
	if(fseek(in,(long)hdr.ver,SEEK_SET)!=0 ||
		(srclen != 0 && fread(source,1,srclen,in)!=srclen))
	{
		fclose(in);
		free(source);
		return false;
	}
	fclose(in);
	if((DWORD)crc32(0L,(const Bytef*)source,(uInt)srclen)!=hdr.d2)
	{
		free(source);
		return false;
	}
	unsigned char* destination=(unsigned char*)malloc(dstlen);
	if(!destination)
	{
		free(source);
		return false;
	}
	unsigned int ret=aP_depack_safe(source,srclen,destination,dstlen);
	if(ret != dstlen ||
		(DWORD)crc32(0L,(const Bytef*)destination,(uInt)dstlen)!=hdr.crc)
	{
		free(destination);
		free(source);
		return false;
	}
	free(source);
	FILE* out=fopen(szOutFile,"wb");
	if(!out)
	{
		free(destination);
		return false;
	}
	bool ok=(fwrite(destination,1,dstlen,out)==dstlen);
	if(fclose(out)!=0) ok=false;
	free(destination);
	if(!ok) DeleteFile(szOutFile);
	return ok;
}
#define AP_SGETBIT(result) do { \
    unsigned int ap_cf_ = tag >> 7; \
    tag = (tag << 1) & 0xFFu; \
    if (tag == 0) { \
        unsigned int ap_b_; \
        if (src_rem == 0u) { \
            return (unsigned int)APLIB_ERROR; \
        } \
        --src_rem; \
        ap_b_ = *src++; \
        tag = (2u * ap_b_ + 1u) & 0xFFu; \
        ap_cf_ = ap_b_ >> 7; \
    } \
    (result) = ap_cf_; \
} while (0)

#define AP_SGAMMA(result) do { \
    unsigned int ap_gv_ = 1u; \
    unsigned int ap_gb_; \
    for (;;) { \
        AP_SGETBIT(ap_gb_); \
        if (ap_gv_ & 0x80000000u) { \
            return (unsigned int)APLIB_ERROR; \
        } \
        ap_gv_ = (ap_gv_ << 1) + ap_gb_; \
        AP_SGETBIT(ap_gb_); \
        if (!ap_gb_) { \
            break; \
        } \
    } \
    (result) = ap_gv_; \
} while (0)

#define AP_COPY_MATCH(dstptr, offset, length) do { \
    unsigned char *ap_cd_ = (dstptr); \
    unsigned int ap_co_ = (offset); \
    unsigned int ap_cl_ = (length); \
    if (ap_co_ >= 16u) { \
        while (ap_cl_ >= 16u) { \
            const unsigned char *ap_cs_ = ap_cd_ - ap_co_; \
            *(unsigned int *)(void *)(ap_cd_ + 0) = *(const unsigned int *)(const void *)(ap_cs_ + 0); \
            *(unsigned int *)(void *)(ap_cd_ + 4) = *(const unsigned int *)(const void *)(ap_cs_ + 4); \
            *(unsigned int *)(void *)(ap_cd_ + 8) = *(const unsigned int *)(const void *)(ap_cs_ + 8); \
            *(unsigned int *)(void *)(ap_cd_ + 12) = *(const unsigned int *)(const void *)(ap_cs_ + 12); \
            ap_cd_ += 16u; \
            ap_cl_ -= 16u; \
        } \
        while (ap_cl_ >= 4u) { \
            *(unsigned int *)(void *)ap_cd_ = *(const unsigned int *)(const void *)(ap_cd_ - ap_co_); \
            ap_cd_ += 4u; \
            ap_cl_ -= 4u; \
        } \
    } else if (ap_co_ >= 8u) { \
        while (ap_cl_ >= 8u) { \
            const unsigned char *ap_cs_ = ap_cd_ - ap_co_; \
            *(unsigned int *)(void *)(ap_cd_ + 0) = *(const unsigned int *)(const void *)(ap_cs_ + 0); \
            *(unsigned int *)(void *)(ap_cd_ + 4) = *(const unsigned int *)(const void *)(ap_cs_ + 4); \
            ap_cd_ += 8u; \
            ap_cl_ -= 8u; \
        } \
        while (ap_cl_ >= 4u) { \
            *(unsigned int *)(void *)ap_cd_ = *(const unsigned int *)(const void *)(ap_cd_ - ap_co_); \
            ap_cd_ += 4u; \
            ap_cl_ -= 4u; \
        } \
    } else if (ap_co_ >= 4u) { \
        while (ap_cl_ >= 4u) { \
            *(unsigned int *)(void *)ap_cd_ = *(const unsigned int *)(const void *)(ap_cd_ - ap_co_); \
            ap_cd_ += 4u; \
            ap_cl_ -= 4u; \
        } \
    } \
    while (ap_cl_ != 0u) { \
        *ap_cd_ = *(ap_cd_ - ap_co_); \
        ++ap_cd_; \
        --ap_cl_; \
    } \
    (dstptr) = ap_cd_; \
} while (0)

unsigned int CaPLibTool::aP_depack_safe(const void *source,
                            unsigned int srclen,
                            void *destination,
                            unsigned int dstlen)
{
    const unsigned char *src = (const unsigned char *)source;
    unsigned char *dst = (unsigned char *)destination;
    unsigned int src_rem = srclen;
    unsigned int dst_rem = dstlen;
    unsigned int tag = 0u;
    unsigned int last = 0u;
    unsigned int last_off = 0xFFFFFFFFu;
    unsigned int bit;
    unsigned int value;

    if (source == (const void *)0 || destination == (void *)0)
        return (unsigned int)APLIB_ERROR;

    for (;;)
    {
        if (src_rem == 0u)
            return (unsigned int)APLIB_ERROR;
        --src_rem;
        if (dst_rem == 0u)
            return (unsigned int)APLIB_ERROR;
        --dst_rem;
        *dst++ = *src++;
        last = 2u;

        for (;;)
        {
            AP_SGETBIT(bit);
            if (!bit)
                break;

            AP_SGETBIT(bit);
            if (!bit)
            {
                AP_SGAMMA(value);
                {
                    unsigned int diff = value - last;
                    last = 1u;
                    if (diff != 0u)
                    {
                        unsigned int off_hi = diff - 1u;
                        unsigned int offset;
                        unsigned int length;
                        if (off_hi & 0xFF000000u)
                            return (unsigned int)APLIB_ERROR;
                        if (src_rem == 0u)
                            return (unsigned int)APLIB_ERROR;
                        --src_rem;
                        offset = (off_hi << 8) | (unsigned int)*src++;
                        if (offset == 0u)
                            return (unsigned int)APLIB_ERROR;
                        last_off = offset;
                        AP_SGAMMA(length);
                        if (offset < 0x80u)
                            length += 2u;
                        else if (offset >= 0x7D00u)
                            length += 2u;
                        else if (offset >= 0x500u)
                            length += 1u;
                        if (offset > (unsigned int)(dst - (unsigned char *)destination))
                            return (unsigned int)APLIB_ERROR;
                        if (dst_rem < length)
                            return (unsigned int)APLIB_ERROR;
                        dst_rem -= length;
                        AP_COPY_MATCH(dst, offset, length);
                        continue;
                    }
                    else
                    {
                        unsigned int length;
                        AP_SGAMMA(length);
                        if (last_off > (unsigned int)(dst - (unsigned char *)destination))
                            return (unsigned int)APLIB_ERROR;
                        if (dst_rem < length)
                            return (unsigned int)APLIB_ERROR;
                        dst_rem -= length;
                        AP_COPY_MATCH(dst, last_off, length);
                        continue;
                    }
                }
            }
            else
            {
                AP_SGETBIT(bit);
                if (bit)
                {
                    unsigned int val = 0;
                    unsigned int k;
                    unsigned char out;
                    for (k = 0; k < 4u; ++k)
                    {
                        unsigned int bb;
                        AP_SGETBIT(bb);
                        val = (val << 1) + bb;
                    }
                    if (val != 0u)
                    {
                        if (val > (unsigned int)(dst - (unsigned char *)destination))
                            return (unsigned int)APLIB_ERROR;
                        out = *(dst - val);
                    }
                    else
                        out = 0u;
                    if (dst_rem == 0u)
                        return (unsigned int)APLIB_ERROR;
                    --dst_rem;
                    *dst++ = out;
                    last = 2u;
                }
                else
                {
                    unsigned int b;
                    unsigned int offset;
                    unsigned int length;
                    if (src_rem == 0u)
                        return (unsigned int)APLIB_ERROR;
                    --src_rem;
                    b = (unsigned int)*src++;
                    offset = b >> 1;
                    if (offset == 0u)
                        return (unsigned int)(dst - (unsigned char *)destination);
                    last_off = offset;
                    length = 2u + (b & 1u);
                    if (offset > (unsigned int)(dst - (unsigned char *)destination))
                        return (unsigned int)APLIB_ERROR;
                    if (dst_rem < length)
                        return (unsigned int)APLIB_ERROR;
                    dst_rem -= length;
                    AP_COPY_MATCH(dst, offset, length);
                    last = 1u;
                }
            }
        }
    }
}

#undef AP_SGETBIT
#undef AP_SGAMMA
#undef AP_COPY_MATCH
