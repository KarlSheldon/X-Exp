10 REM Sequential, Random-Access (FIELD/RPUT#/RGET#), and BSAVE/BLOAD Demo
20 PRINT "=== ABasiC File I/O Demo ==="
30 OPEN "O", #1, "ab_seq_test.txt"
40 PRINT #1, "AMIGA,68060"
50 CLOSE #1
60 APPEND #1, "ab_seq_test.txt"
70 PRINT #1, "RTG,AGA"
80 CLOSE #1
90 OPEN "I", #1, "ab_seq_test.txt"
100 LINE INPUT #1, L1$
110 LINE INPUT #1, L2$
120 CLOSE #1
130 PRINT "SEQ1: "; L1$
140 PRINT "SEQ2: "; L2$
150 OPEN "R", #2, "ab_rnd_test.dat", 20
160 FIELD #2, 16 AS NAM$, 4 AS NUM$
170 LSET NAM$ = "ABasiC"
180 LSET NUM$ = MKI$(68060)
190 RPUT #2, 1
200 LSET NAM$ = "        "
210 LSET NUM$ = MKI$(0)
220 RGET #2, 1
230 PRINT "RND: "; NAM$; " CPU="; CVI(NUM$)
240 CLOSE #2
250 SCRATCH "ab_seq_test.txt"
260 SCRATCH "ab_rnd_test.dat"
270 PRINT "File I/O Demo OK"
280 END
