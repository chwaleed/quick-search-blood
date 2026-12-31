# quick

A Spotlight-style launcher for GNOME on X11, written in [Blood](https://github.com/anomalyco/blood).

Press <kbd>Ctrl</kbd>+<kbd>Space</kbd>. A borderless panel appears centered near
the top of the screen. Type. Results rank live. <kbd>Enter</kbd> acts on the
selected one, <kbd>Esc</kbd> dismisses.

It searches installed applications, files and folders, `$PATH` commands, and
evaluates arithmetic and unit conversions inline.

## Why it feels instant

The window is created **once**, at login, and kept hidden with its GPU surface,
font atlas and index all warm. Opening the panel is one `set_visible`, not a
process start — so there is no Vulkan device init, no index load, and no cold
start on the path between your keypress and a visible panel.

<kbd>Ctrl</kbd>+<kbd>Space</kbd> runs `quick toggle`, which sends `SIGUSR1` to
the daemon and exits. That is one `kill(2)` on the hot path: no socket, no port,
no protocol, and no parsing of untrusted bytes.

## Install

Needs Clang 19+ and `wgpu-native` v29 — see [CLAUDE.md](CLAUDE.md) for why and
where.

```sh
BLOOD_CC=/usr/bin/clang-19 blood build quick.main -o quick
./quick install     # binds Ctrl+Space and adds the autostart entry
./quick daemon      # or just log out and back in
```

`install` is idempotent and preserves any custom shortcuts you already have.
`./quick uninstall` removes both the binding and the autostart entry.

## Commands

| Command | What it does |
|---|---|
| `quick daemon` | Resident. Builds the index, opens the hidden panel, waits. |
| `quick toggle` | Shows or hides the panel. Bound to Ctrl+Space. |
| `quick install` | Writes the GNOME keybinding and the autostart entry. |
| `quick uninstall` | Removes both. |

## Keys

| Key | Action |
|---|---|
| <kbd>↓</kbd> / <kbd>↑</kbd> | Move the selection |
| <kbd>Ctrl</kbd>+<kbd>N</kbd> / <kbd>Ctrl</kbd>+<kbd>P</kbd> | The same, without leaving the home row |
| <kbd>PgDn</kbd> / <kbd>PgUp</kbd> | Move a whole visible page |
| <kbd>Tab</kbd> | Complete the query to the selected title and keep typing |
| <kbd>Enter</kbd> | Open the selected result |
| <kbd>Ctrl</kbd>+<kbd>Enter</kbd> | Open the folder containing it |
| <kbd>Esc</kbd> | Clear the query, or hide when already empty |
| Click outside | Hide, the way Spotlight does |

## What it learns

Every launch is recorded with a decayed count — a 30-day half-life, one float
and one timestamp per item, no visit history. That weight becomes a ranking
bonus *inside* a match tier, so what you use often wins ties but can never
beat a better match: typing a full name still finds that name, however often
you have opened something else.

An empty panel offers the six things you launch most, so Ctrl+Space followed
by <kbd>Enter</kbd> reopens what you had. Spotlight shows nothing here; every
launcher people call fast shows recents, because the common case is reopening
something.

History lives in `~/.local/share/quick/frecency.tsv` and is yours to delete.

## Layout

| File | Role |
|---|---|
| `main.blood` | Argument dispatch, the daemon loop, and the show/hide state machine |
| `panel.blood` | The query field, result rows, and panel geometry |
| `catalog.blood` | The `Item` type and the character presence mask |
| `apps.blood` | `.desktop` parsing |
| `files.blood` | The home-directory filename index |
| `calc.blood` | Expression and unit-conversion evaluator |
| `rank.blood` | Scoring, with incremental narrowing while you type |
| `frecency.blood` | Decayed launch counts, feeding the ranking bonus |
| `exec.blood` | Argv construction and detached launching |
| `install.blood` | The Ctrl+Space binding and autostart entry |
| `x11_panel.c` | Window properties `pkg/ui` does not set for a focusable panel |

`calc`, `rank`, `catalog`, `frecency` and `panel` are pure; `apps`, `files`,
`exec` and `install` take injectable services. So nearly everything is testable
without a screen:

```sh
blood test --engine vm      # no GPU toolchain, no window
```

The design, including the behavior each module owes, is in
[`docs/specs/2026-12-31-quick-search-design.md`](docs/specs/2026-12-31-quick-search-design.md).

## Status

Working, and used daily on the machine it was built on. The panel, the hotkey
path, launching applications and settings panes, opening files and folders, the
calculator, frecency ranking and the installer all work. 111 tests pass.

Knowingly unfinished: matched characters are not highlighted; there is no
"no results" row and no inline error when a launch fails; <kbd>Ctrl</kbd>+<kbd>C</kbd>
cannot copy yet, because clipboard writes need a `ui.Window` the runner never
hands out and so want real X11 selection ownership; the file index refreshes on
a timer rather than through inotify; and this is X11 only. The spec's
"Deliberate ceilings" section explains each one and its upgrade path.
