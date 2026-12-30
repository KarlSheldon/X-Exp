unit Warp3D;
interface
uses Exec;

{$I gfx3d.inc}

function OpenWarp3D: Pointer; external name 'bp7_w3d_open';
function W3DQueryDriver: Cardinal; external name 'bp7_w3d_query_driver';

implementation
end.
