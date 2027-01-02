// Launcher window properties that pkg/ui's X11 backend does not set for an
// activating FloatingPanel.
//
// `x11_linux.c` computes `override_redirect = no_key || is_overlay` and only
// sets `_NET_WM_WINDOW_TYPE` when one of those holds, so a focusable panel is
// left as a plain managed window and mutter decorates it. These helpers find
// our own top-level by `_NET_WM_PID`, strip decorations through
// `_MOTIF_WM_HINTS` *before the window is first mapped* (setting them after a
// map makes mutter withdraw and remap, which desyncs `ui`'s visibility state),
// and on each show move the panel and demand activation with a source-2
// `_NET_ACTIVE_WINDOW` message, which is the indication pagers use and which
// mutter honors despite focus-stealing prevention.
//
// This opens its own xcb connection rather than borrowing `ui`'s, because the
// native window id is not exported. Properties are global to the X server, so
// a second connection is sufficient and avoids coupling to private layout.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>
#include <math.h>

typedef struct {
    uint32_t flags;
    uint32_t functions;
    uint32_t decorations;
    int32_t input_mode;
    uint32_t status;
} MotifHints;

#define MOTIF_HINTS_DECORATIONS 2u

static xcb_connection_t *q_conn(void) {
    static xcb_connection_t *cached = NULL;
    if (cached && !xcb_connection_has_error(cached)) return cached;
    cached = xcb_connect(NULL, NULL);
    if (xcb_connection_has_error(cached)) {
        xcb_disconnect(cached);
        cached = NULL;
    }
    return cached;
}

static xcb_screen_t *q_screen(xcb_connection_t *c) {
    const xcb_setup_t *setup = xcb_get_setup(c);
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(setup);
    return it.rem ? it.data : NULL;
}

static xcb_atom_t q_atom(xcb_connection_t *c, const char *name) {
    xcb_intern_atom_cookie_t ck = xcb_intern_atom(c, 0, (uint16_t)strlen(name), name);
    xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, ck, NULL);
    xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
    free(r);
    return a;
}

// True when `w` carries `_NET_WM_PID` equal to this process.
static int q_is_ours(xcb_connection_t *c, xcb_window_t w, xcb_atom_t pid_atom, uint32_t me) {
    xcb_get_property_cookie_t ck =
        xcb_get_property(c, 0, w, pid_atom, XCB_ATOM_CARDINAL, 0, 1);
    xcb_get_property_reply_t *r = xcb_get_property_reply(c, ck, NULL);
    if (!r) return 0;
    int ok = 0;
    if (xcb_get_property_value_length(r) >= 4) {
        uint32_t pid = *(uint32_t *)xcb_get_property_value(r);
        ok = (pid == me);
    }
    free(r);
    return ok;
}

// Depth-limited search of the root's children for a window owned by this
// process. The panel is still unmapped and unreparented when this runs, so one
// level below the root is enough; the second level covers a WM that has already
// reparented it.
static xcb_window_t q_find_own_window(xcb_connection_t *c, xcb_screen_t *scr) {
    xcb_atom_t pid_atom = q_atom(c, "_NET_WM_PID");
    if (pid_atom == XCB_ATOM_NONE) return XCB_NONE;
    uint32_t me = (uint32_t)getpid();

    xcb_query_tree_reply_t *top =
        xcb_query_tree_reply(c, xcb_query_tree(c, scr->root), NULL);
    if (!top) return XCB_NONE;

    xcb_window_t found = XCB_NONE;
    xcb_window_t *kids = xcb_query_tree_children(top);
    int n = xcb_query_tree_children_length(top);
    for (int i = 0; i < n && found == XCB_NONE; i++) {
        if (q_is_ours(c, kids[i], pid_atom, me)) {
            found = kids[i];
            break;
        }
        xcb_query_tree_reply_t *sub =
            xcb_query_tree_reply(c, xcb_query_tree(c, kids[i]), NULL);
        if (!sub) continue;
        xcb_window_t *gk = xcb_query_tree_children(sub);
        int m = xcb_query_tree_children_length(sub);
        for (int j = 0; j < m; j++) {
            if (q_is_ours(c, gk[j], pid_atom, me)) {
                found = gk[j];
                break;
            }
        }
        free(sub);
    }
    free(top);
    return found;
}

// Strips decorations and marks the window as a floating utility surface.
// Returns the window id, or 0 when the window could not be found.
uint64_t quick_x11_style(void) {
    xcb_connection_t *c = q_conn();
    if (!c) return 0;
    xcb_screen_t *scr = q_screen(c);
    if (!scr) return 0;
    xcb_window_t w = q_find_own_window(c, scr);
    if (w == XCB_NONE) return 0;

    MotifHints hints = { MOTIF_HINTS_DECORATIONS, 0, 0, 0, 0 };
    xcb_atom_t motif = q_atom(c, "_MOTIF_WM_HINTS");
    if (motif != XCB_ATOM_NONE) {
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, motif, motif, 32, 5, &hints);
    }

    // A launcher panel is not an application window, and saying so is what
    // keeps it out of the dash and the window switcher. Without this mutter
    // sees an untyped window, defaults it to _NET_WM_WINDOW_TYPE_NORMAL and
    // lists it as a running app — with a generic cog for an icon, since
    // nothing matches its WM_CLASS.
    //
    // The type is read when the window is mapped, so setting it here (while
    // still unmapped) is both correct and the only chance to set it.
    xcb_atom_t wtype = q_atom(c, "_NET_WM_WINDOW_TYPE");
    xcb_atom_t utility = q_atom(c, "_NET_WM_WINDOW_TYPE_UTILITY");
    if (wtype != XCB_ATOM_NONE && utility != XCB_ATOM_NONE) {
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, wtype, XCB_ATOM_ATOM, 32, 1, &utility);
    }

    // Keep it off the taskbar and the window switcher, and above normal windows.
    xcb_atom_t state = q_atom(c, "_NET_WM_STATE");
    xcb_atom_t above = q_atom(c, "_NET_WM_STATE_ABOVE");
    xcb_atom_t no_task = q_atom(c, "_NET_WM_STATE_SKIP_TASKBAR");
    xcb_atom_t no_pager = q_atom(c, "_NET_WM_STATE_SKIP_PAGER");
    if (state != XCB_ATOM_NONE) {
        xcb_atom_t vals[3] = { above, no_task, no_pager };
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, state, XCB_ATOM_ATOM, 32, 3, vals);
    }
    xcb_flush(c);
    return (uint64_t)w;
}

// Re-asserts SKIP_TASKBAR and SKIP_PAGER on a window that is already mapped.
//
// The REPLACE in `quick_x11_style` only holds while the window is unmapped.
// Once it is mapped, `pkg/ui` and mutter rewrite `_NET_WM_STATE` for their own
// reasons (STICKY, FOCUSED) and our two atoms are dropped with it — verified
// with xprop, which showed only ABOVE, STICKY and FOCUSED on a live panel while
// this file had been setting all three since the first commit.
//
// EWMH is explicit that a mapped window's state is changed by sending
// _NET_WM_STATE to the ROOT window, not by writing the property, so that is
// what this does. _NET_WM_STATE_ADD is 1.
uint64_t quick_x11_skip_taskbar(uint64_t wid) {
    xcb_connection_t *c = q_conn();
    if (!c || wid == 0) return 0;
    xcb_screen_t *scr = q_screen(c);
    if (!scr) return 0;

    xcb_atom_t state = q_atom(c, "_NET_WM_STATE");
    xcb_atom_t no_task = q_atom(c, "_NET_WM_STATE_SKIP_TASKBAR");
    xcb_atom_t no_pager = q_atom(c, "_NET_WM_STATE_SKIP_PAGER");
    if (state == XCB_ATOM_NONE || no_task == XCB_ATOM_NONE || no_pager == XCB_ATOM_NONE) return 0;

    // Both atoms in one message: _NET_WM_STATE carries two properties in
    // data[1] and data[2] precisely so a pair can be toggled atomically.
    xcb_client_message_event_t ev;
    memset(&ev, 0, sizeof ev);
    ev.response_type = XCB_CLIENT_MESSAGE;
    ev.format = 32;
    ev.window = (xcb_window_t)wid;
    ev.type = state;
    ev.data.data32[0] = 1;            // _NET_WM_STATE_ADD
    ev.data.data32[1] = no_task;
    ev.data.data32[2] = no_pager;
    ev.data.data32[3] = 2;            // source indication: pager
    ev.data.data32[4] = 0;

    xcb_send_event(
        c, 0, scr->root,
        XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
        (const char *)&ev);
    xcb_flush(c);
    return 1;
}

// Moves the panel to `(x, y)`, raises it, and demands keyboard focus.
// Returns 1 on success.
uint64_t quick_x11_present(uint64_t wid, int32_t x, int32_t y) {
    xcb_connection_t *c = q_conn();
    if (!c || wid == 0) return 0;
    xcb_screen_t *scr = q_screen(c);
    if (!scr) return 0;
    xcb_window_t w = (xcb_window_t)wid;

    uint32_t geom[3] = { (uint32_t)x, (uint32_t)y, XCB_STACK_MODE_ABOVE };
    xcb_configure_window(
        c, w,
        XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_STACK_MODE,
        geom);

    // Source indication 2 ("pager") is the one mutter accepts without a user
    // input timestamp; source 1 would be refused by focus-stealing prevention.
    xcb_atom_t active = q_atom(c, "_NET_ACTIVE_WINDOW");
    if (active != XCB_ATOM_NONE) {
        xcb_client_message_event_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.response_type = XCB_CLIENT_MESSAGE;
        ev.format = 32;
        ev.window = w;
        ev.type = active;
        ev.data.data32[0] = 2;
        ev.data.data32[1] = XCB_CURRENT_TIME;
        ev.data.data32[2] = 0;
        xcb_send_event(c, 0, scr->root,
                       XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
                       (const char *)&ev);
    }
    xcb_set_input_focus(c, XCB_INPUT_FOCUS_POINTER_ROOT, w, XCB_CURRENT_TIME);
    xcb_flush(c);
    return 1;
}

// Whether `wid` is the window the WM currently considers active.
//
// Focus-out events can be stale by the time they are acted on: forcing focus
// in `quick_x11_present` produces a brief out/in flap, and a dismissal driven
// by the event alone would close the panel the instant it opened. Asking the
// server what is active *now* removes the race entirely, with no timers and no
// frame counting.
uint64_t quick_x11_is_active(uint64_t wid) {
    xcb_connection_t *c = q_conn();
    if (!c || wid == 0) return 0;
    xcb_screen_t *scr = q_screen(c);
    if (!scr) return 0;
    // `_NET_ACTIVE_WINDOW` is maintained by the window manager and lags: when
    // a focus-out is delivered, mutter has not necessarily rewritten it yet,
    // so reading it here reports the panel as still active and the dismissal
    // is dropped. `GetInputFocus` is the server's own state, updated before
    // the event is sent, so it is authoritative at exactly this moment.
    xcb_get_input_focus_reply_t *f =
        xcb_get_input_focus_reply(c, xcb_get_input_focus(c), NULL);
    if (!f) return 0;
    xcb_window_t focus = f->focus;
    free(f);

    if (focus == XCB_NONE || focus == XCB_INPUT_FOCUS_POINTER_ROOT) return 0;
    // A reparenting WM focuses the frame, not the client, so walk up to the
    // root looking for our window.
    xcb_window_t cur = focus;
    for (int depth = 0; depth < 16 && cur != XCB_NONE && cur != scr->root; depth++) {
        if (cur == (xcb_window_t)wid) return 1;
        xcb_query_tree_reply_t *t =
            xcb_query_tree_reply(c, xcb_query_tree(c, cur), NULL);
        if (!t) return 0;
        cur = t->parent;
        free(t);
    }
    return 0;
}

// Usable screen size in pixels, for centering. Returns 1 on success.
uint64_t quick_x11_screen_size(int32_t *out, uint64_t out_len) {
    if (!out || out_len < 2) return 0;
    xcb_connection_t *c = q_conn();
    if (!c) return 0;
    xcb_screen_t *scr = q_screen(c);
    if (!scr) return 0;
    out[0] = (int32_t)scr->width_in_pixels;
    out[1] = (int32_t)scr->height_in_pixels;
    return 1;
}

// ---------------------------------------------------------------------------
// Rounded corners, by clipping the window itself.
//
// The panel already draws a rounded rect, but the area outside it is NOT
// transparent: this machine's wgpu surface never advertises a premultiplied
// alpha mode, so pkg/ui falls back to an opaque clear and the cut-out corners
// render as the dark theme colour. Measured: corner pixels #151517 against a
// #DCD9CE wallpaper, with a clean radius-16 arc through them. The rounding was
// real all along; only the hole was filled in.
//
// So the corners are cut from the window itself with the X11 SHAPE extension,
// which the server honours regardless of what the renderer clears to.
//
// SHAPE is driven over raw xcb through xcb_send_request rather than linking
// libxcb-shape, whose development headers are not installed here and which
// would add a package just to send one request.

#define SHAPE_MINOR_RECTANGLES 1
#define SHAPE_OP_SET           0
#define SHAPE_KIND_BOUNDING    0
#define SHAPE_ORDER_UNSORTED   0

typedef struct {
    uint8_t  major_opcode;
    uint8_t  minor_opcode;
    uint16_t length;
    uint8_t  operation;
    uint8_t  destination_kind;
    uint8_t  ordering;
    uint8_t  pad0;
    uint32_t destination_window;
    int16_t  x_offset;
    int16_t  y_offset;
} ShapeRectanglesRequest;

// Major opcode of the SHAPE extension, or 0 when the server lacks it.
static uint8_t q_shape_opcode(xcb_connection_t *c) {
    static uint8_t cached = 0;
    static int probed = 0;
    if (probed) return cached;
    probed = 1;
    xcb_query_extension_reply_t *r =
        xcb_query_extension_reply(c, xcb_query_extension(c, 5, "SHAPE"), NULL);
    if (r && r->present) cached = r->major_opcode;
    free(r);
    return cached;
}

// Clips `wid` to a rounded rectangle of `w` by `h` with corner `radius`.
static void q_apply_round(xcb_connection_t *c, xcb_window_t w,
                          uint32_t width, uint32_t height, uint32_t radius) {
    uint8_t major = q_shape_opcode(c);
    if (major == 0 || width == 0 || height == 0) return;
    if (radius * 2 > width) radius = width / 2;
    if (radius * 2 > height) radius = height / 2;

    // One rectangle per scanline. A span-per-row region is exact for a shape
    // this small and avoids approximating the arc with a handful of boxes,
    // which is what makes cheap rounded windows look chewed.
    xcb_rectangle_t *rects = (xcb_rectangle_t *)malloc(sizeof(xcb_rectangle_t) * height);
    if (!rects) return;
    uint32_t n = 0;
    for (uint32_t y = 0; y < height; y++) {
        uint32_t inset = 0;
        if (y < radius) {
            double dy = (double)radius - 0.5 - (double)y;
            double dx = (double)radius - sqrt((double)radius * radius - dy * dy);
            inset = (uint32_t)(dx + 0.5);
        } else if (y >= height - radius) {
            double dy = (double)y - ((double)height - (double)radius - 0.5);
            double dx = (double)radius - sqrt((double)radius * radius - dy * dy);
            inset = (uint32_t)(dx + 0.5);
        }
        if (inset * 2 >= width) continue;
        rects[n].x = (int16_t)inset;
        rects[n].y = (int16_t)y;
        rects[n].width = (uint16_t)(width - inset * 2);
        rects[n].height = 1;
        n++;
    }

    ShapeRectanglesRequest req;
    memset(&req, 0, sizeof(req));
    req.minor_opcode = SHAPE_MINOR_RECTANGLES;
    req.operation = SHAPE_OP_SET;
    req.destination_kind = SHAPE_KIND_BOUNDING;
    req.ordering = SHAPE_ORDER_UNSORTED;
    req.destination_window = (uint32_t)w;

    // `ext` NULL means `opcode` is used as the major opcode verbatim and byte 1
    // is left exactly as set above, which is how a dynamically-resolved
    // extension request is issued without its generated bindings.
    static const xcb_protocol_request_t proto = {
        .count = 2, .ext = NULL, .opcode = 0, .isvoid = 1
    };
    xcb_protocol_request_t pr = proto;
    pr.opcode = major;

    struct iovec parts[6];
    parts[2].iov_base = (char *)&req;
    parts[2].iov_len = sizeof(req);
    parts[3].iov_base = (char *)rects;
    parts[3].iov_len = sizeof(xcb_rectangle_t) * n;
    xcb_send_request(c, 0, parts + 2, &pr);
    xcb_flush(c);
    free(rects);
}

// Re-clips the panel whenever its geometry changed. Cheap to call every turn:
// one GetGeometry round trip, and the shape request only goes out on a change.
uint64_t quick_x11_round(uint64_t wid, uint64_t radius) {
    xcb_connection_t *c = q_conn();
    if (!c || wid == 0) return 0;
    xcb_window_t w = (xcb_window_t)wid;
    xcb_get_geometry_reply_t *g =
        xcb_get_geometry_reply(c, xcb_get_geometry(c, w), NULL);
    if (!g) return 0;

    static uint32_t last_w = 0, last_h = 0;
    static uint64_t last_win = 0;
    uint32_t gw = g->width, gh = g->height;
    free(g);
    if (gw == last_w && gh == last_h && wid == last_win) return 1;
    last_w = gw; last_h = gh; last_win = wid;

    q_apply_round(c, w, gw, gh, (uint32_t)radius);
    return 1;
}

// ---------------------------------------------------------------------------
// CLIPBOARD
//
// X11 has no clipboard daemon: the "clipboard" is a protocol where one client
// OWNS a selection and every paste is a round trip to that owner. So copying
// is not a call, it is a commitment — we must hold the selection and answer
// SelectionRequest for as long as the text should remain pastable.
//
// This is why copy could not be done through pkg/ui: it hands out no window
// to own a selection with, and no hook to answer requests from. We own a
// dedicated unmapped window on our own connection instead, and `pump` is
// called once per daemon turn to service whatever arrived.
//
// Reading the clipboard (for history) is the mirror image: ask the current
// owner to convert its selection into a property on our window, then collect
// the answer when it arrives. XFIXES would notify us of changes, but its
// headers are not installed here, so the daemon polls instead.

#define Q_CLIP_MAX 65536

static xcb_window_t q_owner_win = 0;
static uint8_t *q_clip_text = NULL;     // what WE published
static size_t   q_clip_len  = 0;
static uint8_t *q_clip_seen = NULL;     // what we last READ from someone else
static size_t   q_clip_seen_len = 0;
static int      q_clip_fresh = 0;       // a newly observed value is waiting

typedef struct {
    xcb_atom_t clipboard, utf8, targets, timestamp, prop, text, plain;
} QClipAtoms;
static QClipAtoms q_ca;
static int q_ca_ready = 0;

static void q_clip_atoms(xcb_connection_t *c) {
    if (q_ca_ready) return;
    q_ca_ready = 1;
    q_ca.clipboard = q_atom(c, "CLIPBOARD");
    q_ca.utf8      = q_atom(c, "UTF8_STRING");
    q_ca.targets   = q_atom(c, "TARGETS");
    q_ca.timestamp = q_atom(c, "TIMESTAMP");
    q_ca.prop      = q_atom(c, "QUICK_CLIPBOARD");
    q_ca.text      = q_atom(c, "TEXT");
    q_ca.plain     = q_atom(c, "text/plain;charset=utf-8");
}

// A 1x1 unmapped window, created once, purely to hold the selection.
static xcb_window_t q_owner(xcb_connection_t *c, xcb_screen_t *scr) {
    if (q_owner_win) return q_owner_win;
    q_owner_win = xcb_generate_id(c);
    uint32_t mask = XCB_CW_EVENT_MASK;
    uint32_t vals[1] = { XCB_EVENT_MASK_PROPERTY_CHANGE };
    xcb_create_window(c, XCB_COPY_FROM_PARENT, q_owner_win, scr->root,
                      -10, -10, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
                      scr->root_visual, mask, vals);
    xcb_flush(c);
    return q_owner_win;
}

// Publishes `text` on the CLIPBOARD selection. Returns 1 when we became the
// owner. The text is held until replaced or until another client takes the
// selection from us.
uint64_t quick_x11_clipboard_set(const uint8_t *text, uint64_t len) {
    xcb_connection_t *c = q_conn();
    if (!c || !text || len == 0 || len > Q_CLIP_MAX) return 0;
    xcb_screen_t *scr = q_screen(c);
    if (!scr) return 0;
    q_clip_atoms(c);
    xcb_window_t w = q_owner(c, scr);
    if (!w || q_ca.clipboard == XCB_ATOM_NONE) return 0;

    uint8_t *copy = (uint8_t *)malloc(len);
    if (!copy) return 0;
    memcpy(copy, text, len);
    free(q_clip_text);
    q_clip_text = copy;
    q_clip_len = (size_t)len;

    xcb_set_selection_owner(c, w, q_ca.clipboard, XCB_CURRENT_TIME);
    xcb_flush(c);
    xcb_get_selection_owner_reply_t *r =
        xcb_get_selection_owner_reply(c, xcb_get_selection_owner(c, q_ca.clipboard), NULL);
    int ok = r && r->owner == w;
    free(r);
    return ok ? 1 : 0;
}

static void q_send_notify(xcb_connection_t *c, xcb_selection_request_event_t *rq, xcb_atom_t prop) {
    xcb_selection_notify_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.response_type = XCB_SELECTION_NOTIFY;
    ev.time = rq->time;
    ev.requestor = rq->requestor;
    ev.selection = rq->selection;
    ev.target = rq->target;
    ev.property = prop;
    xcb_send_event(c, 0, rq->requestor, 0, (const char *)&ev);
    xcb_flush(c);
}

// Answers one paste. Refusing is `property = None`, which is how a requestor
// learns to try a different target rather than hanging.
static void q_serve_request(xcb_connection_t *c, xcb_selection_request_event_t *rq) {
    if (!q_clip_text || rq->property == XCB_ATOM_NONE) {
        q_send_notify(c, rq, XCB_ATOM_NONE);
        return;
    }
    if (rq->target == q_ca.targets) {
        xcb_atom_t list[5] = { q_ca.targets, q_ca.timestamp, q_ca.utf8, XCB_ATOM_STRING, q_ca.plain };
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, rq->requestor, rq->property,
                            XCB_ATOM_ATOM, 32, 5, list);
        q_send_notify(c, rq, rq->property);
        return;
    }
    if (rq->target == q_ca.timestamp) {
        uint32_t t = XCB_CURRENT_TIME;
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, rq->requestor, rq->property,
                            XCB_ATOM_INTEGER, 32, 1, &t);
        q_send_notify(c, rq, rq->property);
        return;
    }
    if (rq->target == q_ca.utf8 || rq->target == XCB_ATOM_STRING ||
        rq->target == q_ca.text || rq->target == q_ca.plain) {
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, rq->requestor, rq->property,
                            rq->target == XCB_ATOM_STRING ? XCB_ATOM_STRING : q_ca.utf8,
                            8, (uint32_t)q_clip_len, q_clip_text);
        q_send_notify(c, rq, rq->property);
        return;
    }
    q_send_notify(c, rq, XCB_ATOM_NONE);
}

static void q_collect_value(xcb_connection_t *c) {
    xcb_get_property_reply_t *r = xcb_get_property_reply(
        c, xcb_get_property(c, 1, q_owner_win, q_ca.prop, XCB_GET_PROPERTY_TYPE_ANY, 0, Q_CLIP_MAX / 4), NULL);
    if (!r) return;
    int n = xcb_get_property_value_length(r);
    if (n > 0 && n <= Q_CLIP_MAX) {
        const uint8_t *v = (const uint8_t *)xcb_get_property_value(r);
        int same = (q_clip_seen && (size_t)n == q_clip_seen_len &&
                    memcmp(v, q_clip_seen, (size_t)n) == 0);
        if (!same) {
            uint8_t *copy = (uint8_t *)malloc((size_t)n);
            if (copy) {
                memcpy(copy, v, (size_t)n);
                free(q_clip_seen);
                q_clip_seen = copy;
                q_clip_seen_len = (size_t)n;
                q_clip_fresh = 1;
            }
        }
    }
    free(r);
}

// Services pending selection traffic. Call once per daemon turn; it never
// blocks. Returns the number of events handled.
uint64_t quick_x11_clipboard_pump(void) {
    xcb_connection_t *c = q_conn();
    if (!c) return 0;
    q_clip_atoms(c);
    uint64_t n = 0;
    xcb_generic_event_t *e;
    while ((e = xcb_poll_for_event(c)) != NULL) {
        switch (e->response_type & 0x7f) {
            case XCB_SELECTION_REQUEST:
                q_serve_request(c, (xcb_selection_request_event_t *)e);
                n++;
                break;
            case XCB_SELECTION_NOTIFY: {
                xcb_selection_notify_event_t *sn = (xcb_selection_notify_event_t *)e;
                if (sn->property != XCB_ATOM_NONE) q_collect_value(c);
                n++;
                break;
            }
            case XCB_SELECTION_CLEAR:
                // Someone else copied. Our text is no longer pastable, and
                // holding it would mean answering with stale content.
                free(q_clip_text);
                q_clip_text = NULL;
                q_clip_len = 0;
                n++;
                break;
            default: break;
        }
        free(e);
    }
    return n;
}

// Asks the current owner for the clipboard as UTF-8. The answer arrives later,
// through `pump`; collect it with `clipboard_take`.
uint64_t quick_x11_clipboard_request(void) {
    xcb_connection_t *c = q_conn();
    if (!c) return 0;
    xcb_screen_t *scr = q_screen(c);
    if (!scr) return 0;
    q_clip_atoms(c);
    xcb_window_t w = q_owner(c, scr);
    if (!w || q_ca.clipboard == XCB_ATOM_NONE || q_ca.utf8 == XCB_ATOM_NONE) return 0;
    xcb_convert_selection(c, w, q_ca.clipboard, q_ca.utf8, q_ca.prop, XCB_CURRENT_TIME);
    xcb_flush(c);
    return 1;
}

// Copies a newly observed clipboard value into `out`, returning its length.
// Returns 0 when nothing new has arrived since the last call, so the caller
// can poll freely without re-recording the same text.
uint64_t quick_x11_clipboard_take(uint8_t *out, uint64_t cap) {
    if (!out || cap == 0 || !q_clip_fresh || !q_clip_seen) return 0;
    size_t n = q_clip_seen_len < cap ? q_clip_seen_len : (size_t)cap;
    memcpy(out, q_clip_seen, n);
    q_clip_fresh = 0;
    return (uint64_t)n;
}
