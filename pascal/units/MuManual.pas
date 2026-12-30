unit MuManual;
interface
uses Exec;

const
  MMU_LIB_NAME = 'mmu.library';

function OpenMMULib: Pointer; external name 'bp7_mmu_open_lib';

implementation
end.
