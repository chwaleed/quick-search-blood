# Making a keyboard launcher feel instant and smart

Evidence tags: **[E]** = primary/authoritative source cited · **[E~]** = secondary (blog/vendor/benchmark post, directionally right, numbers not independently verified) · **[J]** = my judgement, not sourced.

---

## 1. Latency

### 1.1 The thresholds that actually matter

| Threshold | Meaning | Source |
|---|---|---|
| **0.1 s (100 ms)** | Limit of "immediate response". Below it the UI feels physically connected to the key. | Miller 1968 → Nielsen 1993 **[E]** |
| **1 s** | Limit for uninterrupted flow of thought. Delay is noticed but thought survives. No special feedback needed between 0.1 s and 1 s. | Nielsen **[E]** |
| **10 s** | Limit for keeping attention on the dialogue at all. | Nielsen **[E]** |
| **2–10 ms** | JND for latency in *continuous* direct manipulation (drag): detectable down to **2.38 ms**, reliably perceived at 5–10 ms. | Ng et al., *Designing for Low-Latency Direct-Touch Input*, UIST 2012 **[E]** |

The 2–10 ms figures are for dragging, where the finger and the pixels are compared side by side. A launcher has no continuous manipulation, so those numbers are **not** your budget — but they tell you that discrete-event budgets near 100 ms have enormous headroom and you should not be anywhere near them. **[J]**

Nielsen's 100 ms is the only number that governs launcher design, and it must cover the *whole* chain, not the search. **[J]**

### 1.2 Concrete budget for `quick`  **[J, grounded in the table above]**

| Event | Target | Hard ceiling |
|---|---|---|
| Hotkey press → panel pixels on screen | **≤ 30 ms** | 50 ms |
| Keystroke → glyph visible in input field | **≤ 16 ms** (1 frame) | 33 ms |
| Keystroke → result list updated (in-memory sources) | **≤ 16 ms**, same frame as the glyph | 50 ms |
| Keystroke → slow source (fs index, subprocess) merged in | ≤ 150 ms | 300 ms |
| Enter → the thing actually starts | ≤ 50 ms to *acknowledge* (panel closes), launch can be async | — |

Rule: **the glyph and the results land in the same frame** for anything in RAM. If results arrive a frame or two after the character, users feel the lag even though both are under 50 ms, because the two stimuli are compared against each other, not against an absolute clock. **[J]**

### 1.3 Debounce: debounce the *source*, not the *keystroke*

The conventional advice — debounce 150–250 ms, ~200 ms is a good default, below 200 ms you stop catching fast typists, above 400 ms the delay becomes perceptible **[E~]** — is advice for *network-backed* search. Applying it to a local launcher is a mistake: it inserts 150 ms of dead time to save work that costs microseconds. **[J]**

Tier your sources and apply a different policy to each: **[J]**

- **Tier 0 — in RAM, bounded, sub-5 ms** (apps catalog, calculator, pins, aliases): **no debounce at all**. Score on every keystroke, synchronously, on the UI thread, before you draw the frame. A 3,000-entry `.desktop` catalog at ~1–3 µs per fuzzy score is 3–9 ms worst case; with the early-exit rejection pass (first-char bitmask / char-set bloom filter) it is well under 1 ms for anything past the first character. Budget: if a tier-0 pass exceeds **5 ms** at p99, fix the matcher, do not add a debounce.
- **Tier 1 — local async** (file index query, icon loading, thumbnail): fire immediately but **coalesce to one in-flight request per source**; when a keystroke arrives while a request is running, remember only the latest query and fire it on completion. Equivalent to a *self-tuning* debounce — it naturally relaxes when the source is slow and disappears when it is fast. Cancel by generation token, never by waiting.
- **Tier 2 — expensive/side-effecting** (spawning a process, web suggestions, anything that touches the network or `$PATH` resolution over NFS): **trailing debounce 120–180 ms** plus "fire immediately if the query is a cache hit". **[E~ for the range, J for the structure]**

Additional rule: debounce **never** delays what is already known. The list must repaint with tier-0 results on keystroke N; tier-1/2 results fold in later, appended below the fold line.

### 1.4 Avoiding flicker when results reorder

Seven rules, in descending order of how much they buy you: **[J, with the cited anchors]**

1. **Never clear the list.** Keep the previous result set rendered until the replacement is fully computed, then swap atomically. The visible blank frame is the single biggest contributor to "feels slow". Keeping previous results visible (optionally dimmed) is the standard fix for inter-query flicker **[E~]**.
2. **Key rows by result identity, not list index.** Diff old list against new by stable id. A row that stays in the list must not be destroyed and recreated — if it moves, it moves, and if it doesn't move, nothing about it touches the GPU.
3. **Fixed geometry.** Fixed row height, fixed panel height (or height quantized to `min(n, 8)` rows and changed *at most once* per query, never animated). Height changing per keystroke is the visual equivalent of jitter. Layout shift that moves a target between the user's decision and their action produces mis-activations; keeping shift at/below the CLS 0.10 equivalent is the documented remedy on the web **[E~]** — in a launcher the equivalent is "zero shift above the selected row".
4. **Monotonic query generation counter.** Every async result carries the generation it was computed for. Drop anything stale. Without this, a slow source that returns after the user has typed two more characters rewrites the list with wrong content — this reads as a glitch, not as latency **[E~]**.
5. **No per-row animation.** Fade/slide on rows costs frames and is read as lag. Animate the panel's appearance once (≤ 120 ms) or not at all. **[J]**
6. **No spinner under 150 ms.** Nielsen: between 0.1 s and 1 s, no special feedback is necessary **[E]**. A spinner that appears and vanishes within 200 ms is pure noise and actively makes the app feel slower. If a source is genuinely slow, show a thin inline indicator on *that source's section header*, never over the whole list.
7. **Prefix cache for Backspace.** Cache the finished result list keyed by query string for the last ~8 queries. Backspace then replays a cached list — zero recompute, and provably zero reorder. VS Code does exactly this, remembering the final results of its four most recent exact queries specifically to keep Backspace fast **[E~]**.

### 1.5 Why a prewarmed window beats a fast cold start

Benchmarks of Linux launchers: rofi ~89 ms cold / ~27 ms warm; ulauncher ~1,247 ms cold / ~493 ms warm; pre-caching desktop entries at login takes rofi's first launch from 89 ms to 31 ms **[E~]**. Ulauncher, Albert and Walker-in-service-mode keep a resident process alive for precisely this reason; rofi/fuzzel/tofi/dmenu start fresh each time **[E~]**.

Three structural arguments: **[J]**

- **The cost is front-loaded at the exact moment of peak attention.** The user has just pressed the hotkey and is already typing. Every millisecond before the panel exists is a millisecond of dropped or mis-targeted keystrokes.
- **The cost is irreducible, not optimizable.** For `quick` specifically: dynamic linking, X11 connect + `XGrabKey`, wgpu instance + adapter + device creation, swapchain, **shader module compilation and render-pipeline creation**, font atlas rasterization, and the `.desktop` catalog scan. wgpu device + pipeline creation alone is routinely 50–300 ms on first run. You cannot engineer that under 30 ms; you can only pay it once, at login.
- **A prewarmed window is also the only way to get a correct first frame.** Compile the pipelines, rasterize the atlas, and **render one complete frame into an offscreen/unmapped window at daemon start**. Then the hotkey path is `XMapWindow` + `XSetInputFocus` + present an already-correct frame.

**Prewarm checklist for `quick` on GNOME/X11:** **[J]**

- Daemon owns the `XGrabKey`. Create the window **once**, override-redirect (`override_redirect = True`) so GNOME's WM does not apply its own map animation (that animation alone can add 100–250 ms of perceived delay).
- Keep the window created-but-unmapped between invocations. Map → focus → present; do not create, do not re-create the surface.
- Render one frame at daemon start to force shader/pipeline compilation.
- **Buffer keystrokes from the moment of the hotkey.** Keys typed before focus actually lands must be replayed into the input field, not dropped. Rofi's "lags on startup, misses key presses" bug class is exactly this **[E~]**, and it is the most-reported "this launcher is broken" symptom. Implement: on hotkey, start recording; on `FocusIn`, drain the buffer into the model.
- Re-scan the catalog **on inotify events**, never on open. Everything (voidtools) is the reference model: read the filesystem's own index structure once, then follow the change journal (USN) for incremental updates, giving sub-millisecond queries regardless of corpus size **[E~]**. The Linux analogue: scan `$XDG_DATA_DIRS/applications` once at daemon start, then `inotify` on those directories.
- Idle cost of the daemon must be ~0: no timers, no polling, epoll-blocked. If the daemon burns CPU while idle, users kill it and you are back to cold starts.

---

## 2. Ranking that feels right

### 2.1 Frecency formulas actually in use

**Firefox Places frecency [E]** — points per sampled visit = `(bonus / 100.0) × weight`

- Recency buckets (by visit age): `≤4 d → 100`, `≤14 d → 70`, `≤31 d → 50`, `≤90 d → 30`, else `10`
- Visit-type bonus: typed `200`, bookmark `140`, link `120`, embed/download/redirect `0`
- Final: `ceil(total_visit_count × (Σ points over sampled visits) / n_sampled)`
- Samples the **10 most recent visits** (`places.frecency.numVisits`)
- Mozilla's own docs note the weights "were hand-chosen in a way they were deemed reasonable" **[E]** — treat them as a starting point, not as tuned truth.

The important *structure* here: **frequency multiplies, recency averages.** `total_visit_count` scales the whole thing while recency only shapes the per-visit average. That is what stops a single burst of visits from dominating forever. **[J, reading the formula]**

**zoxide [E]** — score starts at 1, `+1` per access; at query time multiply by a recency factor: `×4` within 1 h, `×2` within 1 day, `÷2` within 1 week, `÷4` otherwise. Aging: when the DB's total score exceeds `_ZO_MAXAGE` (default 10,000), divide every score by `k` so the total becomes ~90% of max, and delete anything that falls below 1. Effective half-life ≈ 1 year.

**Alfred [E, vendor doc]** — a "heuristic fingerprint of your usage, maintained on a **4-week rolling window**", plus **query latching**: the typed query phrase is latched to the selected result, so `c` → Calculator is learned *separately* from `ca` → Calendar. With no usage history it falls back to macOS `Last Used` / `Last Modified`.

**Raycast [E~]** — leans harder on frecency than Alfred; community consensus is that this makes the common case excellent and makes stale/cold items hard to reach, and that the ranking feels "sticky".

### 2.2 What I recommend for `quick` **[J]**

**Use continuous exponential decay, not buckets.** Buckets are step functions: a visit crossing the 4-day boundary drops its contribution from 100 to 70 instantly, so an item can be #1 on Tuesday and #3 on Wednesday with no behaviour change from the user. That discontinuity is a direct cause of "why did it move?".

Store exactly **two numbers per item**: `score: f64`, `last_used: i64`.

```
H = 14 days                        // half-life
decay(dt) = 0.5 ** (dt / H)        // equivalently exp(-λ·dt), λ = ln2/H = 5.73e-7 /s

on_use(item, now, w):
    item.score = item.score * decay(now - item.last_used) + w
    item.last_used = now

frecency(item, now) = item.score * decay(now - item.last_used)
```

This is algebraically identical to `Σᵢ wᵢ · 0.5^((now − tᵢ)/H)` over the full visit history, in O(1) time and 16 bytes. No sampling, no bucket table, no aging pass, no pruning job. Prune lazily: drop rows whose `frecency < 0.01` when you next rewrite the store.

Half-life guidance (tune, but start here):
- **Applications: H = 14 days.** App habits are stable; you want "the thing I use" to survive a two-week holiday.
- **Files/documents: H = 3 days.** Document relevance collapses fast.
- **Commands / calculator history: H = 7 days.**

Weight `w` by action type, borrowing Firefox's spirit: explicit selection from a typed query `w = 1.0`; selection from the empty-query/default list `w = 0.3` (otherwise the top of the empty list self-reinforces into a frozen hall of fame); pinned items are not scored at all, they sort above everything.

**Never let frecency outrank match quality.** Use **hard tiers**, with frecency only ordering *within* a tier:

```
sort key = (tier, -quantize(match_score), -quantize(frecency), len(name), name_lower, id)
```

If frecency is a free-floating additive bonus, you eventually get "I typed `firefox` and the first result was Files". Tiering makes that structurally impossible. The alternative, if you want a single additive score, is a **bounded** boost: `boost = B · log1p(frecency)/log1p(frecency_p95)` with `B` set to ~30% of the *within-tier* score spread and strictly less than the *between-tier* gap.

### 2.3 Stable order while typing

Users hate jumping results for a mechanical reason, not an aesthetic one: launching is an **open-loop, ballistic action**. The expert types `vsc` + Enter as one motor program without reading the screen. If the list reorders between keystroke 3 and Enter, the user launches the wrong thing — and the cost is asymmetric, because the wrong launch may be irreversible while the right launch is cheap. Layout shift moving a target between decision and action is the documented mis-activation mechanism **[E~]**; a reordering list is the same failure with a keyboard. **[J]**

Six concrete mechanisms: **[J, except where noted]**

1. **One matching strategy at all query lengths.** The classic churn source is switching from "prefix only" at 1–2 chars to "fuzzy" at 3+ chars. The list detonates on the third keystroke, every time. Run the full tier ladder from character 1.
2. **Quantize scores before comparing.** Round match scores to integers (fzf-style integer scoring makes this free) and frecency to, say, 1/16ths. Float jitter in the last bits must never be able to swap two rows.
3. **Total deterministic tie-break.** End the sort key with `(len(name), name_lower, stable_id)`. Never leave an unstable sort — the same query must produce byte-identical order every time, forever.
4. **Selection follows identity, not index.** Keep a `selected_id`. On every re-query: if `selected_id` still matches, keep it selected wherever it moved; only reset to index 0 when it drops out of the list **or** when the user has never pressed an arrow key this session.
5. **Hysteresis on the #1 slot.** Once an item is #1 for query `q`, require a challenger to beat it by a margin (e.g. **5%** of score, or 1 full quantization step) before it takes the top row within the same typing session. Costs five lines; removes most of the visible churn.
6. **Query latching — the highest-leverage single feature. [E for the mechanism, Alfred]** Store `query_string → chosen_item_id` (plus a hit count). On an exact query match with ≥2 confirmations, that item is #1, period. This is what makes 1- and 2-character queries work, which is what makes a launcher feel telepathic. Scope it to the **exact** string, not prefixes — Alfred keeps `c` and `ca` as separate latches specifically so they can resolve to different apps. Include a visible escape hatch (Alfred ships "clear knowledge" and "disable latching" **[E]**): a user whose latch is wrong and cannot unlearn it will hate the tool.

### 2.4 Making the first result almost always right

Instrument it, don't guess. Log `(query, chosen_index, chosen_id)` locally on every launch. **[J]**

- **Target: ≥ 90% of launches at index 0, ≥ 98% within the top 3.**
- If index-0 rate is below ~80%, the **ranker** is wrong, not the matcher — more fuzzy cleverness will not help.
- A query whose chosen index is persistently > 0 is a missing latch. You can auto-latch after the same `(query, item)` pair occurs 3 times.
- Track **"typed characters per launch"** as the headline metric. Alfred/Raycast-class feels like ~2–3 characters. If your median is 5+, latching and frecency aren't doing their job.

---

## 3. Empty query

What the best ones do **[E / E~]**:

- **VS Code Quick Open**: empty query → *Recently opened* files **[E~]**.
- **Alfred**: with no usage knowledge, falls back to macOS `Last Used` / `Last Modified` **[E]**.
- **Raycast**: empty root search → pinned/favourites first (in user order), then suggestions (most-used), then commands and applications **[E~]**.
- **Spotlight (macOS 26)**: recents + learned "Quick Keys" + context suggestions for the frontmost app and the clipboard **[E~]**.

Nobody shows nothing. Consensus is clear. **[E~]**

Recommendation for `quick`: **[J]**

1. **Pins first**, in user-chosen order, never re-sorted by anything.
2. Then **top-N by frecency**, N such that `pins + N ≤ 8` rows (one screenful).
3. **Stop.** No pagination, no "all apps" dump. An empty query that lists 2,000 apps teaches the user that the list is meaningless.
4. **Safe types only.** The empty list may contain apps, files and pins. It must **never** contain a shell command, a "run" action, or anything destructive — because Enter-on-empty fires index 0, and that must be harmless by construction.
5. Use the empty state to **teach the sigils**: a single dimmed footer line (`= math · > command · ~ files`), not as list rows. Footer hints cost nothing and remove the need for docs.
6. Weight selections made from the empty list lower (`w = 0.3`, §2.2) so the default list doesn't ossify.

---

## 4. Typing ergonomics

### 4.1 The match ladder (tiers, highest first) **[J, assembled from E sources below]**

| Tier | Match | Example |
|---|---|---|
| T0 | exact name, case-insensitive | `gimp` → GIMP |
| T1 | prefix of name | `fire` → Firefox |
| T2 | word-boundary prefix | `stud` → Visual **Stud**io Code |
| T3 | **initialism / acronym** (query chars == word initials) | `vsc` → **V**isual **S**tudio **C**ode |
| T4 | substring of name | `oft` → Microsoft Edge |
| T5 | subsequence (true fuzzy) with position bonuses | `vscd` → Visual Studio Code |
| T6 | match on secondary fields (GenericName, Keywords, Exec, path) | `browser` → Firefox |

Two load-bearing points:

- **T3 must be its own tier, implemented explicitly.** fzf's gap penalty is deliberately calibrated so the word-boundary bonus (+8) is cancelled by roughly 8 characters of gap — specifically to keep fzf a *fuzzy finder* rather than an *acronym matcher*; short tight matches beat sprawling boundary-hopping ones **[E~, fzf scoring analysis]**. So a pure fzf score will **not** reliably put `vsc` → Visual Studio Code first; `vsc` matching tightly inside some other string wins. If you want initialisms (you do — they are the dominant expert input), compute them separately and tier them above substring. Cheap implementation: precompute an initials string per item (`"vsc"` for Visual Studio Code, plus a variant that splits camelCase and `-`/`_`) and do an exact/prefix match against it.
- **Name always beats description.** VS Code scores the display label first and only falls back to the description **[E~]**; a prefix match on the label gets a much higher base score specifically to elevate it above everything else **[E~]**. Mirror this: no secondary-field match may ever outrank a name match, regardless of score.

### 4.2 Scoring constants worth stealing (fzf) **[E~, from fzf's algo.go analysis]**

```
match                 +16
boundary bonus         +8   (preceding char is a non-word char / string start)
camelCase, A→1 bonus   +7
consecutive-run bonus  (extra per char in a consecutive chunk, seeded by the first char's bonus)
gap start              -3
gap extension          -1
```
Plus: prefer the **leftmost** of equal-scoring matches, and prefer the **shorter haystack** on ties (VS Code breaks ties toward shorter labels **[E~]**).

Use **integer** scores — it makes §2.3's quantization requirement automatic. **[J]**

### 4.3 Case

**Smart case. [J, universal convention in rg/fzf/vim]**
- Query is all-lowercase → case-insensitive match.
- Query contains any uppercase → still match case-insensitively, but **add a bonus** for case-exact matches rather than filtering. Hard case-sensitivity filters punish typos; a bonus gets the same ordering with no dead ends.
- Never require the user to capitalize anything.

### 4.4 Unicode **[J]**

Normalize both sides to NFD and strip combining marks for matching, so `cafe` finds `Café` and `uber` finds `Über`. Add a small bonus (+2) when the accents match exactly, so a user who types the accent gets the accented item first. Fold the common Latin-1 substitutions (`ß→ss`, `æ→ae`, `ø→o`). Match on Unicode scalar values, not bytes — a byte-wise subsequence matcher produces nonsense on multibyte text.

### 4.5 Spaces

**Space = term separator, AND semantics.** Split the query on whitespace; every term must match; total score = Σ (best score per term), plus a small bonus (+8) if the terms' best matches appear in query order. **[J, modelled on fzf's extended-search `AND` and on how people actually type: `code proj`, `term 2`, `sys mon`]**

Four rules that matter more than the choice itself:

1. **The first term must match the name** (tier ≤ T5). Later terms may match secondary fields. Without this, `foo bar` drags in anything whose `Exec` line happens to contain both.
2. **A trailing space must not change the result set.** `"firefox "` and `"firefox"` must produce identical lists — drop empty terms. Users type a space and then pause; a flicker there is unforgivable.
3. **Scoring must be order-independent per term but deterministic overall.** Do not take `max` over permutations; it is both O(n!) and unstable. Sum of per-term bests plus an in-order bonus is monotone and stable.
4. **Sigils bind tighter than spaces.** `> rm -rf /tmp/x` is one command with spaces inside it, not three terms. Parse the sigil first, then stop term-splitting.

### 4.6 Other ergonomics **[J]**

- **No minimum query length.** One-character queries are the expert's main mode (Alfred's canonical example is `c` → Calculator **[E]**). With latching, 1 char is the *fast path*, not the degenerate case.
- Backspace must be free (§1.4 rule 7).
- Treat `/` and `~` as a mode switch into path completion at the first character, with real path semantics (tab-completion, trailing-slash descends) — half-fuzzy path matching satisfies nobody.
- Esc clears the query on first press, closes on second. Never close on the first Esc after the user typed something; they usually want to retype.

---

## 5. Suggestions that feel smart without being annoying

**When to show. [J]** Only when the query's *type* is unambiguous, or when confidence clears a threshold:
- Calculator: query parses as a complete expression → show the result as the top row. (This is the one case where prepending above all other results is correct, because `2+2*7` matches no app and the user's intent is unmistakable.)
- Path (`/`, `~/`, `./`): switch modes entirely.
- URL/domain shape: offer "open in browser" — appended, not prepended.
- Otherwise: suggestions go **below** the matched results, under a visible separator.

**How many. [J]** One suggestion per active interpretation; **3 smart rows maximum**; total list ≤ 8 visible rows. The budget comes from §2.4: every speculative row you add is a row that can land at index 0 and wreck your index-0 accuracy. A launcher that confidently shows one right thing beats one that shows five plausible things.

**Avoiding a destructive wrong default — hard rules. [J]**

1. **The Enter action must be idempotent or trivially reversible.** Launch app: safe. Open file: safe. Focus window: safe. **Run shell command: not safe.** Delete/move/kill: not safe.
2. **Unsafe actions require an explicit sigil or modifier** — `>`/`!` prefix, or Ctrl+Enter — and must **display the exact command string** that will run, verbatim, in the row. Never let a shell interpretation reach index 0 implicitly because nothing else matched. "No results" is a better outcome than "silently ran your query in bash".
3. **Never insert a row above the current selection** after the first 150 ms, or after the user has pressed an arrow key. Append below. This is the keyboard analogue of the layout-shift mis-click **[E~]** and it is how users end up launching the wrong thing from a list that was correct when they decided.
4. **Capture the action target at keydown.** Enter acts on the `id` the selection held when the key went down, not on `list[selected_index]` resolved at keyup. Otherwise a result arriving in that 30 ms window changes what Enter does.
5. **Secondary interpretations live in the footer, not the list.** Show "⇥ run as command" as a dimmed hint with Tab to switch, rather than materializing a command row that can be selected by accident.
6. **Confidence gate.** Suggestion appears only above a score threshold. A low-confidence suggestion shown "just in case" is strictly worse than nothing: it adds a row, shifts the list, and is usually wrong.

---

## 6. Anti-patterns

Each with its fix. **[J, with the cited anchor where one exists]**

**Makes it feel slow**

| Anti-pattern | Fix |
|---|---|
| Cold start per invocation (ulauncher ~1,247 ms cold / ~493 ms warm **[E~]**) | Resident daemon + pre-created, pre-rendered, unmapped window (§1.5) |
| Dropping keystrokes typed during map/focus (rofi's classic bug **[E~]**) | Buffer from hotkey time, drain on `FocusIn` |
| Clearing the list before the replacement is ready | Keep the old list, swap atomically |
| Spinner on every keystroke | No feedback under 150 ms **[E]**; inline per-source indicator only |
| Panel height changing per keystroke | Fixed/quantized height, changed at most once per query |
| Per-row fade/slide animation | Animate nothing in the list; one ≤120 ms panel fade at most |
| Blocking the UI thread on any source | Every source async with a generation token; UI thread only sorts + draws |
| No request cancellation → stale results overwrite fresh ones **[E~]** | Monotonic generation counter, drop late responses |
| Re-scanning `.desktop`/filesystem on every open | Scan once + `inotify`; the Everything/USN model gives sub-ms queries at any corpus size **[E~]** |
| 150–250 ms debounce on an in-RAM source **[E~ is the advice; misapplying it is the anti-pattern]** | Zero debounce for tier-0; coalesce for tier-1 (§1.3) |
| Recomputing from scratch on Backspace | Prefix cache of the last ~8 queries **[E~ VS Code]** |

**Makes it feel dumb**

| Anti-pattern | Fix |
|---|---|
| Switching match strategy at a query-length threshold | One ladder, from char 1 |
| Requiring 3 characters before searching | Search at 1 |
| Sorting by raw floats → tie jitter reorders rows | Integer/quantized scores + total deterministic tie-break |
| Frecency allowed to outrank match quality (the "sticky Raycast" complaint **[E~]**) | Hard tiers; frecency orders *within* a tier only |
| Bucketed recency → rank flips when a visit crosses a boundary (Firefox's 4/14/31/90-day steps, weights self-described as hand-chosen **[E]**) | Continuous exponential decay, `0.5^(Δt/H)` |
| Expecting fzf-style fuzzy scoring to handle acronyms (its gap penalty is tuned to *prevent* that **[E~]**) | Explicit initialism tier (T3) |
| Secondary fields (Exec/Keywords/path) outranking names | Name match always wins **[E~ VS Code]** |
| Selection tracked by index instead of identity | `selected_id`, not `selected_index` |
| Empty query shows nothing (or shows everything) | Pins + top-8 frecency, then stop (§3) |
| Learned ranking with no escape hatch | User-visible pin + "forget this result" + "reset learning" **[E, Alfred ships all three]** |
| File-content search mixed into the main list | Separate mode — VS Code deliberately keeps content search out of Quick Open **[E~]** |
| Unbounded result list | Cap at 8 visible / ~50 computed |
| Trailing space changes the result set | Drop empty terms |
| Reordering between keydown and keyup | Capture target at keydown |

---

## Implementation order for `quick` **[J]**

1. **Daemon + prewarmed unmapped window + keystroke buffer.** Biggest single perceived-speed win; everything else is invisible without it. Measure hotkey→first-frame; gate at 30 ms.
2. **Tier ladder + integer fzf-style scoring + deterministic total tie-break.** Pure module, `blood test` without `BLOOD_CC`.
3. **Frecency: `(score, last_used)` with `H = 14 d`.** ~15 lines, pure, one unit test asserting `on_use` twice at `t` and `t+H` gives `score ≈ 1.5`, and that `frecency` is monotone decreasing in `dt`.
4. **Query latching** (`query → id`, auto-latch at 3 confirmations, user-clearable). Where the "telepathic" feeling comes from.
5. **Empty-query list** (pins + top-8, safe types only).
6. **Prefix cache + generation tokens + no-clear repaint.**
7. **Instrumentation**: hotkey→frame, keystroke→repaint, dropped keystrokes, `chosen_index` histogram, chars-per-launch. Without the `chosen_index` histogram you are tuning ranking blind.

Deliberate ceilings worth marking in the code as `// ponytail:` — linear scan over the whole catalog per keystroke (fine to ~50k items, add a trigram/first-char index if it stops fitting in 5 ms); single global `H` per source type (per-item adaptive half-life only if the histogram demands it); latch keyed on exact strings only (prefix latching has nastier failure modes than it solves).

---

## Sources

- [Response time in UX (Miller 1968 / Nielsen's 0.1 s / 1 s / 10 s)](https://www.fundament.design/p/response-time-in-ux)
- [Magic Numbers or Psychological Thresholds? — Web Performance Calendar](https://calendar.perfplanet.com/2019/magic-numbers-or-psychological-thresholds/)
- [Interaction design skills: response-time reference](https://github.com/rastian/interaction-design-skills/blob/main/reference/response-time.md)
- [Ng et al., Designing for Low-Latency Direct-Touch Input (UIST 2012)](https://dl.acm.org/doi/pdf/10.1145/2380116.2380174)
- [How Fast Is Fast Enough? A Study of the Effects of Latency in Direct-Touch Pointing Tasks (CHI 2013)](https://www.tactuallabs.com/papers/howFastIsFastEnoughCHI13.pdf)
- [The Places frecency algorithm (Mozilla docs mirror)](http://www.devdoc.net/web/developer.mozilla.org/en-US/docs/The_Places_frecency_algorithm.html)
- [Firefox urlbar Ranking — Firefox Source Docs](https://firefox-source-docs.mozilla.org/browser/urlbar/ranking.html)
- [Federated Learning for Ranking Browser History Suggestions (arXiv)](https://arxiv.org/pdf/1911.11807)
- [zoxide(1) manual — frecency and aging](https://man.archlinux.org/man/zoxide.1.en)
- [How Zoxide's Decay Algorithm Works](https://www.myweirdprompts.com/episode/decaying-algorithms-zoxide/)
- [Alfred — Understanding Result Ordering (knowledge, 4-week window, query latching)](https://www.alfredapp.com/help/kb/understanding-result-ordering/)
- [Alfred forum — Forget preferred result](https://www.alfredforum.com/topic/5250-forget-preferred-result/)
- [Alfred vs Raycast — Josh Collinsworth](https://joshcollinsworth.com/blog/alfred-raycast)
- [fzf — src/algo/algo.go](https://github.com/junegunn/fzf/blob/master/src/algo/algo.go)
- [FuzzyMatchV2: fzf's scoring algorithm, visualized](https://timothya.com/learning/fzf)
- [fzf fuzzy matching algorithm (DeepWiki)](https://deepwiki.com/junegunn/fzf/2.2-fuzzy-matching-algorithm)
- [VS Code — bounding Quick Open ranking memory and reusing recent results (PR #351881)](https://github.com/microsoft/vscode/pull/351881)
- [Debouncing Search-as-You-Type Requests](https://www.full-stack-search.com/search-frontend-ux-patterns/search-as-you-type-interfaces/debouncing-search-as-you-type-requests/)
- [Search Autocomplete & Typeahead: the 200ms-or-don't-bother UX surface](https://www.vibeweek.ai/grow/search-autocomplete-typeahead-chat)
- [In-app search UX that feels instant: debounce, cache, relevance](https://koder.ai/blog/instant-in-app-search-ux)
- [Rofi Is the Best Application Launcher for Linux (Benchmarked)](https://lifetips.alibaba.com/tech-efficiency/the-best-application-launcher-for-linux)
- [rofi #494 — lags on startup, misses key presses](https://github.com/davatorium/rofi/issues/494)
- [Ulauncher #666 — startup too slow](https://github.com/Ulauncher/Ulauncher/issues/666)
- [Everything (software) — Wikipedia (MFT + USN journal indexing)](https://en.wikipedia.org/wiki/Everything_(software))
- [Why Windows Search feels broken, and how Everything finds a file in milliseconds](https://dev.to/softjoo/why-windows-search-feels-broken-and-how-everything-finds-a-file-in-milliseconds-537h)
- [How cumulative layout shift causes mis-taps](https://agentix.io/journal/how-cumulative-layout-shift-causes-mobile-shoppers-to-tap)
- [Raycast (software) — Wikipedia](https://en.wikipedia.org/wiki/Raycast_(software))