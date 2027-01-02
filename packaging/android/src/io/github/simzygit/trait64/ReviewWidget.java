// SPDX-License-Identifier: AGPL-3.0-or-later
// Le widget des révisions : la première carte due du jour, dessinée. Trait64 écrit quinze jours
// d'avance dans files/review.txt (jour, FEN, légende) ; le toucher ouvre la séance.
package io.github.simzygit.trait64;

import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.widget.RemoteViews;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

public class ReviewWidget extends AppWidgetProvider {
    @Override
    public void onUpdate(Context context, AppWidgetManager manager, int[] ids) {
        String fen = "";
        String caption = context.getString(R.string.widget_review);
        String today = new SimpleDateFormat("yyyy-MM-dd", Locale.ROOT).format(new Date());
        try {
            for (String line : Files.readAllLines(new File(context.getFilesDir(), "review.txt").toPath(), StandardCharsets.UTF_8)) {
                String[] parts = line.split("\t");
                if (parts.length == 3 && parts[0].equals(today)) {
                    fen = parts[1];
                    caption = parts[2];
                    break;
                }
            }
        } catch (Exception ignored) {
            // Pas encore de fichier : l'application n'a pas été ouverte.
        }
        Intent open = new Intent(Intent.ACTION_VIEW, Uri.parse("trait64:review"), context, ShareLaunch.class);
        PendingIntent tap = PendingIntent.getActivity(context, 3, open,
                                                      PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        for (int id : ids) {
            RemoteViews views = new RemoteViews(context.getPackageName(), R.layout.puzzle_widget);
            views.setImageViewBitmap(R.id.widget_board, PuzzleWidget.draw(fen));
            views.setTextViewText(R.id.widget_caption, caption);
            views.setOnClickPendingIntent(R.id.widget_root, tap);
            manager.updateAppWidget(id, views);
        }
    }
}
