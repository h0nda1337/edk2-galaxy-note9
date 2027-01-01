// SPDX-License-Identifier: BSD-2-Clause-Patent
package org.crownlab.note9.goptest;

import android.app.Activity;
import android.app.Instrumentation;
import android.app.KeyguardManager;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.PowerManager;
import android.os.SystemClock;
import java.util.concurrent.TimeUnit;

public final class CardRunner extends Instrumentation {
    @Override public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        start();
    }

    @Override public void onStart() {
        Context context = getTargetContext();
        KeyguardManager lock = (KeyguardManager)context.getSystemService(Context.KEYGUARD_SERVICE);
        PowerManager power = (PowerManager)context.getSystemService(Context.POWER_SERVICE);
        Bundle report = new Bundle();
        report.putString("verdict", "SCREEN_LOCKED_OR_OFF");
        if (power.isInteractive() && !lock.isKeyguardLocked()) {
            Intent intent = new Intent(context, CardActivity.class);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_EXCLUDE_FROM_RECENTS);
            CardActivity activity = (CardActivity)startActivitySync(intent);
            try {
                if (activity.done.await(15, TimeUnit.SECONDS)) {
                    report.putAll(activity.result);
                    SystemClock.sleep(3500);
                } else {
                    report.putString("verdict", "TIMEOUT");
                }
            } catch (InterruptedException error) {
                report.putString("verdict", "INTERRUPTED");
                Thread.currentThread().interrupt();
            } finally {
                runOnMainSync(activity::finishAndRemoveTask);
            }
        }
        finish("PASS".equals(report.getString("verdict")) ?
                Activity.RESULT_OK : Activity.RESULT_CANCELED, report);
    }
}
