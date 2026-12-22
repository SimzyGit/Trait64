// SPDX-License-Identifier: AGPL-3.0-or-later
// Le toucher sur le widget : une marque dans files/ que l'application lit en reprenant la
// main (elle ouvre alors le puzzle du jour), puis l'activité de Qt au premier plan.
package io.github.simzygit.trait64;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import java.io.File;

public class WidgetLaunch extends Activity {
    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        try {
            new File(getFilesDir(), "widget-open").createNewFile();
        } catch (Exception ignored) {
        }
        Intent intent = new Intent();
        intent.setClassName(this, "org.qtproject.qt.android.bindings.QtActivity");
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_REORDER_TO_FRONT);
        startActivity(intent);
        finish();
    }
}
