// StuffIt classic method 5 (LZAH).  Clean-room C implementation from the
// format description in the LGPL-3.0 newtua-stuffit reference (a XADMaster
// port).  No reference code was copied.

#include "stdafx.h"
#include "StuffItCodec.h"

#define SIT5_WINSIZE	4096
#define SIT5_LEAVES		314
#define SIT5_NODES		627
#define SIT5_RECON		0x8000

static const unsigned char SIT5_DISTANCE_LENGTHS[64] = {
	3,4,4,4,5,5,5,5,5,5,5,5,6,6,6,6,
	6,6,6,6,6,6,6,6,7,7,7,7,7,7,7,7,
	7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
	8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8
};

struct Sit5Node
{
	int parent, left, right, index, freq, value;
};

struct Sit5Tree
{
	Sit5Node storage[SIT5_NODES];
	int nodes[SIT5_NODES];
};

static void s5tree_init( Sit5Tree *t )
{
	int i, idx;
	for( i=0; i<SIT5_NODES; i++ )
	{
		t->storage[i].parent = t->storage[i].left = t->storage[i].right = -1;
		t->storage[i].index = i;
		t->storage[i].freq = 0;
		t->storage[i].value = 0;
		t->nodes[i] = i;
	}
	for( i=0; i<SIT5_LEAVES; i++ )
	{
		idx = SIT5_NODES-1-i;
		t->storage[idx].index = idx;
		t->storage[idx].freq = 1;
		t->storage[idx].value = i;
	}
	for( i=SIT5_LEAVES-2; i>=0; i-- )
	{
		t->storage[i].index = i;
		t->storage[i].left = 2*i+1;
		t->storage[i].right = 2*i+2;
		t->storage[2*i+1].parent = i;
		t->storage[2*i+2].parent = i;
		t->storage[i].freq = t->storage[2*i+1].freq + t->storage[2*i+2].freq;
	}
}

static void s5tree_reconstruct( Sit5Tree *t )
{
	int leafs[SIT5_LEAVES], nleafs = 0;
	int leaf_index, branch_index, node_index, pair_index;
	int i;

	for( i=0; i<SIT5_NODES; i++ )
	{
		int s = t->nodes[i];
		if( t->storage[s].left<0 && t->storage[s].right<0 )
		{
			t->storage[s].freq = (t->storage[s].freq+1)/2;
			leafs[nleafs++] = s;
		}
	}
	if( nleafs!=SIT5_LEAVES ) return;
	leaf_index = SIT5_LEAVES-1;
	branch_index = SIT5_LEAVES-2;
	node_index = SIT5_NODES-1;
	pair_index = SIT5_NODES-2;

	while( node_index>=0 )
	{
		while( node_index>=pair_index && leaf_index>=0 )
		{
			int leaf = leafs[leaf_index];
			t->nodes[node_index] = leaf;
			t->storage[leaf].index = node_index;
			node_index--; leaf_index--;
		}
		if( branch_index<0 ) break;
		{
			int branch = branch_index--;
			int l = t->nodes[pair_index];
			int r = t->nodes[pair_index+1];
			t->storage[branch].left = l;
			t->storage[branch].right = r;
			t->storage[l].parent = branch;
			t->storage[r].parent = branch;
			t->storage[branch].freq = t->storage[l].freq + t->storage[r].freq;
			while( leaf_index>=0 &&
				   t->storage[leafs[leaf_index]].freq <= t->storage[branch].freq )
			{
				int leaf = leafs[leaf_index];
				t->nodes[node_index] = leaf;
				t->storage[leaf].index = node_index;
				node_index--; leaf_index--;
			}
			t->nodes[node_index] = branch;
			t->storage[branch].index = node_index;
			node_index--;
			pair_index -= 2;
		}
	}
	t->storage[t->nodes[0]].parent = -1;
}

static void s5tree_rearrange( Sit5Tree *t, int p )
{
	int p_index = t->storage[p].index;
	int p_freq = t->storage[p].freq;
	int q_index = p_index;
	while( q_index>0 && t->storage[t->nodes[q_index-1]].freq < p_freq ) q_index--;
	if( q_index<p_index )
	{
		int q = t->nodes[q_index];
		int pp = t->storage[p].parent;
		int qp = t->storage[q].parent;
		if( pp<0 || qp<0 ) return;
		if( t->storage[pp].right==p ) t->storage[pp].right = q;
		else t->storage[pp].left = q;
		if( t->storage[qp].right==q ) t->storage[qp].right = p;
		else t->storage[qp].left = p;
		t->storage[p].parent = qp;
		t->storage[q].parent = pp;
		t->nodes[p_index] = q;
		t->storage[q].index = p_index;
		t->nodes[q_index] = p;
		t->storage[p].index = q_index;
	}
}

static void s5tree_update( Sit5Tree *t, int node )
{
	if( t->storage[0].freq==SIT5_RECON ) s5tree_reconstruct( t );
	for(;;)
	{
		t->storage[node].freq++;
		if( t->storage[node].parent<0 ) break;
		s5tree_rearrange( t, node );
		node = t->storage[node].parent;
	}
}

bool Sit5MethodDecode( const BYTE *src, DWORD srclen, BYTE *out, DWORD outlen )
{
	SitMsbBits bits;
	SitCode distcode;
	Sit5Tree tree;
	BYTE window[SIT5_WINSIZE];
	DWORD winpos = 0, o = 0;
	int i;
	bool ok = false;

	if( outlen==0 ) return true;
	bits.data = src; bits.len = srclen; bits.bitpos = 0; bits.fail = false;
	if( !SitCodeFromLengths( &distcode, SIT5_DISTANCE_LENGTHS, 64, 8 ) )
		return false;
	s5tree_init( &tree );

	memset( window, 0, sizeof(window) );
	for( i=0; i<256; i++ )
	{
		DWORD base = (DWORD)i*13 + 18;
		int k;
		for( k=0; k<13; k++ ) window[base+k] = (BYTE)i;
	}
	for( i=0; i<256; i++ ) window[256*13+18+i] = (BYTE)i;
	for( i=0; i<256; i++ ) window[256*13+256+18+i] = (BYTE)(255-i);
	for( i=0; i<128; i++ ) window[256*13+512+18+i] = 0;
	for( i=0; i<110; i++ ) window[256*13+512+128+18+i] = ' ';

	while( o<outlen && !bits.fail )
	{
		int node = 0, value, guard = 0;
		while( tree.storage[node].left>=0 || tree.storage[node].right>=0 )
		{
			int bit = SitMsbBit( &bits );
			int child;
			if( bits.fail || ++guard>SIT5_NODES ) goto done;
			child = bit ? tree.storage[node].left : tree.storage[node].right;
			if( child<0 ) goto done;
			node = child;
		}
		value = tree.storage[node].value;
		s5tree_update( &tree, node );
		if( value<0x100 )
		{
			BYTE b = (BYTE)value;
			window[winpos & (SIT5_WINSIZE-1)] = b;
			winpos++;
			out[o++] = b;
		}
		else
		{
			DWORD length = (DWORD)(value-0x100+3);
			int highbits = SitCodeNextMsb( &distcode, &bits );
			DWORD lowbits, dist, remaining;
			if( highbits<0 ) goto done;
			lowbits = SitMsbRead( &bits, 6 );
			if( bits.fail ) goto done;
			dist = ((DWORD)highbits<<6) + lowbits + 1;
			remaining = outlen-o;
			if( length>remaining ) length = remaining;
			while( length-- > 0 )
			{
				BYTE b = window[(winpos-dist) & (SIT5_WINSIZE-1)];
				window[winpos & (SIT5_WINSIZE-1)] = b;
				winpos++;
				out[o++] = b;
			}
		}
	}
	ok = o==outlen && !bits.fail;
done:
	return ok;
}
