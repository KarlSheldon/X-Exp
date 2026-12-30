' AmigaBasic 68060-Safe IEEE 754 Double Math Check & Benchmark
DEFDBL A-Z

PI# = 3.141592653589793#
T0# = TIMER

PRINT "AmigaBasic 68060-safe FPU Math Check"
PRINT "SIN(PI/6)  ="; SIN(PI# / 6.0#)
PRINT "COS(PI/3)  ="; COS(PI# / 3.0#)
PRINT "TAN(PI/4)  ="; TAN(PI# / 4.0#)
PRINT "ATN(1) * 4 ="; ATN(1.0#) * 4.0#
PRINT "SQR(2)     ="; SQR(2.0#)
PRINT "EXP(1)     ="; EXP(1.0#)
PRINT "LOG(EXP(2))="; LOG(EXP(2.0#))
PRINT "LOG10(1000)="; LOG10(1000.0#)
PRINT "2 ^ 10     ="; 2.0# ^ 10.0#

' Trigonometric identity check across 500 angles
MaxErr# = 0.0#
Sum# = 0.0#
FOR I# = 1.0# TO 500.0#
    A# = I# * 0.0137#
    S# = SIN(A#)
    C# = COS(A#)
    E# = ABS((S# * S# + C# * C#) - 1.0#)
    IF E# > MaxErr# THEN MaxErr# = E#
    Sum# = Sum# + ATN(A#)
NEXT I#

PRINT "Max |sin^2+cos^2-1| ="; MaxErr#
PRINT "ATN sum check       ="; Sum#
PRINT "Elapsed (s)         ="; TIMER - T0#
END
