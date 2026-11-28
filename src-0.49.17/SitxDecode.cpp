// StuffItX container and stream reader. See SitxDecode.h.
// Independently rearchitected implementation; newtua-stuffit and XADMaster
// were study-only and no reference source is vendored.

#include "stdafx.h"
#include "SitxDecode.h"
#include "SitxDeflate.h"
#include "SitxPpmd.h"
#include "StuffItCodec.h"
#include "zlib/zlib.h"

#define SX_IDMAP_CAP       131072
#define SX_GROUPMAP_CAP    8192
#define SX_MAX_FIELDS      4096
#define SX_MAX_DEPTH       256
#define SX_MAX_BLOCKS      1000000

struct SitxReader
{
    const BYTE *data;
    DWORD len;
    DWORD pos;
    BYTE readbyte;
    int left;
    DWORD bitoffs;
};

struct SxBuilder
{
    DWORD id;
    DWORD parent;
    bool directory;
    bool forked;
    bool has_name;
    bool link;
    bool has_mtime;
    bool has_ctime;
    unsigned __int64 mtime;
    unsigned __int64 ctime;
    char component[SITX_MAX_COMPONENT];
};

struct SxForkSlot
{
    bool present;
    DWORD length;
    int type;
    DWORD *entries;
    int count;
    int cap;
};

struct SxGroup
{
    DWORD id;
    SxForkSlot *slots;
    int count;
    int slot_cap;
    bool data_seen;
};

struct SxParse
{
    SitxArchive *arc;
    SxBuilder *builders;
    int builder_count;
    int builder_cap;
    int *builder_map;
    SxGroup *groups;
    int group_count;
    int group_cap;
    int *group_map;
    int fork_count;
    int slot_count;
    int entry_cap;
    int stream_cap;
    FILE *log;
    bool first_data;
};

static void sx_reader_init( SitxReader *r, const BYTE *data, DWORD len, DWORD pos )
{
    r->data=data; r->len=len; r->pos=pos;
    r->readbyte=0; r->left=0; r->bitoffs=pos;
}

static bool sx_bit( SitxReader *r, DWORD *out )
{
    if( r->pos!=r->bitoffs ) r->left=0;
    if( r->left==0 )
    {
        if( r->pos>=r->len ) return false;
        r->readbyte=r->data[r->pos++];
        r->bitoffs=r->pos;
        r->left=8;
    }
    *out=(r->readbyte>>(8-r->left))&1;
    r->left--;
    return true;
}

static bool sx_p2( SitxReader *r, DWORD *out )
{
    DWORD n=1, v=0, mask=1, b;
    while( sx_bit(r,&b) && b )
    {
        if( n==32 ) return false;
        n++;
    }
    while( n )
    {
        if( !sx_bit(r,&b) ) return false;
        if( b ) { n--; v|=mask; }
        if( n )
        {
            if( mask==0x80000000u ) return false;
            mask<<=1;
        }
    }
    *out=v-1;
    return true;
}

static void sx_flush( SitxReader *r ) { r->left=0; }

static bool sx_skip( SitxReader *r, DWORD n )
{
    if( r->pos>r->len || n>r->len-r->pos ) return false;
    r->pos+=n;
    return true;
}

static bool sx_raw( SitxReader *r, DWORD n, const BYTE **out )
{
    if( r->pos>r->len || n>r->len-r->pos ) return false;
    *out=r->data+r->pos;
    r->pos+=n;
    return true;
}

static bool sx_byte( SitxReader *r, BYTE *out )
{
    DWORD v=0, b;
    int i;
    for( i=0; i<8; i++ )
    {
        if( !sx_bit(r,&b) ) return false;
        v|=b<<i;
    }
    *out=(BYTE)v;
    return true;
}

static bool sx_u32be( SitxReader *r, DWORD *out )
{
    DWORD v=0;
    BYTE b;
    int i;
    for( i=0; i<4; i++ )
    {
        if( !sx_byte(r,&b) ) return false;
        v=(v<<8)|b;
    }
    *out=v;
    return true;
}

static bool sx_u64be( SitxReader *r, unsigned __int64 *out )
{
    unsigned __int64 v=0;
    BYTE b;
    int i;
    for( i=0; i<8; i++ )
    {
        if( !sx_byte(r,&b) ) return false;
        v=(v<<8)|b;
    }
    *out=v;
    return true;
}

static bool sx_string( SitxReader *r, char *out, DWORD cap )
{
    DWORD n;
    const BYTE *p;
    if( !cap || !sx_p2(r,&n) || n>=cap || !sx_raw(r,n,&p) ) return false;
    memcpy(out,p,n);
    out[n]=0;
    sx_flush(r);
    return true;
}

static bool sx_skip_string( SitxReader *r )
{
    DWORD n;
    if( !sx_p2(r,&n) || !sx_skip(r,n) ) return false;
    sx_flush(r);
    return true;
}

static bool sx_data( SitxReader *r, BYTE *out, DWORD n )
{
    DWORD i;
    for( i=0; i<n; i++ )
        if( !sx_byte(r,out+i) ) return false;
    return true;
}

static bool sx_scan_data( SitxReader *r, DWORD dataoffset, DWORD *crc,
                          bool *has_crc, DWORD *end, DWORD *packed )
{
    DWORD len, total=0, blocks=0, packedTotal=0, v=0;
    sx_flush(r);
    r->pos=dataoffset;
    for(;;)
    {
        if( !sx_p2(r,&len) ) return false;
        if( len==0 ) break;
        if( len>SITX_MAX_PACKED-total || ++blocks>SX_MAX_BLOCKS ) return false;
        total+=len;
        if( !sx_skip(r,len) ) return false;
    }
    packedTotal=total;
    sx_flush(r);
    *has_crc=false;
    *crc=0;
    if( !sx_p2(r,&len) ) return false;
    if( len==4 )
    {
        const BYTE *p;
        if( !sx_raw(r,4,&p) ) return false;
        v=((DWORD)p[0]<<24)|((DWORD)p[1]<<16)|((DWORD)p[2]<<8)|p[3];
        *crc=v;
        *has_crc=true;
        if( !sx_p2(r,&len) ) return false;
    }
    while( len )
    {
        if( len>SITX_MAX_PACKED-total || ++blocks>SX_MAX_BLOCKS ) return false;
        total+=len;
        if( !sx_skip(r,len) || !sx_p2(r,&len) ) return false;
    }
    *end=r->pos;
    *packed=packedTotal;
    return true;
}

static bool sx_read_blocks( const SitxArchive *arc, DWORD dataoffset,
                            BYTE **out, DWORD *outlen )
{
    SitxReader r;
    DWORD len, total=0, pos=0, blocks=0;
    BYTE *buf;
    sx_reader_init(&r,arc->img,arc->len,dataoffset);
    sx_flush(&r);
    for(;;)
    {
        if( !sx_p2(&r,&len) ) return false;
        if( len==0 ) break;
        if( len>SITX_MAX_PACKED-total || ++blocks>SX_MAX_BLOCKS ) return false;
        total+=len;
        if( !sx_skip(&r,len) ) return false;
    }
    buf=new BYTE[total?total:1];
    if( !buf ) return false;
    sx_reader_init(&r,arc->img,arc->len,dataoffset);
    sx_flush(&r);
    for(;;)
    {
        const BYTE *p;
        if( !sx_p2(&r,&len) ) { delete [] buf; return false; }
        if( len==0 ) break;
        if( len>total-pos || !sx_raw(&r,len,&p) )
            { delete [] buf; return false; }
        memcpy(buf+pos,p,len);
        pos+=len;
    }
    if( pos!=total ) { delete [] buf; return false; }
    *out=buf;
    *outlen=total;
    return true;
}

static DWORD sx_hash( DWORD v )
{
    v^=v>>16; v*=0x7feb352du; v^=v>>15; v*=0x846ca68bu; v^=v>>16;
    return v;
}

static bool sx_grow( void **ptr, int *cap, int need, int elemsize )
{
    int ncap=*cap?*cap:16;
    BYTE *p;
    if( need<=*cap ) return true;
    while( ncap<need )
    {
        if( ncap>0x3fffffff ) return false;
        ncap<<=1;
    }
    if( ncap>0x7fffffff/elemsize ) return false;
    p=new BYTE[ncap*elemsize];
    if( !p ) return false;
    if( *ptr && *cap ) memcpy(p,*ptr,(*cap)*elemsize);
    delete [] (BYTE*)*ptr;
    *ptr=p;
    *cap=ncap;
    return true;
}

static int sx_builder_find( SxParse *p, DWORD id )
{
    DWORD n=sx_hash(id)&(SX_IDMAP_CAP-1);
    while( p->builder_map[n] )
    {
        int i=p->builder_map[n]-1;
        if( p->builders[i].id==id ) return i;
        n=(n+1)&(SX_IDMAP_CAP-1);
    }
    return -1;
}

static bool sx_builder_add( SxParse *p, DWORD id, DWORD parent, bool directory )
{
    int i;
    DWORD n;
    if( p->builder_count>=SITX_MAX_ENTRIES || sx_builder_find(p,id)>=0 ) return false;
    if( !sx_grow((void**)&p->builders,&p->builder_cap,p->builder_count+1,
                 sizeof(SxBuilder)) ) return false;
    i=p->builder_count++;
    memset(&p->builders[i],0,sizeof(SxBuilder));
    p->builders[i].id=id;
    p->builders[i].parent=parent;
    p->builders[i].directory=directory;
    n=sx_hash(id)&(SX_IDMAP_CAP-1);
    while( p->builder_map[n] ) n=(n+1)&(SX_IDMAP_CAP-1);
    p->builder_map[n]=i+1;
    return true;
}

static SxGroup *sx_group_find( SxParse *p, DWORD id )
{
    DWORD n=sx_hash(id)&(SX_GROUPMAP_CAP-1);
    while( p->group_map[n] )
    {
        SxGroup *g=&p->groups[p->group_map[n]-1];
        if( g->id==id ) return g;
        n=(n+1)&(SX_GROUPMAP_CAP-1);
    }
    return NULL;
}

static SxGroup *sx_group_add( SxParse *p, DWORD id )
{
    SxGroup *g=sx_group_find(p,id);
    DWORD n;
    if( g ) return g;
    if( p->group_count>=SITX_MAX_STREAMS ) return NULL;
    if( !sx_grow((void**)&p->groups,&p->group_cap,p->group_count+1,
                 sizeof(SxGroup)) ) return NULL;
    g=&p->groups[p->group_count];
    memset(g,0,sizeof(*g));
    g->id=id;
    n=sx_hash(id)&(SX_GROUPMAP_CAP-1);
    while( p->group_map[n] ) n=(n+1)&(SX_GROUPMAP_CAP-1);
    p->group_map[n]=p->group_count+1;
    p->group_count++;
    return g;
}

static bool sx_slot_add_entry( SxForkSlot *s, DWORD id )
{
    if( s->count>=SITX_MAX_ENTRIES ) return false;
    if( !sx_grow((void**)&s->entries,&s->cap,s->count+1,sizeof(DWORD)) )
        return false;
    s->entries[s->count++]=id;
    return true;
}

static bool sx_add_fork( SxParse *p, DWORD entry, DWORD stream, DWORD index,
                         DWORD length, int type )
{
    SxGroup *g;
    SxForkSlot *s;
    int old;
    if( index>=SITX_MAX_FORK_SLOTS || p->fork_count>=SITX_MAX_FORKS )
        return false;
    g=sx_group_add(p,stream);
    if( !g || g->data_seen ) return false;
    old=g->count;
    if( (int)index>=g->count )
    {
        if( !sx_grow((void**)&g->slots,&g->slot_cap,(int)index+1,
                     sizeof(SxForkSlot)) ) return false;
        memset(g->slots+old,0,(g->slot_cap-old)*sizeof(SxForkSlot));
        g->count=(int)index+1;
        p->slot_count+=(int)index+1-old;
        if( p->slot_count>SITX_MAX_FORK_SLOTS ) return false;
    }
    s=&g->slots[index];
    if( !s->present )
    {
        s->present=true;
        s->length=length;
        s->type=type;
    }
    else if( s->length!=length )
        return false;
    if( !sx_slot_add_entry(s,entry) ) return false;
    p->fork_count++;
    return true;
}

static bool sx_make_name( SxParse *p, int index, char *out, DWORD cap, int depth )
{
    SxBuilder *b=&p->builders[index];
    DWORD parent;
    int pi;
    if( depth>=SX_MAX_DEPTH ) return false;
    if( !b->has_name ) { if( cap ) out[0]=0; return true; }
    parent=b->parent;
    pi=parent==b->id ? -2 : sx_builder_find(p,parent);
    if( pi==-2 ) return false;
    if( pi>=0 )
    {
        DWORD n;
        if( !sx_make_name(p,pi,out,cap,depth+1) ) return false;
        n=(DWORD)strlen(out);
        if( n>=cap ) return false;
        if( n )
        {
            if( n+1>=cap || strlen(b->component)>=cap-n-1 ) return false;
            out[n++]='/';
        }
        if( strlen(b->component)>=cap-n ) return false;
        strcpy(out+n,b->component);
    }
    else
    {
        if( strlen(b->component)>=cap ) return false;
        strcpy(out,b->component);
    }
    return true;
}

static bool sx_append_entry( SxParse *p, int bi, DWORD size, DWORD csize,
                             DWORD offset, int stream, bool resource )
{
    SitxEntry *e;
    SxBuilder *b=&p->builders[bi];
    if( p->arc->count>=SITX_MAX_ENTRIES ) return false;
    if( !sx_grow((void**)&p->arc->entries,&p->entry_cap,p->arc->count+1,
                 sizeof(SitxEntry)) ) return false;
    e=&p->arc->entries[p->arc->count];
    memset(e,0,sizeof(*e));
    if( !sx_make_name(p,bi,e->name,sizeof(e->name),0) || !e->name[0] ) return false;
    e->size=size;
    e->compressed_size=csize;
    e->solid_offset=offset;
    e->stream=stream;
    e->resource=resource;
    e->directory=b->directory;
    e->link=b->link;
    e->has_mtime=b->has_mtime;
    e->has_ctime=b->has_ctime;
    e->mtime=b->mtime;
    e->ctime=b->ctime;
    p->arc->count++;
    return true;
}

static void sx_mark_forked( SxParse *p )
{
    int i, j;
    for( i=0; i<p->group_count; i++ )
        for( j=0; j<p->groups[i].count; j++ )
        {
            SxForkSlot *s=&p->groups[i].slots[j];
            int k;
            if( !s->present ) continue;
            for( k=0; k<s->count; k++ )
            {
                int bi=sx_builder_find(p,s->entries[k]);
                if( bi>=0 ) p->builders[bi].forked=true;
            }
        }
}

static int sx_alg_value( DWORD v )
{
    return v==(DWORD)-1 ? -1 : (v>0x7fffffff ? -2 : (int)v);
}

static bool sx_handle_data( SxParse *p, SitxReader *r, DWORD dataoffset,
                            const DWORD *attrs, const DWORD *alg )
{
    DWORD crc=0, end=0, packed=0;
    bool has_crc=false;
    DWORD objid=attrs[1];
    DWORD uncompsize=attrs[5]==(DWORD)-1 ? 0 : attrs[5];
    SxGroup *g=objid==(DWORD)-1 ? NULL : sx_group_find(p,objid);
    DWORD actual=0, offs=0, compsize;
    int i, stream_index=-1;
    if( !sx_scan_data(r,r->pos,&crc,&has_crc,&end,&packed) ) return false;
    if( p->first_data )
    {
        int bi;
        sx_mark_forked(p);
        for( bi=0; bi<p->builder_count; bi++ )
            if( !p->builders[bi].forked &&
                !sx_append_entry(p,bi,0,0,0,-1,false) ) return false;
        p->first_data=false;
    }
    if( !g ) return true;
    if( g->data_seen ) return false;
    for( i=0; i<g->count; i++ )
    {
        if( !g->slots[i].present ) return false;
        if( g->slots[i].length>0xffffffffu-actual ) return false;
        actual+=g->slots[i].length;
    }
    if( p->arc->stream_count>=SITX_MAX_STREAMS ||
        !sx_grow((void**)&p->arc->streams,&p->stream_cap,
                 p->arc->stream_count+1,sizeof(SitxStream)) ) return false;
    stream_index=p->arc->stream_count;
    memset(&p->arc->streams[stream_index],0,sizeof(SitxStream));
    p->arc->streams[stream_index].dataoffset=dataoffset;
    p->arc->streams[stream_index].packed_size=packed;
    p->arc->streams[stream_index].compressed_size=end-dataoffset;
    p->arc->streams[stream_index].actualsize=actual;
    p->arc->streams[stream_index].datacrc=crc;
    p->arc->streams[stream_index].has_crc=has_crc;
    p->arc->streams[stream_index].compression=sx_alg_value(alg[1]);
    p->arc->streams[stream_index].checksum=sx_alg_value(alg[2]);
    p->arc->streams[stream_index].preprocess=sx_alg_value(alg[3]);
    p->arc->streams[stream_index].crypto=sx_alg_value(alg[4]);
    p->arc->stream_count++;
    g->data_seen=true;
    compsize=p->arc->streams[stream_index].compressed_size;
    for( i=0; i<g->count; i++ )
    {
        SxForkSlot *s=&g->slots[i];
        DWORD csize=0;
        int j;
        if( (s->type==0 || s->type==1) && uncompsize )
            csize=(DWORD)(((unsigned __int64)s->length*compsize)/uncompsize);
        for( j=0; j<s->count; j++ )
        {
            int bi=sx_builder_find(p,s->entries[j]);
            if( bi<0 ) return false;
            if( (s->type==0 || s->type==1) &&
                !sx_append_entry(p,bi,s->length,csize,offs,stream_index,
                                 s->type==1) ) return false;
        }
        offs+=s->length;
    }
    return true;
}

static bool sx_parse_catalog( SxParse *p, const BYTE *data, DWORD len )
{
    SitxReader r;
    int i;
    sx_reader_init(&r,data,len,0);
    for( i=0; i<p->builder_count; i++ )
    {
        for(;;)
        {
            DWORD key, v, n;
            unsigned __int64 u;
            BYTE info[32];
            if( !sx_p2(&r,&key) ) return false;
            if( key==0 ) break;
            switch( key )
            {
            case 1:
                if( !sx_string(&r,p->builders[i].component,
                               sizeof(p->builders[i].component)) ) return false;
                p->builders[i].has_name=true;
                break;
            case 2:
                if( !sx_u64be(&r,&u) ) return false;
                p->builders[i].mtime=u; p->builders[i].has_mtime=true;
                break;
            case 3:
                if( !sx_u32be(&r,&v) ) return false;
                break;
            case 4: case 5:
                if( !sx_data(&r,info,32) ) return false;
                if( memcmp(info,"slnkrhap",8)==0 ) p->builders[i].link=true;
                break;
            case 6:
                {
                    BYTE owner;
                    if( !sx_byte(&r,&owner) || !sx_u32be(&r,&v) ) return false;
                    if( owner && (!sx_u32be(&r,&v) || !sx_u32be(&r,&v)) )
                        return false;
                }
                break;
            case 7:
                if( !sx_p2(&r,&v) ) return false;
                break;
            case 8:
                if( !sx_u64be(&r,&u) ) return false;
                p->builders[i].ctime=u; p->builders[i].has_ctime=true;
                break;
            case 9:
                if( !sx_skip_string(&r) ) return false;
                break;
            case 10:
                if( !sx_p2(&r,&n) || n>SITX_MAX_ENTRIES ) return false;
                while( n-- )
                    if( !sx_skip_string(&r) ) return false;
                break;
            case 11: case 12:
                if( !sx_skip_string(&r) ) return false;
                break;
            default:
                return false;
            }
        }
        sx_flush(&r);
    }
    return true;
}

struct SxMemWriter
{
    BYTE *data;
    DWORD len;
    DWORD pos;
};

static int sx_mem_write( void *ctx, const BYTE *buf, int len )
{
    SxMemWriter *m=(SxMemWriter*)ctx;
    if( len<0 || m->pos>m->len || (DWORD)len>m->len-m->pos ) return 0;
    if( len ) memcpy(m->data+m->pos,buf,len);
    m->pos+=(DWORD)len;
    return 1;
}

struct SxOut
{
    SitxWriteFn write;
    void *ctx;
    DWORD expected;
    DWORD total;
    uLong crc;
    bool ok;
};

static int sx_out_write( void *ctx, const BYTE *buf, int len )
{
    SxOut *o=(SxOut*)ctx;
    if( !o->ok || len<0 || o->total>o->expected || (DWORD)len>o->expected-o->total )
    {
        o->ok=false;
        return 0;
    }
    o->crc=crc32(o->crc,buf,(uInt)len);
    o->total+=(DWORD)len;
    if( o->write && !o->write(o->ctx,buf,len) ) { o->ok=false; return 0; }
    return 1;
}

static int sx_deflate_write( void *ctx, const BYTE *buf, int len )
{
    return sx_out_write(ctx,buf,len);
}

static bool sx_x86_filter( BYTE *buf, DWORD len )
{
    static const bool table[8]={true,true,true,false,true,false,false,false};
    static const int shifts[8]={24,16,8,8,0,0,0,0};
    DWORD ip=0, pos=0;
    int lasthit=-6;
    DWORD bitfield=0;
    BYTE queue[4];
    int qpos=0, qlen=0;
    while( pos<len )
    {
        BYTE b;
        if( qpos<qlen ) { buf[pos++]=queue[qpos++]; continue; }
        if( ip>=len ) return false;
        b=buf[ip++];
        if( b==0xe8 || b==0xe9 )
        {
            int dist=(int)pos-lasthit;
            lasthit=(int)pos;
            if( dist>5 ) bitfield=0;
            else while( dist-- ) bitfield=(bitfield&0x77)<<1;
            if( len-ip>=4 )
            {
                BYTE *a=buf+ip;
                if( a[3]==0 || a[3]==0xff )
                {
                    if( table[(bitfield>>1)&7] && (bitfield>>1)<=0x0f )
                    {
                        DWORD abs=(DWORD)a[0]|((DWORD)a[1]<<8)|
                                   ((DWORD)a[2]<<16)|((DWORD)a[3]<<24);
                        int rel;
                        for(;;)
                        {
                            DWORD mask;
                            int shift, something;
                            rel=(int)(abs-(DWORD)pos-6);
                            if( bitfield==0 ) break;
                            shift=shifts[(bitfield>>1)&7];
                            something=(rel>>shift)&0xff;
                            if( something!=0 && something!=0xff ) break;
                            mask=shift==24 ? 0 : ((1u<<(shift+8))-1);
                            abs=(DWORD)rel^mask;
                        }
                        rel&=0x01ffffff;
                        if( rel>=0x01000000 ) rel|=0xff000000;
                        queue[0]=(BYTE)rel;
                        queue[1]=(BYTE)(rel>>8);
                        queue[2]=(BYTE)(rel>>16);
                        queue[3]=(BYTE)(rel>>24);
                        qpos=0; qlen=4;
                        bitfield=0;
                        ip+=4;
                    }
                    else bitfield|=0x11;
                }
                else bitfield|=0x01;
            }
        }
        buf[pos++]=b;
    }
    return qpos==qlen;
}

static bool sx_decode_packed( const SitxStream *st, BYTE *blocks, DWORD blen,
                              SxOut *out, bool strict_deflate )
{
    switch( st->compression )
    {
    case -1:
        return blen==st->actualsize && sx_out_write(out,blocks,(int)blen);
    case 0:
        {
            DWORD alloc;
            BYTE *decoded;
            bool ok;
            if( blen<2 || blocks[0]>=32 ) return false;
            alloc=1u<<blocks[0];
            if( alloc>SITX_MAX_PPMD_ALLOC ) return false;
            decoded=new BYTE[st->actualsize?st->actualsize:1];
            if( !decoded ) return false;
            ok=SitxPpmdDecodeEx(blocks+2,blen-2,st->actualsize,decoded,
                                alloc,blocks[1]);
            if( ok ) ok=sx_out_write(out,decoded,(int)st->actualsize)!=0;
            delete [] decoded;
            return ok;
        }
    case 3:
        if( blen<2 || blocks[0]!=15 ) return false;
        return SitxInflateEx(blocks+1,blen-1,sx_deflate_write,out,
                             st->actualsize,strict_deflate,true);
    case 5:
        if( blen<3 || blen-3!=st->actualsize ) return false;
        {
            SitRc4 rc;
            SitRc4Init(&rc,blocks+2,1);
            SitRc4Apply(&rc,blocks+3,(int)(blen-3));
        }
        return sx_out_write(out,blocks+3,(int)(blen-3))!=0;
    default:
        return false;
    }
}

static bool sx_decode_stream( const SitxArchive *arc, const SitxStream *st,
                              SitxWriteFn write, void *ctx, bool verify_crc )
{
    BYTE *blocks=NULL, *decoded=NULL;
    DWORD blen=0;
    SxOut out;
    bool ok=false;
    if( !arc || !st || st->crypto!=-1 || st->actualsize>0x7fffffff ) return false;
    if( verify_crc && st->checksum!=-1 && st->checksum!=0 ) return false;
    if( st->preprocess!=-1 && st->preprocess!=2 ) return false;
    if( !sx_read_blocks(arc,st->dataoffset,&blocks,&blen) ) return false;
    memset(&out,0,sizeof(out));
    out.write=write; out.ctx=ctx; out.expected=st->actualsize;
    out.crc=crc32(0L,Z_NULL,0); out.ok=true;
    if( st->preprocess==2 )
    {
        SxMemWriter mem;
        SxOut raw;
        decoded=new BYTE[st->actualsize?st->actualsize:1];
        if( !decoded ) goto done;
        mem.data=decoded; mem.len=st->actualsize; mem.pos=0;
        memset(&raw,0,sizeof(raw));
        raw.write=sx_mem_write; raw.ctx=&mem; raw.expected=st->actualsize;
        raw.crc=crc32(0L,Z_NULL,0); raw.ok=true;
        if( !sx_decode_packed(st,blocks,blen,&raw,!verify_crc || !st->has_crc) || !raw.ok ||
            raw.total!=st->actualsize || mem.pos!=st->actualsize ||
            !sx_x86_filter(decoded,st->actualsize) ) goto done;
        if( !sx_out_write(&out,decoded,(int)st->actualsize) ) goto done;
    }
    else if( !sx_decode_packed(st,blocks,blen,&out,!verify_crc || !st->has_crc) )
        goto done;
    if( !out.ok || out.total!=st->actualsize ) goto done;
    if( verify_crc && st->checksum==0 )
    {
        if( st->actualsize && !st->has_crc ) goto done;
        if( st->has_crc && (DWORD)out.crc!=st->datacrc ) goto done;
    }
    ok=true;
done:
    if( decoded ) delete [] decoded;
    if( blocks ) delete [] blocks;
    return ok;
}

struct SxSliceWriter
{
    SitxWriteFn write;
    void *ctx;
    DWORD begin;
    DWORD end;
    DWORD pos;
};

static int sx_slice_write( void *ctx, const BYTE *buf, int len )
{
    SxSliceWriter *s=(SxSliceWriter*)ctx;
    DWORD start=s->pos, stop, lo, hi;
    if( len<0 || s->pos>0xffffffffu-(DWORD)len ) return 0;
    stop=s->pos+(DWORD)len;
    s->pos=stop;
    lo=start>s->begin ? start : s->begin;
    hi=stop<s->end ? stop : s->end;
    if( hi>lo && !s->write(s->ctx,buf+(int)(lo-start),(int)(hi-lo)) )
        return 0;
    return 1;
}

static bool sx_stream_supported( const SitxArchive *arc, const SitxStream *st )
{
    if( !arc || !st || st->dataoffset>arc->len ) return false;
    if( st->crypto!=-1 || st->actualsize>0x7fffffff ) return false;
    if( st->checksum!=-1 && st->checksum!=0 ) return false;
    if( st->checksum==0 && st->actualsize && !st->has_crc ) return false;
    if( st->preprocess!=-1 && st->preprocess!=2 ) return false;
    if( st->compression!=-1 && st->compression!=0 &&
        st->compression!=3 && st->compression!=5 ) return false;
    return true;
}

bool SitxEntryNameAnsi( const SitxEntry *entry, char *out, DWORD cap )
{
    DWORD n;
    if( !entry || !out || !cap || !entry->name[0] ) return false;
    if( !kiutil::utf8toAnsi(out,(int)cap,entry->name) )
    {
        if( strlen(entry->name)>=cap ) return false;
        lstrcpyn(out,entry->name,cap);
    }
    if( !out[0] ) return false;
    if( entry->resource )
    {
        n=(DWORD)strlen(out);
        if( n+5>=cap ) return false;
        memcpy(out+n,".rsrc",6);
    }
    return true;
}

bool SitxEntrySupported( const SitxArchive *arc, const SitxEntry *entry )
{
    const SitxStream *st;
    if( !arc || !entry ) return false;
    if( entry->directory )
        return entry->stream<0 && entry->size==0 && !entry->resource;
    if( entry->stream<0 ) return entry->size==0 && !entry->resource;
    if( entry->stream>=arc->stream_count ) return false;
    st=&arc->streams[entry->stream];
    if( !sx_stream_supported(arc,st) ) return false;
    return entry->solid_offset<=st->actualsize &&
           entry->size<=st->actualsize-entry->solid_offset;
}

bool SitxDecodeStream( const SitxArchive *arc, int stream,
                      SitxWriteFn write, void *ctx )
{
    if( !arc || !write || stream<0 || stream>=arc->stream_count ) return false;
    if( !sx_stream_supported(arc,&arc->streams[stream]) ) return false;
    return sx_decode_stream(arc,&arc->streams[stream],write,ctx,true);
}

bool SitxDecodeEntry( const SitxArchive *arc, const SitxEntry *entry,
                      SitxWriteFn write, void *ctx )
{
    SxSliceWriter slice;
    const SitxStream *st;
    if( !SitxEntrySupported(arc,entry) || !write ) return false;
    if( entry->stream<0 ) return true;
    st=&arc->streams[entry->stream];
    memset(&slice,0,sizeof(slice));
    slice.write=write; slice.ctx=ctx;
    slice.begin=entry->solid_offset;
    slice.end=entry->solid_offset+entry->size;
    return sx_decode_stream(arc,st,sx_slice_write,&slice,true);
}

static void sx_parse_free( SxParse *p )
{
    int i, j;
    if( p->builders ) delete [] p->builders;
    if( p->builder_map ) delete [] p->builder_map;
    if( p->groups )
    {
        for( i=0; i<p->group_count; i++ )
        {
            SxGroup *g=&p->groups[i];
            if( g->slots )
            {
                for( j=0; j<g->count; j++ )
                    if( g->slots[j].entries ) delete [] g->slots[j].entries;
                delete [] g->slots;
            }
        }
        delete [] p->groups;
    }
    if( p->group_map ) delete [] p->group_map;
    memset(p,0,sizeof(*p));
}

bool SitxOpen( const char *fname, SitxArchive *arc, const char *logfile )
{
    FILE *fp=NULL;
    if( !fname || !arc ) return false;
    long fsize;
    SitxReader r;
    SxParse p;
    bool ok=false, ended=false, saw_catalog=false, unknown_field=false;
    bool saw_unknown_element=false;
    int k;
    memset(arc,0,sizeof(*arc));
    memset(&p,0,sizeof(p));
    p.arc=arc;
    fp=fopen(fname,"rb");
    if( !fp ) return false;
    if( fseek(fp,0,SEEK_END)!=0 ) { fclose(fp); return false; }
    fsize=ftell(fp);
    if( fsize<8 || fsize>SITX_MAX_ARCHIVE || fseek(fp,0,SEEK_SET)!=0 )
        { fclose(fp); return false; }
    arc->img=new BYTE[fsize];
    if( !arc->img ) { fclose(fp); return false; }
    if( fread(arc->img,1,fsize,fp)!=(size_t)fsize )
        { fclose(fp); SitxClose(arc); return false; }
    fclose(fp);
    arc->len=(DWORD)fsize;
    if( memcmp(arc->img,"StuffIt",7)!=0 ||
        (arc->img[7]!='!' && arc->img[7]!='?') ) goto done;
    if( arc->img[7]=='?' ) goto done;
    if( logfile ) p.log=fopen(logfile,"a");
    p.builder_map=new int[SX_IDMAP_CAP];
    p.group_map=new int[SX_GROUPMAP_CAP];
    if( !p.builder_map || !p.group_map ) goto done;
    memset(p.builder_map,0,SX_IDMAP_CAP*sizeof(int));
    memset(p.group_map,0,SX_GROUPMAP_CAP*sizeof(int));
    p.first_data=true;
    sx_reader_init(&r,arc->img,arc->len,8);
    for( k=0; k<100000; k++ )
    {
        DWORD attrs[11], alg[7], junk, dataoff, crc=0, end=0, packed=0;
        bool has_crc=false;
        int i, typ;
        unknown_field=false;
        for( i=0; i<=10; i++ ) attrs[i]=(DWORD)-1;
        for( i=0; i<=6; i++ ) alg[i]=(DWORD)-1;
        if( !sx_bit(&r,&junk) || !sx_p2(&r,&junk) ) goto done;
        typ=(int)junk;
        for( i=0; i<SX_MAX_FIELDS; i++ )
        {
            DWORD a,v;
            if( !sx_p2(&r,&a) ) goto done;
            if( a==0 ) break;
            if( !sx_p2(&r,&v) ) goto done;
            if( a<=10 ) attrs[a]=v;
            else unknown_field=true;
        }
        if( i==SX_MAX_FIELDS ) goto done;
        for( i=0; i<SX_MAX_FIELDS; i++ )
        {
            DWORD a,v;
            if( !sx_p2(&r,&a) ) goto done;
            if( a==0 ) break;
            if( !sx_p2(&r,&v) ) goto done;
            if( a<=6 ) alg[a]=v;
            else unknown_field=true;
            if( a==4 && !sx_p2(&r,&junk) ) goto done;
        }
        if( i==SX_MAX_FIELDS ) goto done;
        dataoff=r.pos;
        if( p.log )
            fprintf(p.log,"elem %d typ=%d dataoff=%u comp=%d checksum=%d pre=%d crypto=%d a1=%u a2=%u a4=%u a5=%u\n",
                    k,typ,dataoff,(int)alg[1],(int)alg[2],(int)alg[3],
                    (int)alg[4],attrs[1],attrs[2],attrs[4],attrs[5]);
        if( unknown_field )
        {
            if( !saw_catalog || arc->stream_count==0 ) goto done;
            arc->parsed_end=dataoff;
            arc->complete=false;
            ended=true;
            break;
        }
        if( typ==0 )
        {
            sx_flush(&r);
            arc->parsed_end=r.pos;
            arc->complete=true;
            for( i=(int)r.pos; i<(int)arc->len; i++ )
                if( arc->img[i] ) { arc->complete=false; break; }
            if( saw_unknown_element ) arc->complete=false;
            ended=true;
            break;
        }
        if( typ==1 )
        {
            if( !sx_handle_data(&p,&r,dataoff,attrs,alg) ) goto done;
        }
        else if( typ==2 || typ==4 )
        {
            if( attrs[1]==(DWORD)-1 || attrs[2]==(DWORD)-1 ||
                !sx_builder_add(&p,attrs[1],attrs[2],typ==4) ) goto done;
        }
        else if( typ==3 )
        {
            DWORD ftype;
            if( attrs[2]==(DWORD)-1 || attrs[3]==(DWORD)-1 ||
                attrs[4]==(DWORD)-1 || attrs[5]==(DWORD)-1 ||
                !sx_p2(&r,&ftype) ||
                !sx_add_fork(&p,attrs[2],attrs[3],attrs[4],attrs[5],(int)ftype) )
                goto done;
        }
        else if( typ==5 )
        {
            BYTE *catalog=NULL;
            SitxStream st;
            SxMemWriter mem;
            if( attrs[5]==(DWORD)-1 || attrs[5]>SITX_MAX_CATALOG ||
                !sx_scan_data(&r,dataoff,&crc,&has_crc,&end,&packed) ) goto done;
            memset(&st,0,sizeof(st));
            st.dataoffset=dataoff; st.packed_size=packed;
            st.compressed_size=end-dataoff; st.actualsize=attrs[5];
            st.datacrc=crc; st.has_crc=has_crc;
            st.compression=sx_alg_value(alg[1]); st.checksum=sx_alg_value(alg[2]);
            st.preprocess=sx_alg_value(alg[3]); st.crypto=sx_alg_value(alg[4]);
            catalog=new BYTE[st.actualsize?st.actualsize:1];
            if( !catalog ) goto done;
            mem.data=catalog; mem.len=st.actualsize; mem.pos=0;
            if( !sx_decode_stream(arc,&st,sx_mem_write,&mem,false) ||
                mem.pos!=st.actualsize ||
                !sx_parse_catalog(&p,catalog,st.actualsize) )
                { delete [] catalog; goto done; }
            delete [] catalog;
            saw_catalog=true;
        }
        else if( typ==6 )
        {
            DWORD n=attrs[5]==(DWORD)-1 ? 0 : attrs[5];
            if( !sx_skip(&r,n) ) goto done;
        }
        else if( typ==7 )
        {
            if( !sx_p2(&r,&junk) ) goto done;
        }
        else if( typ==8 || typ==9 )
        {
            /* no body */
        }
        else if( typ>10 )
        {
            /* Scan unmodelled metadata so the validated prefix remains
               listable, but never claim a complete extraction. */
            if( !sx_scan_data(&r,dataoff,&crc,&has_crc,&end,&packed) ) goto done;
            saw_unknown_element=true;
        }
        else
            goto done;
        sx_flush(&r);
    }
    if( !ended || !saw_catalog ) goto done;
    ok=true;
done:
    if( p.log ) fclose(p.log);
    sx_parse_free(&p);
    if( !ok ) SitxClose(arc);
    return ok;
}

void SitxClose( SitxArchive *arc )
{
    if( !arc ) return;
    if( arc->img ) delete [] arc->img;
    if( arc->entries ) delete [] arc->entries;
    if( arc->streams ) delete [] arc->streams;
    memset(arc,0,sizeof(*arc));
}
