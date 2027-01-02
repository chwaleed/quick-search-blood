<!--
  How this document was made, so its ticks can be trusted or challenged.

  Three agents researched Vicinae, Ulauncher and Albert from their own docs,
  sites and source. A fourth read THIS repository and inventoried what is
  actually wired up, ignoring the README and the design spec, which describe
  intent. A fifth merged them. A sixth then re-checked every claim made about
  `quick` against the source and found nine errors, all corrected here.

  Nothing was installed to produce this. Where a claim about a rival rests on
  behaviour rather than documentation it is marked as such.

  A tick for `quick` means reachable at runtime today. Code that exists but
  has no caller is a dash, with the stub named, because to a user it is absent.

  Assessed 2026-12-31 against commit ec1fbdf.
-->

# Launcher feature matrix — Vicinae vs Ulauncher vs Albert vs quick

Scope: Linux desktop launchers, assessed 2026-12-31. The quick column reflects only what the code-read audit confirms is *wired up and reachable at runtime*. Code that exists but has no caller is marked `–` with the stub named in Notes, because to a user it is absent.

Legend: ✓ present · – absent · *partial* with the qualification.

**Updated after implementation.** Eight features were built against this
matrix; their rows now read ✓, except cancellable queries, which is honestly
*partial* — the scan is sliced and resumable but nothing abandons it yet.

---

## What quick already does well

Stated flat, no inflation. quick is ~5,900 lines against three projects that are one to three orders of magnitude larger, so the honest claim is narrowness done carefully, not breadth.

1. **Dismissal and focus correctness on X11.** `quick_x11_is_active` asks `GetInputFocus` and walks parents rather than trusting `_NET_ACTIVE_WINDOW`, and `had_focus` gates the map→focus race. Vicinae needs a separate GNOME Shell extension to get focus-loss dismissal on GNOME at all; Ulauncher's equivalent is a `grab_mouse_pointer` X11 workaround plus a Mutter-specific hack. quick's is the most direct implementation of the three on this platform.
2. **Deterministic result ordering.** `rank.ahead` defines a strict total order (score → shorter title → title), so rows cannot swap between keystrokes. None of the three documents this property; it is the difference between a launcher you can type into blind and one you have to look at.
3. **Incremental narrowing that is actually incremental.** `is_append` → `matching_within` over the previous untruncated candidate set, with scores carried on candidates so `top` never rescores. Albert gets there with an inverted bigram index; Ulauncher rescores every keystroke.
4. **GNOME settings panes as first-class results.** quick deliberately un-hides `NoDisplay` entries whose `Categories` contain `X-GNOME-Settings-Panel`, labels them `SETTINGS`, and floors their keyword hits at `T_WORD`. Ulauncher's only equivalent is `disable_desktop_filters`, which is all-or-nothing; Albert has `ignore OnlyShowIn/NotShowIn`, which is a different filter. On GNOME this is a real advantage.
5. **Hotkey installation that checks for collisions.** `install.choose_binding` reads `switch-input-source`, `switch-input-source-backward` and the ibus hotkey triggers, and falls back to `<Control><Alt>space` when Ctrl+Space is taken — then says so. Ulauncher writes the same gsettings key with no collision check; Albert and Vicinae grab the key themselves and only report failure after the fact.
6. **The panel does not reflow.** `panel.height_for` counts headers at the worst case over all scroll positions, and `settle_height` grows but never shrinks while a query is live. The window height is therefore a function of result count alone, not of selection. Nobody else makes this guarantee.
7. **A calculator that refuses rather than guesses.** Bare numbers, trailing garbage, unmatched parens, domain errors and anything past `MAX_NEST` all produce *no row* instead of a wrong one. Ulauncher's whitelisted-AST evaluator is comparable in spirit but shows an error row; Vicinae and Albert delegate to full CAS backends. Note `MAX_NEST` is not a nesting depth: `p.nest` counts up on every operand and never decrements, so a flat `1+1+1+…` past 128 terms is refused too.
8. **Query→action pair learning.** `frecency` keeps two key spaces — plain action, and `query\u{1f}action` — so "ff" learning Firefox is separate from Firefox's global frecency. Albert has MRU/MFU, Ulauncher has decaying per-app rankings; neither keys on the query that produced the launch.

---

## Search sources

| Feature | Vicinae | Ulauncher | Albert | quick | Notes |
|---|---|---|---|---|---|
| XDG application search | ✓ | ✓ | ✓ | ✓ | quick scans user dir then `$XDG_DATA_DIRS`, dedup by filename, **flat `Fs.list` — no recursion into subdirectories**. |
| Desktop-entry `Actions=` sub-entries | ✓ | ✓ (v6) | – | – | e.g. "New Private Window". Albert exposes "Open desktop entry" instead. |
| Localized `Name[xx]` by `$LANG` | ✓ | ✓ | ✓ | ✓ | quick ranks locale candidates via `apps.locales_from`. |
| `Keywords` / `StartupWMClass` as match text | ✓ | ✓ | ✓ | ✓ | quick treats both as `extra`; Albert adds GenericName/Exec/acronyms as options. |
| `TryExec` filtering | ✓ | ✓ | ✓ | ✓ | quick resolves `TryExec` against `$PATH` — but `apps.on_path` returns true for an *empty* `TryExec`, so an entry whose `Exec` binary is missing is still indexed and still launches into nothing. |
| GNOME settings panes | – | *partial* (`disable_desktop_filters`, all-or-nothing) | *partial* (ignore OnlyShowIn/NotShowIn) | ✓ | quick's one unambiguous source advantage. |
| Indexed file search | ✓ (own indexer process) | – (31 extensions fill the gap) | ✓ (per-root, MIME-filtered, dirs only by default) | ✓ | quick: BFS over `$HOME`, 300k cap, priority folders boosted, dotfiles and `node_modules`-class dirs pruned, symlinks skipped. |
| Live filesystem watching | ✓ | n/a | *partial* (opt-in `QFileSystemWatcher`) | ✓ | `pkg/watch` (inotify), drained every daemon turn. A new directory is walked, not just recorded, because inotify cannot report what was created inside it before the watch existed. A burst over `MAX_INCREMENTAL`, or a kernel overflow, falls back to a full re-walk. 8,125 kernel watches for 8,131 indexable directories here. |
| File content search / preview | *partial* (preview, category filters) | – | – | – | |
| Full-path matching (not just basename) | ✓ | n/a | ✓ (option) | – | quick matches basename only; the path is substituted at render time. |
| Path browser (`~`, `/`, Tab-complete) | – | ✓ | ✓ | ✓ | A query starting `/` or `~/` matches full paths by component. Tab completes to the longest unambiguous prefix, falling back to the best single candidate, with a trailing `/` on a directory so the next Tab descends. Completion reads the live filesystem, so it reaches un-indexed paths too. No inline ghost text: it was built, shipped and then removed — it committed to one candidate while the selected row showed another, so Tab and Enter visibly disagreed. |
| Files outside `$HOME` | ✓ (configurable roots) | ✓ (typed path) | ✓ (configurable roots) | ✓ | One absolute path per line in `~/.config/quick/roots`, walked with the same exclusions and the REMAINING item budget, so ten roots cannot multiply the memory ceiling. A missing root is skipped silently. |
| Hidden / dotfiles | ✓ (option) | ✓ (on dot prefix) | ✓ (option) | – | Every dotted name is skipped, file or dir. |
| `$PATH` binaries / run arbitrary command | *partial* (script commands, dmenu) | ✓ (`#!` shortcuts) | ✓ (`>` trigger) | *partial* | `> cmd` runs any command line in a terminal, with `dir > cmd` choosing where. `$PATH` is still not *browsed*, so a bare `htop` does not autocomplete — you type `> htop`. |
| Web-search fallback row | ✓ (quicklinks) | ✓ (`is_default_search`) | ✓ (11 engines, fallback flags) | *partial* | quick always appends one Google row; not configurable, no bang syntax. |
| Browser bookmarks / history | ✓ | – (21 extensions) | ✓ (Chromium + Firefox) | – | |
| Browser tabs | ✓ (WebExtension + native messaging) | – | – | – | |
| Clipboard history as a source | ✓ | – | ✓ | ✓ | Owns the X11 CLIPBOARD selection in `x11_panel.c` and polls the owner every 2s (XFIXES headers are absent here). **Memory only, deliberately** — clipboards carry passwords, and persisting them to a plaintext file in `$HOME` would be a liability dressed as a feature. |
| Running windows as a source | ✓ | *partial* (raise-on-launch only) | *partial* (`x_window_switcher` Python plugin) | – | |
| Session / power actions | ✓ | – | ✓ | ✓ | Lock, suspend, log out, restart, power off. **Guarded**: three characters AND a word-prefix match, so `po` + Enter cannot power the machine off. |
| Trash | ✓ | – | ✓ | ✓ | Shift+Delete, via `gio trash`. Files and folders only; never reachable from a bare Enter. |
| Emoji / Unicode | ✓ | – | ✓ (Python plugin) | – | |
| Snippets | ✓ | – | ✓ | – | |
| Offline docsets (Dash/Zeal) | – | – (extension) | ✓ | – | |
| Calculator in root search | ✓ | ✓ | ✓ | ✓ | quick pins the calc row first. |
| Empty-query recents | ✓ | *partial* (`max_recent_apps`, default 0) | *partial* (usage score only) | ✓ | quick shows up to 6 previously-launched items, grouped by kind. |

## Matching and ranking

| Feature | Vicinae | Ulauncher | Albert | quick | Notes |
|---|---|---|---|---|---|
| Prefix / word-start matching | ✓ | ✓ | ✓ | ✓ | quick tiers: exact 7000 / prefix 6000 / word 5000. |
| Subsequence ("fuzzy") matching | ✓ | ✓ | ✓ (opt-in per handler) | ✓ | quick: `T_SUBSEQ` 2000 + 0–99 tightness. |
| Initials / acronym matching | *partial* (undocumented matcher) | *partial* (word-start char groups) | ✓ (explicit option + CamelCase split) | ✓ | quick: `T_INITIALS` 4000, queries ≥2 chars. |
| Separator-insensitive ("wifi" → "Wi-Fi") | *partial* | *partial* (Unicode normalize only) | ✓ (`ignore_underscore`, diacritics) | ✓ | quick precomputes a `squashed` form; squashed exact/prefix keep exact/prefix tier. |
| Multi-token, order-free | *partial* | *partial* | ✓ (`ignore_word_order`) | ✓ | quick: every token must hit; combined score uses the *weakest* token's tier. |
| Cheap pre-filter before byte work | – | *partial* (shared-char filter at min_score 40) | ✓ (bigram index + min-match count) | ✓ | quick: one AND against a 37-bit character-presence mask per item. |
| Incremental narrowing on keystroke append | – | – | – | ✓ | `matching_within` over the prior untruncated candidate set; backspace/paste fall back to a full pass. |
| Deterministic total ordering | – | – | – | ✓ | Score → shorter title → title. Results cannot reorder mid-type. |
| Frecency / usage ranking | *partial* | ✓ (decay: others × n/(n+3)) | ✓ (MRU/MFU switch, SQLite) | ✓ | quick: exponential decay, 30-day half-life, log bonus capped at 600, pruned below 0.02. |
| Per-query learned pairs | – | *partial* (repeated query re-selects) | – | ✓ | `LEARNED` 2600 — but applied only over the top 24 rows (`ponytail:` noted). |
| Kind weighting | – | – | *partial* | ✓ | App 100 / Setting 80 / Folder 40 / File 30 / Command 20, plus `LAUNCHABLE` 1500 for App+Setting. |
| Per-kind result caps / sectioning | – | – | – | ✓ | `MAX_RESULTS` 24, `MAX_PER_KIND` 4, grouped under section headers. |
| Trigger prefixes / keywords | ✓ | ✓ (mandatory for extensions) | ✓ (per-handler, user-editable) | – | quick has no triggered mode at all; one global query space. |
| Fallback handlers on no match | ✓ (configurable) | ✓ | ✓ (user-sortable) | *partial* | quick's web row is always last, so "no results" is unreachable — and therefore so is a real empty state. |
| Match highlighting in results | ✓ | ✓ (LCS table) | – | ✓ | The matched run is drawn at `FACE_SEMIBOLD`. Weight, not colour: the title already sits at the top of the panel's range, so a brighter ink measured 1.12:1 against its surround and rendered as nothing. |
| User-configurable match strictness | *partial* | – | ✓ (per-handler fuzzy checkbox, 25% tolerance) | – | |
| Cancellable / async queries | ✓ | ✓ (debounce, streamed results) | ✓ (QCoro, stop predicate) | *partial* | The scan is now sliced and resumable (`rank.matching_from`), which is the hard half, and a sliced scan provably finds what one pass finds. But `refresh` still drives every slice to completion: there is no way to peek the message queue mid-scan, so nothing is abandoned yet. Finishing it means holding scan state across daemon turns and streaming rows in. |

## Actions

| Feature | Vicinae | Ulauncher | Albert | quick | Notes |
|---|---|---|---|---|---|
| Launch application | ✓ | ✓ | ✓ | ✓ | Detached: own session/group, null stdio, `cwd=$HOME`. |
| `Terminal=true` handling | ✓ (xdg-terminal-exec spec) | ✓ (remap table) | ✓ (heuristic list) | ✓ | quick: `$TERMINAL` → `x-terminal-emulator` → gnome-terminal → konsole → xterm, trying each. The same path runs `>` commands, with the working directory set per item. |
| Correct `Exec=` quoting / field codes | ✓ | ✓ | ✓ | ✓ | `exec.argv_of` implements real quote rules; `strip_field_codes` handles `%%`. |
| Focus existing window instead of relaunch | ✓ (configurable default) | ✓ (`raise_if_started`, X11) | – | – | |
| Open file with default handler | ✓ | ✓ | ✓ | ✓ | `xdg-open`. |
| Reveal in file manager | ✓ | – | ✓ | ✓ | Ctrl+Enter calls FileManager1 `ShowItems`, so the file is SELECTED, falling back to opening the parent where that interface is absent. |
| Copy path / copy item to clipboard | ✓ | ✓ | ✓ | ✓ | **Ctrl+Insert**, not Ctrl+C: the query field consumes every `Char` key. Copies the path, the command, the clip, or the calculator answer. No xclip — the daemon owns the selection itself; verified by pasting into xclip and GTK, UTF-8 intact. |
| Copy calculator result | ✓ | ✓ (Enter) | ✓ | – | **Enter on a calc row discards the answer.** `main.activate` returns `""` for `.Calc`, but the daemon loop then hides the panel and clears the query regardless, so the result and the expression are both lost. `exec.plan`'s own comment claims "the panel copies the result to the clipboard instead". Nothing does. |
| Trash / delete | ✓ | – | ✓ | ✓ | Shift+Delete, `gio trash`. |
| Paste into focused window | ✓ (setcap'd input server) | – | ✓ (xdotool, X11 only) | – | |
| Multiple actions per result | ✓ (ActionPanel) | *partial* (one alternate via Alt+Enter) | ✓ (ordered action list) | *partial* | quick has exactly two: Enter and Ctrl+Enter (reveal, File/Folder only). |
| Activate without closing | ✓ | ✓ (`ExtensionCustomAction`) | ✓ (Ctrl+Shift+Return) | – | |
| Mouse click to activate | ✓ | ✓ | ✓ | ✓ | quick's click **selects and launches in one press** — no select-then-confirm. |
| Tab completion of the selected item | ✓ (argument fill) | *partial* | ✓ (loosely-defined input action) | *partial* | quick replaces the query with the selected title and re-searches; refused for `.Calc` and `.Web`. |
| Launch-failure reporting | ✓ | *partial* | ✓ (caught, translated, shown) | – | **`exec.run_argv` and `exec.reason` have no caller.** (`main.reveal` and the frecency save do `eprintln` on failure, but nothing reaches the panel.) A dead `Exec=` closes the panel silently. |

## Interface

| Feature | Vicinae | Ulauncher | Albert | quick | Notes |
|---|---|---|---|---|---|
| Borderless centred panel | ✓ | ✓ (750px) | ✓ | ✓ | 720pt wide, top edge at 22% of screen height. |
| Rounded corners | ✓ | ✓ (CSS) | ✓ (configurable radius) | ✓ | X11 SHAPE, one rectangle per scanline over raw `xcb_send_request`; without SHAPE the window rect is square but the painted body keeps `DRAW_RADIUS` 8pt. The cut is 1-bit, so the curve is hard-edged: the surface advertises only `Opaque` alpha, so there is no alpha to round with. |
| Drop shadow | ✓ | ✓ (`window_shadow`) | ✓ (size + offset) | ✓ | blur 48, dy 18, alpha 0.55. |
| Icons in results | ✓ | ✓ | ✓ (configurable size) | – | **No icons anywhere.** The single largest perceptual gap. |
| Section headers | ✓ | – | – | ✓ | `CALCULATOR / APPLICATIONS / SETTINGS / FOLDERS / FILES / COMMANDS / WEB SEARCH`. |
| Subtitle / description line | ✓ | ✓ | ✓ | ✓ | quick elides to 58 bytes keeping the **tail**, cut at a `/`, never mid-UTF-8. |
| Fixed, non-reflowing height | – | – | – | ✓ | Header count computed at worst case over all scroll positions. |
| Scrolling results | ✓ | ✓ (25 rows) | ✓ (configurable + optional scrollbar) | *partial* | 9 visible rows, window follows selection. No scrollbar, no wheel scrolling. |
| Detail / markdown preview pane | ✓ (cmark-gfm + syntax highlighting) | – | – | – | |
| Themes | ✓ (TOML, hot reload, matugen) | ✓ (colors only — GTK limit) | ✓ (light + dark, live switch) | – | quick's palette is hard-coded in `panel.blood`. |
| Swappable frontend | – | – | ✓ (the UI is a plugin) | – | |
| Vim / emacs navigation keys | ✓ | ✓ (`hjkl` aliases) | ✓ (both Ctrl+HJKL and Ctrl+NP) | *partial* | quick binds Ctrl+N / Ctrl+P only. |
| Page up / page down | ✓ | ✓ | ✓ | ✓ | ±9 rows, saturating. |
| Jump-to-nth-result keys | – | ✓ (Alt+1…9a…z) | – | – | |
| Escape clears then dismisses | ✓ | *partial* (closes, saves query) | ✓ (hides) | ✓ | quick: first Escape clears a non-empty query, second hides. |
| Close on focus out | *partial* (GNOME needs Shell extension) | ✓ (default on) | ✓ (option) | ✓ | |
| Input history | – | *partial* (`auto_resume`) | ✓ (Shift+Up/Down, searchable) | – | |
| "No results" state | ✓ | ✓ | ✓ | – | Unreachable by construction — the web row always terminates the list. |
| Inline error row | ✓ (Toast/Alert) | ✓ | ✓ (messagebox) | – | See `exec.reason`, above. |
| Settings GUI | ✓ | ✓ (native GTK in v6) | ✓ (extensive) | – | quick has no settings surface and no config file. |
| Tray / indicator icon | – | ✓ | ✓ | – | |
| UI localization | ✓ (ja, ar, tr, nl…) | – | ✓ (8 languages) | *partial* | quick localizes *app names* via `Name[xx]`; its own 8 strings are English-only. |

## Extensibility

| Feature | Vicinae | Ulauncher | Albert | quick | Notes |
|---|---|---|---|---|---|
| Plugin / extension API | ✓ (TS + React → native tree) | ✓ (Python, socket) | ✓ (C++ `libalbert` + Python) | – | |
| Extension directory / store | ✓ (own + one-click Raycast) | ✓ (462 published) | ✓ (curated, bundled, peer-reviewed) | – | |
| Script commands (any language) | ✓ (Raycast-compatible directives) | ✓ (`#!` shortcuts) | *partial* (`>` / Python) | – | |
| dmenu / stdin mode | ✓ | – | – | – | |
| User quicklinks with `{query}` | ✓ | ✓ | ✓ (websearch table) | – | |
| Custom search engines | ✓ | ✓ | ✓ (11 defaults, editable) | – | Google is hard-coded in `exec.plan`. |
| Per-extension typed preferences | ✓ | ✓ | ✓ (embedded config widget) | – | |
| Config file | ✓ (`settings.json`, JSONC, imports) | ✓ | ✓ (XDG paths) | – | quick's only tunables are `$TERMINAL`, `$LANG`, XDG vars, `~/.config/quick/roots`, and the `QUICK_LOG` / `QUICK_NO_ROUND` env vars. |
| Declarative packaging (Nix/HM module) | ✓ | – | ✓ (nixpkgs) | – | |
| Dead/declared-unused deps | – | – | – | ✓ *(liability)* | `fuzzy` is declared in `package.blood` and never imported; `rank.blood`'s header explains why it was avoided. |

## System integration

| Feature | Vicinae | Ulauncher | Albert | quick | Notes |
|---|---|---|---|---|---|
| Resident daemon | ✓ (`vicinae server`) | ✓ (`ulauncher.service`) | ✓ | ✓ | `quick daemon`. |
| Pre-created hidden window | ✓ | ✓ | ✓ | ✓ | Avoids the dropped-first-keystrokes failure Ulauncher documents as issue #666. |
| Global hotkey owned by the app | ✓ (X11 grab; per-command hotkeys too) | – (v6 delegates to the DE) | ✓ (XGrabKey) | – | quick delegates to GNOME. |
| Hotkey auto-registration | ✓ | *partial* (GNOME/XFCE/Plasma) | – | ✓ (GNOME) | `install.install` merges into `custom-keybindings` idempotently. |
| Hotkey collision detection | – | – | – | ✓ | Checks input-source and ibus bindings, falls back to `<Control><Alt>space`, and reports it. |
| Per-command / multiple hotkeys | ✓ | – | – | – | |
| Autostart | ✓ (systemd user unit) | ✓ (systemd user unit) | ✓ | ✓ | `~/.config/autostart/quick.desktop`, `NoDisplay=true`. |
| CLI control surface | ✓ (server/theme/fs/ai/dmenu/dictation…) | ✓ (v6: show/toggle/install/…) | ✓ (IPC socket: show/hide/toggle/reload/settings/restart) | *partial* | `daemon \| toggle \| install \| uninstall` only. |
| Pre-fill the query from the CLI | ✓ (`?fallbackText=`) | ✓ (`show <query>`) | ✓ (`albert show "trigger "`) | – | quick's toggle is SIGUSR1 — no payload channel. |
| URL scheme / deeplinks | ✓ (`vicinae://`, `raycast://`) | – | ✓ (`albert://`) | – | |
| Single-instance enforcement | ✓ | ✓ | ✓ (local socket) | – | quick's pidfile is overwritten; nothing stops a second daemon. |
| Daemon liveness verification | ✓ | ✓ | ✓ | ✓ | `toggle` checks `/proc/<pid>/comm == "quick"` before signalling. |
| Desktop notifications | ✓ | – | ✓ (vendored QNotification) | – | |
| Diagnostics / env report | ✓ | ✓ (logs) | ✓ (`albert report`, scoped logging) | ✓ (logs) | `QUICK_LOG=error..trace` to stderr, captured by journald; every line stamped `+SECONDS.mmm` since start, with per-phase and per-keystroke timings at `debug`. No env report. |
| Telemetry | opt-**out** | – | opt-**in** | – | quick sends nothing and has no network code. |
| Distro packaging | ✓ (AUR, COPR, Nix, Gentoo, AppImage, brew, MSI) | ✓ (deb/PPA, rpm, AUR) | ✓ (OBS for 6 distros, AUR, brew, nixpkgs) | – | Build from source, and only with `BLOOD_CC` set, or `ui` silently stubs the renderer. |

## Productivity extras

| Feature | Vicinae | Ulauncher | Albert | quick | Notes |
|---|---|---|---|---|---|
| Arithmetic calculator | ✓ | ✓ | ✓ | ✓ | quick: `+ - * / % ^`, unary, parens, 24 one-arg and 3 two-arg functions, `pi`/`e`/`tau`. |
| Unit conversion | ✓ (Qalculate/Soulver) | – (top extension exists because of this) | ✓ (Qalculate) | *partial* | quick: length, mass, temperature (with offsets), data, time. Cross-dimension yields nothing. |
| Currency conversion | ✓ | – | ✓ | – | Needs a network fetch; quick has none. |
| Date / time arithmetic | *partial* (SoulverCore only) | – | ✓ (datetime + `tz`) | – | |
| Calculator history | ✓ (searchable) | – | – | – | |
| Thousands-separated output | ✓ | – | ✓ | ✓ | Exact integer printing below 2^53. |
| Clipboard history | ✓ (SQLite, pinning, tagging, encryption) | – | ✓ (last N, optional persistence) | *partial* | Last 64, searchable by content, newest first, re-copy moves to front. No pinning, no tagging, and no persistence **by choice**. |
| Snippets / text expansion | ✓ (system-wide, placeholders) | – | ✓ (files + paste) | – | |
| Emoji picker | ✓ | – | ✓ | – | |
| Window switcher | ✓ (7 backends) | – | *partial* (Python/X11) | – | |
| Window management API | ✓ | – | – | – | |
| AI chat / providers | ✓ (cloud, local, ACP agents, tools) | – | – | – | |
| Dictation / speech-to-text | ✓ | – | – | – | |
| Notes | ✓ (local markdown) | – | ✓ (Obsidian vaults) | – | |
| Timers | – | – | ✓ | – | |
| Password-manager lookup | – | – | ✓ (`pass`, `rbw`) | – | |
| Media / Bluetooth / VPN / Wi-Fi control | *partial* (volume, power) | – | ✓ | – | |
| SSH hosts | – | – | ✓ | – | |
| Font browser | ✓ | – | – | – | |

## Platform

| Feature | Vicinae | Ulauncher | Albert | quick | Notes |
|---|---|---|---|---|---|
| X11 | ✓ (first-class) | ✓ (original target) | ✓ (first-class) | ✓ | quick's only target. |
| Wayland (native) | ✓ (layer-shell + 6 compositor IPCs) | *partial* (wlr-layer-shell; **not** Mutter) | – (ships `--platform xcb`) | – | |
| GNOME | *partial* (needs a Shell extension for clipboard, windows, focus-loss) | *partial* (Mutter workaround; no raise, no always-on-top) | *partial* (needs `--platformtheme gnome`) | ✓ | quick is GNOME/X11-specific by design: gsettings keybinding, settings panes, `xdg-open`. |
| KDE / XFCE / tiling WMs | ✓ | *partial* | ✓ (desktop-agnostic) | *partial* | quick's window code is pure EWMH/Motif/SHAPE, so it should work; only GNOME is targeted and the install path is GNOME-only. |
| Multi-monitor | ✓ | ✓ (follows the cursor's monitor) | ✓ (center on active screen) | – | `quick_x11_screen_size` reads root `width_in_pixels` only. Marked `ponytail:`. |
| HiDPI / fractional scaling | ✓ (`QT_SCALE_FACTOR`) | ✓ | ✓ | – | Scale 1 assumed. |
| macOS | ✓ (beta) | – | ✓ | – | |
| Windows | ✓ | – | – | – | |
| Implementation | C++23 / Qt6 / QML + Node sidecar | Python 3 / GTK3 | C++23 / Qt6 Widgets | Blood + one C file | ~8.2M, large, large, **~5,900 lines**. |
| Persisted state | settings, themes, clipboard DB, history, notes | settings, themes, rankings, extensions | settings, usage SQLite, file index, clipboard | frecency only | quick rebuilds its index every daemon start; no config, geometry, query or selection is saved. |

---

## The gaps, ordered by value ÷ cost

Cost is judged against this specific stack: GNOME 46 on X11, Blood, the `ui` package, one C shim. Several entries are cheap *specifically because the hard part is already written and merely has no caller*.

### Tier 1 — the promises the code already makes

1. **Enter on a calculator row copies the result.** The row renders, the comment in `exec.plan` claims the behaviour, and nothing happens. → `.Calc` returns the formatted result string and `plan` returns `exec.copy_path_argv`'s xclip shape (or `wl-copy`-free equivalent). One match arm plus one argv builder reuse.
2. **Session and power actions.** Five items with verified `gdbus` argv sit in `apps.system_items` reachable only from its own test. → Append them in `main.build_index` and implement the exact-title gate its own doc comment demands. Half a day, most of it the gate.
3. **Failed-launch feedback.** `exec.run_argv` and `exec.reason` implement the whole path; `main.activate` swallows `IoError` and closes the panel. → Route `activate`/`reveal` through `run_argv`, add one error row kind to `panel.render`. The render side is the only new code.
4. ~~**Copy path and trash rows.**~~ **Done.** Needed more than two key arms: X11 has no clipboard daemon, so copying meant owning the CLIPBOARD selection and answering `SelectionRequest` every turn. Ctrl+C was also unbindable — the query field eats every `Char` key — so copy is Ctrl+Insert.
5. **Reveal that actually highlights.** `exec.reveal_argv` + `file_uri` implement FileManager1 `ShowItems`; `main.reveal` uses `xdg-open` on the parent instead. → Swap the call, keep the parent-open as the fallback when the D-Bus call fails.

### Tier 2 — high daily value, real but bounded work

6. ~~**Match highlighting.**~~ **Done**, but not "at two colours" as predicted: the title already sits at the top of the panel's range, so a brighter ink measured 1.12:1 against its surround — invisible. It is a weight (`FACE_SEMIBOLD`) instead.
7. **Icons in results.** The biggest felt difference against all three rivals. → Resolve `Icon=` through the hicolor/Adwaita theme (name → path, with the standard size/scale search order), load PNG/SVG through `ui`, cache by path, and leave files and folders on MIME-generic fallbacks. Several days, and SVG support is whatever `ui` gives you.
8. **Multi-monitor and scale.** `quick_x11_screen_size` returns the X11 *root* size, which on multi-head is the union of all outputs, so `main.place` centres the panel across the combined desktop and it straddles the seam. → Add a RANDR (or Xinerama) query to `x11_panel.c` returning the CRTC under the pointer, and have `main.place` centre within it; carry the scale factor into the `panel` constants. The query is ~40 lines of xcb; plumbing scale through fixed pt constants is the larger half.
9. **Window switching.** Cheap on X11 and genuinely useful daily. → Read `_NET_CLIENT_LIST` + `_NET_WM_NAME` + `WM_CLASS` in the C shim, emit `Kind` rows, activate with the `_NET_ACTIVE_WINDOW` client message `present` already sends. Reuses the existing focus machinery; the only new concept is a live (non-indexed) source.
10. ~~**`$PATH` command search.**~~ Done as the triggered half: `> cmd` runs a command line in a terminal, `dir > cmd` picks the directory, and Shift+Enter opens a terminal at the selected folder. The always-on half — walking `$PATH` into the catalog so a bare `htop` ranks as a row — is still absent, and was the part judged to pollute the general query space.

### Tier 3 — worth doing, not cheap

11. **A config file.** Unlocks the web engine, the file roots, the priority-folder list, the row count and the palette at once. → One TSV or key=value parser (no new dep), read at daemon start, with every current constant as the default. Cheap in itself; the value is that it is a prerequisite for items 12 and 15.
12. **Configurable web search / bang prefixes.** → Depends on 11. Then one lookup in `exec.plan` plus a prefix split in `Query.of`.
13. **Asynchronous file indexing.** The 300 s full `$HOME` re-walk is synchronous on the daemon thread and is the standing `ponytail:` note most likely to bite. → Either move the walk off-thread and swap the catalog under a flip, or add a time budget and resume the BFS queue across ticks. The resumable-queue version is less code and needs no concurrency story, since the queue is already explicit.
14. **Recursive app-dir scanning.** Vendored `.desktop` files in subdirectories are invisible. → One recursion in `apps.scan`; the dedup key is already the filename, so nothing else changes.
15. **Themes.** → Depends on 11. Read the dozen colours from config. Low daily value for a single-user tool, which is why it sits here and not higher.

### Tier 4 — expensive, and the return is narrower than it looks

16. ~~**Clipboard history.**~~ **Done**, and the estimate was right about the selection loop and wrong about the store: it is memory-only on purpose, so there is no on-disk format and no eviction policy beyond a 64-entry cap.
17. **Browser bookmarks and history.** → Chromium bookmarks are JSON (tractable); Firefox is SQLite, which means either a dependency or a reader. Scope it to Chromium-family JSON and it drops to Tier 3.
18. **Single-instance locking.** → `flock` on the pidfile. Trivially cheap, listed low only because the failure it prevents is rare and self-inflicted.
19. **Plugin or extension API.** → The defining feature of all three rivals and the one with the worst ratio here: a stable ABI, a process or socket protocol, a result schema, and a security story, for a launcher with one user. Ulauncher's own docs concede extensions "cannot change the behaviour or appearance" — most of what people actually want from a plugin system, quick can get from items 1–10 directly.
20. **Wayland.** → A different window-management model end to end, and on GNOME specifically there is no layer-shell, so even Ulauncher and Vicinae fall back to Mutter-specific hacks or a Shell extension. Out of scope while the target is X11.