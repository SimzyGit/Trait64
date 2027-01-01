// SPDX-License-Identifier: AGPL-3.0-or-later
// Les petits widgets : prochaine ronde, cartes du jour, Elo. Trait64 écrit d'avance leurs
// lignes dans files/glance.txt (« genre, jour, grand texte, détail », séparés par des
// tabulations) ; chacun lit la sienne, et le toucher ouvre l'application.
package io.github.simzygit.trait64;

import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.widget.RemoteViews;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

public abstract class GlanceWidget extends AppWidgetProvider {
    private final String kind;
    private final int title;

    GlanceWidget(String kind, int title) {
        this.kind = kind;
        this.title = title;
    }

    public static class Round extends GlanceWidget {
        public Round() { super("round", R.string.widget_round); }
    }
    public static class Cards extends GlanceWidget {
        public Cards() { super("cards", R.string.widget_cards); }
    }
    public static class Rating extends GlanceWidget {
        public Rating() { super("rating", R.string.widget_rating); }
    }

    @Override
    public void onUpdate(Context context, AppWidgetManager manager, int[] ids) {
        String big = "—";
        String detail = context.getString(title); // rien pour aujourd'hui : le widget dit ce qu'il est
        String today = new SimpleDateFormat("yyyy-MM-dd", Locale.ROOT).format(new Date());
        try {
            for (String line : Files.readAllLines(new File(context.getFilesDir(), "glance.txt").toPath(), StandardCharsets.UTF_8)) {
                String[] parts = line.split("\t");
                if (parts.length == 4 && parts[0].equals(kind) && (parts[1].equals("-") || parts[1].equals(today))) {
                    big = parts[2];
                    detail = parts[3];
                    break;
                }
            }
        } catch (Exception ignored) {
            // Pas encore de fichier : l'application n'a pas été ouverte.
        }
        Intent open = context.getPackageManager().getLaunchIntentForPackage(context.getPackageName());
        PendingIntent tap = PendingIntent.getActivity(context, 2, open,
                                                      PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        for (int id : ids) {
            RemoteViews views = new RemoteViews(context.getPackageName(), R.layout.glance_widget);
            views.setTextViewText(R.id.glance_big, big);
            views.setTextViewText(R.id.glance_detail, detail);
            views.setOnClickPendingIntent(R.id.glance_root, tap);
            manager.updateAppWidget(id, views);
        }
    }

    static void refresh(Context context) {
        AppWidgetManager manager = AppWidgetManager.getInstance(context);
        for (GlanceWidget each : new GlanceWidget[] {new Round(), new Cards(), new Rating()}) {
            int[] ids = manager.getAppWidgetIds(new ComponentName(context, each.getClass()));
            if (ids.length > 0)
                each.onUpdate(context, manager, ids);
        }
    }
}
