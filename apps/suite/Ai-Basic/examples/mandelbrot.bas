10 REM 68060 FPU Mandelbrot Fractal (RTG or AGA)
20 SCREEN 0, 8, 0
30 FOR C% = 1 TO 15
40   RGB C%, C%, (C% * 3) AND 15, (15 - C%)
50 NEXT C%
60 W% = 320 : H% = 200
70 FOR PY% = 0 TO H% - 1 STEP 2
80   CI# = (PY% - 100) / 70.0#
90   FOR PX% = 0 TO W% - 1 STEP 2
100     CR# = (PX% - 210) / 90.0#
110     ZR# = 0# : ZI# = 0#
120     FOR IT% = 0 TO 23
130       ZR2# = ZR# * ZR# : ZI2# = ZI# * ZI#
140       IF ZR2# + ZI2# > 4# THEN GOTO 170
150       ZI# = 2# * ZR# * ZI# + CI# : ZR# = ZR2# - ZI2# + CR#
160     NEXT IT%
170     C% = (IT% MOD 15) + 1
180     PENA C% : DRAW (PX%, PY%)
190   NEXT PX%
200 NEXT PY%
210 PENA 2 : PRINT AT(1, 1); "Mandelbrot 68060"
220 END
