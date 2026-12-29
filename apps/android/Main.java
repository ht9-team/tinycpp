package org.ht9.tinycpp;

import android.app.Activity;
import android.os.Bundle;
import android.view.*;
import android.widget.*;
import android.text.*;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.content.Intent;
import android.util.Base64;
import java.io.*;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.*;
import javax.net.ssl.HttpsURLConnection;

public final class Main extends Activity {
    static { System.loadLibrary("tinycpp"); }
    private static native String version();
    private static native String themeName(int id);
    private static native int[] palette(int id);
    private static native byte[] compile(byte[] code);
    private static native String settings(String file, int mode, byte[] data);
    private static native int sync(String file, String url, String username, String secret, boolean push);

    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private LinearLayout panel;
    private EditText editor, endpoint, username, password;
    private TextView status, title;
    private Button save, build, theme;
    private String file;
    private byte[] object, pending;
    private int selected;
    private boolean busy;
    private static final int OPEN = 1, IMPORT = 2, WRITE = 3;

    private static byte[] read(InputStream input, int limit) throws IOException {
        try (InputStream in = input; ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            if (in == null) throw new IOException();
            byte[] chunk = new byte[2048];
            for (int n; (n = in.read(chunk)) != -1;) {
                if (out.size() + n > limit) throw new IOException();
                out.write(chunk, 0, n);
            }
            return out.toByteArray();
        }
    }
    private static byte[] exchange(String address, String user, String pass, String body, String tag) {
        HttpsURLConnection c = null;
        try {
            c = (HttpsURLConnection)new URL(address).openConnection();
            c.setInstanceFollowRedirects(false);
            c.setUseCaches(false);
            c.setConnectTimeout(8000);
            c.setReadTimeout(15000);
            if (!user.isEmpty()) c.setRequestProperty("Authorization", "Basic " +
                Base64.encodeToString((user + ":" + pass).getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP));
            if (body != null) {
                c.setRequestMethod("PUT");
                c.setRequestProperty(tag.equals("*") ? "If-None-Match" : "If-Match", tag);
                c.setRequestProperty("Content-Type", "application/json");
                c.setDoOutput(true);
                byte[] data = body.getBytes(StandardCharsets.UTF_8);
                c.setFixedLengthStreamingMode(data.length);
                try (OutputStream out = c.getOutputStream()) { out.write(data); }
            }
            int code = c.getResponseCode();
            String etag = c.getHeaderField("ETag");
            ByteArrayOutputStream response = new ByteArrayOutputStream();
            response.write((code + "\n" + (etag == null ? "" : etag) + "\n").getBytes(StandardCharsets.US_ASCII));
            if (code == 200 && body == null) response.write(read(c.getInputStream(), 4096));
            return response.toByteArray();
        } catch (Exception ex) { return null; }
        finally { if (c != null) c.disconnect(); }
    }
    private int dp(int n) { return Math.round(n * getResources().getDisplayMetrics().density); }
    private LinearLayout row() {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        panel.addView(row, -1, -2);
        return row;
    }
    private <T extends View> T add(LinearLayout parent, T view, int height) {
        boolean horizontal = parent != panel;
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(horizontal ? 0 : -1,
            height < 0 ? -2 : dp(height), horizontal ? 1 : 0);
        p.setMargins(dp(3), dp(4), dp(3), dp(4));
        parent.addView(view, p);
        return view;
    }
    private TextView label(String text, int size) {
        TextView v = add(panel, new TextView(this), -1);
        v.setText(text);
        v.setTextSize(size);
        return v;
    }
    private Button button(LinearLayout parent, String text, Runnable action) {
        Button b = add(parent, new Button(this), 46);
        b.setAllCaps(false);
        b.setText(text);
        b.setTextSize(14);
        b.setPadding(2,0,2,0);
        b.setOnClickListener(v -> { if (!busy) action.run(); });
        return b;
    }
    private EditText field(LinearLayout parent, String hint) {
        EditText e = add(parent, new EditText(this), 48);
        e.setSingleLine();
        e.setTextSize(14);
        e.setHint(hint);
        e.setPadding(dp(10),0,dp(10),0);
        e.setFilters(new InputFilter[]{new InputFilter.LengthFilter(2048)});
        e.setSaveEnabled(false);
        return e;
    }
    private void style(View v, int[] p) {
        if (v instanceof ViewGroup) {
            ViewGroup g = (ViewGroup)v;
            for (int i=0; i<g.getChildCount(); ++i) style(g.getChildAt(i), p);
        } else if (v instanceof TextView) {
            TextView t = (TextView)v;
            t.setTextColor(v == title || v == theme ? p[3] : v == build ? p[0] : p[2]);
            t.setHintTextColor((p[2]&0xffffff)|0x99000000);
            if (v instanceof EditText || v instanceof Button) {
                GradientDrawable bg = new GradientDrawable();
                bg.setCornerRadius(dp(9));
                bg.setColor(v == build ? p[3] : p[1]);
                bg.setStroke(dp(1), v == build ? p[3] : p[4]);
                v.setBackground(bg);
            }
        }
    }
    private void apply(String json) {
        if (json == null) { status.setText("Invalid settings. Original preserved."); return; }
        for (int i=0; i<16; ++i)
            if (json.contains("\"theme\":\"" + themeName(i) + "\"")) selected = i;
        boolean dark = (getResources().getConfiguration().uiMode & 48) == 32;
        int[] p = palette(selected == 0 && dark ? 2 : selected);
        for (int i=0; i<p.length; ++i) p[i] |= 0xff000000;
        theme.setText("Theme · " + themeName(selected));
        panel.setBackgroundColor(p[0]);
        style(panel, p);
    }
    private void chooseTheme() {
        String[] names = new String[16];
        for (int i=0; i<16; ++i) names[i] = themeName(i);
        new android.app.AlertDialog.Builder(this).setTitle("Color theme")
            .setSingleChoiceItems(names, selected, (d, i) -> { apply(settings(file, i, null)); d.dismiss(); })
            .setNegativeButton("Cancel", null).show();
    }
    private void lock(boolean on) {
        busy = on;
        editor.setEnabled(!on);
        build.setEnabled(!on);
        save.setEnabled(!on && object != null);
    }
    private void buildSource() {
        byte[] src = editor.getText().toString().getBytes(StandardCharsets.UTF_8);
        lock(true);
        status.setText("Compiling…");
        worker.execute(() -> {
            try {
                byte[] result = compile(src);
                runOnUiThread(() -> { object = result; lock(false); status.setText("ELF64 · " + result.length + " bytes"); });
            } catch (IllegalArgumentException ex) {
                runOnUiThread(() -> { object = null; lock(false); status.setText(ex.getMessage()); });
            }
        });
    }
    private void transfer(boolean push) {
        String url = endpoint.getText().toString(), user = username.getText().toString(), pass = password.getText().toString();
        lock(true);
        status.setText("Synchronizing…");
        worker.execute(() -> {
            int r = sync(file, url, user, pass, push);
            runOnUiThread(() -> {
                lock(false);
                if (r == 0) apply(settings(file, -1, null));
                status.setText(r == 0 ? "Synchronized" : r == 1 ? "Conflict · local settings preserved" : "Sync failed · check HTTPS, access and ETag");
            });
        });
    }
    private void open(int mode) {
        startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*")
            .addCategory(Intent.CATEGORY_OPENABLE), mode);
    }
    private void export(String name, byte[] data) {
        if (data == null) return;
        pending = data;
        startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).setType(name.endsWith(".o") ?
            "application/octet-stream" : "application/json").putExtra(Intent.EXTRA_TITLE, name), WRITE);
    }
    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (result != RESULT_OK || data == null || data.getData() == null) { pending = null; return; }
        lock(true);
        worker.execute(() -> {
            try {
                if (request == WRITE) {
                    try (OutputStream out = getContentResolver().openOutputStream(data.getData(), "wt")) {
                        if (out == null || pending == null) throw new IOException();
                        out.write(pending);
                    }
                    runOnUiThread(() -> status.setText("Saved"));
                } else {
                    byte[] bytes = read(getContentResolver().openInputStream(data.getData()), request == OPEN ? 1048576 : 4096);
                    if (request == OPEN) runOnUiThread(() -> editor.setText(new String(bytes, StandardCharsets.UTF_8)));
                    else {
                        String json = settings(file, -2, bytes);
                        runOnUiThread(() -> apply(json));
                    }
                }
            } catch (Exception ex) { runOnUiThread(() -> status.setText("File operation failed")); }
            finally { runOnUiThread(() -> { pending = null; lock(false); }); }
        });
    }
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        file = new File(getFilesDir(), "settings.json").getAbsolutePath();
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(dp(14),dp(18),dp(14),dp(28));
        scroll.addView(panel);
        scroll.setOnApplyWindowInsetsListener((v, ins) -> {
            v.setPadding(ins.getSystemWindowInsetLeft(), ins.getSystemWindowInsetTop(),
                         ins.getSystemWindowInsetRight(), ins.getSystemWindowInsetBottom());
            return ins;
        });
        setContentView(scroll);
        title = label("TinyCPP   " + version(), 25);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        label("C++ source   /   Linux x86-64 object", 13);
        LinearLayout tools = row();
        button(tools, "Open", () -> open(OPEN));
        build = button(tools, "Compile", this::buildSource);
        save = button(tools, "Save .o", () -> export("main.o", object));
        editor = add(panel, new EditText(this), 234);
        editor.setGravity(Gravity.TOP | Gravity.START);
        editor.setTypeface(Typeface.MONOSPACE);
        editor.setTextSize(15);
        editor.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        editor.setPadding(dp(12),dp(12),dp(12),dp(12));
        editor.setFilters(new InputFilter[]{new InputFilter.LengthFilter(1048576)});
        editor.setText("int main() {\n    return 42;\n}\n");
        status = label("Ready · one source file without external headers", 14);
        editor.addTextChangedListener(new TextWatcher() {
            public void beforeTextChanged(CharSequence s,int start,int count,int after) {}
            public void onTextChanged(CharSequence s,int start,int before,int count) {
                object = null; save.setEnabled(false); status.setText("Edited · compile to update");
            }
            public void afterTextChanged(Editable s) {}
        });
        theme = button(panel, "Theme", this::chooseTheme);
        LinearLayout local = row();
        button(local, "Import", () -> open(IMPORT));
        button(local, "Export", () -> {
            String json = settings(file,-1,null);
            if (json != null) export("settings.json", json.getBytes(StandardCharsets.UTF_8));
            else status.setText("Invalid settings");
        });
        button(local, "Rollback", () -> apply(settings(file,-3,null)));
        label("WebDAV", 18).setTypeface(Typeface.DEFAULT_BOLD);
        endpoint = field(panel, "https://example.org/dav/settings.json");
        LinearLayout auth = row();
        username = field(auth, "Username");
        password = field(auth, "Password");
        password.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        LinearLayout remote = row();
        button(remote, "Pull", () -> transfer(false));
        button(remote, "Push", () -> transfer(true));
        lock(false);
        apply(settings(file, -1, null));
    }
    @Override protected void onDestroy() { worker.shutdown(); super.onDestroy(); }
}
