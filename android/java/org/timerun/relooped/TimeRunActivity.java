package org.timerun.relooped;

import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.provider.OpenableColumns;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/**
 * The whole app is SDL's activity: libmain.so (the game and its first-run screen) runs inside it.
 * The Java side only does what native code cannot do alone: the system file picker for the user's IPA (copied into the app's own
 * folder, where the extractor reads it) and the restart into the game once the data is extracted.
 */
public class TimeRunActivity extends SDLActivity {
    private static final int REQUEST_IPA = 4711;

    private static native void nativeIpaProgress(int percent);
    private static native void nativeIpaReady(String path);   // "" when nothing was imported

    /**
     * Full screen: the status bar and the navigation buttons are hidden (a swipe from the edge shows them for a moment, then they go again) and the
     * game is drawn into the area of the camera cutout, too.
     */
    private void hideSystemUi() {
        Window window = getWindow();
        if (window == null) return;
        if (!immersiveEnabled()) {   // the "Immersive mode" setting is off: the bars stay
            window.clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
            window.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_VISIBLE);
            return;
        }
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        window.getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        if (Build.VERSION.SDK_INT >= 28) {   // into the camera cutout (the notch), on every edge it is on
            WindowManager.LayoutParams lp = getWindow().getAttributes();
            lp.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                    ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                    : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(lp);
        }
        super.onCreate(savedInstanceState);
        hideSystemUi();
    }

    /** The "Immersive mode" setting (on unless config.ini says "Immersive = 0"). */
    private boolean immersiveEnabled() {
        try {
            File cfg = new File(getExternalFilesDir(null), "config.ini");
            if (!cfg.isFile()) return true;
            java.io.BufferedReader reader = new java.io.BufferedReader(new java.io.FileReader(cfg));
            try {
                String line;
                while ((line = reader.readLine()) != null) {
                    line = line.replace(" ", "").trim();
                    if (line.regionMatches(true, 0, "Immersive=", 0, 10)) return !line.substring(10).startsWith("0");
                }
            } finally {
                reader.close();
            }
        } catch (Exception e) {
            // (unreadable settings: the default)
        }
        return true;
    }

    /** Called from native code when the setting is changed in the launcher: applies it at once. */
    public void refreshSystemUi() {
        runOnUiThread(new Runnable() {
            public void run() { hideSystemUi(); }
        });
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUi();   // (the system shows the bars again after a dialog, a keyboard, a swipe)
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "c++_shared", "SDL2", "main" };
    }

    /** Called from native code: opens the system file picker. */
    public void pickIpa() {
        runOnUiThread(new Runnable() {
            public void run() {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                // Android has no file-type filter by extension and no type of its own for .ipa: the picker is limited to the types that an .ipa shows
                // up as (a zip archive / unknown binary), which hides pictures, videos, documents and so on; the name is checked after the choice
                intent.setType("*/*");
                intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[] {
                    "application/x-itunes-ipa", "application/octet-stream", "application/zip", "application/x-zip-compressed" });
                try {
                    startActivityForResult(intent, REQUEST_IPA);
                } catch (Exception e) {
                    nativeIpaReady("");
                }
            }
        });
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode != REQUEST_IPA) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        if (resultCode != RESULT_OK || data == null || data.getData() == null) {
            nativeIpaReady("");
            return;
        }
        final Uri uri = data.getData();
        if (!displayName(uri).toLowerCase(java.util.Locale.ROOT).endsWith(".ipa")) {
            android.widget.Toast.makeText(this, "That is not an .ipa file. Choose the Prince of Persia: Time Run .ipa.", android.widget.Toast.LENGTH_LONG).show();
            nativeIpaReady("");
            return;
        }
        new Thread(new Runnable() {
            public void run() { nativeIpaReady(copyToAppFolder(uri)); }
        }).start();
    }

    private String displayName(Uri uri) {
        String name = null;
        Cursor cursor = getContentResolver().query(uri, null, null, null, null);
        if (cursor != null) {
            try {
                int column = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (column >= 0 && cursor.moveToFirst()) name = cursor.getString(column);
            } finally {
                cursor.close();
            }
        }
        if (name == null) name = uri.getLastPathSegment();
        return name == null ? "" : name;
    }

    private String copyToAppFolder(Uri uri) {
        ContentResolver resolver = getContentResolver();
        long total = -1;
        Cursor cursor = resolver.query(uri, null, null, null, null);
        if (cursor != null) {
            try {
                int column = cursor.getColumnIndex(OpenableColumns.SIZE);
                if (column >= 0 && cursor.moveToFirst()) total = cursor.getLong(column);
            } finally {
                cursor.close();
            }
        }
        File dir = getExternalFilesDir(null);
        File out = new File(dir, "ipa_import.ipa");
        try {
            InputStream in = resolver.openInputStream(uri);
            OutputStream os = new FileOutputStream(out);
            byte[] buffer = new byte[1 << 20];
            long done = 0;
            int last = -1;
            int n;
            while ((n = in.read(buffer)) > 0) {
                os.write(buffer, 0, n);
                done += n;
                if (total > 0) {
                    int percent = (int) (done * 100 / total);
                    if (percent != last) { last = percent; nativeIpaProgress(percent); }
                }
            }
            os.close();
            in.close();
            return out.getAbsolutePath();
        } catch (Exception e) {
            out.delete();
            return "";
        }
    }

    /**
     * Called from native code: zips the log files (and the settings file) and opens the system share sheet with the zip, to send it to whoever looks at
     * what went wrong.  The zip is read through LogProvider.
     */
    public void shareLogs() {
        runOnUiThread(new Runnable() {
            public void run() {
                try {
                    File dir = getExternalFilesDir(null);
                    File zip = new File(dir, LogProvider.NAME);
                    ZipOutputStream zos = new ZipOutputStream(new FileOutputStream(zip));
                    File logs = new File(dir, "logs");
                    File[] list = logs.listFiles();
                    if (list != null) for (File f : list) if (f.isFile()) addToZip(zos, f, "logs/" + f.getName());
                    File cfg = new File(dir, "config.ini");
                    if (cfg.isFile()) addToZip(zos, cfg, "config.ini");
                    zos.close();
                    Intent send = new Intent(Intent.ACTION_SEND);
                    send.setType("application/zip");
                    send.putExtra(Intent.EXTRA_STREAM, Uri.parse("content://" + LogProvider.AUTHORITY + "/" + LogProvider.NAME));
                    send.putExtra(Intent.EXTRA_SUBJECT, "Time Run Relooped logs");
                    send.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                    startActivity(Intent.createChooser(send, "Share the log files"));
                } catch (Exception e) {
                    android.widget.Toast.makeText(TimeRunActivity.this, "No logs to share", android.widget.Toast.LENGTH_SHORT).show();
                }
            }
        });
    }

    private static void addToZip(ZipOutputStream zos, File f, String name) throws Exception {
        zos.putNextEntry(new ZipEntry(name));
        FileInputStream in = new FileInputStream(f);
        byte[] buffer = new byte[1 << 16];
        int n;
        while ((n = in.read(buffer)) > 0) zos.write(buffer, 0, n);
        in.close();
        zos.closeEntry();
    }

    /** Called from native code: 1 = started from the "Settings" shortcut of the app icon, 2 = restarted by the launcher screen (go straight to the game), 0 = normal start. */
    public int launchRequest() {
        Intent intent = getIntent();
        if (intent == null) return 0;
        if ("org.timerun.relooped.SETTINGS".equals(intent.getAction())) return 1;
        if (intent.getBooleanExtra("skip_launcher", false)) return 2;
        return 0;
    }

    /** Called from native code (the "Relooped Config" button of the side menu): starts the app again on its launcher settings screen and ends this process. */
    public void openLauncherSettings() {
        Intent intent = new Intent("org.timerun.relooped.SETTINGS");
        intent.setClass(this, TimeRunActivity.class);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        startActivity(intent);
        Runtime.getRuntime().exit(0);
    }

    /** Called from native code: starts the app again (a fresh process, now with the game data) and ends this one. */
    public void restartApp() {
        Intent intent = getPackageManager().getLaunchIntentForPackage(getPackageName());
        if (intent != null) {
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            intent.putExtra("skip_launcher", true);   // the launcher screen has just been shown
            startActivity(intent);
        }
        Runtime.getRuntime().exit(0);
    }
}
