# Contributing to quick

Thanks for looking. This is a small project with a clear shape, so the most
useful thing you can do is read a little of it before you write.

## Getting set up

You need the full toolchain from the [README](README.md#1-dependencies): Blood
`0.0.28+`, **Clang 19 or newer** (`pkg/ui` compiles C that uses `#embed`, a C23
directive Clang 18 does not implement), and **wgpu-native v29** in
`/usr/local`.

```sh
export PATH="$HOME/.blood/bin:$PATH"

blood test --engine vm                          # fast: pure modules, no GPU
blood test                                      # everything
blood check && blood lint                       # the finish gate
BLOOD_CC=/usr/bin/clang-19 blood build quick.main -o quick
```

Only `panel` and the daemon need the GPU toolchain. If you are working on
ranking, parsing, the calculator or frecency, `--engine vm` is all you need and
it runs in seconds.

## The workflow

1. Open an issue first for anything beyond a small fix, so we can agree on the
   shape before you spend time.
2. Work on `main`. This project does not use long-lived branches.
3. Every behaviour change gets a test. See below for what a good one looks
   like.
4. `blood check` must be clean and the full suite must pass before you open a
   pull request. Say so in the PR, with the counts.

## Writing Blood here

Blood is young and its ownership checker is strict. These are the rules that
cost real compile cycles in this codebase:

- `s[a..b]` on a `str` is a **borrowed view**. Storing it, returning it, or
  putting it in a struct is refused as `view_escapes` — append `.clone()`.
- Passing a read parameter into a struct field **moves** it
  (`moved_read_param`). Use `p.clone()`, or declare the parameter `move p: str`.
- `str.byte(i)` **traps** out of bounds. Guard every index and every lookahead;
  a query ending in `.` once took the whole daemon down this way.
- Slicing one byte at a time traps on a UTF-8 boundary. Accumulate into
  `std.bytes.Bytes`, or check the lead byte.
- `linear` values must be consumed on **every** path, including the one a `?`
  would take. Inside a loop holding one, use `??` rather than `?`.
- `std.f64` has no `sqrt` — use `a.pow(0.5)`. Float math is methods on the
  value, not `std.math.*` functions.
- There is no `panic`. In tests, unwrap with
  `let .Some(x) = e else { assert false; return }`.
- An empty `catch` arm trips `lint[empty_catch_swallow]`. Log it or handle it.

Style: `//` comments only, one statement per line, no trailing `;`. Run
`blood guide style` and `blood guide naming` if in doubt.

## Comments explain why

The house style is that a comment carries the reason, usually the concrete
failure that motivated the code. "Increment the counter" is noise; this is not:

```blood
// Saturating, because u64 underflow would wrap to the end of the list.
```

If you fix a bug, the comment should name the input that broke it. Much of
this codebase is readable precisely because the painful cases are written down
next to the guard that handles them.

## Tests

A good test here asserts **behaviour**, not arithmetic. One test in this repo
restated the height formula and so broke the moment a hairline was added —
a change it was never meant to police. It now asserts that one more section
run is exactly one header taller, which is the thing that actually matters.

- Pure modules (`calc`, `rank`, `catalog`, `frecency`, `panel`) test directly.
- Service-backed modules test with `provide { std.sys.MemFs } { ... }`.
- Regression tests should name the breaking input in a comment.

`std.sys.write_text` does not create parent directories on `MemFs`; fixtures
must call `std.sys.Fs.make_dir_all` first.

## Design changes

The panel's look is specified in [`docs/design/panel.html`](docs/design/panel.html),
which measures every contrast pair from the live DOM. If you change a colour,
change it there first and check the page still passes — body text at 4.5:1,
large text at 3:1. Secondary text on a coloured surface is tinted from that
surface's foreground, never left grey: that mistake once left a subtitle at
1.06:1, invisible in practice.

Note that this renderer blends in **linear** space, so an alpha that looks
right in CSS will come out heavier on screen. State composited colours
directly where it matters.

## Commit messages

Write what changed and why it was wrong before. Imperative subject, a blank
line, then prose. If a commit corrects an earlier claim, say so plainly — there
are several in the history and they are the most useful ones to read.

No `Co-Authored-By` trailers.

## Reporting bugs

Include your GNOME and session type (`echo $XDG_SESSION_TYPE`), whether the
daemon is running (`pgrep -x quick`), and the log.

The daemon runs as a systemd user unit, so journald captures its log:

```sh
journalctl --user -u quick.service -b      # this boot
systemctl --user stop quick.service        # or run it yourself, verbosely:
QUICK_LOG=debug ./quick daemon
```

`QUICK_LOG` takes `error`, `warn`, `info` (the default), `debug` or `trace`.
`debug` adds per-keystroke and per-phase timings and is what a "feels slow"
report needs; `trace` adds every X11 call and is what a hotkey or focus report
needs. Each line carries `+SECONDS.mmm` since the daemon started.

**If the panel stopped appearing entirely**, the daemon has probably died —
`quick toggle` will say so. A journal that ends without `daemon exiting
cleanly` ended in a crash, and the lines just before it are the ones to send.
