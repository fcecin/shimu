# `base/lang/hypertalk/` - 1987 Apple HyperCard HyperTalk in pure `shimu`

Bill Atkinson's **HyperCard** and Dan Winkler's **HyperTalk** (Macintosh System 6, 1987) - preserved in one plain-text `.shimu` file. Runs English-like handlers (`on openStack`, `on mouseUp`, `function ...`), chunk expressions (`char`, `word`, `item`, `line`, `the number of words in ...`), `put ... into/before/after`, `add`/`subtract`/`multiply`/`divide`, `repeat with i = 1 to N`, card/field stacks, and exports authentic 1-bit monochrome Mac HyperCard HTML.

## Quick start

```sh
./shimu base/lang/hypertalk/hypertalk.shimu --html-out /tmp/mac_stack.html base/lang/hypertalk/examples/mac_stack.ht
./shimu base/lang/hypertalk/test_hypertalk.shimu
```

## Historic HyperCard preservation archives on the web
- [Internet Archive HyperCard Stacks Collection](https://archive.org/details/hypercardstacks): thousands of 1987–1998 public-domain & freeware HyperCard stacks
- [HyperCard Adventures & Preservation](https://hypercard.org/): classic HyperTalk documentation & community archives
