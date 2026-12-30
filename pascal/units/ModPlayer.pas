unit ModPlayer;
interface
uses Exec, Audio;

function  OpenPTReplay: Pointer; external name 'bp7_mod_open_lib';
function  ModSetup(ModPtr: Pointer): Pointer; external name 'bp7_mod_setup';
procedure ModFree(ModHandle: Pointer); external name 'bp7_mod_free';
function  ModMixPCM(ModHandle, OutS16Buf: Pointer; Frames: LongInt): LongInt; external name 'bp7_mod_mix_pcm';

implementation
end.
