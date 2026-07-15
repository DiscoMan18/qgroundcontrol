package org.mavlink.qgroundcontrol;

import java.io.File;
import java.util.List;
import java.lang.reflect.Method;

import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.PowerManager;
import android.net.wifi.WifiManager;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;

import java.lang.reflect.Field;

import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.util.Log;
import android.view.WindowManager;
import android.app.Activity;
import android.os.storage.StorageManager;
import android.os.storage.StorageVolume;
import androidx.core.app.ActivityCompat;
import androidx.core.content.ContextCompat;

import org.qtproject.qt.android.bindings.QtActivity;

public class QGCActivity extends QtActivity {
    private static final String TAG = QGCActivity.class.getSimpleName();
    private static final String SCREEN_BRIGHT_WAKE_LOCK_TAG = "QGroundControl";
    private static final String MULTICAST_LOCK_TAG = "QGroundControl";

    private static QGCActivity m_instance = null;

    private PowerManager.WakeLock m_wakeLock;
    private WifiManager.MulticastLock m_wifiMulticastLock;

    public QGCActivity() {
        m_instance = this;
    }

    /**
     * Returns the singleton instance of QGCActivity.
     *
     * @return The current instance of QGCActivity.
     */
    public static QGCActivity getInstance() {
        return m_instance;
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        nativeInit();
        acquireWakeLock();
        keepScreenOn();
        setupMulticastLock();

        QGCUsbSerialManager.initialize(this);
    }

    @Override
    protected void onDestroy() {
        try {
            releaseMulticastLock();
            releaseWakeLock();
            QGCUsbSerialManager.cleanup(this);
        } catch (final Exception e) {
            Log.e(TAG, "Exception onDestroy()", e);
        }

        super.onDestroy();
    }

    /**
     * Keeps the screen on by adding the appropriate window flag.
     */
    private void keepScreenOn() {
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    /**
     * Acquires a wake lock to keep the CPU running.
     */
    private void acquireWakeLock() {
        final PowerManager pm = (PowerManager) getSystemService(Context.POWER_SERVICE);
        m_wakeLock = pm.newWakeLock(PowerManager.SCREEN_BRIGHT_WAKE_LOCK, SCREEN_BRIGHT_WAKE_LOCK_TAG);
        if (m_wakeLock != null) {
            m_wakeLock.acquire();
        } else {
            Log.w(TAG, "SCREEN_BRIGHT_WAKE_LOCK not acquired!");
        }
    }

    /**
     * Releases the wake lock if held.
     */
    private void releaseWakeLock() {
        if (m_wakeLock != null && m_wakeLock.isHeld()) {
            m_wakeLock.release();
        }
    }

    /**
     * Sets up a multicast lock to allow multicast packets.
     */
    private void setupMulticastLock() {
        if (m_wifiMulticastLock == null) {
            final WifiManager wifi = (WifiManager) getSystemService(Context.WIFI_SERVICE);
            m_wifiMulticastLock = wifi.createMulticastLock(MULTICAST_LOCK_TAG);
            m_wifiMulticastLock.setReferenceCounted(true);
        }

        m_wifiMulticastLock.acquire();
        Log.d(TAG, "Multicast lock: " + m_wifiMulticastLock.toString());
    }

    /**
     * Releases the multicast lock if held.
     */
    private void releaseMulticastLock() {
        if (m_wifiMulticastLock != null && m_wifiMulticastLock.isHeld()) {
            m_wifiMulticastLock.release();
            Log.d(TAG, "Multicast lock released.");
        }
    }

    public static String getSDCardPath() {
        StorageManager storageManager = (StorageManager)m_instance.getSystemService(Activity.STORAGE_SERVICE);
        List<StorageVolume> volumes = storageManager.getStorageVolumes();
        
        for (StorageVolume vol : volumes) {
            if (!vol.isRemovable()) {
                continue;
            }
            
            String path = null;
            
            // For Android 11+ (API 30+), use the proper getDirectory() method
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                File directory = vol.getDirectory();
                if (directory != null) {
                    path = directory.getAbsolutePath();
                }
            } else {
                // For older versions, use reflection to get the path
                try {
                    Method mMethodGetPath = vol.getClass().getMethod("getPath");
                    path = (String) mMethodGetPath.invoke(vol);
                } catch (Exception e) {
                    Log.e(TAG, "Failed to get path via reflection", e);
                    continue;
                }
            }
            
            if (path != null && !path.isEmpty()) {
                Log.i(TAG, "removable sd card mounted at " + path);
                return path;
            }
        }
        
        Log.w(TAG, "No removable SD card found");
        return "";
    }

    /**
     * Checks and requests storage permissions for SD card access.
     * For Android 11+ (API 30+), this requires MANAGE_EXTERNAL_STORAGE permission.
     *
     * @return true if permissions are granted, false otherwise
     */
    public static boolean checkStoragePermissions() {
        if (m_instance == null) {
            Log.e(TAG, "Activity instance is null");
            return false;
        }

        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            // Android 11+ (API 30+) requires MANAGE_EXTERNAL_STORAGE for full SD card access
            if (!Environment.isExternalStorageManager()) {
                Log.i(TAG, "MANAGE_EXTERNAL_STORAGE not granted, requesting...");
                try {
                    Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION);
                    intent.setData(Uri.parse("package:" + m_instance.getPackageName()));
                    intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    m_instance.startActivity(intent);
                } catch (Exception e) {
                    Log.e(TAG, "Failed to open storage permission settings", e);
                    // Fallback to general settings
                    Intent intent = new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
                    intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    m_instance.startActivity(intent);
                }
                return false;
            }
            Log.i(TAG, "MANAGE_EXTERNAL_STORAGE already granted");
            return true;
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
            // Android 6.0+ (API 23+) requires runtime permissions
            String[] permissions = {
                android.Manifest.permission.READ_EXTERNAL_STORAGE,
                android.Manifest.permission.WRITE_EXTERNAL_STORAGE
            };

            boolean allGranted = true;
            for (String permission : permissions) {
                if (ContextCompat.checkSelfPermission(m_instance, permission) != PackageManager.PERMISSION_GRANTED) {
                    allGranted = false;
                    break;
                }
            }

            if (!allGranted) {
                Log.i(TAG, "Storage permissions not granted, requesting...");
                ActivityCompat.requestPermissions(m_instance, permissions, 1);
                return false;
            }

            Log.i(TAG, "Storage permissions already granted");
            return true;
        } else {
            // Below Android 6.0, permissions are granted at install time
            return true;
        }
    }

    // Native C++ functions
    public native boolean nativeInit();
    public native void qgcLogDebug(final String message);
    public native void qgcLogWarning(final String message);

    /**
     * AX12: stop the on-screen keyboard from hijacking the whole screen with its own editor.
     *
     * In landscape (which is all this device ever is), Android IMEs default to "fullscreen extract
     * mode": the keyboard covers the app and draws its OWN large text box for you to type into.
     * Qt keeps that extracted view out of sync, so it shows a stale value while you type - which
     * looks exactly like "the field ignores my input", even though the real QML field underneath is
     * receiving every character correctly (hence the value being right once committed).
     *
     * The native cure is IME_FLAG_NO_EXTRACT_UI | IME_FLAG_NO_FULLSCREEN on the editor. Qt doesn't
     * set them. Qt's own hidden EditText (QtEditText) overrides onCreateInputConnection() and
     * overwrites EditorInfo.imeOptions from a private field, so View.setImeOptions() alone is not
     * enough - we set that private field too, and fall back to the public API if the internals ever
     * change.
     *
     * @return true if the flags were applied to Qt's private field (the path that actually sticks)
     */
    public static boolean disableFullscreenIme() {
        if (m_instance == null) {
            return false;
        }
        try {
            final EditText editText = findEditText(m_instance.getWindow().getDecorView());
            if (editText == null) {
                // Qt creates its hidden EditText lazily, only when it actually raises the keyboard -
                // so this can legitimately be too early. The caller (C++ side) retries.
                return false;
            }

            final int noFullscreenFlags = EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN;

            // QtEditText.onCreateInputConnection() fills EditorInfo from its own private field and
            // ignores the View's imeOptions, so patch that field too. Its name isn't API, hence the
            // search over any int field that looks like it rather than a hardcoded guess.
            Class<?> cls = editText.getClass();
            while ((cls != null) && !cls.getName().startsWith("android.widget")) {
                for (Field f : cls.getDeclaredFields()) {
                    if ((f.getType() == int.class) && f.getName().toLowerCase().contains("imeoptions")) {
                        try {
                            f.setAccessible(true);
                            f.setInt(editText, f.getInt(editText) | noFullscreenFlags);
                        } catch (Exception ignored) {
                        }
                    }
                }
                cls = cls.getSuperclass();
            }

            editText.setImeOptions(editText.getImeOptions() | noFullscreenFlags);

            final InputMethodManager imm =
                (InputMethodManager) m_instance.getSystemService(Context.INPUT_METHOD_SERVICE);
            if (imm != null) {
                imm.restartInput(editText);
            }
            return true;
        } catch (Exception e) {
            Log.e(TAG, "disableFullscreenIme failed: " + e);
            return false;
        }
    }

    /** Depth-first search for the first EditText in the view tree (Qt keeps exactly one). */
    private static EditText findEditText(View view) {
        if (view instanceof EditText) {
            return (EditText) view;
        }
        if (view instanceof ViewGroup) {
            final ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) {
                final EditText found = findEditText(group.getChildAt(i));
                if (found != null) {
                    return found;
                }
            }
        }
        return null;
    }

    /**
     * AX12 DIAGNOSTIC: report what Qt's hidden EditText actually looks like, so the fullscreen-IME
     * fix can target the right field instead of guessing at Qt's internals.
     */
    public static String imeDiagnostics() {
        final StringBuilder sb = new StringBuilder();
        try {
            if (m_instance == null) {
                return "No activity instance";
            }
            sb.append("VIEW TREE:\n");
            dumpViewTree(m_instance.getWindow().getDecorView(), 0, sb);

            sb.append("\nINT FIELDS OF Qt VIEWS (looking for the imeOptions the IME reads):\n");
            dumpQtViewFields(m_instance.getWindow().getDecorView(), sb);
        } catch (Exception e) {
            sb.append("imeDiagnostics failed: ").append(e);
        }
        return sb.toString();
    }

    private static void dumpViewTree(View view, int depth, StringBuilder sb) {
        for (int i = 0; i < depth; i++) {
            sb.append("  ");
        }
        sb.append(view.getClass().getName());
        if (view.isFocused()) {
            sb.append("  [FOCUSED]");
        }
        sb.append("\n");

        if (view instanceof ViewGroup) {
            final ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) {
                dumpViewTree(group.getChildAt(i), depth + 1, sb);
            }
        }
    }

    private static void dumpQtViewFields(View view, StringBuilder sb) {
        if (view.getClass().getName().startsWith("org.qtproject")) {
            sb.append("[").append(view.getClass().getName()).append("]\n");
            Class<?> cls = view.getClass();
            while ((cls != null) && cls.getName().startsWith("org.qtproject")) {
                for (Field f : cls.getDeclaredFields()) {
                    try {
                        f.setAccessible(true);
                        final Object v = f.get(view);
                        sb.append("  ").append(f.getType().getSimpleName()).append(" ")
                          .append(f.getName()).append(" = ").append(v).append("\n");
                    } catch (Exception ignored) {
                    }
                }
                cls = cls.getSuperclass();
            }
        }
        if (view instanceof ViewGroup) {
            final ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) {
                dumpQtViewFields(group.getChildAt(i), sb);
            }
        }
    }
}
