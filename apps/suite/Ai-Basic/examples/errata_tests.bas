10 REM Self-verifying Rev-A Errata (9/4/1985) compliance suite
20 FAIL% = 0
30 ' R-48: trailing minus format
40 PRINT USING "R-48: ##.##-"; -12.34
50 ' R-85: double precision PI and ATN
60 R85# = (ATN(.5774)) * (180 / PI)
70 IF ABS(R85# - 30.0021386840363#) > 0.0001# THEN FAIL% = FAIL% + 1 : PRINT "FAIL R-85"
80 ' R-87: string concat with +
90 S$ = "STAIR" + CHR$(10) + SPACE$(5) + "STEP"
100 IF LEN(S$) <> 15 THEN FAIL% = FAIL% + 1 : PRINT "FAIL R-87"
110 ' R-133: SOUND function syntax X% = SOUND(...)
120 X% = SOUND(1, 0, 1, 32, 254)
130 IF X% < 0 OR X% > 3 THEN FAIL% = FAIL% + 1 : PRINT "FAIL R-133"
140 AUDIO 1, -1
150 ' R-134: parenthesized TRANSLATE$
160 P$ = TRANSLATE$("HELLO AMIGA")
170 IF LEN(P$) = 0 THEN FAIL% = FAIL% + 1 : PRINT "FAIL R-134"
180 ' R-148: VARPTR string descriptor (2-byte len at +0)
190 L$ = "graphics.library" + CHR$(0)
200 IF PEEK_W(VARPTR(L$)) <> LEN(L$) THEN FAIL% = FAIL% + 1 : PRINT "FAIL R-148"
210 ' R-167: RGET/RPUT random access
220 OPEN "R", #1, "errata_tmp.dat", 16
230 FIELD #1, 16 AS F$
240 LSET F$ = "ERRATA-OK"
250 RPUT #1, 1
260 LSET F$ = "                "
270 RGET #1, 1
280 IF LEFT$(F$, 9) <> "ERRATA-OK" THEN FAIL% = FAIL% + 1 : PRINT "FAIL R-167"
290 CLOSE #1
300 SCRATCH "errata_tmp.dat"
310 ' R-34: SWAP scalar & array element works
320 DIM A%(3) : A%(0) = 11 : A%(1) = 22
330 SWAP A%(0), A%(1)
340 IF A%(0) <> 22 OR A%(1) <> 11 THEN FAIL% = FAIL% + 1 : PRINT "FAIL R-34"
350 IF FAIL% = 0 THEN PRINT "PASS: ALL REV-A ERRATA CHECKS PASSED" ELSE PRINT "FAIL COUNT:"; FAIL%
360 END
