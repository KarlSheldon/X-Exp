10 REM 68060 Hardware FPU Math & Errata R-85 Benchmark
20 PRINT "=== ABasiC 68060 FPU Math & Errata R-85 ==="
30 PRINT "PI (double) = "; PI
40 PRINT "ATN(.5774)*(180/PI) = "; (ATN(.5774)) * (180 / PI)
50 PRINT "TAN(PI/4) = "; TAN(PI / 4)
60 S# = 0#
70 FOR I% = 1 TO 2000
80   X# = I% * 0.001#
90   S# = S# + SIN(X#) * COS(X#) + SQR(X#)
100 NEXT I%
110 PRINT "2000-iter trig sum = "; S#
120 END
