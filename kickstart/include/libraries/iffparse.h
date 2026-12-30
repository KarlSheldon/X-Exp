#ifndef LIBRARIES_IFFPARSE_H
#define LIBRARIES_IFFPARSE_H
#include "exec/types.h"
#include "utility/hooks.h"

#define MAKE_ID(a,b,c,d) (((ULONG)(a)<<24)|((ULONG)(b)<<16)|((ULONG)(c)<<8)|((ULONG)(d)))

/* EA IFF 85 Universal Container & Special Chunk IDs */
#define ID_FORM MAKE_ID('F','O','R','M')
#define ID_LIST MAKE_ID('L','I','S','T')
#define ID_CAT  MAKE_ID('C','A','T',' ')
#define ID_PROP MAKE_ID('P','R','O','P')
#define ID_NULL MAKE_ID(' ',' ',' ',' ')

/* EA IFF 85 Universal Metadata Chunks */
#define ID_NAME MAKE_ID('N','A','M','E')
#define ID_AUTH MAKE_ID('A','U','T','H')
#define ID_COPY MAKE_ID('(','c',')',' ')
#define ID_ANNO MAKE_ID('A','N','N','O')
#define ID_FVER MAKE_ID('F','V','E','R')
#define ID_TEXT MAKE_ID('T','E','X','T')

/* Registered EA IFF 85 FORM Types (1985-1987 spec & addenda) */
#define ID_ILBM MAKE_ID('I','L','B','M')
#define ID_8SVX MAKE_ID('8','S','V','X')
#define ID_FTXT MAKE_ID('F','T','X','T')
#define ID_SMUS MAKE_ID('S','M','U','S')
#define ID_ANIM MAKE_ID('A','N','I','M')
#define ID_ACBM MAKE_ID('A','C','B','M')
#define ID_HEAD MAKE_ID('H','E','A','D')
#define ID_WORD MAKE_ID('W','O','R','D')
#define ID_DR2D MAKE_ID('D','R','2','D')
#define ID_PREF MAKE_ID('P','R','E','F')
#define ID_ICON MAKE_ID('I','C','O','N')
#define ID_16SV MAKE_ID('1','6','S','V')

/* FORM ILBM Chunks (pp. 28-38, 136) */
#define ID_BMHD MAKE_ID('B','M','H','D')
#define ID_CMAP MAKE_ID('C','M','A','P')
#define ID_GRAB MAKE_ID('G','R','A','B')
#define ID_DEST MAKE_ID('D','E','S','T')
#define ID_SPRT MAKE_ID('S','P','R','T')
#define ID_CAMG MAKE_ID('C','A','M','G')
#define ID_CRNG MAKE_ID('C','R','N','G')
#define ID_CCRT MAKE_ID('C','C','R','T')
#define ID_DPPV MAKE_ID('D','P','P','V')
#define ID_BODY MAKE_ID('B','O','D','Y')
#define ID_ABIT MAKE_ID('A','B','I','T')

/* FORM 8SVX Chunks (pp. 72-85) */
#define ID_VHDR MAKE_ID('V','H','D','R')
#define ID_ATAK MAKE_ID('A','T','A','K')
#define ID_RLSE MAKE_ID('R','L','S','E')
#define ID_CHAN MAKE_ID('C','H','A','N')
#define ID_PAN  MAKE_ID('P','A','N',' ')

/* FORM FTXT Chunks (pp. 40-49) */
#define ID_CHRS MAKE_ID('C','H','R','S')
#define ID_FONS MAKE_ID('F','O','N','S')

/* FORM SMUS Chunks & SEvent Codes (pp. 50-71, 141) */
#define ID_SHDR MAKE_ID('S','H','D','R')
#define ID_INS1 MAKE_ID('I','N','S','1')
#define ID_TRAK MAKE_ID('T','R','A','K')

#define SID_FirstNote    0
#define SID_LastNote     127
#define SID_Rest         128
#define SID_Instrument   129
#define SID_TimeSig      130
#define SID_KeySig       131
#define SID_Dynamic      132
#define SID_MIDI_Chnl    133
#define SID_MIDI_Preset  134
#define SID_Clef         135  /* March 25, 1987 EA addendum */
#define SID_Tempo        136  /* March 25, 1987 EA addendum */
#define SID_Mark         255

/* FORM ANIM Chunks (pp. 134-135) */
#define ID_ANHD MAKE_ID('A','N','H','D')
#define ID_DLTA MAKE_ID('D','L','T','A')

/* FORM HEAD / WORD Chunks (pp. 137-140) */
#define ID_NEST MAKE_ID('N','E','S','T')
#define ID_FSCC MAKE_ID('F','S','C','C')
#define ID_FONT MAKE_ID('F','O','N','T')
#define ID_COLR MAKE_ID('C','O','L','R')
#define ID_DOC  MAKE_ID('D','O','C',' ')
#define ID_FOOT MAKE_ID('F','O','O','T')
#define ID_PCTS MAKE_ID('P','C','T','S')
#define ID_PARA MAKE_ID('P','A','R','A')
#define ID_TABS MAKE_ID('T','A','B','S')
#define ID_PAGE MAKE_ID('P','A','G','E')
#define ID_PINF MAKE_ID('P','I','N','F')

/* IFF Masking & Compression modes */
#define mskNone                0
#define mskHasMask             1
#define mskHasTransparentColor 2
#define mskLasso               3

#define cmpNone     0
#define cmpByteRun1 1
#define cmpFibDelta 1

/* iffparse stream commands */
#define IFFCMD_INIT    0
#define IFFCMD_CLEANUP 1
#define IFFCMD_READ    2
#define IFFCMD_WRITE   3
#define IFFCMD_SEEK    4

/* iffparse flags */
#define IFFF_READ      0
#define IFFF_WRITE     1
#define IFFF_RWBITS    1
#define IFFF_FSEEK     (1UL<<1)
#define IFFF_RSEEK     (1UL<<2)
#define IFFF_CLIP      (1UL<<8) /* internal: clipboard-backed handle */

/* ParseIFF control modes */
#define IFFPARSE_SCAN    0
#define IFFPARSE_STEP    1
#define IFFPARSE_RAWSTEP 2

/* StoreLocalItem / EntryHandler / ExitHandler placement */
#define IFFSLI_ROOT 1
#define IFFSLI_TOP  2
#define IFFSLI_PROP 3

/* Standard LocalContextItem identifiers */
#define IFFLCI_PROP           MAKE_ID('p','r','o','p')
#define IFFLCI_COLLECTION     MAKE_ID('c','o','l','l')
#define IFFLCI_ENTRYHANDLER   MAKE_ID('e','n','h','d')
#define IFFLCI_EXITHANDLER    MAKE_ID('e','x','h','d')

/* Return / error codes */
#define IFFERR_EOF       (-1)
#define IFFERR_EOC       (-2)
#define IFFERR_NOSCOPE   (-3)
#define IFFERR_NOMEM     (-4)
#define IFFERR_READ      (-5)
#define IFFERR_WRITE     (-6)
#define IFFERR_SEEK      (-7)
#define IFFERR_MANGLED   (-8)
#define IFFERR_SYNTAX    (-9)
#define IFFERR_NOTIFF    (-10)
#define IFF_RETURN2CLIENT (-12)
#define IFFSIZE_UNKNOWN  (-1)

/* Standard EA IFF 85 Binary Structures (big-endian on disk) */
struct BitMapHeader {
    UWORD w, h;
    WORD  x, y;
    UBYTE nPlanes;
    UBYTE masking;
    UBYTE compression;
    UBYTE pad1;
    UWORD transparentColor;
    UBYTE xAspect, yAspect;
    WORD  pageWidth, pageHeight;
};

struct Point2D {
    WORD x, y;
};

struct DestMerge {
    UBYTE depth;
    UBYTE pad1;
    UWORD planePick;
    UWORD planeOnOff;
    UWORD planeMask;
};

struct CRange {
    WORD  pad1;
    WORD  rate;      /* 16384 = 60 steps/sec */
    WORD  active;    /* nonzero = cycling enabled */
    UBYTE low, high;
};

struct CycleInfo {
    WORD  direction; /* 0=off, 1=fwd, -1=rev */
    UBYTE start, end;
    LONG  seconds;
    LONG  microseconds;
    WORD  pad;
};

struct Voice8Header {
    ULONG oneShotHiSamples;
    ULONG repeatHiSamples;
    ULONG samplesPerHiCycle;
    UWORD samplesPerSec;
    UBYTE ctOctave;
    UBYTE sCompression;
    LONG  volume;    /* Fixed 16.16, Unity = 0x10000 */
};

struct EGPoint {
    UWORD duration;  /* milliseconds */
    LONG  dest;      /* Fixed 16.16, Unity = 0x10000 */
};

struct AnimHeader {
    UBYTE operation;  /* 0=Direct, 1=XOR, 2=LongDelta, 3=ShortDelta, 5=ByteVert */
    UBYTE mask;
    UWORD w, h;
    WORD  x, y;
    ULONG abstime;
    ULONG reltime;    /* jiffies (1/60 sec) */
    UBYTE interleave; /* 0=2 frames back, n=n frames back */
    UBYTE pad0;
    ULONG bits;
    UBYTE pad[16];
};

struct SMUSHeader {
    UWORD tempo;      /* 128ths/min (or beats*128/min) */
    UBYTE volume;
    UBYTE ctTrack;
};

struct LocalContextItem {
    struct MinNode lci_Node;
    ULONG lci_ID;
    ULONG lci_Type;
    ULONG lci_Ident;
    APTR  lci_Data;
    ULONG lci_Size;
    struct Hook *lci_PurgeHook;
    LONG  lci_Depth;
    struct IFFHandle *lci_Owner;
};

struct ContextNode {
    struct MinNode cn_Node;
    LONG  cn_ID;
    LONG  cn_Type;
    LONG  cn_Size;
    LONG  cn_Scan;
    LONG  cn_DataOff; /* internal byte offset inside buffer/stream */
};

struct StoredProperty {
    LONG sp_Size;
    APTR sp_Data;
    LONG sp_Type;
    LONG sp_ID;
    LONG sp_Depth; /* context stack depth owning this property */
    struct StoredProperty *sp_Next;
};

struct CollectionItem {
    struct CollectionItem *ci_Next;
    LONG ci_Size;
    APTR ci_Data;
    LONG ci_Type;
    LONG ci_ID;
    LONG ci_Depth;
};

#define IFF_MAX_DEPTH 16
#define IFF_MAX_RULES 32

struct IFFRule {
    LONG type;
    LONG id;
};

struct IFFHandle {
    ULONG iff_Stream;
    ULONG iff_Flags;
    LONG  iff_Depth;
    /* Internal memory buffer backing (for InitIFFasBuf & file loading) */
    UBYTE *iff_Buf;
    ULONG  iff_BufSize;
    ULONG  iff_BufCap;
    ULONG  iff_Pos;
    BOOL   iff_OwnsBuf;
    BOOL   iff_IsFile;
    char   iff_Path[160];
    /* Context stack */
    struct ContextNode iff_Stack[IFF_MAX_DEPTH];
    LONG   iff_StackTop; /* -1 = empty */
    LONG   iff_WriteSizePos[IFF_MAX_DEPTH];
    LONG   iff_ChunkExitPending[IFF_MAX_DEPTH]; /* internal: exit hook / stop-on-exit tracking */
    /* Chunk rules */
    struct IFFRule iff_PropRules[IFF_MAX_RULES];
    int iff_PropRuleCnt;
    struct IFFRule iff_StopRules[IFF_MAX_RULES];
    int iff_StopRuleCnt;
    struct IFFRule iff_StopExitRules[IFF_MAX_RULES];
    int iff_StopExitRuleCnt;
    struct IFFRule iff_CollRules[IFF_MAX_RULES];
    int iff_CollRuleCnt;
    /* Stored props & collections (depth-scoped) */
    struct StoredProperty *iff_Props;
    struct CollectionItem *iff_Colls;
    /* Context-scoped LocalContextItems (handlers + user items) */
    struct LocalContextItem *iff_LocalItems;
    /* Pending child header / exit state */
    UBYTE iff_AtChunkEnd;
    UBYTE iff_ClipUnit;
    UWORD iff_Pad;
    /* Optional stream hook */
    struct Hook *iff_StreamHook;
};

struct IFFHandle *AllocIFF(void);
void FreeIFF(struct IFFHandle *iff);
void InitIFF(struct IFFHandle *iff, LONG flags, APTR streamHook);
void InitIFFasBuf(struct IFFHandle *iff, UBYTE *buf, ULONG size, BOOL write_mode);
BOOL InitIFFasFile(struct IFFHandle *iff, const char *path, BOOL write_mode);
void InitIFFasDOS(struct IFFHandle *iff);
void InitIFFasClip(struct IFFHandle *iff);
APTR OpenClipboard(LONG unitNumber);
void CloseClipboard(APTR clipHandle);
LONG OpenIFF(struct IFFHandle *iff, LONG rwMode);
void CloseIFF(struct IFFHandle *iff);
LONG ParseIFF(struct IFFHandle *iff, LONG control);
LONG PushChunk(struct IFFHandle *iff, LONG type, LONG id, LONG size);
LONG PopChunk(struct IFFHandle *iff);
LONG ReadChunkBytes(struct IFFHandle *iff, APTR buf, LONG numBytes);
LONG WriteChunkBytes(struct IFFHandle *iff, CONST_APTR buf, LONG numBytes);
LONG ReadChunkRecords(struct IFFHandle *iff, APTR buf, LONG bytesPerRec, LONG numRecs);
LONG WriteChunkRecords(struct IFFHandle *iff, CONST_APTR buf, LONG bytesPerRec, LONG numRecs);
LONG PropChunk(struct IFFHandle *iff, LONG type, LONG id);
LONG PropChunks(struct IFFHandle *iff, const LONG *propArray, LONG numPairs);
struct StoredProperty *FindProp(struct IFFHandle *iff, LONG type, LONG id);
struct ContextNode *FindPropContext(struct IFFHandle *iff);
LONG StopChunk(struct IFFHandle *iff, LONG type, LONG id);
LONG StopChunks(struct IFFHandle *iff, const LONG *propArray, LONG numPairs);
LONG StopOnExit(struct IFFHandle *iff, LONG type, LONG id);
LONG CollectionChunk(struct IFFHandle *iff, LONG type, LONG id);
LONG CollectionChunks(struct IFFHandle *iff, const LONG *propArray, LONG numPairs);
struct CollectionItem *FindCollection(struct IFFHandle *iff, LONG type, LONG id);
struct ContextNode *CurrentChunk(struct IFFHandle *iff);
struct ContextNode *ParentChunk(struct ContextNode *cn);
LONG EntryHandler(struct IFFHandle *iff, LONG type, LONG id, LONG position,
                  struct Hook *handler, APTR object);
LONG ExitHandler(struct IFFHandle *iff, LONG type, LONG id, LONG position,
                 struct Hook *handler, APTR object);
APTR AllocLocalItem(LONG type, LONG id, LONG ident, LONG dataSize);
APTR LocalItemData(APTR localItem);
void SetLocalItemPurge(APTR localItem, struct Hook *purgeHook);
void FreeLocalItem(APTR localItem);
APTR FindLocalItem(struct IFFHandle *iff, LONG type, LONG id, LONG ident);
LONG StoreLocalItem(struct IFFHandle *iff, APTR localItem, LONG position);
void StoreItemInContext(struct IFFHandle *iff, APTR localItem, struct ContextNode *cn);
BOOL GoodID(LONG id);
BOOL GoodType(LONG type);
STRPTR IDtoStr(LONG id, STRPTR buf);

#endif
