unit DataTypes;
interface
uses Exec;

const
  DATATYPES_NAME = 'datatypes.library';

function OpenDataTypes: Pointer; external name 'bp7_dt_open_lib';
function DTProbeFile(const Path: ShortString; OutGroupPtr: Pointer): LongInt; external name 'bp7_dt_probe_file';

implementation
end.
