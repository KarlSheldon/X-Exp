{ usb.inc - Poseidon USB Stack Constants and Descriptor Records }
const
  POSEIDON_NAME = 'poseidon.library';

  USB_CLASS_AUDIO   = $01;
  USB_CLASS_HID     = $03;
  USB_CLASS_IMAGE   = $06;
  USB_CLASS_PRINTER = $07;
  USB_CLASS_MASS    = $08;
  USB_CLASS_HUB     = $09;

type
  TUSBDevDesc = record
    VID: Word;
    PID: Word;
    DevClass: Byte;
    Port: Byte;
    Online: Byte;
    Pad: Byte;
    Name: array[0..31] of Char;
  end;
