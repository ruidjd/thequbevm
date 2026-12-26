/*
 * USB HID keyboard usage map for the WinVM engine (virtio/xHCI HID keyboard).
 */
package com.max2idea.android.qube.keyboard;

import android.view.KeyEvent;

public final class HidKeyMap {
    public static final int MOD_LCTRL = 0xe0;
    public static final int MOD_LSHIFT = 0xe1;
    public static final int MOD_LALT = 0xe2;
    public static final int MOD_LGUI = 0xe3;
    public static final int MOD_RCTRL = 0xe4;
    public static final int MOD_RSHIFT = 0xe5;
    public static final int MOD_RALT = 0xe6;
    public static final int MOD_RGUI = 0xe7;

    private HidKeyMap() {}

    // Android KeyEvent key code -> HID usage id, or -1 if not mapped
    public static int usageForKeyCode(int keyCode) {
        if (keyCode >= KeyEvent.KEYCODE_A && keyCode <= KeyEvent.KEYCODE_Z) {
            return 0x04 + (keyCode - KeyEvent.KEYCODE_A);
        }
        if (keyCode >= KeyEvent.KEYCODE_1 && keyCode <= KeyEvent.KEYCODE_9) {
            return 0x1e + (keyCode - KeyEvent.KEYCODE_1);
        }
        if (keyCode >= KeyEvent.KEYCODE_F1 && keyCode <= KeyEvent.KEYCODE_F12) {
            return 0x3a + (keyCode - KeyEvent.KEYCODE_F1);
        }
        switch (keyCode) {
            case KeyEvent.KEYCODE_0: return 0x27;
            case KeyEvent.KEYCODE_SPACE: return 0x2c;
            case KeyEvent.KEYCODE_ENTER: return 0x28;
            case KeyEvent.KEYCODE_DEL: return 0x2a;
            case KeyEvent.KEYCODE_TAB: return 0x2b;
            case KeyEvent.KEYCODE_ESCAPE: return 0x29;
            case KeyEvent.KEYCODE_FORWARD_DEL: return 0x4c;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return 0x4f;
            case KeyEvent.KEYCODE_DPAD_LEFT: return 0x50;
            case KeyEvent.KEYCODE_DPAD_DOWN: return 0x51;
            case KeyEvent.KEYCODE_DPAD_UP: return 0x52;
            case KeyEvent.KEYCODE_MOVE_HOME: return 0x4a;
            case KeyEvent.KEYCODE_MOVE_END: return 0x4d;
            case KeyEvent.KEYCODE_PAGE_UP: return 0x4b;
            case KeyEvent.KEYCODE_PAGE_DOWN: return 0x4e;
            case KeyEvent.KEYCODE_INSERT: return 0x49;
            case KeyEvent.KEYCODE_SHIFT_LEFT: return MOD_LSHIFT;
            case KeyEvent.KEYCODE_SHIFT_RIGHT: return MOD_RSHIFT;
            case KeyEvent.KEYCODE_CTRL_LEFT: return MOD_LCTRL;
            case KeyEvent.KEYCODE_CTRL_RIGHT: return MOD_RCTRL;
            case KeyEvent.KEYCODE_ALT_LEFT: return MOD_LALT;
            case KeyEvent.KEYCODE_ALT_RIGHT: return MOD_RALT;
            case KeyEvent.KEYCODE_META_LEFT: return MOD_LGUI;
            case KeyEvent.KEYCODE_META_RIGHT: return MOD_RGUI;
            case KeyEvent.KEYCODE_CAPS_LOCK: return 0x39;
            case KeyEvent.KEYCODE_NUM_LOCK: return 0x53;
            case KeyEvent.KEYCODE_SCROLL_LOCK: return 0x47;
            case KeyEvent.KEYCODE_SYSRQ: return 0x46;
            case KeyEvent.KEYCODE_BREAK: return 0x48;
            case KeyEvent.KEYCODE_MENU: return 0x65;
            case KeyEvent.KEYCODE_MINUS: return 0x2d;
            case KeyEvent.KEYCODE_EQUALS: return 0x2e;
            case KeyEvent.KEYCODE_LEFT_BRACKET: return 0x2f;
            case KeyEvent.KEYCODE_RIGHT_BRACKET: return 0x30;
            case KeyEvent.KEYCODE_BACKSLASH: return 0x31;
            case KeyEvent.KEYCODE_SEMICOLON: return 0x33;
            case KeyEvent.KEYCODE_APOSTROPHE: return 0x34;
            case KeyEvent.KEYCODE_GRAVE: return 0x35;
            case KeyEvent.KEYCODE_COMMA: return 0x36;
            case KeyEvent.KEYCODE_PERIOD: return 0x37;
            case KeyEvent.KEYCODE_SLASH: return 0x38;
            default: return -1;
        }
    }

    // Printable ASCII / keysym -> HID usage id, or -1 if not mapped
    public static int asciiToUsage(int ch) {
        if (ch >= 'a' && ch <= 'z') return 0x04 + (ch - 'a');
        if (ch >= 'A' && ch <= 'Z') return 0x04 + (ch - 'A');
        if (ch >= '1' && ch <= '9') return 0x1e + (ch - '1');
        switch (ch) {
            case '0': return 0x27;
            case ' ': return 0x2c;
            case '\n':
            case '\r': return 0x28;
            case '\t': return 0x2b;
            case '-': case '_': return 0x2d;
            case '=': case '+': return 0x2e;
            case '[': case '{': return 0x2f;
            case ']': case '}': return 0x30;
            case '\\': case '|': return 0x31;
            case ';': case ':': return 0x33;
            case '\'': case '"': return 0x34;
            case '`': case '~': return 0x35;
            case ',': case '<': return 0x36;
            case '.': case '>': return 0x37;
            case '/': case '?': return 0x38;
            case '!': return 0x1e;
            case '@': return 0x1f;
            case '#': return 0x20;
            case '$': return 0x21;
            case '%': return 0x22;
            case '^': return 0x23;
            case '&': return 0x24;
            case '*': return 0x25;
            case '(': return 0x26;
            case ')': return 0x27;
            default: return -1;
        }
    }

    public static boolean asciiNeedsShift(int ch) {
        if (ch >= 'A' && ch <= 'Z') return true;
        switch (ch) {
            case '_': case '+': case '{': case '}': case '|': case ':':
            case '"': case '~': case '<': case '>': case '?':
            case '!': case '@': case '#': case '$': case '%': case '^':
            case '&': case '*': case '(': case ')':
                return true;
            default:
                return false;
        }
    }
}
