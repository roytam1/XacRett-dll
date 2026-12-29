#include "stdafx.h"
#include "OpenZip.h"

bool COpenZip::OpenArchive(LPCSTR szFileName)
{
	if (zipvol.IsOpen())
		return false;
	if (!szFileName || !zipvol.Open(szFileName))
		return false;
	lstrcpy(szArcFileName, szFileName);
	if (COpenArchive::common_buf)
	{
		long total = zipvol.Size();
		long n = (total > (long)XACR_BUFSIZE) ? (long)XACR_BUFSIZE : total;
		if (n > 0)
		{
			long save = zipvol.Tell();
			zipvol.Seek(0, SEEK_SET);
			zipvol.Read(COpenArchive::common_buf, (size_t)n);
			zipvol.Seek(save, SEEK_SET);
		}
	}
	return true;
}

bool COpenZip::CloseArchive()
{
	zipvol.Close();
	return false;
}

bool COpenZip::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	cdhead.clear();
	zipvol.Seek(0, SEEK_SET);
	long offset=get_cdstructure_offset();
	if(offset)
		get_cdhead(offset);
	cur_cdhead_it=cdhead.begin();

	return Find_sub(lpSubInfo);
}

bool COpenZip::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	return Find_sub(lpSubInfo);
}
bool COpenZip::Find_sub(INDIVIDUALINFO *lpSubInfo)
{
	ZipLocalHeader hdr;

	if (!doHeader( &hdr,COpenArchive::common_buf ))
		return false;

	lstrcpy(lpSubInfo->szFileName,hdr.fnm);
	if (hdr.flg & 0x0800) { /* match extraction: show the converted name */
		char tmp[FNAME_MAX32 + 1];
		if (kiutil::utf8toAnsi(tmp, sizeof(tmp), lpSubInfo->szFileName))
			lstrcpy(lpSubInfo->szFileName, tmp);
	}
	switch(hdr.mhd){
	case Stored: lstrcpy(lpSubInfo->szMode,"stored"); break;
	case Shrunk: lstrcpy(lpSubInfo->szMode,"shrunk"); break;
	case Reduced1: lstrcpy(lpSubInfo->szMode,"reduce1"); break;
	case Reduced2: lstrcpy(lpSubInfo->szMode,"reduce2"); break;
	case Reduced3: lstrcpy(lpSubInfo->szMode,"reduce3"); break;
	case Reduced4: lstrcpy(lpSubInfo->szMode,"reduce4"); break;
	case Imploded: lstrcpy(lpSubInfo->szMode,"implod"); break;
	case Deflated: lstrcpy(lpSubInfo->szMode,"deflate"); break;
	case EnhDeflated: lstrcpy(lpSubInfo->szMode,"def64"); break;
	case DclImploded: lstrcpy(lpSubInfo->szMode,"dcl"); break;
	case BZip2: lstrcpy(lpSubInfo->szMode,"bzip2"); break;
	case Lzma: lstrcpy(lpSubInfo->szMode,"lzma"); break;
	case Aes:
		if( hdr.aesStrength==192 ) lstrcpy(lpSubInfo->szMode,"aes192");
		else if( hdr.aesStrength==256 ) lstrcpy(lpSubInfo->szMode,"aes256");
		else lstrcpy(lpSubInfo->szMode,"aes128");
		break;
	case Ppmd: lstrcpy(lpSubInfo->szMode,"ppmd"); break;
	case Bwt: lstrcpy(lpSubInfo->szMode,"bwt"); break;
	case Zstd: lstrcpy(lpSubInfo->szMode,"zstd"); break;
	case Brotli: lstrcpy(lpSubInfo->szMode,"brotli"); break;
	case Xz: lstrcpy(lpSubInfo->szMode,"xz"); break;
	default: lstrcpy(lpSubInfo->szMode,"?"); break;
	}
	lpSubInfo->dwCRC = hdr.crc;
	lpSubInfo->dwCompressedSize = hdr.csz;
	lpSubInfo->dwOriginalSize = hdr.usz;

	if(cur_cdhead_it==cdhead.end())
		lstrcpy(lpSubInfo->szAttribute ,"A---W");
	else
	{
		ZipCDHeader h=*cur_cdhead_it;
		long cdLocal, cdOffset;
		cur_cdhead_it++;
		lstrcpy(lpSubInfo->szAttribute ,"----");
		if ((h.attributes_e) & 0x01)
			lpSubInfo->szAttribute[3] = 'R';
		else
			lpSubInfo->szAttribute[3] = 'W';
		if ((h.attributes_e) & 0x02)
			lpSubInfo->szAttribute[2] = 'H';
		if ((h.attributes_e) & 0x04)
			lpSubInfo->szAttribute[1] = 'S';
		/*if (HIWORD(h.attributes_e) & FILE_ATTRIBUTE_DIRECTORY)
			lpSubInfo->szAttribute[3] = 'D';*/
		if ((h.attributes_e) & 0x20)
			lpSubInfo->szAttribute[0] = 'A';
		/* Data descriptors: local sizes are zero; take real ones from central
		   only when the central entry provably belongs to this member
		   (leading-garbage/SFX with stale offsets must not inject garbage). */
		cdLocal = zipvol.Tell() - (long)(30 + hdr.fnl + hdr.exl);
		cdOffset = zipvol.Translate((int)h.disk_s, h.offset);
		if (hdr.csz == 0 && hdr.usz == 0 && (h.csz != 0 || h.usz != 0) &&
		    (h.flg & 8) && cdOffset == cdLocal) {
			hdr.csz = h.csz; hdr.usz = h.usz; hdr.crc = h.crc;
			lpSubInfo->dwCompressedSize = h.csz;
			lpSubInfo->dwOriginalSize = h.usz;
			lpSubInfo->dwCRC = h.crc;
		}
	}
	//next
	zipvol.Seek( (long)hdr.csz, SEEK_CUR );

	lpSubInfo->wDate = hdr.dat;

	double tmp1 = (double)lpSubInfo->dwOriginalSize;
	double tmp2 = (double)lpSubInfo->dwCompressedSize;
	if (lpSubInfo->dwOriginalSize > 0 && lpSubInfo->dwCompressedSize > 0){
		lpSubInfo->wRatio = (WORD)((tmp2 *1000 / tmp1));
	}

	lpSubInfo->wTime = hdr.tim;
	return true;
}
bool COpenZip::read_header( ZipLocalHeader* hdr,unsigned char* buf )
{
	bool del = (buf==NULL);
	if( buf==NULL ) buf = new unsigned char[65536];

	if( 26 != (int)zipvol.Read(buf,26) )
		{ if(del)delete [] buf; return false; }

	hdr->ver = ((buf[ 0])|(buf[ 1]<<8));
	hdr->flg = ((buf[ 2])|(buf[ 3]<<8));
	hdr->mhd = ((buf[ 4])|(buf[ 5]<<8));
	hdr->tim = ((buf[ 6])|(buf[ 7]<<8));
	hdr->dat = ((buf[ 8])|(buf[ 9]<<8));
	hdr->crc = ((buf[10])|(buf[11]<<8)|(buf[12]<<16)|(buf[13]<<24));
	hdr->csz = ((buf[14])|(buf[15]<<8)|(buf[16]<<16)|(buf[17]<<24));
	hdr->usz = ((buf[18])|(buf[19]<<8)|(buf[20]<<16)|(buf[21]<<24));
	hdr->fnl = ((buf[22])|(buf[23]<<8));
	hdr->exl = ((buf[24])|(buf[25]<<8));
	hdr->aesStrength = 0;
	hdr->aesMethod = 0;

	if( hdr->fnl!=(int)zipvol.Read(buf,hdr->fnl) )
		{ if(del)delete [] buf; return false; }

	int l = (hdr->fnl>MAX_PATH-1)?(MAX_PATH-1):(hdr->fnl);
	memcpy( hdr->fnm, buf, l );
	hdr->fnm[l]='\0';
	char* pp;
	for( pp=hdr->fnm; *pp!=0; pp++ );

	if( hdr->mhd==Tokenized || hdr->mhd==11 || (hdr->mhd>12 && hdr->mhd!=Lzma && hdr->mhd!=Aes && hdr->mhd!=Ppmd && hdr->mhd!=Bwt && hdr->mhd!=Xz && hdr->mhd!=Zstd && hdr->mhd!=Brotli) )
		{ if(del)delete [] buf; return false; }
	if( pp-hdr->fnm != l )
		{ if(del)delete [] buf; return false; }
	if( hdr->exl != (int)zipvol.Read(buf,hdr->exl) )
		{ if(del)delete [] buf; return false; }

	/* ZIP64: resolve 0xFFFFFFFF sizes from extra field 0x0001.
	   Only members fitting signed-long positioning are accepted;
	   anything else is refused (never hang on unbounded streams). */
	if ((hdr->usz == 0xFFFFFFFF || hdr->csz == 0xFFFFFFFF) && hdr->exl >= 4) {
		DWORD off = 0;
		while (off + 4 <= (DWORD)hdr->exl) {
			WORD tag = (WORD)(buf[off] | (buf[off+1] << 8));
			WORD sz = (WORD)(buf[off+2] | (buf[off+3] << 8));
			if (tag == 1 && off + 4 + (DWORD)sz <= (DWORD)hdr->exl) {
				DWORD epos = off + 4, end = off + 4 + (DWORD)sz;
				if (hdr->usz == 0xFFFFFFFF) {
					if (epos + 8 > end) { if(del)delete [] buf; return false; }
					DWORD lo = (DWORD)(buf[epos]|(buf[epos+1]<<8)|(buf[epos+2]<<16)|(buf[epos+3]<<24));
					DWORD hi = (DWORD)(buf[epos+4]|(buf[epos+5]<<8)|(buf[epos+6]<<16)|(buf[epos+7]<<24));
					if (hi != 0 || lo > 0x7FFFFFFF) { if(del)delete [] buf; return false; }
					hdr->usz = lo; epos += 8;
				}
				if (hdr->csz == 0xFFFFFFFF) {
					if (epos + 8 > end) { if(del)delete [] buf; return false; }
					DWORD lo = (DWORD)(buf[epos]|(buf[epos+1]<<8)|(buf[epos+2]<<16)|(buf[epos+3]<<24));
					DWORD hi = (DWORD)(buf[epos+4]|(buf[epos+5]<<8)|(buf[epos+6]<<16)|(buf[epos+7]<<24));
					if (hi != 0 || lo > 0x7FFFFFFF) { if(del)delete [] buf; return false; }
					hdr->csz = lo; epos += 8;
				}
				break;
			}
			off += 4 + (DWORD)sz;
		}
	}
	if (hdr->usz == 0xFFFFFFFF || hdr->csz == 0xFFFFFFFF ||
	    hdr->usz > 0x7FFFFFFF || hdr->csz > 0x7FFFFFFF)
		{ if(del)delete [] buf; return false; }

	/* WinZip AES: extra field 0x9901 carries strength + real method. */
	if( hdr->mhd==Aes && hdr->exl >= 4 )
	{
		DWORD off = 0;
		while( off + 4 <= (DWORD)hdr->exl )
		{
			WORD tag = (WORD)(buf[off] | (buf[off+1] << 8));
			WORD sz = (WORD)(buf[off+2] | (buf[off+3] << 8));
			if( tag==0x9901 && sz==7 && off+11 <= (DWORD)hdr->exl )
			{
				WORD aver = (WORD)(buf[off+4] | (buf[off+5] << 8));
				if( buf[off+6]=='A' && buf[off+7]=='E' &&
				    (aver==1 || aver==2) &&
				    buf[off+8]>=1 && buf[off+8]<=3 )
				{
					hdr->aesStrength = (WORD)(64 + 64*buf[off+8]);
					hdr->aesMethod = (WORD)(buf[off+9] | (buf[off+10] << 8));
				}
				break;
			}
			off += 4 + (DWORD)sz;
		}
		if( hdr->aesStrength==0 )
			{ if(del)delete [] buf; return false; }
	}

	if(del)
		delete [] buf;
	return true;
}

bool COpenZip::doHeader( ZipLocalHeader* hdr,unsigned char* buf )
{
	int c, stage=0;
	while( EOF != (c=zipvol.GetChar()) )
	{
			 if( c=='P'              ) stage++;
		else if( c=='K' &&  stage==1 ) stage++;
		else if( c==0x03 && stage==2 ) stage++;
		else if( c==0x04 && stage==3 )
		{
			stage++;
			long x=zipvol.Tell();
			if( read_header( hdr,buf ) )
				return true;
			zipvol.Seek( x,SEEK_SET );
		}
		else stage=0;
	}

	return false;
}
long  COpenZip::get_cdstructure_offset()
{
	long offset=0;
	long now=zipvol.Tell();
	ZipEndRecord e;
	if( zipvol.ReadEndRecord(&e) )
	{
		offset = zipvol.Translate((int)e.cdDisk, e.cdOffset);
		if( offset < 0 ) offset = 0;
		zipvol.Seek(now,SEEK_SET);
		return offset;
	}
	unsigned char* buf=COpenArchive::common_buf;

	long    size = zipvol.Size();
	if( size>XACR_BUFSIZE ) size=XACR_BUFSIZE-1;
	else size=size-1;
	if( buf && size>0 )
	{
		zipvol.Seek(0,SEEK_SET);
		zipvol.Read(buf,size);
	}
	ZipEndCDHeader h;
	for(;size;size--)
	{
		if(buf[size]==0x06) size--;
		else continue;
		if(buf[size]==0x05) size--;
		else continue;
		if(buf[size]==0x4B) size--;
		else continue;
		if(buf[size]==0x50) size;//End of central dir recordÇæÇÊÅOÅO
		else continue;
		::memcpy(&h,&buf[size],sizeof(ZipEndCDHeader));
		offset=zipvol.Translate((int)h.nodw,h.offset);
		if(offset<0) offset=0;
		break;
	}
	if(size==0)//ë∂ç›ÇµÇ»Ç¢
	{
		zipvol.Seek(now,SEEK_SET);
		return 0;
	}
	//èIóπèàóù
	zipvol.Seek(now,SEEK_SET);
	return offset;
}
void COpenZip::get_cdhead(long offset)
{
	long now=zipvol.Tell();
	ZipCDHeader h;
	while(zipvol.Seek(offset,SEEK_SET))
	{
		memset(&h,0,sizeof(ZipCDHeader));
		if( (long)zipvol.Read(&h,sizeof(ZipCDHeader))!=(long)sizeof(ZipCDHeader) )
			break;
		offset+=(long)sizeof(ZipCDHeader)+h.fnl+h.exl+h.fcl;
		if(h.sig[0]==0x50 && h.sig[1]==0x4b && h.sig[2]==0x05 && h.sig[3]==0x06)
			break;
		cdhead.push_back(h);
	}
	//èIóπèàóù
	zipvol.Seek(now,SEEK_SET);
}