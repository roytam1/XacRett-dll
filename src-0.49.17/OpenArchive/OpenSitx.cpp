#include "stdafx.h"
#include "OpenSitx.h"

static const char *sitx_mode( const SitxStream *st )
{
    if( !st ) return "stored";
    switch( st->compression )
    {
    case 0: return "ppmd";
    case 1: return "cyanide";
    case 2: return "dark";
    case 3: return "deflate";
    case 4: return "blend";
    case 5: return "rc4";
    case 6: return "iron";
    default: return st->compression==-1 ? "stored" : "?";
    }
}

bool COpenSitx::OpenArchive( LPCSTR fname )
{
    if( !COpenArchive::OpenArchive(fname) ) return false;
    if( !SitxOpen(fname,&arc,NULL) )
    {
        COpenArchive::CloseArchive();
        return false;
    }
    idx=-1; started=false;
    return true;
}

bool COpenSitx::CloseArchive()
{
    SitxClose(&arc);
    idx=-1; started=false;
    return COpenArchive::CloseArchive();
}

bool COpenSitx::FindFirst( INDIVIDUALINFO *info )
{
    idx=-1; started=true;
    return FindNext(info);
}

bool COpenSitx::FindNext( INDIVIDUALINFO *info )
{
    if( !started ) return false;
    while( idx+1<arc.count )
    {
        SitxEntry *e=&arc.entries[++idx];
        char name[MAX_PATH];
        const SitxStream *st=e->stream>=0 ? &arc.streams[e->stream] : NULL;
        FILETIME ft, lt;
        if( !SitxEntryNameAnsi(e,name,sizeof(name)) ) continue;
        lstrcpyn(info->szFileName,name,FNAME_MAX32+1);
        info->dwOriginalSize=e->size;
        info->dwCompressedSize=e->compressed_size;
        info->dwCRC=0; /* the stored CRC covers the whole solid stream */
        info->uFlag=0;
        info->uOSType=0;
        lstrcpy(info->szAttribute,"----W");
        info->szAttribute[0]='A';
        if( e->directory ) info->szAttribute[1]='D';
        lstrcpy(info->szMode,sitx_mode(st));
        info->wDate=0;
        info->wTime=0;
        if( e->has_mtime )
        {
            ft.dwLowDateTime=(DWORD)(e->mtime&0xffffffffu);
            ft.dwHighDateTime=(DWORD)(e->mtime>>32);
            if( FileTimeToLocalFileTime(&ft,&lt) &&
                FileTimeToDosDateTime(&lt,&info->wDate,&info->wTime) )
            {
                /* converted */
            }
        }
        if( e->size && e->compressed_size )
            info->wRatio=(WORD)((double)e->compressed_size*1000/e->size);
        return true;
    }
    idx=arc.count;
    return false;
}
