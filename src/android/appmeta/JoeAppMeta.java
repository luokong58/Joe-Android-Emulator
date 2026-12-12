package dev.joe.meta;

import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.Drawable;
import android.os.Looper;
import android.util.Base64;
import java.io.ByteArrayOutputStream;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;

public final class JoeAppMeta {
    private static final int ICON_SIZE = 96;

    private static Context obtainContext() throws Exception {
        if (Looper.getMainLooper() == null) {
            Looper.prepareMainLooper();
        }
        Class<?> atClass = Class.forName("android.app.ActivityThread");
        Method systemMain = atClass.getMethod("systemMain");
        Object at = systemMain.invoke(null);
        Method getSystemContext = atClass.getMethod("getSystemContext");
        return (Context) getSystemContext.invoke(at);
    }

    private static byte[] renderIconPng(Drawable drawable) {
        if (drawable == null) {
            return new byte[0];
        }
        Bitmap bitmap;
        if (drawable instanceof BitmapDrawable && ((BitmapDrawable) drawable).getBitmap() != null) {
            Bitmap src = ((BitmapDrawable) drawable).getBitmap();
            if (src.getWidth() == ICON_SIZE && src.getHeight() == ICON_SIZE) {
                bitmap = src;
            } else {
                bitmap = Bitmap.createScaledBitmap(src, ICON_SIZE, ICON_SIZE, true);
            }
        } else {
            bitmap = Bitmap.createBitmap(ICON_SIZE, ICON_SIZE, Bitmap.Config.ARGB_8888);
            Canvas canvas = new Canvas(bitmap);
            drawable.setBounds(0, 0, ICON_SIZE, ICON_SIZE);
            drawable.draw(canvas);
        }
        ByteArrayOutputStream baos = new ByteArrayOutputStream();
        bitmap.compress(Bitmap.CompressFormat.PNG, 100, baos);
        return baos.toByteArray();
    }

    public static void main(String[] args) {
        try {
            Context ctx = obtainContext();
            PackageManager pm = ctx.getPackageManager();
            for (String pkg : args) {
                if (pkg == null || pkg.isEmpty()) {
                    continue;
                }
                try {
                    PackageInfo pi = pm.getPackageInfo(pkg, 0);
                    ApplicationInfo ai = pi.applicationInfo;
                    CharSequence cs = ai != null ? pm.getApplicationLabel(ai) : pkg;
                    String label = cs != null ? cs.toString() : pkg;
                    String verName = pi.versionName != null ? pi.versionName : "";
                    long verCode = pi.getLongVersionCode();
                    byte[] png = new byte[0];
                    if (ai != null && ai.icon != 0) {
                        Drawable d = pm.getApplicationIcon(ai);
                        png = renderIconPng(d);
                    }
                    String labelB64 = Base64.encodeToString(
                        label.getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP);
                    String verB64 = Base64.encodeToString(
                        verName.getBytes(StandardCharsets.UTF_8), Base64.NO_WRAP);
                    String pngB64 = Base64.encodeToString(png, Base64.NO_WRAP);
                    System.out.println("META\t" + pkg + "\t" + verCode + "\t" + verB64 + "\t" + labelB64 + "\t" + pngB64);
                } catch (Throwable ignored) {
                    System.out.println("ERR\t" + pkg);
                }
            }
            System.out.flush();
            System.exit(0);
        } catch (Throwable t) {
            System.err.println("FATAL:" + t.getClass().getSimpleName() + ":" + t.getMessage());
            System.exit(1);
        }
    }
}
