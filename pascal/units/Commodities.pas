unit Commodities;
interface
uses Exec;

const
  COMMODITIES_NAME = 'commodities.library';

function OpenCommodities: Pointer; external name 'bp7_cx_open_lib';

implementation
end.
