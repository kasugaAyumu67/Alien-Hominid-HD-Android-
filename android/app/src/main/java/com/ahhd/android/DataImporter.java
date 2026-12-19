package com.ahhd.android;

import android.content.Context;
import android.net.Uri;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

// Copies the game's data from the player's own zip into the app's folder. The zip is the
// data folder from the player's PC copy: game/, levels/, fonts/, loc/, sounds/ and music/.
public final class DataImporter {
    private static final String DIR_NAME = "AlienHominidHD";
    private static final String[] REQUIRED = {"game/alien.pak", "fonts/synjunicode_20.fnt", "fonts/synjunicode_20_0.png"};

    private DataImporter() {}

    public static File dir(Context ctx) {
        return new File(ctx.getFilesDir(), DIR_NAME);
    }

    public static boolean isReady(Context ctx) {
        File d = dir(ctx);
        for (String r : REQUIRED) {
            if (!new File(d, r).isFile()) return false;
        }
        return true;
    }

    public static void importZip(Context ctx, Uri uri) throws IOException {
        File dest = dir(ctx);
        if (!dest.isDirectory() && !dest.mkdirs()) throw new IOException("can't create " + dest);
        String destPath = dest.getCanonicalPath() + File.separator;
        InputStream in = ctx.getContentResolver().openInputStream(uri);
        if (in == null) throw new IOException("can't open the file");
        try (ZipInputStream zin = new ZipInputStream(in)) {
            ZipEntry e;
            byte[] buf = new byte[1 << 16];
            while ((e = zin.getNextEntry()) != null) {
                File out = new File(dest, e.getName());
                // zip-slip guard: nothing may land outside the data folder
                if (!out.getCanonicalPath().startsWith(destPath)) continue;
                if (e.isDirectory()) {
                    out.mkdirs();
                    continue;
                }
                File parent = out.getParentFile();
                if (parent != null) parent.mkdirs();
                try (OutputStream os = new FileOutputStream(out)) {
                    int n;
                    while ((n = zin.read(buf)) > 0) os.write(buf, 0, n);
                }
            }
        }
        if (!isReady(ctx)) {
            // The zip may hold the folder one level down (for example "AlienHominidHD/game/...")
            File inner = findGameRoot(dest, 0);
            if (inner != null && !inner.equals(dest)) moveChildren(inner, dest);
        }
        if (!isReady(ctx)) throw new IOException("the zip has no game/alien.pak and fonts/ folder");
    }

    private static File findGameRoot(File dir, int depth) {
        if (depth > 3) return null;
        if (new File(dir, "game/alien.pak").isFile()) return dir;
        File[] kids = dir.listFiles();
        if (kids == null) return null;
        for (File k : kids) {
            if (k.isDirectory()) {
                File r = findGameRoot(k, depth + 1);
                if (r != null) return r;
            }
        }
        return null;
    }

    private static void moveChildren(File from, File to) {
        File[] kids = from.listFiles();
        if (kids == null) return;
        for (File k : kids) {
            new File(to, k.getName()).delete();
            k.renameTo(new File(to, k.getName()));
        }
    }
}
