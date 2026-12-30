// SPDX-License-Identifier: AGPL-3.0-or-later
package io.github.simzygit.trait64;

import android.app.Activity;
import android.app.Application;
import android.content.Intent;
import android.os.Bundle;
import org.qtproject.qt.android.bindings.QtActivity;
import org.qtproject.qt.android.bindings.QtApplication;

// Android peut recréer la fenêtre pendant que Qt se charge, un changement de thème suffit. Qt
// croit alors le programme déjà lancé, n'en démarre aucun, et l'écran reste vide : on repart
// d'un programme neuf, comme Qt le fait lui-même une fois démarré.
public class Trait64Application extends QtApplication implements Application.ActivityLifecycleCallbacks {
    private boolean loading;

    @Override
    public void onCreate() {
        super.onCreate();
        registerActivityLifecycleCallbacks(this);
    }

    @Override
    public void onActivityCreated(Activity activity, Bundle state) {
        if (!(activity instanceof QtActivity))
            return;
        if (loading) {
            startActivity(Intent.makeRestartActivityTask(activity.getComponentName()));
            Runtime.getRuntime().exit(0);
        }
        loading = true;
    }

    @Override public void onActivityStarted(Activity activity) {}
    @Override public void onActivityResumed(Activity activity) {}
    @Override public void onActivityPaused(Activity activity) {}
    @Override public void onActivityStopped(Activity activity) {}
    @Override public void onActivitySaveInstanceState(Activity activity, Bundle state) {}
    @Override public void onActivityDestroyed(Activity activity) {}
}
