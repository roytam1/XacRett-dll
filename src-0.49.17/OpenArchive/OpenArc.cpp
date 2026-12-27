#include "stdafx.h"
#include "OpenArc.h"

static bool ArcOpenIsMeta( unsigned char m )
{
	return m==0x14 || m==0x15 || m==0x20;
}

static bool ArcOpenIsKnown( unsigned char m )
{
	return (m>=1 && m<=0x0b) || m==0x1e || ArcOpenIsMeta(m);
}

bool COpenArc::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	*path=0;
	pass=NULL;
	unsigned char* buf = COpenArc::common_buf;

	int hpos=0,length=fread( buf,1,XACR_BUFSIZE,COpenArc::fp);
	if( length==0 )
		return false;
	if( buf[0]!=0x1a )
	{
		if( -1==(hpos=SkipSfxStub( buf+1,length-1,1 )) )
			return false;
	}
	fseek( COpenArc::fp,hpos,SEEK_SET );
	return FindSub(lpSubInfo);
}

bool COpenArc::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	return FindSub(lpSubInfo);
}
bool COpenArc::FindSub(INDIVIDUALINFO *lpSubInfo)
{
	if(!ReadHeader())
		return false;

	unsigned long curpos = ftell(COpenArc::fp);
	unsigned long nextpos = curpos+hdr.csize;

	lpSubInfo->dwCompressedSize=hdr.csize;
	lpSubInfo->dwCRC=hdr.crc;
	lpSubInfo->dwOriginalSize=hdr.usize;
	lpSubInfo->wDate=hdr.date;
	lpSubInfo->wTime=hdr.time;

	double tmp1 = (double)lpSubInfo->dwOriginalSize;
	double tmp2 = (double)lpSubInfo->dwCompressedSize;
	if (lpSubInfo->dwOriginalSize > 0 && lpSubInfo->dwCompressedSize > 0){
		lpSubInfo->wRatio = (WORD)((tmp2 *1000 / tmp1));
	}

	lstrcpy(lpSubInfo->szFileName,hdr.name);
	switch(hdr.method){
	case 1:
	case 2: lstrcpy(lpSubInfo->szMode,"stored"); break;
	case 3: lstrcpy(lpSubInfo->szMode,"packed"); break;
	case 4: lstrcpy(lpSubInfo->szMode,"squeezd"); break;
	case 5:
	case 6:
	case 7: lstrcpy(lpSubInfo->szMode,"crunch"); break;
	case 8: lstrcpy(lpSubInfo->szMode,"dynamic"); break;
	case 9: lstrcpy(lpSubInfo->szMode,"squash"); break;
	case 10: lstrcpy(lpSubInfo->szMode,"crush"); break;
	case 11: lstrcpy(lpSubInfo->szMode,"distil"); break;
	default: lstrcpy(lpSubInfo->szMode,"?"); break;
	}
	fseek(COpenArc::fp,nextpos,SEEK_SET);
	return true;
}
int COpenArc::SkipSfxStub( const BYTE* dat,unsigned long siz,int curpos )
{
	for( int i=0; i<(signed)siz-29; i++ )
	{
		const BYTE* hdrbuf=dat+i;

		// Magic
		if( hdrbuf[0]!=0x1a )
			continue;

		// Method
		if( !ArcOpenIsKnown(hdrbuf[1]) )
			continue;

		// read filename
		if( !ArcOpenIsMeta(hdrbuf[1]) )
		{
			int j;
			for( j=2; j!=15; j++ )
				if( hdrbuf[j]==0 )
					break;
			if( j==15 || j==2 )
				continue;
		}

		unsigned long csize =
			(hdrbuf[15])|(hdrbuf[16]<<8)|
			(hdrbuf[17]<<16)|(hdrbuf[18]<<24);
		if( csize>0x7FFFFFFFUL )
			continue;
		fseek(COpenArc::fp,curpos+i+29+csize,SEEK_SET);
		if( fgetc(COpenArc::fp)!=0x1a )
			continue;

		// OK,header found.
		return curpos+i;
	}
	return -1;
}

bool COpenArc::ReadHeader()
{
	BYTE hdrbuf[29];

	for(;;)
	{
		// Magic & Method
		if( 2!=fread(hdrbuf,1,2,COpenArc::fp) )
			return false;
		if( hdrbuf[0]!=0x1a )
			return false;

		// end of arc
		if( hdrbuf[1]==0 )
			return false;
		// end of folder
		if( hdrbuf[1]==0x1f )
		{
			char *p,*pp,*ppp;
			for( p=path,pp=path,ppp=path; *p!=0; p=CharNext(p) )
				if( *p=='\\' )
					{ppp=pp;pp=p+1;}
			*ppp=0;
			continue;
		}
		// unknown method
		if( !ArcOpenIsKnown(hdrbuf[1]) )
			return false;

	// Other Data
		if( hdrbuf[1]==1 )
		{
			if( 23!=fread(hdrbuf+2,1,23,COpenArc::fp) )
				return false;
			hdrbuf[25]=hdrbuf[15],hdrbuf[26]=hdrbuf[16],
			hdrbuf[27]=hdrbuf[17],hdrbuf[28]=hdrbuf[18];
		}
		else
		{
			if( 27!=fread(hdrbuf+2,1,27,COpenArc::fp) )
				return false;
		}

		// read filename
		int j;
		for( j=2; j!=15; j++ )
			if( (hdr.name[j-2]=(char)hdrbuf[j])==0 )
				break;
		if( j==15 )
			return false;

		unsigned long csize = (hdrbuf[15]) | (hdrbuf[16]<<8) |
				(hdrbuf[17]<<16) | (hdrbuf[18]<<24);
		if( csize>0x7FFFFFFFUL )
			return false;

		// folder start
		if( hdrbuf[1]==0x1e )
		{
			strcat(path,hdr.name);
			strcat(path,"\\");
			if( csize && fseek(COpenArc::fp,csize,SEEK_CUR)!=0 )
				return false;
			continue;
		}

		// archive header / extended info / multi-volume header
		if( ArcOpenIsMeta(hdrbuf[1]) )
		{
			if( csize && fseek(COpenArc::fp,csize,SEEK_CUR)!=0 )
				return false;
			continue;
		}

		hdr.method= hdrbuf[1];
		hdr.csize = csize;
		hdr.date  = (hdrbuf[19]) | (hdrbuf[20]<<8);
		hdr.time  = (hdrbuf[21]) | (hdrbuf[22]<<8);
		hdr.crc   = (hdrbuf[23]) | (hdrbuf[24]<<8);
		hdr.usize = (hdrbuf[25]) | (hdrbuf[26]<<8) |
					(hdrbuf[27]<<16) | (hdrbuf[28]<<24);

		return true;
	}
}
