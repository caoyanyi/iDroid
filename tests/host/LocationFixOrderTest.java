// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

public final class LocationFixOrderTest {
    private static void check(boolean ok, String label) { if (!ok) throw new AssertionError(label); }
    public static void main(String[] args) {
        LocationFixOrder order = new LocationFixOrder();
        check(order.accept(1000, 25), "first available fix");
        check(!order.accept(900, 5), "late provider cannot replace a newer fix");
        check(!order.accept(1000, 50), "equal-time coarse fix cannot replace precise data");
        check(order.accept(1000, 5), "equal-time improved accuracy is useful");
        check(!order.accept(1000, 5), "duplicate data is not republished");
        check(order.accept(1100, 70), "newer approximate fix is still newer");
        check(!order.accept(0, 5), "missing monotonic timestamp is not made fresh");
        check(!order.accept(1200, Float.NaN), "invalid accuracy is rejected");
        check(!order.accept(1200, Float.POSITIVE_INFINITY), "infinite accuracy is rejected");
        check(order.accept(1200, 10), "invalid updates did not advance the timestamp");
        System.out.println("LocationFixOrderTest passed");
    }
}
