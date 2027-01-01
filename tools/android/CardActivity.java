// SPDX-License-Identifier: BSD-2-Clause-Patent
package org.crownlab.note9.goptest;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.os.Bundle;
import android.os.Handler;
import android.view.Display;
import android.view.PixelCopy;
import android.view.View;
import android.view.WindowManager;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.concurrent.CountDownLatch;
import java.util.zip.CRC32;

public final class CardActivity extends Activity {
    static { System.loadLibrary("crown"); }
    private static native int paint(ByteBuffer memory, int mode);

    final CountDownLatch done = new CountDownLatch(1);
    final Bundle result = new Bundle();
    private boolean started;
    private boolean readRequested;
    private CardView view;
    private int[] reference;
    private int pitch;
    private final Handler main = new Handler();

    private final class CardView extends View {
        private Bitmap card;
        CardView() { super(CardActivity.this); }

        @Override protected void onDraw(Canvas canvas) {
            if (card != null) canvas.drawBitmap(card, 0f, 0f, null);
        }
    }

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        view = new CardView();
        setContentView(view);
        fullscreen();
    }

    private void fullscreen() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION |
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY | View.SYSTEM_UI_FLAG_LAYOUT_STABLE |
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) fullscreen();
        if (focused && !started) {
            started = true;
            main.postDelayed(this::drawCard, 650);
        }
    }

    private void complete(String value) {
        result.putString("verdict", value);
        done.countDown();
    }

    private void drawCard() {
        int w = view.getWidth(), h = view.getHeight();
        int mode = (w == 1440 && h == 2960) ? 0 : (w == 1080 && h == 2220) ? 1 :
                   (w == 720 && h == 1480) ? 2 : -1;
        result.putString("surface", w + "x" + h);
        Display.Mode panel = getWindowManager().getDefaultDisplay().getMode();
        result.putString("displayMode", panel.getPhysicalWidth() + "x" + panel.getPhysicalHeight());
        if (mode < 0 || !hasWindowFocus()) {
            complete("UNSUPPORTED_WINDOW");
            return;
        }
        ByteBuffer bytes = ByteBuffer.allocateDirect(1472 * 2960 * 4 + 8192);
        pitch = paint(bytes, mode);
        if (pitch != new int[]{1472, 1088, 768}[mode]) {
            complete("GOP_FAILURE");
            return;
        }
        bytes.position(4096);
        bytes.limit(4096 + pitch * h * 4);
        CRC32 crc = new CRC32();
        crc.update(bytes.duplicate());
        result.putString("crc32", Long.toHexString(crc.getValue()));
        if (crc.getValue() != new long[]{0x498d7d99L, 0xe57c51abL, 0x2545feebL}[mode]) {
            complete("CRC_FAILURE");
            return;
        }

        // Add opaque alpha for Android after validating the original BGRX bytes.
        reference = new int[pitch * h];
        bytes.order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().get(reference);
        for (int i = 0; i < reference.length; ++i) reference[i] |= 0xff000000;
        view.card = Bitmap.createBitmap(reference, 0, pitch, w, h, Bitmap.Config.ARGB_8888);
        view.card.setDensity(Bitmap.DENSITY_NONE);
        // API 29 signals when the renderer commits this view's frame.
        view.getViewTreeObserver().registerFrameCommitCallback(() -> main.post(() -> verify(w, h)));
        view.invalidate();
        // A bounded fallback for software renderers without frame callbacks.
        main.postDelayed(() -> verify(w, h), 900);
    }

    private void verify(int w, int h) {
        if (readRequested || done.getCount() == 0) return;
        readRequested = true;
        result.putString("readSize", view.getWidth() + "x" + view.getHeight());
        result.putString("focused", Boolean.toString(hasWindowFocus()));
        if (w != view.getWidth() || h != view.getHeight()) {
            complete("SIZE_CHANGED");
            return;
        }
        if (!view.isAttachedToWindow() || !view.isShown() || isFinishing() || isDestroyed()) {
            complete("WINDOW_CLOSED");
            return;
        }
        int[] pos = new int[2];
        view.getLocationInWindow(pos);
        Rect area = new Rect(pos[0], pos[1], pos[0]+w, pos[1]+h);
        Bitmap copy = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        // Only this activity's window. Do not save or export any pixels.
        PixelCopy.request(getWindow(), area, copy, status -> {
            if (status != PixelCopy.SUCCESS) {
                complete("PIXELCOPY_" + status);
                return;
            }
            int[] row = new int[w];
            int different = 0;
            for (int y = 0; y < h; ++y) {
                copy.getPixels(row, 0, w, 0, y, w, 1);
                for (int x = 0; x < w; ++x) {
                    if (row[x] != reference[y*pitch+x]) ++different;
                }
            }
            copy.recycle();
            result.putInt("pixels", w * h);
            result.putInt("mismatches", different);
            complete(different == 0 ? "PASS" : "COLOR_MISMATCH");
        }, main);
    }
}
