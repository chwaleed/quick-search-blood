# Security Policy

## Reporting a vulnerability

Please report security issues **privately**, through GitHub's
[private vulnerability reporting](https://github.com/chwaleed/quick-search-blood/security/advisories/new)
rather than a public issue.

Include what you did, what happened, and the version or commit. A proof of
concept is welcome but not required. You will get an acknowledgement within a
week.

## What is in scope

`quick` runs as your user, launches programs you choose, and reads your home
directory. The parts worth attacking are the ones that handle data you did not
write:

- **`.desktop` parsing** (`apps.blood`). Files come from `$XDG_DATA_DIRS`,
  which can include paths writable by other software you installed.
- **Filenames** (`files.blood`, `catalog.blood`). A filename is attacker-chosen
  on any machine where something downloads files. UTF-8 handling and index
  bounds matter here; a trap takes the whole daemon down.
- **The launch path** (`exec.blood`). Argv is constructed, never handed to a
  shell, so a filename containing `;` or `$(…)` is an argument and not a
  command. If you find a path where that is not true, it is a real bug.
- **The history file** (`frecency.blood`). It is parsed on startup. A corrupt
  or hand-edited file must degrade to forgetting history, never to a crash.
- **The installer** (`install.blood`). It writes a `.desktop` file and a
  `gsettings` value; both go through validation that refuses characters which
  would need escaping rather than trying to escape them.

## What is out of scope

- Anything requiring an attacker who can already run code as your user. At
  that point they can replace the binary.
- The toolchain and its dependencies: Blood, `wgpu-native`, Mesa, GNOME.
  Report those upstream.
- The X11 security model. Any X11 client can read your keystrokes; this is a
  property of X11, not of this project. If that matters to you, a Wayland
  session is the answer, and `quick` does not support one yet.

## Supported versions

This project is pre-1.0 and moves on `main`. Fixes land there; there are no
maintained release branches yet.
