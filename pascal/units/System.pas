unit System;
interface
{ Built-in compiler unit: types, I/O, strings, math, RTTI, exceptions. }
const
  MaxInt = 2147483647;
  Pi     = 3.1415926535897932;

function MemAvail: LongInt; external name 'bp7_memavail';
function MaxAvail: LongInt; external name 'bp7_maxavail';

implementation
end.
