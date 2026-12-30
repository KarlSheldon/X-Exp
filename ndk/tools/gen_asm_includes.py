#!/usr/bin/env python3
"""Generate clean-room AmigaOS 3.1/3.2 & AmI x64 v0.7 68060 assembly .i includes.
All LVO offsets match standard Kickstart 3.1/3.2 and m68k_kernel/sched/exec_core.c.
"""
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "include_asm"))

HDR = """; ** Clean-room AmI x64 v0.7 / AmigaOS 3.1/3.2 compatible include
; ** File: {path}
; ** For AmI x64 Asm 1.0 (MC68000-MC68060 + FPU + MMU)
"""

FILES = {}

def put(relpath, body):
    FILES[relpath] = HDR.format(path=relpath) + "\n" + body.strip() + "\n"

# ==================== EXEC ====================
put("exec/types.i", """
TRUE            EQU     1
FALSE           EQU     0
NULL            EQU     0
BYTE_SIZE       EQU     1
WORD_SIZE       EQU     2
LONG_SIZE       EQU     4
""")

put("exec/nodes.i", """
LN_SUCC         EQU     0
LN_PRED         EQU     4
LN_TYPE         EQU     8
LN_PRI          EQU     9
LN_NAME         EQU     10
LN_SIZE         EQU     14

NT_UNKNOWN      EQU     0
NT_TASK         EQU     1
NT_INTERRUPT    EQU     2
NT_DEVICE       EQU     3
NT_MSGPORT      EQU     4
NT_MESSAGE      EQU     5
NT_FREEMSG      EQU     6
NT_REPLYMSG     EQU     7
NT_RESOURCE     EQU     8
NT_LIBRARY      EQU     9
NT_MEMORY       EQU     10
NT_FONT         EQU     12
NT_PROCESS      EQU     13
NT_SEMAPHORE    EQU     14
NT_SIGNALSEM    EQU     15
""")

put("exec/lists.i", """
LH_HEAD         EQU     0
LH_TAIL         EQU     4
LH_TAILPRED     EQU     8
LH_TYPE         EQU     12
LH_PAD          EQU     13
LH_SIZE         EQU     14
""")

put("exec/ports.i", """
MP_FLAGS        EQU     14
MP_SIGBIT       EQU     15
MP_SIGTASK      EQU     16
MP_MSGLIST      EQU     20
MP_SIZE         EQU     34

MN_REPLYPORT    EQU     14
MN_LENGTH       EQU     18
MN_SIZE         EQU     20

PA_SIGNAL       EQU     0
PA_SOFTINT      EQU     1
PA_IGNORE       EQU     2
""")

put("exec/memory.i", """
MEMF_ANY        EQU     0
MEMF_PUBLIC     EQU     1
MEMF_CHIP       EQU     2
MEMF_FAST       EQU     4
MEMF_LOCAL      EQU     256
MEMF_24BITDMA   EQU     512
MEMF_KICK       EQU     1024
MEMF_CLEAR      EQU     65536
MEMF_LARGEST    EQU     131072
MEMF_REVERSE    EQU     262144
MEMF_TOTAL      EQU     524288
MEMF_NO_EXPUNGE EQU     $80000000
""")

put("exec/tasks.i", """
TC_FLAGS        EQU     14
TC_STATE        EQU     15
TC_IDNESTCNT    EQU     16
TC_TDNESTCNT    EQU     17
TC_SIGALLOC     EQU     18
TC_SIGWAIT      EQU     22
TC_SIGRECVD     EQU     26
TC_SIGEXCEPT    EQU     30
TC_SPREG        EQU     54
TC_SPLOWER      EQU     58
TC_SPUPPER      EQU     62
TC_SIZE         EQU     92

TS_INVALID      EQU     0
TS_ADDED        EQU     1
TS_RUN          EQU     2
TS_READY        EQU     3
TS_WAIT         EQU     4
TS_EXCEPT       EQU     5
TS_REMOVED      EQU     6

SIGB_ABORT      EQU     0
SIGB_CHILD      EQU     1
SIGB_BLIT       EQU     4
SIGB_SINGLE     EQU     4
SIGB_INTUITION  EQU     5
SIGB_NET        EQU     7
SIGB_DOS        EQU     8
SIGF_CTRL_C     EQU     $1000
SIGF_CTRL_D     EQU     $2000
SIGF_CTRL_E     EQU     $4000
SIGF_CTRL_F     EQU     $8000
""")

put("exec/libraries.i", """
LIB_FLAGS       EQU     14
LIB_PAD         EQU     15
LIB_NEGSIZE     EQU     16
LIB_POSSIZE     EQU     18
LIB_VERSION     EQU     20
LIB_REVISION    EQU     22
LIB_IDSTRING    EQU     24
LIB_SUM         EQU     28
LIB_OPENCNT     EQU     32
LIB_SIZE        EQU     34
""")

put("exec/io.i", """
IO_DEVICE       EQU     20
IO_UNIT         EQU     24
IO_COMMAND      EQU     28
IO_FLAGS        EQU     30
IO_ERROR        EQU     31
IO_ACTUAL       EQU     32
IO_LENGTH       EQU     36
IO_DATA         EQU     40
IO_OFFSET       EQU     44
IOSTD_SIZE      EQU     48

CMD_INVALID     EQU     0
CMD_RESET       EQU     1
CMD_READ        EQU     2
CMD_WRITE       EQU     3
CMD_UPDATE      EQU     4
CMD_CLEAR       EQU     5
CMD_STOP        EQU     6
CMD_START       EQU     7
CMD_FLUSH       EQU     8
CMD_NONSTD      EQU     9
IOF_QUICK       EQU     1
""")

put("exec/execbase.i", """
ABSEXECBASE     EQU     4
SoftVer         EQU     34
LowMemChkSum    EQU     36
ChkBase         EQU     38
ColdCapture     EQU     42
CoolCapture     EQU     46
WarmCapture     EQU     50
ThisTask        EQU     276
IdleCount       EQU     280
DispCount       EQU     284
AttnFlags       EQU     296
MemList         EQU     322
ResourceList    EQU     336
DeviceList      EQU     350
IntrList        EQU     364
LibList         EQU     378
PortList        EQU     392
TaskReady       EQU     406
TaskWait        EQU     420

AFF_68010       EQU     1
AFF_68020       EQU     2
AFF_68030       EQU     4
AFF_68040       EQU     8
AFF_68881       EQU     16
AFF_68882       EQU     32
AFF_FPU40       EQU     64
AFF_68060       EQU     128
""")

EXEC_LIB = """
_LVOSupervisor          EQU     -30
_LVOInitCode            EQU     -72
_LVOInitStruct          EQU     -78
_LVOMakeLibrary         EQU     -84
_LVOMakeFunctions       EQU     -90
_LVOFindResident        EQU     -96
_LVOInitResident        EQU     -102
_LVOAlert               EQU     -108
_LVODebug               EQU     -114
_LVODisable             EQU     -120
_LVOEnable              EQU     -126
_LVOForbid              EQU     -132
_LVOPermit              EQU     -138
_LVOSetSR               EQU     -144
_LVOSuperState          EQU     -150
_LVOUserState           EQU     -156
_LVOSetIntVector        EQU     -162
_LVOAddIntServer        EQU     -168
_LVORemIntServer        EQU     -174
_LVOCause               EQU     -180
_LVOAllocate            EQU     -186
_LVODeallocate          EQU     -192
_LVOAllocMem            EQU     -198
_LVOAllocAbs            EQU     -204
_LVOFreeMem             EQU     -210
_LVOAvailMem            EQU     -216
_LVOAllocEntry          EQU     -222
_LVOFreeEntry           EQU     -228
_LVOInsert              EQU     -234
_LVOAddHead             EQU     -240
_LVOAddTail             EQU     -246
_LVORemove              EQU     -252
_LVORemHead             EQU     -258
_LVORemTail             EQU     -264
_LVOEnqueue             EQU     -270
_LVOFindName            EQU     -276
_LVOAddTask             EQU     -282
_LVORemTask             EQU     -288
_LVOFindTask            EQU     -294
_LVOSetTaskPri          EQU     -300
_LVOSetSignal           EQU     -306
_LVOSetExcept           EQU     -312
_LVOWait                EQU     -318
_LVOSignal              EQU     -324
_LVOAllocSignal         EQU     -330
_LVOFreeSignal          EQU     -336
_LVOAddPort             EQU     -354
_LVORemPort             EQU     -360
_LVOPutMsg              EQU     -366
_LVOGetMsg              EQU     -372
_LVOReplyMsg            EQU     -378
_LVOWaitPort            EQU     -384
_LVOFindPort            EQU     -390
_LVOAddLibrary          EQU     -396
_LVORemLibrary          EQU     -402
_LVOOldOpenLibrary      EQU     -408
_LVOCloseLibrary        EQU     -414
_LVOSetFunction         EQU     -420
_LVOSumLibrary          EQU     -426
_LVOAddDevice           EQU     -432
_LVORemDevice           EQU     -438
_LVOOpenDevice          EQU     -444
_LVOCloseDevice         EQU     -450
_LVODoIO                EQU     -456
_LVOSendIO              EQU     -462
_LVOCheckIO             EQU     -468
_LVOWaitIO              EQU     -474
_LVOAbortIO             EQU     -480
_LVOAddResource         EQU     -486
_LVORemResource         EQU     -492
_LVOOpenResource        EQU     -498
_LVORawDoFmt            EQU     -522
_LVOTypeOfMem           EQU     -534
_LVOOpenLibrary         EQU     -552
_LVOInitSemaphore       EQU     -558
_LVOObtainSemaphore     EQU     -564
_LVOReleaseSemaphore    EQU     -570
_LVOAttemptSemaphore    EQU     -576
_LVOCopyMem             EQU     -624
_LVOCopyMemQuick        EQU     -630
_LVOCacheClearU         EQU     -636
_LVOCacheClearE         EQU     -642
_LVOCacheControl        EQU     -648
_LVOCreateIORequest     EQU     -654
_LVODeleteIORequest     EQU     -660
_LVOCreateMsgPort       EQU     -666
_LVODeleteMsgPort       EQU     -672
_LVOAllocVec            EQU     -684
_LVOFreeVec             EQU     -690
_LVOCreatePool          EQU     -696
_LVODeletePool          EQU     -702
_LVOAllocPooled         EQU     -708
_LVOFreePooled          EQU     -714
_LVOTaggedOpenLibrary   EQU     -810
"""
put("exec/exec_lib.i", EXEC_LIB)
put("lvo/exec_lib.i", EXEC_LIB)

put("exec/exec.i", """
        INCLUDE "exec/types.i"
        INCLUDE "exec/nodes.i"
        INCLUDE "exec/lists.i"
        INCLUDE "exec/ports.i"
        INCLUDE "exec/memory.i"
        INCLUDE "exec/tasks.i"
        INCLUDE "exec/libraries.i"
        INCLUDE "exec/io.i"
        INCLUDE "exec/execbase.i"
        INCLUDE "exec/exec_lib.i"
""")

# ==================== DOS ====================
put("dos/dos.i", """
MODE_OLDFILE    EQU     1005
MODE_NEWFILE    EQU     1006
MODE_READWRITE  EQU     1004
OFFSET_BEGINNING EQU    -1
OFFSET_CURRENT  EQU     0
OFFSET_END      EQU     1
ACCESS_READ     EQU     -2
ACCESS_WRITE    EQU     -1
SHARED_LOCK     EQU     -2
EXCLUSIVE_LOCK  EQU     -1

RETURN_OK       EQU     0
RETURN_WARN     EQU     5
RETURN_ERROR    EQU     10
RETURN_FAIL     EQU     20
""")

put("dos/dosextens.i", """
pr_MsgPort      EQU     92
pr_CIS          EQU     156
pr_COS          EQU     160
pr_CurrentDir   EQU     152
pr_CLI          EQU     172
fib_DiskKey     EQU     0
fib_DirEntryType EQU    4
fib_FileName    EQU     8
fib_Protection  EQU     116
fib_Size        EQU     124
fib_SIZEOF      EQU     260
""")

put("dos/dostags.i", """
TAG_USER        EQU     $80000000
NP_Seglist      EQU     TAG_USER+1001
NP_Name         EQU     TAG_USER+1003
NP_StackSize    EQU     TAG_USER+1004
NP_Priority     EQU     TAG_USER+1005
NP_Entry        EQU     TAG_USER+1007
SYS_Input       EQU     TAG_USER+33
SYS_Output      EQU     TAG_USER+34
SYS_Asynch      EQU     TAG_USER+35
""")

DOS_LIB = """
_LVOOpen                EQU     -30
_LVOClose               EQU     -36
_LVORead                EQU     -42
_LVOWrite               EQU     -48
_LVOInput               EQU     -54
_LVOOutput              EQU     -60
_LVOSeek                EQU     -66
_LVODeleteFile          EQU     -72
_LVORename              EQU     -78
_LVOLock                EQU     -84
_LVOUnLock              EQU     -90
_LVODupLock             EQU     -96
_LVOExamine             EQU     -102
_LVOExNext              EQU     -108
_LVOInfo                EQU     -114
_LVOCreateDir           EQU     -120
_LVOCurrentDir          EQU     -126
_LVOIoErr               EQU     -132
_LVOCreateProc          EQU     -138
_LVOExit                EQU     -144
_LVOLoadSeg             EQU     -150
_LVOUnLoadSeg           EQU     -156
_LVODelay               EQU     -198
_LVOWaitForChar         EQU     -204
_LVOParentDir           EQU     -210
_LVOExecute             EQU     -222
_LVOSetProtection       EQU     -186
_LVOSetComment          EQU     -180
_LVODateStamp           EQU     -192
_LVOAllocDosObject      EQU     -228
_LVOFreeDosObject       EQU     -234
_LVOExamineFH           EQU     -390
_LVOFGetC               EQU     -306
_LVOFPutC               EQU     -312
_LVOFGets               EQU     -336
_LVOFPuts               EQU     -342
_LVOSystemTagList       EQU     -606
_LVOReadArgs            EQU     -798
_LVOFreeArgs            EQU     -858
_LVOGetVar              EQU     -906
_LVOSetVar              EQU     -900
_LVODeleteVar           EQU     -912
_LVOVPrintf             EQU     -954
_LVOWriteChars          EQU     -942
_LVOPutStr              EQU     -948
"""
put("dos/dos_lib.i", DOS_LIB)
put("lvo/dos_lib.i", DOS_LIB)

# ==================== INTUITION ====================
put("intuition/intuition.i", """
IDCMP_CLOSEWINDOW EQU   $00000200
IDCMP_MOUSEBUTTONS EQU  $00000008
IDCMP_MOUSEMOVE EQU     $00000010
IDCMP_GADGETUP  EQU     $00000040
IDCMP_MENUPICK  EQU     $00000100
IDCMP_RAWKEY    EQU     $00000400
IDCMP_VANILLAKEY EQU    $00200000
IDCMP_NEWSIZE   EQU     $00000002

WFLG_SIZEGADGET EQU     $00000001
WFLG_DRAGBAR    EQU     $00000002
WFLG_DEPTHGADGET EQU    $00000004
WFLG_CLOSEGADGET EQU    $00000008
WFLG_ACTIVATE   EQU     $00001000
WFLG_GIMMEZEROZERO EQU  $00000400
WFLG_SIMPLE_REFRESH EQU $00000040

WA_Left         EQU     $80000064
WA_Top          EQU     $80000065
WA_Width        EQU     $80000066
WA_Height       EQU     $80000067
WA_Title        EQU     $8000006E
WA_IDCMP        EQU     $8000006A
WA_Flags        EQU     $8000006B
WA_CustomScreen EQU     $80000070
WA_InnerWidth   EQU     $80000076
WA_InnerHeight  EQU     $80000077
WA_PubScreen    EQU     $80000079
WA_Activate     EQU     $80000089
WA_CloseGadget  EQU     $80000084
WA_DragBar      EQU     $80000082
WA_DepthGadget  EQU     $80000083
WA_SizeGadget   EQU     $80000081
WA_SimpleRefresh EQU    $8000008C
WA_SmartRefresh EQU     $8000008D
""")
put("intuition/intuitionbase.i", """
ib_ActiveWindow EQU     52
ib_ActiveScreen EQU     56
ib_FirstScreen  EQU     60
""")
put("intuition/screens.i", """
WBENCHSCREEN    EQU     1
CUSTOMSCREEN    EQU     15
PUBLICSCREEN    EQU     16
sc_Width        EQU     12
sc_Height       EQU     14
sc_RastPort     EQU     84
sc_ViewPort     EQU     44
""")
put("intuition/gadgetclass.i", """
GA_ID           EQU     $80030001
GA_Left         EQU     $80030002
GA_Top          EQU     $80030003
GA_Width        EQU     $80030004
GA_Height       EQU     $80030005
GA_Text         EQU     $80030007
GA_Disabled     EQU     $8003000E
GA_Selected     EQU     $8003000F
""")
INT_LIB = """
_LVOClearDMRequest      EQU     -48
_LVOClearMenuStrip      EQU     -54
_LVOCloseScreen         EQU     -66
_LVOCloseWindow         EQU     -72
_LVOCurrentTime         EQU     -84
_LVODisplayBeep         EQU     -96
_LVODoubleClick         EQU     -102
_LVODrawBorder          EQU     -108
_LVODrawImage           EQU     -114
_LVOItemAddress         EQU     -144
_LVOModifyIDCMP         EQU     -150
_LVOMoveWindow          EQU     -168
_LVOOffMenu             EQU     -180
_LVOOnMenu              EQU     -192
_LVOOpenScreen          EQU     -198
_LVOOpenWindow          EQU     -204
_LVOPostEvent           EQU     -228
_LVOScreenToBack        EQU     -246
_LVOScreenToFront       EQU     -252
_LVOSetMenuStrip        EQU     -264
_LVOSetWindowTitles     EQU     -276
_LVOSizeWindow          EQU     -288
_LVOWindowToBack        EQU     -306
_LVOWindowToFront       EQU     -312
_LVOAutoRequest         EQU     -348
_LVOEasyRequestArgs     EQU     -588
_LVOOpenScreenTagList   EQU     -612
_LVOOpenWindowTagList   EQU     -606
_LVOLockPubScreen       EQU     -510
_LVOUnlockPubScreen     EQU     -516
_LVONewObjectA          EQU     -636
_LVODisposeObject       EQU     -642
_LVOSetAttrsA           EQU     -648
_LVOGetAttr             EQU     -654
"""
put("intuition/intuition_lib.i", INT_LIB)
put("lvo/intuition_lib.i", INT_LIB)

# ==================== GRAPHICS ====================
put("graphics/gfx.i", """
bm_BytesPerRow  EQU     0
bm_Rows         EQU     2
bm_Flags        EQU     4
bm_Depth        EQU     5
bm_Planes       EQU     8
BMF_CLEAR       EQU     1
BMF_DISPLAYABLE EQU     2
BMF_INTERLEAVED EQU     4
""")
put("graphics/gfxbase.i", """
gb_ActiView     EQU     34
gb_copinit      EQU     38
gb_DefaultFont  EQU     154
gb_DisplayFlags EQU     206
""")
put("graphics/rastport.i", """
rp_BitMap       EQU     4
rp_FgPen        EQU     25
rp_BgPen        EQU     26
rp_DrawMode     EQU     28
rp_Font         EQU     52
JAM1            EQU     0
JAM2            EQU     1
COMPLEMENT      EQU     2
INVERSVID       EQU     4
""")
put("graphics/view.i", """
vp_ColorMap     EQU     4
vp_DWidth       EQU     32
vp_DHeight      EQU     34
""")
put("graphics/copper.i", """
COP_MOVE        EQU     0
COP_WAIT        EQU     1
COP_SKIP        EQU     $0001
COP_END         EQU     $FFFFFFFE
""")
put("graphics/blitter.i", """
BC0F_SRCA       EQU     $0800
BC0F_SRCB       EQU     $0400
BC0F_SRCC       EQU     $0200
BC0F_DEST       EQU     $0100
ABC             EQU     $0080
ABNC            EQU     $0040
ANBC            EQU     $0020
ANBNC           EQU     $0010
NABC            EQU     $0008
NABNC           EQU     $0004
NANBC           EQU     $0002
NANBNC          EQU     $0001
""")
put("graphics/sprite.i", """
ss_posctldata   EQU     0
ss_height       EQU     4
ss_x            EQU     6
ss_y            EQU     8
ss_num          EQU     10
""")
GFX_LIB = """
_LVOTextLength          EQU     -54
_LVOText                EQU     -60
_LVOSetFont             EQU     -66
_LVOOpenFont            EQU     -72
_LVOCloseFont           EQU     -78
_LVOAskSoftStyle        EQU     -84
_LVOSetSoftStyle        EQU     -90
_LVOLoadRGB4            EQU     -192
_LVOInitRastPort        EQU     -198
_LVOOwnBlitter          EQU     -456
_LVODisownBlitter       EQU     -462
_LVOWaitBlit            EQU     -228
_LVOMove                EQU     -240
_LVODraw                EQU     -246
_LVOSetRGB4             EQU     -288
_LVORectFill            EQU     -306
_LVOWritePixel          EQU     -324
_LVOReadPixel           EQU     -318
_LVOSetAPen             EQU     -342
_LVOSetBPen             EQU     -348
_LVOSetDrMd             EQU     -354
_LVOInitBitMap          EQU     -390
_LVOWaitTOF             EQU     -270
_LVOBltBitMap           EQU     -30
_LVOBltBitMapRastPort   EQU     -606
_LVOGetColorMap         EQU     -570
_LVOFreeColorMap        EQU     -576
_LVOGetRGB4             EQU     -582
_LVOSetRGB32            EQU     -852
_LVOAllocBitMap         EQU     -918
_LVOFreeBitMap          EQU     -924
"""
put("graphics/graphics_lib.i", GFX_LIB)
put("lvo/graphics_lib.i", GFX_LIB)

# ==================== LIBRARIES ====================
for lname, body in [
    ("gadtools", """
_LVOCreateGadgetA       EQU     -30
_LVOFreeGadgets         EQU     -36
_LVOGT_SetGadgetAttrsA  EQU     -42
_LVOCreateMenusA        EQU     -48
_LVOFreeMenus           EQU     -54
_LVOLayoutMenuItemsA    EQU     -60
_LVOLayoutMenusA        EQU     -66
_LVOGT_GetIMsg          EQU     -72
_LVOGT_ReplyIMsg        EQU     -78
_LVOGT_RefreshWindow    EQU     -84
_LVOGT_BeginRefresh     EQU     -90
_LVOGT_EndRefresh       EQU     -96
_LVOCreateContext       EQU     -114
_LVODrawBevelBoxA       EQU     -120
_LVOGetVisualInfoA      EQU     -126
_LVOFreeVisualInfo      EQU     -132
"""),
    ("asl", """
_LVOAllocFileRequest    EQU     -30
_LVOFreeFileRequest     EQU     -36
_LVORequestFile         EQU     -42
_LVOAllocAslRequest     EQU     -48
_LVOFreeAslRequest      EQU     -54
_LVOAslRequest          EQU     -60
"""),
    ("commodities", """
_LVOCreateCxObj         EQU     -30
_LVOCxBroker            EQU     -36
_LVOActivateCxObj       EQU     -42
_LVODeleteCxObj         EQU     -48
_LVODeleteCxObjAll      EQU     -54
_LVOAttachCxObj         EQU     -72
_LVOEnqueueCxObj        EQU     -78
"""),
    ("iffparse", """
_LVOAllocIFF            EQU     -30
_LVOOpenIFF             EQU     -36
_LVOParseIFF            EQU     -42
_LVOCloseIFF            EQU     -48
_LVOFreeIFF             EQU     -54
_LVOReadChunkBytes      EQU     -60
_LVOWriteChunkBytes     EQU     -66
_LVOPushChunk           EQU     -78
_LVOPopChunk            EQU     -84
_LVOEntryHandler        EQU     -102
_LVOCurrentChunk        EQU     -174
"""),
    ("diskfont", """
_LVOOpenDiskFont        EQU     -30
_LVOAvailFonts          EQU     -36
_LVONewFontContents     EQU     -42
_LVODisposeFontContents EQU     -48
"""),
    ("datatypes", """
_LVOObtainDataTypeA     EQU     -36
_LVOReleaseDataType     EQU     -42
_LVONewDTObjectA        EQU     -48
_LVODisposeDTObject     EQU     -54
_LVOSetDTAttrsA         EQU     -60
_LVOGetDTAttrsA         EQU     -66
"""),
    ("rexxsyslib", """
_LVOCreateArgstring     EQU     -126
_LVODeleteArgstring     EQU     -132
_LVOLengthArgstring     EQU     -138
_LVOCreateRexxMsg       EQU     -144
_LVODeleteRexxMsg       EQU     -150
_LVOClearRexxMsg        EQU     -156
_LVOFillRexxMsg         EQU     -162
_LVOIsRexxMsg           EQU     -168
_LVOLockRexxBase        EQU     -450
_LVOUnlockRexxBase      EQU     -456
"""),
    ("bsdsocket", """
_LVOsocket              EQU     -30
_LVObind                EQU     -36
_LVOlisten              EQU     -42
_LVOaccept              EQU     -48
_LVOconnect             EQU     -54
_LVOsendto              EQU     -60
_LVOsend                EQU     -66
_LVOrecvfrom            EQU     -72
_LVOrecv                EQU     -78
_LVOshutdown            EQU     -84
_LVOsetsockopt          EQU     -90
_LVOgetsockopt          EQU     -96
_LVOgetsockname         EQU     -102
_LVOgetpeername         EQU     -108
_LVOIoctlSocket         EQU     -114
_LVOCloseSocket         EQU     -120
_LVOWaitSelect          EQU     -126
_LVOErrno               EQU     -162
"""),
    ("toolbar", """
_LVOTB_CreateStripA     EQU     -30
_LVOTB_DisposeStrip     EQU     -36
_LVOTB_AddTileA         EQU     -42
_LVOTB_AttachStrip      EQU     -48
_LVOTB_DetachStrip      EQU     -54
_LVOTB_SetTileAttrsA    EQU     -60
_LVOTB_HandleInput      EQU     -66
"""),
    ("winmenu", """
_LVOWM_AttachMenu       EQU     -30
_LVOWM_DetachMenu       EQU     -36
_LVOWM_SetItemAttrsA    EQU     -42
_LVOWM_HandleInput      EQU     -48
"""),
    ("layers", """
_LVOInitLayers          EQU     -30
_LVOCreateUpfrontLayer  EQU     -36
_LVOCreateBehindLayer   EQU     -42
_LVOMoveLayer           EQU     -60
_LVOSizeLayer           EQU     -66
_LVODeleteLayer         EQU     -90
_LVOLockLayer           EQU     -96
_LVOUnlockLayer         EQU     -102
"""),
    ("mathffp", """
_LVOSPFix               EQU     -30
_LVOSPFlt               EQU     -36
_LVOSPCmp               EQU     -42
_LVOSPTst               EQU     -48
_LVOSPAbs               EQU     -54
_LVOSPNeg               EQU     -60
_LVOSPAdd               EQU     -66
_LVOSPSub               EQU     -72
_LVOSPMul               EQU     -78
_LVOSPDiv               EQU     -84
"""),
    ("mathieeedoubbas", """
_LVOIEEEDPFix           EQU     -30
_LVOIEEEDPFlt           EQU     -36
_LVOIEEEDPCmp           EQU     -42
_LVOIEEEDPTst           EQU     -48
_LVOIEEEDPAbs           EQU     -54
_LVOIEEEDPNeg           EQU     -60
_LVOIEEEDPAdd           EQU     -66
_LVOIEEEDPSub           EQU     -72
_LVOIEEEDPMul           EQU     -78
_LVOIEEEDPDiv           EQU     -84
"""),
]:
    put(f"lvo/{lname}_lib.i", body)
    if lname not in ("layers", "mathffp", "mathieeedoubbas"):
        put(f"libraries/{lname}_lib.i", body)

for mod, txt in [
    ("libraries/gadtools.i", "BUTTON_KIND EQU 1\nCHECKBOX_KIND EQU 2\nINTEGER_KIND EQU 3\nLISTVIEW_KIND EQU 4\nCYCLE_KIND EQU 7\nSLIDER_KIND EQU 11\nSTRING_KIND EQU 12\nTEXT_KIND EQU 13\n"),
    ("libraries/asl.i", "ASL_FileRequest EQU 0\nASL_FontRequest EQU 1\nASL_ScreenModeRequest EQU 2\n"),
    ("libraries/commodities.i", "CX_INVALID EQU 0\nCX_FILTER EQU 1\nCX_TYPEFILTER EQU 2\nCX_SEND EQU 3\nCX_SIGNAL EQU 4\nCX_TRANSLATE EQU 5\nCX_BROKER EQU 7\n"),
    ("libraries/iffparse.i", "IFFF_READ EQU 0\nIFFF_WRITE EQU 1\nIFFSIZE_UNKNOWN EQU -1\nIFFERR_EOF EQU -1\n"),
    ("libraries/diskfont.i", "AFB_MEMORY EQU 0\nAFB_DISK EQU 1\nAFB_SCALED EQU 2\n"),
    ("libraries/datatypes.i", "DTST_RAM EQU 1\nDTST_FILE EQU 2\nGID_SYSTEM EQU $73797374\nGID_TEXT EQU $74657874\nGID_PICTURE EQU $70696374\nGID_SOUND EQU $736F756E\nGID_ANIMATION EQU $616E696D\n"),
    ("libraries/rexxsyslib.i", "RXCOMM EQU $01000000\nRXFUNC EQU $02000000\nRXFF_RESULT EQU $00020000\n"),
    ("libraries/mui.i", "MUIA_Application_Title EQU $804281B8\nMUIA_Window_Title EQU $8042AD3D\nMUIA_Window_Open EQU $80428AA0\n"),
]:
    put(mod, txt)

# ==================== WORKBENCH & UTILITY ====================
for mod, txt in [
    ("workbench/workbench.i", "WBOPENA_ArgLock EQU $80000001\nWBOPENA_ArgName EQU $80000002\n"),
    ("workbench/icon.i", "WBDISK EQU 1\nWBDRAWER EQU 2\nWBTOOL EQU 3\nWBPROJECT EQU 4\nWBGARBAGE EQU 5\n"),
    ("workbench/startup.i", "sm_Message EQU 0\nsm_Process EQU 20\nsm_Segment EQU 24\nsm_NumArgs EQU 28\nsm_ToolWindow EQU 32\nsm_ArgList EQU 36\n"),
    ("workbench/workbench_lib.i", "_LVOAddAppWindowA EQU -48\n_LVORemoveAppWindow EQU -54\n_LVOAddAppIconA EQU -60\n_LVORemoveAppIcon EQU -66\n_LVOAddAppMenuItemA EQU -72\n_LVORemoveAppMenuItem EQU -78\n"),
    ("workbench/icon_lib.i", "_LVOGetDiskObject EQU -78\n_LVOPutDiskObject EQU -84\n_LVOFreeDiskObject EQU -90\n_LVOFindToolType EQU -96\n_LVOMatchToolValue EQU -102\n"),
    ("lvo/workbench_lib.i", "_LVOAddAppWindowA EQU -48\n_LVORemoveAppWindow EQU -54\n_LVOAddAppIconA EQU -60\n_LVORemoveAppIcon EQU -66\n"),
    ("lvo/icon_lib.i", "_LVOGetDiskObject EQU -78\n_LVOPutDiskObject EQU -84\n_LVOFreeDiskObject EQU -90\n_LVOFindToolType EQU -96\n"),
    ("utility/tagitem.i", "TAG_DONE EQU 0\nTAG_END EQU 0\nTAG_IGNORE EQU 1\nTAG_MORE EQU 2\nTAG_SKIP EQU 3\nTAG_USER EQU $80000000\n"),
    ("utility/hooks.i", "h_Entry EQU 8\nh_SubEntry EQU 12\nh_Data EQU 16\nh_SIZEOF EQU 20\n"),
    ("utility/utility_lib.i", "_LVOFindTagItem EQU -30\n_LVOGetTagData EQU -36\n_LVOPackBoolTags EQU -42\n_LVONextTagItem EQU -48\n_LVOCallHookPkt EQU -102\n_LVOAmiga2Date EQU -120\n_LVODate2Amiga EQU -126\n_LVOSMult32 EQU -138\n_LVOUMult32 EQU -144\n"),
    ("lvo/utility_lib.i", "_LVOFindTagItem EQU -30\n_LVOGetTagData EQU -36\n_LVOPackBoolTags EQU -42\n_LVONextTagItem EQU -48\n_LVOCallHookPkt EQU -102\n_LVOSMult32 EQU -138\n_LVOUMult32 EQU -144\n"),
]:
    put(mod, txt)

# ==================== DEVICES ====================
for mod, txt in [
    ("devices/timer.i", "UNIT_MICROHZ EQU 0\nUNIT_VBLANK EQU 1\nTR_ADDREQUEST EQU 9\nTR_GETSYSTIME EQU 10\nTR_SETSYSTIME EQU 11\n"),
    ("devices/audio.i", "ADCMD_FREE EQU 9\nADCMD_SETPREC EQU 10\nADCMD_FINISH EQU 11\nADCMD_PERVOL EQU 12\nADCMD_LOCK EQU 13\nADCMD_WAITCYCLE EQU 14\nADCMD_ALLOCATE EQU 32\nADIOB_PERVOL EQU 4\nADIOF_PERVOL EQU 16\nADIOB_SYNCCYCLE EQU 5\nADIOF_SYNCCYCLE EQU 32\nADIOB_NOWAIT EQU 6\nADIOF_NOWAIT EQU 64\nADIOB_WRITEMESSAGE EQU 7\nADIOF_WRITEMESSAGE EQU 128\nADIOERR_NOALLOCATION EQU -10\nADIOERR_ALLOCFAILED EQU -11\nADIOERR_CHANNELSTOLEN EQU -12\n"),
    ("devices/ahi.i", "AHI_DEFAULT_UNIT EQU 0\nAHI_INVALID_ID EQU $FFFFFFFF\nAHIST_M8S EQU 0\nAHIST_S16S EQU 3\n"),
    ("devices/input.i", "IND_ADDHANDLER EQU 9\nIND_REMHANDLER EQU 10\nIND_WRITEEVENT EQU 11\n"),
    ("devices/inputevent.i", "IECLASS_RAWKEY EQU 1\nIECLASS_RAWMOUSE EQU 2\nIECLASS_TIMER EQU 6\nIECODE_UP_PREFIX EQU $80\n"),
    ("devices/console.i", "CD_ASKKEYMAP EQU 9\nCD_SETKEYMAP EQU 10\n"),
    ("devices/printer.i", "PRD_RAWWRITE EQU 9\nPRD_PRTCOMMAND EQU 10\nPRD_DUMPRPORT EQU 11\n"),
    ("devices/trackdisk.i", "TD_MOTOR EQU 9\nTD_SEEK EQU 10\nTD_FORMAT EQU 11\nTD_REMOVE EQU 12\nTD_CHANGENUM EQU 13\nTD_CHANGESTATE EQU 14\n"),
    ("devices/scsi.i", "HD_SCSICMD EQU 28\nSCSIF_WRITE EQU 0\nSCSIF_READ EQU 1\n"),
    ("devices/sana2.i", "S2_DEVICEQUERY EQU $C000\nS2_GETSTATIONADDRESS EQU $C001\nS2_CONFIGINTERFACE EQU $C002\nS2_ONLINE EQU $C00E\nS2_OFFLINE EQU $C00F\n"),
]:
    put(mod, txt)

# ==================== HARDWARE & MC68060 ====================
put("hardware/custom.i", """
_custom         EQU     $DFF000
dmaconr         EQU     $002
vposr           EQU     $004
vhposr          EQU     $006
joy0dat         EQU     $00A
joy1dat         EQU     $00C
intenar         EQU     $01C
intreqr         EQU     $01E
bltcon0         EQU     $040
bltcon1         EQU     $042
bltafwm         EQU     $044
bltalwm         EQU     $046
bltcpt          EQU     $048
bltbpt          EQU     $04C
bltapt          EQU     $050
bltdpt          EQU     $054
bltsize         EQU     $058
cop1lc          EQU     $080
cop2lc          EQU     $084
copjmp1         EQU     $088
dmacon          EQU     $096
intena          EQU     $09A
intreq          EQU     $09C
adkcon          EQU     $09E
color00         EQU     $180
""")
put("hardware/cia.i", """
_ciaa           EQU     $BFE001
_ciab           EQU     $BFD000
ciapra          EQU     $000
ciaprb          EQU     $100
ciaddra         EQU     $200
ciaddrb         EQU     $300
ciatalo         EQU     $400
ciatahi         EQU     $500
ciaicr          EQU     $D00
ciacra          EQU     $E00
ciacrb          EQU     $F00
""")
put("hardware/dmabits.i", """
DMAF_SETCLR     EQU     $8000
DMAF_MASTER     EQU     $0200
DMAF_RASTER     EQU     $0100
DMAF_COPPER     EQU     $0080
DMAF_BLITTER    EQU     $0040
DMAF_SPRITE     EQU     $0020
DMAF_DISK       EQU     $0010
DMAF_AUDIO      EQU     $000F
""")
put("hardware/intbits.i", """
INTF_SETCLR     EQU     $8000
INTF_INTEN      EQU     $4000
INTF_EXTER      EQU     $2000
INTF_VERTB      EQU     $0020
INTF_COPER      EQU     $0010
INTF_PORTS      EQU     $0008
INTF_SOFTINT    EQU     $0004
INTF_TBE        EQU     $0001
""")
put("hardware/blit.i", """
BLTCON0_COPY    EQU     $09F0
BLTCON0_CLEAR   EQU     $0100
BLTSIZE_HSHIFT  EQU     6
""")
put("hardware/adkbits.i", """
ADKF_SETCLR     EQU     $8000
ADKF_PRECOMP1   EQU     $4000
ADKF_PRECOMP0   EQU     $2000
""")
put("hardware/mc68060.i", """
; MC68060 Control Registers & Bits
PCR_ESS         EQU     $00000001       ; Enable Superscalar Dispatch
PCR_DFP         EQU     $00000002       ; Disable Floating-Point Unit
PCR_DEBUG       EQU     $00000080       ; Debug mode
CACR_EI         EQU     $00008000       ; Enable Instruction Cache
CACR_FI         EQU     $00000008       ; Freeze/Clear I-Cache
CACR_ED         EQU     $80000000       ; Enable Data Cache
CACR_SB         EQU     $20000000       ; Enable Store Buffer
CACR_BC         EQU     $00800000       ; Enable Branch Cache
CACR_ESB        EQU     $20000000
TC_ENABLE       EQU     $8000           ; MMU Enable
TC_PAGE8K       EQU     $4000           ; 8 KiB page size
MC68060_ID      EQU     $0430           ; PCR[31:16] Rev 1 MC68060
""")

# ==================== AI XBENCH 64 EXTENSIONS ====================
put("aix/paravirt.i", """
PV_FB_BASE      EQU     $FF001000
PV_BLK_BASE     EQU     $FF002000
PV_HID_BASE     EQU     $FF003000
PV_AUD_BASE     EQU     $FF004000
PV_NET_BASE     EQU     $FF009000
PV_HMEM_BASE    EQU     $FF00C000
PV_CPUCTL_BASE  EQU     $FF00D000
PV_X64_BASE     EQU     $FF00E000
""")
put("aix/rtg.i", """
RTG_FMT_ARGB32  EQU     10
RTG_FMT_RGB16   EQU     5
RTG_CAP_BLIT    EQU     1
RTG_CAP_FILL    EQU     2
""")
put("aix/toolbar.i", """
TB_DOCK_TOP     EQU     0
TB_DOCK_BOTTOM  EQU     1
TB_DOCK_LEFT    EQU     2
TB_DOCK_RIGHT   EQU     3
TBG_BUILTIN     EQU     3
TBF_TEXT        EQU     $0010
""")
put("aix/winmenu.i", """
WM_ATTACH_WIN   EQU     1
WM_MENU_ENABLED EQU     1
""")
put("aix/x64bridge.i", """
PV_X64_CMD_INFO  EQU    1
PV_X64_CMD_AUTH  EQU    2
PV_X64_CMD_CAPS  EQU    3
PV_X64_CMD_MSG   EQU    5
PV_X64_CMD_AREXX EQU    6
""")
put("aix/macros60.i", """
CALLSYS MACRO
        jsr     _LVO\1(a6)
        ENDM

PUSHM   MACRO
        movem.l \1,-(sp)
        ENDM

POPM    MACRO
        movem.l (sp)+,\1
        ENDM

PROLOGUE MACRO
        movem.l d2-d7/a2-a6,-(sp)
        ENDM

EPILOGUE MACRO
        movem.l (sp)+,d2-d7/a2-a6
        rts
        ENDM
""")
put("aix/aix_all.i", """
        INCLUDE "exec/exec.i"
        INCLUDE "dos/dos.i"
        INCLUDE "dos/dos_lib.i"
        INCLUDE "intuition/intuition.i"
        INCLUDE "intuition/intuition_lib.i"
        INCLUDE "graphics/gfx.i"
        INCLUDE "graphics/graphics_lib.i"
        INCLUDE "hardware/mc68060.i"
        INCLUDE "aix/paravirt.i"
        INCLUDE "aix/macros60.i"
""")

count = 0
for rel, content in sorted(FILES.items()):
    dst = os.path.join(ROOT, rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write(content)
    count += 1

print(f"Generated {count} assembly include files in {ROOT}")
