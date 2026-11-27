#ifndef AFX_OPENSIT_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F3__INCLUDED_
#define AFX_OPENSIT_H__7A1F3C9E_2B48_4D5A_8E1D_5F6A7B8F3__INCLUDED_

#include "OpenArchive.h"

class COpenSit : public COpenArchive
{
public:
	COpenSit() : COpenArchive() {};
	bool FindFirst(INDIVIDUALINFO *lpSubInfo);
	bool FindNext(INDIVIDUALINFO *lpSubInfo);
private:
	int idx;
};

#endif
