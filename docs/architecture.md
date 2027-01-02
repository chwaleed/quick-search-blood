# Architecture

How quick is put together and why. For what it does and how to use it, see the
[README](../README.md); for building and testing it, see
[CONTRIBUTING.md](../CONTRIBUTING.md).

## The shape of it

```
Ctrl+Space ──▶ quick toggle ──SIGUSR1──▶ daemon ──▶ set_visible(true)
                 (one kill(2))            (resident: index + warm window)
```

A resident daemon holds the index and a pre-created hidden window. Opening the
panel is one `set_visible`, not a process start, so there is no Vulkan device
init, no index load and no cold start between the keypress and a visible panel.

The hotkey runs `quick toggle`, which sends `SIGUSR1` and exits. That is one
`kill(2)` on the hot path: no socket, no port, no protocol, and no parsing of
untrusted bytes.

## Modules

| File | Role |
|---|---|
| `main.blood` | Argument dispatch, the daemon loop, state, the keyboard map |
| `panel.blood` | The query field, result rows, geometry, the visual tokens |
| `catalog.blood` | The `Item` type, the character presence mask, initials |
| `apps.blood` | `.desktop` parsing, settings panes, session actions |
| `files.blood` | The home-directory filename index |
| `live.blood` | Applying filesystem change events to the running index |
| `calc.blood` | Expression and unit-conversion evaluator |
| `rank.blood` | Tiered scoring with incremental narrowing |
| `frecency.blood` | Decayed launch counts and learned query pairs |
| `clipboard.blood` | In-memory clipboard history |
| `exec.blood` | Argv construction and detached launching |
| `install.blood` | The keybinding, the systemd unit, the desktop entry and icons |
| `render.blood` | Choosing the Vulkan device before the instance exists |
| `log.blood` | Leveled, elapsed-stamped logging |
| `x11_panel.c` | Window properties and clipboard ownership `pkg/ui` does not provide |
| `extension/` | The GNOME Shell top-bar button (JavaScript) |

`calc`, `rank`, `catalog`, `frecency`, `panel` and `live` are pure; `apps`,
`files`, `exec`, `install` and `render` take injectable services. So nearly
everything is testable without a screen.

## How ranking works

Matching is **tiered**, not a single summed score, because a sum lets a keyword
hit creep above a name hit:

```
exact 7000 > prefix 6000 > word-prefix 5000 > initials 4000
          > substring 3000 > subsequence 2000 > keyword 1000
```

Within a tier sit the small adjustments: a kind weight, the frecency bonus
(≤600), and a path-depth penalty. One bonus deliberately crosses a tier —
applications and settings panes sit 1.5 tiers above files, because a launcher is
used to launch things far more often than to reach one specific deep path.

Typing narrows **incrementally**: appending a character can only shrink the
match set, so the next keystroke rescans only the previous candidates. Before
any of that, a 37-bit character-presence mask rejects most of the index with a
single `AND`. Measured at 64k items: 3–6 µs per narrowing keystroke.

An item's secondary text (`.desktop` keywords, generic name, WM class) is kept
apart from its name and may never outrank a name hit. Folding the two together
is why macOS Spotlight surfaces Stocks when you type "Calculator".

## The live file index

The index is built once at startup (~90 ms for 64k entries here) and then kept
current from `pkg/watch` (inotify) events, drained every daemon turn with a
nonblocking pump. Three things this has to get right:

1. **A new directory must be walked, not just recorded.** inotify reports the
   `mkdir`, but anything created inside before the watch is added is never
   reported — nothing was watching yet. Measured without the walk:
   `mkdir d && echo x > d/f` left `f` unfindable, and `mkdir -p a/b/c` lost
   everything under `a`.
2. **New entries go before the clipboard block.** `refresh_clips` removes clips
   by popping exactly `clip_count` off the tail, so a file appended after them
   is popped as a clip on the next copy.
3. **A big burst falls back to a full walk.** Over `MAX_INCREMENTAL` events, a
   kernel overflow, or a single new directory over `MAX_NEW_DIR`: replaying
   those one path at a time costs more than the ~90 ms walk, which also catches
   whatever the coalescer merged away. A queued re-walk is *deferred* while the
   panel is open, never dropped — unlike the periodic restat, which can be
   skipped because another follows in five minutes.

Coverage on the development machine: 8,125 kernel watches against 8,131
indexable directories, with `fs.inotify.max_user_watches` at 524,288.

## Rendering on the CPU

`pkg/ui` renders through wgpu/Vulkan or it builds a stub renderer and `ui.run`
returns 2 — there is no CPU backend. So "use the CPU" means pointing the Vulkan
loader at Mesa's lavapipe software driver, which `render.blood` does with
`setenv` before the instance is created.

Measured on the development machine, the panel draws in the same time either
way, because it is ~67 view nodes and all text shaping already happens on the
CPU inside `ui`:

| Renderer | Panel open | Keystrokes | RSS | Holds discrete GPU |
|---|---|---|---|---|
| NVIDIA RTX 2050 | 26 ms | 1663–2542 µs | 257 MB | yes, 198 MiB |
| llvmpipe (software) | 25 ms | 1683–2627 µs | 253 MB | no |
| Intel iGPU | 25 ms | 1698–2545 µs | 191 MB | no |

What software rendering buys is not speed but reach: it works with no GPU and
no proprietary driver, and a software device **cannot be lost**. The daemon's
one observed crash was a wgpu `Parent device is lost` abort — an error only a
real driver raises, when it resets or power-gates the device out from under a
long-lived surface. A launcher holds its device idle for hours between uses,
which is the worst possible shape for that.

The choice has to be made inside the process, not in a service file or wrapper
script, or anyone who clones the repo inherits whatever their loader picks.

## Why there is C in a Blood project

`x11_panel.c` exists because `pkg/ui`'s X11 backend sets `override_redirect`
only for no-key or overlay surfaces, and otherwise leaves `_NET_WM_WINDOW_TYPE`
unset — so a focusable panel is a plain managed window that mutter decorates. It
offers undecorated *or* focusable, not both. The shim finds our own top-level by
`_NET_WM_PID`, strips decorations before the window is first mapped, demands
activation with a source-2 `_NET_ACTIVE_WINDOW` message, and cuts the rounded
corners with the SHAPE extension.

It also owns the **clipboard**. On X11 the clipboard is not storage but a
protocol: one client owns the selection and every paste is a round trip to that
owner. `pkg/ui` hands out no window to own a selection with and no hook to
answer requests from, so the daemon keeps its own unmapped window and answers
`SelectionRequest` once per turn.

The corners are cut rather than composited for a measured reason: this machine's
surface advertises exactly one alpha mode, `Opaque`, so there is no alpha to
round with. A SHAPE region is 1-bit, so the curve is hard-edged rather than
antialiased. A Wayland session would composite it properly.

Keeping the panel out of the dash needs both halves: `_NET_WM_WINDOW_TYPE_UTILITY`
set while unmapped, and a `_NET_WM_STATE` **client message to the root** once
mapped. A direct property write only holds while the window is unmapped — after
a map, `ui` and mutter rewrite `_NET_WM_STATE` for their own reasons and drop
anything they did not put there.

## Why the top-bar button is a shell extension

GNOME Shell dropped the XEmbed system tray in 3.26 and has never had a native
replacement, so an application cannot place an icon in the top bar by itself.
The alternatives are StatusNotifierItem over D-Bus — which still needs a
third-party extension to show anything, *and* needs the app to serve a D-Bus
object plus a `com.canonical.dbusmenu` menu — or a shell extension that owns a
panel button directly. `extension/` is the second, because it needs nothing of
the daemon and nothing extra installed.

Its menu is a front end for `systemctl --user`, not a second source of truth,
and `prefs.js` edits GNOME's own custom-keybinding record rather than keeping a
copy, so the extension and the Settings app cannot disagree about the shortcut.

## Testing

```sh
blood test --engine vm      # pure modules: no GPU toolchain, no window
blood test                  # everything, including Fs-backed modules
blood check && blood lint   # the finish gate
```

`--engine vm` is not a repo-wide gate: any test reaching the `std.sys.Fs`
service row is `.HostEffectful` and is refused on the VM lane, because the tier
comes from the service and not from the layer satisfying it.

## Specification

The behaviour each module owes is in
[`specs/2026-12-31-quick-search-design.md`](specs/2026-12-31-quick-search-design.md).
