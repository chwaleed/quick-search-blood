# quick

A Spotlight-style launcher for GNOME on X11, written in
[Blood](https://github.com/anomalyco/blood).

Press <kbd>Ctrl</kbd>+<kbd>Space</kbd>. A borderless panel appears centred near
the top of the screen. Type. Results rank live, grouped by category.
<kbd>Enter</kbd> acts on the selected one, <kbd>Esc</kbd> dismisses.

![The quick panel, searching "blue"](docs/media/panel.png)

It searches installed **applications**, **GNOME settings panes**, and **files
and folders**, evaluates **arithmetic and unit conversions** inline, and falls
back to a **web search**. It learns what you pick.

[![CI](https://github.com/chwaleed/quick-search-blood/actions/workflows/ci.yml/badge.svg)](https://github.com/chwaleed/quick-search-blood/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
![Platform: GNOME / X11](https://img.shields.io/badge/platform-GNOME%20%2F%20X11-lightgrey)

---

## Why it feels instant

The window is created **once**, at login, and kept hidden with its GPU surface,
font atlas and index all warm. Opening the panel is one `set_visible`, not a
process start — so between your keypress and a visible panel there is no Vulkan
device init, no index load, and no cold start.

<kbd>Ctrl</kbd>+<kbd>Space</kbd> runs `quick toggle`, which sends `SIGUSR1` to
the daemon and exits. That is one `kill(2)` on the hot path: no socket, no port,
no protocol, and no parsing of untrusted bytes.

Typing never resizes the window. A query passes through many result counts on
the way in — `f` matches hundreds, `firefox` matches one — and following each
one meant an X11 reconfigure and a swapchain rebuild per keystroke. The panel
now only grows while a query is being typed, so it settles in the first
keystroke or two and then holds still.

## Install

### Prerequisites

| Needs | Why |
|---|---|
| [Blood](https://github.com/anomalyco/blood) `0.0.28+` | the compiler |
| **Clang 19+** | `pkg/ui` compiles C that uses `#embed`, a C23 directive Clang 18 does not implement |
| **wgpu-native v29** in `/usr/local` | the GPU renderer; `ui` already looks there and links it |
| GNOME on **X11** | the hotkey is a GNOME custom keybinding, and the panel is placed through X11 |

```sh
# Blood
curl -fsSL https://blood-lang.org/install.sh | sh
export PATH="$HOME/.blood/bin:$PATH"

# Clang 19 and the renderer
sudo apt install -y clang-19 lld-19
curl -fsSL -o wgpu.zip \
  https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.0.0/wgpu-linux-x86_64-release.zip
unzip -q wgpu.zip -d wgpu && sudo cp -r wgpu/include/webgpu /usr/local/include/ \
  && sudo cp wgpu/lib/libwgpu_native.* /usr/local/lib/
```

### Build and run

```sh
BLOOD_CC=/usr/bin/clang-19 blood build quick.main -o quick
./quick install     # binds Ctrl+Space and adds the autostart entry
./quick daemon      # or just log out and back in
```

`install` is idempotent and preserves any custom shortcuts you already have. If
something already owns <kbd>Ctrl</kbd>+<kbd>Space</kbd> — the ibus input-source
toggle usually does on a CJK setup — it falls back to
<kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Space</kbd> rather than silently stealing
it. `./quick uninstall` removes both the binding and the autostart entry.

## Commands

| Command | What it does |
|---|---|
| `quick daemon` | Resident. Builds the index, opens the hidden panel, waits. |
| `quick toggle` | Shows or hides the panel. Bound to <kbd>Ctrl</kbd>+<kbd>Space</kbd>. |
| `quick install` | Writes the GNOME keybinding and the autostart entry. |
| `quick uninstall` | Removes both. |

## Keys

| Key | Action |
|---|---|
| <kbd>↓</kbd> / <kbd>↑</kbd> | Move the selection |
| <kbd>PgDn</kbd> / <kbd>PgUp</kbd> | Move a whole visible page |
| <kbd>Tab</kbd> | Complete the query to the selected title and keep typing |
| <kbd>Enter</kbd> | Open the selected result |
| <kbd>Ctrl</kbd>+<kbd>Enter</kbd> | Reveal it in the file manager |
| <kbd>Ctrl</kbd>+<kbd>Insert</kbd> | Copy the result — path, command, or calculator answer |
| <kbd>Shift</kbd>+<kbd>Del</kbd> | Move the selected file or folder to the trash |
| <kbd>Esc</kbd> | Clear the query, or hide when already empty |
| Click outside | Hide, the way Spotlight does |

Only non-`Char` keys can be bound: the query field is a focused text input and
consumes every character key, modifiers included, before a window-scope
shortcut sees it. That is why copy is <kbd>Ctrl</kbd>+<kbd>Insert</kbd> rather
than <kbd>Ctrl</kbd>+<kbd>C</kbd>, which the field uses to copy the typed
query.

## What it searches

**Applications** come from `.desktop` files across `$XDG_DATA_DIRS`, with
localized names, `Keywords`, and `StartupWMClass` all searchable, and `Exec`
field codes stripped.

**GNOME settings panes** are indexed too, which takes a deliberate exception:
every pane is `NoDisplay=true`, because it belongs inside Settings rather than
the app grid. Honoring that literally meant "wifi", "mouse" and "display" found
nothing, so the flag is overridden for panes and only for panes, identified by
the `X-GNOME-Settings-Panel` category.

**Files and folders** come from a breadth-first walk of `$HOME` that skips
dotted directories, `node_modules`, `__pycache__`, `venv`, `target`, `build`,
`dist`, `vendor` and `snap`, and never follows symlinks. The folders you
actually keep things in — Downloads, Documents, Pictures — are indexed first
and ranked above the rest.

**Arithmetic** evaluates on every keystroke: precedence, parentheses,
right-associative `^`, twenty functions, three constants, and unit conversion
across length, mass, temperature, data and time. A bare number is deliberately
*not* an expression, so typing `2` does not shove an answer above your apps.

## What it learns

Every launch is recorded as an exponentially-decayed count — a 30-day half
life, one float and one timestamp per item, no visit history. That weight
becomes a ranking bonus *inside* a match tier, so what you use often wins ties
but can never beat a better match: typing a full name still finds that name,
however often you have opened something else.

It also learns **(query → result) pairs**. Choosing Chromium for `ch` once
makes it stick, because an explicit correction is different from a habit
inferred from counts — so that bonus is allowed to cross a match tier where the
per-item one never may.

An empty panel offers the six things you launch most, so
<kbd>Ctrl</kbd>+<kbd>Space</kbd> then <kbd>Enter</kbd> reopens what you had.

History lives in `~/.local/share/quick/frecency.tsv` and is yours to delete.

## How ranking works

Matching is **tiered**, not a single summed score, because a sum lets a
keyword hit creep above a name hit:

```
exact 7000 > prefix 6000 > word-prefix 5000 > initials 4000
          > substring 3000 > subsequence 2000 > keyword 1000
```

Within a tier sit the small adjustments: a kind weight, the frecency bonus
(≤600), and a path-depth penalty. One bonus deliberately crosses a tier —
applications and settings panes sit 1.5 tiers above files, because a launcher
is used to launch things far more often than to reach one specific deep path.

Typing narrows **incrementally**: appending a character can only shrink the
match set, so the next keystroke rescans only the previous candidates. Before
any of that, a 37-bit character-presence mask rejects most of the index with a
single `AND`.

## Architecture

```
Ctrl+Space ──▶ quick toggle ──SIGUSR1──▶ daemon ──▶ set_visible(true)
                 (one kill(2))            (resident: index + warm window)
```

| File | Role |
|---|---|
| `main.blood` | Argument dispatch, the daemon loop, state, the keyboard map |
| `panel.blood` | The query field, result rows, geometry, the visual tokens |
| `catalog.blood` | The `Item` type, the character presence mask, initials |
| `apps.blood` | `.desktop` parsing, `$PATH` scan, settings panes |
| `files.blood` | The home-directory filename index |
| `calc.blood` | Expression and unit-conversion evaluator |
| `rank.blood` | Tiered scoring with incremental narrowing |
| `frecency.blood` | Decayed launch counts and learned query pairs |
| `exec.blood` | Argv construction and detached launching |
| `install.blood` | The Ctrl+Space binding and autostart entry |
| `x11_panel.c` | Window properties `pkg/ui` does not set for a focusable panel |

`calc`, `rank`, `catalog`, `frecency` and `panel` are pure; `apps`, `files`,
`exec` and `install` take injectable services. So nearly everything is testable
without a screen:

```sh
blood test --engine vm      # no GPU toolchain, no window
blood test                  # everything, including Fs-backed modules
blood check && blood lint   # the finish gate
```

### Why there is C in a Blood project

`x11_panel.c` exists because `pkg/ui`'s X11 backend sets `override_redirect`
only for no-key or overlay surfaces, and otherwise leaves `_NET_WM_WINDOW_TYPE`
unset — so a focusable panel is a plain managed window that mutter decorates.
It offers undecorated *or* focusable, not both. The shim finds our own
top-level by `_NET_WM_PID` and strips decorations before the window is first
mapped, demands activation with a source-2 `_NET_ACTIVE_WINDOW` message, and
cuts the rounded corners with the SHAPE extension.

The corners are cut rather than composited for a measured reason: this
machine's surface advertises exactly one alpha mode, `Opaque`, so there is no
alpha to round with. A SHAPE region is 1-bit, so the curve is hard-edged rather
than antialiased. A Wayland session would composite it properly.

## Design

The panel's visual spec is [`docs/design/panel.html`](docs/design/panel.html) —
open it in a browser. It renders the proposed and shipping panels side by side
over a busy backdrop and computes every contrast pair from the live DOM, so the
numbers are measured rather than asserted.

The architecture and the behaviour each module owes are in
[`docs/specs/2026-12-31-quick-search-design.md`](docs/specs/2026-12-31-quick-search-design.md).

## How it compares

[`docs/launcher-feature-matrix.md`](docs/launcher-feature-matrix.md) sets quick
beside **Vicinae**, **Ulauncher** and **Albert**, feature by feature. A tick in
the quick column means reachable at runtime today — code that exists but has no
caller is marked absent, because to a user it is. It is a map of where this
project stands, including the places it is plainly behind.

## Status and limitations

Working, and used daily on the machine it was built on. 153 tests pass, and
CI builds the whole toolchain from scratch on a clean Ubuntu runner — so the
install steps above are verified, not just written down.

Knowingly unfinished:

- **No `$PATH` command search.** `Kind.Command` has a weight, a section label
  and a launch plan, but nothing constructs one — it exists only in tests.
- **No session actions** (lock, log out, suspend). `apps.system_items` builds
  five verified `gdbus` items and is called only by its own test.
- No icons yet for applications or settings panes.
- Matched characters are not highlighted.
- No "no results" row, and no inline error when a launch fails.
- <kbd>Ctrl</kbd>+<kbd>C</kbd> cannot copy: clipboard writes need a `ui.Window`
  the runner never hands out, so it wants real X11 selection ownership.
- The file index refreshes on a five-minute timer rather than through inotify.
- Rounded corners are hard-edged; see above.
- **X11 only.** Wayland needs a different hotkey path and placement story.

## Contributing

Bug reports, ideas and patches are welcome — see
[CONTRIBUTING.md](CONTRIBUTING.md) for the workflow, the house style, and how
to run the tests. By participating you agree to the
[Code of Conduct](CODE_OF_CONDUCT.md).

## License

[MIT](LICENSE) © 2026 Ch Waleed.

This project links [Blood](https://github.com/anomalyco/blood)'s `ui`, `fuzzy`
and standard library (MIT) and, at runtime, `libwgpu_native` from
[wgpu-native](https://github.com/gfx-rs/wgpu-native) (MIT or Apache-2.0) and
system libraries `libxcb`, `xkbcommon`, FreeType, HarfBuzz and Fontconfig.
Their licenses are their own and are not restated here.
