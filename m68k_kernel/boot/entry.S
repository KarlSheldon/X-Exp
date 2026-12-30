/* Clean-room Motorola MC68060 Cold Boot, Exception Vectors, TRAP #0 POSIX, & Format $4 MMU Fault */
.section .text.boot
.global _k68_cold_boot
.extern k68_main
.extern _data_lma
.extern _data_start
.extern _data_end
.extern _bss_start
.extern _bss_end
.extern mmu68_handle_access_fault
.extern mmu68_handle_fault_trap
.extern posix_syscall
.extern posix_syscall_trap
.extern g_last_user_rc
.extern k68_timer_tick
.extern posix_timer_preempt_trap
.extern posix_cpu_exception_trap

_k68_cold_boot:
    /* Supervisor, interrupts masked */
    move.w  #0x2700, %sr
    lea     0x002F0000, %sp

    /* Set up exception vectors at VBR = 0x00000000 */
    moveq   #0, %d0
    movec   %d0, %vbr

    lea     _vec_default(%pc), %a0
    movea.l #0x00000008, %a1
    move.w  #253, %d0
.fill_vecs:
    move.l  %a0, (%a1)+
    dbra    %d0, .fill_vecs

    /* Install Access Fault (Vec 2), CPU exceptions (3,4,5,8,9,47), Timer IRQ (Vec 30), and TRAP #0 (Vec 32) */
    lea     _vec_access_fault(%pc), %a0
    move.l  %a0, 0x00000008
    lea     _vec_cpu_exception(%pc), %a0
    move.l  %a0, 0x0000000C
    move.l  %a0, 0x00000010
    move.l  %a0, 0x00000014
    move.l  %a0, 0x00000020
    move.l  %a0, 0x00000024
    move.l  %a0, 0x000000BC
    lea     _vec_timer_irq(%pc), %a0
    move.l  %a0, 0x00000078
    lea     _vec_trap0_posix(%pc), %a0
    move.l  %a0, 0x00000080

    /* Copy .data from ROM (_data_lma) to RAM (_data_start.._data_end) */
    lea     _data_lma, %a0
    lea     _data_start, %a1
    lea     _data_end, %a2
.copy_data:
    cmpa.l  %a2, %a1
    bge.s   .zero_bss
    move.b  (%a0)+, (%a1)+
    bra.s   .copy_data

.zero_bss:
    lea     _bss_start, %a1
    lea     _bss_end, %a2
.clr_loop:
    cmpa.l  %a2, %a1
    bge.s   .enter_c
    clr.b   (%a1)+
    bra.s   .clr_loop

.enter_c:
    jsr     k68_main
.halt:
    stop    #0x2700
    bra.s   .halt

/* Format $4 Access Fault handler (COW fork, stack growth, demand-zero, SIGSEGV) */
_vec_access_fault:
    /* If fault happened in supervisor mode (SR bit 13 set), handle safely in place */
    btst    #5, (%sp)
    bne.s   .sup_fault
    ori.w   #0x0700, %sr
    sub.l   #80, %sp
    movem.l %d0-%d7/%a0-%a6, (%sp)
    move.l  %usp, %a0
    move.l  %a0, 60(%sp)               /* usp */
    move.w  80(%sp), 64(%sp)           /* sr */
    move.w  86(%sp), 66(%sp)           /* fvo */
    move.l  82(%sp), 68(%sp)           /* pc */
    move.l  88(%sp), 72(%sp)           /* fa */
    move.l  92(%sp), 76(%sp)           /* fslw */
    move.l  %sp, -(%sp)
    jsr     mmu68_handle_fault_trap
    addq.l  #4, %sp
    movea.l %d0, %a0
    bra     _restore_tf_and_rte
.sup_fault:
    movem.l %d0-%d7/%a0-%a6, -(%sp)
    move.l  %sp, -(%sp)                /* regs (d0..d7, a0..a6, exc frame, caller stack) */
    move.l  66(%sp), -(%sp)            /* PC */
    move.l  80(%sp), -(%sp)            /* FSLW */
    move.l  80(%sp), -(%sp)            /* FA */
    jsr     mmu68_handle_access_fault
    lea     16(%sp), %sp
    tst.l   %d0
    beq.s   .sup_ok
    movem.l (%sp)+, %d0-%d7/%a0-%a6
.sup_halt:
    stop    #0x2700
    bra.s   .sup_halt
.sup_ok:
    movem.l (%sp)+, %d0-%d7/%a0-%a6
    rte

/* Level 6 Autovector Timer IRQ */
_vec_timer_irq:
    btst    #5, (%sp)
    bne.s   .sup_timer
    sub.l   #80, %sp
    movem.l %d0-%d7/%a0-%a6, (%sp)
    move.l  %usp, %a0
    move.l  %a0, 60(%sp)               /* usp */
    move.w  80(%sp), 64(%sp)           /* sr */
    move.w  86(%sp), 66(%sp)           /* fvo */
    move.l  82(%sp), 68(%sp)           /* pc */
    clr.l   72(%sp)                    /* fa */
    clr.l   76(%sp)                    /* fslw */
    move.l  %sp, -(%sp)
    jsr     posix_timer_preempt_trap
    addq.l  #4, %sp
    movea.l %d0, %a0
    bra     _restore_tf_and_rte
.sup_timer:
    movem.l %d0-%d1/%a0-%a1, -(%sp)
    jsr     k68_timer_tick
    movem.l (%sp)+, %d0-%d1/%a0-%a1
    rte

/* TRAP #0 Linux/m68k-ABI-compatible POSIX Syscall Dispatcher */
_vec_trap0_posix:
    btst    #5, (%sp)
    bne.s   .sup_trap0
    ori.w   #0x0700, %sr
    sub.l   #80, %sp
    movem.l %d0-%d7/%a0-%a6, (%sp)
    move.l  %usp, %a0
    move.l  %a0, 60(%sp)               /* usp */
    move.w  80(%sp), 64(%sp)           /* sr */
    move.w  86(%sp), 66(%sp)           /* fvo */
    move.l  82(%sp), 68(%sp)           /* pc */
    clr.l   72(%sp)                    /* fa */
    clr.l   76(%sp)                    /* fslw */
    move.l  %sp, -(%sp)
    jsr     posix_syscall_trap
    addq.l  #4, %sp
    movea.l %d0, %a0
    bra     _restore_tf_and_rte
.sup_trap0:
    movem.l %d1-%d7/%a0-%a6, -(%sp)
    move.l  %a0, -(%sp)
    move.l  %d5, -(%sp)
    move.l  %d4, -(%sp)
    move.l  %d3, -(%sp)
    move.l  %d2, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     posix_syscall
    lea     28(%sp), %sp
    movem.l (%sp)+, %d1-%d7/%a0-%a6
    rte

_restore_tf_and_rte:
    ori.w   #0x0700, %sr
    move.l  %a0, %d0
    beq.s   _return_to_shell_asm
    /* Copy trapframe to static scratch so switching SSP cannot overlap source */
    lea     _tf_scratch, %a1
    moveq   #19, %d0
.copy_tf:
    move.l  (%a0)+, (%a1)+
    dbra    %d0, .copy_tf
    lea     _tf_scratch, %a1
    /* Dedicated kernel stack for user-mode exceptions (separate from shell stack at 0x002F0000) */
    lea     0x002D8000, %sp
    clr.w   -(%sp)                     /* Format $0, vector offset 0 */
    move.l  68(%a1), -(%sp)            /* PC */
    move.w  64(%a1), -(%sp)            /* SR */
    move.l  60(%a1), %a0
    move.l  %a0, %usp                  /* USP */
    sub.l   #60, %sp
    movea.l %sp, %a0
    moveq   #14, %d0
.copy_regs:
    move.l  (%a1)+, (%a0)+
    dbra    %d0, .copy_regs
    movem.l (%sp)+, %d0-%d7/%a0-%a6
    rte

_return_to_shell_asm:
    movea.l saved_shell_ksp, %sp
    move.w  saved_shell_sr, %sr
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    move.l  g_last_user_rc, %d0
    rts

_vec_default:
    rte

/* User CPU exception trampoline (Vec 3=SIGBUS, 4=SIGILL, 5=SIGFPE, 8=SIGILL, 9=SIGTRAP) */
_vec_cpu_exception:
    btst    #5, (%sp)
    bne.s   .sup_cpu_exc
    ori.w   #0x0700, %sr
    sub.l   #80, %sp
    movem.l %d0-%d7/%a0-%a6, (%sp)
    move.l  %usp, %a0
    move.l  %a0, 60(%sp)               /* usp */
    move.w  80(%sp), 64(%sp)           /* sr */
    move.w  86(%sp), 66(%sp)           /* fvo */
    move.l  82(%sp), 68(%sp)           /* pc */
    clr.l   72(%sp)                    /* fa */
    clr.l   76(%sp)                    /* fslw */
    move.l  %sp, -(%sp)
    jsr     posix_cpu_exception_trap
    addq.l  #4, %sp
    movea.l %d0, %a0
    bra     _restore_tf_and_rte
.sup_cpu_exc:
    rte

/* Authentic Kickstart 3.1 Negative-Offset LVO Trampolines (preserved D2-D7/A2-A6)
 * Used by OpenLibrary() / JSR -LVO(A6) callers in Amiga Hunk programs! */
.global lvo_exec_allocmem
lvo_exec_allocmem:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     exec_alloc_mem
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_exec_freemem
lvo_exec_freemem:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d0, -(%sp)
    move.l  %a1, -(%sp)
    jsr     exec_free_mem
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_exec_availmem
lvo_exec_availmem:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d1, -(%sp)
    jsr     exec_avail_mem
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_exec_openlib
lvo_exec_openlib:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d0, -(%sp)
    move.l  %a1, -(%sp)
    jsr     exec_open_library
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_exec_closelib
lvo_exec_closelib:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    jsr     exec_close_library
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_exec_stub_ok
lvo_exec_stub_ok:
    moveq   #0, %d0
    rts

.global lvo_dos_puts
lvo_dos_puts:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d1, -(%sp)
    jsr     kcon_puts
    addq.l  #4, %sp
    moveq   #0, %d0
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

/* Stage 2 Clean-Room Library LVO Trampolines (m68k register ABI -> C ABI) */
.global lvo_util_stricmp
lvo_util_stricmp:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    move.l  %a0, -(%sp)
    jsr     Util_Stricmp
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_gfx_openfont
lvo_gfx_openfont:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     OpenFont
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_gfx_closefont
lvo_gfx_closefont:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    jsr     CloseFont
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_gfx_setapen
lvo_gfx_setapen:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d0, -(%sp)
    move.l  %a1, -(%sp)
    jsr     SetAPen
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_gfx_rectfill
lvo_gfx_rectfill:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d3, -(%sp)
    move.l  %d2, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    move.l  %a1, -(%sp)
    jsr     RectFill
    lea     20(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_layers_newinfo
lvo_layers_newinfo:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     NewLayerInfo
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_int_openwin
lvo_int_openwin:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    move.l  %a0, -(%sp)
    jsr     OpenWindowTagList
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_int_closewin
lvo_int_closewin:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     CloseWindow
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_int_openscr
lvo_int_openscr:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    move.l  %a0, -(%sp)
    jsr     OpenScreenTagList
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_int_closescr
lvo_int_closescr:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     CloseScreen
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_gt_getvi
lvo_gt_getvi:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    move.l  %a0, -(%sp)
    jsr     GetVisualInfoA
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_gt_createctx
lvo_gt_createctx:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     CreateContext
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_asl_alloc
lvo_asl_alloc:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    move.l  %d0, -(%sp)
    jsr     AllocAslRequest
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_asl_free
lvo_asl_free:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     FreeAslRequest
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_df_open
lvo_df_open:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     OpenDiskFont
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_df_avail
lvo_df_avail:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    move.l  %a0, -(%sp)
    jsr     AvailFonts
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bullet_open
lvo_bullet_open:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     OpenEngine
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bullet_close
lvo_bullet_close:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     CloseEngine
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_icon_getdef
lvo_icon_getdef:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d0, -(%sp)
    jsr     GetDefDiskObject
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_icon_free
lvo_icon_free:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     FreeDiskObject
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_iff_alloc
lvo_iff_alloc:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     AllocIFF
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_iff_free
lvo_iff_free:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     FreeIFF
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_dt_obtain
lvo_dt_obtain:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    move.l  %a0, -(%sp)
    move.l  %d0, -(%sp)
    jsr     ObtainDataTypeA_NDK
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_cx_parseix
lvo_cx_parseix:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    move.l  %a0, -(%sp)
    jsr     ParseIX
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_km_default
lvo_km_default:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     AskKeyMapDefault
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_loc_open
lvo_loc_open:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     OpenLocale
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_loc_close
lvo_loc_close:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     CloseLocale
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_wb_addicon
lvo_wb_addicon:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a4, -(%sp)
    move.l  %a3, -(%sp)
    move.l  %a2, -(%sp)
    move.l  %a1, -(%sp)
    move.l  %a0, -(%sp)
    move.l  %d1, -(%sp)
    move.l  %d0, -(%sp)
    jsr     AddAppIconA
    lea     28(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_cw_hsb
lvo_cw_hsb:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp)
    move.l  %a0, -(%sp)
    move.l  %d0, -(%sp)
    jsr     ConvertRGBToHSB
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

/* Switch to user mode to invoke an ELF/Hunk entry safely in supervisor or user */
.global k68_call_with_stack
k68_call_with_stack:
    /* void k68_call_with_stack(uint32_t entry, uint32_t sp) */
    move.l  4(%sp), %a0
    move.l  8(%sp), %a1
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %sp, saved_ksp
    move.l  %a1, %sp
    jsr     (%a0)
    movea.l saved_ksp, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global k68_enable_mmu_asm
k68_enable_mmu_asm:
    /* void k68_enable_mmu_asm(uint32_t srp, uint32_t urp, uint32_t dtt0) */
    move.l  4(%sp), %d0
    movec   %d0, %srp
    move.l  8(%sp), %d0
    movec   %d0, %urp
    move.l  12(%sp), %d0
    movec   %d0, %dtt0
    move.l  #0x00008000, %d0
    movec   %d0, %tc
    pflusha
    rts

.global k68_set_urp_asm
k68_set_urp_asm:
    move.l  4(%sp), %d0
    movec   %d0, %urp
    rts

.global k68_enter_user_mode
k68_enter_user_mode:
    /* int k68_enter_user_mode(trapframe_t *tf) */
    move.l  4(%sp), %a0
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %sp, saved_shell_ksp
    move.w  %sr, saved_shell_sr
    bra     _restore_tf_and_rte

.global k68_save_fpu
k68_save_fpu:
    movea.l 4(%sp), %a0
    fmovem.x %fp0-%fp7, (%a0)
    fmovem.l %fpcr/%fpsr/%fpiar, 96(%a0)
    rts

.global k68_restore_fpu
k68_restore_fpu:
    movea.l 4(%sp), %a0
    fmovem.x (%a0), %fp0-%fp7
    fmovem.l 96(%a0), %fpcr/%fpsr/%fpiar
    rts

.global k68_pflusha_asm
k68_pflusha_asm:
    pflusha
    rts

.global k68_pflush_page_asm
k68_pflush_page_asm:
    movea.l 4(%sp), %a0
    pflush  (%a0)
    rts

/* Clean-room bsdsocket.library v4.307 LVO Trampolines (AmiTCP/Roadshow offsets) */
.global lvo_bsd_socket
lvo_bsd_socket:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d2, -(%sp); move.l %d1, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_socket
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_bind
lvo_bsd_bind:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_bind
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_listen
lvo_bsd_listen:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d1, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_listen
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_accept
lvo_bsd_accept:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_accept
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_connect
lvo_bsd_connect:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_connect
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_sendto
lvo_bsd_sendto:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d3, -(%sp); move.l %a1, -(%sp); move.l %d2, -(%sp)
    move.l  %d1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_sendto
    lea     24(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_send
lvo_bsd_send:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d2, -(%sp); move.l %d1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_send
    lea     16(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_recvfrom
lvo_bsd_recvfrom:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a2, -(%sp); move.l %a1, -(%sp); move.l %d2, -(%sp)
    move.l  %d1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_recvfrom
    lea     24(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_recv
lvo_bsd_recv:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d2, -(%sp); move.l %d1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_recv
    lea     16(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_shutdown
lvo_bsd_shutdown:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d1, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_shutdown
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_setsockopt
lvo_bsd_setsockopt:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d3, -(%sp); move.l %a0, -(%sp); move.l %d2, -(%sp)
    move.l  %d1, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_setsockopt
    lea     20(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_getsockopt
lvo_bsd_getsockopt:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp); move.l %a0, -(%sp); move.l %d2, -(%sp)
    move.l  %d1, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_getsockopt
    lea     20(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_getsockname
lvo_bsd_getsockname:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_getsockname
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_getpeername
lvo_bsd_getpeername:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a1, -(%sp); move.l %a0, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_getpeername
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_ioctlsocket
lvo_bsd_ioctlsocket:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp); move.l %d1, -(%sp); move.l %d0, -(%sp)
    jsr     bsd_ioctl_socket
    lea     12(%sp), %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_closesocket
lvo_bsd_closesocket:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d0, -(%sp)
    jsr     bsd_close_socket
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_errno
lvo_bsd_errno:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     bsd_errno
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_inet_ntoa
lvo_bsd_inet_ntoa:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d0, -(%sp)
    jsr     bsd_inet_ntoa
    move.l  %a0, %d0
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_inet_addr
lvo_bsd_inet_addr:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     bsd_inet_addr
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_gethostbyname
lvo_bsd_gethostbyname:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %a0, -(%sp)
    jsr     bsd_gethostbyname
    move.l  %a0, %d0
    addq.l  #4, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_gethostname
lvo_bsd_gethostname:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    move.l  %d0, -(%sp); move.l %a0, -(%sp)
    jsr     bsd_gethostname
    addq.l  #8, %sp
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.global lvo_bsd_gethostid
lvo_bsd_gethostid:
    movem.l %d2-%d7/%a2-%a6, -(%sp)
    jsr     bsd_gethostid
    movem.l (%sp)+, %d2-%d7/%a2-%a6
    rts

.section .bss
.align 4
saved_ksp:       .long 0
saved_shell_ksp: .long 0
saved_shell_sr:  .word 0
.align 4
_tf_scratch:     .space 80

.section .note.GNU-stack,"",@progbits
