' AmigaBasic BOB / OBJECT.* Animation & Collision Demo
SCREEN 1, 320, 200, 8, 1
CLS

' Draw a small diamond shape and grab it into Shape1%
LINE (10, 10)-(25, 25), 0, BF
CIRCLE (17, 17), 7, 3
PAINT (17, 17), 7, 3
DIM Shape1%(320)
GET (10, 10)-(25, 25), Shape1%

' Draw second box shape and grab into Shape2%
LINE (40, 10)-(55, 25), 5, BF
DIM Shape2%(320)
GET (40, 10)-(55, 25), Shape2%

CLS
OBJECT.SHAPE 1, Shape1%
OBJECT.X 1, 40
OBJECT.Y 1, 80
OBJECT.VX 1, 8
OBJECT.VY 1, 0
OBJECT.ON 1

OBJECT.SHAPE 2, Shape2%
OBJECT.X 2, 100
OBJECT.Y 2, 80
OBJECT.VX 2, 0
OBJECT.VY 2, 0
OBJECT.ON 2

HIT = 0
FOR FRAME = 1 TO 10
    OBJECT.START
    IF OBJECT.HIT(1) > 0 THEN
        HIT = OBJECT.HIT(1)
    END IF
NEXT FRAME
OBJECT.STOP

PRINT "OBJECT collision detected with id:"; HIT
END
