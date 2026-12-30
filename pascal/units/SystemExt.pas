unit SystemExt;
interface
uses Exec;

type
  TCPUInfo = record
    Profile: Cardinal;
    FPUMode: Cardinal;
    MMUFlags: Cardinal;
    CompatFlags: Cardinal;
    CACR: Cardinal;
    CyclesLo: Cardinal;
    CyclesHi: Cardinal;
    InsnsLo: Cardinal;
    InsnsHi: Cardinal;
  end;

function QueryCPUInfo(OutPtr: Pointer): LongInt; external name 'bp7_sys_query_cpu';

implementation
end.
