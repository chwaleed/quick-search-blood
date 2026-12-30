# quick — Spotlight-style launcher for Linux, in Blood

Design spec, 2026-12-31.

## 1. Goal

Press Ctrl+Space anywhere. A borderless panel appears centered near the top of
the screen. Type. Results appear live, grouped and ranked. Enter acts on the
selected one. Escape dismisses. The whole thing feels instant.

Target: behavioral parity with macOS Spotlight for apps, files, folders,
calculator, and commands.

### Non-goals for v1

File *content* search, email/contacts/messages/music, image thumbnails in the
preview pane, Wayland support, and any GUI settings panel. Each is listed with
its upgrade path in §14.

## 2. Process model

A single binary, `quick`, with subcommands.

| Command | Behavior |
|---|---|
| `quick daemon` | Resident. Builds the index, opens the panel hidden, waits on signals and window events. |
| `quick toggle` | Reads the pidfile, sends `SIGUSR1`, exits. Bound to Ctrl+Space. |
| `quick reindex` | Sends `SIGUSR2`; the daemon rebuilds the file index. |
| `quick install` | Writes the GNOME keybinding and the autostart entry. Idempotent. |
| `quick uninstall` | Removes both. |
| `quick --version` | Prints version and exits. |

**Why signals rather than a socket.** `std.sys.signals` provides a watcher that
coalesces repeated `SIGUSR1` into a single read and exposes a pollable fd.
`ui.app.Shell.fd(fd, msg)` binds that fd to a message declaratively, so the
runner wakes the loop and delivers it with no manual `watch_fd`/`rearm`. The
toggle path costs one `kill(2)` and no protocol, no port, no authentication
surface, and no parsing of untrusted bytes. `quick toggle` is the only thing on
the hot path and it does one syscall before exiting.

Visibility and placement are likewise declarative: `WindowKind.FloatingPanel`
exposes `visible`, `size` and `origin` as reactive fields that the runner diffs
each turn, so showing the panel is `state.visible = true` and nothing else. The
daemon owns the `SignalWatcher` (a `linear` value) in its own loop around
`Runner.next`, draining it between turns and toggling once per signal received,
so two fast presses open and then close rather than collapsing into one.

**State files** under `$XDG_RUNTIME_DIR/quick/` (falling back to
`$XDG_CACHE_HOME/quick/`):

- `daemon.pid` — the running daemon's pid.
- `frecency.json` — launch counts and last-launch timestamps. Survives reboot,
  so it lives under `$XDG_DATA_HOME/quick/` instead.

### Lifecycle edges

- **Stale pidfile.** `toggle` gets `ESRCH` from `kill`, concludes the daemon is
  gone, starts it, and shows the panel. The user never manages the daemon.
- **Double start.** `daemon` refuses to start when a live pidfile exists.
- **Clean exit.** `SIGTERM`/`SIGINT` remove the pidfile and flush frecency.
- **Missing renderer.** `ui.run` returns `2`; the daemon exits with a message
  naming `BLOOD_CC` and the wgpu prefix rather than dying silently.

## 3. The hotkey

`quick install` writes a GNOME custom keybinding via `gsettings`:

```
org.gnome.settings-daemon.plugins.media-keys custom-keybindings
  → append '/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/quick/'
    name    'quick'
    command '<prefix>/quick toggle'
    binding '<Control>space'
```

Install is idempotent: it reads the existing list, and appends its path only if
absent. Ctrl+Space is verified free on this machine — GNOME's input-source
switcher uses Super+Space, and ibus agrees.

Autostart goes to `~/.config/autostart/quick.desktop` with
`Exec=<prefix>/quick daemon`.

**Known risk — resolved by Milestone 1, and it did bite.** `pkg/ui`'s X11
backend computes `override_redirect = no_key || is_overlay` and only sets
`_NET_WM_WINDOW_TYPE` when one of those holds. A `FloatingPanel` with
`focus: .Activating` is therefore left as a plain managed window: it takes
keyboard focus, but mutter decorates it with a title bar. The library's X11 path
offers undecorated *or* focusable, not both.

The fix is `x11_panel.c`, a small xcb shim in this package:

- `quick_x11_style` finds our own top-level by `_NET_WM_PID` and strips
  decorations via `_MOTIF_WM_HINTS`, plus `_NET_WM_STATE_ABOVE`,
  `SKIP_TASKBAR` and `SKIP_PAGER`. It must run **before the window is first
  mapped** — setting these on a mapped window makes mutter withdraw and remap
  it, which desyncs `ui`'s declarative `visible` state.
- `quick_x11_present` moves and raises the panel and sends a source-2
  (`pager`) `_NET_ACTIVE_WINDOW` message. Source 2 is the indication mutter
  honors without a user-input timestamp; a plain map after the decorations are
  gone is refused by focus-stealing prevention.

Measured result: panel at (600, 237) on a 1920×1080 screen — the computed
center — 720×72, undecorated, `_NET_ACTIVE_WINDOW` equal to its own id, and
Escape delivered to the app, hiding it and returning focus to the previous
window.

## 4. The panel

`SurfaceMode.FloatingPanel { start_hidden: true, focus: .Activating }`, created
once at daemon start and shown and hidden with `Window.set_visible`. The GPU
surface, font atlas, and index all stay warm, which is what makes reopening
instant.

### Geometry

| Property | Value |
|---|---|
| Width | 720 pt, fixed |
| Query field height | 64 pt |
| Result row height | 44 pt |
| Category header height | 26 pt |
| Max visible rows | 9, then the list scrolls |
| Corner radius | 12 pt |
| Horizontal position | centered on the monitor holding the pointer |
| Vertical position | top edge at 22% of monitor height — Spotlight's proportion, not centered |

Placement uses `Window.set_panel_origin` after reading `DisplayMetrics`. X11
advertises `CAP_PANEL_ORIGIN`, so placement is exact. The panel height is
recomputed each frame from the result count, so an empty query shows just the
field.

### Visual design

Dark, matching Spotlight's weight rather than its exact palette.

| Element | Value |
|---|---|
| Panel background | `#1E1E1E` at 96% opacity |
| Border | 1 pt `#3A3A3A` |
| Query text | 28 pt regular, `#F5F5F5` |
| Placeholder | `Search`, `#7A7A7A` |
| Category header | 11 pt semibold, letter-spaced, `#8A8A8A` |
| Row title | 15 pt, `#EDEDED` |
| Row subtitle | 12 pt, `#8A8A8A`, right-aligned, ellipsized from the left for paths |
| Selected row | `#0A84FF` fill, white text, 8 pt radius |
| Matched characters | semibold, `#FFFFFF` — the fuzzy match positions are highlighted |

### Window states

1. **Hidden** — the default. Zero frames drawn, zero GPU work.
2. **Empty** — visible, query empty. Field only. No results list.
3. **Results** — one or more groups rendered.
4. **No matches** — a single muted row: `No results for "<query>"`.
5. **Error** — an inline red row under the field when an action fails, e.g.
   `Could not launch Firefox`. Cleared on the next keystroke. The panel stays
   open so the failure is visible.

## 5. Keyboard map

Complete and final for v1.

| Key | Action |
|---|---|
| Printable | Insert at cursor, re-filter |
| `Backspace` / `Delete` | Edit query, re-filter from the full set |
| `Left` / `Right`, `Home`, `End` | Move the text cursor |
| `Ctrl+A` | Select all query text |
| `Ctrl+U` | Clear the query |
| `Down` / `Ctrl+N` | Move selection down, no wrap |
| `Up` / `Ctrl+P` | Move selection up, no wrap |
| `Page Down` / `Page Up` | Move by the visible page |
| `Enter` | Activate the selected result, then hide |
| `Ctrl+Enter` | Open the containing folder (files and folders only) |
| `Ctrl+C` | Copy — calculator result, or the file's full path |
| `Tab` | Complete the query to the selected result's title |
| `Escape` | Clear the query if non-empty; otherwise hide |
| Click outside / focus lost | Hide, discarding the query |
| Click a row | Activate it |

Selection resets to the top hit on every query change.

## 6. Content sources

### 6.1 Applications

Parsed from `.desktop` files in `$XDG_DATA_DIRS/applications` and
`$XDG_DATA_HOME/applications`, later directories overriding earlier ones by
desktop-file id.

Parsing rules, applied in this order:

1. Read only the `[Desktop Entry]` group. Ignore all `[Desktop Action *]`
   groups in v1.
2. Skip when `Type` is not `Application`.
3. Skip when `NoDisplay=true` or `Hidden=true`.
4. Skip when `TryExec` is set and the named binary is not found on `$PATH`.
5. Skip when `OnlyShowIn` is set and lists none of the desktop names in
   `$XDG_CURRENT_DESKTOP`, or when `NotShowIn` lists any of them. Read from the
   environment rather than hardcoding `GNOME`, so the index stays correct if the
   session changes.
6. Title from the best `Name[xx]` match against `$LANG`, falling back to `Name`.
7. Subtitle from `Comment`, falling back to `GenericName`.
8. Extra match keys from `Keywords` and `StartupWMClass`, so "browser" finds
   Firefox and "sheet" finds LibreOffice Calc.
9. `Exec` field codes `%f %F %u %U %d %D %n %N %i %c %k %v %m` are stripped;
   `%%` becomes a literal `%`.
10. `Terminal=true` means launch under the user's terminal.

A malformed file is skipped with a note to stderr. It never aborts the scan.

### 6.2 Files and folders

A walk of `$HOME` using the `walk` package, indexing basenames and full paths.

Excluded: every dotted directory, plus `node_modules`, `__pycache__`, `venv`,
`.venv`, `target/debug`, `target/release`, `build`, `dist`, `vendor`,
`.local/share/Trash`, `snap`, and anything matched by a user-editable
`~/.config/quick/ignore` (one glob per line). Symlinks are not followed, which
also bounds cycles.

Folders rank above files of equal score, matching Spotlight.

### 6.3 Calculator

Evaluated on every keystroke. When the whole query parses as an expression, the
result becomes the top hit in its own `Calculator` group, above everything else.
A bare number or a single identifier does not count, so typing `2` or `pi` does
not shove a result above the apps.

Grammar:

```
expr    := term (('+' | '-') term)*
term    := power (('*' | '/' | '%' | '×' | '÷') power)*
power   := unary ('^' power)?            // right associative
unary   := ('-' | '+')? postfix
postfix := primary ('!' )?               // factorial, integers 0..20
primary := number | const | call | '(' expr ')'
call    := ident '(' expr (',' expr)* ')'
number  := digits ('.' digits)? ([eE] [+-]? digits)?   // also 0x…, 0b…
const   := 'pi' | 'e' | 'tau'
```

Functions: `sqrt cbrt abs floor ceil round min max log log2 log10 ln exp
sin cos tan asin acos atan sinh cosh tanh`. Trig takes radians; `sind`, `cosd`,
`tand` take degrees.

Unit conversion via `<value> <unit> to <unit>` or `in` instead of `to`:
length (mm cm m km in ft yd mi), mass (mg g kg t oz lb st), temperature
(c f k), data (b kb mb gb tb kib mib gib tib), time (ms s min h d wk).
Conversion between different dimensions is an error, not a zero.

Output formatting: up to 10 significant digits, trailing zeros trimmed, thousands
separators for the integer part. Division by zero, overflow, and unknown
identifiers all produce no calculator row rather than an error row — the query is
simply not an expression.

### 6.4 Shell commands

Executable basenames from every `$PATH` directory, deduplicated, ranked below
apps and files because they are the noisiest source.

In addition, a query starting with `>` is treated as a literal command line: the
top hit becomes `Run: <rest>` and Enter executes it with `$SHELL -c`. This is the
deliberate, visible way to run arbitrary commands — the `>` prefix means you
cannot run something by accident while looking for a file.

### 6.5 Web search

Always the last group, always exactly one row: `Search the web for "<query>"`,
which opens the default browser at the configured engine. Never ranked above
anything local, so it is a fallback rather than a competitor.

## 7. Ranking

One scoring pass produces an `i64` per candidate; results sort by score
descending, then by title length ascending, then by title lexicographically, so
ordering is total and stable.

| Component | Points |
|---|---|
| Exact title match, case-insensitive | +1000 |
| Title starts with the query | +500 |
| Word-boundary initials match, e.g. `vsc` → `Visual Studio Code` | +300 |
| Title contains the query as a substring | +200 |
| Subsequence match | `fuzzy` package score, 0..150 |
| Kind weight | App +100, Settings +80, Folder +40, File +30, Command +20 |
| Frecency | `+min(200, 40 * ln(1 + launches))`, halved every 30 days since last use |
| Path depth penalty, files only | `-2` per path component |

The calculator row and the web-search row bypass scoring entirely: one is pinned
first, the other last.

### Incremental narrowing

The reason this stays fast at 150k items.

Each item carries a 64-bit presence mask: one bit per `a-z`, one per `0-9`,
and one for "other". A query whose mask has bits outside an item's mask cannot
match it as a subsequence, so a single `AND` rejects most of the index before any
string work happens.

Then: when a keystroke *appends* to the query, only the previous candidate set is
rescored. This is sound for subsequence matching — if `q` is not a subsequence of
`s`, neither is `q + c`. Backspace, paste, and selection-replace rebuild from the
full set, which is the rare case.

## 8. Index lifecycle and budgets

| Index | Built | Refreshed |
|---|---|---|
| Apps | daemon start, synchronously | on show, if any application directory's mtime changed |
| `$PATH` commands | daemon start, synchronously | same check, same moment |
| Files | daemon start, in a background task | `quick reindex`, and every 10 minutes while idle |

Budgets, enforced by benchmarks in `bench/`:

| Metric | Budget |
|---|---|
| `toggle` → panel visible, warm | < 50 ms |
| Keystroke → frame, 150k items | < 8 ms p99 |
| App index build, 168 entries | < 40 ms |
| File index build, 150k paths | < 5 s |
| Resident memory, 150k paths | < 40 MB |
| Resident CPU while hidden | ~0% — the loop blocks on fds; the only wakeup is the 10-minute reindex tick |

File paths are stored as one byte arena plus `(offset, len)` pairs rather than
150k separately allocated strings, which is what keeps memory inside that budget.

## 9. Actions

| Item kind | Enter | Ctrl+Enter |
|---|---|---|
| Application | spawn the parsed `Exec`, detached via `std.sys.spawn_io` | — |
| Terminal application | spawn under the user's terminal | — |
| File | `xdg-open <path>` | open the containing folder |
| Folder | open the file manager at the path | open the parent |
| Calculator | copy the result to the clipboard | — |
| Command | run via `$SHELL -c` | — |
| Web search | open the browser at the search URL | — |

Every launch is detached and fully reparented, so closing the daemon never kills
a launched app. Each successful activation bumps that item's frecency.

## 10. Error handling

- A `.desktop` file that fails to parse is skipped; the scan continues.
- An unreadable directory during the walk is skipped; the walk continues.
- A failed spawn shows the inline error row in §4 and keeps the panel open.
- A corrupt `frecency.json` is discarded and recreated rather than read
  partially.
- The daemon never exits because of a failed query, parse, or launch. The only
  fatal conditions are a failed window open and a lost display connection.

## 11. Testing

Blood's injectable services are the whole reason this is testable without a
screen.

| Unit | How it is tested |
|---|---|
| `calc` | Pure. A table of known expressions, plus a property test that generated expressions never trap and that `a+b == b+a`. |
| `rank` | Pure. Ordering invariants: exact beats prefix beats initials beats substring beats subsequence; frecency breaks ties; the comparator is a total order. |
| Narrowing | Property test: incremental narrowing and a full rescore produce identical result sets for the same query. This is the correctness claim the performance design rests on. |
| `apps` | `provide { std.sys.MemFs }` with fixture `.desktop` contents, one test per parsing rule in §6.1, including the malformed case. |
| `files` | `MemFs` tree asserting every exclusion rule and that symlinks are not followed. |
| `exec` | Argv construction asserted as data; nothing is spawned. Field-code stripping gets its own table. |
| Daemon state machine | Pure `(State, Msg) -> (State, Cmds)`. Toggle, show, hide, query change, selection movement, and focus loss, with no window. |
| `panel` | `Window.headless()` render tests asserting the node tree for each of the five window states. |

`blood test` runs all of it. Only the panel tests need `BLOOD_CC`; everything
else runs under `--engine vm`.

## 12. File layout

```
package.blood
main.blood        arg dispatch; install/uninstall of keybinding and autostart
daemon.blood      lifecycle, signal watcher, show/hide state machine, pidfile
panel.blood       draw function, theme, result rows, highlighting
catalog.blood     the Item type, the byte arena, presence masks
apps.blood        .desktop parsing and $PATH scan
files.blood       home walk with excludes
calc.blood        expression and unit-conversion evaluator
rank.blood        scoring, narrowing, frecency
exec.blood        argv construction and detached launching
```

Nine modules. `calc`, `rank`, and `catalog` are pure; `apps`, `files`, and `exec`
take services; only `panel` and `daemon` touch `ui`.

## 13. Milestones

1. **Focus spike.** A `FloatingPanel` that shows on `SIGUSR1`, receives key
   events, and hides on Escape. Nothing else. This retires the one real
   technical risk in the design.
2. **Apps only.** Parse `.desktop`, rank, launch. The launcher becomes useful
   here.
3. **Calculator.** Pure, no index, immediate payoff.
4. **Files.** The walk, the arena, narrowing, the benchmarks.
5. **Commands and web search.** The `>` prefix and the fallback row.
6. **Polish.** Frecency, match highlighting, Ctrl+Enter, clipboard, inline
   errors, `quick install`.

## 14. Deliberate ceilings

Each of these is a corner cut on purpose, recorded so it is tracked rather than
forgotten. They carry `ponytail:` comments in the code.

| Ceiling | Upgrade path |
|---|---|
| File index refreshes on a timer, not via inotify | Add the `watch` package over the top ~200 directories once staleness actually annoys |
| GNOME-specific hotkey via `gsettings` | Swap in an `XGrabKey` grab through xcb FFI inside `daemon.blood`; nothing else depends on it |
| X11 only | The Linux host already falls back from Wayland; GNOME's Wayland session ignores panel placement, which is why X11 is first |
| No preview pane | A right-hand pane reading metadata for the selected row; thumbnails need an image decode path |
| No file content search | Needs an inverted index and a real storage layer — a separate project |
| Filename matching is byte-wise ASCII-folded | Unicode case folding and accent stripping via `std.text` when non-ASCII filenames come up |
