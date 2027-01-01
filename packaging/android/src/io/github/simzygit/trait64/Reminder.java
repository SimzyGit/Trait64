// SPDX-License-Identifier: AGPL-3.0-or-later
// Le rappel quotidien des révisions. Trait64 écrit d'avance ce qui sera dû chaque jour dans
// files/reminder.txt (« date, tabulation, phrase ») ; à l'heure choisie, le téléphone lit la
// ligne du jour sans ouvrir la base, et se tait s'il n'y en a pas.
package io.github.simzygit.trait64;

import android.Manifest;
import android.app.Activity;
import android.app.AlarmManager;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;
import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Calendar;
import java.util.Date;
import java.util.Locale;

public class Reminder extends BroadcastReceiver {
    private static final String CHANNEL = "reviews";

    private static PendingIntent alarm(Context context) {
        return PendingIntent.getBroadcast(context, 0, new Intent(context, Reminder.class),
                                          PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
    }

    private static SharedPreferences kept(Context context) {
        return context.getSharedPreferences("reminder", Context.MODE_PRIVATE);
    }

    // Appelé par Trait64 ; une heure négative éteint le rappel.
    static void schedule(Context context, int hour) {
        kept(context).edit().putInt("hour", hour).apply();
        if (hour >= 0 && Build.VERSION.SDK_INT >= 33 && context instanceof Activity
            && context.checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED)
            ((Activity) context).runOnUiThread(() ->
                ((Activity) context).requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 64));
        plan(context, hour);
    }

    private static void plan(Context context, int hour) {
        AlarmManager alarms = (AlarmManager) context.getSystemService(Context.ALARM_SERVICE);
        alarms.cancel(alarm(context));
        if (hour < 0)
            return;
        Calendar next = Calendar.getInstance();
        next.set(Calendar.HOUR_OF_DAY, hour);
        next.set(Calendar.MINUTE, 0);
        next.set(Calendar.SECOND, 0);
        if (next.getTimeInMillis() <= System.currentTimeMillis())
            next.add(Calendar.DAY_OF_YEAR, 1);
        // À quelques minutes près : réveiller le téléphone à la seconde ne servirait à rien.
        alarms.setInexactRepeating(AlarmManager.RTC_WAKEUP, next.getTimeInMillis(), AlarmManager.INTERVAL_DAY, alarm(context));
    }

    @Override
    public void onReceive(Context context, Intent intent) {
        // Android oublie les réveils quand le téléphone redémarre ou que l'application se met à jour.
        if (intent.getAction() != null) {
            plan(context, kept(context).getInt("hour", -1));
            return;
        }
        String today = new SimpleDateFormat("yyyy-MM-dd", Locale.ROOT).format(new Date()) + "\t";
        try {
            for (String line : Files.readAllLines(new File(context.getFilesDir(), "reminder.txt").toPath(), StandardCharsets.UTF_8))
                if (line.startsWith(today))
                    show(context, line.substring(today.length()));
        } catch (Exception ignored) {
            // Pas de fichier : rien à rappeler.
        }
    }

    private static void show(Context context, String text) {
        NotificationManager manager = (NotificationManager) context.getSystemService(Context.NOTIFICATION_SERVICE);
        Notification.Builder builder = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder(context, CHANNEL) : new Notification.Builder(context);
        if (Build.VERSION.SDK_INT >= 26)
            manager.createNotificationChannel(new NotificationChannel(CHANNEL, "Trait64", NotificationManager.IMPORTANCE_DEFAULT));
        Intent open = context.getPackageManager().getLaunchIntentForPackage(context.getPackageName());
        builder.setSmallIcon(R.drawable.ic_reminder).setContentTitle("Trait64").setContentText(text).setAutoCancel(true)
            .setContentIntent(PendingIntent.getActivity(context, 1, open, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE));
        manager.notify(1, builder.build());
    }
}
