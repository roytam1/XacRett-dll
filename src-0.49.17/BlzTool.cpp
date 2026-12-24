
#include "stdafx.h"
#include "BlzTool.h"


/*
 * The block-size used to process data.
 */
#define BLOCK_SIZE (56u*1024u)
/* BriefLZ 1.30 default block size is 1 MiB; cap accepted blocks for safety. */
#define MAX_BLOCK_SIZE (256u*1024u*1024u)

/*
 * The size of the block header.
 */
#define HEADER_SIZE (6*4)

/*
 * Unsigned char type.
 */
typedef unsigned char byte;

/*
 * Get the low-order 8 bits of a value.
 */
#if CHAR_BIT == 8
# define octet(v) ((byte) (v))
#else
# define octet(v) ((v) & 0x00ffu)
#endif




bool CBlzTool::Check( const char* fname, unsigned long fsize )
{
    BLZHEADER info;
    return parse_header(CTool::common_buf, fsize, &info);
}

bool CBlzTool::Extract( const char* packedname, const char* ddir )
{
	byte header[HEADER_SIZE];
    FILE *newfile;
    FILE *packedfile;
    unsigned long insize = 0, outsize = 0;
    static const char rotator[] = "-\\|/";
    unsigned int counter = 0;
	char newname[MAX_PATH];

    byte *data = NULL, *packed = NULL;
    size_t data_cap = 0, packed_cap = 0;

    /* open input file */
    if ((packedfile = fopen(packedname, "rb")) == NULL)
    {
        //printf("ERR: unable to open input file\n");
    	free(packed);
    	free(data);
        return false;
    }

	kiutil::getOriginalName( newname,packedname,
			0==stricmp(kiutil::pathExt(packedname),"blz") ? NULL : "unblz" );

	if (m_Endflg) return true;//追加 By Bonty
	//ワイルドカード処理
	if (!CheckStr(kiutil::pathName(newname)))//追加 By Bonty
	{
		free(packed);
    	free(data);
		fclose(packedfile);
		return true;
	}
    /* create output file */
    kiutil::pathMake83(newname);
    if ((newfile = fopen(newname, "wb")) == NULL)
    {
    	free(packed);
    	free(data);
		fclose(packedfile);
        //printf("ERR: unable to open output file\n");
        return false;
    }

	bool ret=false;
    /* while we are able to read a header from input file .. */
    while (fread(header, 1, sizeof(header), packedfile) == sizeof(header))
    {
        size_t hdr_packedsize, hdr_depackedsize, depackedsize;
        BLZHEADER info;
        unsigned long pcrc, ucrc, crc;

        /* verify values in header */
        if (!parse_header(header, sizeof(header), &info))
        {
            //printf("ERR: invalid header in compressed file\n");
            goto endline;
        }

        /* get compressed and original size from header */
        hdr_packedsize   = (size_t) info.packedsize;
        hdr_depackedsize = (size_t) info.depackedsize;

        if (hdr_packedsize > packed_cap)
        {
            byte *tmp = (byte *) realloc(packed, hdr_packedsize);
            if (tmp == NULL)
                goto endline;
            packed = tmp;
            packed_cap = hdr_packedsize;
        }
        if (hdr_depackedsize > data_cap)
        {
            byte *tmp = (byte *) realloc(data, hdr_depackedsize);
            if (tmp == NULL)
                goto endline;
            data = tmp;
            data_cap = hdr_depackedsize;
        }

        /* read compressed data */
        if (hdr_packedsize != 0 &&
            fread(packed, 1, hdr_packedsize, packedfile) != hdr_packedsize)
        {
            //printf("ERR: error reading block from compressed file\n");
            goto endline;
        }

        /* check CRC32 of compressed data (0 means absent in BriefLZ 1.30) */
        pcrc = info.packedcrc;
        if (pcrc != 0 || !info.big_endian)
        {
            crc = blz_crc32(packed, (unsigned int) hdr_packedsize, 0);
            if (pcrc != crc)
            {
                //printf("ERR: compressed data crc error\n");
                goto endline;
            }
        }

        /* decompress data */
        depackedsize = blz_depack(packed, data, (unsigned int) hdr_depackedsize,
                                  (unsigned int) hdr_packedsize);

        /* check for decompression error */
        if (depackedsize != hdr_depackedsize)
        {
            //printf("ERR: an error occured while decompressing\n");
            goto endline;
        }

        /* check CRC32 of decompressed data (0 means absent in BriefLZ 1.30) */
        ucrc = info.depackedcrc;
        if (ucrc != 0 || !info.big_endian)
        {
            crc = blz_crc32(data, (unsigned int) depackedsize, 0);
            if (ucrc != crc)
            {
                //printf("ERR: decompressed file crc error\n");
                goto endline;
            }
        }

        /* write decompressed data */
        if (depackedsize != 0)
            fwrite(data, 1, depackedsize, newfile);

        /* sum input and output size */
        insize  += hdr_packedsize + sizeof(header);
        outsize += depackedsize;
    }
	ret=true;

endline:
    /* close files */
    fclose(packedfile);
    fclose(newfile);
    if (!ret) DeleteFile(newname);

    /* free memory */
    free(packed);
    free(data);

    return ret;
}


const unsigned int CBlzTool::blz_crctab_n[16] = {
   0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190,
   0x6b6b51f4, 0x4db26158, 0x5005713c, 0xedb88320, 0xf00f9344,
   0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278,
   0xbdbdf21c
};

unsigned int CBlzTool::blz_crc32(const void *source,
                             unsigned int length,
                             unsigned int initial_crc32)
{
   const unsigned char *buf = (const unsigned char *)source;
   unsigned int crc = initial_crc32 ^ 0xffffffffu;
   unsigned int i;

   if (length == 0) return 0;

   for (i = 0; i < length; ++i)
   {
      crc ^= buf[i];
      crc = blz_crctab_n[crc & 0x0f] ^ (crc >> 4);
      crc = blz_crctab_n[crc & 0x0f] ^ (crc >> 4);
   }

   return crc ^ 0xffffffffu;
}
unsigned long CBlzTool::get_uint32(const byte *p, int big_endian)
{
    if (big_endian)
    {
        return ((unsigned long) octet(p[0]) << 24) |
               ((unsigned long) octet(p[1]) << 16) |
               ((unsigned long) octet(p[2]) <<  8) |
               ((unsigned long) octet(p[3])      );
    }
    return ((unsigned long) octet(p[3]) << 24) |
           ((unsigned long) octet(p[2]) << 16) |
           ((unsigned long) octet(p[1]) <<  8) |
           ((unsigned long) octet(p[0])      );
}
bool CBlzTool::parse_header(const byte *header, unsigned long fsize, BLZHEADER *info)
{
    int big_endian;
    unsigned long max_block;

    if (fsize < HEADER_SIZE) return false;
    if (header[0] != 0x62 || header[1] != 0x6C ||
        header[2] != 0x7A || header[3] != 0x1A)
        return false;

    if (get_uint32(header + 1*4, 0) == 1)
        big_endian = 0; /* BriefLZ 1.00 blzpack: little-endian fields */
    else if (get_uint32(header + 1*4, 1) == 1)
        big_endian = 1; /* BriefLZ 1.30 blzpack: big-endian fields */
    else
        return false;

    info->big_endian = big_endian;
    info->packedsize = get_uint32(header + 2*4, big_endian);
    info->packedcrc = get_uint32(header + 3*4, big_endian);
    info->depackedsize = get_uint32(header + 4*4, big_endian);
    info->depackedcrc = get_uint32(header + 5*4, big_endian);

    max_block = big_endian ? MAX_BLOCK_SIZE : BLOCK_SIZE;
    if (info->depackedsize > max_block)
        return false;
    if (info->packedsize > blz_max_packed_size((unsigned int) info->depackedsize))
        return false;
    return true;
}
unsigned int CBlzTool::blz_max_packed_size(unsigned int length)
{
   /* return max compressed size */
   return length + length/8 + 64;
}
static const unsigned char blz_gamma_lookup[256][2] = {
	/* 00xxxxxx = 2 */
	{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2},
	{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2},
	{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2},
	{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2},
	{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2},
	{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2},
	{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2},
	{2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2}, {2, 2},

	/* 0100xxxx = 4 */
	{4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4},
	{4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4}, {4, 4},

	/* 010100xx = 8 */
	{8, 6}, {8, 6}, {8, 6}, {8, 6},

	/* 01010100 = 16  01010101 = 16+ 01010110 = 17  01010111 = 17+ */
	{16, 8}, {16, 0}, {17, 8}, {17, 0},

	/* 010110xx = 9 */
	{9, 6}, {9, 6}, {9, 6}, {9, 6},

	/* 01011100 = 18  01011101 = 18+ 01011110 = 19  01011111 = 19+ */
	{18, 8}, {18, 0}, {19, 8}, {19, 0},

	/* 0110xxxx = 5 */
	{5, 4}, {5, 4}, {5, 4}, {5, 4}, {5, 4}, {5, 4}, {5, 4}, {5, 4},
	{5, 4}, {5, 4}, {5, 4}, {5, 4}, {5, 4}, {5, 4}, {5, 4}, {5, 4},

	/* 011100xx = 10 */
	{10, 6}, {10, 6}, {10, 6}, {10, 6},

	/* 01110100 = 20  01110101 = 20+ 01110110 = 21  01110111 = 21+ */
	{20, 8}, {20, 0}, {21, 8}, {21, 0},

	/* 011110xx = 11 */
	{11, 6}, {11, 6}, {11, 6}, {11, 6},

	/* 01111100 = 22  01111101 = 22+ 01111110 = 23  01111111 = 23+ */
	{22, 8}, {22, 0}, {23, 8}, {23, 0},

	/* 10xxxxxx = 3 */
	{3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2},
	{3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2},
	{3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2},
	{3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2},
	{3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2},
	{3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2},
	{3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2},
	{3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2}, {3, 2},

	/* 1100xxxx = 6 */
	{6, 4}, {6, 4}, {6, 4}, {6, 4}, {6, 4}, {6, 4}, {6, 4}, {6, 4},
	{6, 4}, {6, 4}, {6, 4}, {6, 4}, {6, 4}, {6, 4}, {6, 4}, {6, 4},

	/* 110100xx = 12 */
	{12, 6}, {12, 6}, {12, 6}, {12, 6},

	/* 11010100 = 24  11010101 = 24+ 11010110 = 25  11010111 = 25+ */
	{24, 8}, {24, 0}, {25, 8}, {25, 0},

	/* 110110xx = 13 */
	{13, 6}, {13, 6}, {13, 6}, {13, 6},

	/* 11011100 = 26  11011101 = 26+ 11011110 = 27  11011111 = 27+ */
	{26, 8}, {26, 0}, {27, 8}, {27, 0},

	/* 1110xxxx = 7 */
	{7, 4}, {7, 4}, {7, 4}, {7, 4}, {7, 4}, {7, 4}, {7, 4}, {7, 4},
	{7, 4}, {7, 4}, {7, 4}, {7, 4}, {7, 4}, {7, 4}, {7, 4}, {7, 4},

	/* 111100xx = 14 */
	{14, 6}, {14, 6}, {14, 6}, {14, 6},

	/* 11110100 = 28  11110101 = 28+ 11110110 = 29  11110111 = 29+ */
	{28, 8}, {28, 0}, {29, 8}, {29, 0},

	/* 111110xx = 15 */
	{15, 6}, {15, 6}, {15, 6}, {15, 6},

	/* 11111100 = 30  11111101 = 30+ 11111110 = 31  11111111 = 31+ */
	{30, 8}, {30, 0}, {31, 8}, {31, 0}
};

int CBlzTool::blz_getbit(BLZDEPACKDATA *ud)
{
   unsigned int bit;

   /* check if tag is empty */
   if (!ud->bitcount--)
   {
      /* load next tag */
      if (ud->source_end - ud->source < 2)
      {
         ud->error = 1;
         return 0;
      }
      ud->tag = ud->source[0] + ((unsigned int)ud->source[1] << 8);
      ud->source += 2;
      ud->bitcount = 15;
   }

   /* shift bit out of tag */
   bit = (ud->tag >> 15) & 0x01;
   ud->tag <<= 1;

   return bit;
}

unsigned int CBlzTool::blz_getgamma(BLZDEPACKDATA *ud)
{
   unsigned int result = 1;
   unsigned int bit;

   /* Decode up to 8 bits of gamma2 code using the lookup table. */
   if (ud->bitcount >= 8)
   {
      unsigned int top8 = (ud->tag >> 8) & 0x00FF;
      int shift;

      result = blz_gamma_lookup[top8][0];
      shift = (int) blz_gamma_lookup[top8][1];

      if (shift)
      {
         ud->tag <<= shift;
         ud->bitcount -= (unsigned int) shift;
         return result;
      }

      ud->tag <<= 8;
      ud->bitcount -= 8;
   }

   /* Input gamma2-encoded bits */
   do {
      if (ud->error) break;
      if (result & 0x80000000u)
      {
         ud->error = 1;
         break;
      }
      result = (result << 1) + blz_getbit(ud);
      if (ud->error) break;
      bit = (unsigned int) blz_getbit(ud);
      if (ud->error) break;
   } while (bit);

   return (result);
}

unsigned int CBlzTool::blz_depack(const void *source,
                              void *destination,
                              unsigned int depacked_length,
                              unsigned int packed_length)
{
   BLZDEPACKDATA ud;
   unsigned int length = 0;

   /* check for length == 0 */
   if (depacked_length == 0) return 0;
   if (packed_length == 0) return 0;

   ud.source = (const unsigned char *)source;
   ud.source_end = ud.source + packed_length;
   ud.destination = (unsigned char *)destination;
   ud.error = 0;
   /* One zero bit left in tag: the first virtual literal. */
   ud.bitcount = 1;
   ud.tag = 0x4000u;

   /* main decompression loop */
   while (length < depacked_length && !ud.error)
   {
      if (blz_getbit(&ud))
      {
         /* input match length and position */
         unsigned int len = blz_getgamma(&ud) + 2;
         unsigned int pos = blz_getgamma(&ud) - 2;

         if (ud.error) break;
         if (ud.source >= ud.source_end)
         {
            ud.error = 1;
            break;
         }
         pos = (pos << 8) + *ud.source++ + 1;

         /* copy match */
         if (pos == 0 || pos > length || len > depacked_length - length)
         {
            ud.error = 1;
            break;
         }
         {
            const unsigned char *ppos = ud.destination - pos;
            unsigned int i;
            for (i = len; i > 0; --i) *ud.destination++ = *ppos++;
         }

         length += len;
      }
      else
      {
         if (ud.error) break;
         if (ud.source >= ud.source_end || length >= depacked_length)
         {
            ud.error = 1;
            break;
         }

         /* copy literal */
         *ud.destination++ = *ud.source++;

         length++;
      }
   }

   if (ud.error) return 0;

   /* return decompressed length */
   return length;
}
