' AmigaBasic Color Mandelbrot Fractal (RTG / AGA)
SCREEN 1, 320, 200, 8, 1
CLS

' Build a smooth 32-color ramp in palette registers 32..63
FOR K = 0 TO 31
    T = K / 31.0
    PALETTE 32 + K, T, T * T, 1.0 - T * 0.6
NEXT K
PALETTE 0, 0.0, 0.0, 0.0

MAXITER = 24
FOR PY = 0 TO 199
    CI = -1.2 + (PY / 199.0) * 2.4
    FOR PX = 0 TO 319
        CR = -2.1 + (PX / 319.0) * 3.0
        ZR = 0.0
        ZI = 0.0
        IT = 0
        WHILE IT < MAXITER AND (ZR * ZR + ZI * ZI) <= 4.0
            ZT = ZR * ZR - ZI * ZI + CR
            ZI = 2.0 * ZR * ZI + CI
            ZR = ZT
            IT = IT + 1
        WEND
        IF IT = MAXITER THEN
            PSET (PX, PY), 0
        ELSE
            PSET (PX, PY), 32 + (IT MOD 32)
        END IF
    NEXT PX
NEXT PY
END
