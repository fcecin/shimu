# `base/lang/dcl/` - 1977 DEC VAX/VMS Digital Command Language (DCL) in pure `shimu`

Digital Equipment Corporation's **VAX/VMS DCL** (`.COM` command procedures) preserved in one zero-dependency `.shimu` file - complete with `$` verbs, `=`/`:=` symbols, `'SYM'` lexical substitution, `DEFINE`/`F$TRNLNM` logical names, `.EQ.`/`.EQS.`/`.AND.`/`.OR.`/`.NOT.` conditions, `GOTO`/`GOSUB`/`RETURN`, `IF/THEN/ELSE/ENDIF`, and `F$*` lexical functions (`F$FAO`, `F$EXTRACT`, `F$ELEMENT`, `F$EDIT`, `F$GETSYI`, `F$LENGTH`, `F$LOCATE`).

## Quick start

```sh
./shimu base/lang/dcl/dcl.shimu base/lang/dcl/examples/vax_audit.com
./shimu base/lang/dcl/test_dcl.shimu
```

## Historic VAX/VMS DCL archives on the web
- [DECUS / OpenVMS Freeware Archive](https://www.digiater.nl/openvms/freeware/): decades of classic public-domain VMS `.COM` procedures
- [BitSavers DEC VAX/VMS Manuals & Software](http://bitsavers.org/pdf/dec/vax/vms/): original DEC DCL reference manuals & listings
