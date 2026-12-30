unit Midi;
interface
uses Audio;

function MidiSendNote(Channel, Note, Velocity: LongInt): LongInt; external name 'bp7_midi_send_note';
function MidiStatus: LongInt; external name 'bp7_midi_status';

implementation
end.
