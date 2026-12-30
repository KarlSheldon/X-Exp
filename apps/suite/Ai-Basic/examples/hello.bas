10 REM Hello World & PRINT USING demo for ABasiC 68060
20 PRINT "Hello from Amiga 68060 ABasiC!"
30 A$ = "STAIR" + CHR$(10) + SPACE$(5) + "STEP"
40 PRINT A$
50 PRINT USING "Price: $$#,###.##-"; -1234.5
60 PRINT USING "Count: ##.##-"; 42.75
70 FOR I% = 1 TO 5
80   PRINT "Line"; I%; "squared ="; I% * I%
90 NEXT I%
100 END
