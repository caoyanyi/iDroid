// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** Keeps a delayed provider from replacing newer location data. Contains no coordinates. */
final class LocationFixOrder {
    private long latest = -1;
    private float accuracy = Float.POSITIVE_INFINITY;

    boolean accept(long elapsedNanos, float meters) {
        if (elapsedNanos <= 0 || !Float.isFinite(meters) || meters <= 0) return false;
        if (elapsedNanos < latest || (elapsedNanos == latest && meters >= accuracy)) return false;
        latest = elapsedNanos;
        accuracy = meters;
        return true;
    }
}
