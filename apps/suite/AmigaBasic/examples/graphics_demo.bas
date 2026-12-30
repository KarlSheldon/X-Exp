' AmigaBasic Graphics Demo (RTG / AGA)
SCREEN 1, 640, 256, 8, 2
WINDOW 1, "AmigaBasic Graphics Showcase", (8, 8)-(632, 248), 0, 1

PALETTE 0, 0.05, 0.12, 0.28
PALETTE 1, 1.0, 1.0, 1.0
PALETTE 2, 0.0, 0.0, 0.0
PALETTE 3, 1.0, 0.55, 0.0
PALETTE 4, 0.9, 0.2, 0.2
PALETTE 5, 0.2, 0.85, 0.35
PALETTE 6, 0.25, 0.55, 1.0
PALETTE 7, 1.0, 0.9, 0.2

CLS
COLOR 1, 0

' Filled & outlined rectangles
LINE (20, 20)-(180, 110), 6, BF
LINE (20, 20)-(180, 110), 1, B
LINE (24, 24)-(176, 106), 7

' Circle + scanline PAINT flood fill
CIRCLE (280, 80), 48, 3
PAINT (280, 80), 4, 3

' Filled polygon with AREA / AREAFILL
AREA (400, 130)
AREA (450, 35)
AREA (520, 75)
AREA (500, 145)
COLOR 5, 0
AREAFILL

' Capture sprite block with GET and stamp with PUT
DIM Stamp%(600)
GET (25, 25)-(44, 44), Stamp%
PUT (60, 150), Stamp%, PSET
PUT (110, 150), Stamp%, OR
PUT (160, 150), Stamp%, XOR

COLOR 1, 0
LOCATE 23, 3
PRINT "AmigaBasic 1.0 - RTG/AGA Graphics Demo (LINE, CIRCLE, PAINT, AREA, GET/PUT)"
END
