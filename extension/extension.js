// Top-bar button for the quick launcher.
//
// GNOME Shell dropped the XEmbed system tray in 3.26 and has never had a
// native replacement, so an application cannot place an icon in the top bar by
// itself. The supported routes are StatusNotifierItem over D-Bus — which needs
// a third-party extension to show anything, and needs the app to serve a D-Bus
// object plus a com.canonical.dbusmenu menu — or a shell extension that owns a
// panel button directly. This is the second, because it needs nothing of the
// daemon and nothing installed beyond itself.
//
// The daemon is a systemd user unit (`quick.service`), so "start at login",
// "quit" and "is it running" are all systemctl, and the panel button is a
// front end for that rather than a second source of truth.

import GObject from 'gi://GObject'
import Gio from 'gi://Gio'
import St from 'gi://St'

import * as Main from 'resource:///org/gnome/shell/ui/main.js'
import * as PanelMenu from 'resource:///org/gnome/shell/ui/panelMenu.js'
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js'
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js'

const UNIT = 'quick.service'

// Runs a command without blocking the shell.
//
// Anything synchronous here freezes the compositor for the duration, and
// `systemctl` talks to the service manager over D-Bus, which is not instant.
// Failures are reported rather than swallowed: a Quit that silently did
// nothing is worse than one that says why.
function spawn(argv) {
    try {
        const proc = Gio.Subprocess.new(argv, Gio.SubprocessFlags.STDERR_PIPE)
        proc.communicate_utf8_async(null, null, (p, res) => {
            try {
                const [, , stderr] = p.communicate_utf8_finish(res)
                if (!p.get_successful() && stderr)
                    Main.notifyError('quick', stderr.trim())
            } catch (e) {
                Main.notifyError('quick', e.message)
            }
        })
    } catch (e) {
        Main.notifyError('quick', e.message)
    }
}

// Asks systemd a yes/no question about the unit. Async, via the callback.
function unitIs(verb, cb) {
    try {
        const proc = Gio.Subprocess.new(
            ['systemctl', '--user', verb, UNIT],
            Gio.SubprocessFlags.STDOUT_PIPE | Gio.SubprocessFlags.STDERR_SILENCE)
        proc.communicate_utf8_async(null, null, (p, res) => {
            try {
                const [, stdout] = p.communicate_utf8_finish(res)
                cb(stdout.trim())
            } catch (_) {
                cb('')
            }
        })
    } catch (_) {
        cb('')
    }
}

const QuickButton = GObject.registerClass(
class QuickButton extends PanelMenu.Button {
    _init(ext) {
        // 0.0 aligns the button's menu to its left edge; `true` means it does
        // not take keyboard focus on click, which matters because the launcher
        // it opens wants the focus itself.
        super._init(0.0, 'quick launcher', false)
        this._ext = ext

        this.add_child(new St.Icon({
            // Falls back to a stock symbolic name, so the button is never blank
            // if the icon has not been installed into the hicolor theme yet.
            icon_name: 'quick-symbolic',
            fallback_icon_name: 'system-search-symbolic',
            style_class: 'system-status-icon',
            // Pinned rather than left to the stylesheet. `system-status-icon`
            // normally sets this, but when it did not the icon was laid out
            // with almost no height and drew as a 2px sliver in the panel.
            icon_size: 16,
        }))

        this._openItem = new PopupMenu.PopupMenuItem('Open')
        this._openItem.connect('activate', () => spawn([ext.exe(), 'toggle']))
        this.menu.addMenuItem(this._openItem)

        this.menu.addMenuItem(new PopupMenu.PopupSeparatorMenuItem())

        this._loginItem = new PopupMenu.PopupSwitchMenuItem('Start at login', false)
        this._loginItem.connect('toggled', (_item, on) => {
            spawn(['systemctl', '--user', on ? 'enable' : 'disable', UNIT])
        })
        this.menu.addMenuItem(this._loginItem)

        const shortcut = new PopupMenu.PopupMenuItem('Change shortcut…')
        shortcut.connect('activate', () => ext.openPreferences())
        this.menu.addMenuItem(shortcut)

        this.menu.addMenuItem(new PopupMenu.PopupSeparatorMenuItem())

        this._runItem = new PopupMenu.PopupMenuItem('Quit')
        this._runItem.connect('activate', () => {
            // Start and stop share one item because the daemon is either up or
            // down and the useful action is always the other one. Reading the
            // live state on open is what keeps the label honest.
            if (this._running) spawn(['systemctl', '--user', 'stop', UNIT])
            else spawn(['systemctl', '--user', 'start', UNIT])
        })
        this.menu.addMenuItem(this._runItem)

        // State is read when the menu opens, not polled: a timer here would
        // wake the shell forever to answer a question nobody is asking.
        this.menu.connect('open-state-changed', (_menu, open) => {
            if (open) this._refresh()
        })
    }

    _refresh() {
        unitIs('is-active', (s) => {
            this._running = (s === 'active')
            this._runItem.label.text = this._running ? 'Quit' : 'Start'
            this._openItem.setSensitive(this._running)
        })
        unitIs('is-enabled', (s) => {
            // setToggleState does not emit 'toggled', so reading the real value
            // back into the switch cannot loop into another systemctl call.
            this._loginItem.setToggleState(s === 'enabled')
        })
    }
})

export default class QuickExtension extends Extension {
    enable() {
        this._settings = this.getSettings()
        this._button = new QuickButton(this)
        Main.panel.addToStatusArea(this.uuid, this._button)
    }

    disable() {
        // Destroyed and dropped, not hidden: an extension that leaves objects
        // behind on disable leaks across lock/unlock, which is the single most
        // common reason a review rejects one.
        this._button?.destroy()
        this._button = null
        this._settings = null
    }

    /// Absolute path of the launcher binary, as recorded by `quick install`.
    exe() {
        const p = this._settings?.get_string('exe-path') ?? ''
        return p !== '' ? p : 'quick'
    }
}
