#include "stdafx.h"
#include "OpenBel.h"

bool COpenBel::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	// LongFileName取得
	WIN32_FIND_DATA find;
	HANDLE h = FindFirstFile( COpenBel::szArcFileName,&find );
	if( h==INVALID_HANDLE_VALUE )
	{
		return false;
	}
	FindClose( h );
	lstrcpy(lpSubInfo->szFileName,find.cFileName );
	{
		/* BEL stores the output extension in header bytes 5..7; listing
		   must report the extracted name (e.g. LICENCE.txt), not the
		   archive name with .bel.  Same rename rule as CBelTool::Extract. */
		int y, d;
		kiutil::pathSplit(find.cFileName, &y, &d);
		char* out = lpSubInfo->szFileName;
		int cap = (int)sizeof(lpSubInfo->szFileName);
		if (d < 0)
		{
			int n = lstrlen(out);
			if (n + 4 < cap)
			{
				out[n] = '.';
				out[n+1] = (char)COpenBel::common_buf[5];
				out[n+2] = (char)COpenBel::common_buf[6];
				out[n+3] = (char)COpenBel::common_buf[7];
				out[n+4] = '\0';
			}
		}
		else if (d + 4 < cap)
		{
			out[d+1] = (char)COpenBel::common_buf[5];
			out[d+2] = (char)COpenBel::common_buf[6];
			out[d+3] = (char)COpenBel::common_buf[7];
			out[d+4] = '\0';
		}
	}
	lpSubInfo->dwCRC = 0;

	lpSubInfo->dwCompressedSize = (DWORD)filelength(fileno(COpenBel::fp));
	//元のバイト数の計算
	lpSubInfo->dwOriginalSize = COpenBel::common_buf[0]+COpenBel::common_buf[1]*256+COpenBel::common_buf[2]*65536;
	lstrcpy(lpSubInfo->szAttribute ,"A--W-");//何か謎^^;
	lpSubInfo->wDate = 0;

	double tmp1 = (double)lpSubInfo->dwOriginalSize;
	double tmp2 = (double)lpSubInfo->dwCompressedSize;
	if (lpSubInfo->dwOriginalSize > 0 && lpSubInfo->dwCompressedSize > 0){
		lpSubInfo->wRatio = (WORD)((tmp2 *1000 / tmp1));
	}
	lstrcpy(lpSubInfo->szMode,"BEL");
	lpSubInfo->wTime = 0;

	return true;
}

bool COpenBel::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	return false;
}