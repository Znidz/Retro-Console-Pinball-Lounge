package com.znidz.srpns;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.ClipData;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.text.InputFilter;
import android.text.InputType;
import android.widget.EditText;
import android.widget.FrameLayout;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.Locale;

/**
 * The only Java of the app: the game is C (NativeActivity), but a file picked on the phone is handed back to an
 * activity (onActivityResult), which the native glue cannot receive.
 *
 * pickRom() opens the system file picker; each file chosen (up to 16 MB) is read and given to the C code (nativeRom:
 * the ROM, a patch or a zip of them). pickFolder() opens the system folder picker: the app keeps the right to read
 * that folder, and every file in it (and in its folders) that may be a game is given to the C code the same way, as one
 * batch (nativeBatch: the games found are installed, none started, one message at the end). The folder is looked at
 * again each time the app starts, for the games added to it since.
 *
 * 5.0, the leaderboard: askName() lets the player type a name (nativeName), net() asks the server something (nativeNet: the answer).
 */
public class MainActivity extends NativeActivity {
    private static final int REQUEST_ROM = 7421;
    private static final int REQUEST_FOLDER = 7422;
    private static final int MAX_FILE = 16 << 20;
    private static final int MAX_FILES = 400;
    private static final String[] EXTENSIONS = { ".gb", ".gbc", ".gba", ".md", ".bin", ".gen", ".sfc", ".smc", ".zip", ".ips", ".bps" };

    private static native void nativeRom(byte[] data, String name);
    private static native void nativeBatch(boolean begin, boolean autoScan);
    private static native boolean nativeReady();
    private static native void nativeName(String name);
    private static native void nativeNet(int status, byte[] text);

    // the game's library, also known to Java: NativeActivity opens it without that (the C side binds the native
    // methods as well, when the game starts)
    static {
        try { System.loadLibrary("pinballtc"); } catch (Throwable e) { /* bound by the C side */ }
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        try {
            String folder = prefs().getString("folder", null);
            if (state == null && folder != null) scan(Uri.parse(folder), true);   /* new games in the folder chosen */
        } catch (Throwable e) {
            // no folder
        }
    }

    private SharedPreferences prefs() { return getSharedPreferences("games", MODE_PRIVATE); }

    /** Called from the game thread of the C code. */
    public void pickRom() {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                try {
                    Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                    i.addCategory(Intent.CATEGORY_OPENABLE);
                    i.setType("*/*");
                    i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
                    startActivityForResult(i, REQUEST_ROM);
                } catch (Throwable e) {
                    // no file picker on this phone: the games can still be opened from a file manager
                }
            }
        });
    }

    /** The player's name for the leaderboard, typed in a box of the system's. Called from the game thread of the C code. */
    public void askName(final String now) {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                try {
                    final EditText e = new EditText(MainActivity.this);
                    e.setSingleLine(true);
                    e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
                    e.setFilters(new InputFilter[] { new InputFilter.LengthFilter(10), new InputFilter.AllCaps() });
                    e.setText(now);
                    e.setSelection(e.getText().length());
                    int m = (int) (20 * getResources().getDisplayMetrics().density);
                    FrameLayout box = new FrameLayout(MainActivity.this);
                    box.setPadding(m, 0, m, 0);
                    box.addView(e);
                    new AlertDialog.Builder(MainActivity.this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                        .setTitle("Your name")
                        .setMessage("Up to 10 characters. It is sent with your scores, and everyone can see it on the leaderboard: a nickname is best. "
                                    + "Leave it empty to send nothing.")
                        .setView(box)
                        .setPositiveButton("Save", new DialogInterface.OnClickListener() {
                            @Override public void onClick(DialogInterface d, int which) {
                                try { nativeName(e.getText().toString()); } catch (Throwable t) { /* no game library */ }
                            }
                        })
                        .setNegativeButton("Cancel", null)
                        .show();
                } catch (Throwable t) {
                    // no box on this phone: no name
                }
            }
        });
    }

    /** Asks the leaderboard's server: `body` posted as a form, or a plain get if it is empty. Called from the game thread of the C code. */
    public void net(final String url, final String body) {
        new Thread(new Runnable() {
            @Override public void run() {
                int status = 0;
                byte[] text = new byte[0];
                HttpURLConnection c = null;
                try {
                    c = (HttpURLConnection) new URL(url).openConnection();
                    c.setConnectTimeout(8000);
                    c.setReadTimeout(8000);
                    c.setUseCaches(false);
                    if (body.length() > 0) {
                        byte[] b = body.getBytes("UTF-8");
                        c.setRequestMethod("POST");
                        c.setDoOutput(true);
                        c.setRequestProperty("Content-Type", "application/x-www-form-urlencoded");
                        c.setFixedLengthStreamingMode(b.length);
                        c.getOutputStream().write(b);
                    }
                    int got = c.getResponseCode();
                    InputStream in = got >= 400 ? c.getErrorStream() : c.getInputStream();
                    ByteArrayOutputStream out = new ByteArrayOutputStream();
                    byte[] part = new byte[1024];
                    for (int n; in != null && out.size() < 4096 && (n = in.read(part)) > 0; ) out.write(part, 0, n);
                    text = out.toByteArray();
                    status = got;
                } catch (Throwable t) {
                    status = 0;                 // no network, or no answer: tried again later
                } finally {
                    if (c != null) c.disconnect();
                }
                try { nativeNet(status, text); } catch (Throwable t) { /* no game library */ }
            }
        }).start();
    }

    /** Called from the game thread of the C code. */
    public void pickFolder() {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                try {
                    Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                    i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                    startActivityForResult(i, REQUEST_FOLDER);
                } catch (Throwable e) {
                    // no folder picker on this phone
                }
            }
        });
    }

    // the file's name (a patch file is for the game its name speaks of)
    private String displayName(Uri u) {
        try {
            Cursor c = getContentResolver().query(u, new String[] { android.provider.OpenableColumns.DISPLAY_NAME }, null, null, null);
            if (c != null) {
                try { if (c.moveToFirst()) return c.getString(0); } finally { c.close(); }
            }
        } catch (Throwable e) {
            // no name
        }
        return u.getLastPathSegment();
    }

    private static boolean gameName(String name) {
        if (name == null) return false;
        String n = name.toLowerCase(Locale.ROOT);
        for (String e : EXTENSIONS) if (n.endsWith(e)) return true;
        return false;
    }

    // the file's bytes (null: unreadable or too large)
    private byte[] read(Uri u) {
        try {
            InputStream in = getContentResolver().openInputStream(u);
            if (in == null) return null;
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[65536];
            int n;
            try {
                while ((n = in.read(buf)) > 0) {
                    out.write(buf, 0, n);
                    if (out.size() > MAX_FILE) return null;
                }
            } finally {
                in.close();
            }
            return out.size() > 0 ? out.toByteArray() : null;
        } catch (Throwable e) {
            return null;
        }
    }

    // the files of a folder that may be games, its folders' too (four levels down at most)
    private void walk(Uri tree, String docId, int depth, ArrayList<Uri> files, ArrayList<String> names) {
        if (depth > 4 || files.size() >= MAX_FILES) return;
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
        String[] cols = { DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                          DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE };
        Cursor c = null;
        try {
            c = getContentResolver().query(children, cols, null, null, null);
            if (c == null) return;
            ArrayList<String> dirs = new ArrayList<String>();
            while (c.moveToNext() && files.size() < MAX_FILES) {
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                long size = c.isNull(3) ? 0 : c.getLong(3);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) dirs.add(id);
                else if (gameName(name) && size <= MAX_FILE) {
                    files.add(DocumentsContract.buildDocumentUriUsingTree(tree, id));
                    names.add(name);
                }
            }
            c.close();
            c = null;
            for (String d : dirs) walk(tree, d, depth + 1, files, names);
        } catch (Throwable e) {
            // an unreadable folder: skipped
        } finally {
            if (c != null) c.close();
        }
    }

    // the C side ready for files (the app starts: its game thread may not be running yet)
    private static boolean waitReady() {
        for (int i = 0; i < 200; i++) {
            try {
                if (nativeReady()) return true;
                Thread.sleep(100);
            } catch (Throwable e) {
                return false;
            }
        }
        return false;
    }

    // every game of the folder, as one batch, off the UI thread
    private void scan(final Uri tree, final boolean autoScan) {
        new Thread(new Runnable() {
            @Override public void run() {
                try {
                    ArrayList<Uri> files = new ArrayList<Uri>();
                    ArrayList<String> names = new ArrayList<String>();
                    walk(tree, DocumentsContract.getTreeDocumentId(tree), 0, files, names);
                    if (!waitReady()) return;
                    nativeBatch(true, autoScan);
                    try {
                        for (int k = 0; k < files.size(); k++) {
                            byte[] d = read(files.get(k));
                            if (d != null) nativeRom(d, names.get(k));
                        }
                    } finally {
                        nativeBatch(false, autoScan);
                    }
                } catch (Throwable e) {
                    // the folder is gone or no longer readable: nothing added
                }
            }
        }).start();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null) return;
        if (requestCode == REQUEST_FOLDER) {
            Uri tree = data.getData();
            if (tree == null) return;
            try {
                getContentResolver().takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
                prefs().edit().putString("folder", tree.toString()).apply();
            } catch (Throwable e) {
                // read now only (not kept for the next starts)
            }
            scan(tree, false);
            return;
        }
        if (requestCode != REQUEST_ROM) return;
        final ArrayList<Uri> uris = new ArrayList<Uri>();
        if (data.getData() != null) uris.add(data.getData());
        ClipData clip = data.getClipData();
        if (clip != null) for (int k = 0; k < clip.getItemCount(); k++) uris.add(clip.getItemAt(k).getUri());
        // off the UI thread: a file can take a moment to read; several files: one batch
        new Thread(new Runnable() {
            @Override public void run() {
                boolean batch = uris.size() > 1;
                try {
                    if (batch) nativeBatch(true, false);
                    for (Uri u : uris) {
                        byte[] d = read(u);
                        if (d != null) nativeRom(d, displayName(u));
                    }
                } catch (Throwable e) {
                    // an unreadable file (or no game library yet): skipped, never the end of the app
                } finally {
                    try { if (batch) nativeBatch(false, false); } catch (Throwable e) { /* no game library */ }
                }
            }
        }).start();
    }
}
