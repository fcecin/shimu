# Executable `shimu` Runbook

This Markdown document is executable directly via:

```sh
./shimu --md examples/demos/runbook.md
```

Only fenced ```` ```shimu ```` blocks are executed, sequentially in a shared VM environment. Plain `sh` or other language fences are ignored.

## Step 1: Collect Host Metadata

```shimu
(def host-info
  (map "runtime" (sys/runtime)
       "os" (sys/os)
       "cwd" (sys/cwd)
       "has_compiler" (sys/cap? "c-compiler")
       "has_json_parse" true))
```

## Step 2: Summarize Active Capabilities & Output JSON

Variables defined in earlier blocks (`host-info`) remain in scope here:

```shimu
(def active-caps
  (list/sort
    (list/filter (fn (k) (not (nil? (get (sys/caps) k))))
                 (keys (sys/caps)))))

(def report
  (assoc host-info "active_caps" active-caps))

(println (json/encode report))
report
```
