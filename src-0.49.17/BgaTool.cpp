
#include "stdafx.h"
#include "zlib/zlib.h"
#include "libbzip2/bzlib.h"
#include "BgaTool.h"

static bool BgaSigOk( const unsigned char* p )
{
	return (p[4]=='G' && p[5]=='Z' && p[6]=='I' && p[7]=='P') ||
	       (p[4]=='B' && p[5]=='Z' && p[6]=='2' && p[7]=='\0');
}

static bool BgaHeaderValid( const unsigned char* p, unsigned long avail )
{
	if( avail < 28 || !BgaSigOk(p) )
		return false;
	unsigned long plen = p[24]+((unsigned long)p[25]<<8);
	unsigned long nlen = p[26]+((unsigned long)p[27]<<8);
	if( plen > 0x104 || nlen > 0x104 )
		return false;
	unsigned long total = 28 + plen + nlen;
	if( total > avail )
		return false;
	unsigned long stored = (unsigned long)p[0] + ((unsigned long)p[1]<<8) +
	                       ((unsigned long)p[2]<<16) + ((unsigned long)p[3]<<24);
	int sum = 0;
	for( unsigned long i=4; i<total; i++ )
		sum += (char)p[i];
	return stored == (unsigned long)sum;
}

static void BgaSanitizeName( const char* in, char* out, size_t outSize )
{
	char tmp[2048];
	size_t len = 0;
	size_t i, j, o = 0;
	if( outSize == 0 )
		return;
	out[0] = '\0';
	if( !in )
		return;

	for( i=0; in[i] && len+1 < sizeof(tmp); )
	{
		if( IsDBCSLeadByte((BYTE)in[i]) && in[i+1] )
		{
			if( len+2 >= sizeof(tmp) )
				break;
			tmp[len++] = in[i++];
			tmp[len++] = in[i++];
		}
		else
		{
			char c = in[i++];
			if( c == '\\' )
				c = '/';
			tmp[len++] = c;
		}
	}
	tmp[len] = '\0';

	if( len >= 2 && tmp[1] == ':' )
		tmp[1] = '_';

	i = 0;
	while( tmp[i] == '/' || tmp[i] == '\\' )
		++i;
	while( i <= len )
	{
		size_t start = i;
		while( i < len && tmp[i] != '/' && tmp[i] != '\\' )
			++i;
		size_t seglen = i - start;
		int only_dots = (seglen >= 2);
		if( only_dots )
		{
			for( j=0; j<seglen; j++ )
			{
				if( tmp[start+j] != '.' )
				{
					only_dots = 0;
					break;
				}
			}
		}
		if( o + seglen + 2 >= outSize )
			break;
		for( j=0; j<seglen; j++ )
		{
			char c = tmp[start+j];
			if( only_dots && c == '.' )
				c = '_';
			out[o++] = c;
		}
		if( i < len )
		{
			out[o++] = '\\';
			++i;
		}
		else
			break;
	}
	out[o] = '\0';
}

/****************************************************/

bool CBgaTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize>XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
//--------------------------------------------------------------------//

	return (-1 != FindHeader( hdr,siz ));
}

bool CBgaTool::Extract( const char* fname,const char* ddir )
{
	unsigned char* buf = CTool::common_buf;
//--------------------------------------------------------------------//

	BgaHeader hdr;
	FILE *out,*bga = fopen( fname,"rb" );
	if( !bga )
		return false;

	fseek( bga, 0, SEEK_END );
	long fsize_l = ftell( bga );
	fseek( bga, 0, SEEK_SET );
	if( fsize_l < 0 )
	{
		fclose( bga );
		return false;
	}
	unsigned long fsize = (unsigned long)fsize_l;

	int hpos = FindHeader( buf, fread(buf,1,XACR_BUFSIZE,bga) );
	if( hpos == -1 )
	{
		fclose( bga );
		return false;
	}
	if( 0 != fseek( bga, hpos, SEEK_SET ) )
	{
		fclose( bga );
		return false;
	}

	bool result = true;
	while( result )
	{
		long cur = ftell( bga );
		if( cur < 0 )
		{
			result = false;
			break;
		}
		if( (unsigned long)cur + 4 > fsize )
			break;
		if( !ReadHeader( bga, &hdr ) )
		{
			result = false;
			break;
		}
		long pos_l = ftell( bga );
		if( pos_l < 0 || (unsigned long)pos_l > fsize ||
		    hdr.compressed_size > fsize - (unsigned long)pos_l )
		{
			result = false;
			break;
		}
		unsigned long nextpos = (unsigned long)pos_l + hdr.compressed_size;

		if (m_Endflg) return true;//追加 By Bonty
		//ワイルドカード処理
		if (!CheckStr(hdr.name))//追加 By Bonty
		{
			fseek( bga, nextpos, SEEK_SET );
			continue;
		}

		char cleanName[MAX_PATH];
		BgaSanitizeName( hdr.name, cleanName, sizeof(cleanName) );
		if( cleanName[0] == '\0' )
		{
			result = false;
			break;
		}
		lstrcpy( hdr.name, cleanName );

		if( hdr.compressed_size == 0 && hdr.file_name_len == 0 )
		{
			if( !kiutil::m_nodir )
				kiutil::pathMake( hdr.name );
			fseek( bga, nextpos, SEEK_SET );
			continue;
		}

		char* outname = kiutil::pathMake( hdr.name );
		out = (outname && outname[0]) ? fopen( outname,"wb" ) : NULL;
		if( !out )
		{
			if( outname && outname[0] &&
			    GetFileAttributesA(outname) != (DWORD)-1 )
			{
				fseek( bga, nextpos, SEEK_SET );
				continue;
			}
			result = false;
			break;
		}

		bool ok = true;
		if( !IsCompressed(&hdr) )
		{
			if( hdr.compressed_size != hdr.original_size )
				ok = false;
			else
				ok = NcDec( bga, out, hdr.original_size );
		}
		else
		{
			char tmpDir[MAX_PATH];
			char tmpPath[MAX_PATH];
			tmpPath[0] = '\0';
			FILE* tf = NULL;
			if( GetTempPathA(MAX_PATH,tmpDir)==0 ||
			    GetTempFileNameA(tmpDir,"Bga",0,tmpPath)==0 )
				ok = false;
			else
			{
				tf = ::fopen( tmpPath,"wb" );
				if( !tf )
					ok = false;
				else
				{
					unsigned long remain = hdr.compressed_size;
					while( ok && remain>0 )
					{
						unsigned long chunk = remain>XACR_BUFSIZE ? XACR_BUFSIZE : remain;
						size_t got = ::fread( buf,1,(size_t)chunk,bga );
						if( got != (size_t)chunk )
						{
							ok = false;
							break;
						}
						if( ::fwrite( buf,1,got,tf ) != got )
						{
							ok = false;
							break;
						}
						remain -= chunk;
					}
					if( ::fclose(tf) != 0 )
						ok = false;
					tf = NULL;
				}
				if( ok )
				{
					tf = ::fopen( tmpPath,"rb" );
					if( !tf )
						ok = false;
					else
					{
						if( 0==memcmp( hdr.type,"GZIP",4 ) )
							ok = GzDec( tf, out, hdr.original_size );
						else if( 0==memcmp( hdr.type,"BZ2\0",4 ) )
							ok = BzDec( tf, out, hdr.original_size );
						else
							ok = false;
						::fclose(tf);
						tf = NULL;
					}
				}
				DeleteFileA(tmpPath);
			}
		}
		if( fclose(out) != 0 )
			ok = false;
		if( !ok )
		{
			if( outname && outname[0] )
				DeleteFileA(outname);
			result = false;
			break;
		}
		kiutil::timeSet( outname, hdr.date, hdr.time );
		SetFileAttributes( outname, hdr.attrib );
		if( 0 != fseek( bga, nextpos, SEEK_SET ) )
		{
			result = false;
			break;
		}
	}

	fclose( bga );
	return result;
}

/****************************************************/

int CBgaTool::FindHeader( const unsigned char* dat, unsigned long siz )
{
	if( siz >= 28 && BgaHeaderValid( dat, siz ) )
		return 0;

	if( siz < 0x40 || dat[0] != 'M' || dat[1] != 'Z' )
		return -1;
	DWORD peoff = (DWORD)dat[0x3c] + ((DWORD)dat[0x3d]<<8) +
	              ((DWORD)dat[0x3e]<<16) + ((DWORD)dat[0x3f]<<24);
	if( peoff > siz - 4 || 0 != memcmp(dat + peoff, "PE\0\0", 4) )
		return -1;

	unsigned long limit = siz > 61439 ? 61439 : siz;
	for( unsigned long i=1; i+28 <= limit; i++ )
	{
		if( BgaHeaderValid( dat+i, siz-i ) )
			return (int)i;
	}
	return -1;
}

bool CBgaTool::ReadHeader( FILE* in, BgaHeader* hdr )
{
	unsigned char* buf = CTool::common_buf;
//--------------------------------------------------------------------//

	if( 28 != fread( buf,1,28,in ) )
		return false;

	if( !BgaSigOk(buf) )
		return false;
	unsigned long plen = buf[24]+((unsigned long)buf[25]<<8);
	unsigned long nlen = buf[26]+((unsigned long)buf[27]<<8);
	if( plen > 0x104 || nlen > 0x104 )
		return false;
	DWORD fnlen = (DWORD)(plen + nlen);
	if( fnlen != (unsigned)fread( buf+28, 1, fnlen, in ) )
		return false;

	// 一応 Byte-Order-Independent に…する意味あるのかなぁ？(^^;
	hdr->checksum		 = (buf[0])+(buf[1]<<8)+
							(buf[2]<<16)+(buf[3]<<24);
	memcpy( hdr->type, buf+4, 4 );
	hdr->compressed_size = (buf[8])+(buf[9]<<8)+
							(buf[10]<<16)+(buf[11]<<24);
	hdr->original_size	 = (buf[12])+(buf[13]<<8)+
							(buf[14]<<16)+(buf[15]<<24);
	hdr->date			 = (buf[16])+(buf[17]<<8);
	hdr->time			 = (buf[18])+(buf[19]<<8);
	hdr->attrib			 = (buf[20]);
	hdr->header_type	 = (buf[21]);
	hdr->arc_type		 = (buf[22])+(buf[23]<<8);
	hdr->dir_name_len	 = (buf[24])+(buf[25]<<8);
	hdr->file_name_len	 = (buf[26])+(buf[27]<<8);

	// ファイル名( MAX_PATHまでで切ってしまう )
	int len = fnlen > MAX_PATH-1 ? MAX_PATH-1 : fnlen;
	memcpy( hdr->name, buf+28, len );
	hdr->name[ len ] = '\0';

	// チェックサム
	int sum=0;
	for( unsigned i=4; i!=28+fnlen; i++ )
		sum += (char)buf[i];
	return ( hdr->checksum == (unsigned)sum );
}

bool CBgaTool::IsCompressed( BgaHeader* hdr )
{
	if( hdr->arc_type==2 )
		return false;
	else if( hdr->arc_type==0 )
	{
		const char* ext = kiutil::pathExt( hdr->name );
		if( 0==stricmp( ext,"arc" )
		 || 0==stricmp( ext,"arj" )
		 || 0==stricmp( ext,"bz2" )
		 || 0==stricmp( ext,"bza" )
		 || 0==stricmp( ext,"cab" )
		 || 0==stricmp( ext,"gz"  )
		 || 0==stricmp( ext,"gza" )
		 || 0==stricmp( ext,"lzh" )
		 || 0==stricmp( ext,"lzs" )
		 || 0==stricmp( ext,"pak" )
		 || 0==stricmp( ext,"rar" )
		 || 0==stricmp( ext,"taz" )
		 || 0==stricmp( ext,"tbz" )
		 || 0==stricmp( ext,"tgz" )
		 || 0==stricmp( ext,"z"   )
		 || 0==stricmp( ext,"zip" )
		 || 0==stricmp( ext,"zoo" ) )
			return false;
	}

	return true;
}

/****************************************************/

/****************************************************/

bool CBgaTool::GzDec( FILE* in, FILE* out, unsigned long origsize )
{
	unsigned char* buf = CTool::common_buf;
//--------------------------------------------------------------------//

	// ファイルハンドルを複製してzlibで開く
	int fd = dup( fileno(in) );
	if( fd < 0 )
		return false;
	lseek( fd, ftell(in), SEEK_SET );

	gzFile g = gzdopen( fd, "rb" );
	if( !g )
	{
		close( fd );
		return false;
	}

	// zlibを介して読みとり～
	unsigned long total = 0;
	bool ok = true;
	for( ;; )
	{
		int len = gzread( g, buf, (unsigned)XACR_BUFSIZE );
		if( len < 0 )
		{
			ok = false;
			break;
		}
		if( len == 0 )
			break;
		if( total > origsize || (unsigned long)len > origsize - total )
		{
			ok = false;
			break;
		}
		if( ::fwrite( buf, 1, (size_t)len, out ) != (size_t)len )
		{
			ok = false;
			break;
		}
		total += (unsigned long)len;
	}

	int cerr = gzclose( g );
	if( cerr != Z_OK )
		ok = false;
	return ok && total == origsize;
}

bool CBgaTool::BzDec( FILE* in, FILE* out, unsigned long origsize )
{
	unsigned char* buf = CTool::common_buf;
//--------------------------------------------------------------------//

	// bzlibに接続
	int err;
	BZFILE* b = BZ2_bzReadOpen( &err, in, 0, 0, NULL, 0 );
	if( err!=BZ_OK || b==NULL )
		return false;

	// bzlibを介して読みとり～
	unsigned long total = 0;
	bool ok = true;
	for( ;; )
	{
		int len = BZ2_bzRead( &err, b, buf, (int)XACR_BUFSIZE );
		if( len < 0 || (err != BZ_OK && err != BZ_STREAM_END) )
		{
			ok = false;
			break;
		}
		if( len > 0 )
		{
			if( total > origsize || (unsigned long)len > origsize - total )
			{
				ok = false;
				break;
			}
			if( ::fwrite( buf, 1, (size_t)len, out ) != (size_t)len )
			{
				ok = false;
				break;
			}
			total += (unsigned long)len;
		}
		if( err == BZ_STREAM_END )
			break;
		if( len == 0 )
		{
			ok = false;
			break;
		}
	}

	int cerr = BZ_OK;
	BZ2_bzReadClose( &cerr, b );
	if( cerr != BZ_OK )
		ok = false;
	return ok && total == origsize;
}

bool CBgaTool::NcDec( FILE* in, FILE* out, unsigned long origsize )
{
	unsigned char* buf = CTool::common_buf;
//--------------------------------------------------------------------//

	// 非圧縮なので自前で読みとり～
	unsigned long total = 0;
	while( total < origsize )
	{
		unsigned long chunk = origsize - total;
		if( chunk > XACR_BUFSIZE )
			chunk = XACR_BUFSIZE;
		size_t got = ::fread( buf, 1, (size_t)chunk, in );
		if( got == 0 )
			break;
		if( ::fwrite( buf, 1, got, out ) != got )
			return false;
		total += (unsigned long)got;
	}
	return total == origsize;
}
