
#include "stdafx.h"
#include "DzTool.h"
#include <assert.h>

/* ---- Dzip v3.1 decoder (ported from workarea dzip reference) ---- */
typedef unsigned char uchar;
typedef unsigned char uint8_t;
typedef signed char int8_t;
typedef unsigned short uint16_t;
typedef signed short int16_t;
typedef unsigned int uint32_t;
typedef signed int int32_t;
typedef unsigned __int64 uint64_t;
typedef signed __int64 int64_t;

#define DZ_U64(hi, lo) (((uint64_t)(unsigned long)(hi) << 32) | (uint64_t)(unsigned long)(lo))
#define DZ_STATIC_ASSERT(cond, msg) ((void)sizeof(char[(cond) ? 1 : 0]))

#define MAX_ENT 32768
#define MAX_ENT_OLD 1024  /* MAX_ENT before version 3.0 */
#define MAJOR_VERSION 3
#define MINOR_VERSION 1
#define INITCRC 0xffffffff

enum { TYPE_NORMAL, TYPE_DEMV1, TYPE_TXT, TYPE_PAK, TYPE_DZ, TYPE_DEM,
	TYPE_NEHAHRA, TYPE_DIR, TYPE_STORE, TYPE_LAST };

enum ProtocolVersion {
	PROTOCOL_NETQUAKE = 15,
	PROTOCOL_FITZQUAKE = 666,
	PROTOCOL_RMQ = 999
};

enum {
	DEM_bad, DEM_nop, DEM_disconnect, DEM_updatestat, DEM_version,
	DEM_setview, DEM_sound, DEM_time, DEM_print, DEM_stufftext,
	DEM_setangle, DEM_serverinfo, DEM_lightstyle, DEM_updatename,
	DEM_updatefrags, DEM_clientdata, DEM_stopsound, DEM_updatecolors,
	DEM_particle, DEM_damage, DEM_spawnstatic, DEM_spawnbinary,
	DEM_spawnbaseline, DEM_temp_entity, DEM_setpause, DEM_signonnum,
	DEM_centerprint, DEM_killedmonster, DEM_foundsecret,
	DEM_spawnstaticsound, DEM_intermission, DEM_finale,
	DEM_cdtrack, DEM_sellscreen, DEM_cutscene, DZ_longtime,
/* nehahra */
	DEM_showlmp = 35, DEM_hidelmp, DEM_skybox, DZ_showlmp,
/* New PROTOCOL_FITZQUAKE messages */
	DEM_bf = 40, DEM_fog, DEM_spawnbaseline2, DEM_spawnstatic2,
	DEM_spawnstaticsound2
};

/**
 * Identifiers for encoded messages in ".dz" encoding
 */
#define DZ_IDENTIFIER_CLIENTDATA_FORCE    (0x40|0x10)
#define DZ_IDENTIFIER_CLIENTDATA_DIFF     (0x40)
#define DZ_IDENTIFIER_UPDATEENTITY_FORCE  (0x20|0x10|0x01)
#define DZ_IDENTIFIER_UPDATEENTITY_DIFF   (0x20|0x10)
#define DZ_IDENTIFIER_SOUND               (0x20|0x10|0x08)
/* Support for PROTOCOL_FITZQUAKE requires these variations */
#define DZ_IDENTIFIER_UPDATEENTITY2_FORCE (0x20|0x10|0x02)
#define DZ_IDENTIFIER_SOUND_MOREBITS      (0x40|0x20)

/**
 * Sound bit flags in ".dem" files. See protocol.h in Quake source code.
 */
#define SND_VOLUME      0x01
#define SND_ATTENUATION 0x02
#define SND_LOOPING     0x04
/* New PROTOCOL_FITZQUAKE flags */
#define SND_LARGEENTITY 0x08
#define SND_LARGESOUND  0x10

/**
 * Clientdata bit flags in ".dem" files. See protocol.h in Quake source code.
 */
#define SU_VIEWHEIGHT   0x00000001
#define SU_IDEALPITCH   0x00000002
#define SU_PUNCH0       0x00000004
#define SU_PUNCH1       0x00000008
#define SU_PUNCH2       0x00000010
#define SU_VELOCITY0    0x00000020
#define SU_VELOCITY1    0x00000040
#define SU_VELOCITY2    0x00000080
#define SU_AIMENT       0x00000100
#define SU_ITEMS        0x00000200
#define SU_ONGROUND     0x00000400
#define SU_INWATER      0x00000800
#define SU_WEAPONFRAME  0x00001000
#define SU_ARMOR        0x00002000
#define SU_WEAPON       0x00004000
/* New PROTOCOL_FITZQUAKE flags */
#define SU_EXTEND1      0x00008000
#define SU_WEAPON2      0x00010000
#define SU_ARMOR2       0x00020000
#define SU_AMMO2        0x00040000
#define SU_SHELLS2      0x00080000
#define SU_NAILS2       0x00100000
#define SU_ROCKETS2     0x00200000
#define SU_CELLS2       0x00400000
#define SU_EXTEND2      0x00800000
#define SU_WEAPONFRAME2 0x01000000
#define SU_WEAPONALPHA  0x02000000

/* Flags for "clientdata" to force update of a property when there is no
   difference */
#define DZ_CD_VELOCITY0_FORCE   0x0001
#define DZ_CD_VELOCITY1_FORCE   0x0002
#define DZ_CD_VELOCITY2_FORCE   0x0004
#define DZ_CD_MOREBITS_FORCE    0x0008
/* Identifier for clientdata is encoded within the mask at bits 4 to 7. So these
   are reserved for the identifier. */
#define DZ_CD_PUNCH0_FORCE      0x0100
#define DZ_CD_PUNCH1_FORCE      0x0200
#define DZ_CD_PUNCH2_FORCE      0x0400
#define DZ_CD_VIEWHEIGHT_FORCE  0x0800
#define DZ_CD_IDEALPITCH_FORCE  0x1000
#define DZ_CD_WEAPONFRAME_FORCE 0x2000
#define DZ_CD_ARMOR_FORCE       0x4000
#define DZ_CD_WEAPON_FORCE      0x8000

/* Flags for "clientdata" that signal difference in properties in ".dz" files */
#define DZ_CD_VELOCITY2_DIFF    0x0000000001
#define DZ_CD_VELOCITY0_DIFF    0x0000000002
#define DZ_CD_VELOCITY1_DIFF    0x0000000004
#define DZ_CD_MOREBITS_DIFF     0x0000000008
/* Identifier for clientdata is encoded within the mask at bits 4 to 7. So these
   are reserved for the identifier. */
#define DZ_CD_WEAPONFRAME_DIFF  0x0000000100
#define DZ_CD_ONGROUND_DIFF     0x0000000200
#define DZ_CD_PUNCH0_DIFF       0x0000000400
#define DZ_CD_AMMO_DIFF         0x0000000800
#define DZ_CD_HEALTH_DIFF       0x0000001000
#define DZ_CD_ITEMS_DIFF        0x0000002000
#define DZ_CD_ARMOR_DIFF        0x0000004000
#define DZ_CD_MOREBITS1_DIFF    0x0000008000
#define DZ_CD_IDEALPITCH_DIFF   0x0000010000
#define DZ_CD_SHELLS_DIFF       0x0000020000
#define DZ_CD_NAILS_DIFF        0x0000040000
#define DZ_CD_ROCKETS_DIFF      0x0000080000
#define DZ_CD_WEAPON_DIFF       0x0000100000
#define DZ_CD_WEAPONINDEX_DIFF  0x0000200000
#define DZ_CD_INWATER_DIFF      0x0000400000
#define DZ_CD_MOREBITS2_DIFF    0x0000800000
#define DZ_CD_VIEWHEIGHT_DIFF   0x0001000000
#define DZ_CD_CELLS_DIFF        0x0002000000
#define DZ_CD_PUNCH1_DIFF       0x0004000000
#define DZ_CD_PUNCH2_DIFF       0x0008000000
#define DZ_CD_INVBIT_DIFF       0x0010000000
/* New flags for PROTOCOL_FITZQUAKE support */
#define DZ_CD_WEAPONFRAME2_DIFF 0x20000000UL
#define DZ_CD_AMMO2_DIFF        0x40000000UL
#define DZ_CD_MOREBITS3_DIFF    0x80000000UL
#define DZ_CD_ARMOR2_DIFF       DZ_U64(0x00000001UL, 0x00000000UL)
#define DZ_CD_SHELLS2_DIFF      DZ_U64(0x00000002UL, 0x00000000UL)
#define DZ_CD_NAILS2_DIFF       DZ_U64(0x00000004UL, 0x00000000UL)
#define DZ_CD_ROCKETS2_DIFF     DZ_U64(0x00000008UL, 0x00000000UL)
#define DZ_CD_WEAPON2_DIFF      DZ_U64(0x00000010UL, 0x00000000UL)
#define DZ_CD_CELLS2_DIFF       DZ_U64(0x00000020UL, 0x00000000UL)
#define DZ_CD_WEAPONALPHA_DIFF  DZ_U64(0x00000040UL, 0x00000000UL)

/**
 * "spawnbaseline" bit flags in ".dem" files. See protocol.h in Quake source.
 * These are all new with PROTOCOL_FITZQUAKE.
 */
#define B_LARGEMODEL 0x01
#define B_LARGEFRAME 0x02
#define B_ALPHA      0x04

/* Flags for spawnbaseline properties in ".dz" encoding */
#define DZ_SB_MOREBITS    0x0001
/* Bits 1 and 2 are used to encode a part of the entity index. But with
   PROTOCOL_FITZQUAKE, larger entity indices are possible which is why we drop
   that and use the first bit to signal more bits coming. */
#define DZ_SB_FRAME       0x0004
#define DZ_SB_COLORMAP    0x0008
#define DZ_SB_SKIN        0x0010
#define DZ_SB_ORIGIN      0x0020
#define DZ_SB_ANGLE1      0x0040
#define DZ_SB_ANGLE0AND2  0x0080
/* New flags for PROTOCOL_FITZQUAKE support */
#define DZ_SB_LARGEENTITY 0x0100  /* larger than MAX_ENT_OLD */
#define DZ_SB_LARGEMODEL  0x0200
#define DZ_SB_LARGEFRAME  0x0400
#define DZ_SB_ALPHA       0x0800

/**
 * "updateentity" bit flags in ".dem" files. See protocol.h in Quake source
 */
#define U_MOREBITS   0x000001
#define U_ORIGIN0    0x000002
#define U_ORIGIN1    0x000004
#define U_ORIGIN2    0x000008
#define U_ANGLE1     0x000010
#define U_NOLERP     0x000020
#define U_FRAME      0x000040
#define U_SIGNAL     0x000080
#define U_ANGLE0     0x000100
#define U_ANGLE2     0x000200
#define U_MODEL      0x000400
#define U_COLORMAP   0x000800
#define U_SKIN       0x001000
#define U_EFFECTS    0x002000
#define U_LONGENTITY 0x004000
#define U_TRANS      0x008000  /* nehahra */
/* New PROTOCOL_FITZQUAKE flags */
#define U_EXTEND1    0x008000  /* same flag as U_TRANS, differentiated by protocol */
#define U_ALPHA      0x010000
#define U_FRAME2     0x020000
#define U_MODEL2     0x040000
#define U_LERPFINISH 0x080000
#define U_SCALE      0x100000
/* possible future expansion, not supported yet */
#define U_EXTEND2    0x800000

/* Flags for "updateentity" to force update of a property when there is no
   difference. First 10 bits are used to encode entity index. */
#define DZ_UE_ORIGIN1_FORCE    0x00000400
#define DZ_UE_ANGLE0_FORCE     0x00000800
#define DZ_UE_ANGLE1_FORCE     0x00001000
#define DZ_UE_ANGLE2_FORCE     0x00002000
#define DZ_UE_FRAME_FORCE      0x00004000
#define DZ_UE_MOREBITS_FORCE   0x00008000
#define DZ_UE_ORIGIN0_FORCE    0x00010000
#define DZ_UE_ORIGIN2_FORCE    0x00020000
#define DZ_UE_MODEL_FORCE      0x00040000
#define DZ_UE_COLORMAP_FORCE   0x00080000
#define DZ_UE_SKIN_FORCE       0x00100000
#define DZ_UE_EFFECTS_FORCE    0x00200000
#define DZ_UE_LONGENTITY_FORCE 0x00400000
#define DZ_UE_TRANS_FORCE      0x00800000  /* nehahra */
/* New flags for PROTOCOL_FITZQUAKE support */
#define DZ_UE_MOREBITS2_FORCE  0x00800000  /* same flag as U_TRANS, differentiated by protocol */
#define DZ_UE_ALPHA_FORCE      0x01000000
#define DZ_UE_SCALE_FORCE      0x02000000
#define DZ_UE_LERPFINISH_FORCE 0x04000000
#define DZ_UE_MODEL2_FORCE     0x08000000
#define DZ_UE_FRAME2_FORCE     0x10000000

/* Flags for "updateentity" that signal difference in properties in ".dz"
   encoding */
#define DZ_UE_ORIGIN2_DIFF            0x000001
#define DZ_UE_ORIGIN1_DIFF            0x000002
#define DZ_UE_ORIGIN0_DIFF            0x000004
#define DZ_UE_ANGLE0_DIFF             0x000008
#define DZ_UE_ANGLE1_DIFF             0x000010
#define DZ_UE_ANGLE2_DIFF             0x000020
#define DZ_UE_FRAME_SINGLE_DIFF       0x000040
#define DZ_UE_MOREBITS_DIFF           0x000080
#define DZ_UE_FRAME_NORMAL_DIFF       0x000100
#define DZ_UE_ORIGIN0_MOREBITS_DIFF   0x000200
#define DZ_UE_ORIGIN1_MOREBITS_DIFF   0x000400
#define DZ_UE_ORIGIN2_MOREBITS_DIFF   0x000800
#define DZ_UE_EFFECTS_DIFF            0x001000
#define DZ_UE_MODEL_DIFF              0x002000
#define DZ_UE_NOLERP_DIFF             0x004000
#define DZ_UE_MOREBITS2_DIFF          0x008000
#define DZ_UE_COLORMAP_DIFF           0x010000
#define DZ_UE_SKIN_DIFF               0x020000
#define DZ_UE_NEHAHRA_ALPHA_DIFF      0x040000
#define DZ_UE_NEHAHRA_FULLBRIGHT_DIFF 0x080000
/* New flags for PROTOCOL_FITZQUAKE support */
#define DZ_UE_ALPHA_DIFF              0x040000  /* same flag as NEHAHRA_ALPHA, differentiated by protocol */
#define DZ_UE_SCALE_DIFF              0x080000  /* same flag as NEHAHRA_FULLBRIGHT, differentiated by protocol */
#define DZ_UE_LERPFINISH_DIFF         0x100000
#define DZ_UE_MODEL2_DIFF             0x200000
#define DZ_UE_FRAME2_DIFF             0x400000


typedef struct {
	uchar voz, pax;
	uchar ang0, ang1, ang2;
	uchar vel0, vel1, vel2;
	long items;
	uchar uk10, uk11, invbit;
	int16_t wpf, av, wpm;
	int health;
	int16_t am, sh, nl, rk, ce;
	uchar wp;
	int force;
/* New for PROTOCOL_FITZQUAKE */
	uchar weaponalpha;
} cdata_t;

typedef struct { 
	uInt ptr;	/* start of file inside dz */
	uInt size;	/* v1: intermediate size. v2: compressed size */
	uInt real;	/* uncompressed size */
	unsigned short len;	/* length of name */
	unsigned short pak;
	uInt crc;
	uInt type;
	uInt date;
	uInt inter;	/* v2: intermediate size */
	char *name;
} direntry_t;
#define DE_DISK_SIZE 32

typedef struct {
	int16_t modelindex, frame;
	uchar colormap, skin;
	uchar effects;
	uchar ang0, ang1, ang2;
	uchar newbit, present, active;
	uchar fullbright;	/* nehahra */
	int org0, org1, org2;
	int od0, od1, od2;
	int force;
	float alpha;		/* nehahra */
/* New for PROTOCOL_FITZQUAKE */
	uchar transparency;
	uchar scale;
	uchar lerpfinish;
} ent_t;



#define P_BLOCKSIZE 131072UL
#define Z_BUFFER_SIZE 16384

static uchar *inblk=0, *outblk=0, *tmpblk=0, *zbuf=0, *inptr=0;
static long outlen=0;
static cdata_t oldcd, newcd;
static ent_t base[MAX_ENT], oldent[MAX_ENT], newent[MAX_ENT];
static int entlink[MAX_ENT];
static uchar dem_updateframe, copybaseline;
static long dem_gametime;
static int maxent, lastent, sble;
static int dem_decode_type;
static unsigned long cam0, cam1, cam2;
static char AbortOp=0;
static int dem_error=0;
uchar te_size[] = {8,8,8,8,8,16,16,8,8,16,8,8,10,16,8,8,14};

static FILE* dz_global_out = 0;
static unsigned long dz_global_crc = 0;
static int dz_global_write_err = 0;

static void dz_global_write(const void* p, unsigned int n)
{
	if (dz_global_out && n)
	{
		if (fwrite(p,1,n,dz_global_out)!=n)
			dz_global_write_err=1;
	}
	if (n)
		dz_global_crc=(unsigned long)crc32(dz_global_crc,(const Bytef*)p,(uInt)n);
}

static void Outfile_Write(void* p, uInt n)
{
	dz_global_write(p,(unsigned int)n);
}

static short getshort(uchar* c)
{
	short s;
	memcpy(&s,c,sizeof(short));
	return s;
}
static int32_t getlong(uchar* c)
{
	int32_t l;
	memcpy(&l,c,sizeof(int32_t));
	return l;
}
static float getfloat(uchar* c)
{
	float f;
	memcpy(&f,c,sizeof(float));
	return f;
}
#define cnvlong(x) (x)
#define discard_msg(x) inptr += x
#define p_blocksize 131072

static void copy_msg(uInt i)
{
	memcpy(outblk+outlen,inptr,i);
	outlen+=i;
	inptr+=i;
}
static void insert_msg(void* msg, uInt i)
{
	memcpy(outblk+outlen,msg,i);
	outlen+=i;
}
int dem_copy_ue(void);
void demv1_clientdata(void);
void demv1_updateentity(void);
void demv1_dxentities(void);

/*
Dz-Format ( intel-byte-order )

  DZ      : 2byte  00
  maj_ver : 1byte  02
  min_ver : 1byte  03
  indexPos:  uint  04
  fileNum :   int  08
  data    :        0c
  direntry:        index_Pos

DirEntry

  ptr     :  uint  00 // start of file inside dz
  csz     :  uint  04 // v1: intermediate size. v2: compressed size
  usz     :  uint  08 // uncompressed size
  fnlen   : short  0c // length of name (includes '\0')
  pak     :ushort  0e //
  crc     :  uint  10 // 32bitCRC
  typ     :  uint  14 //
  date    :   int  18 // v2only
  isz     :  uint  2c // v2only: intermediate size (demフィルタをかける前のサイズ)
  fname   :        20(18)

*/

bool CDzTool::Check( const char* fname, unsigned long fsize )
{
	const unsigned char* hdr = CTool::common_buf;
	unsigned long siz = (fsize>XACR_BUFSIZE ? XACR_BUFSIZE : fsize);
//--------------------------------------------------------------------//

	if( siz<12 || hdr[0]!='D' || hdr[1]!='Z' || hdr[2]>3 || (hdr[11]&0xF8) )
		return false;

	unsigned long indexPos = hdr[4]+(hdr[5]<<8)+(hdr[6]<<16)+(hdr[7]<<24);
	unsigned long fileNum  = hdr[8]+(hdr[9]<<8)+(hdr[10]<<16)+(hdr[11]<<24);
	unsigned long deSize = 32 - (hdr[2]==1 ? 8 : 0);
	if( indexPos<12 || fileNum==0 || indexPos>=fsize )
		return false;
	if( fileNum > fsize/deSize )
		return false;

	return true;
}

bool CDzTool::Extract( const char* fname,const char* ddir )
{
	unsigned char* buf = CTool::common_buf;
//--------------------------------------------------------------------//

	if( !(dz = fopen( fname, "rb" )) ) return false;

	bool ans = false;
	if( 12 == fread( buf, 1, 12, dz ) )
	{
		// ヘッダ情報読みとり
		if( buf[0]!='D' || buf[1]!='Z' || buf[2]>3 || (buf[11]&0xF8) )
		{
			fclose(dz);
			return false;
		}
		unsigned int major = buf[2];
		unsigned int ver1 = (buf[2]==1 ? 8 : 0);
		long flen;
		fseek(dz,0,SEEK_END);
		flen=ftell(dz);
		fseek(dz,0,SEEK_SET);
		unsigned int indexPos = buf[4]+(buf[5]<<8)+(buf[ 6]<<16)+(buf[ 7]<<24);
		unsigned int fileNum  = buf[8]+(buf[9]<<8)+(buf[10]<<16)+(buf[11]<<24);

		// 格納ファイル情報読みとり
		if( indexPos>=12 && indexPos<(unsigned long)flen && fileNum>0 &&
			(unsigned long)fileNum*(32-ver1)<=(unsigned long)flen &&
			0==fseek( dz, indexPos, SEEK_SET ) )
		{
			unsigned int i, fnlen;
			fileInf* fi = new fileInf[ fileNum ];

			for( i=0; i<fileNum; i++ )
			{
				if( 32-ver1 != fread( buf, 1, 32-ver1, dz ) )
					break;
				fi[i].ptr = buf[ 0]+(buf[ 1]<<8)+(buf[ 2]<<16)+(buf[ 3]<<24);
				fi[i].csz = buf[ 4]+(buf[ 5]<<8)+(buf[ 6]<<16)+(buf[ 7]<<24);
				fi[i].usz = buf[ 8]+(buf[ 9]<<8)+(buf[10]<<16)+(buf[11]<<24);
				fi[i].crc = buf[16]+(buf[17]<<8)+(buf[18]<<16)+(buf[19]<<24);
				fi[i].pak = buf[14]+(buf[15]<<8);
				fi[i].type= buf[20]+(buf[21]<<8)+(buf[22]<<16)+(buf[23]<<24);
				if( ver1 )
				{
					fi[i].date = 0;
					fi[i].isz  = fi[i].csz;
				}
				else
				{
					fi[i].date= buf[24]+(buf[25]<<8)+(buf[26]<<16)+(buf[27]<<24);
					fi[i].date += 0x00200000;
					fi[i].isz = buf[28]+(buf[29]<<8)+(buf[30]<<16)+(buf[31]<<24);
				}
				fnlen = buf[12]+(buf[13]<<8);
				if( fnlen==0 || fnlen>257 || fnlen!=fread( buf, 1, fnlen, dz ) )
					break;
				if( fi[i].type==TYPE_Demv1 && major>1 )
					break;
				if( fnlen>MAX_PATH-1 ) fnlen=MAX_PATH-1;
				memcpy( fi[i].nam, buf, fnlen );
				fi[i].nam[fnlen] = '\0';
				if( !(fi[i].pak && fi[i].type != TYPE_Pak) )
				{
					char* s=fi[i].nam;
					while( *s ) { if( *s=='/' ) *s='\\'; s++; }
				}
			}

			// 解凍！
			if( i==fileNum && 0==fseek( dz, 12, SEEK_SET ) )
				ans = decodeAll( fi, fileNum, ver1!=0, indexPos );

			delete [] fi;
		}
	}


	fclose( dz );
	return ans;
}

void CDzTool::init_zlib( unsigned long flen )
{
	memset( &zs, 0, sizeof(zs) );
	ztotal      = flen;
	zs.zalloc   = NULL;
	zs.zfree    = NULL;
	zs.opaque   = 0;
	if( inflateInit2( &zs, 15 ) != Z_OK )
		return;
	zs.next_in  = NULL;
	zs.avail_in = 0;
}

void CDzTool::end_zlib()
{
	inflateEnd( &zs );
}

void CDzTool::fp_to_zlbuf()
{
	if( ztotal==0 )
		zs.avail_in = 0;
	else
	{
		zs.next_in  = CTool::common_buf + (XACR_BUFSIZE/2);

		unsigned int x = (ztotal>(XACR_BUFSIZE/2) ? (XACR_BUFSIZE/2) : ztotal);
		int rd = fread( zs.next_in, 1, x, dz );
		if( rd==-1 ) rd=0;
		ztotal     -= rd;
		zs.avail_in = rd;
	}
}

int CDzTool::read_from_zlib( int siz, unsigned char* ob, unsigned int obs )
{
	obs = (ob ? obs : XACR_BUFSIZE/2);

	// CTool::common_buf に 返値byte入る
	zs.next_out  = (ob ? ob : CTool::common_buf);
	zs.avail_out = ((unsigned)siz>obs ? obs : (unsigned)siz);

	int err, szfirst = zs.avail_out;

	while( zs.avail_out )
	{
		if( zs.avail_in<=0 && ztotal>0 )
		{
			fp_to_zlbuf();
			if( zs.avail_in<=0 )
				break;
		}
		err = inflate( &zs, Z_NO_FLUSH );
		if( err==Z_STREAM_END )
			break;
		if( err!=Z_OK )
			break;
	}

	return (szfirst - zs.avail_out);
}

void CDzTool::writeOut( void* p, unsigned int s )
{
	dz_global_write( p, s );
}

FILE* CDzTool::createPak( fileInf& fi )
{
	closePak();
	pak    = fopen( fi.nam, "wb" );
	pakinf = &fi;

	if( pak )
	{
		// ヘッダ
		struct {
			int id;
			int offset;
			int size;
		} pakheader;
		pakheader.id     = *(int*)("PACK");
		pakheader.size   = fi.pak * sizeof(pakentry);
		pakheader.offset = fi.usz - pakheader.size;
		fwrite( &pakheader, 1, 12, pak );

		// entryメモリ確保
		pakEnt = new pakentry[fi.pak];
		memset( pakEnt, 0, fi.pak * sizeof(pakentry) );
	}
	return pak;
}

FILE* CDzTool::addPak( fileInf& fi )
{
	if( pak )
	{
		strcpy( pakEnt[fi.pak-1].name, fi.nam );
		pakEnt[fi.pak-1].len = fi.usz;
		pakEnt[fi.pak-1].ptr = ftell(pak);
	}
	return pak;
}

void CDzTool::closePak()
{
	if( pak && pakinf )
	{
		fwrite( pakEnt, pakinf->pak, sizeof(pakentry), pak );	
		fclose( pak );
		dz_global_out = NULL;
		if( pakinf->date )
			kiutil::timeSet( pakinf->nam, WORD(pakinf->date>>16), WORD(pakinf->date&0xffff) );
		delete [] pakEnt;
		pak    = NULL;
		pakinf = NULL;
		pakEnt = NULL;
	}
}

bool CDzTool::decodeAll( fileInf* fi, unsigned int fn, bool ver1, unsigned long datend )
{
//--------------------------------------------------------------------//

	wp = pak = NULL;
	unsigned char* work = new unsigned char[P_BLOCKSIZE*3];
	if( !work )
		return false;
	inblk = work;
	outblk = work + P_BLOCKSIZE;
	tmpblk = outblk + P_BLOCKSIZE / 2;
	zbuf = tmpblk + P_BLOCKSIZE / 2;
	dz_global_out = NULL;
	dz_global_write_err = 0;
	bool ok = true;
	if( ver1 )
		init_zlib( datend-12 );

	for( unsigned int i=0; i<fn; i++ )
	{
		if( !ver1 )
			fseek( dz, fi[i].ptr, SEEK_SET );

		if (m_Endflg) return true;//追加 By Bonty
		//ワイルドカード処理
		if (!CheckStr(fi[i].nam)) continue;//追加 By Bonty

		char* path = (fi[i].pak ? fi[i].nam : kiutil::pathMake( fi[i].nam ));

		// ディレクトリ
		if( fi[i].type == TYPE_Dir )
			{ ::CreateDirectory( path, NULL ); continue; }
		// 新規Pak書庫
		if( fi[i].type == TYPE_Pak )
			{ createPak( fi[i] ); continue; }
		// Pak内ファイル
		else if( fi[i].pak )
			wp = addPak( fi[i] );
		// ノーマルファイル
		else
			{ closePak(); wp = fopen( path, "wb" ); }

		if( !wp && !ver1 )
			{ ok=false; break; }
		dz_global_out = wp;
		dz_global_write_err = 0;
		dz_global_crc = 0;
		unsigned int inter = fi[i].isz ? fi[i].isz : fi[i].usz;

		// 無圧縮
		if( fi[i].type == TYPE_Store )
		{
			unsigned int sss = fi[i].csz;
			while( sss )
			{
				unsigned int tmp = (sss>P_BLOCKSIZE ? P_BLOCKSIZE : sss);
				int x = (int)fread( inblk,1,tmp,dz );
				if( x<=0 ) { ok=false; break; }
				writeOut( inblk,x );
				sss -= x;
			}
		}
		else
		{
			if( !ver1 )
				init_zlib( fi[i].csz );
			int demType =
				(fi[i].type==TYPE_Dem || fi[i].type==TYPE_Demv1 || fi[i].type==TYPE_Nehahra)
				? fi[i].type : 0;
		// deflate圧縮
			if( demType==0 )
			{
				unsigned int remain = fi[i].usz;
				while( remain>0 )
				{
					unsigned int chunk = (remain>P_BLOCKSIZE ? P_BLOCKSIZE : remain);
					int x = read_from_zlib( (int)chunk,inblk,chunk );
					if( x<=0 ) { ok=false; break; }
					writeOut( inblk,x );
					remain -= x;
				}
				if( remain!=0 ) ok=false;
			}
			else
			{
				if( !demDecode( inter,demType ) )
					ok=false;
			}
			if( !ver1 )
				end_zlib();
		}
		if( dz_global_write_err ) ok=false;
		if( fi[i].type != TYPE_Pak && fi[i].type != TYPE_Dir )
		{
			if( (unsigned long)(dz_global_crc ^ 0xffffffffUL) != fi[i].crc )
				ok=false;
		}
		// 閉じる
		if( !pak && wp )
		{
			fclose( wp );
			wp = NULL;
			dz_global_out = NULL;
			if( fi[i].date )
				kiutil::timeSet( path, WORD(fi[i].date>>16), WORD(fi[i].date&0xffff) );
		}
		if( !ok )
			break;
	}

	if( wp && !pak ) { fclose(wp); wp=NULL; }
	closePak();
	if( ver1 )
		end_zlib();
	delete [] work;
	inblk = outblk = tmpblk = zbuf = NULL;
	dz_global_out = NULL;
	return ok;
}




//-- デコーダメッセージテーブル -----------------------------------
void demx_nop(void)
{
	copy_msg(1);
}

void demx_disconnect(void)
{
	copy_msg(1);
}

void demx_updatestat(void)
{
	copy_msg(6);
}

void demx_version(void)
{
	copy_msg(5);
}

void demx_setview(void)
{
	copy_msg(3);
}

void demx_sound(void)
{
	int c, len;
	uInt entity;
	uchar mask;
	uchar channel;
	uchar *ptr = inptr + 1;

	if (*inptr > DEM_sound)
	{
		len = 10;
		mask = *inptr & 0x07;
		/* the new PROTOCOL_FITZQUAKE bits are inverted in our encoding to be
		   backwards compatible. see dem_sound in encode part. */
		if (!(*inptr & SND_LARGEENTITY)) mask |= SND_LARGEENTITY;
		if (!(*inptr & SND_LARGESOUND)) mask |= SND_LARGESOUND;
	}
	else
	{
		len = 11;
		mask = *ptr++;
		++inptr;
	}
	if (mask & SND_VOLUME) { len++; ptr++; }
	if (mask & SND_ATTENUATION) { len++; ptr++; }

#ifndef GUI
	if (dem_decode_type == TYPE_DEMV1) { copy_msg(len); return; }
#endif
	*inptr = DEM_sound;
	insert_msg(inptr,1);

	*inptr = mask;
	if (mask & SND_LARGEENTITY)
	{
		entity = getshort(ptr); ptr += 2;
		channel = *ptr++;
	}
	else
	{
		channel = *ptr & 7;
		*ptr = (*ptr & 0xf8) + ((2 - channel) & 7);
		entity = (uint16_t)getshort(ptr) >> 3;
		ptr += 2;
	}
	if (mask & SND_LARGESOUND) { ptr += 2; } else { ++ptr; }

	if (entity < MAX_ENT)
	{
		c = getshort(ptr); c += newent[entity].org0;
		c = cnvlong(c); memcpy(ptr,&c,2); ptr += 2;
		c = getshort(ptr); c += newent[entity].org1;
		c = cnvlong(c); memcpy(ptr,&c,2); ptr += 2;
		c = getshort(ptr); c += newent[entity].org2;
		c = cnvlong(c); memcpy(ptr,&c,2); ptr += 2;
	}

	copy_msg(ptr-inptr);
}

void demx_longtime(void)
{
	long tmp = getlong(inptr+1);
	dem_gametime += tmp;
	tmp = cnvlong(dem_gametime);
	*inptr = DEM_time;
	memcpy(inptr+1,&tmp,4);
	copy_msg(5);
}

void demx_time(void)
{
	uchar buf[5];
	long tmp = getshort(inptr+1) & 0xffff;

#ifndef GUI
	if (dem_decode_type == TYPE_DEMV1) { demx_longtime(); return; }
#endif
	dem_gametime += tmp;
	tmp = cnvlong(dem_gametime);
	buf[0] = DEM_time;
	memcpy(buf+1,&tmp,4);
	insert_msg(buf,5);
	discard_msg(3);
}

/* used by lots of msgs */
void demx_string(void)
{
	uchar *ptr = inptr + 1;
	while (*ptr++);
	copy_msg(ptr-inptr);
}

void demx_setangle(void)
{
	copy_msg(4);
}

static uint32_t protocol = PROTOCOL_NETQUAKE;
void demx_serverinfo(void)
{
	uchar *ptr = inptr + 1;
	uchar *start_ptr;

	protocol = getlong(ptr);
	ptr += sizeof(protocol);
	if (protocol == PROTOCOL_RMQ
	 || (protocol != PROTOCOL_NETQUAKE && protocol != PROTOCOL_FITZQUAKE))
		{ dem_error = 1; return; }
	ptr++;  /* maxclients */
	ptr++;  /* deathmatch */

	while (*ptr++);
	do {
		start_ptr = ptr;
		while (*ptr++);
	} while (ptr - start_ptr > 1);
	do {
		start_ptr = ptr;
		while (*ptr++);
	} while (ptr - start_ptr > 1);
	copy_msg(ptr-inptr);
	sble = 0;
}

void demx_lightstyle(void)
{
	uchar *ptr = inptr + 2;
	while (*ptr++);
	copy_msg(ptr-inptr);
}

void demx_updatename(void)
{
	uchar *ptr = inptr + 2;
	while (*ptr++);
	copy_msg(ptr-inptr);
}

void demx_updatefrags(void)
{
	copy_msg(4);
}

int bplus(int x, int y)
{
	if (x >= 128) x -= 256;
	return y + x;
}

void create_clientdata_msg(void)
{
	uchar buf[64];
	uchar *ptr = buf+3;
	int mask = newcd.invbit? 0 : SU_ITEMS;
	long tmp;
	uint16_t mask_2bytes;

	buf[0] = DEM_clientdata;

	#define CMADD(x,def,bit,bit2) \
		DZ_STATIC_ASSERT((def >> 8) == 0, "Expected 1 byte for default value."); \
		if ((newcd.x & 0xff) != def || newcd.force & bit2) \
		{ mask |= bit; *ptr++ = newcd.x & 0xff; }
	#define CMADD_2BYTES_HI(x,def,bit,bit2)\
		DZ_STATIC_ASSERT((def >> 8) == 0, "Expected 1 byte for default value."); \
		DZ_STATIC_ASSERT(sizeof(newcd.x) == 2, "Expected 2 bytes for member."); \
		if ((newcd.x >> 8) != def || newcd.force & bit2) \
		{ mask |= bit; *ptr++ = (newcd.x >> 8); }

	CMADD(voz,22,SU_VIEWHEIGHT,DZ_CD_VIEWHEIGHT_FORCE);
	CMADD(pax,0,SU_IDEALPITCH,DZ_CD_IDEALPITCH_FORCE);
	CMADD(ang0,0,SU_PUNCH0,DZ_CD_PUNCH0_FORCE);
	CMADD(vel0,0,SU_VELOCITY0,DZ_CD_VELOCITY0_FORCE);
	CMADD(ang1,0,SU_PUNCH1,DZ_CD_PUNCH1_FORCE);
	CMADD(vel1,0,SU_VELOCITY1,DZ_CD_VELOCITY1_FORCE);
	CMADD(ang2,0,SU_PUNCH2,DZ_CD_PUNCH2_FORCE);
	CMADD(vel2,0,SU_VELOCITY2,DZ_CD_VELOCITY2_FORCE);
	tmp = cnvlong(newcd.items); memcpy(ptr,&tmp,4); ptr += 4;
	if (newcd.uk10) mask |= SU_ONGROUND;
	if (newcd.uk11) mask |= SU_INWATER;
	CMADD(wpf,0,SU_WEAPONFRAME,DZ_CD_WEAPONFRAME_FORCE);
	CMADD(av,0,SU_ARMOR,DZ_CD_ARMOR_FORCE);
	CMADD(wpm,0,SU_WEAPON,DZ_CD_WEAPON_FORCE);
	tmp = cnvlong(newcd.health); memcpy(ptr,&tmp,2); ptr += 2;
	*ptr++ = newcd.am;
	*ptr++ = newcd.sh;
	*ptr++ = newcd.nl;
	*ptr++ = newcd.rk;
	*ptr++ = newcd.ce;
	*ptr++ = newcd.wp;
	CMADD_2BYTES_HI(wpm,0,SU_WEAPON2,0x0);
	CMADD_2BYTES_HI(av,0,SU_ARMOR2,0x0);
	CMADD_2BYTES_HI(am,0,SU_AMMO2,0x0);
	CMADD_2BYTES_HI(sh,0,SU_SHELLS2,0x0);
	CMADD_2BYTES_HI(nl,0,SU_NAILS2,0x0);
	CMADD_2BYTES_HI(rk,0,SU_ROCKETS2,0x0);
	CMADD_2BYTES_HI(ce,0,SU_CELLS2,0x0);
	CMADD_2BYTES_HI(wpf,0,SU_WEAPONFRAME2,0x0);
	if (newcd.weaponalpha != oldcd.weaponalpha)
		{ mask |= SU_WEAPONALPHA; *ptr++ = newcd.weaponalpha; }

	if (mask & 0xff000000) { memmove(buf+5, buf+3, ptr-buf-3); ptr += 2; }
	else if (mask & 0xff0000) { memmove(buf+4, buf+3, ptr-buf-3); ptr++; }

	if (mask & 0xff000000) { *(buf+4) = (mask >> 24) & 0xff; mask |= SU_EXTEND2; }
	if (mask & 0xffff0000) { *(buf+3) = (mask >> 16) & 0xff; mask |= SU_EXTEND1; }
	mask_2bytes = mask & 0xffff;
	mask_2bytes = cnvlong(mask_2bytes);
	memcpy(buf+1,&mask_2bytes,2);
	insert_msg(buf,ptr-buf);

	oldcd = newcd;
}

#define CPLUS(x,bit) if (mask & bit) { newcd.x = (uchar)bplus(*ptr++,oldcd.x); }
#define CPLUS_2BYTES(x,bit,bit_2bytes) \
	if (mask & bit_2bytes) \
	{ \
		assert(!(mask & bit)); \
		newcd.x = getshort(ptr); ptr += 2; \
	} \
	else if (mask & bit) \
	{ \
		if (oldcd.x & 0xff00) newcd.x = bplus(*ptr++,oldcd.x); \
		else newcd.x = (uchar)bplus(*ptr++,oldcd.x); \
	}

void demx_clientdata(void)
{
	uchar *ptr = inptr;
	uint64_t mask = *ptr++;

	newcd = oldcd;

#ifndef GUI
	if (dem_decode_type == TYPE_DEMV1) { demv1_clientdata(); return; }
#endif
	if (mask & DZ_CD_MOREBITS_DIFF) mask += (uint64_t)*ptr++ << 8;
	if (mask & DZ_CD_MOREBITS1_DIFF) mask += (uint64_t)*ptr++ << 16;
	if (mask & DZ_CD_MOREBITS2_DIFF) mask += (uint64_t)*ptr++ << 24;
	if (mask & DZ_CD_MOREBITS3_DIFF) mask += (uint64_t)*ptr++ << 32;

	CPLUS(vel2,DZ_CD_VELOCITY2_DIFF);
	CPLUS(vel0,DZ_CD_VELOCITY0_DIFF);
	CPLUS(vel1,DZ_CD_VELOCITY1_DIFF);

	CPLUS_2BYTES(wpf,DZ_CD_WEAPONFRAME_DIFF,DZ_CD_WEAPONFRAME2_DIFF);
	if (mask & DZ_CD_ONGROUND_DIFF) newcd.uk10 = !oldcd.uk10;
	CPLUS(ang0,DZ_CD_PUNCH0_DIFF);
	CPLUS_2BYTES(am,DZ_CD_AMMO_DIFF,DZ_CD_AMMO2_DIFF);
	if (mask & DZ_CD_HEALTH_DIFF) { newcd.health += getshort(ptr); ptr += 2; }
	if (mask & DZ_CD_ITEMS_DIFF) { newcd.items ^= getlong(ptr); ptr += 4; }
	CPLUS_2BYTES(av,DZ_CD_ARMOR_DIFF,DZ_CD_ARMOR2_DIFF);

	CPLUS(pax,DZ_CD_IDEALPITCH_DIFF);
	CPLUS_2BYTES(sh,DZ_CD_SHELLS_DIFF,DZ_CD_SHELLS2_DIFF);
	CPLUS_2BYTES(nl,DZ_CD_NAILS_DIFF,DZ_CD_NAILS2_DIFF);
	CPLUS_2BYTES(rk,DZ_CD_ROCKETS_DIFF,DZ_CD_ROCKETS2_DIFF);
	CPLUS_2BYTES(wpm,DZ_CD_WEAPON_DIFF,DZ_CD_WEAPON2_DIFF);
	CPLUS(wp,DZ_CD_WEAPONINDEX_DIFF);
	if (mask & DZ_CD_INWATER_DIFF) newcd.uk11 = !oldcd.uk11;

	CPLUS(voz,DZ_CD_VIEWHEIGHT_DIFF);
	CPLUS_2BYTES(ce,DZ_CD_CELLS_DIFF,DZ_CD_CELLS2_DIFF);
	CPLUS(ang1,DZ_CD_PUNCH1_DIFF);
	CPLUS(ang2,DZ_CD_PUNCH2_DIFF);
	if (mask & DZ_CD_INVBIT_DIFF) newcd.invbit = !oldcd.invbit;
	CPLUS(weaponalpha,DZ_CD_WEAPONALPHA_DIFF);

	discard_msg(ptr-inptr);

	if ((*ptr & 0xf0) == DZ_IDENTIFIER_CLIENTDATA_FORCE)
	{
		mask = *ptr++;
		if (mask & DZ_CD_MOREBITS_FORCE) mask |= (uint64_t)*ptr++ << 8;
		newcd.force ^= mask & 0xff07;
		discard_msg(ptr-inptr);
	}

	create_clientdata_msg();
}

void demx_stopsound(void)
{
	copy_msg(3);
}

void demx_updatecolors(void)
{
	copy_msg(3);
}

void demx_particle(void)
{
	copy_msg(12);
}

void demx_damage(void)
{
	copy_msg(9);
}

void demx_spawnstatic(void)
{
	copy_msg(14);
}

void demx_spawnbinary(void)
{
	copy_msg(1);
}

void demx_spawnbaseline(void)
{
	uchar buf[32], *ptr = inptr+3;
	ent_t ent;
	int mask;
	uchar bits = 0;
	uchar version = *inptr;
	int16_t index;
	
	if (version == DEM_spawnbaseline2)
	{
		index = getshort(inptr+1);
		mask = *ptr++;
		if (mask & DZ_SB_MOREBITS) mask |= *ptr++ << 8;
		if (mask & DZ_SB_LARGEMODEL) bits |= B_LARGEMODEL;
		if (mask & DZ_SB_LARGEFRAME) bits |= B_LARGEFRAME;
		if (mask & DZ_SB_ALPHA) bits |= B_ALPHA;
	}
	else
	{
		assert(version == DEM_spawnbaseline);
		mask = getshort(inptr+1);
		sble = (sble + (mask & (MAX_ENT_OLD-1))) % MAX_ENT_OLD;
		index = sble;
		mask = mask >> 8;
	}

	memset(&ent,0,sizeof(ent_t));
	if (bits & B_LARGEMODEL)
		{ ent.modelindex = getshort(ptr); ptr += 2; }
	else
		{ ent.modelindex = *ptr++; }
	if (mask & DZ_SB_FRAME)
	{
		if (bits & B_LARGEFRAME)
			{ ent.frame = getshort(ptr); ptr += 2; }
		else
			{ ent.frame = *ptr++; }
	}
	if (mask & DZ_SB_COLORMAP) ent.colormap = *ptr++;
	if (mask & DZ_SB_SKIN) ent.skin = *ptr++;
	if (mask & DZ_SB_ORIGIN)
	{
		ent.org0 = getshort(ptr); ptr += 2;
		ent.org1 = getshort(ptr); ptr += 2;
		ent.org2 = getshort(ptr); ptr += 2;
	}
	if (mask & DZ_SB_ANGLE1) ent.ang1 = *ptr++;
	if (mask & DZ_SB_ANGLE0AND2) { ent.ang0 = *ptr++; ent.ang2 = *ptr++; }
	if (bits & B_ALPHA) { ent.transparency = *ptr++; }
	discard_msg(ptr-inptr);

	if (mask & DZ_SB_LARGEENTITY)
		/* version was set to spawnbaseline2 only to fit in the large entity, so
		   we have to reset it back to the normal spawnbaseline now. */
		{ version = DEM_spawnbaseline; }
	ptr = buf;
	*ptr++ = version;
	mask = cnvlong(index); memcpy(ptr,&mask,2); ptr += 2;
	if (version == DEM_spawnbaseline2) *ptr++ = bits;

	if (bits & B_LARGEMODEL)
		{ mask = cnvlong(ent.modelindex); memcpy(ptr,&mask,2); ptr += 2; }
	else
		{ *ptr++ = ent.modelindex; }

	if (bits & B_LARGEFRAME)
		{ mask = cnvlong(ent.frame); memcpy(ptr,&mask,2); ptr += 2; }
	else
		{ *ptr++ = ent.frame; }

	*ptr++ = ent.colormap;
	*ptr++ = ent.skin;
	mask = cnvlong(ent.org0); memcpy(ptr,&mask,2); ptr += 2;
	*ptr++ = ent.ang0;
	mask = cnvlong(ent.org1); memcpy(ptr,&mask,2); ptr += 2;
	*ptr++ = ent.ang1;
	mask = cnvlong(ent.org2); memcpy(ptr,&mask,2); ptr += 2;
	*ptr++ = ent.ang2;
	if (bits & B_ALPHA) { *ptr++ = ent.transparency; }
	insert_msg(buf,ptr-buf);

	base[index] = ent;
	copybaseline = 1;
}

extern uchar te_size[];

void demx_temp_entity(void)
{
	if (inptr[1] == 17)
		copy_msg(strlen((char*)inptr + 2) + 17);
	else
		copy_msg(te_size[inptr[1]]);
}

void demx_setpause(void)
{
	copy_msg(2);
}

void demx_signonnum(void)
{
	copy_msg(2);
}

void demx_killedmonster(void)
{
	copy_msg(1);
}

void demx_foundsecret(void)
{
	copy_msg(1);
}

void demx_spawnstaticsound(void)
{
	copy_msg(10);
}

void demx_intermission(void)
{
	copy_msg(1);
}

void demx_cdtrack(void)
{
	copy_msg(3);
}

void demx_sellscreen(void)
{
	copy_msg(1);
}

/* nehahra */
void demx_showlmp(void)
{
	uchar *ptr = inptr + 1;
	while (*ptr++);
	while (*ptr++);
	ptr += 2;
	*inptr = DEM_showlmp;
	copy_msg(ptr-inptr);
}
/* end nehahra */

/* new messages for PROTOCOL_FITZQUAKE */
void demx_fog(void)
{
	copy_msg(6);
}

void demx_spawnstatic2(void)
{
	uchar bits = inptr[1];
	int msgsize = 15;
	if (bits & B_LARGEMODEL) msgsize++;
	if (bits & B_LARGEFRAME) msgsize++;
	if (bits & B_ALPHA) msgsize++;
	copy_msg(msgsize);
}

void demx_spawnstaticsound2(void)
{
	copy_msg(11);
}
/* end PROTOCOL_FITZQUAKE */

void demx_updateentity(void)
{
	uchar buf[32], *ptr;
	uint64_t mask;
	int i, entity;
	int baseval = 0, prev;
	ent_t n, o;
	int32_t tmp;
	int masksize;

#ifndef GUI
	if (dem_decode_type == TYPE_DEMV1) { demv1_updateentity(); return; }
#endif
	lastent = 0;
	for (ptr = inptr+1; *ptr; ptr++)
	{
		if (*ptr == 0xff) { baseval += 0xfe; continue; }
		entity = baseval + *ptr;
		newent[entity].active = 1;
		while (entlink[lastent] <= entity) lastent = entlink[lastent];
		if (lastent < entity)
		{
			entlink[entity] = entlink[lastent];
			entlink[lastent] = entity;
		}
	}

	for (prev = 0, i = entlink[0], ptr++; i < MAX_ENT; i = entlink[i])
	{
		newent[i].org0 += newent[i].od0;
		newent[i].org1 += newent[i].od1;
		newent[i].org2 += newent[i].od2;

		if (!newent[i].active) { prev = i; continue; }

		mask = *ptr++;

		if (mask == DZ_UE_MOREBITS_DIFF)
		{
			oldent[i] = newent[i] = base[i];
			entlink[prev] = entlink[i];
			continue;
		}

		prev = i;

		if (mask == 0x00) { newent[i].active = 0; continue; }

		if (mask & DZ_UE_MOREBITS_DIFF) mask += (uint64_t)*ptr++ << 8;
		if (mask & DZ_UE_MOREBITS2_DIFF) mask += (uint64_t)*ptr++ << 16;

		n = newent[i];
		o = oldent[i];

		if (mask & DZ_UE_ORIGIN2_DIFF)
			{ n.od2 = bplus(*ptr++,o.od2); n.org2 = o.org2 + n.od2; }
		if (mask & DZ_UE_ORIGIN2_MOREBITS_DIFF)
			{ n.org2 = getshort(ptr); ptr += 2; n.od2 = n.org2 - o.org2; }
		if (mask & DZ_UE_ORIGIN1_DIFF)
			{ n.od1 = bplus(*ptr++,o.od1); n.org1 = o.org1 + n.od1; }
		if (mask & DZ_UE_ORIGIN1_MOREBITS_DIFF)
			{ n.org1 = getshort(ptr); ptr += 2; n.od1 = n.org1 - o.org1; }
		if (mask & DZ_UE_ORIGIN0_DIFF)
			{ n.od0 = bplus(*ptr++,o.od0); n.org0 = o.org0 + n.od0; }
		if (mask & DZ_UE_ORIGIN0_MOREBITS_DIFF)
			{ n.org0 = getshort(ptr); ptr += 2; n.od0 = n.org0 - o.org0; }

		if (mask & DZ_UE_ANGLE0_DIFF) n.ang0 = bplus(*ptr++,o.ang0);
		if (mask & DZ_UE_ANGLE1_DIFF) n.ang1 = bplus(*ptr++,o.ang1);
		if (mask & DZ_UE_ANGLE2_DIFF) n.ang2 = bplus(*ptr++,o.ang2);
		if (mask & DZ_UE_FRAME_SINGLE_DIFF) n.frame = o.frame+1;
		if (mask & DZ_UE_FRAME_NORMAL_DIFF)
		{
			if (o.frame & 0xff00) n.frame = bplus(*ptr++,o.frame);
			else n.frame = (uchar)bplus(*ptr++,o.frame);
		}
		if (mask & DZ_UE_FRAME2_DIFF)
			{ n.frame = getshort(ptr); ptr += 2; }

		if (mask & DZ_UE_EFFECTS_DIFF) n.effects = *ptr++;
		if (mask & DZ_UE_MODEL_DIFF)
			{ n.modelindex &= 0xff00; n.modelindex |= *ptr++; }
		if (mask & DZ_UE_MODEL2_DIFF)
			{ n.modelindex &= 0x00ff; n.modelindex |= (*ptr++ << 8); }
		if (mask & DZ_UE_NOLERP_DIFF) n.newbit = !o.newbit;
		if (mask & DZ_UE_COLORMAP_DIFF) n.colormap = *ptr++;
		if (mask & DZ_UE_SKIN_DIFF) n.skin = *ptr++;
	/* nehahra */
		if (mask & DZ_UE_NEHAHRA_ALPHA_DIFF && protocol == PROTOCOL_NETQUAKE)
			{ n.alpha = getfloat(ptr); ptr += 4; }
		if (mask & DZ_UE_NEHAHRA_FULLBRIGHT_DIFF && protocol == PROTOCOL_NETQUAKE)
			n.fullbright = *ptr++;
	/* PROTOCOL_FITZQUAKE */
		if (mask & DZ_UE_ALPHA_DIFF && protocol != PROTOCOL_NETQUAKE)
			n.transparency = *ptr++;
		if (mask & DZ_UE_SCALE_DIFF && protocol != PROTOCOL_NETQUAKE)
			n.scale = *ptr++;
		if (mask & DZ_UE_LERPFINISH_DIFF) n.lerpfinish = *ptr++;

		newent[i] = n;
	}

	if (*ptr == DZ_IDENTIFIER_UPDATEENTITY_FORCE)
	{
		ptr++;
		while ((mask = getshort(ptr)))
		{
			ptr += 2;
			mask &= 0xffff;
			if (mask & DZ_UE_MOREBITS_FORCE) mask |= (uint64_t)*ptr++ << 16;
			if (protocol != PROTOCOL_NETQUAKE && (mask & DZ_UE_MOREBITS2_FORCE))
				mask |= (uint64_t)*ptr++ << 24;
			entity = mask & 0x3ff;
			newent[entity].force ^= mask & 0xfffffc00;
		}
		ptr += 2;
	}

	if (*ptr == DZ_IDENTIFIER_UPDATEENTITY2_FORCE)
	{
		ptr++;
		while ((mask = getshort(ptr)))
		{
			ptr += 2;
			mask &= 0xffff;
			mask |= (uint64_t)*ptr++ << 16;
			if (mask & (DZ_UE_MOREBITS_FORCE << 8))
				mask |= (uint64_t)*ptr++ << 24;
			if (protocol != PROTOCOL_NETQUAKE && (mask & ((uint64_t)DZ_UE_MOREBITS2_FORCE << 8)))
				mask |= (uint64_t)*ptr++ << 32;
			entity = mask & (MAX_ENT - 1);
			newent[entity].force ^= (mask & ~(uint64_t)(MAX_ENT-1)) >> 8;
		}
		ptr += 2;
	}

	discard_msg(ptr-inptr);

	for (i = entlink[0]; i < MAX_ENT; i = entlink[i])
	{
		ent_t n = newent[i], b = base[i];

		ptr = buf+3;
		mask = U_SIGNAL;

		if (i > 0xff || (n.force & DZ_UE_LONGENTITY_FORCE))
		{
			tmp = cnvlong(i);
			memcpy(ptr,&tmp,2);
			ptr += 2;
			mask |= U_LONGENTITY;
		}
		else
			*ptr++ = i;

		#define BDIFF(x,bit,bit2) \
			if ((n.x) != (b.x) || n.force & bit2) \
				{ *ptr++ = (n.x); mask |= bit; }
		#define BDIFF_WITH_DEFAULT(x,def,bit,bit2) \
			if (((n.x) != (b.x) && (n.x) != def) || n.force & bit2) \
				{ *ptr++ = (n.x); mask |= bit; }

		BDIFF(modelindex & 0x00ff,U_MODEL,DZ_UE_MODEL_FORCE);
		BDIFF(frame & 0x00ff,U_FRAME,DZ_UE_FRAME_FORCE);
		BDIFF(colormap,U_COLORMAP,DZ_UE_COLORMAP_FORCE);
		BDIFF(skin,U_SKIN,DZ_UE_SKIN_FORCE);
		BDIFF(effects,U_EFFECTS,DZ_UE_EFFECTS_FORCE);
		if (n.org0 != b.org0 || n.force & DZ_UE_ORIGIN0_FORCE)
		    { mask |= U_ORIGIN0; tmp = cnvlong(n.org0);
		      memcpy(ptr,&tmp,2); ptr += 2; }
		BDIFF(ang0,U_ANGLE0,DZ_UE_ANGLE0_FORCE);
		if (n.org1 != b.org1 || n.force & DZ_UE_ORIGIN1_FORCE)
		    { mask |= U_ORIGIN1; tmp = cnvlong(n.org1);
		      memcpy(ptr,&tmp,2); ptr += 2; }
		BDIFF(ang1,U_ANGLE1,DZ_UE_ANGLE1_FORCE);
		if (n.org2 != b.org2 || n.force & DZ_UE_ORIGIN2_FORCE)
		    { mask |= U_ORIGIN2; tmp = cnvlong(n.org2);
		      memcpy(ptr,&tmp,2); ptr += 2; }
		BDIFF(ang2,U_ANGLE2,DZ_UE_ANGLE2_FORCE);
/* nehahra */
		if (protocol == PROTOCOL_NETQUAKE && (n.force & DZ_UE_TRANS_FORCE))
		{
			float f = 1;

			if (n.fullbright)
				f = 2;
			memcpy(&tmp, &f, sizeof(tmp));
			tmp = cnvlong(tmp);
			memcpy(ptr, &tmp, 4);
			memcpy(&tmp, &n.alpha, sizeof(tmp));
			tmp = cnvlong(tmp);
			memcpy(ptr + 4, &tmp, 4);
			ptr += 8;
			if (f == 2)
			{
				f = (char)(n.fullbright - 1);
				memcpy(&tmp, &f, sizeof(tmp));
				tmp = cnvlong(tmp);
				memcpy(ptr, &tmp, 4);
				ptr += 4;
			}
			mask |= U_TRANS;
		}
/* PROTOCOL_FITZQUAKE */
		if (protocol != PROTOCOL_NETQUAKE)
			{ BDIFF(transparency,U_ALPHA,DZ_UE_ALPHA_FORCE); }
		BDIFF(scale,U_SCALE,DZ_UE_SCALE_FORCE);
		BDIFF_WITH_DEFAULT(frame >> 8,0,U_FRAME2,DZ_UE_FRAME2_FORCE);
		BDIFF_WITH_DEFAULT(modelindex >> 8,0,U_MODEL2,DZ_UE_MODEL2_FORCE);
		BDIFF(lerpfinish,U_LERPFINISH,DZ_UE_LERPFINISH_FORCE);
		
		if (n.newbit) mask |= U_NOLERP;
		masksize = 1;
		if (mask & 0xffff00) { mask |= U_MOREBITS; masksize = 2; }
		if (mask & 0xff0000) { mask |= U_EXTEND1; masksize = 3; }
		buf[0] = mask & 0xff;
		buf[1] = (mask & 0xff00) >> 8;
		buf[2] = (mask & 0xff0000) >> 16;
		if (masksize != 3)
			{ memmove(buf+masksize,buf+3,ptr-buf-3); ptr -= (3-masksize); }
		insert_msg(buf,ptr-buf);

		oldent[i] = newent[i];
	}

}

void (* const demx_message[])(void) = {
	demx_nop, demx_disconnect, demx_updatestat, demx_version,
	demx_setview, demx_sound, demx_time, demx_string, demx_string,
	demx_setangle, demx_serverinfo, demx_lightstyle, demx_updatename,
	demx_updatefrags, demx_clientdata, demx_stopsound, demx_updatecolors,
	demx_particle, demx_damage, demx_spawnstatic, demx_spawnbinary,
	demx_spawnbaseline, demx_temp_entity, demx_setpause, demx_signonnum,
	demx_string, demx_killedmonster, demx_foundsecret,
	demx_spawnstaticsound, demx_intermission, demx_string,
	demx_cdtrack, demx_sellscreen, demx_string, demx_longtime,
	demx_string, demx_string, demx_showlmp,	/* nehahra */
/* New messages for PROTOCOL_FITZQUAKE */
	NULL, NULL, demx_fog, demx_spawnbaseline, demx_spawnstatic2,
	demx_spawnstaticsound2
};


void dem_uncompress_init (int type)
{
	dem_decode_type = -type;
	memset(&base,0,sizeof(ent_t)*MAX_ENT);
	memset(&oldent,0,sizeof(ent_t)*MAX_ENT);
	memset(&oldcd,0,sizeof(cdata_t));
	oldcd.voz = 22;
	oldcd.items = 0x4001;
	entlink[0] = MAX_ENT;
	cam0 = cam1 = cam2 = 0;
	copybaseline = 0;
	dem_gametime = 0;
	maxent = 0;
	sble = 0;
}
	
uInt dem_uncompress_block(void)
{
	long a1;
	uchar cfields;
#ifdef GUI
	int uemask = DZ_IDENTIFIER_UPDATEENTITY_DIFF;
	int cdmask = DZ_IDENTIFIER_CLIENTDATA_DIFF;
#else
	int uemask = (dem_decode_type == TYPE_DEMV1)? 0x80 : DZ_IDENTIFIER_UPDATEENTITY_DIFF;
	int cdmask = (dem_decode_type == TYPE_DEMV1)? 0xf0 : DZ_IDENTIFIER_CLIENTDATA_DIFF;
#endif
	cfields = *inptr++;

	if (cfields & 1) { cam0 += getlong(inptr); inptr += 4; }
	if (cfields & 2) { cam1 += getlong(inptr); inptr += 4; }
	if (cfields & 4) { cam2 += getlong(inptr); inptr += 4; }

	outlen = 0;
	insert_msg(&a1,4);
	a1 = cnvlong(cam0); insert_msg(&a1,4);
	a1 = cnvlong(cam1); insert_msg(&a1,4);
	a1 = cnvlong(cam2); insert_msg(&a1,4);

	dem_updateframe = 0;
	while (*inptr)
	{
		if (dem_error) return 0;
		if ((*inptr & 0xf8) == uemask)
			demx_updateentity();
		else
		{
#ifndef GUI
			if (dem_updateframe)
				{ demv1_dxentities(); dem_updateframe = 0; }
#endif
			if (*inptr && *inptr <= DEM_spawnstaticsound2)
			{
				if (demx_message[*inptr - 1])
					demx_message[*inptr - 1]();
				else
					dem_error = 1;
			}
			else if ((*inptr & 0xf0) == cdmask) 
				demx_clientdata();
			else if ((*inptr & 0xf8) == DZ_IDENTIFIER_SOUND ||
			         (*inptr & 0xe0) == DZ_IDENTIFIER_SOUND_MOREBITS)
				demx_sound();
			else if (*inptr >= 0x80)
			{
				if (!dem_copy_ue())
					return 0;
			}
			else
				return 0;
		}
	}
#ifndef GUI
	if (dem_updateframe) demv1_dxentities();
#endif
	outlen -= 16;
	outlen = cnvlong(outlen);
	memcpy(outblk,&outlen,4);
	Outfile_Write(outblk,cnvlong(outlen)+16);

	if (copybaseline)
	{
		copybaseline = 0;
		memcpy(oldent,base,sizeof(ent_t)*MAX_ENT);
		memcpy(newent,base,sizeof(ent_t)*MAX_ENT);
	}

	return inptr-inblk+1;
}

uInt dem_uncompress (uInt maxsize)
{
	uInt blocksize = 0;
	inptr = inblk;
	if (dem_decode_type < 0) 
	{
		dem_decode_type = -dem_decode_type;
		while (inptr[blocksize] != '\n' && blocksize < 12)
			blocksize++;

		if (blocksize == 12)	/* seriously corrupt! */
			return 0;

		Outfile_Write(inblk, ++blocksize);
		inptr += blocksize;
	}
	while (blocksize < 16000 && blocksize < maxsize)
	{
		if (AbortOp)
			return 0;
		if (*inptr == 0xff)
		{
			uInt len = getlong(inptr+1);
			if (p_blocksize - blocksize - 5 < len)
				return blocksize;
			Outfile_Write(inptr + 5,len);
			blocksize = inptr - inblk + len + 5;
		}
		else
			blocksize = dem_uncompress_block();
		if (!blocksize)
			return 0;	/* corrupt encoding */
		inptr++;
	}
	return blocksize;
}

int dem_copy_ue(void)
{	/* 2.10: changed this to look more like uwe's demospecs */
	unsigned short mask = inptr[0] & 0x7f;
	int len = 1;

	if (mask & U_MOREBITS)
	{
		mask |= inptr[len++] << 8;
		if (protocol == PROTOCOL_NETQUAKE && (mask & U_TRANS))
			return 0;
	}
	if (protocol != PROTOCOL_NETQUAKE && (mask & U_EXTEND1))
		{ mask |= inptr[len++] << 16; }
	if (mask & U_EXTEND2) return 1;  /* unsupported */

	if (mask & U_LONGENTITY) len++;	/* entity number */
	if (mask & U_MODEL) len++;	/* model index */
	if (mask & U_FRAME) len++;	/* frame */
	if (mask & U_COLORMAP) len++;	/* colormap */
	if (mask & U_SKIN) len++;	/* skin */
	if (mask & U_EFFECTS) len++;	/* effects */
	if (mask & U_ORIGIN0) len += 2;/* origin[0] */
	if (mask & U_ANGLE0) len++;	/* angles[0] */
	if (mask & U_ORIGIN1) len += 2;/* origin[1] */
	if (mask & U_ANGLE1) len++;	/* angles[1] */
	if (mask & U_ORIGIN2) len += 2;/* origin[2] */
	if (mask & U_ANGLE2) len++;	/* angles[2] */
	if (mask & U_ALPHA) len++;
	if (mask & U_SCALE) len++;
	if (mask & U_FRAME2) len++;
	if (mask & U_MODEL2) len++;
	if (mask & U_LERPFINISH) len++;
	copy_msg(len + 1);	/* add one more for entity number */
	return 1;
}


#undef CPLUS
#define CPLUS(x,bit) if (mask & bit) { newcd.x = bplus(*ptr++,oldcd.x); }

void demv1_clientdata(void)
{
	uchar *ptr = inptr;
	int mask = *ptr++;

	if (mask & 0x01) mask += *ptr++ << 8;
	if (mask & 0x0100) mask += *ptr++ << 16;
	if (mask & 0x010000) mask += *ptr++ << 24;

	CPLUS(voz,0x01000000);
	CPLUS(pax,0x00100000);
	CPLUS(ang0,0x08000000);
	CPLUS(ang1,0x04000000);
	CPLUS(ang2,0x02000000);
	CPLUS(vel0,0x00000008);
	CPLUS(vel1,0x00000004);
	CPLUS(vel2,0x00000002);
	if (mask & 0x00008000) newcd.uk10 = !oldcd.uk10;
	if (mask & 0x00400000) newcd.uk11 = !oldcd.uk11;
	if (mask & 0x10000000) newcd.invbit = !oldcd.invbit;
	if (mask & 0x00200000)
	{
		newcd.items += getlong(ptr);
		ptr += 4;
	}
	CPLUS(wpf,0x00004000);
	CPLUS(av,0x00080000);
	CPLUS(wpm,0x00020000);
	if (mask & 0x00040000)
	{
		newcd.health += getshort(ptr);
		ptr += 2;
	}
	CPLUS(am,0x00002000);
	CPLUS(sh,0x00001000);
	CPLUS(nl,0x00000800);
	CPLUS(rk,0x00000400);
	CPLUS(ce,0x00800000);
	CPLUS(wp,0x00000200);

	discard_msg(ptr-inptr);

	if ((*ptr & 0xf0) == 0xe0)
	{
		mask = *ptr++;
		if (mask & 0x08) mask |= *ptr++ << 8;
		newcd.force ^= mask & 0xff07;
		discard_msg(ptr-inptr);
	}
	
	create_clientdata_msg();
}

void demv1_updateentity(void)
{
	uchar *ptr = inptr+1;
	uchar code = *inptr;
	int mask, entity;
	ent_t n, o;

	dem_updateframe = 1;

	if (code == 0x82) { discard_msg(1); return; }

	if (code == 0x83)
	{
		while ((entity = getshort(ptr)))
		{
			ptr += 2;
			memcpy(newent+entity,base+entity,sizeof(ent_t));
			memcpy(oldent+entity,base+entity,sizeof(ent_t));
		}
		discard_msg(ptr-inptr+2);
		return;
	}

	if (code == 0x84)
	{
		while ((mask = getshort(ptr)))
		{
			ptr += 2;
			mask &= 0xffff;
			if (mask & DZ_UE_MOREBITS_FORCE) mask |= *ptr++ << 16;
			entity = mask & 0x3ff;
			if (entity > maxent) maxent = entity;
			newent[entity].force ^= mask & 0xfffc00;
		}
		discard_msg(ptr-inptr+2);
		return;
	}

	for (;;)
	{
		if (code == 0x81)
		{
			mask = (*ptr++ << 8) + 1;
			code = 0x80;
		}
		else
		{
			mask = getshort(ptr) & 0xffff;
			ptr += 2;
		}

		if (mask & 0x8000) mask += (*ptr++) << 16;
		if (mask & 0x800000) mask += (*ptr++) << 24;

		entity = mask & 0x1ff;
		if (mask & 0x08000000) entity += 0x200; 
		if (entity > maxent) maxent = entity;
		if (!entity) break;

		n = newent[entity];
		o = oldent[entity];
		n.present = 1;
		if (mask & 0x010000) n.modelindex = *ptr++;
		if (mask & 0x0200) n.frame = o.frame+1;
		if (mask & 0x080000) n.frame = bplus(*ptr++,o.frame);
		if (mask & 0x01000000) n.colormap = *ptr++;
		if (mask & 0x02000000) n.skin = *ptr++;
		if (mask & 0x04000000) n.effects = *ptr++;
		if (mask & 0x0400) n.org0 = bplus(*ptr++,o.org0);
		if (mask & 0x100000) { n.org0 = getshort(ptr); ptr += 2; }
		if (mask & 0x2000) n.ang0 = bplus(*ptr++,o.ang0);
		if (mask & 0x0800) n.org1 = bplus(*ptr++,o.org1);
		if (mask & 0x200000) { n.org1 = getshort(ptr); ptr += 2; }
		if (mask & 0x4000) n.ang1 = bplus(*ptr++,o.ang1);
		if (mask & 0x1000) n.org2 = bplus(*ptr++,o.org2);
		if (mask & 0x400000) { n.org2 = getshort(ptr); ptr += 2; }
		if (mask & 0x020000) n.ang2 = bplus(*ptr++,o.ang2);
		if (mask & 0x040000) n.newbit = !o.newbit;
		newent[entity] = n;
	}

	discard_msg(ptr-inptr);
}

void demv1_dxentities(void)
{
	uchar buf[32];
	uchar *ptr;
	long tmp;
	int i, mask;

	for (i = 1; i <= maxent; i++)
	{
		ent_t n = newent[i], b = base[i];

		if (!n.present) continue;
		ptr = buf+2;
		mask = U_SIGNAL;

		if (i > 0xff || (n.force & DZ_UE_LONGENTITY_FORCE))
		{
			tmp = cnvlong(i);
			memcpy(ptr,&tmp,2);
			ptr += 2;
			mask |= U_LONGENTITY;
		}
		else
			*ptr++ = i;

		#undef BDIFF
		#define BDIFF(x,bit,bit2) \
			if (n.x != b.x || n.force & bit2) \
				{ *ptr++ = n.x; mask |= bit; }

		BDIFF(modelindex,U_MODEL,DZ_UE_MODEL_FORCE);
		BDIFF(frame,U_FRAME,DZ_UE_FRAME_FORCE);
		BDIFF(colormap,U_COLORMAP,DZ_UE_COLORMAP_FORCE);
		BDIFF(skin,U_SKIN,DZ_UE_SKIN_FORCE);
		BDIFF(effects,U_EFFECTS,DZ_UE_EFFECTS_FORCE);
		if (n.org0 != b.org0 || n.force & DZ_UE_ORIGIN0_FORCE)
		    { mask |= U_ORIGIN0; tmp = cnvlong(n.org0);
		      memcpy(ptr,&tmp,2); ptr += 2; }
		BDIFF(ang0,U_ANGLE0,DZ_UE_ANGLE0_FORCE);
		if (n.org1 != b.org1 || n.force & DZ_UE_ORIGIN1_FORCE)
		    { mask |= U_ORIGIN1; tmp = cnvlong(n.org1);
		      memcpy(ptr,&tmp,2); ptr += 2; }
		BDIFF(ang1,U_ANGLE1,DZ_UE_ANGLE1_FORCE);
		if (n.org2 != b.org2 || n.force & DZ_UE_ORIGIN2_FORCE)
		    { mask |= U_ORIGIN2; tmp = cnvlong(n.org2);
		      memcpy(ptr,&tmp,2); ptr += 2; }
		BDIFF(ang2,U_ANGLE2,DZ_UE_ANGLE2_FORCE);
		if (n.newbit) mask |= U_NOLERP;

		if (mask & 0xff00) mask |= U_MOREBITS;
		buf[0] = mask & 0xff;
		buf[1] = (mask & 0xff00) >> 8;
		if (!(mask & U_MOREBITS)) { memmove(buf+1,buf+2,ptr-buf-2); ptr--; }
		insert_msg(buf,ptr-buf);
		memcpy(oldent+i,newent+i,sizeof(ent_t));
	}

}


	// 残ってる分をflush
bool CDzTool::demDecode( unsigned int siz, int type )
{
	unsigned int readptr = 0;
	unsigned int inlen = 0;

	if( !inblk || !outblk )
		return false;
	dem_error = 0;
	dem_uncompress_init( type );
	while( readptr < siz )
	{
		unsigned int remaining;
		unsigned int maxsize;
		unsigned int blocksize;

		if( dem_error )
			return false;
		remaining = siz - readptr - inlen;
		if( remaining > 0 )
		{
			int toread = (int)(P_BLOCKSIZE - inlen);
			int got;
			if( (unsigned int)toread > remaining )
				toread = (int)remaining;
			got = read_from_zlib( toread,inblk+inlen,(unsigned int)toread );
			if( got <= 0 )
				return false;
			inlen += (unsigned int)got;
		}
		if( inlen == 0 )
			return false;
		maxsize = siz - readptr;
		if( maxsize > inlen )
			maxsize = inlen;
		blocksize = dem_uncompress( maxsize );
		if( !blocksize || dem_error || blocksize > inlen )
			return false;
		if( blocksize != inlen )
			memmove( inblk,inblk+blocksize,inlen-blocksize );
		inlen -= blocksize;
		readptr += blocksize;
	}
	return !dem_error;
}
