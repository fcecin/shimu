# `base/lang/arexx/` - Commodore Amiga ARexx (1987) & IBM VM/CMS REXX (1979)

In 1987, William Hawes brought IBM's REXX to the Commodore Amiga as **ARexx**, making Amiga applications scriptable via `ADDRESS` ports, compound stem variables (`a.i`), and `PARSE` templates. Implemented here in one plain-text `.shimu` file.

## Quick start

```sh
./shimu base/lang/arexx/rexx.shimu base/lang/arexx/examples/amiga_demo.rexx
./shimu base/lang/arexx/rexx.shimu --cms -c '/* IBM VM/CMS */ PARSE VERSION a b c; SAY a b c'
./shimu base/lang/arexx/test_arexx.shimu
```
