# quick

A Spotlight-style launcher for GNOME on X11.

Press <kbd>Ctrl</kbd>+<kbd>Space</kbd> anywhere. A search panel appears. Type a
few letters, press <kbd>Enter</kbd>. That's it.

![The quick panel, searching "blue"](docs/media/panel.png)

[![CI](https://github.com/chwaleed/quick-search-blood/actions/workflows/ci.yml/badge.svg)](https://github.com/chwaleed/quick-search-blood/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
![Platform: GNOME / X11](https://img.shields.io/badge/platform-GNOME%20%2F%20X11-lightgrey)

---

## What you can do with it

Everything below is reached the same way: <kbd>Ctrl</kbd>+<kbd>Space</kbd>, then
type. There are no modes to switch between and no prefixes to memorise — all of
it is one search box.

### Open an application

Type any part of the name. `fire` finds Firefox, `vsc` finds Visual Studio Code
(initials work), `wifi` finds the Wi-Fi settings even though it's spelled
"Wi-Fi". Searching also covers an app's keywords, so `browser` finds your
browser and `spreadsheet` finds LibreOffice Calc.

### Change a system setting

All of GNOME Settings is searchable directly — `wifi`, `bluetooth`, `display`,
`sound`, `printers`, `mouse`, `power`. It jumps straight to that page instead of
making you open Settings and hunt for it.

### Find a file or folder

Your home folder is indexed, so type a filename and open it. Folders are
findable too, not just files.

**New files show up immediately.** Copy, download or save something and it's
searchable at once — no waiting, no manual refresh. Deleted files disappear from
results just as fast.

Downloads, Documents and Pictures rank above everything else, since that's where
things usually are. Hidden folders, `node_modules`, `venv`, `build` and similar
are skipped so your results aren't full of noise.

### Do quick maths and conversions

Type `2+2`, `(17*3)/4`, `2^10`, `sqrt(144)`. The answer appears at the top,
ready to copy with <kbd>Ctrl</kbd>+<kbd>Insert</kbd>.

Unit conversions work too, using short unit names:

| Type | Example | Answer |
|---|---|---|
| Length | `10 km to mi` | `6.213712 mi` |
| Temperature | `72f to c` | `22.222222 C` |
| Data | `5gb to mb` | `5,000 MB` |
| Time | `90 min to h` | `1.5 h` |

Units are abbreviations — `mi`, `km`, `ft`, `in`, `kg`, `mb`, `gb`, `min`, `h` —
so `10 km to miles` does not work but `10 km to mi` does. Mass and a few more
lengths are covered too. `in` works as both a unit and a separator, so
`5 in to cm` and `1 km in m` both do what they look like.

Typing a plain number like `2` deliberately does *nothing* — otherwise a bare
number would push an answer above the app you were reaching for.

### Reuse something you copied

Your last 64 clipboard entries are searchable by their contents. Copied an SSH
command an hour ago? Type part of it and press <kbd>Enter</kbd> to put it back
on the clipboard.

Clipboard history is kept **in memory only** — never written to disk, and gone
when the daemon stops. A launcher quietly saving every password you copy into a
file would be a bad trade.

### Lock, suspend, log out, restart, power off

Type the action: `lock`, `suspend`, `log out`, `restart`, `power off`.

These need at least three letters and must match the start of a word, so `po` +
<kbd>Enter</kbd> can never shut your machine down by accident.

### Search the web

If nothing local fits, the last row is always a web search for what you typed.

### It learns what you use

Things you open often start winning ties, so the app you actually want rises to
the top over time. Open the panel with an empty box and it offers the six things
you launch most — <kbd>Ctrl</kbd>+<kbd>Space</kbd>, <kbd>Enter</kbd> reopens
your last thing.

It also learns corrections: if you type `ch` and pick Chromium once, `ch` means
Chromium from then on.

This lives in `~/.local/share/quick/frecency.tsv`. Delete that file to make it
forget everything.

---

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

### The top-bar button

After logging back in, a magnifier appears in the top bar. Click it for:

| Menu item | What it does |
|---|---|
| **Open** | Opens the panel, same as the shortcut |
| **Start at login** | Turn automatic startup on or off |
| **Change shortcut…** | Pick a different key combination |
| **Quit** / **Start** | Stop or start the launcher |

### Changing the shortcut

Click the top-bar button → **Change shortcut…** → press the keys you want.
<kbd>Backspace</kbd> clears it, <kbd>Esc</kbd> cancels.

This is the same shortcut GNOME Settings shows under **Keyboard → View and
Customize Shortcuts → Custom Shortcuts**, so you can change it there instead and
both will agree.

### Searching folders outside your home directory

Create `~/.config/quick/roots` and list one folder per line:

```
/mnt/work
/opt/projects
/media/backup/notes
```

Restart the launcher to pick them up:

```sh
systemctl --user restart quick.service
```

These are indexed and kept live exactly like your home folder.

### Stopping and starting it

```sh
systemctl --user stop quick.service        # stop until next login
systemctl --user start quick.service       # start again
systemctl --user disable quick.service     # don't start at login
systemctl --user enable quick.service      # do start at login
```

If it ever crashes it restarts itself within about a second, so the shortcut
keeps working.

---

## Troubleshooting

**Nothing happens when I press Ctrl+Space.**

Check that it's running:

```sh
systemctl --user status quick.service
```

If it isn't, start it with `systemctl --user start quick.service`. If the
shortcut itself is the problem, something else may have claimed it — set a
different one through the top-bar button.

**I don't see the top-bar button.**

GNOME only picks up new panel items when it starts. Log out and back in, or
press <kbd>Alt</kbd>+<kbd>F2</kbd>, type `r`, <kbd>Enter</kbd>.

**A file I just made doesn't come up.**

Hidden files (starting with `.`) and folders like `node_modules`, `venv`,
`build`, `dist` and `target` are skipped on purpose. Anything else should appear
immediately — if it doesn't, check the log.

**Something else is wrong.**

```sh
journalctl --user -u quick.service -b           # what it's been doing
journalctl --user -u quick.service -b | grep WARN
```

For more detail, stop the service and run it by hand:

```sh
systemctl --user stop quick.service
QUICK_LOG=debug ./quick daemon
```

Every line is timestamped from startup, and `debug` shows how long each search
and each panel open took.

**It's using my discrete graphics card / I have no GPU.**

By default it renders on the **CPU**, which measures exactly as fast here for a
panel of text and works on machines with no usable GPU driver. To use hardware
instead, set `QUICK_RENDERER=gpu`.

---

## Known limitations

Honest list, not a roadmap:

- **X11 only.** Wayland needs a different approach to global shortcuts and
  window placement.
- **No icons** next to applications or settings panes yet — results are text.
- **No `$PATH` command search.** You can't type `htop` to run a terminal program
  that has no desktop entry.
- **No "no results" message** — an empty list just looks empty.
- **If launching fails, nothing is shown** in the panel; the reason goes to the
  log instead.
- **Rounded corners are hard-edged**, not smoothly antialiased. X11 gives us a
  1-bit window shape to cut them with, and there's no alpha to soften it.
- Placement assumes **one monitor** at standard scaling.

## Comparison with other launchers

[`docs/launcher-feature-matrix.md`](docs/launcher-feature-matrix.md) puts quick
side by side with **Vicinae**, **Ulauncher** and **Albert**, feature by feature —
including the places it's behind. A tick means usable today; code that exists
but nothing reaches is marked absent, because to you it is.

## For developers

How it's built, why it's structured that way, and how to work on it:

- [`docs/architecture.md`](docs/architecture.md) — the modules and the design decisions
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
