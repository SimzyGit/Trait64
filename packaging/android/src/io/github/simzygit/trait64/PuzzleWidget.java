// SPDX-License-Identifier: AGPL-3.0-or-later
// Le widget « Puzzle du jour » : Trait64 écrit la position dans files/widget.txt (FEN,
// Elo, série, date) ; le widget la dessine et, au toucher, rouvre l'application sur le puzzle.
package io.github.simzygit.trait64;

import android.app.PendingIntent;
import android.appwidget.AppWidgetManager;
import android.appwidget.AppWidgetProvider;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.widget.RemoteViews;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

public class PuzzleWidget extends AppWidgetProvider {
    private static final int SIZE = 400;

    @Override
    public void onUpdate(Context context, AppWidgetManager manager, int[] ids) {
        String fen = "";
        String caption = "Trait64";
        try {
            List<String> lines = Files.readAllLines(new File(context.getFilesDir(), "widget.txt").toPath(),
                                                    StandardCharsets.UTF_8);
            String today = new SimpleDateFormat("yyyy-MM-dd", Locale.ROOT).format(new Date());
            if (lines.size() >= 5 && lines.get(4).equals(today)) {
                fen = lines.get(0);
                caption = lines.get(3);
            } // un autre jour : l'échiquier vide invite à ouvrir l'application
        } catch (Exception ignored) {
            // Pas encore de fichier : l'application n'a pas été ouverte.
        }
        Intent open = new Intent(context, WidgetLaunch.class);
        PendingIntent tap = PendingIntent.getActivity(context, 0, open,
                                                      PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        for (int id : ids) {
            RemoteViews views = new RemoteViews(context.getPackageName(), R.layout.puzzle_widget);
            views.setImageViewBitmap(R.id.widget_board, draw(fen));
            views.setTextViewText(R.id.widget_caption, caption);
            views.setOnClickPendingIntent(R.id.widget_root, tap);
            manager.updateAppWidget(id, views);
        }
    }

    // Redessine tous les widgets ; appelé par Trait64 après avoir réécrit widget.txt.
    static void refresh(Context context) {
        GlanceWidget.refresh(context);
        AppWidgetManager manager = AppWidgetManager.getInstance(context);
        int[] ids = manager.getAppWidgetIds(new ComponentName(context, PuzzleWidget.class));
        if (ids.length > 0)
            new PuzzleWidget().onUpdate(context, manager, ids);
        ids = manager.getAppWidgetIds(new ComponentName(context, ReviewWidget.class));
        if (ids.length > 0)
            new ReviewWidget().onUpdate(context, manager, ids);
    }

    static Bitmap draw(String fen) {
        Bitmap bitmap = Bitmap.createBitmap(SIZE, SIZE, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(bitmap);
        Paint square = new Paint();
        String[] parts = fen.split(" ");
        boolean blackBelow = parts.length > 1 && parts[1].equals("b");
        int cell = SIZE / 8;
        for (int r = 0; r < 8; ++r)
            for (int f = 0; f < 8; ++f) {
                square.setColor((r + f) % 2 == 0 ? Color.rgb(240, 217, 181) : Color.rgb(181, 136, 99));
                canvas.drawRect(f * cell, r * cell, (f + 1) * cell, (r + 1) * cell, square);
            }
        if (parts.length == 0 || parts[0].isEmpty())
            return bitmap;
        Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
        fill.setTextSize(cell * 0.85f);
        fill.setTextAlign(Paint.Align.CENTER);
        fill.setTypeface(Typeface.DEFAULT);
        Paint outline = new Paint(fill);
        outline.setColor(Color.BLACK);
        String[] rows = parts[0].split("/");
        for (int r = 0; r < rows.length && r < 8; ++r) {
            int f = 0;
            for (char c : rows[r].toCharArray()) {
                if (Character.isDigit(c)) {
                    f += c - '0';
                    continue;
                }
                int index = "kqrbnp".indexOf(Character.toLowerCase(c));
                if (index >= 0 && f < 8) {
                    int x = blackBelow ? 7 - f : f, y = blackBelow ? 7 - r : r;
                    float cx = x * cell + cell / 2f, cy = y * cell + cell * 0.8f;
                    // La silhouette pleine, blanche ou noire, puis le contour pour les blancs.
                    fill.setColor(Character.isUpperCase(c) ? Color.WHITE : Color.BLACK);
                    canvas.drawText(String.valueOf((char) (0x265A + index)), cx, cy, fill);
                    if (Character.isUpperCase(c))
                        canvas.drawText(String.valueOf((char) (0x2654 + index)), cx, cy, outline);
                }
                ++f;
            }
        }
        return bitmap;
    }
}
