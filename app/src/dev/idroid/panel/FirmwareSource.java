// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.content.Context;
import java.net.URI;
import java.net.URISyntaxException;

/** Source preference, independent of partial downloads and installed firmware. */
final class FirmwareSource {
    enum Kind { OVERSEAS, DOMESTIC, LOCAL }
    private static final String PREFS = "firmware-source";

    private static String preferences(Context c) {
        Device device = Device.current(c);
        return device == Device.PHONE ? PREFS : PREFS + "-" + device.model;
    }

    static Kind selected(Context c) {
        try { return Kind.valueOf(c.getSharedPreferences(preferences(c), 0).getString("kind", Kind.OVERSEAS.name())); }
        catch (IllegalArgumentException e) { return Kind.OVERSEAS; }
    }

    static void select(Context c, Kind kind) {
        c.getSharedPreferences(preferences(c), 0).edit().putString("kind", kind.name()).apply();
    }

    static String customUrl(Context c) {
        return c.getSharedPreferences(preferences(c), 0).getString("custom-url", "");
    }

    static void saveUrl(Context c, String url) {
        c.getSharedPreferences(preferences(c), 0).edit().putString("custom-url", validate(url)).apply();
    }

    static String downloadUrl(Context c) {
        return selected(c) == Kind.DOMESTIC ? customUrl(c) : Device.current(c).ipswUrl;
    }

    static String validate(String value) {
        String url = value.trim();
        if (url.length() > 4096) throw new IllegalArgumentException("URL too long");
        try {
            URI uri = new URI(url);
            if (!"https".equalsIgnoreCase(uri.getScheme()) || uri.getHost() == null
                    || uri.getRawUserInfo() != null || uri.getRawFragment() != null)
                throw new IllegalArgumentException("Use an HTTPS download URL");
            return uri.toASCIIString();
        } catch (URISyntaxException e) {
            throw new IllegalArgumentException("Invalid download URL", e);
        }
    }
}
