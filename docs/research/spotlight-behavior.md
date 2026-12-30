# macOS Spotlight — Behavioral Specification for a Linux Clone

**Confidence tags used throughout:**
`[A]` documented by Apple · `[B]` consistent across reliable secondary sources · `[C]` my inference / observation — **not sourced, treat as a design choice** · `[!]` sources disagree, see note.

---

## 0. Scope — there are two different Spotlights

This matters more than anything else in the spec. Pick one before implementing.

| Era | Versions | Shape |
|---|---|---|
| **Classic** | OS X 10.10 Yosemite → macOS 15 Sequoia | Centered floating panel, one scrolling result list with unlabeled/labeled category sections, hidden preview pane, calculator + dictionary inline. |
| **Modern** | macOS 26 Tahoe (Sept 2025) → macOS 27 "Golden Gate" | Same panel, plus four *browse modes* (Apps/Files/Actions/Clipboard), a filter chip bar, clipboard history, app Actions, Quick Keys, and (in 27) Siri at the top of the list. `[A]` |

`quick`'s stated scope (apps, files, calculator, shell commands, Ctrl+Space) maps onto **Classic**. I spec Classic as the baseline and call out Modern deltas inline. Cloning Modern is a much larger job and inherits Modern's complaints (§7).

A second structural fact: **before macOS 10.12 Sierra the category order was user-reorderable in System Preferences and that order drove the on-screen section order. From Sierra onward the settings list is alphabetical, fixed, and checkbox-only — on-screen order became purely ranking-driven and is not configurable or documented.** `[B]` Any blog describing "drag categories to reorder Spotlight" is pre-2016 and wrong for anything modern.

---

## 1. Result categories, names, and order

### 1.1 Category name inventory (authoritative)

These are the exact strings from the Spotlight settings "Search Results" list, Sierra through Sequoia — **21 entries, alphabetical** `[B]`:

```
Applications
Bookmarks & History
Calculator
Contacts
Conversion
Definition
Developer
Documents
Events & Reminders
Folders
Fonts
Images
Mail & Messages
Movies
Music
Other
PDF Documents
Presentations
Siri Suggestions          (earlier: "Spotlight Suggestions")
Spreadsheets
System Preferences        (renamed "System Settings" in Ventura 13+)
```

Yosemite had 22, Sierra 21 `[B]`. Note `&` is an ampersand with spaces, and `Events & Reminders` / `Mail & Messages` / `Bookmarks & History` are single categories, not pairs.

**Modern (26/27) replaces this with three groups in settings — `Results from Apps`, `Results from System`, `Results from Clipboard` — and the flat 21-name list no longer applies.** `[A]`

### 1.2 On-screen section order

**There is no documented order.** `[!]` Sources that give one are all pre-Sierra and describe the then-configurable preference order; those orders also disagree with each other (one puts `PDF Documents` 11th, which matches neither the alphabetical list nor the Lion-era default). Do not copy any of them.

What is actually observable, Yosemite → Sequoia `[C]`:

1. The list is a single vertical scroller of **unlabeled or lightly-labeled sections**. Big Sur made the section headers largely invisible: the list reads as *top results → suggestions → other results*. `[B]`
2. The first section holds the single best local match (usually an app).
3. `Siri Suggestions` / web suggestions sit high and are fat — one launcher developer measured them occupying **up to 83% of the results above the fold** in Big Sur. `[B]` This is a known mistake, not a target.
4. Within a section, items are ordered by **recency of last view/save**, not by name. `[B]`
5. A **`Show all in Finder`** row is appended at the bottom when more matches exist than are displayed. `[B]` Per-section display caps are not published `[!]`; I could find no source for a number.

**Recommendation for `quick`:** fixed, deterministic section order — `Calculator` → `Applications` → `Shell command` → `Files` → `Folders`. Deterministic order is the single biggest usability win over real Spotlight (§7).

### 1.3 "Top Hit"

- **Pre-Yosemite** the menu had a literal section header `Top Hit` occupying a reserved slot at the very top. `[B]`
- **Yosemite onward the header is gone.** The concept survives as "the row that is auto-selected when the list first appears, and whose name is inline-completed into the search field." `[C]`
- Selection rule: Apple has never published it. The contemporaneous description is *"Apple's secret formula that takes into account file type, recent usage, and other criteria."* `[B]`
- **It is learned per-user.** Opening a result promotes it for that query prefix: after choosing Terminal once for `ter`, `ter` keeps resolving to Terminal. `[B]` This is the mechanism users mean by "training Spotlight."
- Known inputs, in rough priority `[C]`: exact name match > prefix match on name > per-prefix launch history > file type (apps beat files) > recency of use > substring/metadata-keyword match.
- **When Top Hit ≠ first result:** essentially never in the modern UI, because the Top Hit *is* rendered as the first row. Pre-Yosemite they could differ: the `Top Hit` slot was a duplicate of an item that also appeared again, lower down, inside its own category. `[C]`
- **Top Hit matches app metadata keywords, not just display names.** This is why typing `Calculator` can surface Stocks first, and why Calendar gets buried under a dictionary definition — apps ship hidden keywords in their metadata and Spotlight matches them. `[B]` A clone that matches `.desktop` `Name`/`GenericName`/`Keywords` will reproduce this bug; weight `Name` far above `Keywords`.

---

## 2. Keyboard

### 2.1 Apple-documented `[A]`

| Chord | Effect |
|---|---|
| `Cmd-Space` | Open or close the Spotlight window |
| `Opt-Cmd-Space` | Open a Finder window with the search field selected |
| `Return` | Open the selected result |
| `Space` | Open the selected result in Quick Look |
| `Cmd` *(held, no other key)* | Show the path of a result (such as a file) |
| `Cmd-R` *or* `Cmd-double-click` | See a file in an app or the Finder (reveal) |
| `/` | Filter your search (type `/PDF`, then Return) |
| `Up Arrow` | Go back in your search history |
| *app name* then `Tab` | Search within that app |
| *location name* then `Tab` | Restrict to that location (e.g. `iCloud Drive`) |
| `Cmd-1` | Applications *(Modern only)* |
| `Cmd-2` | Files *(Modern only)* |
| `Cmd-3` | Actions *(Modern only)* |
| `Cmd-4` | Clipboard *(Modern only)* |

Search operators, same page `[A]`: `kind:` with values `application, contact, folder, email, event, reminder, image, movie, music, audio, pdf, system settings, bookmark, font, presentation`; plus bare prefixes `from: to: author: with: by: tag: title: name: keyword: contains:`. **No boolean AND/OR/NOT, no quoted phrases, no date ranges are documented.**

### 2.2 Documented only by secondary sources `[B]`

| Chord | Effect | Risk |
|---|---|---|
| `Down` / `Up` | Move selection one row | — |
| `Cmd-Down` / `Cmd-Up` | Jump to the **first item of the next / previous section** | Stable, long-lived |
| `Esc` ×1 | Clear the typed text, panel stays open | `[!]` one source claims a single Esc just dismisses; the majority and the long-standing behavior is clear-then-close |
| `Esc` ×2 | Close the panel (and the query is gone) | — |
| `Cmd-Space` (while open) | Close the panel **but remember the typed text** — contrast with Esc ×2 | Distinct from Esc; worth cloning |
| `Cmd-Return` | Reveal in Finder with the file selected — a duplicate of `Cmd-R` | Apple documents only `Cmd-R` `[!]` |
| `Cmd-C` | Copy the result — specifically calculator / conversion results — to the clipboard | Version-fragile |
| `Cmd-L` | Jump to the `Definition` result in the list | Version-fragile |
| `Cmd-D` | Open the definition in Dictionary.app | `[!]` some sources swap `Cmd-D` and `Cmd-L`; also collides with Finder's "duplicate" meaning |
| `Cmd-I` | Open the Get Info window for the selected file, dismissing Spotlight | Version-fragile |
| `Cmd-B` | Run the query in the default browser's default search engine | Version-fragile |
| `Cmd-H` | Open the Tips app at the Spotlight entry | Trivia, skip |
| `Tab` | Move focus from the result list into the **right-hand preview pane**, where Return activates items shown there | Yosemite-era; conflicts with §2.1 Tab `[!]` |

### 2.3 Conflicts you must resolve in your own design `[!]`

1. **`Up Arrow`** is documented by Apple as *search history* and by everyone else as *move selection up*. Reconcilable reading `[C]`: Up moves the selection while a selection exists; with an empty field and nothing selected, Up recalls the previous query. Implement that.
2. **`Tab`** means *focus the preview pane* (Classic) and *scope to the typed app/location* (Modern). Tahoe reused the key. Pick one; scoping is the more valuable behavior.
3. **`Cmd-1..9`**: `Cmd-1`–`Cmd-4` are browse modes in Modern only. **In Classic, `Cmd-1`–`Cmd-9` do nothing at all** — there is no "open the Nth result" binding in any version of Spotlight. `[C]` If `quick` wants `Cmd-1..9` → open result *n*, that is an invention, not a clone. (It is a good invention.)
4. **Page Up / Page Down / Home / End**: undocumented anywhere I could find. `[C]` On Apple keyboards these are `Fn-Up`/`Fn-Down`/`Fn-Left`/`Fn-Right` and behave as a plain scroll of the result list — they move the *viewport*, not the selection. Treat as unspecified and choose: scrolling the viewport without moving selection is the macOS-consistent answer.

### 2.4 Return is not always "open" `[B]`

Big Sur introduced an iOS-style **disclosure chevron on the right edge** of certain rows. On those rows, `Return` reveals a preview instead of opening the item. Mouse-clicking a *suggestion* row activates it immediately, rather than selecting it as macOS convention would. Both were criticized as inconsistent. **Do not clone either.** One key, one meaning.

---

## 3. Typing behavior

### 3.1 Inline autocomplete of the Top Hit `[B]`

- As you type, Spotlight **appends the remainder of the Top Hit's name into the search field itself**. Documented example: typing `Apple` yields the field reading `AppleConfigurator`, with `Configurator` rendered "in white" — i.e. as a selected/highlighted range.
- Canonical case: `ter` → `Terminal`, and because selecting a result re-trains the ranker, `ter` thereafter keeps completing to Terminal.
- **Is the completion selected text?** The sources say *highlighted*, which on macOS means a live `NSTextField` selection range. `[C]` Treat it as a real selection: typing the next character replaces it; `Right Arrow`/`End` accepts it and collapses the caret to the end; `Cmd-A` then selects the whole thing including the completion.
- **Backspace.** Not documented by Apple `[!]`. The macOS convention — which Safari's address bar follows and which Spotlight appears to match `[C]` — is: **Backspace deletes the completion only, leaving exactly the characters the user typed, and does not re-complete on that keystroke.** Completion resumes when the user types a new character. This is the behavior that makes deleting not fight the user; implement it, and additionally **suppress completion for the rest of the editing session after the first Backspace** so that backspacing three characters deletes three characters.
- Completion is observed only when the Top Hit is an **Application**, not for file results `[C]` — completing to a 60-character filename would be hostile.
- Spotlight's inline suggestions also route through Siri Suggestions, and turning Siri Suggestions / Spotlight Suggestions off in settings suppresses the completion `[B]`. Meaning: in stock macOS, part of the completion is a network feature. **A local clone should never do this.**

### 3.2 Update latency

**Apple publishes nothing.** `[!]` One SEO page claims "≤120 ms on Apple Silicon, vs 80–210 ms added by Alfred/Raycast" — unsourced, unreproducible, **do not treat as fact**. Against it, the Tahoe-era user reports are of the UI freezing for ~0.5 s and spinning the beachball for "a couple of seconds," failing roughly 20% of the time on new hardware `[B]`.

Observable, Classic `[C]`:
- Results begin updating on **every keystroke**, with no user-visible debounce.
- Sections arrive **asynchronously and independently**, so the list visibly settles over roughly 100–400 ms after the last keystroke, and rows shift position while it settles.
- This is the direct cause of the single most common complaint (§7): **the list reorders in the split second before Return lands, and you launch the wrong thing.**

**Recommendation for `quick`** `[C]`: run matching per keystroke but **freeze the selected row's identity for 150–250 ms after any keystroke, and after any list mutation that would move it.** Equivalently: track selection by item identity, never by index, and never let an async section insert above the current selection within the freeze window. This one rule makes the clone better than the original.

---

## 4. Calculator and conversions

### 4.1 Grammar `[B]`

| Feature | Syntax | Example |
|---|---|---|
| Arithmetic | `+ - * /` | `2+2` |
| Grouping | parentheses, nestable to any depth | `(350 * 4) - 120`, `(6*8)/4` |
| Powers | `^` | `2^16` → `65536` |
| Roots | `sqrt(x)`, `cbrt(x)` | `sqrt(2)` |
| Trig | `sin cos tan atan`, plus degree variants `sind cosd tand` | `sind(30)` |
| Logs | `log` (base 10), `ln` (natural) | `log(1000)` |
| Factorial | `3!` or `fact(3)` | |
| Modulo | `%` *(in operator position)* | |
| Percent | `20%` resolves to `0.2` *(in literal position)* | `2500 * 15%` |
| Scientific notation | capital `E` | `6.7E5` |
| Constants | **`(pi)` and `(e)` — the parentheses are required** | `(pi)*2` |

Note the deliberate overload: `%` is modulo between two operands and percent-of after a literal. There are **no memory functions** (`M+`/`MR`); copy/paste is the documented workaround `[B]`.

### 4.2 Conversions `[B]`

- Units: `10 miles in kilometers`, `5 miles in km`, `350 f in c`, kg↔lb.
- Currency: `100 usd in eur`, `250 gbp in inr`, and the bare form `99 euros`.
- A **bare quantity converts without an `in` clause**: `100 kg` shows the pound equivalent, `100 GBP` shows your local currency. This is a distinct trigger from arithmetic and is worth cloning for units (skip currency — it needs a network rate feed, which Spotlight does over the network and a local launcher should not).
- Currency uses "a recent market rate," i.e. cached and possibly stale. No freshness indicator is shown.

### 4.3 Triggering, result, and Enter

- **Triggered when** the query parses as a complete expression containing at least one operator or function, **or** as `<number> <unit>` / `<number> <unit> in <unit>`. `[C]`
- **Not shown when** `[C]`: the query is a bare number with no unit (`42`); the expression is syntactically incomplete (`2+`); the expression is ambiguous with a filename (`2x4`); or the user has unchecked `Calculator` / `Conversion` in Spotlight settings `[A]` — both are independently toggleable categories.
- **Formatting:** not documented `[!]`. Observed `[C]`: plain decimal, locale thousands separators, no trailing zeros on integer results (`2^16` → `65536`, not `65536.0`), and a fallback to scientific notation for very large/small magnitudes. There is no explicit precision guarantee.
- **`Return` on a calculator row opens Calculator.app with the result loaded, ready to continue from.** `[B]` It does *not* copy, and it does *not* just dismiss.
- **`Cmd-C` copies the result** (the value, not the expression) to the clipboard `[B]`. For a launcher this is the overwhelmingly more common intent — consider making it `Return`'s behavior and noting the divergence.

---

## 5. Visual

**Apple publishes no dimensions for the Spotlight panel, and I could not find a credible third-party measurement.** `[!]` Every pixel number below tagged `[C]` is my estimate from screenshots and is offered as a *starting design*, not as a reproduction. The only hard measurement I found anywhere is unrelated: Leopard's `Show All` **Finder** window was always 750 × 460 px.

| Property | Value | Tag |
|---|---|---|
| Horizontal position | Horizontally centered on the active display | `[B]` |
| Vertical position | "Upper-center" — top edge roughly at 20–25% of screen height, i.e. noticeably above true center | `[B]` position, `[C]` number |
| Movable | Yes — drag the panel anywhere; **hold the menu-bar magnifying glass for ~2 s to snap it back to default** | `[B]` |
| Resizable | `[!]` One source states flatly "you can't resize the Spotlight window"; others describe dragging the bottom edge in Yosemite+. Safest clone: fixed width, height grows with content to a cap. | `[!]` |
| Panel width | ~680 px at 1× (range seen: 640–700) | `[C]` |
| Search field row height | ~56–60 px, large type (~24–28 pt), left-aligned magnifier glyph | `[C]` |
| Result row height | ~28 px single-line; ~44–48 px for the two-line (title + subtitle) variant | `[C]` |
| Max visible rows before scroll | ~10–12 | `[C]` |
| Corner radius | ~10–12 px, vibrancy/blur background, no visible title bar or border | `[C]` |
| Icon size | 32×32 px app icons in the result list (16×16 for inline glyphs); the panel's magnifier glyph ~20 px | `[C]` |
| Preview pane | Right-hand pane in Yosemite–Catalina; **removed from the default view in Big Sur** — single list, preview only on Tab/click | `[B]` |

### Selected row, paths, highlighting — the parts that matter

- **Selected row:** a filled rounded rectangle spanning the full row width with a small inset, using the system accent color, with the row's text and subtitle inverted to white. There is no focus ring and no border. `[C]`
- **Paths:** **not shown by default.** The path appears in two ways: hovering a result reveals its location `[B]`, and **holding `Cmd` swaps the selected row's detail line for the file path** `[A]`. This is a deliberate choice — the default list is name-only and visually quiet; the path is on demand. Clone this; do not show paths unconditionally.
- **Path truncation:** undocumented `[!]`. macOS convention is middle-truncation with `…` on the path *component* boundaries, keeping the leading volume/home segment and the filename visible. `[C]`
- **Matched-character highlighting: Spotlight does not do it.** No source describes bolded or tinted matched substrings in the Spotlight result list, and none of the screenshots show it. `[C]` Spotlight communicates the match through inline completion in the *field* (§3.1), not through markup in the *rows*. If `quick` highlights matched characters it is adding a (useful, Alfred/Raycast-style) feature, not cloning one — and it is then obliged to highlight honestly, which means not highlighting when the match came from a hidden keyword rather than the visible name.

### Modern (26/27) additions `[A]`
A **horizontally scrollable row of filter chip buttons sits between the search field and the result list**, offering file kinds, specific apps, third-party file providers (Google Drive etc.), and menu items. The Apps browse mode renders a **Launchpad-style grid**, not a list.

---

## 6. Empty query and no results

### Empty query
- **Classic:** the panel is just the search field. No list, no suggestions, no recents — the window height is the field height and nothing more. `[C]` (No source documents an empty-state list for Classic, and none of the screenshots show one, which is itself reasonably strong evidence.)
- **Modern (26/27):** the empty state is populated. Opening Spotlight shows **a scrollable browse view of apps and files, organized into categories, including suggested apps, recent files, and recent actions with prefilled parameters — ranked by learned routine and time of day.** `[A]`/`[B]` iPhone apps appear here too when iPhone Mirroring is active.
- **Recommendation for `quick`** `[C]`: Classic's empty state (bare field) is the right default. If you want content, show *recently launched apps* only — it is cheap, local, and needs no model.

### No results
- There is **no "No results" message** in any version I can find evidence for. `[C]` Instead the list falls back to web/suggestion rows.
- Historically, **when nothing matched locally, the `Search the Web` row appeared immediately at the top.** `[B]`
- In recent versions this regressed badly: Spotlight returns a large number of marginal local matches for almost any query, pushing `Search the Web` to the very bottom, *"often requiring several seconds of scrolling to reach it."* `[B]` Users disable local categories wholesale in settings to get around it.
- **Recommendation for `quick`** `[C]`: an explicit, honest empty state. One centered line (`No results for "foo"`), plus at most two escape-hatch rows — `Run "foo" in shell` and `Search the web for "foo"` — and **never pad the list with weak matches**. A short honest list beats a long dishonest one; that is the lesson of the paragraph above.

---

## 7. What people praise and complain about

### Praised `[B]`
- **Always there, zero setup, one keystroke.** The reason it beats Alfred/Raycast for most people is that it is already installed and already bound to `Cmd-Space`; everything else is a download and a config session.
- **The calculator and unit converter.** Consistently the most-cited "didn't know it did that" feature. Type math, read the answer, `Cmd-C`, done, no app launched.
- **It learns.** Choosing Terminal for `ter` once makes `ter` mean Terminal forever. When ranking works, three characters launch anything.
- **No extra process.** Third-party launchers all sit on top of Spotlight's index anyway, so they inherit its problems and add their own IPC.

### Complained about `[B]`
1. **Results reorder under the cursor.** The most damaging complaint and the one a clone must fix. The list mutates in the moment between typing and pressing Return, so Return opens whatever landed in slot 1. This has gotten worse, not better.
2. **Hidden metadata keywords poison the top hit.** Typing `Calculator` surfaces Stocks; `Calendar` ends up under a dictionary definition. Apps match on keywords users cannot see and cannot predict.
3. **Suggestions crowd out real results.** Up to 83% of the above-the-fold list in Big Sur was web/Siri suggestions. `Search the Web` simultaneously got pushed to the bottom. Both directions wrong.
4. **It got slow.** Freezes of ~0.5 s before the panel responds, beachballs for seconds, ~20% failure rate reported on current hardware. For a launcher, this is fatal.
5. **Tahoe split apps from everything else and then split them badly** — the dedicated app search mode excludes built-in apps like Calendar and Screenshot. *"I don't mentally separate Apple Apps from third party ones when trying to find or search for apps."*
6. **macOS 27 put Siri in slot 1.** With Siri AI on, the field reads "Search or Ask" and Siri heads the list, so a fast `Return` starts a chat when you meant to launch an app. This is complaint #1 with higher stakes.
7. **Full-disk content indexing you didn't ask for**, burning CPU, and content search that drowns real hits in thousands of header-file matches. Several users say `find` or `ripgrep` is still faster in practice.
8. **The order is no longer configurable.** Removed in Sierra, repeatedly requested since, still gone.

### The three rules this hands you
1. **Deterministic ranking.** Same query, same order, every time, visible inputs only. `quick`'s `rank` module should be pure and testable precisely so this is enforceable.
2. **Selection is sticky by identity.** Never by index. Freeze it briefly after mutation. Return must open the row the user was looking at.
3. **Short honest lists.** No padding, no network rows above local rows, no surprise in slot 1.

---

## Sources

- [Spotlight keyboard shortcuts on Mac — Apple Support](https://support.apple.com/guide/mac-help/spotlight-keyboard-shortcuts-mh26783/mac) *(the authoritative shortcut table; page currently documents macOS 27 "Golden Gate" with a version selector back to High Sierra)*
- [Narrow your search results in Spotlight on Mac — Apple Support](https://support.apple.com/guide/mac-help/narrow-search-results-in-spotlight-mchl4d69efd3/mac) *(`/` filter, `kind:` values, refinement keywords, Tab scoping)*
- [Select result categories for Spotlight on Mac — Apple Support](https://support.apple.com/guide/mac-help/select-result-categories-for-spotlight-mchl3e00eae9/mac) *(Modern's three settings groups)*
- [Spotlight settings on Mac — Apple Support](https://support.apple.com/guide/mac-help/spotlight-settings-on-mac-mchl54d95e8a/mac)
- [Inside the Spotlight Menu — Macworld](https://www.macworld.com/article/189931/spotlight1.html) *(Top Hit as a reserved slot; "Apple's secret formula"; Cmd-Up/Down between sections; within-section recency ordering)*
- [How to use Spotlight in Yosemite — Macworld](https://www.macworld.com/article/225438/how-to-use-spotlight-in-yosemite-to-search-for-files-apps-web-info-and-more.html) *(preview pane, `Show All in Finder`, calculator/conversion examples)*
- [10 Mac Spotlight Keyboard Shortcuts — MacMost](https://macmost.com/10-mac-spotlight-keyboard-shortcuts.html) *(Esc once vs twice, Cmd-Space preserving text, Cmd-C/L/D/I/B/H, Cmd-held path display)*
- [Advanced Spotlight Math — MacMost](https://macmost.com/advanced-spotlight-math.html) *(full calculator grammar, `(pi)`/`(e)` parenthesis requirement, no memory functions)*
- [Reset the Spotlight Window Location — MacMost](https://macmost.com/reset-the-spotlight-window-location.html) *(upper-center default, draggable, ~2 s menu-bar-icon hold to reset)*
- [Spotlight Changes in macOS 11 Big Sur — Lacona Blog](https://lacona.app/blog/2020/11/11/spotlight-changes-in-big-sur.html) *(preview pane removal, disclosure chevrons changing Return's meaning, the 83% suggestion figure, click-activates-immediately inconsistency)*
- [Find More Faster with Spotlight — Take Control Books](https://www.takecontrolbooks.com/resources/0169/site/chap07.html) *("you can't resize the Spotlight window"; pre-Sierra drag-to-reorder)*
- [eXtensions: Spotlight preferences (2016)](http://www.extensions.in.th/amitiae/2016/prefs/spot.html) *(21 categories in Sierra; reordering removed; icons removed)*
- [How to Reorder Spotlight Search Results in Mac OS X — TekRevue](https://www.tekrevue.com/tip/reorder-spotlight-search-results/) *(pre-Sierra reordering; the "PDF Documents listed 11th" claim that conflicts with the alphabetical list)*
- [Spotlight (Apple) — Wikipedia](https://en.wikipedia.org/wiki/Spotlight_(Apple)) *(Yosemite centered-panel redesign; calculator/dictionary since Leopard; Tahoe Launchpad merge + actions + clipboard; macOS 27 Siri integration)*
- [Do More With Spotlight in macOS Tahoe — MacRumors](https://www.macrumors.com/how-to/do-more-with-spotlight-in-macos-tahoe/) *(four browse modes, filter chip bar, Quick Keys, Tab/`/`/`kind:` scoping)*
- [How to use the all-new Spotlight in macOS 26 Tahoe — Apple World Today](https://appleworld.today/2026/03/how-to-use-the-all-new-spotlight-in-macos-26-tahoe/)
- [macOS Feature: Spotlight Gets Brighter — SEAL Systems](https://sealsystems.net/go/macos-feature-spotlight-gets-brighter/) *("when you start typing, it tries to auto-complete using the top hit"; the `Apple` → `Configurator` in white example)*
- [How to Use Spotlight as a Calculator and Converter — Mainspring](https://trymainspring.com/blog/spotlight-calculator-mac) *(bare-quantity conversion, Cmd-C copies the result, Return opens Calculator.app with the answer)*
- [Spotlight "Search the Web" Now Buried — Apple Community](https://discussions.apple.com/thread/256161708) *(the no-results regression: web row used to appear immediately, now at the bottom)*
- [Can You Disable Spotlight and Siri in macOS Tahoe? — Hacker News](https://news.ycombinator.com/item?id=46646958) *(ranking decay, 0.5 s freezes and ~20% failures, built-in apps missing from app search, unwanted full-disk indexing, preference for Alfred/Raycast/`find`)*
- [3 Ways to Open Apps Now That Spotlight Keeps Picking the Wrong One — Medium](https://medium.com/the-useful-tech/3-ways-to-open-apps-on-your-mac-now-that-spotlight-keeps-picking-the-wrong-one-ff2c6ab3d178) *(results reordering before Return; hidden metadata keywords; Calculator→Stocks; Siri heading the list in macOS 27)*
- [Using Spotlight with macOS — t-lark](https://t-lark.github.io/posts/using-spotlight-macos/) *(the `ter` → Terminal re-training example)*
- [Spotlight tips for OS X El Capitan & Yosemite — Macworld](https://www.macworld.com/article/668320/spotlight-tips-for-os-x-el-capitan-yosemite.html) *(Tab moves focus into the right-hand pane)*
- [Spotlight in Leopard: Why 750 × 460 pixels? — Betalogue](https://www.betalogue.com/2008/05/06/spotlight-in-leopard-mac-os-x-105-why-750-x-460-pixels/) *(the only hard pixel measurement found anywhere, and it is for the `Show All` Finder window, not the panel)*