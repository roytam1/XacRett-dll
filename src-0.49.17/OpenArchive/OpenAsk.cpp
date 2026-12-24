#include "stdafx.h"
#include "OpenAsk.h"
#include "../AskFormat.h"

bool COpenAsk::FindFirst(INDIVIDUALINFO *lpSubInfo)
{
	m_info.clear();
	LPCSTR ext=kiutil::pathExt(szArcFileName);
	INDIVIDUALINFO info={0};
	lstrcpy(info.szMode,"stored");
	if( 0==stricmp( ext,"ask" ) )
	{
		// LongFileName取得
		WIN32_FIND_DATA find;
		HANDLE h = FindFirstFile( szArcFileName,&find );
		if( h==INVALID_HANDLE_VALUE )
			return false;
		FindClose( h );
		kiutil::getOriginalName( info.szFileName,find.cFileName,"org");
		info.dwCompressedSize = (DWORD)filelength(fileno(fp));
		lstrcpy(info.szAttribute ,"A--W-");//何か謎^^;
		m_info.push_back(info);
	}else if( 0==stricmp( ext,"apk" ) )
	{
		unsigned long int file_length;
		unsigned char *root;
		ASK_APK_ENTRY *entries;
		unsigned int count,i;
		long flen;

		/*ファイルのサイズを得る*/
		flen = filelength(fileno(fp));
		if( flen<1 || (unsigned long)flen>ASK_MAX_ARCHIVE_SIZE )
			return false;
		file_length = (unsigned long)flen;

		if((root = (unsigned char*)malloc(file_length))==NULL){
			return false;
		}

		if( fread(root,1,file_length,fp)!=file_length ){
			free(root);
			fclose(fp);
			fp=NULL;
			return false;
		}
		fclose(fp);
		fp=NULL;

		entries = (ASK_APK_ENTRY*)malloc(sizeof(ASK_APK_ENTRY)*256);
		if( entries==NULL ){
			free(root);
			return false;
		}
		if( !AskApkParseDirectory(root,file_length,file_length,entries,&count,NULL) ){
			free(entries);
			free(root);
			return false;
		}
		for(i=0;i<count;i++)
		{
			lstrcpy(info.szFileName,entries[i].name);
			info.dwCompressedSize = entries[i].size;
				lstrcpy(info.szAttribute ,"A--W-");//何か謎^^;
			m_info.push_back(info);
		}
		free(entries);
		free(root);
	}else
		return false;

	m_cur_info=m_info.begin();
	return FindNext(lpSubInfo);
}

bool COpenAsk::FindNext(INDIVIDUALINFO *lpSubInfo)
{
	if(m_cur_info==m_info.end())
		return false;
	memcpy(lpSubInfo,&(*m_cur_info),sizeof(INDIVIDUALINFO));
	m_cur_info++;
	return true;
}