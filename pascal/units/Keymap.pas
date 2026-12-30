unit Keymap;
interface
uses Exec;

const
  KEYMAP_NAME = 'keymap.library';

function OpenKeymapLib: Pointer; external name 'bp7_keymap_open_lib';

implementation
end.
