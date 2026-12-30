unit Workbench;
interface

const
  WB_VERSION = 47;

function WBOpenFile(const Path: ShortString): LongInt; external name 'bp7_amiga_wb_open_file';
function WBOpenDrawer(const Path: ShortString): LongInt; external name 'bp7_amiga_wb_open_drawer';

implementation
end.
