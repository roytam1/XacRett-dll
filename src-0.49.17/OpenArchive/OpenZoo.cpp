#include "stdafx.h"
#include "OpenZoo.h"
#include "../ZooFormat.h"

bool COpenZoo::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	m_atEnd = false;
	m_dirPos = 0;
	m_fileSize = ZooFmtFileSize(COpenZoo::fp);
	if( m_fileSize < 0 )
		return false;
	if( !ZooFmtReadHeader(COpenZoo::fp,m_fileSize,&m_hdr) )
		return false;
	m_dirPos = m_hdr.zoo_start;
	return FindNext(lpSubInfo);
}

bool COpenZoo::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	if( m_atEnd )
		return false;
	for( ;; )
	{
		ZooFmtEntry e;
		if( !ZooFmtReadEntry(COpenZoo::fp,m_dirPos,m_fileSize,&e) ||
		    e.zoo_tag != ZF_ZOO_TAG )
			{ m_atEnd = true; return false; }
		if( e.next == 0 )
			{ m_atEnd = true; return false; }
		long nextPos = e.next;
		if( nextPos <= m_dirPos ||
		    (unsigned long)nextPos >= (unsigned long)m_fileSize )
			{ m_atEnd = true; return false; }
		m_dirPos = nextPos;
		if( e.deleted )
			continue;

		lpSubInfo->dwCompressedSize = e.size_now;
		lpSubInfo->dwCRC = e.file_crc;
		lpSubInfo->dwOriginalSize = e.org_size;
		lpSubInfo->uOSType = 0;
		lpSubInfo->uFlag = 0;
		lstrcpy(lpSubInfo->szAttribute,"A---W");
		if( e.packing_method == 0 )
			lstrcpy(lpSubInfo->szMode,"stored");
		else if( e.packing_method == 1 )
			lstrcpy(lpSubInfo->szMode,"LZW");
		else if( e.packing_method == 2 )
			lstrcpy(lpSubInfo->szMode,"LZH");
		else
			lstrcpy(lpSubInfo->szMode,"?");
		ZooFmtBuildName(&e,&m_hdr,1,lpSubInfo->szFileName,
		                sizeof(lpSubInfo->szFileName));
		lpSubInfo->wDate = e.date;
		lpSubInfo->wTime = e.time;
		lpSubInfo->wRatio = 0;
		if( lpSubInfo->dwOriginalSize > 0 && lpSubInfo->dwCompressedSize > 0 )
		{
			double tmp1 = (double)lpSubInfo->dwOriginalSize;
			double tmp2 = (double)lpSubInfo->dwCompressedSize;
			lpSubInfo->wRatio = (WORD)(tmp2 * 1000 / tmp1);
		}
		return true;
	}
}
