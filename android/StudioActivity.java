package org.hexengine.studio;

import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.graphics.Insets;
import android.os.Build;
import android.os.Bundle;
import android.text.InputType;
import android.util.Log;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import java.nio.charset.StandardCharsets;

public final class StudioActivity extends NativeActivity {
    static { System.loadLibrary("studio"); }

    private static native long tick(long token, int left, int top, int right, int bottom);
    private static native void runWorker(long ticket);
    private static native int status(long token);
    private static native void input(long token, int key, int mods, byte[] text);

    private static native byte[] takeCopy(long token);

    private boolean resumed;
    private long token; // Native host slot and generation, set by studio_create.
    private View editor;
    private int connected;

    // Choreographer handles animation and active streams. A sparse tick
    // services polling and worker replies while the scene is otherwise idle.
    private final Runnable poll = new Runnable() {
        @Override public void run() {
            if (!resumed) return;
            WindowInsets window = editor.getRootWindowInsets();
            Insets pad = window == null ? Insets.NONE : window.getInsets(
                WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
            long ticket = tick(token, pad.left, pad.top, pad.right, pad.bottom);
            if (ticket != 0) {
                new Thread(null, () -> runWorker(ticket), "Studio HTTP", 8 * 1024 * 1024).start();
            }
            int result = status(token);
            if ((result & 4) != 0) {
                byte[] copy = takeCopy(token);
                if (copy != null) getSystemService(ClipboardManager.class).setPrimaryClip(
                    ClipData.newPlainText("Studio", new String(copy, StandardCharsets.UTF_8)));
            }
            result &= 3;
            if (result != connected) {
                connected = result;
                Log.i("HexEngineStudio", "GET /health " + ((result & 1) != 0 ? "OK" : "unavailable")
                    + ", GET /v1/models " + ((result & 2) != 0 ? "OK" : "unavailable"));
            }
            editor.postDelayed(this, 250);
        }
    };

    @SuppressWarnings("deprecation") // API 30–34 need explicit edge-to-edge layout.
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (Build.VERSION.SDK_INT < 35) getWindow().setDecorFitsSystemWindows(false);
        editor = new View(this) {
            @Override public boolean onCheckIsTextEditor() { return true; }

            @Override public InputConnection onCreateInputConnection(EditorInfo info) {
                info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
                info.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_ACTION_DONE;
                return new BaseInputConnection(this, false) {
                    @Override public boolean commitText(CharSequence text, int cursor) {
                        commit(text.toString());
                        return true;
                    }

                    @Override public boolean deleteSurroundingText(int before, int after) {
                        for (int i = 0; i < before; i++) input(token, 127, 0, null);
                        for (int i = 0; i < after; i++) input(token, 0xF728, 0, null);
                        return true;
                    }

                    @Override public boolean performEditorAction(int action) {
                        input(token, 13, 0, null);
                        return true;
                    }

                    @Override public boolean sendKeyEvent(KeyEvent event) {
                        return event.getAction() != KeyEvent.ACTION_DOWN || key(event);
                    }
                };
            }
        };
        editor.setFocusableInTouchMode(true);
        addContentView(editor, new ViewGroup.LayoutParams(1, 1));
        editor.setOnApplyWindowInsetsListener((view, insets) -> {
            view.removeCallbacks(poll);
            view.post(poll);
            return insets;
        });
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        editor.removeCallbacks(poll);
        editor.post(poll);
    }

    @Override protected void onPause() {
        resumed = false;
        editor.removeCallbacks(poll);
        super.onPause();
    }

    private void keyboard(boolean show) {
        InputMethodManager ime = getSystemService(InputMethodManager.class);
        if (show) {
            editor.requestFocus();
            ime.showSoftInput(editor, InputMethodManager.SHOW_IMPLICIT);
        } else {
            ime.hideSoftInputFromWindow(editor.getWindowToken(), 0);
            editor.clearFocus();
        }
    }

    private void commit(String text) {
        if (!text.isEmpty()) input(token, 0, 0, text.getBytes(StandardCharsets.UTF_8));
    }

    private boolean key(KeyEvent event) {
        int code = event.getUnicodeChar();
        if (event.getKeyCode() == KeyEvent.KEYCODE_DEL) input(token, 127, 0, null);
        else if (event.getKeyCode() == KeyEvent.KEYCODE_ENTER) input(token, 13, event.isShiftPressed() ? 2 : 0, null);
        else if (event.isCtrlPressed() && event.getKeyCode() == KeyEvent.KEYCODE_V && editor.hasFocus()) {
            ClipData data = getSystemService(ClipboardManager.class).getPrimaryClip();
            if (data != null && data.getItemCount() > 0) {
                CharSequence text = data.getItemAt(0).getText();
                if (text != null) commit(text.toString());
            }
        }
        else if (event.isCtrlPressed()) input(token, event.getUnicodeChar(0), 1, null);
        else if (code >= 32 && Character.isValidCodePoint(code)) commit(new String(Character.toChars(code)));
        else return false;
        return true;
    }

    @Override public boolean onKeyDown(int code, KeyEvent event) {
        return key(event) || super.onKeyDown(code, event);
    }
}
