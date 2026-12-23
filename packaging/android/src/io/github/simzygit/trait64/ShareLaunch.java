// SPDX-License-Identifier: AGPL-3.0-or-later
// La porte d'entrée des autres applications : un PGN ouvert ou partagé, un lien, un raccourci
// de l'icône. Le contenu est recopié dans files/, que Trait64 lit en reprenant la main ;
// l'activité de Qt, elle, ne supporte pas d'être lancée deux fois.
package io.github.simzygit.trait64;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

public class ShareLaunch extends Activity {
    private static final long LIMIT = 256L * 1024 * 1024;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        Intent from = getIntent();
        Intent open = new Intent();
        open.setClassName(this, "org.qtproject.qt.android.bindings.QtActivity");
        open.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_REORDER_TO_FRONT);
        // Copier hors du fil de l'écran : un gros fichier le figerait.
        new Thread(() -> {
            try {
                receive(from);
            } catch (Exception ignored) {
                // Fichier illisible ou trop gros : l'application s'ouvre simplement.
            }
            runOnUiThread(() -> {
                startActivity(open);
                finish();
            });
        }).start();
    }

    private void receive(Intent from) throws Exception {
        if (from == null)
            return;
        Uri data = from.getData();
        if (Intent.ACTION_SEND.equals(from.getAction())) {
            data = from.getParcelableExtra(Intent.EXTRA_STREAM);
            String text = from.getStringExtra(Intent.EXTRA_TEXT);
            if (data == null && text != null)
                write("incoming.txt", text);
        }
        if (data == null)
            return;
        if ("trait64".equals(data.getScheme()))
            write("incoming-action", data.getSchemeSpecificPart());
        else if ("content".equals(data.getScheme()))
            copy(data);
    }

    private void write(String name, String text) throws Exception {
        try (FileOutputStream out = new FileOutputStream(new File(getFilesDir(), name))) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
        }
    }

    private void copy(Uri source) throws Exception {
        File part = new File(getFilesDir(), "incoming.part");
        try (InputStream in = getContentResolver().openInputStream(source); FileOutputStream out = new FileOutputStream(part)) {
            byte[] block = new byte[1 << 16];
            long total = 0;
            for (int read; (read = in.read(block)) > 0;) {
                total += read;
                if (total > LIMIT)
                    throw new java.io.IOException("too large");
                out.write(block, 0, read);
            }
        } catch (Exception e) {
            part.delete();
            throw e;
        }
        part.renameTo(new File(getFilesDir(), "incoming.pgn"));
    }
}
