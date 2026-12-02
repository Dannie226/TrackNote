package com.tracknote.tracknotemobileinput;

import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.EditText;
import android.widget.LinearLayout;

import com.google.androidgamesdk.GameActivity;

import java.util.Locale;

public class MainActivity extends GameActivity {
    static {
        System.loadLibrary("tracknotemobileinput");
    }

    private static final String LOCAL_NETWORK_PERMISSION =
            "android.permission.ACCESS_LOCAL_NETWORK";

    private static final int PORT = 5600;

    private native void nativeSetServer(String host, int port, String code);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        askForServer();
    }

    /** Asks for the desktop's address and the pairing code it printed. */
    private void askForServer() {
        SharedPreferences saved = getPreferences(MODE_PRIVATE);
        EditText host = new EditText(this);
        host.setHint("Desktop IP address");
        host.setSingleLine();
        host.setText(saved.getString("host", ""));
        EditText code = new EditText(this);
        code.setHint("Pairing code");
        code.setSingleLine();
        code.setText(saved.getString("code", ""));

        LinearLayout fields = new LinearLayout(this);
        fields.setOrientation(LinearLayout.VERTICAL);
        fields.addView(host);
        fields.addView(code);

        new AlertDialog.Builder(this)
                .setTitle("Connect to TrackNote")
                .setView(fields)
                .setPositiveButton("Connect", (dialog, which) -> {
                    String address = host.getText().toString().trim();
                    String token = code.getText().toString().trim().toLowerCase(Locale.ROOT);
                    saved.edit().putString("host", address).putString("code", token).apply();
                    connectTo(address, token);
                })
                .show();
    }

    private void connectTo(String host, String code) {
        nativeSetServer(host, PORT, code);

        // Android 17+ blocks local network connections until the user allows them
        if (Build.VERSION.SDK_INT >= 37
                && checkSelfPermission(LOCAL_NETWORK_PERMISSION)
                != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{LOCAL_NETWORK_PERMISSION}, 0);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);

        if (hasFocus) {
            hideSystemUi();
        }
    }

    private void hideSystemUi() {
        WindowInsetsController insetsController = getWindow().getInsetsController();
        if (insetsController != null) {
            insetsController.hide(WindowInsets.Type.systemBars());
            insetsController.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        }
    }
}
