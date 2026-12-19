package com.znidz.srpns;

import android.app.NativeActivity;
import android.content.ClipData;
import android.content.Intent;
import android.net.Uri;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;

/**
 * The only Java of the app: the game is C (NativeActivity), but a file picked on the phone is handed back to an
 * activity (onActivityResult), which the native glue cannot receive. pickRom() opens the system file picker; each
 * file chosen (up to 16 MB) is read and given to the C code (nativeRom: the ROM, a patch or a zip of them).
 */
public class MainActivity extends NativeActivity {
    private static final int REQUEST_ROM = 7421;

    private static native void nativeRom(byte[] data, String name);

    // the game's library, also known to Java: NativeActivity opens it without that (the C side binds nativeRom
    // as well, when the game starts)
    static {
        try { System.loadLibrary("pinballtc"); } catch (Throwable e) { /* bound by the C side */ }
    }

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

    // the file's name (a patch file is for the game its name speaks of)
    private String displayName(Uri u) {
        try {
            android.database.Cursor c = getContentResolver().query(u, new String[] { android.provider.OpenableColumns.DISPLAY_NAME }, null, null, null);
            if (c != null) {
                try { if (c.moveToFirst()) return c.getString(0); } finally { c.close(); }
            }
        } catch (Exception e) {
            // no name
        }
        return u.getLastPathSegment();
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQUEST_ROM || resultCode != RESULT_OK || data == null) return;
        final java.util.ArrayList<Uri> uris = new java.util.ArrayList<Uri>();
        if (data.getData() != null) uris.add(data.getData());
        ClipData clip = data.getClipData();
        if (clip != null) for (int k = 0; k < clip.getItemCount(); k++) uris.add(clip.getItemAt(k).getUri());
        // off the UI thread: a file can take a moment to read
        new Thread(new Runnable() {
            @Override public void run() {
                for (Uri u : uris) {
                    try {
                        InputStream in = getContentResolver().openInputStream(u);
                        if (in == null) continue;
                        ByteArrayOutputStream out = new ByteArrayOutputStream();
                        byte[] buf = new byte[65536];
                        int n;
                        while ((n = in.read(buf)) > 0) {
                            out.write(buf, 0, n);
                            if (out.size() > (16 << 20)) break;
                        }
                        in.close();
                        if (out.size() > 0 && out.size() <= (16 << 20)) nativeRom(out.toByteArray(), displayName(u));
                    } catch (Throwable e) {
                        // an unreadable file (or no game library yet): skipped, never the end of the app
                    }
                }
            }
        }).start();
    }
}
