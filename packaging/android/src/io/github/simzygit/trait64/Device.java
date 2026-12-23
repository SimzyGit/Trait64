// SPDX-License-Identifier: AGPL-3.0-or-later
// Le partage, la vibration, l'écran qui reste allumé et la couleur des barres du système.
// Qt appelle depuis son propre fil : tout ce qui touche à la fenêtre passe par celui d'Android.
package io.github.simzygit.trait64;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.res.Configuration;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;

public class Device {
    private static void onWindow(Context context, java.util.function.Consumer<Window> action) {
        if (context instanceof Activity) {
            Activity activity = (Activity) context;
            activity.runOnUiThread(() -> {
                Window window = activity.getWindow();
                if (window != null)
                    action.accept(window);
            });
        }
    }

    static void share(Context context, String text) {
        Intent send = new Intent(Intent.ACTION_SEND);
        send.setType("text/plain");
        send.putExtra(Intent.EXTRA_TEXT, text);
        Intent chooser = Intent.createChooser(send, null);
        chooser.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        context.startActivity(chooser);
    }

    // Par la vue, et non le vibreur : aucune permission, et le réglage du téléphone est respecté.
    static void vibrate(Context context, boolean strong) {
        onWindow(context, window -> window.getDecorView().performHapticFeedback(
            strong ? HapticFeedbackConstants.LONG_PRESS : HapticFeedbackConstants.KEYBOARD_TAP));
    }

    static void keepAwake(Context context, boolean on) {
        onWindow(context, window -> {
            if (on)
                window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            else
                window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        });
    }

    @SuppressWarnings("deprecation")
    static void systemBars(Context context, int color, boolean light) {
        onWindow(context, window -> {
            window.addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
            window.setStatusBarColor(color);
            window.setNavigationBarColor(color);
            View view = window.getDecorView();
            int dark = View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            int flags = view.getSystemUiVisibility();
            view.setSystemUiVisibility(light ? flags | dark : flags & ~dark);
        });
    }

    static boolean dark(Context context) {
        int mode = context.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK;
        return mode == Configuration.UI_MODE_NIGHT_YES;
    }
}
