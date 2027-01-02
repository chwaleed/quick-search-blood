# quick — a Spotlight-style launcher in Blood

Ctrl+Space opens a borderless search panel. Searches apps, GNOME settings
panes, files and folders, and evaluates a calculator. GNOME 46 on X11.

Both claims that used to live here are now FALSE and have been removed:
`catalog.Kind.Command` is constructed in production (`main.blood`: the `>` row,
`activate`, `term_here`), and `apps.system_items` is called on every panel open
from `build_index` and `rescan_apps`. `$PATH` is still only read to validate
`TryExec` — there is no `$PATH` *browsing*, so a bare `htop` finds nothing; you
type `> htop`. See docs/launcher-feature-matrix.md.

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

`ui` also needs `wgpu-native` v29, which is not in any distro repo. It must be
installed under **`/usr/local`**, not `~/.local`: Blood sandboxes every include
path to the package root, and a header under `$HOME` is refused with

```
refused external package `ui` ... is outside package root ...: errno 1
```

So the wrapper Blood invokes in place of clang is:

```sh
#!/bin/sh
exec clang-19 -DUI_LINUX_HAS_WGPU=1 -I/usr/local/include -L/usr/local/lib \
  -Wl,-rpath,/usr/local/lib "$@"
```

```sh
BLOOD_CC=/path/to/wgpu-clang blood build quick.main -o quick
```

`~/.local/bin/wgpu-clang` still exists on this machine and still points at
`~/.local/wgpu-native`; it is **stale and fails**. Without `BLOOD_CC` at all,
`ui` silently builds a stub renderer and `ui.run` returns `2` at runtime.

## The GPU this actually runs on

A hybrid laptop: Intel TigerLake-H UHD **and** an NVIDIA RTX 2050, and the
active renderer is the **NVIDIA** one (`glxinfo -B` → `NVIDIA GeForce RTX
2050`, driver 595.99.02). Earlier notes here said "Intel/Mesa box" and that is
wrong — it matters, because the daemon's one observed crash is a wgpu
`Parent device is lost` abort, and NVIDIA's X11 Vulkan WSI is where reshaping
a window under a live swapchain produces exactly that.

## Logging

`QUICK_LOG=error|warn|info|debug|trace` (default `info`). Output goes to stderr
only — `quick install` runs the daemon as a systemd user unit, so journald
captures it:

```sh
journalctl --user -u quick.service -f          # follow
journalctl --user -u quick.service -b | grep WARN
systemctl --user restart quick.service         # after a rebuild
```

To raise the level for the installed daemon, `systemctl --user edit
quick.service` and add `Environment=QUICK_LOG=debug`, or just run
`QUICK_LOG=debug ./quick daemon` in a terminal after stopping the unit.

Every line carries `+SECONDS.mmm` since daemon start, because elapsed time is
the one thing the journal cannot add. Levels: `info` is lifecycle (startup,
index totals, open, launch, dismiss), `debug` adds per-keystroke and per-phase
timings, `trace` adds each X11 call.

Timings are reported where the work happens, never around a whole daemon turn:
`r.next` blocks in `poll(2)` waiting for input, so timing a turn reports an
idle daemon as a slow one. `SLOW_WORK_MS` (16 ms, one frame) gates the warnings
on real work; keystrokes are measured in **microseconds** because a narrowing
keystroke lands under 1 ms and whole-ms timing reports every one as `0ms`.

`QUICK_NO_ROUND=1` disables the X11 SHAPE rounded corners. It exists to test
whether the `Parent device is lost` abort goes away without them; see the GPU
note above.

## Rendering

`QUICK_RENDERER=auto|cpu|gpu` (default `auto`). `quick.render` points the Vulkan
loader at Mesa's **lavapipe** software driver before `ui.WindowHost` is
provided — the loader reads its environment only at instance creation, so this
has to happen in-process, not in a wrapper script, or anyone who clones the
repo inherits whatever their loader picks.

Measured: software renders the panel in the same time as the discrete GPU
(open 25ms vs 26ms; keystrokes 1.7-2.6ms either way), because the panel is ~67
view nodes and `ui` already shapes all text on the CPU. What it buys is that it
works with no GPU and that a software device cannot be lost — which is the
daemon's one observed crash. `gpu` opts back into hardware.

## The live file index

A file you copy is findable immediately, not after the next re-walk. `quick.live`
applies `pkg/watch` (inotify) events to the in-memory index every daemon turn.

Three things this has to get right, each verified end to end:

1. **A new directory must be WALKED, not just recorded.** inotify reports the
   `mkdir`, but anything created inside before the watch is added is never
   reported — there was nothing watching yet. Measured without the walk:
   `mkdir d && echo x > d/f` left `f` unfindable, and `mkdir -p a/b/c` lost
   everything under `a`. `absorb_new_dir` closes that race.
2. **New entries go BEFORE the clipboard block**, not at the end.
   `refresh_clips` removes clips by popping exactly `clip_count` off the tail,
   so a file appended after them is popped as a clip on the next copy.
3. **A big burst falls back to a full walk.** Over `MAX_INCREMENTAL` events, or
   a kernel overflow, or a single new directory over `MAX_NEW_DIR`: replaying
   those one path at a time costs more than the ~90 ms walk, and the walk also
   catches whatever the coalescer merged away. A queued re-walk is *deferred*
   while the panel is open, never dropped — unlike the periodic restat, which
   can be skipped because another is along in five minutes.

Coverage on this machine: **8,125 kernel watches against 8,131 indexable
directories**, with `fs.inotify.max_user_watches` at 524,288 — about 1.5% of
the budget. Idle cost is ~10 ms of CPU per 10 s (one nonblocking pump per turn).

## Top-bar button (GNOME Shell extension)

`extension/` is a GNOME Shell extension, installed by `quick install` into
`~/.local/share/gnome-shell/extensions/quick@chwaleed.github.io`. It exists
because **GNOME has had no system tray since 3.26** — an application cannot put
an icon in the top bar by itself. StatusNotifierItem needs a third-party
extension *and* a D-Bus service in the app; a panel button needs neither.

The menu is a front end for `systemctl --user`, not a second source of truth:
Open runs `<exe> toggle`, Quit/Start is `stop`/`start quick.service`, and
"Start at login" is `enable`/`disable`. State is read when the menu opens, not
polled.

`prefs.js` edits the shortcut **in GNOME's own custom-keybinding record** (the
dconf path `quick.install` writes), not in the extension's schema — so it and
the Settings app always agree. The extension's own schema holds only `exe-path`.

On X11 the shell only scans for extensions at startup, so `gnome-extensions
enable` answers "does not exist" right after install. The uuid is therefore
written straight into `org.gnome.shell enabled-extensions`, and the button
appears after a shell restart (log out/in, or Alt+F2 → `r`).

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
