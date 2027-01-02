/* Clean-room AmigaOS 3.1/3.2 m68k Negative-Offset LVO Trampolines (.extrom)
 * All trampolines preserve D2-D7/A2-A6 per Amiga Exec ROM calling convention
 * and adapt register arguments to m68k-linux-gnu-gcc C ABI (return in D0/D1 or D0+A0).
 */
.section .text

.macro LVO0 name, cfunc
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     \cfunc
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO1 name, cfunc, r0
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO2 name, cfunc, r0, r1
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO3 name, cfunc, r0, r1, r2
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO4 name, cfunc, r0, r1, r2, r3
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r3, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     16(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO5 name, cfunc, r0, r1, r2, r3, r4
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r4, -(%sp)
    move.l  \r3, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     20(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO6 name, cfunc, r0, r1, r2, r3, r4, r5
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r5, -(%sp)
    move.l  \r4, -(%sp)
    move.l  \r3, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     24(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO7 name, cfunc, r0, r1, r2, r3, r4, r5, r6
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r6, -(%sp)
    move.l  \r5, -(%sp)
    move.l  \r4, -(%sp)
    move.l  \r3, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     28(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO8 name, cfunc, r0, r1, r2, r3, r4, r5, r6, r7
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r7, -(%sp)
    move.l  \r6, -(%sp)
    move.l  \r5, -(%sp)
    move.l  \r4, -(%sp)
    move.l  \r3, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     32(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO10 name, cfunc, r0, r1, r2, r3, r4, r5, r6, r7, r8, r9
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r9, -(%sp)
    move.l  \r8, -(%sp)
    move.l  \r7, -(%sp)
    move.l  \r6, -(%sp)
    move.l  \r5, -(%sp)
    move.l  \r4, -(%sp)
    move.l  \r3, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     40(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

.macro LVO11 name, cfunc, r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r10, -(%sp)
    move.l  \r9, -(%sp)
    move.l  \r8, -(%sp)
    move.l  \r7, -(%sp)
    move.l  \r6, -(%sp)
    move.l  \r5, -(%sp)
    move.l  \r4, -(%sp)
    move.l  \r3, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     44(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

/* ==================== Exec v47 LVOs ==================== */
LVO1 lvo2_exec_findres,    exec_find_resident,     %a1
LVO2 lvo2_exec_initres,    exec_init_resident,     %a1, %d1
LVO0 lvo2_exec_disable,    exec_disable
LVO0 lvo2_exec_enable,     exec_enable
LVO3 lvo2_exec_insert,     exec_insert_node,       %a0, %a1, %a2
LVO2 lvo2_exec_addhead,    exec_add_head,          %a0, %a1
LVO2 lvo2_exec_addtail,    exec_add_tail,          %a0, %a1
LVO1 lvo2_exec_remove,     exec_remove,            %a1
LVO1 lvo2_exec_remhead,    exec_rem_head,          %a0
LVO1 lvo2_exec_remtail,    exec_rem_tail,          %a0
LVO2 lvo2_exec_enqueue,    exec_enqueue_node,      %a0, %a1
LVO2 lvo2_exec_findname,   exec_find_name,         %a0, %a1
LVO1 lvo2_exec_findtask,   exec_find_task,         %a1
LVO2 lvo2_exec_settaskpri, exec_set_task_pri,      %a1, %d0
LVO2 lvo2_exec_setsig,     exec_set_signal,        %d0, %d1
LVO1 lvo2_exec_wait,       exec_wait_sig,          %d0
LVO2 lvo2_exec_signal,     exec_signal_task,       %a1, %d0
LVO1 lvo2_exec_allocsig,   exec_alloc_signal,      %d0
LVO1 lvo2_exec_freesig,    exec_free_signal,       %d0
LVO1 lvo2_exec_addport,    exec_add_port,          %a1
LVO1 lvo2_exec_remport,    exec_rem_port,          %a1
LVO2 lvo2_exec_putmsg,     exec_put_msg,           %a0, %a1
LVO1 lvo2_exec_getmsg,     exec_get_msg,           %a0
LVO1 lvo2_exec_replymsg,   exec_reply_msg,         %a1
LVO1 lvo2_exec_waitport,   exec_wait_port,         %a0
LVO1 lvo2_exec_findport,   exec_find_port,         %a1
LVO1 lvo2_exec_addlib,     exec_add_library,       %a1
LVO1 lvo2_exec_remlib,     exec_rem_library,       %a1
LVO1 lvo2_exec_oldopenlib, exec_old_open_library,  %a1
LVO3 lvo2_exec_setfunc,    exec_set_function,      %a1, %a0, %d0
LVO1 lvo2_exec_sumlib,     exec_sum_library,       %a1
LVO1 lvo2_exec_adddev,     exec_add_device,        %a1
LVO1 lvo2_exec_remdev,     exec_rem_device,        %a1
LVO4 lvo2_exec_opendev,    exec_open_device,       %a0, %d0, %a1, %d1
LVO1 lvo2_exec_closedev,   exec_close_device,      %a1
LVO1 lvo2_exec_doio,       exec_do_io,             %a1
LVO1 lvo2_exec_beginio,    exec_begin_io,          %a1
LVO1 lvo2_exec_sendio,     exec_send_io,           %a1
LVO1 lvo2_exec_checkio,    exec_check_io,          %a1
LVO1 lvo2_exec_waitio,     exec_wait_io,           %a1
LVO1 lvo2_exec_abortio,    exec_abort_io,          %a1
LVO1 lvo2_exec_addres,     exec_add_resource,      %a1
LVO1 lvo2_exec_remres,     exec_rem_resource,      %a1
LVO1 lvo2_exec_openres,    exec_open_resource,     %a1
LVO4 lvo2_exec_rawdofmt,   exec_raw_do_fmt,        %a0, %a1, %a2, %a3
LVO1 lvo2_exec_typeofmem,  exec_type_of_mem,       %a1
LVO1 lvo2_exec_initsem,    exec_init_semaphore,    %a0
LVO1 lvo2_exec_obtsem,     exec_obtain_semaphore,  %a0
LVO1 lvo2_exec_relsem,     exec_release_semaphore, %a0
LVO1 lvo2_exec_attsem,     exec_attempt_semaphore, %a0
LVO1 lvo2_exec_findsem,    exec_find_semaphore,    %a1
LVO1 lvo2_exec_addsem,     exec_add_semaphore,     %a1
LVO1 lvo2_exec_remsem,     exec_rem_semaphore,     %a1
LVO3 lvo2_exec_copymem,    exec_copy_mem,          %a0, %a1, %d0
LVO0 lvo2_exec_cacheclru,  exec_cache_clear_u
LVO2 lvo2_exec_cachectrl,  exec_cache_control,     %d0, %d1
LVO2 lvo2_exec_createio,   exec_create_ioreq,      %a0, %d0
LVO1 lvo2_exec_deleteio,   exec_delete_ioreq,      %a0
LVO0 lvo2_exec_createport, exec_create_msgport
LVO1 lvo2_exec_deleteport, exec_delete_msgport,    %a0
LVO2 lvo2_exec_allocvec,   exec_alloc_vec,         %d0, %d1
LVO1 lvo2_exec_freevec,    exec_free_vec,          %a1
LVO3 lvo2_exec_createpool, exec_create_pool,       %d0, %d1, %d2
LVO1 lvo2_exec_deletepool, exec_delete_pool,       %a0
LVO2 lvo2_exec_allocpool,  exec_alloc_pooled,      %a0, %d0
LVO3 lvo2_exec_freepool,   exec_free_pooled,       %a0, %a1, %d0
LVO1 lvo2_exec_taggedopen, exec_tagged_open_lib,   %d0
LVO1 lvo2_exec_newminlist, exec_new_minlist,       %a0

/* ==================== dos.library v47.3 LVOs ==================== */
LVO2 lvo2_dos_open,        dos_Open,               %d1, %d2
LVO1 lvo2_dos_close,       dos_Close,              %d1
LVO3 lvo2_dos_read,        dos_Read,               %d1, %d2, %d3
LVO3 lvo2_dos_write,       dos_Write,              %d1, %d2, %d3
LVO0 lvo2_dos_input,       dos_Input
LVO0 lvo2_dos_output,      dos_Output
LVO3 lvo2_dos_seek,        dos_Seek,               %d1, %d2, %d3
LVO1 lvo2_dos_delete,      dos_DeleteFile,         %d1
LVO2 lvo2_dos_rename,      dos_Rename,             %d1, %d2
LVO2 lvo2_dos_lock,        dos_Lock,               %d1, %d2
LVO1 lvo2_dos_unlock,      dos_UnLock,             %d1
LVO1 lvo2_dos_duplock,     dos_DupLock,            %d1
LVO2 lvo2_dos_examine,     dos_Examine,            %d1, %d2
LVO2 lvo2_dos_exnext,      dos_ExNext,             %d1, %d2
LVO2 lvo2_dos_info,        dos_Info,               %d1, %d2
LVO1 lvo2_dos_createdir,   dos_CreateDir,          %d1
LVO1 lvo2_dos_currentdir,  dos_CurrentDir,         %d1
LVO0 lvo2_dos_ioerr,       dos_ioerr
LVO1 lvo2_dos_loadseg,     dos_LoadSeg,            %d1
LVO1 lvo2_dos_unloadseg,   dos_UnLoadSeg,          %d1
LVO2 lvo2_dos_setprot,     dos_SetProtection,      %d1, %d2
LVO2 lvo2_dos_setcomment,  dos_SetComment,         %d1, %d2
LVO1 lvo2_dos_datestamp,   dos_DateStamp,          %d1
LVO1 lvo2_dos_delay,       dos_Delay,              %d1
LVO1 lvo2_dos_isinter,     dos_IsInteractive,      %d1
LVO1 lvo2_dos_parentdir,   dos_ParentDir,          %d1
LVO3 lvo2_dos_execute,     dos_Execute,            %d1, %d2, %d3
LVO1 lvo2_dos_selin,       dos_SelectInput,        %d1
LVO1 lvo2_dos_selout,      dos_SelectOutput,       %d1
LVO1 lvo2_dos_fgetc,       dos_FGetC,              %d1
LVO2 lvo2_dos_fputc,       dos_FPutC,              %d1, %d2
LVO2 lvo2_dos_ungetc,      dos_UnGetC,             %d1, %d2
LVO4 lvo2_dos_fread,       dos_FRead,              %d1, %d2, %d3, %d4
LVO4 lvo2_dos_fwrite,      dos_FWrite,             %d1, %d2, %d3, %d4
LVO3 lvo2_dos_fgets,       dos_FGets,              %d1, %d2, %d3
LVO2 lvo2_dos_fputs,       dos_FPuts,              %d1, %d2
LVO3 lvo2_dos_vfprintf,    dos_VFPrintf,           %d1, %d2, %d3
LVO1 lvo2_dos_flush,       dos_Flush,              %d1
LVO2 lvo2_dos_setfiledate, dos_SetFileDate,        %d1, %d2
LVO2 lvo2_dos_examinefh,   dos_ExamineFH,          %d1, %d2
LVO3 lvo2_dos_namefromlk,  dos_NameFromLock,       %d1, %d2, %d3
LVO1 lvo2_dos_setioerr,    dos_set_ioerr,          %d1
LVO4 lvo2_dos_fault,       dos_Fault,              %d1, %d2, %d3, %d4
LVO2 lvo2_dos_printfault,  dos_PrintFault,         %d1, %d2
LVO2 lvo2_dos_samelock,    dos_SameLock,           %d1, %d2
LVO2 lvo2_dos_systags,     dos_SystemTagList,      %d1, %d2
LVO2 lvo2_dos_assignlock,  dos_AssignLock,         %d1, %d2
LVO2 lvo2_dos_assignpath,  dos_AssignPath,         %d1, %d2
LVO2 lvo2_dos_assignadd,   dos_AssignAdd,          %d1, %d2
LVO2 lvo2_dos_remassign,   dos_RemAssignList,      %d1, %d2
LVO1 lvo2_dos_datetostr,   dos_DateToStr,          %d1
LVO1 lvo2_dos_strtodate,   dos_StrToDate,          %d1
LVO2 lvo2_dos_cmpdates,    dos_CompareDates,       %d1, %d2
LVO3 lvo2_dos_readargs,    dos_ReadArgs_lvo,       %d1, %d2, %d3
LVO2 lvo2_dos_findarg,     dos_FindArg,            %d1, %d2
LVO1 lvo2_dos_freeargs,    dos_free_args,          %d1
LVO2 lvo2_dos_matchfirst,  dos_MatchFirst,         %d1, %d2
LVO1 lvo2_dos_matchnext,   dos_MatchNext,          %d1
LVO1 lvo2_dos_matchend,    dos_MatchEnd,           %d1
LVO3 lvo2_dos_parsepat,    dos_ParsePattern,       %d1, %d2, %d3
LVO2 lvo2_dos_matchpat,    dos_MatchPattern,       %d1, %d2
LVO1 lvo2_dos_filepart,    dos_FilePart,           %d1
LVO1 lvo2_dos_pathpart,    dos_PathPart,           %d1
LVO3 lvo2_dos_addpart,     dos_AddPart,            %d1, %d2, %d3
LVO4 lvo2_dos_setvar,      dos_SetVar,             %d1, %d2, %d3, %d4
LVO4 lvo2_dos_getvar,      dos_GetVar,             %d1, %d2, %d3, %d4
LVO2 lvo2_dos_delvar,      dos_DeleteVar,          %d1, %d2
LVO2 lvo2_dos_findvar,     dos_FindVar,            %d1, %d2
LVO2 lvo2_dos_writechars,  dos_WriteChars,         %d1, %d2
LVO2 lvo2_dos_vprintf,     dos_VPrintf,            %d1, %d2
LVO3 lvo2_dos_parsepatnc,  dos_ParsePatternNoCase, %d1, %d2, %d3
LVO2 lvo2_dos_matchpatnc,  dos_MatchPatternNoCase, %d1, %d2
LVO2 lvo2_dos_strtolong,   dos_StrToLong,          %d1, %d2
LVO1 lvo2_dos_getfilesize, dos_GetFileSize,        %d1
LVO3 lvo2_dos_chpos,       dos_ChangeFilePosition, %d1, %d2, %d3

/* ==================== utility.library v40.1 LVOs ==================== */
LVO2 lvo2_util_findtag,    FindTagItem,            %d0, %a0
LVO3 lvo2_util_gettag,     GetTagData,             %d0, %d1, %a0
LVO3 lvo2_util_packbool,   PackBoolTags,           %d0, %a0, %a1
LVO1 lvo2_util_nexttag,    NextTagItem,            %a0
LVO3 lvo2_util_filterchg,  FilterTagChanges,       %a0, %a1, %d0
LVO3 lvo2_util_maptags,    MapTags,                %a0, %a1, %d0
LVO2 lvo2_util_refclone,   RefreshTagItemClones,   %a0, %a1
LVO2 lvo2_util_taginarr,   TagInArray,             %d0, %a0
LVO3 lvo2_util_filtertag,  FilterTagItems,         %a0, %a1, %d0
LVO3 lvo2_util_callhook,   CallHookPkt,            %a0, %a2, %a1
LVO2 lvo2_util_amiga2date, Amiga2Date,             %d0, %a0
LVO1 lvo2_util_date2amiga, Date2Amiga,             %a0
LVO1 lvo2_util_checkdate,  CheckDate,              %a0
.global lvo2_util_smult32
lvo2_util_smult32:
    movem.l %d1-%d7/%a0-%a6, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     Util_SMult32
    addq.l  #8, %sp
    movem.l (%sp)+, %d1-%d7/%a0-%a6
    rts

.global lvo2_util_umult32
lvo2_util_umult32:
    movem.l %d1-%d7/%a0-%a6, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     Util_UMult32
    addq.l  #8, %sp
    movem.l (%sp)+, %d1-%d7/%a0-%a6
    rts

LVO3 lvo2_util_strnicmp,   Util_Strnicmp,          %a0, %a1, %d0
LVO1 lvo2_util_toupper,    Util_ToUpper,           %d0
LVO1 lvo2_util_tolower,    Util_ToLower,           %d0
LVO2 lvo2_util_applytag,   ApplyTagChanges,        %a0, %a1

.global lvo2_util_smult64
lvo2_util_smult64:
    movem.l %d2-%d7/%a0-%a6, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     Util_SMult64
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a0-%a6
    rts

.global lvo2_util_umult64
lvo2_util_umult64:
    movem.l %d2-%d7/%a0-%a6, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     Util_UMult64
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a0-%a6
    rts

LVO0 lvo2_util_uniqueid,   Util_GetUniqueID
LVO2 lvo2_util_allocno,    AllocNamedObjectA,      %a0, %a1
LVO2 lvo2_util_addno,      AddNamedObject,         %a0, %a1
LVO3 lvo2_util_findno,     FindNamedObject,        %a0, %a1, %a2
LVO1 lvo2_util_freeno,     FreeNamedObject,        %a0
LVO1 lvo2_util_noname,     NamedObjectName,        %a0
LVO1 lvo2_util_relno,      ReleaseNamedObject,     %a0
LVO2 lvo2_util_remno,      RemNamedObject,         %a0, %a1

/* SDivMod32 / UDivMod32 return quotient in D0 and remainder in D1, preserving A0/A1 */
.global lvo2_util_sdivmod32
lvo2_util_sdivmod32:
    movem.l %d2-%d7/%a0-%a6, -(%sp)
    subq.l  #4, %sp
    move.l  %sp, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     Util_SDivMod32
    lea     12(%sp), %sp
    move.l  (%sp)+, %d1
    movem.l (%sp)+, %d2-%d7/%a0-%a6
    rts

.global lvo2_util_udivmod32
lvo2_util_udivmod32:
    movem.l %d2-%d7/%a0-%a6, -(%sp)
    subq.l  #4, %sp
    move.l  %sp, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     Util_UDivMod32
    lea     12(%sp), %sp
    move.l  (%sp)+, %d1
    movem.l (%sp)+, %d2-%d7/%a0-%a6
    rts

/* ==================== ALL 6 Math Libraries ==================== */
/* 1. mathffp.library */
LVO1 lvo2_ffp_fix,    ffp_SPFix,   %d0
LVO1 lvo2_ffp_flt,    ffp_SPFlt,   %d0
LVO2 lvo2_ffp_cmp,    ffp_SPCmp,   %d1, %d0
LVO1 lvo2_ffp_tst,    ffp_SPTst,   %d1
LVO1 lvo2_ffp_abs,    ffp_SPAbs,   %d0
LVO1 lvo2_ffp_neg,    ffp_SPNeg,   %d0
LVO2 lvo2_ffp_add,    ffp_SPAdd,   %d1, %d0
LVO2 lvo2_ffp_sub,    ffp_SPSub,   %d1, %d0
LVO2 lvo2_ffp_mul,    ffp_SPMul,   %d1, %d0
LVO2 lvo2_ffp_div,    ffp_SPDiv,   %d1, %d0
LVO1 lvo2_ffp_floor,  ffp_SPFloor, %d0
LVO1 lvo2_ffp_ceil,   ffp_SPCeil,  %d0

/* 2. mathtrans.library (NDK SPPow(power=D1, arg=D0)) */
LVO1 lvo2_mt_atan,    mt_SPAtan,   %d0
LVO1 lvo2_mt_sin,     mt_SPSin,    %d0
LVO1 lvo2_mt_cos,     mt_SPCos,    %d0
LVO1 lvo2_mt_tan,     mt_SPTan,    %d0
LVO2 lvo2_mt_sincos,  mt_SPSincos, %d1, %d0
LVO1 lvo2_mt_sinh,    mt_SPSinh,   %d0
LVO1 lvo2_mt_cosh,    mt_SPCosh,   %d0
LVO1 lvo2_mt_tanh,    mt_SPTanh,   %d0
LVO1 lvo2_mt_exp,     mt_SPExp,    %d0
LVO1 lvo2_mt_log,     mt_SPLog,    %d0
LVO2 lvo2_mt_pow,     mt_SPPow,    %d1, %d0
LVO1 lvo2_mt_sqrt,    mt_SPSqrt,   %d0
LVO1 lvo2_mt_tieee,   mt_SPTieee,  %d0
LVO1 lvo2_mt_fieee,   mt_SPFieee,  %d0
LVO1 lvo2_mt_asin,    mt_SPAsin,   %d0
LVO1 lvo2_mt_acos,    mt_SPAcos,   %d0
LVO1 lvo2_mt_log10,   mt_SPLog10,  %d0

/* 3. mathieeesingbas.library */
LVO1 lvo2_isb_fix,    isb_IEEESPFix,   %d0
LVO1 lvo2_isb_flt,    isb_IEEESPFlt,   %d0
LVO2 lvo2_isb_cmp,    isb_IEEESPCmp,   %d0, %d1
LVO1 lvo2_isb_tst,    isb_IEEESPTst,   %d0
LVO1 lvo2_isb_abs,    isb_IEEESPAbs,   %d0
LVO1 lvo2_isb_neg,    isb_IEEESPNeg,   %d0
LVO2 lvo2_isb_add,    isb_IEEESPAdd,   %d0, %d1
LVO2 lvo2_isb_sub,    isb_IEEESPSub,   %d0, %d1
LVO2 lvo2_isb_mul,    isb_IEEESPMul,   %d0, %d1
LVO2 lvo2_isb_div,    isb_IEEESPDiv,   %d0, %d1
LVO1 lvo2_isb_floor,  isb_IEEESPFloor, %d0
LVO1 lvo2_isb_ceil,   isb_IEEESPCeil,  %d0

/* 4. mathieeesingtrans.library (NDK IEEESPPow(power=D1, arg=D0)) */
LVO1 lvo2_ist_atan,   ist_IEEESPAtan,   %d0
LVO1 lvo2_ist_sin,    ist_IEEESPSin,    %d0
LVO1 lvo2_ist_cos,    ist_IEEESPCos,    %d0
LVO1 lvo2_ist_tan,    ist_IEEESPTan,    %d0
LVO2 lvo2_ist_sincos, ist_IEEESPSincos, %a0, %d0
LVO1 lvo2_ist_sinh,   ist_IEEESPSinh,   %d0
LVO1 lvo2_ist_cosh,   ist_IEEESPCosh,   %d0
LVO1 lvo2_ist_tanh,   ist_IEEESPTanh,   %d0
LVO1 lvo2_ist_exp,    ist_IEEESPExp,    %d0
LVO1 lvo2_ist_log,    ist_IEEESPLog,    %d0
LVO2 lvo2_ist_pow,    ist_IEEESPPow,    %d1, %d0
LVO1 lvo2_ist_sqrt,   ist_IEEESPSqrt,   %d0
LVO1 lvo2_ist_tieee,  ist_IEEESPTieee,  %d0
LVO1 lvo2_ist_fieee,  ist_IEEESPFieee,  %d0
LVO1 lvo2_ist_asin,   ist_IEEESPAsin,   %d0
LVO1 lvo2_ist_acos,   ist_IEEESPAcos,   %d0
LVO1 lvo2_ist_log10,  ist_IEEESPLog10,  %d0

/* 5. mathieeedoubbas.library (D0:D1 and D2:D3 -> uint64_t returned in D0:D1) */
LVO2 lvo2_idb_fix,    idb_IEEEDPFix,   %d0, %d1
LVO1 lvo2_idb_flt,    idb_IEEEDPFlt,   %d0
LVO4 lvo2_idb_cmp,    idb_IEEEDPCmp,   %d0, %d1, %d2, %d3
LVO2 lvo2_idb_tst,    idb_IEEEDPTst,   %d0, %d1
LVO2 lvo2_idb_abs,    idb_IEEEDPAbs,   %d0, %d1
LVO2 lvo2_idb_neg,    idb_IEEEDPNeg,   %d0, %d1
LVO4 lvo2_idb_add,    idb_IEEEDPAdd,   %d0, %d1, %d2, %d3
LVO4 lvo2_idb_sub,    idb_IEEEDPSub,   %d0, %d1, %d2, %d3
LVO4 lvo2_idb_mul,    idb_IEEEDPMul,   %d0, %d1, %d2, %d3
LVO4 lvo2_idb_div,    idb_IEEEDPDiv,   %d0, %d1, %d2, %d3
LVO2 lvo2_idb_floor,  idb_IEEEDPFloor, %d0, %d1
LVO2 lvo2_idb_ceil,   idb_IEEEDPCeil,  %d0, %d1

/* 6. mathieeedoubtrans.library (NDK IEEEDPPow(exp=D2:D3, arg=D0:D1)) */
LVO2 lvo2_idt_atan,   idt_IEEEDPAtan,   %d0, %d1
LVO2 lvo2_idt_sin,    idt_IEEEDPSin,    %d0, %d1
LVO2 lvo2_idt_cos,    idt_IEEEDPCos,    %d0, %d1
LVO2 lvo2_idt_tan,    idt_IEEEDPTan,    %d0, %d1
LVO3 lvo2_idt_sincos, idt_IEEEDPSincos, %a0, %d0, %d1
LVO2 lvo2_idt_sinh,   idt_IEEEDPSinh,   %d0, %d1
LVO2 lvo2_idt_cosh,   idt_IEEEDPCosh,   %d0, %d1
LVO2 lvo2_idt_tanh,   idt_IEEEDPTanh,   %d0, %d1
LVO2 lvo2_idt_exp,    idt_IEEEDPExp,    %d0, %d1
LVO2 lvo2_idt_log,    idt_IEEEDPLog,    %d0, %d1
LVO4 lvo2_idt_pow,    idt_IEEEDPPow,    %d2, %d3, %d0, %d1
LVO2 lvo2_idt_sqrt,   idt_IEEEDPSqrt,   %d0, %d1
LVO2 lvo2_idt_tieee,  idt_IEEEDPTieee,  %d0, %d1
LVO1 lvo2_idt_fieee,  idt_IEEEDPFieee,  %d0
LVO2 lvo2_idt_asin,   idt_IEEEDPAsin,   %d0, %d1
LVO2 lvo2_idt_acos,   idt_IEEEDPAcos,   %d0, %d1
LVO2 lvo2_idt_log10,  idt_IEEEDPLog10,  %d0, %d1

/* ==================== graphics / layers / intuition / gadtools / asl ==================== */
LVO5 lvo2_gfx_allocbm,   AllocBitMap,       %d0, %d1, %d2, %d3, %a0
LVO1 lvo2_gfx_freebm,    FreeBitMap,        %a0
LVO2 lvo2_gfx_getbmattr, GetBitMapAttr,     %a0, %d1
LVO4 lvo2_gfx_initbm,    InitBitMap,        %a0, %d0, %d1, %d2
LVO1 lvo2_gfx_getcm,     GetColorMap,       %d0
LVO1 lvo2_gfx_freecm,    FreeColorMap,      %a0
LVO5 lvo2_gfx_setrgb32,  SetRGB32,          %a0, %d0, %d1, %d2, %d3
LVO5 lvo2_gfx_setrgb4,   SetRGB4,           %a0, %d0, %d1, %d2, %d3
LVO2 lvo2_gfx_getrgb4,   GetRGB4,           %a0, %d0
LVO3 lvo2_gfx_loadrgb4,  LoadRGB4,          %a0, %a1, %d0
LVO5 lvo2_gfx_obtbest,   ObtainBestPenA,    %a0, %d1, %d2, %d3, %a1
LVO2 lvo2_gfx_relpen,    ReleasePen,        %a0, %d0
LVO1 lvo2_gfx_initrp,    InitRastPort_NDK,  %a1
LVO2 lvo2_gfx_setbpen,   SetBPen,           %a1, %d0
LVO2 lvo2_gfx_setdrmd,   SetDrMd,           %a1, %d0
LVO2 lvo2_gfx_setfont,   SetFont,           %a1, %a0
LVO3 lvo2_gfx_move,      Move,              %a1, %d0, %d1
LVO3 lvo2_gfx_draw,      Draw,              %a1, %d0, %d1
LVO3 lvo2_gfx_text,      GfxText,           %a1, %a0, %d0
LVO3 lvo2_gfx_textlen,   TextLength,        %a1, %a0, %d0
LVO1 lvo2_gfx_bestmode,  BestModeIDA,       %a0
LVO2 lvo2_gfx_openmon,   OpenMonitor,       %a1, %d0
LVO1 lvo2_gfx_closemon,  CloseMonitor,      %a0
LVO1 lvo2_gfx_finddi,    FindDisplayInfo,   %d0
LVO1 lvo2_gfx_nextdi,    NextDisplayInfo,   %d0
LVO5 lvo2_gfx_getdid,    GetDisplayInfoData,%a0, %a1, %d0, %d1, %d2
LVO1 lvo2_gfx_getvpmid,  GetVPModeID,       %a0
LVO1 lvo2_gfx_modena,    ModeNotAvailable,  %d0
LVO1 lvo2_gfx_asksoft,   AskSoftStyle,      %a1
LVO3 lvo2_gfx_setsoft,   SetSoftStyle,      %a1, %d0, %d1
LVO1 lvo2_gfx_addfont,   AddFont,           %a1
LVO1 lvo2_gfx_remfont,   RemFont,           %a1
LVO4 lvo2_gfx_textext,   TextExtent,        %a1, %a0, %d0, %a2
LVO8 lvo2_gfx_textfit,   TextFit,           %a1, %a0, %d0, %a2, %a3, %d1, %d2, %d3
LVO2 lvo2_gfx_fontext,   FontExtent,        %a0, %a1
LVO2 lvo2_gfx_extfont,   ExtendFont,        %a0, %a1
LVO1 lvo2_gfx_stripfnt,  StripFont,         %a0
LVO2 lvo2_df_newfc,      NewFontContents,   %a0, %a1
LVO1 lvo2_df_dispfc,     DisposeFontContents, %a1
LVO2 lvo2_df_scaled,     NewScaledDiskFont, %a0, %a1
LVO1 lvo2_df_getctrl,    GetDiskFontCtrl,   %d0
LVO1 lvo2_df_setctrl,    SetDiskFontCtrlA,  %a0
LVO1 lvo2_df_eopen,      EOpenEngine,       %a0
LVO1 lvo2_df_eclose,     ECloseEngine,      %a0
LVO2 lvo2_df_eset,       ESetInfoA,         %a0, %a1
LVO2 lvo2_df_eobtain,    EObtainInfoA,      %a0, %a1
LVO2 lvo2_df_erelease,   EReleaseInfoA,     %a0, %a1
LVO3 lvo2_df_openout,    OpenOutlineFont,   %a0, %a1, %d0
LVO2 lvo2_df_closeout,   CloseOutlineFont,  %a0, %a1
LVO3 lvo2_df_writefc,    WriteFontContents, %a0, %a1, %a2
LVO3 lvo2_df_charset,    ObtainCharsetInfo, %d0, %d1, %d2
LVO2 lvo2_bul_setinfo,   SetInfoA,          %a0, %a1
LVO2 lvo2_bul_obtain,    ObtainInfoA,       %a0, %a1
LVO2 lvo2_bul_release,   ReleaseInfoA,      %a0, %a1
LVO1 lvo2_lay_dispose,   DisposeLayerInfo,  %a0
LVO2 lvo2_lay_del,       DeleteLayer,       %a0, %a1
LVO2 lvo2_lay_upfront,   UpfrontLayer,      %a0, %a1
LVO2 lvo2_lay_behind,    BehindLayer,       %a0, %a1
LVO3 lvo2_lay_which,     WhichLayer,        %a0, %d0, %d1
LVO1 lvo2_lay_lockinfo,  LockLayerInfo,     %a0
LVO1 lvo2_lay_unlockinf, UnlockLayerInfo,   %a0
LVO1 lvo2_int_lockpub,   LockPubScreen,     %a0
LVO2 lvo2_int_unlockpub, UnlockPubScreen,   %a0, %a1
LVO1 lvo2_int_getdri,    GetScreenDrawInfo, %a0
LVO2 lvo2_int_freedri,   FreeScreenDrawInfo,%a0, %a1
LVO1 lvo2_int_openscr_o, OpenScreen,        %a0
LVO1 lvo2_int_openwin_o, OpenWindow,        %a0
LVO5 lvo2_int_makeclass, MakeClass,         %a0, %a1, %a2, %d0, %d1
LVO1 lvo2_int_freeclass, FreeClass,         %a0
LVO3 lvo2_int_newobj,    NewObjectA,        %a0, %a1, %a2
LVO1 lvo2_int_dispobj,   DisposeObject,     %a0
LVO2 lvo2_int_setattrs,  SetAttrsA,         %a0, %a1
LVO3 lvo2_int_getattr,   GetAttr,           %d0, %a0, %a1
LVO2 lvo2_int_modidcmp,  ModifyIDCMP,       %a0, %d0
LVO3 lvo2_int_setwt,     SetWindowTitles,   %a0, %a1, %a2
LVO1 lvo2_int_winfront,  WindowToFront,     %a0
LVO1 lvo2_int_winback,   WindowToBack,      %a0
LVO1 lvo2_int_actwin,    ActivateWindow,    %a0
LVO4 lvo2_int_easyreq,   EasyRequestArgs,   %a0, %a1, %a2, %a3
LVO4 lvo2_gt_creategad,  CreateGadgetA,     %d0, %a0, %a1, %a2
LVO1 lvo2_gt_freegads,   FreeGadgets,       %a0
LVO4 lvo2_gt_setattrs,   GT_SetGadgetAttrsA,%a0, %a1, %a2, %a3
LVO2 lvo2_gt_createmen,  CreateMenusA,      %a0, %a1
LVO1 lvo2_gt_freemen,    FreeMenus,         %a0
LVO3 lvo2_gt_laymenus,   LayoutMenusA,      %a0, %a1, %a2
LVO6 lvo2_gt_bevel,      DrawBevelBoxA,     %a0, %d0, %d1, %d2, %d3, %a1
LVO1 lvo2_gt_freevi,     FreeVisualInfo,    %a0
LVO2 lvo2_asl_req,       AslRequest,        %a0, %a1

/* ==================== icon / iffparse / datatypes / cx / guide / km / loc / wb / cw ==================== */
LVO1 lvo2_icon_getdo,    GetDiskObject,     %a0
LVO1 lvo2_icon_getdonew, GetDiskObjectNew,  %a0
LVO2 lvo2_icon_putdo,    PutDiskObject,     %a0, %a1
LVO1 lvo2_icon_deldo,    DeleteDiskObject,  %a0
LVO1 lvo2_icon_newdo,    NewDiskObject,     %d0
LVO2 lvo2_icon_dupdo,    DupDiskObjectA,    %a0, %a1
LVO2 lvo2_icon_findtt,   FindToolType,      %a0, %a1
LVO2 lvo2_icon_matchtv,  MatchToolValue,    %a0, %a1
LVO2 lvo2_iff_open,      OpenIFF,           %a0, %d0
LVO1 lvo2_iff_close,     CloseIFF,          %a0
LVO2 lvo2_iff_parse,     ParseIFF,          %a0, %d0
LVO4 lvo2_iff_push,      PushChunk,         %a0, %d0, %d1, %d2
LVO1 lvo2_iff_pop,       PopChunk,          %a0
LVO3 lvo2_iff_read,      ReadChunkBytes,    %a0, %a1, %d0
LVO3 lvo2_iff_write,     WriteChunkBytes,   %a0, %a1, %d0
LVO3 lvo2_iff_prop,      PropChunk,         %a0, %d0, %d1
LVO3 lvo2_iff_findprop,  FindProp,          %a0, %d0, %d1
LVO3 lvo2_iff_stop,      StopChunk,         %a0, %d0, %d1
LVO3 lvo2_iff_coll,      CollectionChunk,   %a0, %d0, %d1
LVO3 lvo2_iff_findcoll,  FindCollection,    %a0, %d0, %d1
LVO1 lvo2_iff_curchunk,  CurrentChunk,      %a0
LVO1 lvo2_iff_parchunk,  ParentChunk,       %a0
LVO2 lvo2_iff_idtostr,   IDtoStr,           %d0, %a0
LVO1 lvo2_iff_goodid,    GoodID,            %d0
LVO1 lvo2_iff_goodtype,  GoodType,          %d0
LVO1 lvo2_iff_initdos,   InitIFFasDOS,      %a0
LVO1 lvo2_iff_initclip,  InitIFFasClip,     %a0
LVO1 lvo2_iff_openclip,  OpenClipboard,     %d0
LVO1 lvo2_iff_closeclip, CloseClipboard,    %a0
LVO1 lvo2_dt_release,    ReleaseDataType,   %a0
LVO2 lvo2_dt_newobj,     NewDTObjectA,      %d0, %a0
LVO1 lvo2_dt_dispose,    DisposeDTObject,   %a0
LVO2 lvo2_dt_getattrs,   GetDTAttrsA,       %a0, %a2
LVO3 lvo2_cx_create,     CreateCxObj,       %d0, %a0, %a1
LVO2 lvo2_cx_broker,     CxBroker,          %a0, %d0
LVO2 lvo2_cx_attach,     AttachCxObj,       %a0, %a1
LVO1 lvo2_cx_remove,     RemoveCxObj,       %a0
LVO1 lvo2_cx_delete,     DeleteCxObj,       %a0
LVO1 lvo2_cx_delall,     DeleteCxObjAll,    %a0
LVO2 lvo2_cx_activate,   ActivateCxObj,     %a0, %d0
LVO1 lvo2_cx_type,       CxObjType,         %a0
LVO2 lvo2_cx_setflt,     SetFilter,         %a0, %a1
LVO2 lvo2_cx_setfltix,   SetFilterIX,       %a0, %a1
LVO2 lvo2_cx_matchix,    MatchIX,           %a0, %a1
LVO1 lvo2_ag_lock,       LockAmigaGuideBase,%a0
LVO1 lvo2_ag_unlock,     UnlockAmigaGuideBase,%d0
LVO2 lvo2_ag_open,       OpenAmigaGuideA,   %a0, %a1
LVO1 lvo2_ag_close,      CloseAmigaGuide,   %a0
LVO1 lvo2_ag_getstr,     GetAmigaGuideString,%d0
LVO1 lvo2_km_setdef,     SetKeyMapDefault,  %a0
LVO2 lvo2_loc_tolower,   ConvToLower,       %a0, %d0
LVO2 lvo2_loc_toupper,   ConvToUpper,       %a0, %d0
LVO2 lvo2_loc_getstr,    GetLocaleStr,      %a0, %d0
LVO1 lvo2_loc_isalnum,   Loc_IsAlNum,       %d0
LVO1 lvo2_loc_isalpha,   Loc_IsAlpha,       %d0
LVO1 lvo2_loc_isdigit,   Loc_IsDigit,       %d0
LVO1 lvo2_loc_isspace,   Loc_IsSpace,       %d0
LVO5 lvo2_loc_strncmp,   Loc_StrnCmp,       %a0, %a1, %a2, %d0, %d1
LVO3 lvo2_loc_opencat,   OpenCatalogA,      %a0, %a1, %a2
LVO1 lvo2_loc_closecat,  CloseCatalog,      %a0
LVO3 lvo2_loc_getcatstr, GetCatalogStr,     %a0, %d0, %a1
LVO1 lvo2_wb_rmicon,     RemoveAppIcon,     %a0
LVO5 lvo2_wb_addwin,     AddAppWindowA,     %d0, %d1, %a0, %a1, %a2
LVO1 lvo2_wb_rmwin,      RemoveAppWindow,   %a0
LVO5 lvo2_wb_addmenu,    AddAppMenuItemA,   %d0, %d1, %a0, %a1, %a2
LVO1 lvo2_wb_rmmenu,     RemoveAppMenuItem, %a0
LVO2 lvo2_wb_openobj,    OpenWorkbenchObjectA, %a0, %a1
LVO2 lvo2_cw_hsb2rgb,    cw_ConvertHSBToRGB_lvo, %a0, %a1
LVO2 lvo2_cw_rgb2hsb,    cw_ConvertRGBToHSB_lvo, %a0, %a1

/* ==================== expansion / lowlevel / nonvolatile / realtime / translator ==================== */
LVO0 lvo2_exp_alloccd,   exp_AllocConfigDev
LVO1 lvo2_exp_addcd,     exp_AddConfigDev,  %a0
LVO3 lvo2_exp_findcd,    exp_FindConfigDev, %a0, %d0, %d1
LVO1 lvo2_exp_freecd,    exp_FreeConfigDev, %a0
LVO1 lvo2_exp_makedos,   exp_MakeDosNode,   %a0
LVO3 lvo2_exp_adddos,    exp_AddDosNode,    %d0, %d1, %a0
LVO2 lvo2_exp_getcb,     exp_GetCurrentBinding, %a0, %d0
LVO2 lvo2_exp_setcb,     exp_SetCurrentBinding, %a0, %d0
LVO1 lvo2_ll_readjoy,    ll_ReadJoyPort,    %d0
LVO0 lvo2_ll_getlang,    ll_GetLanguageSelection
LVO0 lvo2_ll_getkey,     ll_GetKey
LVO2 lvo2_ll_querykeys,  ll_QueryKeys,      %a0, %d1
LVO1 lvo2_ll_elapsed,    ll_ElapsedTime,    %a0
LVO1 lvo2_ll_sysctrl,    ll_SystemControlA, %a1
LVO3 lvo2_nv_getcopy,    nv_GetCopyNV,      %a0, %a1, %d1
LVO1 lvo2_nv_free,       nv_FreeNVData,     %a0
LVO5 lvo2_nv_store,      nv_StoreNV,        %a0, %a1, %a2, %d0, %d1
LVO3 lvo2_nv_del,        nv_DeleteNV,       %a0, %a1, %d1
LVO1 lvo2_nv_info,       nv_GetNVInfo,      %d1
LVO1 lvo2_rt_lock,       rt_LockRealTime,   %d0
LVO1 lvo2_rt_unlock,     rt_UnlockRealTime, %a0
LVO1 lvo2_rt_createpl,   rt_CreatePlayerA,  %a0
LVO1 lvo2_rt_deletepl,   rt_DeletePlayer,   %a0
LVO2 lvo2_rt_setpl,      rt_SetPlayerAttrsA,%a0, %a1
LVO3 lvo2_rt_setcond,    rt_SetConductorState, %a0, %d0, %d1
LVO1 lvo2_rt_nextcond,   rt_NextConductor,  %a0
LVO1 lvo2_rt_findcond,   rt_FindConductor,  %a0
LVO2 lvo2_rt_getpl,      rt_GetPlayerAttrsA,%a0, %a1
LVO4 lvo2_trans_xlate,   trans_Translate,   %a0, %d0, %a1, %d1

/* ==================== Devices, Resources & bsdsocket extras ==================== */
LVO2 lvo2_tmr_addtime,   timer_AddTime,     %a0, %a1
LVO2 lvo2_tmr_subtime,   timer_SubTime,     %a0, %a1
LVO2 lvo2_tmr_cmptime,   timer_CmpTime,     %a0, %a1
LVO1 lvo2_tmr_readeclk,  timer_ReadEClock,  %a0
LVO1 lvo2_tmr_getsystm,  timer_GetSysTime,  %a0
LVO4 lvo2_con_rawkey,    console_RawKeyConvert, %a0, %a1, %d1, %a2
LVO0 lvo2_bc_reset,      bc_ResetBattClock
LVO0 lvo2_bc_read,       bc_ReadBattClock
LVO1 lvo2_bc_write,      bc_WriteBattClock, %d0
LVO0 lvo2_bm_obtain,     bm_ObtainSemaphore
LVO0 lvo2_bm_release,    bm_ReleaseSemaphore
LVO3 lvo2_bm_read,       bm_ReadBattMem,    %a0, %d0, %d1
LVO3 lvo2_bm_write,      bm_WriteBattMem,   %a0, %d0, %d1
LVO2 lvo2_misc_alloc,    misc_AllocMiscResource, %d0, %a1
LVO1 lvo2_misc_free,     misc_FreeMiscResource,  %d0
LVO1 lvo2_pot_alloc,     potgo_AllocPotBits, %d0
LVO1 lvo2_pot_free,      potgo_FreePotBits,  %d0
LVO2 lvo2_pot_write,     potgo_WritePotgo,   %d0, %d1
LVO2 lvo2_cia_add,       cia_AddICRVector,   %d0, %a1
LVO2 lvo2_cia_rem,       cia_RemICRVector,   %d0, %a1
LVO1 lvo2_cia_able,      cia_AbleICR,        %d0
LVO1 lvo2_cia_set,       cia_SetICR,         %d0
LVO1 lvo2_dsk_alloc,     disk_AllocUnit,     %d0
LVO1 lvo2_dsk_free,      disk_FreeUnit,      %d0
LVO1 lvo2_dsk_get,       disk_GetUnit,       %a1
LVO0 lvo2_dsk_give,      disk_GiveUnit
LVO1 lvo2_dsk_getid,     disk_GetUnitID,     %d0
LVO1 lvo2_dsk_readid,    disk_ReadUnitID,    %d0
LVO1 lvo2_crd_own,       card_OwnCard,       %a1
LVO2 lvo2_crd_rel,       card_ReleaseCard,   %a1, %d0
LVO0 lvo2_crd_map,       card_GetCardMap
LVO1 lvo2_crd_xip,       card_IfAmigaXIP,    %a2
LVO6 lvo2_bsd_waitsel,   bsd_wait_select,    %d0, %a0, %a1, %a2, %a3, %d1
LVO3 lvo2_bsd_setsigs,   bsd_set_socket_signals, %d0, %d1, %d2
LVO0 lvo2_bsd_dtablesz,  bsd_getdtablesize
LVO2 lvo2_bsd_seterrp,   bsd_set_errno_ptr,  %a0, %d0
LVO1 lvo2_bsd_sbtags,    bsd_socket_base_tag_list, %a0

/* ==================== 16 OS 3.2 ReAction/BOOPSI Class Getters ==================== */
LVO0 lvo2_rx_window,      rx_get_window
LVO0 lvo2_rx_requester,   rx_get_requester
LVO0 lvo2_rx_layout,      rx_get_layout
LVO0 lvo2_rx_button,      rx_get_button
LVO0 lvo2_rx_string,      rx_get_string
LVO0 lvo2_rx_checkbox,    rx_get_checkbox
LVO0 lvo2_rx_chooser,     rx_get_chooser
LVO0 lvo2_rx_listbrowser, rx_get_listbrowser
LVO0 lvo2_rx_integer,     rx_get_integer
LVO0 lvo2_rx_clicktab,    rx_get_clicktab
LVO0 lvo2_rx_scroller,    rx_get_scroller
LVO0 lvo2_rx_slider,      rx_get_slider
LVO0 lvo2_rx_bevel,       rx_get_bevel
LVO0 lvo2_rx_label,       rx_get_label
LVO0 lvo2_rx_bitmap,      rx_get_bitmap
LVO0 lvo2_rx_penmap,      rx_get_penmap

/* ==================== rexxsyslib.library v36.23 LVOs ==================== */
LVO2 lvo2_rxs_createarg,  rxs_CreateArgstring, %a0, %d0
LVO1 lvo2_rxs_deletearg,  rxs_DeleteArgstring, %a0
LVO1 lvo2_rxs_lenarg,     rxs_LengthArgstring, %a0
LVO3 lvo2_rxs_createmsg,  rxs_CreateRexxMsg,   %a0, %a1, %d0
LVO1 lvo2_rxs_deletemsg,  rxs_DeleteRexxMsg,   %a0
LVO2 lvo2_rxs_clearmsg,   rxs_ClearRexxMsg,    %a0, %d0
LVO3 lvo2_rxs_fillmsg,    rxs_FillRexxMsg,     %a0, %d0, %d1
LVO1 lvo2_rxs_ismsg,      rxs_IsRexxMsg,       %a0
LVO1 lvo2_rxs_lockbase,   rxs_LockRexxBase,    %d0
LVO1 lvo2_rxs_unlockbase, rxs_UnlockRexxBase,  %d0

/* ==================== NDK Generic LVO & Hunk Entry Trampolines ==================== */
.global k68_call_lvo
k68_call_lvo:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  48(%sp), %a6
    move.l  %a6, %a0
    add.l   52(%sp), %a0
    move.l  56(%sp), %a1
    pea     .Lk68_lvo_ret(%pc)
    move.l  %a0, -(%sp)
    movem.l (%a1), %d0-%d7/%a0-%a5
    rts
.Lk68_lvo_ret:
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global k68_exec_hunk_entry_ex
k68_exec_hunk_entry_ex:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  48(%sp), %a1        /* entry */
    move.l  52(%sp), %a0        /* arg_ptr */
    move.l  56(%sp), %d0        /* arg_len */
    move.l  60(%sp), %a2        /* stack_top (or NULL) */
    move.l  64(%sp), %a6        /* sysbase (or NULL) */
    move.l  k68_hunk_depth, %d2
    cmp.l   #8, %d2
    bge.s   .Lhunk_no_save
    lea     k68_hunk_sp_stack, %a3
    move.l  %sp, (%a3,%d2.l*4)
    addq.l  #1, %d2
    move.l  %d2, k68_hunk_depth
.Lhunk_no_save:
    tst.l   %a2
    beq.s   .Lhunk_keep_sp
    move.l  %a2, %sp
.Lhunk_keep_sp:
    move.l  #65280, -(%sp)      /* AmigaDOS CLI ABI: 4(%sp) = usable stack size */
    tst.l   %a6
    bne.s   .Lhunk_have_sb
    move.l  4.w, %a6
.Lhunk_have_sb:
    jsr     (%a1)
    addq.l  #4, %sp
    move.l  %d0, %d2
    move.l  k68_hunk_depth, %d3
    ble.s   .Lhunk_no_rest
    subq.l  #1, %d3
    move.l  %d3, k68_hunk_depth
    lea     k68_hunk_sp_stack, %a3
    move.l  (%a3,%d3.l*4), %sp
.Lhunk_no_rest:
    move.l  %d2, %d0
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global k68_exec_hunk_entry
k68_exec_hunk_entry:
    move.l  4.w, -(%sp)         /* sysbase */
    clr.l   -(%sp)              /* stack_top = NULL */
    move.l  20(%sp), -(%sp)     /* arg_len */
    move.l  20(%sp), -(%sp)     /* arg_ptr */
    move.l  20(%sp), -(%sp)     /* entry */
    jsr     k68_exec_hunk_entry_ex
    lea     20(%sp), %sp
    rts

.global k68_hunk_unwind
k68_hunk_unwind:
    move.l  4(%sp), %d0         /* rc */
    move.l  k68_hunk_depth, %d1
    ble.s   .Lunwind_noop
    subq.l  #1, %d1
    move.l  %d1, k68_hunk_depth
    lea     k68_hunk_sp_stack, %a0
    move.l  (%a0,%d1.l*4), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.Lunwind_noop:
    rts

/* ==================== Cooperative Exec Multitasking Context Switch ==================== */
.global k68_task_switch_asm
k68_task_switch_asm:
    move.l  4(%sp), %a0          /* uint32_t *save_sp */
    move.l  8(%sp), %a1          /* uint32_t new_sp */
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %sp, (%a0)
    move.l  %a1, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global k68_task_trampoline
k68_task_trampoline:
    move.l  %d3, -(%sp)          /* AmigaDOS CLI ABI: 4(%sp) = usable stack size */
    move.l  %a4, %a0             /* arg_ptr */
    move.l  %d2, %d0             /* arg_len */
    move.l  4.w, %a6             /* SysBase */
    jsr     (%a2)                /* task/process entry */
    addq.l  #4, %sp
    move.l  %d0, -(%sp)
    jsr     exec_task_finish     /* marks zombie and switches away; never returns */
.Ltask_halt:
    bra.s   .Ltask_halt

.global k68_kthread_trampoline
k68_kthread_trampoline:
    move.l  %a4, -(%sp)          /* void *arg */
    jsr     (%a2)                /* void (*entry_fn)(void *arg) */
    addq.l  #4, %sp
    clr.l   -(%sp)
    jsr     exec_task_finish     /* marks zombie and switches away; never returns */
.Lkth_halt:
    bra.s   .Lkth_halt

.section .bss
.align 4
k68_hunk_sp_stack:
    .space 32
k68_hunk_depth:
    .long 0
.text

.global lvo2_exec_forbid
lvo2_exec_forbid:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     exec_forbid
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo2_exec_permit
lvo2_exec_permit:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     exec_permit
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.macro LVO9 name, cfunc, r0, r1, r2, r3, r4, r5, r6, r7, r8
.global \name
\name:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  \r8, -(%sp)
    move.l  \r7, -(%sp)
    move.l  \r6, -(%sp)
    move.l  \r5, -(%sp)
    move.l  \r4, -(%sp)
    move.l  \r3, -(%sp)
    move.l  \r2, -(%sp)
    move.l  \r1, -(%sp)
    move.l  \r0, -(%sp)
    jsr     \cfunc
    lea     36(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts
.endm

/* Dual-ABI Hook dispatcher: sets A0=hook, A2=object, A1=msg AND pushes C args (hook, object, msg) */
.global k68_call_hook_abi
k68_call_hook_abi:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  48(%sp), %a0
    move.l  52(%sp), %a2
    move.l  56(%sp), %a1
    move.l  8(%a0), %a3
    move.l  %a1, -(%sp)
    move.l  %a2, -(%sp)
    move.l  %a0, -(%sp)
    jsr     (%a3)
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

/* Amiga Hook Register ABI (a0=hook/IClass, a2=object, a1=msg) -> C ABI (cl, obj, msg) */
.global boopsi_c_hook_entry
boopsi_c_hook_entry:
    move.l  %a1, -(%sp)     /* msg */
    move.l  %a2, -(%sp)     /* obj */
    move.l  %a0, -(%sp)     /* cl (== &cl->cl_Dispatcher) */
    move.l  12(%a0), %a0    /* hook->h_SubEntry (C dispatcher fn) */
    jsr     (%a0)
    lea     12(%sp), %sp
    rts

/* ==================== Additional graphics.library RTG/Blit LVOs ==================== */
LVO10 lvo2_gfx_bltbm,    BltBitMapMask,      %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5, %d6, %d7
LVO3 lvo2_gfx_writepx,   WritePixel,         %a1, %d0, %d1
LVO3 lvo2_gfx_readpx,    ReadPixel,          %a1, %d0, %d1
LVO9 lvo2_gfx_bltbmrp,   BltBitMapRastPort,  %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5, %d6
LVO9 lvo2_gfx_clipblit,  ClipBlit,           %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5, %d6
LVO4 lvo2_gfx_getrgb32,  GetRGB32,           %a0, %d0, %d1, %a1
LVO2 lvo2_gfx_loadrgb32, LoadRGB32,          %a0, %a1
LVO7 lvo2_gfx_wrchunky,  WriteChunkyPixels,  %a0, %d0, %d1, %d2, %d3, %a2, %d4

/* ==================== cybergraphics.library v52.0 (29 LVOs) ==================== */
LVO1  lvo2_cgx_iscyber,   CGX_IsCyberModeID,        %d0
LVO1  lvo2_cgx_bestid,    CGX_BestCModeIDTagList,   %a0
LVO2  lvo2_cgx_modereq,   CGX_CModeRequestTagList,  %a0, %a1
LVO1  lvo2_cgx_alloclist, CGX_AllocCModeListTagList,%a1
LVO1  lvo2_cgx_freelist,  CGX_FreeCModeList,        %a0
LVO10 lvo2_cgx_scale,     CGX_ScalePixelArray,      %a0, %d0, %d1, %d2, %a1, %d3, %d4, %d5, %d6, %d7
LVO2  lvo2_cgx_mapattr,   CGX_GetCyberMapAttr,      %a0, %d0
LVO2  lvo2_cgx_idattr,    CGX_GetCyberIDAttr,       %d0, %d1
LVO3  lvo2_cgx_readrgb,   CGX_ReadRGBPixel,         %a1, %d0, %d1
LVO4  lvo2_cgx_writergb,  CGX_WriteRGBPixel,        %a1, %d0, %d1, %d2
LVO10 lvo2_cgx_readpa,    CGX_ReadPixelArray,       %a0, %d0, %d1, %d2, %a1, %d3, %d4, %d5, %d6, %d7
LVO10 lvo2_cgx_writepa,   CGX_WritePixelArray,      %a0, %d0, %d1, %d2, %a1, %d3, %d4, %d5, %d6, %d7
LVO7  lvo2_cgx_movepa,    CGX_MovePixelArray,       %d0, %d1, %a1, %d2, %d3, %d4, %d5
LVO5  lvo2_cgx_invertpa,  CGX_InvertPixelArray,     %a1, %d0, %d1, %d2, %d3
LVO6  lvo2_cgx_fillpa,    CGX_FillPixelArray,       %a1, %d0, %d1, %d2, %d3, %d4
LVO3  lvo2_cgx_cdraw,     CGX_DoCDrawMethodTagList, %a0, %a1, %a2
LVO2  lvo2_cgx_vidctrl,   CGX_CVideoCtrlTagList,    %a0, %a1
LVO2  lvo2_cgx_lockbm,    CGX_LockBitMapTagList,    %a0, %a1
LVO1  lvo2_cgx_unlockbm,  CGX_UnLockBitMap,         %a0
LVO2  lvo2_cgx_unlockbmt, CGX_UnLockBitMapTagList,  %a0, %a1
LVO7  lvo2_cgx_extract,   CGX_ExtractColor,         %a0, %a1, %d0, %d1, %d2, %d3, %d4
LVO11 lvo2_cgx_writelut,  CGX_WriteLUTPixelArray,   %a0, %d0, %d1, %d2, %a1, %a2, %d3, %d4, %d5, %d6, %d7
LVO10 lvo2_cgx_writepaa,  CGX_WritePixelArrayAlpha, %a0, %d0, %d1, %d2, %a1, %d3, %d4, %d5, %d6, %d7
LVO8  lvo2_cgx_blttmpla,  CGX_BltTemplateAlpha,     %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5
LVO8  lvo2_cgx_procpa,    CGX_ProcessPixelArray,    %a1, %d0, %d1, %d2, %d3, %d4, %d5, %a2
LVO9  lvo2_cgx_bltbma,    CGX_BltBitMapAlpha,       %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5, %a2
LVO9  lvo2_cgx_bltbmrpa,  CGX_BltBitMapRastPortAlpha,%a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5, %a2
LVO10 lvo2_cgx_scalepaa,  CGX_ScalePixelArrayAlpha, %a0, %d0, %d1, %d2, %a1, %d3, %d4, %d5, %d6, %d7
LVO11 lvo2_cgx_scalemrpa, CGX_ScaleMapRastPortAlpha,%a0, %d0, %d1, %d2, %d3, %a1, %d4, %d5, %d6, %d7, %a2

/* ==================== Picasso96API.library v2.40 (28 LVOs) ==================== */
LVO6 lvo2_p96_allocbm,    P96_AllocBitMap,          %d0, %d1, %d2, %d3, %a0, %d7
LVO1 lvo2_p96_freebm,     P96_FreeBitMap,           %a0
LVO2 lvo2_p96_getbmattr,  P96_GetBitMapAttr,        %a0, %d0
LVO3 lvo2_p96_lockbm,     P96_LockBitMap,           %a0, %a1, %d0
LVO2 lvo2_p96_unlockbm,   P96_UnlockBitMap,         %a0, %d0
LVO1 lvo2_p96_bestid,     P96_BestModeIDTagList,    %a0
LVO1 lvo2_p96_reqid,      P96_RequestModeIDTagList, %a0
LVO1 lvo2_p96_alloclist,  P96_AllocModeListTagList, %a0
LVO1 lvo2_p96_freelist,   P96_FreeModeList,         %a0
LVO2 lvo2_p96_idattr,     P96_GetModeIDAttr,        %d0, %d1
LVO1 lvo2_p96_openscr,    P96_OpenScreenTagList,    %a0
LVO1 lvo2_p96_closescr,   P96_CloseScreen,          %a0
LVO8 lvo2_p96_writepa,    P96_WritePixelArray,      %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5
LVO8 lvo2_p96_readpa,     P96_ReadPixelArray,       %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5
LVO4 lvo2_p96_writepx,    P96_WritePixel,           %a1, %d0, %d1, %d2
LVO3 lvo2_p96_readpx,     P96_ReadPixel,            %a1, %d0, %d1
LVO6 lvo2_p96_rectfill,   P96_RectFill,             %a1, %d0, %d1, %d2, %d3, %d4
LVO8 lvo2_p96_writetc,    P96_WriteTrueColorData,   %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5
LVO8 lvo2_p96_readtc,     P96_ReadTrueColorData,    %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5
LVO1 lvo2_p96_pipopen,    P96_PIP_OpenTagList,      %a0
LVO1 lvo2_p96_pipclose,   P96_PIP_Close,            %a0
LVO2 lvo2_p96_pipset,     P96_PIP_SetTagList,       %a0, %a1
LVO2 lvo2_p96_pipget,     P96_PIP_GetTagList,       %a0, %a1
LVO1 lvo2_p96_pipgetmsg,  P96_PIP_GetIMsg,          %a0
LVO1 lvo2_p96_piprepmsg,  P96_PIP_ReplyIMsg,        %a1
LVO1 lvo2_p96_getrtg,     P96_GetRTGDataTagList,    %a0
LVO2 lvo2_p96_getboard,   P96_GetBoardDataTagList,  %d0, %a0
LVO2 lvo2_p96_encode,     P96_EncodeColor,          %d0, %d1

/* ==================== ahi.device v6.6 Low-Level Library (20 LVOs) ==================== */
LVO1 lvo2_ahi_alloc,      AHI_AllocAudioA,          %a1
LVO1 lvo2_ahi_free,       AHI_FreeAudio,            %a2
LVO2 lvo2_ahi_ctrl,       AHI_ControlAudioA,        %a2, %a1
LVO5 lvo2_ahi_setvol,     AHI_SetVol,               %d0, %d1, %d2, %a2, %d3
LVO4 lvo2_ahi_setfreq,    AHI_SetFreq,              %d0, %d1, %a2, %d2
LVO6 lvo2_ahi_setsnd,     AHI_SetSound,             %d0, %d1, %d2, %d3, %a2, %d4
LVO2 lvo2_ahi_seteff,     AHI_SetEffect,            %a0, %a2
LVO4 lvo2_ahi_loadsnd,    AHI_LoadSound,            %d0, %d1, %a0, %a2
LVO2 lvo2_ahi_unloadsnd,  AHI_UnloadSound,          %d0, %a2
LVO1 lvo2_ahi_nextid,     AHI_NextAudioID,          %d0
LVO3 lvo2_ahi_getattrs,   AHI_GetAudioAttrsA,       %d0, %a2, %a1
LVO1 lvo2_ahi_bestid,     AHI_BestAudioIDA,         %a1
LVO1 lvo2_ahi_allocreq,   AHI_AllocAudioRequestA,   %a0
LVO2 lvo2_ahi_req,        AHI_AudioRequestA,        %a0, %a1
LVO1 lvo2_ahi_freereq,    AHI_FreeAudioRequest,     %a0
LVO2 lvo2_ahi_play,       AHI_PlayA,                %a2, %a1
LVO1 lvo2_ahi_framesz,    AHI_SampleFrameSize,      %d0
LVO1 lvo2_ahi_addmode,    AHI_AddAudioMode,         %a0
LVO1 lvo2_ahi_remmode,    AHI_RemoveAudioMode,      %d0
LVO1 lvo2_ahi_loadfile,   AHI_LoadModeFile,         %a0

/* ==================== DEVS:AHI/intelhda.audio AHIsub v6.6 (15 LVOs) ==================== */
LVO2 lvo2_ahisub_alloc,   AHIsub_AllocAudio,        %a1, %a2
LVO1 lvo2_ahisub_free,    AHIsub_FreeAudio,         %a2
LVO1 lvo2_ahisub_dis,     AHIsub_Disable,           %a2
LVO1 lvo2_ahisub_en,      AHIsub_Enable,            %a2
LVO2 lvo2_ahisub_start,   AHIsub_Start,             %d0, %a2
LVO2 lvo2_ahisub_upd,     AHIsub_Update,            %d0, %a2
LVO2 lvo2_ahisub_stop,    AHIsub_Stop,              %d0, %a2
LVO5 lvo2_ahisub_setvol,  AHIsub_SetVol,            %d0, %d1, %d2, %a2, %d3
LVO4 lvo2_ahisub_setfreq, AHIsub_SetFreq,           %d0, %d1, %a2, %d2
LVO6 lvo2_ahisub_setsnd,  AHIsub_SetSound,          %d0, %d1, %d2, %d3, %a2, %d4
LVO2 lvo2_ahisub_seteff,  AHIsub_SetEffect,         %a0, %a2
LVO4 lvo2_ahisub_load,    AHIsub_LoadSound,         %d0, %d1, %a0, %a2
LVO2 lvo2_ahisub_unload,  AHIsub_UnloadSound,       %d0, %a2
LVO5 lvo2_ahisub_getattr, AHIsub_GetAttr,           %d0, %d1, %d2, %a1, %a2
LVO3 lvo2_ahisub_hwctrl,  AHIsub_HardwareControl,   %d0, %d1, %a2

/* ==================== camd.library v40.1 (34 LVOs -30..-228) ==================== */
LVO1 lvo2_camd_lock,       LockCAMD,           %d0
LVO1 lvo2_camd_unlock,     UnlockCAMD,         %a0
LVO1 lvo2_camd_createmidi, CreateMidiA,        %a0
LVO1 lvo2_camd_delmidi,    DeleteMidi,         %a0
LVO2 lvo2_camd_setmidi,    SetMidiAttrsA,      %a0, %a1
LVO2 lvo2_camd_getmidi,    GetMidiAttrsA,      %a0, %a1
LVO1 lvo2_camd_nextmidi,   NextMidi,           %a0
LVO1 lvo2_camd_findmidi,   FindMidi,           %a1
LVO1 lvo2_camd_flushmidi,  FlushMidi,          %a0
LVO3 lvo2_camd_addlink,    AddMidiLinkA,       %a0, %d0, %a1
LVO1 lvo2_camd_remlink,    RemoveMidiLink,     %a0
LVO2 lvo2_camd_setlink,    SetMidiLinkAttrsA,  %a0, %a1
LVO2 lvo2_camd_getlink,    GetMidiLinkAttrsA,  %a0, %a1
LVO3 lvo2_camd_nextcllk,   NextClusterLink,    %a0, %a1, %d0
LVO3 lvo2_camd_nextmdlk,   NextMidiLink,       %a0, %a1, %d0
LVO1 lvo2_camd_lkconn,     MidiLinkConnected,  %a0
LVO1 lvo2_camd_nextcl,     NextCluster,        %a0
LVO1 lvo2_camd_findcl,     FindCluster,        %a1
LVO2 lvo2_camd_putmidi,    PutMidi,            %a0, %d0
LVO2 lvo2_camd_getmidi_m,  GetMidi,            %a0, %a1
LVO2 lvo2_camd_waitmidi,   WaitMidi,           %a0, %a1
LVO2 lvo2_camd_putsysex,   PutSysEx,           %a0, %a1
LVO3 lvo2_camd_getsysex,   GetSysEx,           %a0, %a1, %d0
LVO1 lvo2_camd_qsysex,     QuerySysEx,         %a0
LVO1 lvo2_camd_skipsysex,  SkipSysEx,          %a0
LVO1 lvo2_camd_geterr,     GetMidiErr,         %a0
LVO1 lvo2_camd_msgtype,    MidiMsgType,        %a0
LVO1 lvo2_camd_msglen,     MidiMsgLen,         %d0
LVO3 lvo2_camd_parsemidi,  ParseMidi,          %a0, %a1, %d0
LVO1 lvo2_camd_opendev,    OpenMidiDevice,     %a0
LVO1 lvo2_camd_closedev,   CloseMidiDevice,    %a0
LVO0 lvo2_camd_rethink,    RethinkCAMD
LVO1 lvo2_camd_startnot,   StartClusterNotify, %a0
LVO1 lvo2_camd_endnot,     EndClusterNotify,   %a0

/* scanner.device v40.1 (-42..-84) */
LVO1 lvo2_scan_getprefs,   Scan_GetPrefs,      %a0
LVO1 lvo2_scan_setprefs,   Scan_SetPrefs,      %a0
LVO3 lvo2_scan_discover,   Scan_Discover,      %a0, %a1, %d0
LVO2 lvo2_scan_acquire,    Scan_Acquire,       %a0, %a1
LVO4 lvo2_scan_cropscale,  Scan_CropScale,     %a0, %a1, %a2, %a3
LVO3 lvo2_scan_savefmt,    Scan_SaveFormat,    %a0, %a1, %d0
LVO2 lvo2_scan_savepdf,    Scan_SavePDF,       %a0, %a1
LVO2 lvo2_scan_copyprn,    Scan_CopyToPrinter, %a0, %a1

/* ==================== Additional intuition.library v47.20 LVOs ==================== */
LVO1 lvo2_int_clrmenu,     ClearMenuStrip,     %a0
LVO2 lvo2_int_curtime,     CurrentTime,        %a0, %a1
LVO1 lvo2_int_beep,        DisplayBeep,        %a0
LVO4 lvo2_int_dblclk,      DoubleClick,        %d0, %d1, %d2, %d3
LVO2 lvo2_int_itemaddr,    ItemAddress,        %a0, %d0
LVO2 lvo2_int_offmenu,     OffMenu,            %a0, %d0
LVO3 lvo2_int_movewin,     MoveWindow,         %a0, %d0, %d1
LVO2 lvo2_int_onmenu,      OnMenu,             %a0, %d0
LVO1 lvo2_int_scrback,     ScreenToBack,       %a0
LVO1 lvo2_int_scrfront,    ScreenToFront,      %a0
LVO2 lvo2_int_setmenu,     SetMenuStrip,       %a0, %a1
LVO3 lvo2_int_sizewin,     SizeWindow,         %a0, %d0, %d1
LVO5 lvo2_int_winlim,      WindowLimits,       %a0, %d0, %d1, %d2, %d3
LVO1 lvo2_int_begref,      BeginRefresh,       %a0
LVO2 lvo2_int_endref,      EndRefresh,         %a0, %d0
LVO1 lvo2_int_refwinf,     RefreshWindowFrame, %a0
LVO5 lvo2_int_chgbox,      ChangeWindowBox,    %a0, %d0, %d1, %d2, %d3
LVO4 lvo2_int_setgadattrs, SetGadgetAttrsA,    %a0, %a1, %a2, %a3
LVO1 lvo2_int_nextobj,     NextObject,         %a0
LVO1 lvo2_int_addclass,    AddClass,           %a0
LVO2 lvo2_int_resetmenu,   ResetMenuStrip,     %a0, %a1
LVO1 lvo2_int_remclass,    RemoveClass,        %a0

/* Disk Hunk shared library init trampoline: fn(D0=lib_or_0, A0=seglist, A6=SysBase) */
.global k68_call_lib_init
k68_call_lib_init:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  48(%sp), %a1
    move.l  52(%sp), %d0
    move.l  56(%sp), %a0
    move.l  60(%sp), %a6
    jsr     (%a1)
    move.l  %d0, %a0
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

/* ==================== muimaster.library v20.68060 (29 LVOs -30..-234) ==================== */
LVO2 lvo2_mui_newobj,      MUI_NewObjectA,        %a0, %a1
LVO1 lvo2_mui_dispobj,     MUI_DisposeObject,     %a0
LVO7 lvo2_mui_req,         MUI_RequestA,          %d0, %d1, %d2, %a0, %a1, %a2, %a3
LVO2 lvo2_mui_allocasl,    MUI_AllocAslRequest,   %d0, %a0
LVO2 lvo2_mui_aslreq,      MUI_AslRequest,        %a0, %a1
LVO1 lvo2_mui_freeasl,     MUI_FreeAslRequest,    %a0
LVO0 lvo2_mui_err,         MUI_Error
LVO1 lvo2_mui_seterr,      MUI_SetError,          %d0
LVO1 lvo2_mui_getclass,    MUI_GetClass,          %a0
LVO1 lvo2_mui_freeclass,   MUI_FreeClass,         %a0
LVO2 lvo2_mui_reqidcmp,    MUI_RequestIDCMP,      %a0, %d0
LVO2 lvo2_mui_rejidcmp,    MUI_RejectIDCMP,       %a0, %d0
LVO2 lvo2_mui_redraw,      MUI_Redraw,            %a0, %d0
LVO5 lvo2_mui_createmcc,   MUI_CreateCustomClass, %a0, %a1, %a2, %d0, %a3
LVO1 lvo2_mui_deletemcc,   MUI_DeleteCustomClass, %a0
LVO2 lvo2_mui_makeobj,     MUI_MakeObjectA,       %d0, %a0
LVO6 lvo2_mui_layout,      MUI_Layout,            %a0, %d0, %d1, %d2, %d3, %d4
LVO3 lvo2_mui_obtpen,      MUI_ObtainPen,         %a0, %a1, %d0
LVO2 lvo2_mui_relpen,      MUI_ReleasePen,        %a0, %d0
LVO5 lvo2_mui_addclip,     MUI_AddClipping,       %a0, %d0, %d1, %d2, %d3
LVO2 lvo2_mui_remclip,     MUI_RemoveClipping,    %a0, %a1
LVO2 lvo2_mui_addcliprgn,  MUI_AddClipRegion,     %a0, %a1
LVO2 lvo2_mui_remcliprgn,  MUI_RemoveClipRegion,  %a0, %a1
LVO2 lvo2_mui_begref,      MUI_BeginRefresh,      %a0, %d0
LVO2 lvo2_mui_endref,      MUI_EndRefresh,        %a0, %d0
LVO1 lvo2_mui_show,        MUI_Show,              %a0
LVO1 lvo2_mui_hide,        MUI_Hide,              %a0
LVO6 lvo2_mui_layoutobj,   MUI_LayoutObj,         %a0, %d0, %d1, %d2, %d3, %d4
LVO3 lvo2_mui_offset,      MUI_Offset,            %a0, %d0, %d1

/* ==================== highmem.library v1.0 (12 LVOs -30..-96) ==================== */
LVO1 lvo2_hm_getinfo,      hm_lib_get_info,       %a0
LVO1 lvo2_hm_alloc,        hm_lib_alloc,          %d0
LVO1 lvo2_hm_free,         hm_lib_free,           %d0
LVO5 lvo2_hm_read,         hm_lib_read,           %d0, %d1, %d2, %a0, %d3
LVO5 lvo2_hm_write,        hm_lib_write,          %d0, %d1, %d2, %a0, %d3
LVO4 lvo2_hm_zero,         hm_lib_zero,           %d0, %d1, %d2, %d3
LVO1 lvo2_hm_selbank,      hm_lib_select_bank,    %d0
LVO0 lvo2_hm_curbank,      hm_lib_current_bank
LVO0 lvo2_hm_bankcnt,      hm_lib_bank_count
LVO2 lvo2_hm_winptr,       hm_lib_window_ptr,     %d0, %d1
LVO3 lvo2_hm_createrad,    hm_lib_create_rad,     %d0, %a0, %a1
LVO1 lvo2_hm_removerad,    hm_lib_remove_rad,     %a0

/* ==================== Wave 1 Disk-Lib LVO Caller & Assembly StackSwap ==================== */
.global k68_call_lib_lvo
k68_call_lib_lvo:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  48(%sp), %a6
    move.l  52(%sp), %d2
    move.l  56(%sp), %d0
    move.l  60(%sp), %d1
    move.l  64(%sp), %a1
    move.l  %a6, %a0
    add.l   %d2, %a0
    jsr     (%a0)
    move.l  %d0, %a0
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global k68_call_arexx_query
k68_call_arexx_query:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  48(%sp), %a6        /* lib */
    move.l  52(%sp), %d2        /* lvo (e.g. -30) */
    move.l  56(%sp), %a0        /* rm */
    move.l  60(%sp), %a1        /* res_out */
    move.l  %a1, %a3            /* preserve res_out across call */
    move.l  %a6, %a2
    add.l   %d2, %a2
    jsr     (%a2)
    tst.l   %a3
    beq.s   1f
    move.l  %a0, (%a3)          /* store returned argstring in *res_out */
1:
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo2_exec_stackswap
lvo2_exec_stackswap:
    move.l  (%sp)+, %a1
    move.l  8(%a0), %d0
    move.l  %sp, 8(%a0)
    move.l  %d0, %sp
    move.l  %a1, -(%sp)
    move.l  g_sysbase, %a1
    move.l  276(%a1), %a1
    move.l  0(%a0), %d0
    move.l  58(%a1), 0(%a0)
    move.l  %d0, 58(%a1)
    move.l  4(%a0), %d0
    move.l  62(%a1), 4(%a0)
    move.l  %d0, 62(%a1)
    rts

/* ==================== Additional exec.library v47 LVOs ==================== */
LVO3 lvo2_exec_initstruct, exec_init_struct,      %a1, %a2, %d0
LVO5 lvo2_exec_makelib,    exec_make_library,     %a0, %a1, %a2, %d0, %d1
LVO3 lvo2_exec_makefuncs,  exec_make_functions,   %a0, %a1, %a2
LVO2 lvo2_exec_allocate,   exec_allocate,         %a0, %d0
LVO3 lvo2_exec_deallocate, exec_deallocate,       %a0, %a1, %d0
LVO2 lvo2_exec_allocabs,   exec_alloc_abs,        %d0, %a1
LVO1 lvo2_exec_allocentry, exec_alloc_entry,      %a0
LVO1 lvo2_exec_freeentry,  exec_free_entry,       %a0
LVO3 lvo2_exec_addtask,    exec_add_task,         %a1, %a2, %a3
LVO1 lvo2_exec_remtask,    exec_rem_task,         %a1
LVO1 lvo2_exec_obtsemlist, exec_obtain_sem_list,  %a0
LVO1 lvo2_exec_relsemlist, exec_release_sem_list, %a0

/* ==================== Additional dos.library v47 LVOs ==================== */
LVO1 lvo2_dos_exit,         dos_Exit,             %d1
LVO4 lvo2_dos_createproc,   dos_CreateProc,       %d1, %d2, %d3, %d4
LVO2 lvo2_dos_waitforchar,  dos_WaitForChar,      %d1, %d2
LVO2 lvo2_dos_allocobj,     dos_AllocDosObject,   %d1, %d2
LVO2 lvo2_dos_freeobj,      dos_FreeDosObject,    %d1, %d2
LVO1 lvo2_dos_duplkfh,      dos_DupLockFromFH,    %d1
LVO1 lvo2_dos_openfromlk,   dos_OpenFromLock,     %d1
LVO1 lvo2_dos_parentfh,     dos_ParentOfFH,       %d1
LVO3 lvo2_dos_namefromfh,   dos_NameFromFH,       %d1, %d2, %d3
LVO5 lvo2_dos_splitname,    dos_SplitName,        %d1, %d2, %d3, %d4, %d5
LVO2 lvo2_dos_setmode,      dos_SetMode,          %d1, %d2
LVO5 lvo2_dos_readlink,     dos_ReadLink,         %d1, %d2, %d3, %d4, %d5
LVO3 lvo2_dos_makelink,     dos_MakeLink,         %d1, %d2, %d3
LVO3 lvo2_dos_setfilesize,  dos_SetFileSize,      %d1, %d2, %d3
LVO4 lvo2_dos_errorrep,     dos_ErrorReport,      %d1, %d2, %d3, %d4
LVO0 lvo2_dos_cli,          dos_Cli
LVO1 lvo2_dos_createnewproc,dos_CreateNewProc,    %d1
LVO4 lvo2_dos_runcmd,       dos_RunCommand,       %d1, %d2, %d3, %d4
LVO0 lvo2_dos_getargstr,    dos_GetArgStr
LVO1 lvo2_dos_setargstr,    dos_SetArgStr,        %d1
LVO1 lvo2_dos_findcliproc,  dos_FindCliProc,      %d1
LVO0 lvo2_dos_maxcli,       dos_MaxCli
LVO1 lvo2_dos_setcurdirname,dos_SetCurrentDirName,%d1
LVO2 lvo2_dos_getcurdirname,dos_GetCurrentDirName,%d1, %d2
LVO1 lvo2_dos_setprogname,  dos_SetProgramName,   %d1
LVO2 lvo2_dos_getprogname,  dos_GetProgramName,   %d1, %d2
LVO1 lvo2_dos_setprompt,    dos_SetPrompt,        %d1
LVO2 lvo2_dos_getprompt,    dos_GetPrompt,        %d1, %d2
LVO1 lvo2_dos_setprogdir,   dos_SetProgramDir,    %d1
LVO0 lvo2_dos_getprogdir,   dos_GetProgramDir
LVO2 lvo2_dos_assignlate,   dos_AssignLate,       %d1, %d2
LVO1 lvo2_dos_lockdl,       dos_LockDosList,      %d1
LVO1 lvo2_dos_unlockdl,     dos_UnLockDosList,    %d1
LVO1 lvo2_dos_attlockdl,    dos_AttemptLockDosList,%d1
LVO3 lvo2_dos_finddose,     dos_FindDosEntry,     %d1, %d2, %d3
LVO2 lvo2_dos_nextdose,     dos_NextDosEntry,     %d1, %d2
LVO2 lvo2_dos_makedose,     dos_MakeDosEntry,     %d1, %d2
LVO1 lvo2_dos_freedose,     dos_FreeDosEntry,     %d1
LVO1 lvo2_dos_isfs,         dos_IsFileSystem,     %d1
LVO2 lvo2_dos_relabel,      dos_Relabel,          %d1, %d2
LVO2 lvo2_dos_inhibit,      dos_Inhibit,          %d1, %d2
LVO2 lvo2_dos_addbufs,      dos_AddBuffers,       %d1, %d2
LVO2 lvo2_dos_newloadseg,   dos_NewLoadSeg,       %d1, %d2
LVO1 lvo2_dos_checksig,     dos_CheckSignal,      %d1
LVO2 lvo2_dos_samedev,      dos_SameDevice,       %d1, %d2
LVO0 lvo2_dos_getcurdir,    dos_GetCurrentDir
LVO1 lvo2_dos_puterrstr,    dos_PutErrStr,        %d1
LVO0 lvo2_dos_errout,       dos_ErrorOutput
LVO1 lvo2_dos_selerr,       dos_SelectError,      %d1

/* ==================== Utility / Keymap / ASL / Gfx / GadTools / Locale / IFF / Icon / WB / DT / AG / Input ==================== */
LVO1 lvo2_util_alloctags,    AllocateTagItems,       %d0
LVO1 lvo2_util_clonetags,    CloneTagItems,          %a0
LVO1 lvo2_util_freetags,     FreeTagItems,           %a0
LVO3 lvo2_util_packstruct,   PackStructureTags,      %a0, %a1, %a2
LVO3 lvo2_util_unpackstruct, UnpackStructureTags,    %a0, %a1, %a2
LVO1 lvo2_util_attremno,     AttemptRemNamedObject,  %a0
LVO4 lvo2_km_maprawkey,      MapRawKey_lvo,          %a0, %a1, %d1, %a2
LVO5 lvo2_km_mapansi,        MapANSI,                %a0, %d0, %a1, %d1, %a2
LVO0 lvo2_asl_allocfr,       AllocFileRequest
LVO1 lvo2_asl_freefr,        FreeFileRequest,        %a0
LVO1 lvo2_asl_reqfile,       RequestFile,            %a0

LVO8 lvo2_gfx_blttmpl,       BltTemplate,            %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5
.global lvo2_gfx_waitblit
lvo2_gfx_waitblit:
    movem.l %d0-%d7/%a0-%a6, -(%sp)
    jsr     WaitBlit
    movem.l (%sp)+, %d0-%d7/%a0-%a6
    rts
LVO0 lvo2_gfx_waittof,       WaitTOF
LVO3 lvo2_gfx_bltclear,      BltClear,               %a1, %d0, %d1
LVO7 lvo2_gfx_bltpat,        BltPattern,             %a1, %a0, %d0, %d1, %d2, %d3, %d4
LVO3 lvo2_gfx_polydraw,      PolyDraw,               %a1, %d0, %a0
.global lvo2_gfx_ownblit
lvo2_gfx_ownblit:
    movem.l %d0-%d7/%a0-%a6, -(%sp)
    jsr     OwnBlitter
    movem.l (%sp)+, %d0-%d7/%a0-%a6
    rts
.global lvo2_gfx_disownblit
lvo2_gfx_disownblit:
    movem.l %d0-%d7/%a0-%a6, -(%sp)
    jsr     DisownBlitter
    movem.l (%sp)+, %d0-%d7/%a0-%a6
    rts
LVO2 lvo2_gfx_allocrast,     AllocRaster,            %d0, %d1
LVO3 lvo2_gfx_freerast,      FreeRaster,             %a0, %d0, %d1
LVO6 lvo2_gfx_rdpxline8,     ReadPixelLine8,         %a0, %d0, %d1, %d2, %a2, %a1
LVO6 lvo2_gfx_wrpxline8,     WritePixelLine8,        %a0, %d0, %d1, %d2, %a2, %a1
LVO7 lvo2_gfx_rdpxarr8,      ReadPixelArray8,        %a0, %d0, %d1, %d2, %d3, %a2, %a1
LVO7 lvo2_gfx_wrpxarr8,      WritePixelArray8,       %a0, %d0, %d1, %d2, %d3, %a2, %a1
LVO6 lvo2_gfx_obtpen,        ObtainPen,              %a0, %d0, %d1, %d2, %d3, %d4

LVO3 lvo2_gt_layitems,       LayoutMenuItemsA,       %a0, %a1, %a2
LVO1 lvo2_gt_getimsg,        GT_GetIMsg,             %a0
LVO1 lvo2_gt_repimsg,        GT_ReplyIMsg,           %a1
LVO2 lvo2_gt_refwin,         GT_RefreshWindow,       %a0, %a1
LVO1 lvo2_gt_begref,         GT_BeginRefresh,        %a0
LVO2 lvo2_gt_endref,         GT_EndRefresh,          %a0, %d0
LVO1 lvo2_gt_fltimsg,        GT_FilterIMsg,          %a1
LVO1 lvo2_gt_postimsg,       GT_PostFilterIMsg,      %a1
LVO4 lvo2_gt_getattrs,       GT_GetGadgetAttrsA,     %a0, %a1, %a2, %a3

LVO4 lvo2_loc_fmtdate,       FormatDate,             %a0, %a1, %a2, %a3
LVO2 lvo2_loc_iscntrl,       Loc_IsCntrl,            %a0, %d0
LVO2 lvo2_loc_isgraph,       Loc_IsGraph,            %a0, %d0
LVO2 lvo2_loc_islower,       Loc_IsLower,            %a0, %d0
LVO2 lvo2_loc_isprint,       Loc_IsPrint,            %a0, %d0
LVO2 lvo2_loc_ispunct,       Loc_IsPunct,            %a0, %d0
LVO2 lvo2_loc_isupper,       Loc_IsUpper,            %a0, %d0
LVO2 lvo2_loc_isxdigit,      Loc_IsXDigit,           %a0, %d0

LVO4 lvo2_iff_readrec,       ReadChunkRecords,       %a0, %a1, %d0, %d1
LVO4 lvo2_iff_writerec,      WriteChunkRecords,      %a0, %a1, %d0, %d1
LVO3 lvo2_iff_props,         PropChunks,             %a0, %a1, %d0
LVO3 lvo2_iff_stops,         StopChunks,             %a0, %a1, %d0
LVO3 lvo2_iff_colls,         CollectionChunks,       %a0, %a1, %d0
LVO3 lvo2_iff_initiff,       InitIFF,                %a0, %d0, %a1

LVO1 lvo2_icon_putdef,       PutDefDiskObject,       %a0
LVO2 lvo2_icon_ctrl,         IconControlA,           %a0, %a1
LVO3 lvo2_wb_update,         UpdateWorkbench,        %a0, %a1, %d0
LVO3 lvo2_wb_info,           WBInfo,                 %a0, %a1, %a2
LVO2 lvo2_wb_closeobj,       CloseWorkbenchObjectA,  %a0, %a1
LVO2 lvo2_wb_ctrl,           WorkbenchControlA,      %a0, %a1
LVO4 lvo2_dt_setattrs,       SetDTAttrsA,            %a0, %a1, %a2, %a3
LVO4 lvo2_dt_addobj,         AddDTObject,            %a0, %a1, %a2, %d0
LVO4 lvo2_dt_refobj,         RefreshDTObjectA,       %a0, %a1, %a2, %a3
LVO4 lvo2_dt_domethod,       DoDTMethodA,            %a0, %a1, %a2, %a3
LVO2 lvo2_dt_remobj,         RemoveDTObject,         %a0, %a1
LVO2 lvo2_ag_openasync,      OpenAmigaGuideAsyncA,   %a0, %d0
LVO1 lvo2_ag_sig,            AmigaGuideSignal,       %a0
LVO1 lvo2_ag_getmsg,         GetAmigaGuideMsg,       %a0
LVO1 lvo2_ag_repmsg,         ReplyAmigaGuideMsg,     %a0
LVO3 lvo2_ag_sendcmd,        SendAmigaGuideCmdA,     %a0, %d0, %d1
LVO0 lvo2_inp_peekqual,      inp_PeekQualifier

/* ==================== reqtools / openurl / resource / ReAction aux LVOs ==================== */
LVO2 lvo2_rtq_alloc,         rtAllocRequestA,        %d0, %a0
LVO1 lvo2_rtq_free,          rtFreeRequest,          %a1
LVO1 lvo2_rtq_freebuf,       rtFreeReqBuffer,        %a1
LVO2 lvo2_rtq_chgattr,       rtChangeReqAttrA,       %a1, %a0
LVO4 lvo2_rtq_filereq,       rtFileRequestA,         %a1, %a2, %a3, %a0
LVO1 lvo2_rtq_freefl,        rtFreeFileList,         %a0
LVO5 lvo2_rtq_ezreq,         rtEZRequestA,           %a1, %a2, %a3, %a4, %a0
LVO5 lvo2_rtq_getstr,        rtGetStringA,           %a1, %d0, %a2, %a3, %a0
LVO4 lvo2_rtq_getlong,       rtGetLongA,             %a1, %a2, %a3, %a0
LVO3 lvo2_rtq_fontreq,       rtFontRequestA,         %a1, %a3, %a0
LVO3 lvo2_rtq_palreq,        rtPaletteRequestA,      %a2, %a3, %a0
LVO3 lvo2_rtq_smreq,         rtScreenModeRequestA,   %a1, %a3, %a0

LVO2 lvo2_url_open,          URL_OpenA,              %a0, %a1
LVO1 lvo2_url_getprefs,      URL_GetPrefs,           %a0
LVO1 lvo2_url_freeprefs,     URL_FreePrefs,          %a0
LVO2 lvo2_url_setprefs,      URL_SetPrefs,           %a0, %d0
LVO1 lvo2_url_launchprefs,   URL_LaunchPrefsAppA,    %a0

LVO3 lvo2_res_open,          RL_OpenResource,        %a0, %a1, %a2
LVO1 lvo2_res_close,         RL_CloseResource,       %a0
LVO3 lvo2_res_newobj,        RL_NewObjectA,          %a0, %d0, %a1
LVO2 lvo2_res_dispobj,       RL_DisposeObject,       %a0, %a1
LVO3 lvo2_res_newgrp,        RL_NewGroupA,           %a0, %d0, %a1
LVO2 lvo2_res_dispgrp,       RL_DisposeGroup,        %a0, %a1
LVO3 lvo2_res_getarr,        RL_GetObjectArray,      %a0, %a1, %d0

LVO0 lvo2_rx_fuelgauge,      rx_get_fuelgauge
LVO0 lvo2_rx_radiobutton,    rx_get_radiobutton
LVO0 lvo2_rx_space,          rx_get_space
LVO0 lvo2_rx_speedbar,       rx_get_speedbar
LVO0 lvo2_rx_getfile,        rx_get_getfile
LVO0 lvo2_rx_getfont,        rx_get_getfont
LVO0 lvo2_rx_getscreenmode,  rx_get_getscreenmode
LVO0 lvo2_rx_texteditor,     rx_get_texteditor
LVO0 lvo2_rx_glyph,          rx_get_glyph
LVO0 lvo2_rx_arexx,          rx_get_arexx

LVO4 lvo2_lay_actgad,        ActivateLayoutGadget,   %a0, %a1, %a2, %d0
LVO1 lvo2_lay_flush,         FlushLayoutDomainCache, %a0
LVO4 lvo2_lay_rethink,       RethinkLayout,          %a0, %a1, %a2, %d0
LVO4 lvo2_lay_limits,        LayoutLimits,           %a0, %a1, %a2, %a3
LVO0 lvo2_lay_pageclass,     PAGE_GetClass
LVO5 lvo2_lay_setpage,       SetPageGadgetAttrsA,    %a0, %a1, %a2, %a3, %a4
LVO4 lvo2_lay_refpage,       RefreshPageGadget,      %a0, %a1, %a2, %a3

LVO1 lvo2_ch_allocnode,      AllocChooserNodeA,      %a0
LVO1 lvo2_ch_freenode,       FreeChooserNode,        %a0
LVO2 lvo2_ch_setnode,        SetChooserNodeAttrsA,   %a0, %a1
LVO2 lvo2_ch_getnode,        GetChooserNodeAttrsA,   %a0, %a1
LVO4 lvo2_ch_show,           ShowChooser,            %a0, %a1, %d0, %d1
LVO2 lvo2_ch_hide,           HideChooser,            %a0, %a1

LVO1 lvo2_ct_allocnode,      AllocClickTabNodeA,     %a0
LVO1 lvo2_ct_freenode,       FreeClickTabNode,       %a0
LVO2 lvo2_ct_setnode,        SetClickTabNodeAttrsA,  %a0, %a1
LVO2 lvo2_ct_getnode,        GetClickTabNodeAttrsA,  %a0, %a1

LVO2 lvo2_lb_allocnode,      AllocListBrowserNodeA,  %d0, %a0
LVO1 lvo2_lb_freenode,       FreeListBrowserNode,    %a0
LVO2 lvo2_lb_setnode,        SetListBrowserNodeAttrsA,%a0, %a1
LVO2 lvo2_lb_getnode,        GetListBrowserNodeAttrsA,%a0, %a1
LVO1 lvo2_lb_selall,         ListBrowserSelectAll,   %a0
LVO2 lvo2_lb_showch,         ShowListBrowserNodeChildren, %a0, %d0
LVO1 lvo2_lb_hidech,         HideListBrowserNodeChildren, %a0
LVO1 lvo2_lb_showall,        ShowAllListBrowserChildren,  %a0
LVO1 lvo2_lb_hideall,        HideAllListBrowserChildren,  %a0
LVO1 lvo2_lb_freelist,       FreeListBrowserList,    %a0
LVO2 lvo2_lb_alloccol,       AllocLBColumnInfoA,     %d0, %a0
LVO2 lvo2_lb_setcol,         SetLBColumnInfoAttrsA,  %a1, %a0
LVO2 lvo2_lb_getcol,         GetLBColumnInfoAttrsA,  %a1, %a0
LVO1 lvo2_lb_freecol,        FreeLBColumnInfo,       %a0
LVO1 lvo2_lb_clrall,         ListBrowserClearAll,    %a0

LVO2 lvo2_rb_allocnode,      AllocRadioButtonNodeA,  %d0, %a0
LVO1 lvo2_rb_freenode,       FreeRadioButtonNode,    %a0
LVO2 lvo2_rb_setnode,        SetRadioButtonNodeAttrsA,%a0, %a1
LVO2 lvo2_rb_getnode,        GetRadioButtonNodeAttrsA,%a0, %a1

LVO2 lvo2_sb_allocnode,      AllocSpeedButtonNodeA,  %d0, %a0
LVO1 lvo2_sb_freenode,       FreeSpeedButtonNode,    %a0
LVO2 lvo2_sb_setnode,        SetSpeedButtonNodeAttrsA,%a0, %a1
LVO2 lvo2_sb_getnode,        GetSpeedButtonNodeAttrsA,%a0, %a1

LVO4 lvo2_te_hilite,         HighlightSetFormat,     %a0, %d0, %d1, %d2

/* ==================== Additional intuition.library LVOs (NDK 3.2R4 FD) ==================== */
LVO3 lvo2_int_addgad,        AddGadget,              %a0, %a1, %d0
LVO1 lvo2_int_clrptr,        ClearPointer,           %a0
LVO0 lvo2_int_closewb,       CloseWorkBench
LVO4 lvo2_int_drawborder,    DrawBorder,             %a0, %a1, %d0, %d1
LVO4 lvo2_int_drawimage,     DrawImage,              %a0, %a1, %d0, %d1
LVO8 lvo2_int_modprop,       ModifyProp,             %a0, %a1, %a2, %d0, %d1, %d2, %d3, %d4
LVO3 lvo2_int_offgad,        OffGadget,              %a0, %a1, %a2
LVO3 lvo2_int_ongad,         OnGadget,               %a0, %a1, %a2
LVO0 lvo2_int_openwb,        OpenWorkBench
LVO4 lvo2_int_printitext,    PrintIText,             %a0, %a1, %d0, %d1
LVO3 lvo2_int_refgads,       RefreshGadgets,         %a0, %a1, %a2
LVO2 lvo2_int_remgad,        RemoveGadget,           %a0, %a1
LVO2 lvo2_int_repmouse,      ReportMouse,            %d0, %a0
LVO6 lvo2_int_setptr,        SetPointer,             %a0, %a1, %d0, %d1, %d2, %d3
LVO2 lvo2_int_showtitle,     ShowTitle,              %a0, %d0
LVO0 lvo2_int_viewaddr,      ViewAddress
LVO1 lvo2_int_vpaddr,        ViewPortAddress,        %a0
LVO1 lvo2_int_itlen,         IntuiTextLength,        %a0
LVO0 lvo2_int_wbback,        WBenchToBack
LVO0 lvo2_int_wbfront,       WBenchToFront
LVO8 lvo2_int_autoreq,       AutoRequest,            %a0, %a1, %a2, %a3, %d0, %d1, %d2, %d3
LVO3 lvo2_int_allocrem,      AllocRemember,          %a0, %d0, %d1
LVO2 lvo2_int_freerem,       FreeRemember,           %a0, %d0
LVO1 lvo2_int_lockibase,     LockIBase,              %d0
LVO1 lvo2_int_unlockibase,   UnlockIBase,            %a0
LVO4 lvo2_int_getscrdata,    GetScreenData,          %a0, %d0, %d1, %a1
LVO4 lvo2_int_refglist,      RefreshGList,           %a0, %a1, %a2, %d0
LVO5 lvo2_int_addglist,      AddGList,               %a0, %a1, %d0, %d1, %a2
LVO3 lvo2_int_remglist,      RemoveGList,            %a0, %a1, %d0
LVO3 lvo2_int_actgad,        ActivateGadget,         %a0, %a1, %a2
LVO9 lvo2_int_newmodprop,    NewModifyProp,          %a0, %a1, %a2, %d0, %d1, %d2, %d3, %d4, %d5
LVO1 lvo2_int_zipwin,        ZipWindow,              %a0
LVO1 lvo2_int_getdefpub,     GetDefaultPubScreen,    %a0
LVO4 lvo2_int_buildez,       BuildEasyRequestArgs,   %a0, %a1, %d0, %a3
LVO3 lvo2_int_sysreqh,       SysReqHandler,          %a0, %a1, %d0
LVO6 lvo2_int_drawimgst,     DrawImageState,         %a0, %a1, %d0, %d1, %d2, %a2
LVO4 lvo2_int_dogadmeth,     DoGadgetMethodA,        %a0, %a1, %a2, %a3
LVO2 lvo2_int_setwinptr,     SetWindowPointerA,      %a0, %a1

/* ==================== Additional graphics.library LVOs (NDK 3.2R4 FD) ==================== */
LVO1 lvo2_gfx_cleareol,      ClearEOL,               %a1
LVO1 lvo2_gfx_clearscr,      ClearScreen,            %a1
LVO5 lvo2_gfx_drawell,       DrawEllipse,            %a1, %d0, %d1, %d2, %d3
LVO2 lvo2_gfx_setrast,       SetRast,                %a1, %d0
LVO3 lvo2_gfx_areamove,      AreaMove,               %a1, %d0, %d1
LVO3 lvo2_gfx_areadraw,      AreaDraw,               %a1, %d0, %d1
LVO1 lvo2_gfx_areaend,       AreaEnd,                %a1
LVO3 lvo2_gfx_initarea,      InitArea,               %a0, %a1, %d0
LVO7 lvo2_gfx_scrollrp,      ScrollRaster,           %a1, %d0, %d1, %d2, %d3, %d4, %d5
LVO1 lvo2_gfx_waitbovp,      WaitBOVP,               %a0
LVO1 lvo2_gfx_locklrom,      LockLayerRom,           %a5
LVO1 lvo2_gfx_unlocklrom,    UnlockLayerRom,         %a5
LVO2 lvo2_gfx_andrectrgn,    AndRectRegion,          %a0, %a1
LVO2 lvo2_gfx_orrectrgn,     OrRectRegion,           %a0, %a1
LVO0 lvo2_gfx_newrgn,        NewRegion
LVO2 lvo2_gfx_clrrectrgn,    ClearRectRegion,        %a0, %a1
LVO1 lvo2_gfx_clrrgn,        ClearRegion,            %a0
LVO1 lvo2_gfx_disprgn,       DisposeRegion,          %a0
LVO5 lvo2_gfx_setrgb4cm,     SetRGB4CM,              %a0, %d0, %d1, %d2, %d3
LVO5 lvo2_gfx_eraserect,     EraseRect,              %a1, %d0, %d1, %d2, %d3
LVO1 lvo2_gfx_getapen,       GetAPen,                %a0
LVO1 lvo2_gfx_getbpen,       GetBPen,                %a0
LVO1 lvo2_gfx_getdrmd,       GetDrMd,                %a0
LVO1 lvo2_gfx_getolpen,      GetOutlinePen,          %a0
LVO4 lvo2_gfx_setabpendrmd,  SetABPenDrMd,           %a1, %d0, %d1, %d2

/* ==================== Additional dos.library LVOs (NDK 3.2R4 FD) ==================== */
LVO1 lvo2_dos_devproc,       dos_DeviceProc,         %d1
LVO3 lvo2_dos_vfwritef,      dos_VFWritef,           %d1, %d2, %d3
LVO4 lvo2_dos_setvbuf,       dos_SetVBuf,            %d1, %d2, %d3, %d4
LVO5 lvo2_dos_exall,         dos_ExAll,              %d1, %d2, %d3, %d4, %d5
LVO3 lvo2_dos_chgmode,       dos_ChangeMode,         %d1, %d2, %d3
LVO0 lvo2_dos_getcontask,    dos_GetConsoleTask
LVO1 lvo2_dos_setcontask,    dos_SetConsoleTask,     %d1
LVO0 lvo2_dos_getfstask,     dos_GetFileSysTask
LVO1 lvo2_dos_setfstask,     dos_SetFileSysTask,     %d1
LVO2 lvo2_dos_getdevproc,    dos_GetDeviceProc,      %d1, %d2
LVO1 lvo2_dos_freedevproc,   dos_FreeDeviceProc,     %d1
LVO3 lvo2_dos_readitem,      dos_ReadItem,           %d1, %d2, %d3
LVO1 lvo2_dos_startnot,      dos_StartNotify,        %d1
LVO1 lvo2_dos_endnot,        dos_EndNotify,          %d1
LVO5 lvo2_dos_exallend,      dos_ExAllEnd,           %d1, %d2, %d3, %d4, %d5
LVO2 lvo2_dos_setowner,      dos_SetOwner,           %d1, %d2

/* ==================== Additional layers.library LVOs (NDK 3.2R4 FD) ==================== */
LVO8 lvo2_lay_cr_up,         CreateUpfrontLayer,     %a0, %a1, %d0, %d1, %d2, %d3, %d4, %a2
LVO8 lvo2_lay_cr_bh,         CreateBehindLayer,      %a0, %a1, %d0, %d1, %d2, %d3, %d4, %a2
LVO4 lvo2_lay_move,          MoveLayer,              %a0, %a1, %d0, %d1
LVO4 lvo2_lay_size,          SizeLayer,              %a0, %a1, %d0, %d1
LVO4 lvo2_lay_scroll,        ScrollLayer,            %a0, %a1, %d0, %d1
LVO1 lvo2_lay_begupd,        BeginUpdate,            %a0
LVO2 lvo2_lay_endupd,        EndUpdate,              %a0, %d0
LVO2 lvo2_lay_lock,          LockLayer,              %a0, %a1
LVO1 lvo2_lay_unlock,        UnlockLayer,            %a0
LVO1 lvo2_lay_lockall,       LockLayers,             %a0
LVO1 lvo2_lay_unlockall,     UnlockLayers,           %a0
LVO2 lvo2_lay_instclip,      InstallClipRegion,      %a0, %a1
LVO5 lvo2_lay_movesize,      MoveSizeLayer,          %a0, %d0, %d1, %d2, %d3

/* ==================== Additional icon.library LVOs (NDK 3.2R4 FD) ==================== */
LVO1 lvo2_icon_freefl,       FreeFreeList,           %a0
LVO3 lvo2_icon_addfl,        AddFreeList,            %a0, %a1, %a2
LVO2 lvo2_icon_bumprev,      BumpRevision,           %a0, %a1
LVO2 lvo2_icon_gettag,       GetIconTagList,         %a0, %a1
LVO3 lvo2_icon_puttag,       PutIconTagList,         %a0, %a1, %a2

/* ==================== OS 3.2 Complete utility.library LVOs ==================== */
LVO4 lvo2_util_vsnprintf,    Util_VSNPrintf,         %a0, %d0, %a1, %a2
LVO3 lvo2_util_strncpy,      Util_Strncpy,           %a1, %a0, %d0
LVO3 lvo2_util_strncat,      Util_Strncat,           %a1, %a0, %d0

.global lvo2_util_sdivmod64
lvo2_util_sdivmod64:
    movem.l %d2-%d7/%a0-%a6, -(%sp)
    subq.l  #4, %sp
    move.l  %sp, -(%sp)
    move.l  %d2, -(%sp)
    move.l  %d0, -(%sp)
    move.l  %d1, -(%sp)
    jsr     Util_SDivMod64
    lea     16(%sp), %sp
    move.l  (%sp)+, %d1
    movem.l (%sp)+, %d2-%d7/%a0-%a6
    rts

.global lvo2_util_udivmod64
lvo2_util_udivmod64:
    movem.l %d2-%d7/%a0-%a6, -(%sp)
    subq.l  #4, %sp
    move.l  %sp, -(%sp)
    move.l  %d2, -(%sp)
    move.l  %d0, -(%sp)
    move.l  %d1, -(%sp)
    jsr     Util_UDivMod64
    lea     16(%sp), %sp
    move.l  (%sp)+, %d1
    movem.l (%sp)+, %d2-%d7/%a0-%a6
    rts

/* ==================== OS 3.2 Complete exec.library LVOs ==================== */
.global lvo2_exec_supervisor
lvo2_exec_supervisor:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    clr.w   -(%sp)              /* format 0 + vector offset 0 */
    pea     .Lsup_ret(%pc)      /* return PC */
    move.w  %sr, -(%sp)         /* current SR (supervisor) */
    jmp     (%a5)
.Lsup_ret:
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo2_exec_setsr
lvo2_exec_setsr:
    move.l  %d2, -(%sp)
    move.w  %sr, %d2            /* old SR */
    move.l  %d2, -(%sp)
    and.w   %d1, %d0            /* newSR & mask */
    not.w   %d1                 /* ~mask */
    and.w   %d1, %d2            /* oldSR & ~mask */
    or.w    %d0, %d2            /* merged */
    ori.w   #0x2000, %d2        /* keep supervisor mode in clean-room ROM kernel */
    move.w  %d2, %sr
    move.l  (%sp)+, %d0         /* return old SR */
    andi.l  #0xFFFF, %d0
    move.l  (%sp)+, %d2
    rts

.global lvo2_exec_getcc
lvo2_exec_getcc:
    move.w  %sr, %d0
    andi.l  #0x001F, %d0
    rts

LVO2 lvo2_exec_initcode,     exec_init_code,         %d0, %d1
LVO1 lvo2_exec_alert,        exec_alert,             %d7
LVO1 lvo2_exec_debug,        exec_debug,             %d0
LVO0 lvo2_exec_superstate,   exec_super_state
LVO1 lvo2_exec_userstate,    exec_user_state,        %d0
LVO2 lvo2_exec_setintvec,    exec_set_int_vector,    %d0, %a1
LVO2 lvo2_exec_addintsrv,    exec_add_int_server,    %d0, %a1
LVO2 lvo2_exec_remintsrv,    exec_rem_int_server,    %d0, %a1
LVO1 lvo2_exec_cause,        exec_cause,             %a1
LVO2 lvo2_exec_setexcept,    exec_set_except,        %d0, %d1
LVO1 lvo2_exec_alloctrap,    exec_alloc_trap,        %d0
LVO1 lvo2_exec_freetrap,     exec_free_trap,         %d0
LVO2 lvo2_exec_procure,      exec_procure,           %a0, %a1
LVO2 lvo2_exec_vacate,       exec_vacate,            %a0, %a1
LVO0 lvo2_exec_sumkick,      exec_sum_kick_data
LVO5 lvo2_exec_addmemlist,   exec_add_mem_list,      %d0, %d1, %d2, %a0, %a1
LVO0 lvo2_exec_coldreboot,   exec_cold_reboot
LVO3 lvo2_exec_cachepre,     exec_cache_pre_dma,     %a0, %a1, %d0
LVO3 lvo2_exec_cachepost,    exec_cache_post_dma,    %a0, %a1, %d0
LVO1 lvo2_exec_addmemh,      exec_add_mem_handler,   %a1
LVO1 lvo2_exec_remmemh,      exec_rem_mem_handler,   %a1
LVO1 lvo2_exec_obtqvec,      exec_obtain_quick_vector,%a0

/* ==================== OS 3.2 Complete dos.library LVOs ==================== */
LVO7 lvo2_dos_dopkt,         dos_DoPkt,              %d1, %d2, %d3, %d4, %d5, %d6, %d7
LVO3 lvo2_dos_sendpkt,       dos_SendPkt,            %d1, %d2, %d3
LVO0 lvo2_dos_waitpkt,       dos_WaitPkt
LVO3 lvo2_dos_replypkt,      dos_ReplyPkt,           %d1, %d2, %d3
LVO2 lvo2_dos_abortpkt,      dos_AbortPkt,           %d1, %d2
LVO5 lvo2_dos_lockrec,       dos_LockRecord,         %d1, %d2, %d3, %d4, %d5
LVO2 lvo2_dos_lockrecs,      dos_LockRecords,        %d1, %d2
LVO3 lvo2_dos_unlockrec,     dos_UnLockRecord,       %d1, %d2, %d3
LVO1 lvo2_dos_unlockrecs,    dos_UnLockRecords,      %d1
LVO1 lvo2_dos_remdose,       dos_RemDosEntry,        %d1
LVO1 lvo2_dos_adddose,       dos_AddDosEntry,        %d1
LVO3 lvo2_dos_format,        dos_Format,             %d1, %d2, %d3
LVO4 lvo2_dos_intloadseg,    dos_InternalLoadSeg,    %d0, %a0, %a1, %a2
LVO2 lvo2_dos_intunloadseg,  dos_InternalUnLoadSeg,  %d1, %a1
LVO3 lvo2_dos_addseg,        dos_AddSegment,         %d1, %d2, %d3
LVO3 lvo2_dos_findseg,       dos_FindSegment,        %d1, %d2, %d3
LVO1 lvo2_dos_remseg,        dos_RemSegment,         %d1
LVO1 lvo2_dos_cliinitnew,    dos_CliInitNewcli,      %a0
LVO1 lvo2_dos_cliinitrun,    dos_CliInitRun,         %a0
LVO1 lvo2_dos_volreqhook,    dos_VolumeRequestHook,  %d1
LVO2 lvo2_dos_doshellmeth,   dos_DoShellMethodTagList,%d0, %a0
LVO2 lvo2_dos_scanstack,     dos_ScanStackToken,     %d1, %d2

/* ==================== OS 3.2 Complete graphics.library LVOs ==================== */
LVO2  lvo2_gfx_addbob,       AddBob,                 %a0, %a1
LVO2  lvo2_gfx_addvsprite,   AddVSprite,             %a0, %a1
LVO1  lvo2_gfx_docollision,  DoCollision,            %a1
LVO2  lvo2_gfx_drawglist,    DrawGList,              %a1, %a0
LVO3  lvo2_gfx_initgels,     InitGels,               %a0, %a1, %a2
LVO1  lvo2_gfx_initmasks,    InitMasks,              %a0
LVO3  lvo2_gfx_remibob,      RemIBob,                %a0, %a1, %a2
LVO1  lvo2_gfx_remvsprite,   RemVSprite,             %a0
LVO3  lvo2_gfx_setcoll,      SetCollision,           %d0, %a0, %a1
LVO1  lvo2_gfx_sortglist,    SortGList,              %a1
LVO3  lvo2_gfx_addanimob,    AddAnimOb,              %a0, %a1, %a2
LVO2  lvo2_gfx_animate,      Animate,                %a0, %a1
LVO3  lvo2_gfx_getgbuff,     GetGBuffers,            %a0, %a1, %d0
LVO1  lvo2_gfx_initgmasks,   InitGMasks,             %a0
LVO5  lvo2_gfx_areaell,      AreaEllipse,            %a1, %d0, %d1, %d2, %d3
LVO1  lvo2_gfx_initvport,    InitVPort,              %a0
LVO1  lvo2_gfx_mrgcop,       MrgCop,                 %a1
LVO2  lvo2_gfx_makevport,    MakeVPort,              %a0, %a1
LVO1  lvo2_gfx_loadview,     LoadView,               %a1
LVO1  lvo2_gfx_qblit,        QBlit,                  %a1
LVO1  lvo2_gfx_qbsblit,      QBSBlit,                %a1
LVO4  lvo2_gfx_flood,        Flood,                  %a1, %d2, %d0, %d1
LVO1  lvo2_gfx_initview,     InitView,               %a1
LVO1  lvo2_gfx_cbump,        CBump,                  %a1
LVO3  lvo2_gfx_cmove,        CMove,                  %a1, %d0, %d1
LVO3  lvo2_gfx_cwait,        CWait,                  %a1, %d0, %d1
LVO0  lvo2_gfx_vbeampos,     VBeamPos
LVO2  lvo2_gfx_getsprite,    GetSprite,              %a0, %d0
LVO1  lvo2_gfx_freesprite,   FreeSprite,             %d0
LVO3  lvo2_gfx_chgsprite,    ChangeSprite,           %a0, %a1, %a2
LVO4  lvo2_gfx_movsprite,    MoveSprite,             %a0, %a1, %d0, %d1
LVO1  lvo2_gfx_syncsbm,      SyncSBitMap,            %a0
LVO1  lvo2_gfx_copysbm,      CopySBitMap,            %a0
LVO3  lvo2_gfx_inittmpras,   InitTmpRas,             %a0, %a1, %d0
LVO2  lvo2_gfx_askfont,      AskFont,                %a1, %a0
LVO1  lvo2_gfx_freevpcl,     FreeVPortCopLists,      %a0
LVO1  lvo2_gfx_freecopl,     FreeCopList,            %a0
LVO2  lvo2_gfx_xorrectrgn,   XorRectRegion,          %a0, %a1
LVO1  lvo2_gfx_freecprl,     FreeCprList,            %a0
LVO1  lvo2_gfx_scrollvp,     ScrollVPort,            %a0
LVO2  lvo2_gfx_ucopinit,     UCopperListInit,        %a0, %d0
LVO3  lvo2_gfx_freegbuff,    FreeGBuffers,           %a0, %a1, %d0
LVO2  lvo2_gfx_orrgnrgn,     OrRegionRegion,         %a0, %a1
LVO2  lvo2_gfx_xorrgnrgn,    XorRegionRegion,        %a0, %a1
LVO2  lvo2_gfx_andrgnrgn,    AndRegionRegion,        %a0, %a1
LVO10 lvo2_gfx_bltmaskrp,    BltMaskBitMapRastPort,  %a0, %d0, %d1, %a1, %d2, %d3, %d4, %d5, %d6, %a2
LVO1  lvo2_gfx_attlocklrom,  AttemptLockLayerRom,    %a5
LVO1  lvo2_gfx_gfxnew,       GfxNew,                 %d0
LVO1  lvo2_gfx_gfxfree,      GfxFree,                %a0
LVO2  lvo2_gfx_gfxassoc,     GfxAssociate,           %a0, %a1
LVO1  lvo2_gfx_bmscale,      BitMapScale,            %a0
LVO3  lvo2_gfx_scalerdiv,    ScalerDiv,              %d0, %d1, %d2
LVO1  lvo2_gfx_gfxlookup,    GfxLookUp,              %a0
LVO2  lvo2_gfx_vidctrl,      VideoControl,           %a0, %a1
LVO3  lvo2_gfx_weightam,     WeighTAMatch,           %a0, %a1, %a2
LVO2  lvo2_gfx_calcivg,      CalcIVG,                %a0, %a1
LVO2  lvo2_gfx_attpalex,     AttachPalExtra,         %a0, %a1
LVO1  lvo2_gfx_setchiprev,   SetChipRev,             %d0
LVO2  lvo2_gfx_getextspr,    GetExtSpriteA,          %a2, %a1
LVO3  lvo2_gfx_coercemode,   CoerceMode,             %a0, %d0, %d1
LVO3  lvo2_gfx_chgvpbm,      ChangeVPBitMap,         %a0, %a1, %a2
LVO1  lvo2_gfx_allocdbuf,    AllocDBufInfo,          %a0
LVO1  lvo2_gfx_freedbuf,     FreeDBufInfo,           %a1
LVO2  lvo2_gfx_setolpen,     SetOutlinePen,          %a0, %d0
LVO2  lvo2_gfx_setwritemsk,  SetWriteMask,           %a0, %d0
LVO2  lvo2_gfx_setmaxpen,    SetMaxPen,              %a0, %d0
LVO5  lvo2_gfx_setrgb32cm,   SetRGB32CM,             %a0, %d0, %d1, %d2, %d3
LVO7  lvo2_gfx_scrollrpbf,   ScrollRasterBF,         %a1, %d0, %d1, %d2, %d3, %d4, %d5
LVO5  lvo2_gfx_findcolor,    FindColor,              %a3, %d1, %d2, %d3, %d4
LVO2  lvo2_gfx_allocsprdata, AllocSpriteDataA,       %a2, %a1
LVO4  lvo2_gfx_chgextspr,    ChangeExtSpriteA,       %a0, %a1, %a2, %a3
LVO1  lvo2_gfx_freesprdata,  FreeSpriteData,         %a2
LVO2  lvo2_gfx_setrpattrs,   SetRPAttrsA,            %a0, %a1
LVO2  lvo2_gfx_getrpattrs,   GetRPAttrsA,            %a0, %a1

/* ==================== OS 3.2 Complete layers.library LVOs ==================== */
LVO1 lvo2_lay_init,          InitLayers,             %a0
LVO2 lvo2_lay_swapbits,      SwapBitsRastPortClipRect,%a0, %a1
LVO1 lvo2_lay_fatten,        FattenLayerInfo,        %a0
LVO1 lvo2_lay_thin,          ThinLayerInfo,          %a0
LVO2 lvo2_lay_moveinfront,   MoveLayerInFrontOf,     %a0, %a1
LVO9 lvo2_lay_cruphook,      CreateUpfrontHookLayer, %a0, %a1, %d0, %d1, %d2, %d3, %d4, %a3, %a2
LVO9 lvo2_lay_crbhhook,      CreateBehindHookLayer,  %a0, %a1, %d0, %d1, %d2, %d3, %d4, %a3, %a2
LVO2 lvo2_lay_insthook,      InstallLayerHook,       %a0, %a1
LVO2 lvo2_lay_instlihook,    InstallLayerInfoHook,   %a0, %a1
LVO3 lvo2_lay_sortcr,        SortLayerCR,            %a0, %d0, %d1
LVO3 lvo2_lay_dohookcr,      DoHookClipRects,        %a0, %a1, %a2
LVO1 lvo2_lay_occluded,      LayerOccluded,          %a0
LVO1 lvo2_lay_hide,          HideLayer,              %a0
LVO2 lvo2_lay_show,          ShowLayer,              %a0, %a1
LVO2 lvo2_lay_setbounds,     SetLayerInfoBounds,     %a0, %a1

/* ==================== OS 3.2 Complete intuition.library LVOs ==================== */
LVO0 lvo2_int_openint,       OpenIntuition
LVO1 lvo2_int_intuition,     Intuition_Feed,         %a0
LVO1 lvo2_int_clrdmreq,      ClearDMRequest,         %a0
LVO3 lvo2_int_dispalert,     DisplayAlert,           %d0, %a0, %d1
LVO2 lvo2_int_endreq,        EndRequest,             %a0, %a1
LVO2 lvo2_int_getdefprefs,   GetDefPrefs,            %a0, %d0
LVO2 lvo2_int_getprefs,      GetPrefs,               %a0, %d0
LVO1 lvo2_int_initreq,       InitRequester,          %a0
LVO3 lvo2_int_movescr,       MoveScreen,             %a0, %d0, %d1
LVO2 lvo2_int_request,       Request,                %a0, %a1
LVO2 lvo2_int_setdmreq,      SetDMRequest,           %a0, %a1
LVO3 lvo2_int_setprefs,      SetPrefs,               %a0, %d0, %d1
LVO7 lvo2_int_buildsysreq,   BuildSysRequest,        %a0, %a1, %a2, %a3, %d0, %d1, %d2
LVO1 lvo2_int_freesysreq,    FreeSysRequest,         %a0
LVO1 lvo2_int_makescr,       MakeScreen,             %a0
LVO0 lvo2_int_remakedisp,    RemakeDisplay
LVO0 lvo2_int_rethinkdisp,   RethinkDisplay
LVO1 lvo2_int_alohawb,       AlohaWorkbench,         %a0
LVO3 lvo2_int_queryoscan,    QueryOverscan,          %a0, %a1, %d0
LVO2 lvo2_int_movwinfront,   MoveWindowInFrontOf,    %a0, %a1
LVO1 lvo2_int_setedithook,   SetEditHook,            %a0
LVO2 lvo2_int_setmouseq,     SetMouseQueue,          %a0, %d0
LVO0 lvo2_int_lockpublist,   LockPubScreenList
LVO0 lvo2_int_unlkpublist,   UnlockPubScreenList
LVO2 lvo2_int_nextpubscr,    NextPubScreen,          %a0, %a1
LVO1 lvo2_int_setdefpub,     SetDefaultPubScreen,    %a0
LVO1 lvo2_int_setpubmodes,   SetPubScreenModes,      %d0
LVO2 lvo2_int_pubscrstat,    PubScreenStatus,        %a0, %d0
LVO1 lvo2_int_obtgirp,       ObtainGIRPort,          %a0
LVO1 lvo2_int_relgirp,       ReleaseGIRPort,         %a0
LVO3 lvo2_int_gadmouse,      GadgetMouse,            %a0, %a1, %a2
LVO2 lvo2_int_ptinimage,     PointInImage,           %d0, %a0
LVO4 lvo2_int_eraseimage,    EraseImage,             %a0, %a1, %d0, %d1
LVO3 lvo2_int_allocscrbuf,   AllocScreenBuffer,      %a0, %a1, %d0
LVO2 lvo2_int_freescrbuf,    FreeScreenBuffer,       %a0, %a1
LVO2 lvo2_int_chgscrbuf,     ChangeScreenBuffer,     %a0, %a1
LVO3 lvo2_int_scrdepth,      ScreenDepth,            %a0, %d0, %a1
LVO6 lvo2_int_scrpos,        ScreenPosition,         %a0, %d0, %d1, %d2, %d3, %d4
LVO7 lvo2_int_scrollwinr,    ScrollWindowRaster,     %a1, %d0, %d1, %d2, %d3, %d4, %d5
LVO2 lvo2_int_lendmenus,     LendMenus,              %a0, %a1
LVO4 lvo2_int_timedalert,    TimedDisplayAlert,      %d0, %a0, %d1, %a1
LVO2 lvo2_int_helpctrl,      HelpControl,            %a0, %d0
LVO2 lvo2_int_showwin,       ShowWindow_v46,         %a0, %a1
LVO1 lvo2_int_hidewin,       HideWindow,             %a0
LVO2 lvo2_int_intctrl,       IntuitionControlA,      %a0, %a1

/* ==================== Remaining OS 3.2 Libraries / Devices / Resources ==================== */
/* amigaguide */
LVO3 lvo2_ag_setctx,         SetAmigaGuideContextA,  %a0, %d0, %d1
LVO2 lvo2_ag_sendctx,        SendAmigaGuideContextA, %a0, %d0
LVO2 lvo2_ag_setattrs,       SetAmigaGuideAttrsA,    %a0, %a1
LVO3 lvo2_ag_getattr,        GetAmigaGuideAttr,      %d0, %a0, %a1
LVO2 lvo2_ag_loadxref,       LoadXRef,               %a0, %a1
LVO0 lvo2_ag_expungexref,    ExpungeXRef
LVO3 lvo2_ag_addhost,        AddAmigaGuideHostA,     %a0, %d0, %a1
LVO2 lvo2_ag_remhost,        RemoveAmigaGuideHostA,  %a0, %a1

/* asl */
LVO1 lvo2_asl_abort,         AbortAslRequest,        %a0
LVO1 lvo2_asl_activate,      ActivateAslRequest,     %a0

/* commodities */
LVO1 lvo2_cx_objerr,         CxObjError,             %a0
LVO1 lvo2_cx_clrobjerr,      ClearCxObjError,        %a0
LVO2 lvo2_cx_setpri,         SetCxObjPri,            %a0, %d0
LVO2 lvo2_cx_enq,            EnqueueCxObj,           %a0, %a1
LVO3 lvo2_cx_ins,            InsertCxObj,            %a0, %a1, %a2
LVO2 lvo2_cx_setxlate,       SetTranslate,           %a0, %a1
LVO1 lvo2_cx_msgtype,        CxMsgType,              %a0
LVO1 lvo2_cx_msgdata,        CxMsgData,              %a0
LVO1 lvo2_cx_msgid,          CxMsgID,                %a0
LVO3 lvo2_cx_divert,         DivertCxMsg,            %a0, %a1, %a2
LVO2 lvo2_cx_route,          RouteCxMsg,             %a0, %a1
LVO1 lvo2_cx_disposemsg,     DisposeCxMsg,           %a0
LVO3 lvo2_cx_invkeymap,      InvertKeyMap,           %d0, %a0, %a1
LVO1 lvo2_cx_addievents,     AddIEvents,             %a0
LVO1 lvo2_cx_copybrokers,    CopyBrokerList,         %a0
LVO1 lvo2_cx_freebrokers,    FreeBrokerList,         %a0
LVO2 lvo2_cx_brokercmd,      BrokerCommand,          %a0, %d0

/* datatypes + dtclass */
LVO2 lvo2_dt_asynclayout,    DoAsyncLayout,          %a0, %a1
LVO1 lvo2_dt_getmethods,     GetDTMethods,           %a0
LVO1 lvo2_dt_gettrigmeth,    GetDTTriggerMethods,    %a0
LVO4 lvo2_dt_print,          PrintDTObjectA,         %a0, %a1, %a2, %a3
LVO1 lvo2_dt_getstr,         GetDTString,            %d0
LVO2 lvo2_dt_findmeth,       FindMethod,             %a0, %a1
LVO3 lvo2_dt_findtrig,       FindTriggerMethod,      %a0, %a1, %d0
LVO3 lvo2_dt_copymeth,       CopyDTMethods,          %a0, %a1, %a2
LVO3 lvo2_dt_copytrig,       CopyDTTriggerMethods,   %a0, %a1, %a2
LVO1 lvo2_dt_freemeth,       FreeDTMethods,          %a0
LVO1 lvo2_dt_trigflags,      GetDTTriggerMethodDataFlags,%d0
LVO7 lvo2_dt_save,           SaveDTObjectA,          %a0, %a1, %a2, %a3, %d0, %d1, %a4
LVO1 lvo2_dt_startdrag,      StartDragSelect,        %a0
LVO0 lvo2_dtc_obtain,        DTClass_ObtainEngine

/* diskfont + gadtools */
LVO3 lvo2_df_writehdr,       WriteDiskFontHeaderA,   %a0, %a1, %a2
LVO3 lvo2_gt_setdesfont,     SetDesignFontA,         %a0, %a1, %a2
LVO2 lvo2_gt_scalegad,       ScaleGadgetRectA,       %a0, %a1

/* icon */
LVO3 lvo2_icon_freealloc,    Icon_FreeAlloc,         %a0, %a1, %a2
LVO2 lvo2_icon_freefree,     Icon_FreeFree,          %a0, %a1
LVO7 lvo2_icon_drawstate,    DrawIconStateA,         %a0, %a1, %a2, %d0, %d1, %d2, %a3
LVO5 lvo2_icon_getrect,      GetIconRectangleA,      %a0, %a1, %a2, %a3, %a4
LVO3 lvo2_icon_layout,       LayoutIconA,            %a0, %a1, %a2
LVO1 lvo2_icon_chselcol,     ChangeToSelectedIconColor,%a0
LVO3 lvo2_icon_bumprevlen,   BumpRevisionLength,     %a0, %a1, %d0

/* iffparse */
LVO6 lvo2_iff_entryh,        EntryHandler,           %a0, %d0, %d1, %d2, %a1, %a2
LVO6 lvo2_iff_exith,         ExitHandler,            %a0, %d0, %d1, %d2, %a1, %a2
LVO3 lvo2_iff_stoponexit,    StopOnExit,             %a0, %d0, %d1
LVO1 lvo2_iff_findpropctx,   FindPropContext,        %a0
LVO4 lvo2_iff_alloclocal,    AllocLocalItem,         %d0, %d1, %d2, %d3
LVO1 lvo2_iff_localdata,     LocalItemData,          %a0
LVO2 lvo2_iff_setpurge,      SetLocalItemPurge,      %a0, %a1
LVO1 lvo2_iff_freelocal,     FreeLocalItem,          %a0
LVO4 lvo2_iff_findlocal,     FindLocalItem,          %a0, %d0, %d1, %d2
LVO3 lvo2_iff_storelocal,    StoreLocalItem,         %a0, %a1, %d0
LVO3 lvo2_iff_storeinctx,    StoreItemInContext,     %a0, %a1, %a2

/* locale */
LVO4 lvo2_loc_fmtstr,        Loc_FormatString,       %a0, %a1, %a2, %a3
LVO4 lvo2_loc_parsedate,     Loc_ParseDate,          %a0, %a1, %a2, %a3
LVO5 lvo2_loc_strconv,       Loc_StrConvert,         %a0, %a1, %a2, %d0, %d1

/* workbench */
LVO4 lvo2_wb_adddz,          AddAppWindowDropZoneA,  %a0, %d0, %d1, %a1
LVO2 lvo2_wb_remdz,          RemoveAppWindowDropZone,%a0, %a1
LVO3 lvo2_wb_chgsel,         ChangeWorkbenchSelectionA,%a0, %a1, %a2
LVO2 lvo2_wb_makevis,        MakeWorkbenchObjectVisibleA,%a0, %a1
LVO4 lvo2_wb_whichobj,       WhichWorkbenchObjectA,  %a0, %d0, %d1, %a1

/* rexxsyslib v45/v47 */
LVO1 lvo2_rxs_crhost,        CreateRexxHostPort,     %a0
LVO1 lvo2_rxs_delhost,       DeleteRexxHostPort,     %a0
LVO3 lvo2_rxs_getvar,        GetRexxVarFromMsg,      %a0, %a2, %a1
LVO3 lvo2_rxs_setvar,        SetRexxVarFromMsg,      %a0, %a2, %a1
LVO5 lvo2_rxs_launch,        LaunchRexxScript,       %a0, %a1, %a2, %d1, %d2
LVO1 lvo2_rxs_freemsg,       FreeRexxMsg_v45,        %a0
LVO4 lvo2_rxs_getbuf,        GetRexxBufferFromMsg,   %a0, %a2, %a1, %d0

/* expansion */
LVO4 lvo2_exp_addboot,       exp_AddBootNode,        %d0, %d1, %a0, %a1
LVO1 lvo2_exp_allocbm,       exp_AllocBoardMem,      %d0
LVO2 lvo2_exp_allocexp,      exp_AllocExpansionMem,  %d0, %d1
LVO2 lvo2_exp_cfgboard,      exp_ConfigBoard,        %a0, %a1
LVO1 lvo2_exp_cfgchain,      exp_ConfigChain,        %a0
LVO2 lvo2_exp_freebm,        exp_FreeBoardMem,       %d0, %d1
LVO2 lvo2_exp_freeexp,       exp_FreeExpansionMem,   %d0, %d1
LVO2 lvo2_exp_rdbyte,        exp_ReadExpansionByte,  %a0, %d0
LVO2 lvo2_exp_rdrom,         exp_ReadExpansionRom,   %a0, %a1
LVO1 lvo2_exp_remcd,         exp_RemConfigDev,       %a0
LVO3 lvo2_exp_wrbyte,        exp_WriteExpansionByte, %a0, %d0, %d1
LVO0 lvo2_exp_obtbind,       exp_ObtainConfigBinding
LVO0 lvo2_exp_relbind,       exp_ReleaseConfigBinding

/* lowlevel */
LVO2 lvo2_ll_addkbint,       ll_AddKBInt,            %a0, %a1
LVO1 lvo2_ll_remkbint,       ll_RemKBInt,            %a1
LVO2 lvo2_ll_addtmrint,      ll_AddTimerInt,         %a0, %a1
LVO1 lvo2_ll_remtmrint,      ll_RemTimerInt,         %a1
LVO1 lvo2_ll_stoptmrint,     ll_StopTimerInt,        %a1
LVO3 lvo2_ll_strttmrint,     ll_StartTimerInt,       %a1, %d0, %d1
LVO2 lvo2_ll_addvbint,       ll_AddVBlankInt,        %a0, %a1
LVO1 lvo2_ll_remvbint,       ll_RemVBlankInt,        %a1
LVO2 lvo2_ll_setjoyattrs,    ll_SetJoyPortAttrsA,    %d0, %a1

/* nonvolatile + realtime + console + ramdrive */
LVO2 lvo2_nv_getlist,        nv_GetNVList,           %a0, %d1
LVO4 lvo2_nv_setprot,        nv_SetNVProtection,     %a0, %a1, %d2, %d1
LVO3 lvo2_rt_extsync,        rt_ExternalSync,        %a0, %d0, %d1
LVO2 lvo2_con_cdinh,         con_CDInputHandler,     %a0, %a1
LVO0 lvo2_rd_killrad0,       ramdrive_KillRAD0
LVO1 lvo2_rd_killrad,        ramdrive_KillRAD,       %d0

/* card.resource */
LVO1 lvo2_crd_begacc,        card_BeginCardAccess,   %a1
LVO1 lvo2_crd_endacc,        card_EndCardAccess,     %a1
LVO0 lvo2_crd_rdstat,        card_ReadCardStatus
LVO2 lvo2_crd_rstrem,        card_CardResetRemove,   %a1, %d0
LVO2 lvo2_crd_miscctrl,      card_CardMiscControl,   %a1, %d1
LVO2 lvo2_crd_accspeed,      card_CardAccessSpeed,   %a1, %d0
LVO2 lvo2_crd_progv,         card_CardProgramVoltage,%a1, %d0
LVO1 lvo2_crd_rstcard,       card_CardResetCard,     %a1
LVO4 lvo2_crd_copytuple,     card_CopyTuple,         %a1, %a0, %d1, %d0
LVO2 lvo2_crd_devtuple,      card_DeviceTuple,       %a0, %a1
LVO0 lvo2_crd_forcechg,      card_CardForceChange
LVO0 lvo2_crd_chgcnt,        card_CardChangeCount
LVO0 lvo2_crd_iface,         card_CardInterface

/* trackfile.device v2.4 */
LVO2 lvo2_tf_start,          TFStartUnitTagList,     %d0, %a0
LVO2 lvo2_tf_stop,           TFStopUnitTagList,      %d0, %a0
LVO2 lvo2_tf_insert,         TFInsertMediaTagList,   %d0, %a0
LVO2 lvo2_tf_eject,          TFEjectMediaTagList,    %d0, %a0
LVO1 lvo2_tf_getdata,        TFGetUnitData,          %d0
LVO1 lvo2_tf_freedata,       TFFreeUnitData,         %a0
LVO2 lvo2_tf_chgunit,        TFChangeUnitTagList,    %d0, %a0
LVO1 lvo2_tf_examsize,       TFExamineFileSize,      %d0

/* Additional ReAction & BOOPSI Classes */
LVO0 lvo2_rx_datebrowser,    rx_get_datebrowser
LVO3 lvo2_db_weekday,        JulianWeekDay,          %d0, %d1, %d2
LVO2 lvo2_db_monthdays,      JulianMonthDays,        %d0, %d1
LVO1 lvo2_db_leapyear,       JulianLeapYear,         %d0
LVO0 lvo2_rx_virtual,        rx_get_virtual
LVO4 lvo2_vt_refresh,        RefreshVirtualGadget,   %a0, %a1, %a2, %a3
LVO5 lvo2_vt_rethink,        RethinkVirtualSize,     %a0, %a1, %a2, %a3, %d0
LVO0 lvo2_rx_drawlist,       rx_get_drawlist
LVO0 lvo2_rx_getcolor,       rx_get_getcolor
LVO0 lvo2_rx_palette,        rx_get_palette
LVO0 lvo2_rx_sketchboard,    rx_get_sketchboard
LVO0 lvo2_rx_page,           PAGE_GetClass
LVO0 lvo2_rx_colorwheel,     rx_get_colorwheel
LVO0 lvo2_rx_gradslider,     rx_get_gradientslider
LVO0 lvo2_rx_tapedeck,       rx_get_tapedeck
LVO0 lvo2_rx_tabs,           rx_get_tabs
LVO0 lvo2_rx_listview,       rx_get_listview
LVO0 lvo2_rx_led,            rx_get_led

/* MuManual 680x0 / 68040 / 68060 / mmu.library */
LVO0 lvo2_cpu_cputype,       MC680x0_CPUType
LVO0 lvo2_cpu_fputype,       MC680x0_FPUType
LVO0 lvo2_cpu_mmutype,       MC680x0_MMUType
LVO2 lvo2_cpu_setfpue,       MC680x0_SetFPUExceptions,%d0, %d1
LVO2 lvo2_cpu_fpuctrl,       MC68060_FPUControl,     %d0, %d1
LVO3 lvo2_mmu_allocaligned,  MMU_AllocAligned,       %d0, %d1, %a0
LVO1 lvo2_mmu_getmap,        MMU_GetMapping,         %a0
LVO2 lvo2_mmu_relmap,        MMU_ReleaseMapping,     %a0, %a1
LVO1 lvo2_mmu_getpgsz,       MMU_GetPageSize,        %a0
LVO0 lvo2_mmu_gettype,       MMU_GetMMUType
LVO1 lvo2_mmu_lockctx,       MMU_LockContext,        %a0
LVO1 lvo2_mmu_unlkctx,       MMU_UnlockContext,      %a0
LVO6 lvo2_mmu_setprops,      MMU_SetPropertiesA,     %a0, %d1, %d2, %a1, %d0, %a2
LVO3 lvo2_mmu_getprops,      MMU_GetPropertiesA,     %a0, %a1, %a2
LVO1 lvo2_mmu_rebuild,       MMU_RebuildTree,        %a0
LVO1 lvo2_mmu_crctx,         MMU_CreateContextA,     %a0
LVO1 lvo2_mmu_delctx,        MMU_DeleteContext,      %a0
LVO2 lvo2_mmu_allocline,     MMU_AllocLineVec,       %d0, %d1
LVO2 lvo2_mmu_physloc,       MMU_PhysicalPageLocation,%a0, %a1
LVO1 lvo2_mmu_superctx,      MMU_SuperContext,       %a0
LVO0 lvo2_mmu_defctx,        MMU_DefaultContext
LVO1 lvo2_mmu_curctx,        MMU_CurrentContext,     %a1

/* Roadshow v4 / AmiTCP 4.3 / MiamiDX bsdsocket.library extensions (-144..-822) */
LVO4 lvo3_bsd_obtain,        bsd_obtain_socket,          %d0, %d1, %d2, %d3
LVO2 lvo3_bsd_release,       bsd_release_socket,         %d0, %d1
LVO2 lvo3_bsd_relcopy,       bsd_release_copy_of_socket, %d0, %d1
LVO1 lvo3_bsd_lnaof,         bsd_inet_lnaof,             %d0
LVO1 lvo3_bsd_netof,         bsd_inet_netof,             %d0
LVO2 lvo3_bsd_makeaddr,      bsd_inet_makeaddr,          %d0, %d1
LVO1 lvo3_bsd_inetnet,       bsd_inet_network,           %a0
LVO3 lvo3_bsd_ghba,          bsd_gethostbyaddr,          %a0, %d0, %d1
LVO1 lvo3_bsd_gnbyname,      bsd_getnetbyname,           %a0
LVO2 lvo3_bsd_gnbyaddr,      bsd_getnetbyaddr,           %d0, %d1
LVO2 lvo3_bsd_gsbyname,      bsd_getservbyname,          %a0, %a1
LVO2 lvo3_bsd_gsbyport,      bsd_getservbyport,          %d0, %a0
LVO1 lvo3_bsd_gpbyname,      bsd_getprotobyname,         %a0
LVO1 lvo3_bsd_gpbynum,       bsd_getprotobynumber,       %d0
LVO3 lvo3_bsd_vsyslog,       bsd_vsyslog,                %d0, %a0, %a1
LVO2 lvo3_bsd_dup2,          bsd_dup2_socket,            %d0, %d1
LVO3 lvo3_bsd_sendmsg,       bsd_sendmsg,                %d0, %a0, %d1
LVO3 lvo3_bsd_recvmsg,       bsd_recvmsg,                %d0, %a0, %d1
LVO1 lvo3_bsd_getevents,     bsd_get_socket_events,      %a0
LVO1 lvo3_bsd_bpf_open,      bsd_bpf_open,               %d0
LVO1 lvo3_bsd_bpf_close,     bsd_bpf_close,              %d0
LVO3 lvo3_bsd_bpf_read,      bsd_bpf_read,               %d0, %a0, %d1
LVO3 lvo3_bsd_bpf_write,     bsd_bpf_write,              %d0, %a0, %d1
LVO2 lvo3_bsd_bpf_nmask,     bsd_bpf_set_notify_mask,    %d1, %d0
LVO2 lvo3_bsd_bpf_imask,     bsd_bpf_set_interrupt_mask, %d0, %d1
LVO3 lvo3_bsd_bpf_ioctl,     bsd_bpf_ioctl,              %d0, %d1, %a0
LVO1 lvo3_bsd_bpf_wait,      bsd_bpf_data_waiting,       %d0
LVO1 lvo3_bsd_addroute,      bsd_add_route_tag_list,     %a0
LVO1 lvo3_bsd_delroute,      bsd_delete_route_tag_list,  %a0
LVO1 lvo3_bsd_chgroute,      bsd_change_route_tag_list,  %a0
LVO1 lvo3_bsd_freeroute,     bsd_free_route_info,        %a0
LVO2 lvo3_bsd_getroute,      bsd_get_route_info,         %d0, %d1
LVO4 lvo3_bsd_addif,         bsd_add_interface_tag_list, %a0, %a1, %d0, %a2
LVO2 lvo3_bsd_cfgif,         bsd_configure_interface_tag_list, %a0, %a1
LVO1 lvo3_bsd_reliflist,     bsd_release_interface_list, %a0
LVO0 lvo3_bsd_obtiflist,     bsd_obtain_interface_list
LVO2 lvo3_bsd_qryif,         bsd_query_interface_tag_list, %a0, %a1
LVO5 lvo3_bsd_craam,         bsd_create_addr_alloc_message_a, %d0, %d1, %a0, %a1, %a2
LVO1 lvo3_bsd_delaam,        bsd_delete_addr_alloc_message, %a0
LVO1 lvo3_bsd_begincfg,      bsd_begin_interface_config, %a0
LVO1 lvo3_bsd_abortcfg,      bsd_abort_interface_config, %a0
LVO3 lvo3_bsd_addmon,        bsd_add_net_monitor_hook_tag_list, %d0, %a0, %a1
LVO1 lvo3_bsd_remmon,        bsd_remove_net_monitor_hook,%a0
LVO4 lvo3_bsd_getstats,      bsd_get_network_statistics, %d0, %d1, %a0, %d2
LVO1 lvo3_bsd_adddns,        bsd_add_dns,                %a0
LVO1 lvo3_bsd_remdns,        bsd_remove_dns,             %a0
LVO1 lvo3_bsd_reldnslist,    bsd_release_dns_list,       %a0
LVO0 lvo3_bsd_obtdnslist,    bsd_obtain_dns_list
LVO1 lvo3_bsd_setnetent,     bsd_setnetent,              %d0
LVO0 lvo3_bsd_endnetent,     bsd_endnetent
LVO0 lvo3_bsd_getnetent,     bsd_getnetent
LVO1 lvo3_bsd_setprotoent,   bsd_setprotoent,            %d0
LVO0 lvo3_bsd_endprotoent,   bsd_endprotoent
LVO0 lvo3_bsd_getprotoent,   bsd_getprotoent
LVO1 lvo3_bsd_setservent,    bsd_setservent,             %d0
LVO0 lvo3_bsd_endservent,    bsd_endservent
LVO0 lvo3_bsd_getservent,    bsd_getservent
LVO2 lvo3_bsd_inet_aton,     bsd_inet_aton,              %a0, %a1
LVO4 lvo3_bsd_inet_ntop,     bsd_inet_ntop,              %d0, %a0, %a1, %d1
LVO3 lvo3_bsd_inet_pton,     bsd_inet_pton,              %d0, %a0, %a1
LVO1 lvo3_bsd_inlocal,       bsd_in_local_addr,          %d0
LVO1 lvo3_bsd_incanfwd,      bsd_in_can_forward,         %d0
LVO3 lvo3_bsd_m_copym,       bsd_mbuf_copym,             %a0, %d0, %d1
LVO4 lvo3_bsd_m_copyback,    bsd_mbuf_copyback,          %a0, %d0, %d1, %a1
LVO4 lvo3_bsd_m_copydata,    bsd_mbuf_copydata,          %a0, %d0, %d1, %a1
LVO1 lvo3_bsd_m_free,        bsd_mbuf_free,              %a0
LVO1 lvo3_bsd_m_freem,       bsd_mbuf_freem,             %a0
LVO0 lvo3_bsd_m_get,         bsd_mbuf_get
LVO0 lvo3_bsd_m_gethdr,      bsd_mbuf_gethdr
LVO2 lvo3_bsd_m_prepend,     bsd_mbuf_prepend,           %a0, %d0
LVO2 lvo3_bsd_m_cat,         bsd_mbuf_cat,               %a0, %a1
LVO2 lvo3_bsd_m_adj,         bsd_mbuf_adj,               %a0, %d0
LVO2 lvo3_bsd_m_pullup,      bsd_mbuf_pullup,            %a0, %d0
LVO1 lvo3_bsd_procissrv,     bsd_process_is_server,      %a0
LVO0 lvo3_bsd_obtsrvsock,    bsd_obtain_server_socket
LVO2 lvo3_bsd_getdefdom,     bsd_get_default_domain_name,%a0, %d0
LVO1 lvo3_bsd_setdefdom,     bsd_set_default_domain_name,%a0
LVO1 lvo3_bsd_obtrsdata,     bsd_obtain_roadshow_data,   %d0
LVO1 lvo3_bsd_relrsdata,     bsd_release_roadshow_data,  %a0
LVO4 lvo3_bsd_chgrsdata,     bsd_change_roadshow_data,   %a0, %a1, %d0, %a2
LVO2 lvo3_bsd_remif,         bsd_remove_interface,       %a0, %d0
LVO5 lvo3_bsd_ghbn_r,        bsd_gethostbyname_r,        %a0, %a1, %a2, %d0, %a3
LVO7 lvo3_bsd_ghba_r,        bsd_gethostbyaddr_r,        %a0, %d0, %d1, %a1, %a2, %d2, %a3
LVO1 lvo3_bsd_ipf_open,      bsd_ipf_open,               %d0
LVO1 lvo3_bsd_ipf_close,     bsd_ipf_close,              %d0
LVO3 lvo3_bsd_ipf_ioctl,     bsd_ipf_ioctl,              %d0, %d1, %a0
LVO3 lvo3_bsd_ipf_lread,     bsd_ipf_log_read,           %d0, %a0, %d1
LVO1 lvo3_bsd_ipf_lwait,     bsd_ipf_log_data_waiting,   %d0
LVO2 lvo3_bsd_ipf_nmask,     bsd_ipf_set_notify_mask,    %d0, %d1
LVO2 lvo3_bsd_ipf_imask,     bsd_ipf_set_interrupt_mask, %d0, %d1
LVO1 lvo3_bsd_freeai,        bsd_freeaddrinfo,           %a0
LVO4 lvo3_bsd_getai,         bsd_getaddrinfo,            %a0, %a1, %a2, %a3
LVO1 lvo3_bsd_gaistr,        bsd_gai_strerror,           %a0
LVO7 lvo3_bsd_getni,         bsd_getnameinfo,            %a0, %d0, %a1, %d1, %a2, %d2, %d3

.section .note.GNU-stack,"",@progbits
