# quick — a Spotlight-style launcher in Blood

Ctrl+Space opens a borderless search panel. Searches apps, GNOME settings
panes, files and folders, and evaluates a calculator. GNOME 46 on X11.

There is NO shell-command search: `catalog.Kind.Command` is constructed only
in tests, and `$PATH` is read solely to validate `TryExec`. Likewise
`apps.system_items` (lock/log out/suspend) has no caller outside its own test.
See docs/launcher-feature-matrix.md.

## Toolchain paths

| What | Where |
|---|---|
| `blood` compiler | `~/.blood/bin/blood` (on PATH via `~/.bashrc`) |
| Blood source + examples (read-only reference) | `~/blood-src` |
| Agent skill | `~/.claude/skills/blood/SKILL.md` |
| Upgrade notes / API diff | `~/.blood/toolchains/v0.0.28/share/migrations/` |

`~/blood-src` is a clone of `anomalyco/blood` kept for reading library source and
running its examples (`cd ~/blood-src && blood run ui.checklist.main`). It is NOT
part of this project and is never committed here.

## Building anything that opens a window

The `ui` package compiles C that uses `#embed`, a **C23** directive. Clang 18
does not implement it — **Clang 19+ is required** or the build dies with
`invalid preprocessing directive` in `shaders_wgsl.h`.

`ui` also needs `wgpu-native` v29, which is not in any distro repo. It is
unpacked at `~/.local/wgpu-native` and reached through a wrapper that Blood
invokes in place of clang:

```sh
BLOOD_CC="$HOME/.local/bin/wgpu-clang" blood build quick.main -o quick
```

The wrapper adds `-DUI_LINUX_HAS_WGPU=1`, the include and lib paths, and an
rpath so the binary finds `libwgpu_native.so` at runtime. Without `BLOOD_CC`,
`ui` silently builds a stub renderer and `ui.run` returns `2` at runtime.

## Commands

```sh
blood test                 # inner loop; tests reached code
blood check && blood lint  # finish gate
BLOOD_CC=/usr/bin/clang-19 blood build quick.main -o quick
blood test --engine vm     # pure tests only, see below
```

**`--engine vm` is not a repo-wide gate.** Any test that reaches the
`std.sys.Fs` service row is tier `.HostEffectful`, so it is *refused* on the VM
lane — `provide { std.sys.MemFs }` does not buy VM eligibility, because the tier
comes from the service, not the layer satisfying it. Verified directly:

```
provide { std.sys.MemFs } { assert std.sys.Fs.exists("/") ?? false }
  --engine vm  -> refused: host effects require native execution
  default      -> passed
```

So: `--engine vm` for pure modules (`calc`, `rank`, `catalog`, `panel`,
`install`), and plain `blood test` for anything Fs-backed (`files`,
`apps.scan`). Neither needs `BLOOD_CC` — only the panel and daemon do, because
only they link `ui`.

`std.sys.write_text` does not create parent directories on `MemFs`; fixtures
must call `std.sys.Fs.make_dir_all` first.

## Blood gotchas this project hit

Every one of these cost a compile cycle. The checker is right each time.

- `s[a..b]` on a `str` is a **borrowed view**. Storing, returning, or putting it
  in a struct is refused as `view_escapes` — append `.clone()`.
- Passing a read parameter into a struct field **moves** it (`moved_read_param`).
  Use `p.clone()`, or declare the parameter `move p: str`.
- Reusing a value after passing it to a function is `use_after_move`; `.clone()`
  at every call but the last.
- `linear` values (`std.sys.SignalWatcher`) must be consumed on **every** path,
  including the one a `?` would take. Inside a loop holding one, use `??` rather
  than `?` so no early exit can leak it.
- `std.f64` has **no `sqrt`** — use `a.pow(0.5)`. Float math is methods on the
  value (`a.ln()`, `a.floor()`), not `std.math.*` functions.
- `std.path.join` pulls in host effects, so a function using it cannot run under
  `--engine vm`. Build Linux-only paths with interpolation instead.
- There is no `panic`. In tests, unwrap with
  `let .Some(x) = e else { assert false; return }`.
- `ui.TextTrim` has `None`/`Cap`, not `End`. There is no `spacer_flex`; use
  `justify: .SpaceBetween`.

## Conventions

- Commit everything to `main`. Do not create other branches.
- No `Co-Authored-By` trailers in commit messages.
- Blood style: `//` comments only, one statement per line, no trailing `;`.
  See `blood guide style|naming`.
