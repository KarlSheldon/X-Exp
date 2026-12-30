unit HighMem;
interface

type
  THighMemInfo = record
    ExecFreeBytes: Cardinal;
    ExecFastBytes: Cardinal;
    HMemTotalMiB: Cardinal;
    HMemFreeMiB: Cardinal;
    HMemBankCount: Cardinal;
    RADCount: Cardinal;
    RADPath: array[0..31] of Char;
  end;

function QueryMemInfo(OutPtr: Pointer): LongInt; external name 'bp7_sys_query_mem';

implementation
end.
