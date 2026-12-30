unit DriverKit;
interface
uses Exec;

{$I driverkit.inc}

procedure BuildRomTag(OutPtr: Pointer; Pri, Version, NodeType: Cardinal); external name 'bp7_drv_build_romtag';
function  DriverIOReply(ErrCode, Actual: Cardinal): LongInt; external name 'bp7_drv_io_reply';

implementation
end.
