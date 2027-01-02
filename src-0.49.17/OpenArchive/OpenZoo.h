#ifndef AFX_OPENZOO_H__8AABAD86_FD1C_4CD7_884F_D803CA349B5F__INCLUDED_
#define AFX_OPENZOO_H__8AABAD86_FD1C_4CD7_884F_D803CA349B5F__INCLUDED_

#include "OpenArchive.h"
#include "../ZooFormat.h"

class COpenZoo : public COpenArchive
{
public: //-- COpenArchive 共通インターフェイス -----------
	COpenZoo() : COpenArchive( )
	{
		COpenZoo::fp = NULL;
		m_fileSize = -1;
		m_dirPos = 0;
		m_atEnd = true;
		memset(&m_hdr,0,sizeof(m_hdr));
	}
	bool FindFirst(INDIVIDUALINFO *lpSubInfo);
	bool FindNext(INDIVIDUALINFO *lpSubInfo);
private:
	long m_fileSize;
	long m_dirPos;
	bool m_atEnd;
	ZooFmtHeader m_hdr;
};

#endif
