' Structured AmigaBASIC + HiSoft BASIC Professional Demo
CONST MAXITEMS = 5
DEFINT I-N
DEFSNG A-H, O-Z

DIM SHARED Scores(1 TO MAXITEMS) AS INTEGER
DIM Total AS LONG

SUB ShowBanner(title$)
    PRINT "=== "; title$; " ==="
END SUB

SUB DoubleIt(x)
    x = x * 2
END SUB

FUNCTION Grade$(score%)
    SELECT CASE score%
        CASE IS >= 90
            Grade$ = "A"
        CASE 80 TO 89
            Grade$ = "B"
        CASE 70 TO 79
            Grade$ = "C"
        CASE ELSE
            Grade$ = "D"
    END SELECT
END FUNCTION

CALL ShowBanner("Structured Flow Demo")

' Populate array using 1-based bounds
Scores(1) = 95
Scores(2) = 82
Scores(3) = 74
Scores(4) = 61
Scores(5) = 91

Total = 0
FOR I = LBOUND(Scores) TO UBOUND(Scores)
    Total = Total + Scores(I)
    IF Scores(I) >= 90 THEN
        PRINT "Score"; Scores(I); " -> "; Grade$(Scores(I)); " (Honors)"
    ELSEIF Scores(I) >= 70 THEN
        PRINT "Score"; Scores(I); " -> "; Grade$(Scores(I)); " (Pass)"
    ELSE
        PRINT "Score"; Scores(I); " -> "; Grade$(Scores(I)); " (Review)"
    END IF
NEXT I

PRINT "Average:"; Total / MAXITEMS

ValTest = 21
DoubleIt ValTest
PRINT "By-ref DoubleIt(21) ="; ValTest

' DO / LOOP UNTIL example
Cnt = 0
DO
    Cnt = Cnt + 1
LOOP UNTIL Cnt = 4
PRINT "DO/LOOP count ="; Cnt
END
