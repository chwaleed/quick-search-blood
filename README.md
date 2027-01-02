<!--
  The logo is CENTRED, never floated. With `align="left"` GitHub starts the
  <h1> box beside the image, and GitHub's own stylesheet draws a bottom border
  on every <h1> — so that rule ran straight through the middle of the icon.
  Nothing floats here, so nothing can cut across it.
-->
<p align="center">
  <img src="docs/media/icon.png" alt="" width="116">
</p>

<h1 align="center">quick</h1>

<p align="center">
  A Spotlight-style launcher for GNOME on X11.<br>
  Press <kbd>Ctrl</kbd>+<kbd>Space</kbd> anywhere, type a few letters, press <kbd>Enter</kbd>.
</p>

<p align="center">
  <a href="https://github.com/chwaleed/quick-search-blood/actions/workflows/ci.yml"><img src="https://github.com/chwaleed/quick-search-blood/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-blue.svg" alt="License: MIT"></a>
  <img src="https://img.shields.io/badge/platform-GNOME%20%2F%20X11-lightgrey" alt="Platform: GNOME / X11">
</p>

![The quick panel: typing "blue" matches the Bluetooth settings pane, three files and two applications, grouped by kind](docs/media/panel.png)

---

## Features

Everything is reached the same way: <kbd>Ctrl</kbd>+<kbd>Space</kbd>, then type.
No modes, no prefixes — one search box for all of it.

| Feature | Type this | What you get |
|---|---|---|
| **Open an app** | `fire` · `vsc` · `browser` | Launches it. Partial names, initials (`vsc` → Visual Studio Code) and keywords all match |
| **Open a settings page** | `wifi` · `bluetooth` · `display` · `sound` · `printers` | Jumps straight to that GNOME Settings page |
| **Find a file** | `notes.md` · `report` | Opens it. New files are searchable the moment they appear |
| **Find a folder** | `Downloads` · `projects` | Opens it in your file manager |
| **Calculate** | `2+2` · `(17*3)/4` · `2^10` · `sqrt(144)` | Answer pinned at the top |
| **Convert units** | `10 km to mi` · `72f to c` · `5gb to mb` · `90 min to h` | `6.213712 mi` · `22.222222 C` · `5,000 MB` · `1.5 h` |
| **Reuse a copied item** | any part of its text | Puts it back on your clipboard. Last 64 items |
| **Session actions** | `lock` · `suspend` · `log out` · `restart` · `power off` | Does it. Needs 3+ letters, so `po` can't power off your machine |
| **Run a command** | `> npm run dev` | Opens a terminal, runs it, leaves the window open |
| **Run it in a folder** | `~/code/app > npm run dev` | Same, but starting in that folder |
| **Open a terminal in a folder** | `/var/log >` | Just opens a terminal there |
| **Terminal at a result** | find a folder, then <kbd>Shift</kbd>+<kbd>Enter</kbd> | Opens a terminal in it (in its parent, for a file) |
| **Search by path** | `/home/you/Doc` · `~/Downloads` | Matches full paths instead of filenames |
| **Complete a path** | type part of a folder, press <kbd>Tab</kbd> | Fills in the rest, one folder at a time. Press <kbd>Tab</kbd> again to go deeper |
| **Search the web** | anything | Always the last row, as a fallback |
| **Reopen what you use** | *(nothing — just open it)* | An empty box offers the 6 things you launch most |

### Notes on a few of them

| | |
|---|---|
| **Units are abbreviations** | `mi`, `km`, `ft`, `in`, `kg`, `mb`, `gb`, `min`, `h`. So `10 km to mi` works, `10 km to miles` does not |
| **A bare number does nothing** | Typing `2` shows no answer on purpose, so it can't push your apps down |
| **Clipboard history is memory-only** | Never written to disk, gone when the launcher stops. It won't save your passwords to a file |
| **Skipped from file results** | Hidden folders, `node_modules`, `venv`, `build`, `dist`, `target`, `vendor`, `__pycache__`, `snap` |
| **`>` is the whole terminal grammar** | Before it is a folder, after it is a command, either may be empty. A command is the one thing here passed to a shell, because you typed it out — pipes and redirects work |
| **Path search is by component** | `/Doc` finds `/home/you/Documents`, but nothing matches the `ocum` inside it |
| **<kbd>Tab</kbd> reads the real folder** | Not the index — so it also completes places the index skips: `/usr/`, `/etc/`, `~/.config/`. And it fixes the capitalisation for you: `~/down` + <kbd>Tab</kbd> gives `~/Downloads/` |
| **<kbd>Tab</kbd> fills in as much as it can** | With both `Documents` and `Downloads` it fills in what they share, then offers the shorter one. A folder gains a trailing `/`, so the next <kbd>Tab</kbd> walks into it |
| **It learns** | Things you open often win ties. Pick Chromium for `ch` once and `ch` means Chromium after that. Stored in `~/.local/share/quick/frecency.tsv` — delete it to reset |


## Install

There's no packaged release yet, so you build it once. About five minutes.

**You need:** GNOME on **X11** (not Wayland), and `sudo` for two system
packages. Check your session with:

```sh
echo $XDG_SESSION_TYPE      # must print: x11
```

### 1. Dependencies

```sh
# The Blood compiler
curl -fsSL https://blood-lang.org/install.sh | sh -s -- --version 0.0.28
export PATH="$HOME/.blood/bin:$PATH"

# Clang 19 (the UI library needs a C23 feature Clang 18 lacks)
sudo apt install -y clang-19 lld-19

# The renderer library
curl -fsSL -o wgpu.zip \
  https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.0.0/wgpu-linux-x86_64-release.zip
unzip -q wgpu.zip -d wgpu
sudo cp -r wgpu/include/webgpu /usr/local/include/
sudo cp wgpu/lib/libwgpu_native.* /usr/local/lib/
```

### 2. Build and install

```sh
git clone https://github.com/chwaleed/quick-search-blood.git
cd quick-search-blood

BLOOD_CC=/usr/bin/clang-19 blood build quick.main -o quick
./quick install
```

`install` binds the shortcut, starts the launcher, sets it to start
automatically at login, and adds the top-bar button.

### 3. Log out and back in

The launcher works right away — try <kbd>Ctrl</kbd>+<kbd>Space</kbd> now. The
**top-bar button** only appears after you log out and back in (GNOME loads
panel items at startup). If you'd rather not log out, press
<kbd>Alt</kbd>+<kbd>F2</kbd>, type `r`, press <kbd>Enter</kbd>.

### If Ctrl+Space was already taken

Some setups — CJK input methods especially — already use
<kbd>Ctrl</kbd>+<kbd>Space</kbd> to switch input sources. Rather than silently
stealing it, `install` uses <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>Space</kbd>
instead and tells you so. You can change it afterwards (see below).

### Removing it

```sh
./quick uninstall
```

Removes the shortcut, the top-bar button, the icon and the startup entry, and
leaves everything else on your system untouched. Your search history in
`~/.local/share/quick/` is left alone — delete that folder too for a clean sweep.

---

## Everyday use

| Key | What it does |
|---|---|
| <kbd>Ctrl</kbd>+<kbd>Space</kbd> | Open or close the panel |
| <kbd>↓</kbd> / <kbd>↑</kbd> | Move through results |
| <kbd>PgDn</kbd> / <kbd>PgUp</kbd> | Jump a whole page |
| <kbd>Enter</kbd> | Open the selected result |
| <kbd>Tab</kbd> | Fill the box with the selected name and keep typing |
| <kbd>Ctrl</kbd>+<kbd>Enter</kbd> | Show a file in your file manager |
| <kbd>Ctrl</kbd>+<kbd>Insert</kbd> | Copy — a file's path, or a calculator answer |
| <kbd>Shift</kbd>+<kbd>Enter</kbd> | Open a terminal in the selected folder |
| <kbd>Shift</kbd>+<kbd>Del</kbd> | Move the selected file or folder to the trash |
| <kbd>Esc</kbd> | Clear what you typed; press again to close |
| Click anywhere outside | Close |

**Why copy is <kbd>Ctrl</kbd>+<kbd>Insert</kbd> and not
<kbd>Ctrl</kbd>+<kbd>C</kbd>:** the search box is a text field and takes every
letter key for itself, <kbd>Ctrl</kbd>+<kbd>C</kbd> included — it copies the
text you typed. <kbd>Ctrl</kbd>+<kbd>Insert</kbd> is the long-standing Linux
copy shortcut and is the one that reaches the launcher.

Results are grouped under headings — APPLICATIONS, SETTINGS, FOLDERS, FILES — so
you can see at a glance what kind of thing you're about to open. The part of the
name that matched what you typed is shown in bold.

---

## Personalize it

### Top-bar button

Click the magnifier in the top bar:

| Menu item | What it does |
|---|---|
| **Open** | Opens the panel, same as the shortcut |
| **Start at login** | Turns automatic startup on or off |
| **Change shortcut…** | Press the keys you want. <kbd>Backspace</kbd> clears, <kbd>Esc</kbd> cancels |
| **Quit** / **Start** | Stops or starts the launcher |

The shortcut is the same one GNOME Settings shows under **Keyboard → View and
Customize Shortcuts → Custom Shortcuts**, so you can change it in either place.

### Settings files

| What | Where | How |
|---|---|---|
| Extra folders to search | `~/.config/quick/roots` | One folder path per line, then restart |
| Search history | `~/.local/share/quick/frecency.tsv` | Delete the file to reset what it has learned |
| Clipboard history | *(memory only)* | Cleared when the launcher stops |

Example `~/.config/quick/roots`:

```
/mnt/work
/opt/projects
/media/backup/notes
```

### Commands

| Command | What it does |
|---|---|
| `quick install` | Binds the shortcut, starts it, enables login start, adds the top-bar button |
| `quick uninstall` | Removes all of the above |
| `quick toggle` | Opens or closes the panel (what the shortcut runs) |
| `quick daemon` | Runs it in the foreground — useful for seeing the log |
| `systemctl --user start quick.service` | Start it |
| `systemctl --user stop quick.service` | Stop it until next login |
| `systemctl --user enable quick.service` | Start automatically at login |
| `systemctl --user disable quick.service` | Don't start at login |
| `systemctl --user restart quick.service` | Restart, e.g. after editing `roots` |

If it ever crashes it restarts itself within about a second, so the shortcut
keeps working.

### Options

| Variable | Values | What it does |
|---|---|---|
| `QUICK_LOG` | `error` `warn` `info` `debug` `trace` | How much it logs. Default `info`; `debug` adds timings |
| `QUICK_RENDERER` | `auto` `cpu` `gpu` | Default `auto` renders on the CPU. `gpu` uses your graphics card |
| `QUICK_NO_ROUND` | `1` | Square corners instead of rounded |

## Troubleshooting

| Problem | Fix |
|---|---|
| **Ctrl+Space does nothing** | `systemctl --user status quick.service` — if it's not running, `systemctl --user start quick.service`. If the shortcut itself is taken, set another one from the top-bar button |
| **No top-bar button** | GNOME only loads panel items at startup. Log out and back in, or <kbd>Alt</kbd>+<kbd>F2</kbd> → `r` → <kbd>Enter</kbd> |
| **A new file isn't showing** | Hidden files and `node_modules`, `venv`, `build`, `dist`, `target` are skipped on purpose. Anything else should appear at once |
| **It's using my discrete GPU** | It renders on the CPU by default. If you changed that, unset `QUICK_RENDERER` |
| **Something else** | `journalctl --user -u quick.service -b` |

For more detail, run it yourself with logging on:

```sh
systemctl --user stop quick.service
QUICK_LOG=debug ./quick daemon
```

Every line is stamped with the time since startup, and `debug` shows how long
each search and each panel open took.


## Known limitations

Honest list, not a roadmap.

| Limitation | Detail |
|---|---|
| **X11 only** | Wayland needs a different approach to global shortcuts and window placement |
| **No icons** | Applications and settings panes show as text, no icon |
| **No bare `$PATH` search** | Typing `htop` alone won't find it — use `> htop` to run it in a terminal |
| **No "no results" message** | An empty list just looks empty |
| **Launch failures are silent** | Nothing shown in the panel; the reason goes to the log |
| **Corners are hard-edged** | X11 gives a 1-bit window shape to cut them with, and there's no alpha to soften it |
| **One monitor assumed** | Placement assumes a single display at standard scaling |

## Comparison with other launchers

[`docs/launcher-feature-matrix.md`](docs/launcher-feature-matrix.md) puts quick
side by side with **Vicinae**, **Ulauncher** and **Albert**, feature by feature —
including the places it's behind. A tick means usable today; code that exists
but nothing reaches is marked absent, because to you it is.

## For developers

How it's built, why it's structured that way, and how to work on it:

- [`docs/architecture.md`](docs/architecture.md) — the modules and the design decisions
- [`tools/make_icon.py`](tools/make_icon.py) — the icons are generated, not drawn. Run it to change them; [`docs/media/icon-construction.png`](docs/media/icon-construction.png) shows the keylines
- [`CONTRIBUTING.md`](CONTRIBUTING.md) — building, testing, house style
- [`docs/design/panel.html`](docs/design/panel.html) — the visual spec, with contrast measured from the live DOM

214 tests pass, and CI builds the whole thing from scratch on a clean Ubuntu
runner — so the install steps above are verified rather than just written down.

## Contributing

Bug reports, ideas and patches are welcome — see
[CONTRIBUTING.md](CONTRIBUTING.md). By taking part you agree to the
[Code of Conduct](CODE_OF_CONDUCT.md).

## License

[MIT](LICENSE) © 2026 Ch Waleed.

Links [Blood](https://github.com/anomalyco/blood)'s `ui`, `fuzzy`, `watch` and
standard library (MIT), and at runtime `libwgpu_native` from
[wgpu-native](https://github.com/gfx-rs/wgpu-native) (MIT or Apache-2.0) plus
the system libraries `libxcb`, `xkbcommon`, FreeType, HarfBuzz and Fontconfig.
