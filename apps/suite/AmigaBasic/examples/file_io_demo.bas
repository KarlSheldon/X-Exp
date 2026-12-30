' AmigaBasic Sequential & Random-Access File I/O Demo
' Also tests big-endian MKI$/MKL$/MKD$ and CVI/CVL/CVD, NAME AS, and KILL

TmpSeq$ = "ab_seq_tmp.txt"
TmpNew$ = "ab_seq_ren.txt"
TmpRnd$ = "ab_rnd_tmp.dat"

' Sequential output
OPEN TmpSeq$ FOR OUTPUT AS #1
PRINT #1, "Amiga68060"
PRINT #1, 42
CLOSE #1

' Rename file with NAME ... AS ...
NAME TmpSeq$ AS TmpNew$

' Sequential input
OPEN TmpNew$ FOR INPUT AS #1
LINE INPUT #1, S1$
LINE INPUT #1, S2$
CLOSE #1
PRINT "Sequential read: "; S1$; " / "; S2$

' Random-access binary record with FIELD / LSET / RSET / MKI$ / MKL$ / MKD$
OPEN TmpRnd$ FOR RANDOM AS #2 LEN = 24
FIELD #2, 2 AS IdB$, 4 AS LngB$, 8 AS DblB$, 10 AS NameB$
LSET IdB$ = MKI$(1234%)
LSET LngB$ = MKL$(987654321&)
LSET DblB$ = MKD$(3.14159265#)
LSET NameB$ = "Workbench"
PUT #2, 1
CLOSE #2

OPEN TmpRnd$ FOR RANDOM AS #2 LEN = 24
FIELD #2, 2 AS IdB$, 4 AS LngB$, 8 AS DblB$, 10 AS NameB$
GET #2, 1
PRINT "Random ID  ="; CVI(IdB$)
PRINT "Random LNG ="; CVL(LngB$)
PRINT "Random DBL ="; CVD(DblB$)
PRINT "Random STR = ["; RTRIM$(NameB$); "]"
CLOSE #2

KILL TmpNew$
KILL TmpRnd$
PRINT "File I/O demo complete."
END
