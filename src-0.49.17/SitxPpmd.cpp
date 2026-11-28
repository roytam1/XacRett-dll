// StuffItX Brimstone / PPMd variant-G decoder.
//
// Rearchitected C++ implementation of the XADMaster PPMd Variant G /
// Brimstone algorithm. Model constants and update logic are reference-derived;
// this is not a clean-room implementation. Contexts are typed records,
// ordered states are a doubly linked list, and a separate abstract unit budget
// reproduces allocation-pressure decisions without storing model objects in a
// byte arena. No XADMaster source files are vendored.
//
// References: XADMaster PPMd Variant G (Copyright 2017-present MacPaw Way
// Ltd., LGPL-2.1-or-later) and newtua-stuffit/newtua-common (Copyright 2026
// Aleksei Trankov and contributors, LGPL-3.0-or-later). See StuffIt/KI.README.

#include "SitxPpmd.h"

#include <stdlib.h>
#include <string.h>
#include <new>

namespace SitxPpmdIndependent
{

#ifdef SITX_PPMD_DEBUG
static DWORD g_debugCollapseCount = 0;
#endif

typedef DWORD ContextRef;
typedef DWORD StateRef;

static const DWORD INLINE_STATE = 0x80000000UL;
static const DWORD UNIT_SIZE = 12;
static const DWORD BUCKET_COUNT = 38;
static const DWORD LAST_BUCKET_COUNT = 26;
static const DWORD MAX_ORDER = 255;
static const DWORD MAX_STATES = 256;
static const DWORD MAX_HEAP = 64UL * 1024UL * 1024UL;
static const DWORD RANGE_BOTTOM = 0x10000UL;
static const DWORD BINARY_TOTAL = 16384;
static const DWORD FREQ_LIMIT = 124;

typedef char BucketLayoutCheck[(BUCKET_COUNT == 4 + 4 + 4 + LAST_BUCKET_COUNT) ? 1 : -1];
typedef char LastBucketCheck[(LAST_BUCKET_COUNT > 0 && 28 + 4 * (LAST_BUCKET_COUNT - 1) == 128) ? 1 : -1];

#pragma pack(push, 1)
struct StateValue
{
    BYTE symbol;
    BYTE frequency;
    ContextRef successor;
};

struct ContextRecord
{
    WORD frequencySum;
    ContextRef suffix;
    StateRef firstState;
    DWORD stateBlock;
    StateValue inlineState;
    BYTE lastIndex;
    BYTE flags;
};

struct StateNode
{
    StateRef previous;
    StateRef next;
    ContextRef successor;
    BYTE symbol;
    BYTE frequency;
};

struct BudgetBlock
{
    DWORD startUnit;
    DWORD nextFree;
    BYTE bucket;
    BYTE onFreeList;
};

struct EscapeBucket
{
    WORD sum;
    BYTE shift;
    BYTE period;
};
#pragma pack(pop)

typedef char StateValueSizeCheck[(sizeof(StateValue) == 6) ? 1 : -1];
typedef char ContextSizeCheck[(sizeof(ContextRecord) == 22) ? 1 : -1];
typedef char StateNodeSizeCheck[(sizeof(StateNode) == 14) ? 1 : -1];
typedef char BudgetBlockSizeCheck[(sizeof(BudgetBlock) == 10) ? 1 : -1];

class RangeDecoder
{
public:
    RangeDecoder()
        : m_data(NULL), m_size(0), m_cursor(0), m_low(0), m_code(0),
          m_width(0), m_failed(false)
    {
    }

    bool open(const BYTE *data, DWORD size)
    {
        if( !data || size<4 ) return false;
        m_data = data;
        m_size = size;
        m_cursor = 0;
        m_low = 0;
        m_code = 0;
        m_width = 0xFFFFFFFFUL;
        m_failed = false;
        for( DWORD i=0; i<4; i++ )
        {
            BYTE value;
            if( !takeByte(value) ) return false;
            m_code = (m_code << 8) | value;
        }
        return true;
    }

    bool draw(DWORD total, DWORD &rank)
    {
        if( m_failed || total==0 ) return false;
        DWORD quantum = m_width / total;
        if( quantum==0 ) return false;
        rank = (m_code - m_low) / quantum;
        if( rank>=total ) return false;
        m_width = quantum;
        return true;
    }

    bool choose(DWORD lower, DWORD upper)
    {
        if( m_failed || lower>=upper ) return false;
        m_low += m_width * lower;
        m_width *= upper - lower;
        return renorm();
    }

    bool weightedBit(DWORD weight, DWORD total, int &bit)
    {
        DWORD rank;
        if( weight==0 || weight>=total || !draw(total,rank) ) return false;
        if( rank<weight )
        {
            if( !choose(0,weight) ) return false;
            bit = 0;
        }
        else
        {
            if( !choose(weight,total) ) return false;
            bit = 1;
        }
        return true;
    }

private:
    bool takeByte(BYTE &value)
    {
        if( m_cursor>=m_size )
        {
            m_failed = true;
            return false;
        }
        value = m_data[m_cursor++];
        return true;
    }

    bool renorm()
    {
        // A conforming interval needs only a few bytes.  The turn limit is a
        // corruption guard, not a substitute for the normal arithmetic test.
        for( DWORD turn=0; turn<64; turn++ )
        {
            if( ((m_low ^ (m_low + m_width)) & 0xFF000000UL) != 0 )
            {
                if( m_width>=RANGE_BOTTOM ) return true;
                m_width = (0UL - m_low) & (RANGE_BOTTOM - 1);
            }
            if( m_width==0 ) return fail();
            BYTE value;
            if( !takeByte(value) ) return false;
            m_code = (m_code << 8) | value;
            m_width <<= 8;
            m_low <<= 8;
        }
        return fail();
    }

    bool fail()
    {
        m_failed = true;
        return false;
    }

    const BYTE *m_data;
    DWORD m_size;
    DWORD m_cursor;
    DWORD m_low;
    DWORD m_code;
    DWORD m_width;
    bool m_failed;
};

class UnitBudget
{
public:
    UnitBudget()
        : m_blocks(NULL), m_capacity(0), m_used(0), m_low(0), m_high(0),
          m_failed(false)
    {
        memset(m_freeHeads, 0, sizeof(m_freeHeads));
        memset(m_requestBucket, 0, sizeof(m_requestBucket));
        memset(m_bucketWidth, 0, sizeof(m_bucketWidth));
    }

    ~UnitBudget() { release(); }

    bool create(DWORD bytes)
    {
        release();
        if( bytes<UNIT_SIZE || bytes>MAX_HEAP ) return false;
        m_capacity = bytes / UNIT_SIZE;
        /* Handles are 1-based; slot zero is deliberately unused. */
        if( m_capacity==0 || m_capacity>=0xFFFFFFFFUL / sizeof(BudgetBlock) ) return false;
        m_blocks = (BudgetBlock*)malloc((size_t)(m_capacity+1) * sizeof(BudgetBlock));
        if( !m_blocks )
        {
            m_capacity = 0;
            return false;
        }
        if( !makeLayout() )
        {
            release();
            return false;
        }
        reset();
        return true;
    }

    void release()
    {
        free(m_blocks);
        m_blocks = NULL;
        m_capacity = 0;
        m_used = 0;
        m_low = 0;
        m_high = 0;
        m_failed = false;
        memset(m_freeHeads, 0, sizeof(m_freeHeads));
    }

    void reset()
    {
        if( !m_blocks || m_capacity==0 ) return;
        memset(m_freeHeads, 0, sizeof(m_freeHeads));
        m_used = 0;
        m_low = 0;
        m_high = m_capacity;
        m_failed = false;
    }

    bool failed() const { return m_failed; }
    DWORD blockCount() const { return m_used; }

    DWORD takeContext()
    {
        if( m_failed || !m_blocks ) return 0;
        if( m_high>m_low )
        {
            DWORD start = --m_high;
            return makeBlock(start, 0);
        }
        return takeUnits(1);
    }

    DWORD takeUnits(DWORD count)
    {
        if( m_failed || count==0 || count>128 ) return 0;
        DWORD bucket = m_requestBucket[count-1];
        if( m_freeHeads[bucket] ) return popFree(bucket);

        DWORD width = m_bucketWidth[bucket];
        if( m_low>m_high ) return 0;
        if( width<=m_high-m_low )
        {
            DWORD start = m_low;
            m_low += width;
            return makeBlock(start, (BYTE)bucket);
        }

        for( DWORD larger=bucket+1; larger<BUCKET_COUNT; larger++ )
        {
            if( !m_freeHeads[larger] ) continue;
            DWORD token = popFree(larger);
            if( !token ) return 0;
            if( !divideBlock(token, larger, bucket) ) return 0;
            return token;
        }
        return 0;
    }

    DWORD enlarge(DWORD token, DWORD oldCount)
    {
        if( m_failed || oldCount==0 || oldCount>=128 ) return 0;
        DWORD oldBucket = m_requestBucket[oldCount-1];
        DWORD newBucket = m_requestBucket[oldCount];
        if( oldBucket==newBucket ) return token;
        DWORD replacement = takeUnits(oldCount+1);
        if( !replacement ) return 0;
        if( !giveBack(token, oldCount) )
        {
            m_failed = true;
            return 0;
        }
        return replacement;
    }

    DWORD reduce(DWORD token, DWORD oldCount, DWORD newCount)
    {
        if( m_failed || oldCount==0 || oldCount>128 ||
            newCount==0 || newCount>oldCount ) return 0;
        DWORD oldBucket = m_requestBucket[oldCount-1];
        DWORD newBucket = m_requestBucket[newCount-1];
        if( oldBucket==newBucket ) return token;

        if( m_freeHeads[newBucket] )
        {
            DWORD replacement = popFree(newBucket);
            if( !replacement ) return 0;
            if( !giveBack(token, oldCount) )
            {
                m_failed = true;
                return 0;
            }
            return replacement;
        }

        if( !divideBlock(token, oldBucket, newBucket) ) return 0;
        return token;
    }

    bool giveBack(DWORD token, DWORD count)
    {
        if( m_failed || count==0 || count>128 || !validToken(token) ) return false;
        DWORD bucket = m_requestBucket[count-1];
        BudgetBlock &block = m_blocks[token];
        if( block.bucket!=bucket || block.onFreeList ) return false;
        block.nextFree = m_freeHeads[bucket];
        block.onFreeList = 1;
        m_freeHeads[bucket] = token;
        return true;
    }

private:
    bool appendWidth(BYTE *width, DWORD &position, BYTE value)
    {
        if( position>=BUCKET_COUNT ) return false;
        width[position++] = value;
        return true;
    }

    bool makeLayout()
    {
        struct ClassMapScratch
        {
            BYTE width[BUCKET_COUNT];
            BYTE canary[8];
        };
        ClassMapScratch scratch;
        DWORD position = 0;
        DWORD i;
        memset(&scratch, 0, sizeof(scratch));
        memset(scratch.canary, 0xC3, sizeof(scratch.canary));

        for( i=0; i<4; i++ )
            if( !appendWidth(scratch.width, position, (BYTE)(1+i)) ) return false;
        for( i=0; i<4; i++ )
            if( !appendWidth(scratch.width, position, (BYTE)(6+2*i)) ) return false;
        for( i=0; i<4; i++ )
            if( !appendWidth(scratch.width, position, (BYTE)(15+3*i)) ) return false;
        for( i=0; i<LAST_BUCKET_COUNT; i++ )
            if( !appendWidth(scratch.width, position, (BYTE)(28+4*i)) ) return false;

        if( position!=BUCKET_COUNT || scratch.width[BUCKET_COUNT-1]!=128 ) return false;
        for( i=0; i<sizeof(scratch.canary); i++ )
            if( scratch.canary[i]!=0xC3 ) return false;

        memcpy(m_bucketWidth, scratch.width, sizeof(m_bucketWidth));
        DWORD bucket = 0;
        for( i=1; i<=128; i++ )
        {
            while( bucket<BUCKET_COUNT-1 && m_bucketWidth[bucket]<i ) bucket++;
            m_requestBucket[i-1] = (BYTE)bucket;
        }
        return true;
    }

    bool validToken(DWORD token) const
    {
        return m_blocks && token>0 && token<=m_used;
    }

    DWORD makeBlock(DWORD start, BYTE bucket)
    {
        if( m_failed || bucket>=BUCKET_COUNT || m_used>=m_capacity ) return 0;
        DWORD width = m_bucketWidth[bucket];
        if( width==0 || start>=m_capacity || width>m_capacity-start ) return failBudget();
        DWORD token = ++m_used;
        BudgetBlock &block = m_blocks[token];
        block.startUnit = start;
        block.nextFree = 0;
        block.bucket = bucket;
        block.onFreeList = 0;
        return token;
    }

    DWORD popFree(DWORD bucket)
    {
        if( bucket>=BUCKET_COUNT || !m_freeHeads[bucket] ) return 0;
        DWORD token = m_freeHeads[bucket];
        if( !validToken(token) ) return failBudget();
        BudgetBlock &block = m_blocks[token];
        if( block.bucket!=bucket || !block.onFreeList ) return failBudget();
        m_freeHeads[bucket] = block.nextFree;
        block.nextFree = 0;
        block.onFreeList = 0;
        return token;
    }

    DWORD failBudget()
    {
        m_failed = true;
        return 0;
    }

    bool divideBlock(DWORD token, DWORD oldBucket, DWORD newBucket)
    {
        if( oldBucket>=BUCKET_COUNT || newBucket>=BUCKET_COUNT || newBucket>oldBucket ||
            !validToken(token) ) return failBudgetBool();
        BudgetBlock &block = m_blocks[token];
        if( block.bucket!=oldBucket || block.onFreeList ) return failBudgetBool();

        DWORD oldWidth = m_bucketWidth[oldBucket];
        DWORD newWidth = m_bucketWidth[newBucket];
        if( newWidth>=oldWidth || oldWidth>m_capacity ||
            block.startUnit>m_capacity-oldWidth ) return failBudgetBool();
        DWORD cursor = block.startUnit + newWidth;
        DWORD remaining = oldWidth - newWidth;

        DWORD firstBucket = m_requestBucket[remaining-1];
        if( m_bucketWidth[firstBucket]!=remaining )
        {
            if( firstBucket==0 ) return failBudgetBool();
            firstBucket--;
            DWORD remainder = makeBlock(cursor, (BYTE)firstBucket);
            if( !remainder ) return false;
            DWORD width = m_bucketWidth[firstBucket];
            cursor += width;
            remaining -= width;
            if( !giveBack(remainder, width) ) return false;
        }
        if( remaining==0 || remaining>128 ) return failBudgetBool();
        DWORD finalBucket = m_requestBucket[remaining-1];
        DWORD remainder = makeBlock(cursor, (BYTE)finalBucket);
        if( !remainder || !giveBack(remainder, m_bucketWidth[finalBucket]) ) return false;
        block.bucket = (BYTE)newBucket;
        return true;
    }

    bool failBudgetBool()
    {
        m_failed = true;
        return false;
    }

    BudgetBlock *m_blocks;
    DWORD m_capacity;
    DWORD m_used;
    DWORD m_low;
    DWORD m_high;
    bool m_failed;
    DWORD m_freeHeads[BUCKET_COUNT];
    BYTE m_requestBucket[128];
    BYTE m_bucketWidth[BUCKET_COUNT];
};

class BrimstoneMachine
{
public:
    BrimstoneMachine()
        : m_contexts(NULL), m_nodes(NULL), m_contextCapacity(0), m_nodeCapacity(0),
          m_nodesUsed(0), m_nodeFree(0), m_minContext(0), m_mediumContext(0),
          m_maxContext(0), m_foundState(0), m_orderFall(0), m_initialEscape(0),
          m_runLength(0), m_initialRunLength(0), m_lastMask(0), m_escapeCount(1),
          m_previousSuccess(0), m_scale(0), m_modelOrder(0), m_broken(false),
          m_needRestart(false), m_collapseCount(0)
    {
    }

    ~BrimstoneMachine()
    {
        free(m_contexts);
        free(m_nodes);
    }

    bool start(const BYTE *source, DWORD sourceLength, DWORD heapBytes, DWORD order)
    {
        if( !source || sourceLength<4 || order==0 || order>MAX_ORDER ||
            heapBytes<UNIT_SIZE || heapBytes>MAX_HEAP ) return false;

        DWORD units = heapBytes / UNIT_SIZE;
        /* Context and node handles are 1-based and may equal capacity. */
        if( units==0 || units>=0xFFFFFFFFUL / sizeof(ContextRecord) ||
            units>=0xFFFFFFFFUL / (2 * sizeof(StateNode)) ) return false;

        m_contextCapacity = units;
        m_nodeCapacity = units * 2;
        m_contexts = (ContextRecord*)malloc((size_t)(m_contextCapacity+1) * sizeof(ContextRecord));
        m_nodes = (StateNode*)malloc((size_t)(m_nodeCapacity+1) * sizeof(StateNode));
        if( !m_contexts || !m_nodes || !m_budget.create(heapBytes) ||
            !m_coder.open(source, sourceLength) )
        {
            m_broken = true;
            return false;
        }

        m_modelOrder = order;
        m_collapseCount = 0;
        m_escapeCount = 1;
        m_previousSuccess = 0;
        m_lastMask = 0;
        m_orderFall = 1;
        m_runLength = 0;
        m_initialRunLength = 0;
        m_initialEscape = 0;
        m_foundState = 0;
        m_scale = 0;
        m_broken = false;
        m_needRestart = false;
        return resetModel();
    }

    int readByte()
    {
        if( m_broken || !m_minContext ) return -1;
        DWORD count = contextCount(m_minContext);
        if( count==0 ) return corruption();

        if( count==1 )
        {
            if( !readBinary(m_minContext) ) return -2;
        }
        else
        {
            if( !readOrdinary(m_minContext) ) return -2;
        }

        DWORD suffixSteps = 0;
        while( m_foundState==0 )
        {
            for( ;; )
            {
                if( ++suffixSteps>m_modelOrder+1 ) return corruption();
                m_orderFall++;
                ContextRef next;
                if( !getSuffix(m_minContext, next) ) return -2;
                m_minContext = next;
                if( !m_minContext ) return -1;
                if( getContext(m_minContext).lastIndex!=m_lastMask )
                {
                    break;
                }
            }
            if( !readEscaped(m_minContext) ) return -2;
        }

        StateValue selected;
        if( !loadState(m_foundState, selected) ) return -2;
        BYTE result = selected.symbol;
        if( m_orderFall==0 && selected.successor &&
            getContext(selected.successor).flags==0 )
        {
            m_minContext = selected.successor;
            m_mediumContext = selected.successor;
        }
        else
        {
            if( !learnSymbol() ) return -2;
            if( m_escapeCount==0 ) clearMasks();
        }
        return result;
    }

    DWORD collapseCount() const { return m_collapseCount; }
#ifdef SITX_PPMD_DEBUG
    DWORD debugContextCapacity() const { return m_contextCapacity; }
    DWORD debugContextHandles() const { return m_budget.blockCount(); }
    DWORD debugNodeCapacity() const { return m_nodeCapacity; }
    DWORD debugNodeHandles() const { return m_nodesUsed; }
    bool debugFillContexts() { while( makeContext() ) {} return !m_broken; }
    bool debugFillNodes() { while( takeNode() ) {} return !m_broken; }
    bool debugProbeContextCapacity()
    { memset(&m_contexts[m_contextCapacity],0,sizeof(m_contexts[0])); return !m_broken; }
    bool debugProbeNodeCapacity()
    { memset(&m_nodes[m_nodeCapacity],0,sizeof(m_nodes[0])); return !m_broken; }
#endif

private:
    enum
    {
        REROOT_WITH_FOUND = 0,
        REROOT_WITH_EXTRA = 1,
        REROOT_AFTER_HIT = 2
    };

    int corruption()
    {
        m_broken = true;
        return -2;
    }

    ContextRecord *contextPtr(ContextRef reference)
    {
        if( reference==0 || reference>m_budget.blockCount() ||
            reference>m_contextCapacity ) return NULL;
        return &m_contexts[reference];
    }

    ContextRecord &getContext(ContextRef reference)
    {
        return m_contexts[reference];
    }

    bool getSuffix(ContextRef reference, ContextRef &suffix)
    {
        ContextRecord *context = contextPtr(reference);
        if( !context ) return false;
        suffix = context->suffix;
        return suffix==0 || contextPtr(suffix)!=NULL;
    }

    StateRef inlineState(ContextRef context)
    {
        return INLINE_STATE | context;
    }

    bool stateReference(StateRef reference)
    {
        if( reference==0 ) return false;
        if( reference & INLINE_STATE )
            return contextPtr(reference & ~INLINE_STATE)!=NULL;
        return reference<=m_nodesUsed;
    }

    bool loadState(StateRef reference, StateValue &value)
    {
        if( !stateReference(reference) ) return false;
        if( reference & INLINE_STATE )
        {
            value = getContext(reference & ~INLINE_STATE).inlineState;
            return true;
        }
        StateNode &node = m_nodes[reference];
        value.symbol = node.symbol;
        value.frequency = node.frequency;
        value.successor = node.successor;
        return true;
    }

    bool storeState(StateRef reference, const StateValue &value)
    {
        if( !stateReference(reference) ) return false;
        if( reference & INLINE_STATE )
        {
            ContextRecord &context = getContext(reference & ~INLINE_STATE);
            context.inlineState = value;
            // The original format aliases the inline state over SummFreq.
            // Preserve that observable value for the one-state update path.
            context.frequencySum = (WORD)(value.symbol | ((WORD)value.frequency << 8));
            return true;
        }
        StateNode &node = m_nodes[reference];
        node.symbol = value.symbol;
        node.frequency = value.frequency;
        node.successor = value.successor;
        return true;
    }

    DWORD contextCount(ContextRef reference)
    {
        ContextRecord *context = contextPtr(reference);
        if( !context ) return 0;
        return context->flags ? 0 : (DWORD)context->lastIndex + 1;
    }

    StateRef findState(ContextRef context, BYTE symbol)
    {
        DWORD count = contextCount(context);
        if( count==0 ) return 0;
        if( count==1 )
            return getContext(context).firstState ? getContext(context).firstState :
                                                  inlineState(context);
        StateRef cursor = getContext(context).firstState;
        for( DWORD i=0; i<count; i++ )
        {
            if( !cursor || !stateReference(cursor) || (cursor & INLINE_STATE) ) return 0;
            if( m_nodes[cursor].symbol==symbol ) return cursor;
            cursor = m_nodes[cursor].next;
        }
        return 0;
    }

    DWORD takeNode()
    {
        DWORD reference;
        if( m_nodeFree )
        {
            reference = m_nodeFree;
            m_nodeFree = m_nodes[reference].previous;
        }
        else
        {
            if( m_nodesUsed>=m_nodeCapacity )
            {
                m_needRestart = true;
                return 0;
            }
            reference = ++m_nodesUsed;
        }
        memset(&m_nodes[reference], 0, sizeof(m_nodes[reference]));
        return reference;
    }

    void returnNode(DWORD reference)
    {
        if( !reference || reference>m_nodesUsed ) return;
        m_nodes[reference].previous = m_nodeFree;
        m_nodes[reference].next = 0;
        m_nodeFree = reference;
    }

    ContextRef makeContext()
    {
        ContextRef reference = m_budget.takeContext();
        if( !reference )
        {
            m_needRestart = true;
            return 0;
        }
        if( !contextPtr(reference) )
        {
            m_broken = true;
            return 0;
        }
        memset(&m_contexts[reference], 0, sizeof(m_contexts[reference]));
        return reference;
    }

    ContextRef makeChild(ContextRef parent, StateRef parentState, StateRef initialState)
    {
        ContextRef child = makeContext();
        if( !child ) return 0;
        ContextRecord &record = getContext(child);
        record.suffix = parent;
        record.lastIndex = 0;
        record.flags = 0;

        StateValue link;
        if( !loadState(parentState, link) ) return 0;
        link.successor = child;
        if( !storeState(parentState, link) ) return 0;
        if( initialState )
        {
            StateValue first;
            if( !loadState(initialState, first) || !storeState(inlineState(child), first) )
                return 0;
        }
        return child;
    }

    bool seedTables()
    {
        static const WORD initialBinaryEscape[16] =
        {
            0x3CDD, 0x1F3F, 0x59BF, 0x48F3,
            0x5FFB, 0x5545, 0x63D1, 0x5D9D,
            0x64A1, 0x5ABC, 0x6632, 0x6051,
            0x68F6, 0x549B, 0x6BCA, 0x3AB0
        };
        DWORD row, column;
        for( row=0; row<6; row++ ) m_binaryIndex[row] = (BYTE)(2*row);
        for( row=6; row<50; row++ ) m_binaryIndex[row] = 12;
        for( row=50; row<256; row++ ) m_binaryIndex[row] = 14;
        for( row=0; row<4; row++ ) m_escapeIndex[row] = (BYTE)row;
        for( row=4; row<12; row++ ) m_escapeIndex[row] = (BYTE)(4+((row-4)>>1));
        for( row=12; row<44; row++ ) m_escapeIndex[row] = (BYTE)(8+((row-12)>>2));
        for( row=44; row<256; row++ ) m_escapeIndex[row] = (BYTE)(16+((row-44)>>3));

        for( row=0; row<128; row++ )
            for( column=0; column<16; column++ )
                m_binaryProbability[row][column] =
                    (WORD)(BINARY_TOTAL - initialBinaryEscape[column] / (row+2));

        for( row=0; row<43; row++ )
            for( column=0; column<8; column++ )
            {
                m_escapeBuckets[row][column].sum = (WORD)((4*row+10)<<3);
                m_escapeBuckets[row][column].shift = 3;
                m_escapeBuckets[row][column].period = 3;
            }
        m_dummyEscape.sum = 0;
        m_dummyEscape.shift = 7;
        m_dummyEscape.period = 0;
        return true;
    }

    bool resetModel()
    {
        m_needRestart = false;
        m_budget.reset();
        if( m_budget.failed() ) return false;
        m_nodesUsed = 0;
        m_nodeFree = 0;
        memset(m_symbolMasks, 0, sizeof(m_symbolMasks));
        m_previousSuccess = 0;
        m_orderFall = 1;
        m_runLength = 0;
        m_initialRunLength = 0;
        m_initialEscape = 0;
        m_foundState = 0;
        m_lastMask = 0;
        m_escapeCount = 1;
        m_scale = 0;
        seedTables();

        ContextRef root = makeContext();
        if( !root ) return false;
        ContextRecord &rootRecord = getContext(root);
        rootRecord.lastIndex = 255;
        rootRecord.flags = 0;
        rootRecord.frequencySum = 385;
        DWORD rootBlock = m_budget.takeUnits(128);
        if( !rootBlock )
        {
            m_needRestart = true;
            return false;
        }
        rootRecord.stateBlock = rootBlock;

        StateRef previous = 0;
        for( DWORD symbol=0; symbol<256; symbol++ )
        {
            DWORD node = takeNode();
            if( !node ) return false;
            StateNode &record = m_nodes[node];
            record.previous = previous;
            record.next = 0;
            record.symbol = (BYTE)symbol;
            record.frequency = symbol<128 ? 2 : 1;
            record.successor = 0;
            if( previous ) m_nodes[previous].next = node;
            else rootRecord.firstState = node;
            previous = node;
        }

        m_maxContext = root;
        StateRef parentState = rootRecord.firstState;
        for( DWORD depth=1; ; depth++ )
        {
            ContextRef child = makeChild(m_maxContext, parentState, 0);
            if( !child ) return false;
            m_maxContext = child;
            if( depth==m_modelOrder ) break;
            parentState = inlineState(child);
            StateValue seed;
            seed.symbol = 0;
            seed.frequency = 1;
            seed.successor = 0;
            if( !storeState(parentState, seed) ) return false;
        }
        getContext(m_maxContext).flags = 1;
        if( !getSuffix(m_maxContext, m_minContext) || !m_minContext ) return false;
        m_mediumContext = m_minContext;
        return true;
    }

    bool restartAfterPressure()
    {
        if( !resetModel() ) return false;
        m_escapeCount = 0;
        return true;
    }

    void clearMasks()
    {
        m_escapeCount = 1;
        memset(m_symbolMasks, 0, sizeof(m_symbolMasks));
    }

    bool readBinary(ContextRef context)
    {
        StateRef sole = inlineState(context);
        StateValue state;
        ContextRef suffix;
        if( !loadState(sole, state) || !getSuffix(context, suffix) || !suffix ) return false;
        if( state.frequency==0 || state.frequency>128 ) return false;
        DWORD column = m_previousSuccess + m_binaryIndex[getContext(suffix).lastIndex];
        if( column>=16 ) return false;
        WORD &probability = m_binaryProbability[state.frequency-1][column];
        int bit;
        if( !m_coder.weightedBit(probability, BINARY_TOTAL, bit) ) return false;
        DWORD mean = (probability + 32) >> 7;

        if( bit==0 )
        {
            m_previousSuccess = 1;
            m_runLength++;
            m_foundState = sole;
            if( state.frequency<128 ) state.frequency++;
            if( !storeState(sole, state) ) return false;
            if( (DWORD)probability+128<mean ) return false;
            probability = (WORD)(probability + 128 - mean);
        }
        else
        {
            static const BYTE escapeByProbability[16] =
                {25, 14, 9, 7, 5, 5, 4, 4, 4, 3, 3, 3, 2, 2, 2, 2};
            m_previousSuccess = 0;
            m_foundState = 0;
            m_lastMask = 0;
            m_symbolMasks[state.symbol] = m_escapeCount;
            if( probability<mean ) return false;
            probability = (WORD)(probability - mean);
            m_initialEscape = escapeByProbability[probability >> 10];
        }
        return true;
    }

    bool readOrdinary(ContextRef context)
    {
        ContextRecord &record = getContext(context);
        DWORD count = contextCount(context);
        if( count<2 || !record.firstState ) return false;
        m_scale = record.frequencySum;
        if( m_scale==0 ) return false;

        DWORD rank;
        if( !m_coder.draw(m_scale, rank) ) return false;
        StateRef cursor = record.firstState;
        StateValue state;
        if( !loadState(cursor, state) || state.frequency==0 || state.frequency>m_scale )
            return false;
        DWORD high = state.frequency;

        if( rank<high )
        {
            if( !m_coder.choose(0, high) ) return false;
            if( 2*high>m_scale )
            {
                m_previousSuccess = 1;
                m_runLength++;
            }
            else m_previousSuccess = 0;
            m_foundState = cursor;
            state.frequency = (BYTE)(state.frequency + 4);
            if( !storeState(cursor, state) || m_scale+4>0xFFFF ) return false;
            record.frequencySum = (WORD)(m_scale+4);
            if( state.frequency>FREQ_LIMIT && !rebalance(context) ) return false;
            return true;
        }

        m_previousSuccess = 0;
        for( DWORD index=1; index<count; index++ )
        {
            cursor = m_nodes[cursor].next;
            if( !cursor || !loadState(cursor, state) || state.frequency==0 ) return false;
            high += state.frequency;
            if( high>m_scale ) return false;
            if( high>rank )
            {
                if( !m_coder.choose(high-state.frequency, high) ) return false;
                StateValue updated = state;
                updated.frequency = (BYTE)(updated.frequency + 4);
                if( !storeState(cursor, updated) || m_scale+4>0xFFFF ) return false;
                record.frequencySum = (WORD)(m_scale+4);
                StateRef previous = m_nodes[cursor].previous;
                if( !previous ) return false;
                StateValue preceding;
                if( !loadState(previous, preceding) ) return false;
                if( updated.frequency>preceding.frequency )
                {
                    if( !storeState(cursor, preceding) || !storeState(previous, updated) )
                        return false;
                    m_foundState = previous;
                    if( updated.frequency>FREQ_LIMIT && !rebalance(context) ) return false;
                }
                else m_foundState = cursor;
                return true;
            }
        }

        if( !m_coder.choose(high, m_scale) ) return false;
        m_lastMask = record.lastIndex;
        m_foundState = 0;
        cursor = record.firstState;
        for( DWORD maskIndex=0; maskIndex<count; maskIndex++ )
        {
            if( !cursor || !loadState(cursor, state) ) return false;
            m_symbolMasks[state.symbol] = m_escapeCount;
            cursor = m_nodes[cursor].next;
        }
        return true;
    }

    DWORD escapeMean(EscapeBucket &bucket)
    {
        DWORD value = bucket.sum >> bucket.shift;
        bucket.sum = (WORD)(bucket.sum - value);
        value &= 0x03FF;
        return value ? value : 1;
    }

    void advanceEscape(EscapeBucket &bucket)
    {
        if( bucket.shift>=7 || bucket.period==0 ) return;
        bucket.period--;
        if( bucket.period==0 )
        {
            bucket.sum = (WORD)(bucket.sum * 2);
            bucket.period = (BYTE)(3U << bucket.shift);
            bucket.shift++;
        }
    }

    bool readEscaped(ContextRef context)
    {
        ContextRecord &record = getContext(context);
        int difference = (int)record.lastIndex - (int)m_lastMask;
        if( difference<1 || difference>256 ) return false;
        EscapeBucket *bucket = &m_dummyEscape;
        if( record.lastIndex!=255 )
        {
            ContextRef suffix;
            if( !getSuffix(context, suffix) || !suffix ) return false;
            int suffixLast = getContext(suffix).lastIndex;
            DWORD count = contextCount(context);
            if( count==0 ) return false;
            int slot = (difference<suffixLast-(int)record.lastIndex ? 1 : 0) +
                       (record.frequencySum<11*count ? 2 : 0) +
                       ((int)m_lastMask+1>difference ? 4 : 0);
            DWORD row = m_escapeIndex[difference-1];
            if( row>=43 || slot<0 || slot>=8 ) return false;
            bucket = &m_escapeBuckets[row][slot];
            m_scale = escapeMean(*bucket);
        }
        else m_scale = 1;

        DWORD count = contextCount(context);
        if( count<2 || !record.firstState ) return false;
        DWORD total = 0;
        DWORD used = 0;
        StateRef cursor = record.firstState;
        for( int index=0; index<difference; index++ )
        {
            StateValue state;
            while( cursor && loadState(cursor, state) &&
                   m_symbolMasks[state.symbol]==m_escapeCount )
            {
                if( cursor & INLINE_STATE ) return false;
                cursor = m_nodes[cursor].next;
            }
            if( !cursor || !loadState(cursor, state) || state.frequency==0 || used>=MAX_STATES )
                return false;
            total += state.frequency;
            if( total>0xFFFF ) return false;
            m_candidates[used++] = cursor;
            if( cursor & INLINE_STATE ) return false;
            cursor = m_nodes[cursor].next;
        }
        if( m_scale>0xFFFF-total ) return false;
        m_scale += total;

        DWORD rank;
        if( !m_coder.draw(m_scale, rank) ) return false;
        if( rank<total )
        {
            DWORD selected = 0;
            DWORD high = 0;
            StateValue state;
            if( !loadState(m_candidates[0], state) ) return false;
            high = state.frequency;
            while( high<=rank && selected+1<used )
            {
                selected++;
                if( !loadState(m_candidates[selected], state) ) return false;
                high += state.frequency;
            }
            if( !m_coder.choose(high-state.frequency, high) ) return false;
            advanceEscape(*bucket);
            m_foundState = m_candidates[selected];
            state.frequency = (BYTE)(state.frequency + 4);
            if( !storeState(m_foundState, state) ) return false;
            if( !getContext(context).frequencySum || getContext(context).frequencySum+4>0xFFFF )
                return false;
            getContext(context).frequencySum = (WORD)(getContext(context).frequencySum+4);
            if( state.frequency>FREQ_LIMIT && !rebalance(context) ) return false;
            m_escapeCount++;
            m_runLength = m_initialRunLength;
        }
        else
        {
            if( !m_coder.choose(total, m_scale) ) return false;
            m_lastMask = record.lastIndex;
            bucket->sum = (WORD)(bucket->sum + m_scale);
            m_foundState = 0;
            for( DWORD candidateIndex=0; candidateIndex<used; candidateIndex++ )
            {
                StateValue state;
                if( !loadState(m_candidates[candidateIndex], state) ) return false;
                m_symbolMasks[state.symbol] = m_escapeCount;
            }
        }
        return true;
    }

    bool rebalance(ContextRef context)
    {
        ContextRecord &record = getContext(context);
        DWORD count = contextCount(context);
        if( count<2 || count>MAX_STATES || !record.firstState ||
            (m_foundState & INLINE_STATE) ) return false;

        StateValue found;
        if( !loadState(m_foundState, found) || found.frequency>251 ) return false;
        found.frequency = (BYTE)(found.frequency + 4);
        if( !storeState(m_foundState, found) ) return false;

        int escapeMass = (int)record.frequencySum + 4;
        int stateMass = 0;
        int adder = m_orderFall==0 ? 0 : 1;
        StateRef cursor = record.firstState;
        for( DWORD index=0; index<count; index++ )
        {
            if( !cursor || (cursor & INLINE_STATE) ) return false;
            escapeMass -= m_nodes[cursor].frequency;
            if( escapeMass<0 ) return false;
            m_nodes[cursor].frequency = (BYTE)((m_nodes[cursor].frequency + adder) >> 1);
            stateMass += m_nodes[cursor].frequency;
            m_sortedStates[index] = cursor;
            cursor = m_nodes[cursor].next;
        }
        if( cursor ) return false;

        // Stable insertion ordering gives the same decreasing-frequency list
        // as an in-place array sort, while retaining node identity.
        for( DWORD sortIndex=1; sortIndex<count; sortIndex++ )
        {
            StateRef moving = m_sortedStates[sortIndex];
            BYTE frequency = m_nodes[moving].frequency;
            DWORD position = sortIndex;
            while( position>0 &&
                   m_nodes[m_sortedStates[position-1]].frequency<frequency )
            {
                m_sortedStates[position] = m_sortedStates[position-1];
                position--;
            }
            m_sortedStates[position] = moving;
        }

        StateRef head = m_sortedStates[0];
        StateRef previous = 0;
        for( DWORD linkIndex=0; linkIndex<count; linkIndex++ )
        {
            StateRef node = m_sortedStates[linkIndex];
            m_nodes[node].previous = previous;
            m_nodes[node].next = 0;
            if( previous ) m_nodes[previous].next = node;
            previous = node;
        }
        record.firstState = head;

        DWORD zeros = 0;
        while( zeros<count && m_nodes[m_sortedStates[count-1-zeros]].frequency==0 )
            zeros++;
        DWORD oldUnits = (count+1) >> 1;
        if( zeros )
        {
            escapeMass += (int)zeros;
            DWORD kept = count - zeros;
            if( kept==0 ) return false;
            if( kept==1 )
            {
                StateValue only;
                if( !loadState(head, only) ) return false;
                int frequency = only.frequency;
                int turns = 0;
                do
                {
                    frequency = (frequency+1) >> 1;
                    escapeMass >>= 1;
                    if( ++turns>32 ) return false;
                }
                while( escapeMass>1 );
                only.frequency = (BYTE)frequency;

                for( DWORD freeIndex=0; freeIndex<count; freeIndex++ )
                    returnNode(m_sortedStates[freeIndex]);
                if( !m_budget.giveBack(record.stateBlock, oldUnits) ) return false;
                record.firstState = 0;
                record.stateBlock = 0;
                record.lastIndex = 0;
                record.flags = 0;
                if( !storeState(inlineState(context), only) ) return false;
                m_foundState = inlineState(context);
                m_collapseCount++;
#ifdef SITX_PPMD_DEBUG
                g_debugCollapseCount++;
#endif
                return true;
            }

            record.lastIndex = (BYTE)(kept-1);
            for( DWORD zeroIndex=kept; zeroIndex<count; zeroIndex++ )
                returnNode(m_sortedStates[zeroIndex]);
            DWORD newUnits = (kept+1) >> 1;
            if( newUnits!=oldUnits )
            {
                DWORD replacement = m_budget.reduce(record.stateBlock, oldUnits, newUnits);
                if( !replacement ) return false;
                record.stateBlock = replacement;
            }
        }

        if( stateMass<0 || stateMass>0xFFFF || escapeMass<0 ) return false;
        DWORD finalSum = (DWORD)stateMass + ((DWORD)escapeMass+1)/2;
        if( finalSum>0xFFFF ) return false;
        record.frequencySum = (WORD)finalSum;
        m_foundState = record.firstState;
        return true;
    }

    bool convertSingleContext(ContextRef context)
    {
        ContextRecord &record = getContext(context);
        if( contextCount(context)!=1 ) return false;
        DWORD block = m_budget.takeUnits(1);
        if( !block )
        {
            m_needRestart = true;
            return false;
        }
        DWORD node = takeNode();
        if( !node )
        {
            m_budget.giveBack(block, 1);
            return false;
        }
        StateValue original = record.inlineState;
        m_nodes[node].previous = 0;
        m_nodes[node].next = 0;
        m_nodes[node].symbol = original.symbol;
        m_nodes[node].frequency = original.frequency;
        m_nodes[node].successor = original.successor;
        record.firstState = node;
        record.stateBlock = block;
        // The external block has room for two records, but only one logical
        // state exists until appendState publishes the second one.
        record.lastIndex = 0;
        record.flags = 0;
        if( original.frequency<FREQ_LIMIT/4-1 )
            m_nodes[node].frequency = (BYTE)(original.frequency*2);
        else
            m_nodes[node].frequency = FREQ_LIMIT-4;
        record.frequencySum = (WORD)(m_nodes[node].frequency + m_initialEscape +
                                     (contextCount(m_minContext)>3 ? 1 : 0));
        return true;
    }

    bool appendState(ContextRef context, const StateValue &value, StateRef &added)
    {
        ContextRecord &record = getContext(context);
        DWORD count = contextCount(context);
        if( count<1 || count>=MAX_STATES || !record.firstState ) return false;

        DWORD node = takeNode();
        if( !node ) return false;
        StateRef tail = record.firstState;
        if( !tail ) return false;
        for( DWORD index=1; index<count; index++ )
        {
            if( m_nodes[tail].next==0 ) return false;
            tail = m_nodes[tail].next;
        }
        m_nodes[node].previous = tail;
        m_nodes[node].next = 0;
        m_nodes[node].symbol = value.symbol;
        m_nodes[node].frequency = value.frequency;
        m_nodes[node].successor = value.successor;
        m_nodes[tail].next = node;
        record.lastIndex = (BYTE)count;
        added = node;
        return true;
    }

    bool learnSymbol()
    {
        StateValue found;
        if( !loadState(m_foundState, found) ) return false;
        StateRef extraState = 0;
        ContextRef minimumSuffix;
        if( !getSuffix(m_minContext, minimumSuffix) ) return false;

        if( found.frequency<FREQ_LIMIT/4 && minimumSuffix )
        {
            DWORD suffixCount = contextCount(minimumSuffix);
            if( suffixCount==0 ) return false;
            if( suffixCount!=1 )
            {
                StateRef state = findState(minimumSuffix, found.symbol);
                if( !state ) return false;
                StateValue item;
                if( !loadState(state, item) ) return false;
                if( state!=getContext(minimumSuffix).firstState )
                {
                    StateRef previous = m_nodes[state].previous;
                    StateValue preceding;
                    if( !previous || !loadState(previous, preceding) ) return false;
                    if( item.frequency>=preceding.frequency )
                    {
                        if( !storeState(state, preceding) || !storeState(previous, item) )
                            return false;
                        state = previous;
                        if( !loadState(state, item) ) return false;
                    }
                }
                if( item.frequency<7*FREQ_LIMIT/8 )
                {
                    item.frequency = (BYTE)(item.frequency+2);
                    if( !storeState(state, item) ) return false;
                    ContextRecord &suffix = getContext(minimumSuffix);
                    if( suffix.frequencySum+2>0xFFFF ) return false;
                    suffix.frequencySum = (WORD)(suffix.frequencySum+2);
                }
                extraState = state;
            }
            else
            {
                StateRef state = inlineState(minimumSuffix);
                StateValue item;
                if( !loadState(state, item) ) return false;
                if( item.frequency<32 )
                {
                    item.frequency++;
                    if( !storeState(state, item) ) return false;
                }
                extraState = state;
            }
        }

        if( m_orderFall==0 )
        {
            if( !reroot(REROOT_AFTER_HIT, 0) )
            {
                if( m_needRestart ) return restartAfterPressure();
                return false;
            }
            m_minContext = found.successor;
            m_mediumContext = m_minContext;
            return m_minContext!=0;
        }

        m_orderFall--;
        ContextRef successor;
        int rerootMode = REROOT_WITH_FOUND;
        if( m_orderFall==0 )
        {
            successor = found.successor;
            rerootMode = REROOT_WITH_EXTRA;
        }
        else
        {
            successor = makeContext();
            if( !successor ) return restartAfterPressure();
            getContext(successor).flags = 1;
        }

        if( getContext(m_maxContext).flags==1 )
        {
            StateValue top = getContext(m_maxContext).inlineState;
            top.symbol = found.symbol;
            top.successor = successor;
            if( !storeState(inlineState(m_maxContext), top) ) return false;
        }

        DWORD minimumCount = contextCount(m_minContext);
        if( minimumCount==0 ) return false;
        int remainder = (int)getContext(m_minContext).frequencySum -
                        (int)minimumCount - ((int)found.frequency-1);
        if( remainder<0 ) return false;

        ContextRef current = m_mediumContext;
        DWORD pathSteps = 0;
        while( current!=m_minContext )
        {
            if( ++pathSteps>m_modelOrder+1 ) return false;
            ContextRecord &record = getContext(current);
            DWORD currentCount = contextCount(current);
            if( currentCount==0 || currentCount>=MAX_STATES ) return false;
            if( currentCount!=1 )
            {
                if( (currentCount & 1)==0 )
                {
                    DWORD replacement = m_budget.enlarge(record.stateBlock, currentCount/2);
                    if( !replacement ) return restartAfterPressure();
                    record.stateBlock = replacement;
                }
                if( 4*currentCount<=minimumCount && record.frequencySum<=8*currentCount )
                    record.frequencySum = (WORD)(record.frequencySum+2);
                if( 2*currentCount<minimumCount )
                    record.frequencySum = (WORD)(record.frequencySum+1);
            }
            else if( !convertSingleContext(current) )
            {
                if( m_needRestart ) return restartAfterPressure();
                return false;
            }

            DWORD product = 2 * found.frequency * ((DWORD)record.frequencySum+6);
            DWORD comparison = (DWORD)remainder + record.frequencySum;
            DWORD addedFrequency;
            if( product<6*comparison )
            {
                addedFrequency = product>=4*comparison ? 3 : (product>comparison ? 2 : 1);
                record.frequencySum = (WORD)(record.frequencySum+3);
            }
            else
            {
                addedFrequency = product>=15*comparison ? 7 :
                                 (product>=12*comparison ? 6 :
                                  (product>=9*comparison ? 5 : 4));
                record.frequencySum = (WORD)(record.frequencySum+addedFrequency);
            }
            if( record.frequencySum>0xFFFF ) return false;

            StateValue fresh;
            fresh.symbol = found.symbol;
            fresh.frequency = (BYTE)addedFrequency;
            fresh.successor = successor;
            StateRef added;
            if( !appendState(current, fresh, added) )
            {
                if( m_needRestart ) return restartAfterPressure();
                return false;
            }
            ContextRef next;
            if( !getSuffix(current, next) || !next ) return false;
            current = next;
        }

        if( found.successor )
        {
            if( getContext(found.successor).flags==1 )
            {
                if( !reroot(rerootMode, extraState) )
                {
                    if( m_needRestart ) return restartAfterPressure();
                    return false;
                }
            }
            StateValue currentFound;
            if( !loadState(m_foundState, currentFound) ) return false;
            m_minContext = currentFound.successor;
        }
        else
        {
            found.successor = successor;
            if( !storeState(m_foundState, found) ) return false;
            m_orderFall++;
        }
        if( !successor || !contextPtr(successor) || !m_minContext ) return false;
        m_mediumContext = m_minContext;
        m_maxContext = successor;
        return true;
    }

    bool reroot(int mode, StateRef extraState)
    {
        ContextRef context = m_minContext;
        StateValue found;
        if( !loadState(m_foundState, found) || !found.successor ) return false;
        ContextRef upper = found.successor;
        DWORD trailCount = 0;
        bool skipWalk = false;

        if( mode==REROOT_WITH_FOUND )
        {
            m_trail[trailCount++] = m_foundState;
            ContextRef suffix;
            if( !getSuffix(context, suffix) ) return false;
            if( !suffix ) skipWalk = true;
        }
        else if( mode==REROOT_AFTER_HIT )
        {
            ContextRef suffix;
            if( !getSuffix(context, suffix) || !suffix ) return false;
            context = suffix;
        }

        if( !skipWalk && extraState )
        {
            ContextRef suffix;
            StateValue extra;
            if( !getSuffix(context, suffix) || !suffix ||
                !loadState(extraState, extra) ) return false;
            context = suffix;
            if( extra.successor!=upper )
            {
                context = extra.successor;
                if( !context ) return false;
                skipWalk = true;
            }
            else
            {
                if( trailCount>=MAX_ORDER ) return false;
                m_trail[trailCount++] = extraState;
                if( !getSuffix(context, suffix) ) return false;
                if( !suffix ) skipWalk = true;
            }
        }

        if( !skipWalk )
        {
            for( ;; )
            {
                ContextRef suffix;
                if( !getSuffix(context, suffix) || !suffix ) return false;
                context = suffix;
                StateRef state = findState(context, found.symbol);
                if( !state ) return false;
                StateValue item;
                if( !loadState(state, item) ) return false;
                if( item.successor!=upper )
                {
                    context = item.successor;
                    if( !context ) return false;
                    break;
                }
                if( trailCount>=MAX_ORDER ) return false;
                m_trail[trailCount++] = state;
                if( !getSuffix(context, suffix) ) return false;
                if( !suffix ) break;
            }
        }

        StateRef upperState = inlineState(upper);
        StateValue upperValue;
        if( !loadState(upperState, upperValue) ) return false;
        DWORD count = contextCount(context);
        if( count!=1 )
        {
            if( count<2 ) return false;
            StateRef state = findState(context, upperValue.symbol);
            if( !state ) return false;
            StateValue item;
            if( !loadState(state, item) ) return false;
            int oldFrequency = (int)item.frequency - 1;
            int mass = (int)getContext(context).frequencySum -
                       (int)getContext(context).lastIndex - 1 - oldFrequency;
            if( oldFrequency<0 || mass<0 ) return false;
            int frequency;
            if( 2*oldFrequency<=mass )
                frequency = 5*oldFrequency>mass ? 2 : 1;
            else
            {
                if( mass==0 ) return false;
                frequency = 1 + (2*oldFrequency + 3*mass - 1) / (2*mass);
            }
            if( frequency<1 || frequency>255 ) return false;
            upperValue.frequency = (BYTE)frequency;
            if( !storeState(upperState, upperValue) ) return false;
        }
        else
        {
            StateValue one;
            if( !loadState(inlineState(context), one) ) return false;
            upperValue.frequency = one.frequency;
            if( !storeState(upperState, upperValue) ) return false;
        }

        for( int index=(int)trailCount-1; index>=0; index-- )
        {
            ContextRef child = makeChild(context, m_trail[index], upperState);
            if( !child ) return false;
            context = child;
        }
        if( m_orderFall==0 )
        {
            ContextRecord &record = getContext(upper);
            record.lastIndex = 0;
            record.flags = 0;
            record.firstState = 0;
            record.stateBlock = 0;
            record.suffix = context;
            // Keep the aliased one-state SummFreq value coherent.
            record.frequencySum = (WORD)(record.inlineState.symbol |
                                         ((WORD)record.inlineState.frequency << 8));
        }
        return true;
    }

    RangeDecoder m_coder;
    UnitBudget m_budget;
    ContextRecord *m_contexts;
    StateNode *m_nodes;
    DWORD m_contextCapacity;
    DWORD m_nodeCapacity;
    DWORD m_nodesUsed;
    DWORD m_nodeFree;
    ContextRef m_minContext;
    ContextRef m_mediumContext;
    ContextRef m_maxContext;
    StateRef m_foundState;
    int m_orderFall;
    int m_initialEscape;
    int m_runLength;
    int m_initialRunLength;
    BYTE m_lastMask;
    BYTE m_escapeCount;
    BYTE m_previousSuccess;
    DWORD m_scale;
    DWORD m_modelOrder;
    bool m_broken;
    bool m_needRestart;
    DWORD m_collapseCount;

    BYTE m_symbolMasks[256];
    BYTE m_binaryIndex[256];
    BYTE m_escapeIndex[256];
    WORD m_binaryProbability[128][16];
    EscapeBucket m_escapeBuckets[43][8];
    EscapeBucket m_dummyEscape;
    StateRef m_candidates[MAX_STATES];
    StateRef m_sortedStates[MAX_STATES];
    StateRef m_trail[MAX_ORDER];
};

} // namespace SitxPpmdIndependent

#ifdef SITX_PPMD_DEBUG
extern "C" DWORD SitxPpmdDebugCollapseCount()
{
    return SitxPpmdIndependent::g_debugCollapseCount;
}
#endif

bool SitxPpmdDecodeEx( const BYTE *src, DWORD srclen, DWORD outlen, BYTE *out,
                       DWORD allocsize, DWORD order )
{
    if( !src || srclen<4 || (outlen && !out) || allocsize<SitxPpmdIndependent::UNIT_SIZE ||
        allocsize>SitxPpmdIndependent::MAX_HEAP || order==0 ||
        order>SitxPpmdIndependent::MAX_ORDER ) return false;
    if( outlen==0 ) return true;

#ifdef SITX_PPMD_DEBUG
    SitxPpmdIndependent::g_debugCollapseCount = 0;
#endif
    SitxPpmdIndependent::BrimstoneMachine *machine =
        (SitxPpmdIndependent::BrimstoneMachine*)malloc(sizeof(SitxPpmdIndependent::BrimstoneMachine));
    if( !machine ) return false;
    new (machine) SitxPpmdIndependent::BrimstoneMachine();
    bool ok = machine->start(src, srclen, allocsize, order);
    for( DWORD index=0; ok && index<outlen; index++ )
    {
        int value = machine->readByte();
        if( value<0 || value>255 )
        {
            ok = false;
            break;
        }
        out[index] = (BYTE)value;
    }
    machine->~BrimstoneMachine();
    free(machine);
    return ok;
}

bool SitxPpmdDecode( const BYTE *src, DWORD srclen, DWORD outlen, BYTE *out )
{
    return SitxPpmdDecodeEx(src, srclen, outlen, out,
                            SITX_PPMD_DEFAULT_ALLOCSIZE, SITX_PPMD_DEFAULT_ORDER);
}
