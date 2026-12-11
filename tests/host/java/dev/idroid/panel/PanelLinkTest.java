// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.DataInputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

/** A restarting compositor and stalled input peer, without Android or firmware. */
public final class PanelLinkTest {
    private static final class Listener implements PanelLink.Listener {
        final LinkedBlockingQueue<Boolean> connections = new LinkedBlockingQueue<>();
        final LinkedBlockingQueue<Boolean> powers = new LinkedBlockingQueue<>();
        public void onFrame(int width, int height, ByteBuffer pixels) { }
        public void onPower(boolean on) { powers.offer(on); }
        public void onRefreshRate(int hz) { }
        public void onConnection(PanelLink source, boolean connected) { connections.offer(connected); }
    }

    private static void check(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }

    private static boolean event(LinkedBlockingQueue<Boolean> queue) throws Exception {
        Boolean value = queue.poll(5, TimeUnit.SECONDS);
        if (value == null) throw new AssertionError("timed out waiting for link event");
        return value;
    }

    private static void power(Socket s) throws Exception {
        OutputStream out = s.getOutputStream();
        out.write(ByteBuffer.allocate(16).order(ByteOrder.LITTLE_ENDIAN)
                .putInt(0x57504449).putInt(1).putInt(60).putInt(0).array());
        out.flush();
    }

    public static void main(String[] args) throws Exception {
        Listener listener = new Listener();
        PanelLink link = new PanelLink(listener);
        try (ServerSocket server = new ServerSocket(PanelLink.PORT, 4, InetAddress.getByName("127.0.0.1"))) {
            server.setSoTimeout(5000);
            link.start();
            try (Socket first = server.accept()) {
                check(event(listener.connections), "first connection");
                power(first);
                check(event(listener.powers), "first frame stream");
                link.touch(123, 0, PanelLink.DOWN, 0, 0.5f);
                first.setSoTimeout(5000);
                byte[] packets = new byte[40];
                new DataInputStream(first.getInputStream()).readFully(packets);
                ByteBuffer b = ByteBuffer.wrap(packets).order(ByteOrder.LITTLE_ENDIAN);
                check(b.getInt() == 0x4d544449 && b.getLong() == 123, "touch timestamp");
                b.position(20);
                check(b.getInt() == 0x43544449 && b.getInt() == 0 && b.getInt() == PanelLink.DOWN, "touch packet");
                first.setSoLinger(true, 0);  // compositor dies, including a blocked readFully
            }
            check(!event(listener.connections), "disconnect after compositor exit");
            try (Socket second = server.accept()) {
                check(event(listener.connections), "reconnect after compositor restart");
                power(second);
                check(event(listener.powers), "picture resumes after restart");
                java.lang.reflect.Field socketField = PanelLink.class.getDeclaredField("socket");
                socketField.setAccessible(true);
                Socket client = (Socket) socketField.get(link);
                client.setSendBufferSize(1024);
                // The compositor stops reading touches. A burst must cancel the connection,
                // rather than retaining an unlimited input backlog or a lost finger-UP.
                for (int i = 0; i < 100000 && !client.isClosed(); ++i)
                    link.touch(i + 1, 0, PanelLink.MOVE, 0.5f, 0.5f);
                check(client.isClosed(), "stalled peer disconnected on input overflow");
                check(!event(listener.connections), "reader woke after overflow");
            }
        } finally {
            link.stop();
        }
        Thread.sleep(100);
        for (Thread t : Thread.getAllStackTraces().keySet()) {
            if (t.getName().startsWith("panel-link-")) {
                t.join(2500);
                check(!t.isAlive(), "link thread stopped: " + t.getName());
            }
        }
        // Stopping before start is also safe during an early Activity replacement.
        new PanelLink(listener).stop();
        System.out.println("done: panel restart, input backpressure and stop");
    }
}
