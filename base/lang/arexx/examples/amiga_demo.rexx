/* Commodore Amiga ARexx (1987) — Preserved via shimu */
PARSE VERSION lang ver cpu os
SAY "Running" lang ver "on" cpu "(" || os || ")"

/* Compound stem variables */
chip. = "UNKNOWN"
chip.1 = "Agnus"
chip.2 = "Denise"
chip.3 = "Paula"
DO i = 1 TO 4
  SAY "  Amiga custom chip #" || i || ":" chip.i
END

/* PARSE VALUE template extraction */
PARSE VALUE "Jay Miner 1985" WITH first last year
SAY "Designer:" first last "(" || year || ")"

/* PROCEDURE EXPOSE + recursion */
SAY "Factorial(6) =" FACT(6)
SAY "Hex(48879)   =" D2X(48879)
EXIT 0

FACT: PROCEDURE
  PARSE ARG n
  IF n <= 1 THEN RETURN 1
  RETURN n * FACT(n - 1)
