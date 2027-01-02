// Preferences: change the launcher's shortcut.
//
// The shortcut is NOT stored in this extension's own settings. It lives where
// `quick install` put it — a GNOME custom keybinding under
// org.gnome.settings-daemon.plugins.media-keys.custom-keybinding, at the dconf
// path quick.install writes. That is the same record the Settings app edits, so
// a change here shows up there and vice versa, and there is exactly one source
// of truth for what Ctrl+Space is bound to.
//
// Writing a second copy into the extension's schema would have produced the
// classic bug where the UI says one chord and the keyboard does another.

import Adw from 'gi://Adw'
import Gdk from 'gi://Gdk'
import Gio from 'gi://Gio'
import GObject from 'gi://GObject'
import Gtk from 'gi://Gtk'

import {ExtensionPreferences} from 'resource:///org/gnome/shell/extensions/prefs.js'

const KEY_PATH = '/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/quick/'
const CHILD_SCHEMA = 'org.gnome.settings-daemon.plugins.media-keys.custom-keybinding'

function bindingSettings() {
    return new Gio.Settings({schema_id: CHILD_SCHEMA, path: KEY_PATH})
}

// A row that captures the next chord the user presses.
//
// Gtk.ShortcutLabel renders a chord the way the rest of GNOME does, so the
// accelerator shown here matches what Settings shows for the same binding.
const ShortcutRow = GObject.registerClass(
class ShortcutRow extends Adw.ActionRow {
    _init(settings) {
        super._init({
            title: 'Shortcut',
            subtitle: 'Click, then press the keys you want',
        })
        this._settings = settings

        this._label = new Gtk.ShortcutLabel({
            disabled_text: 'Not set',
            valign: Gtk.Align.CENTER,
        })
        this.add_suffix(this._label)
        this.activatable_widget = this._label
        this._sync()

        this._settings.connect('changed::binding', () => this._sync())
        this.connect('activated', () => this._capture())
    }

    _sync() {
        this._label.set_accelerator(this._settings.get_string('binding'))
    }

    // Grabs the keyboard and stores the first complete chord.
    _capture() {
        const dialog = new Adw.MessageDialog({
            transient_for: this.get_root(),
            modal: true,
            heading: 'Press the new shortcut',
            body: 'Escape cancels. Backspace clears the shortcut.',
        })

        const controller = new Gtk.EventControllerKey()
        dialog.add_controller(controller)

        controller.connect('key-pressed', (_c, keyval, keycode, state) => {
            // Only the modifiers GNOME itself stores; the rest (Num Lock,
            // Caps Lock, the pointer buttons) are noise in an accelerator and
            // would make the chord unreproducible.
            let mask = state & Gtk.accelerator_get_default_mod_mask()
            mask &= ~Gdk.ModifierType.LOCK_MASK

            if (keyval === Gdk.KEY_Escape && mask === 0) {
                dialog.close()
                return Gdk.EVENT_STOP
            }
            if (keyval === Gdk.KEY_BackSpace && mask === 0) {
                this._settings.set_string('binding', '')
                dialog.close()
                return Gdk.EVENT_STOP
            }
            // A bare modifier is not a shortcut yet — the user is mid-chord, so
            // keep waiting rather than storing "<Control>" on its own.
            if (!Gtk.accelerator_valid(keyval, mask))
                return Gdk.EVENT_STOP

            const accel = Gtk.accelerator_name_with_keycode(null, keyval, keycode, mask)
            this._settings.set_string('binding', accel)
            dialog.close()
            return Gdk.EVENT_STOP
        })

        dialog.present()
    }
})

export default class QuickPreferences extends ExtensionPreferences {
    fillPreferencesWindow(window) {
        const own = this.getSettings()
        const binding = bindingSettings()

        const page = new Adw.PreferencesPage()
        const group = new Adw.PreferencesGroup({
            title: 'Launcher',
            description: 'The shortcut is the same one the Settings app shows under Keyboard → Custom Shortcuts.',
        })
        group.add(new ShortcutRow(binding))

        // Shown, not editable: `quick install` records this, and letting the
        // user retype a path here would only create a way for the button to
        // point at a binary that is not there.
        const exe = new Adw.ActionRow({
            title: 'Launcher binary',
            subtitle: own.get_string('exe-path') || 'not recorded — run "quick install"',
        })
        exe.add_css_class('property')
        group.add(exe)

        page.add(group)
        window.add(page)
    }
}
