$ ! VAX/VMS System Audit Command Procedure (1977-1987 Public Domain Style)
$ NODE = F$GETSYI("NODENAME")
$ VER  = F$GETSYI("VERSION")
$ HW   = F$GETSYI("HW_NAME")
$ WRITE SYS$OUTPUT F$FAO("VAX/VMS !AS (!AS) — !AS", NODE, VER, HW)
$ DEFINE APP_ROOT "DUA0:[PRESERVATION]"
$ WRITE SYS$OUTPUT "Logical APP_ROOT = ", F$TRNLNM("APP_ROOT")
$ TOTAL = 0
$ I = 1
$ LOOP:
$   TOTAL = TOTAL + I * I
$   I = I + 1
$   IF I .LE. 5 THEN GOTO LOOP
$ WRITE SYS$OUTPUT F$FAO("Sum of squares 1..5 = !SL (hex !XL)", TOTAL, TOTAL)
$ TAG := "  vax / vms  "
$ WRITE SYS$OUTPUT "Edited tag: ", F$EDIT(TAG, "TRIM,UPCASE,COMPRESS")
$ EXIT 1
