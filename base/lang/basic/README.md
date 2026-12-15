# `base/lang/basic/` - Classic BASIC (1975–1982 Microsoft BASIC & C64 BASIC V2)

Line-numbered home-computer BASIC in one plain-text `.shimu` file - running classic 1970s–1980s `.bas` programs (`FOR/NEXT`, `GOTO`, `GOSUB/RETURN`, `ON ... GOTO`, `DIM`, `DATA/READ/RESTORE`, `DEF FN`, `INPUT`, `PRINT`/`TAB`, `LEFT$`/`MID$`/`RIGHT$`/`CHR$`/`ASC`/`SQR`/`RND`).

## Quick start

```sh
# Play the included public-domain 1978-style Lunar Lander
./shimu base/lang/basic/basic.shimu base/lang/basic/examples/lunar_lander.bas

# One-liner
./shimu base/lang/basic/basic.shimu -c '10 FOR I=1 TO 5 : PRINT I; I*I : NEXT I'

# Self-test
./shimu base/lang/basic/test_basic.shimu
```

## Public-domain & preserved BASIC archives on the web
- [coding-horror/basic-computer-games](https://github.com/coding-horror/basic-computer-games): David Ahl's 1978 *BASIC Computer Games* (*Hammurabi*, *Hunt the Wumpus*, *Lunar Lander*, *Super Star Trek*, *Eliza*, *Civil War*)
- [Vintage BASIC Games Archive](http://www.vintage-basic.net/games.html): classic 1970s `.bas` listings
