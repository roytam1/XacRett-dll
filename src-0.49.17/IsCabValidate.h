#ifndef IS_CAB_VALIDATE_H
#define IS_CAB_VALIDATE_H

#include <string.h>

static unsigned long isCabRd32( const unsigned char* p )
{
    return (unsigned long)p[0] | ((unsigned long)p[1]<<8) |
           ((unsigned long)p[2]<<16) | ((unsigned long)p[3]<<24);
}

static unsigned int isCabRd16( const unsigned char* p )
{
    return (unsigned int)p[0] | ((unsigned int)p[1]<<8);
}

static bool isCabStringFits( const unsigned char* p, unsigned long size )
{
    return p && size && memchr( p, 0, size ) != NULL;
}

static bool IsCabMakePath( char* out, int cap, const char* dir, const char* file )
{
    int dl = (int)strlen( dir );
    int fl = (int)strlen( file );
    if( !out || cap <= 0 || !dir || !file ) return false;
    if( dl + fl + 2 > cap ) return false;
    if( dl )
    {
        memcpy( out, dir, dl );
        out[dl] = '\\';
        memcpy( out+dl+1, file, fl+1 );
    }
    else
        memcpy( out, file, fl+1 );
    return true;
}

// Validate every directory/file-record/name offset before the legacy parser
// dereferences it.  IS5 records are 42 bytes behind a DWORD offset list;
// IS6 records are contiguous 87-byte structures.
static bool IsCabValidateDft( const unsigned char* dft, unsigned long cbDft,
                              unsigned long cDirs, unsigned long cFiles,
                              unsigned long ofsFilesDft, bool is6 )
{
    unsigned long i;
    if( !dft || cbDft < 4 || cbDft > 64UL*1024UL*1024UL ) return false;
    if( cDirs > 65535UL || cFiles > 1000000UL ) return false;
    if( cDirs > cbDft/4 ) return false;
    for( i=0; i<cDirs; i++ )
    {
        unsigned long off = isCabRd32( dft+4*i );
        if( off >= cbDft || !isCabStringFits( dft+off, cbDft-off ) ) return false;
    }
    if( is6 )
    {
        const unsigned long recSize = 87;
        if( ofsFilesDft > cbDft || cFiles > (cbDft-ofsFilesDft)/recSize ) return false;
        for( i=0; i<cFiles; i++ )
        {
            const unsigned char* r = dft+ofsFilesDft+i*recSize;
            unsigned long no = isCabRd32( r+58 );
            unsigned int di = isCabRd16( r+62 );
            if( di >= cDirs || no >= cbDft || !isCabStringFits( dft+no, cbDft-no ) )
                return false;
        }
    }
    else
    {
        const unsigned long recSize = 42;
        if( ofsFilesDft > cbDft || cFiles > (cbDft-ofsFilesDft)/4 ) return false;
        for( i=0; i<cFiles; i++ )
        {
            unsigned long fo = isCabRd32( dft+ofsFilesDft+4*i );
            const unsigned char* r;
            unsigned long no;
            unsigned long di;
            if( fo > cbDft || recSize > cbDft-fo ) return false;
            r = dft+fo;
            no = isCabRd32( r );
            di = isCabRd32( r+4 );
            if( di >= cDirs || no >= cbDft || !isCabStringFits( dft+no, cbDft-no ) )
                return false;
        }
    }
    return true;
}

#endif
