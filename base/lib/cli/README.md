# `base/lib/cli/` - Declarative CLI Argument Parser

Zero-dependency, pure-core (`--allow ""`-safe) CLI parser for `shimu` tools and apps.

## Import

```lisp
(import "base/lib/cli/cli.shimu" "cli")
```

## API

- `(cli/parse spec argv)`: Parses `argv` against `spec`, returning `{"ok" "help" "opts" "args" "pos" "unknown" "error" "usage"}`.
- `(cli/parse! spec argv)`: Same as `cli/parse`, raising a catchable error on invalid input.
- `(cli/help spec)`: Formats aligned Usage / Arguments / Options help text.
- `(cli/subcommand spec argv)`: Parses `global_options` before `<command>` and dispatches into `commands[cmd]`.

### Supported Option Features
- Types: `"bool"`, `"str"`, `"int"` (with optional `"min"`/`"max"`), `"list"` (repeatable).
- Long flags (`--port 8080`, `--port=8080`), short flags (`-p 8080`, `-p=8080`, `-p8080`), and short boolean clusters (`-vp 8080`).
- Negatable booleans (`"negatable" true` enables `--no-<name>`).
- `"choices"`, `"required"`, `"default"`, `"env"` fallback, `"allow_unknown"`, named/variadic `"positionals"`, `--` separator, and automatic `-h`/`--help`.

## Self-Test

```sh
./shimu base/lib/cli/test_cli.shimu
./shimu --allow "" base/lib/cli/test_cli.shimu
```
