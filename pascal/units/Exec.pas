unit Exec;
interface
const
  MEMF_ANY     = $00000000;
  MEMF_PUBLIC  = $00000001;
  MEMF_CHIP    = $00000002;
  MEMF_FAST    = $00000004;
  MEMF_CLEAR   = $00010000;
  MEMF_LARGEST = $00020000;

function  GetSysBase: Pointer; external name 'bp7_amiga_sysbase';
function  OpenLibrary(const LibName: ShortString; Version: Cardinal): Pointer; external name 'bp7_amiga_open_lib';
procedure CloseLibrary(LibBase: Pointer); external name 'bp7_amiga_close_lib';
function  AvailMem(Requirements: Cardinal): Cardinal; external name 'bp7_amiga_avail_mem';
function  AllocMem(ByteSize, Requirements: Cardinal): Pointer; external name 'bp7_amiga_alloc_mem';
procedure FreeMem(MemoryBlock: Pointer; ByteSize: Cardinal); external name 'bp7_amiga_free_mem';
function  CallLVO(LibBase: Pointer; NegLVO: LongInt; Regs14: Pointer): Cardinal; external name 'bp7_amiga_lvo';
function  FindTask: Pointer; external name 'bp7_exec_find_task';
function  AllocVec(ByteSize, Requirements: Cardinal): Pointer; external name 'bp7_exec_alloc_vec';
procedure FreeVec(MemoryBlock: Pointer); external name 'bp7_exec_free_vec';

implementation
end.
