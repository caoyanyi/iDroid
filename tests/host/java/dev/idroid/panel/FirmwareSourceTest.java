// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.IOException;
import java.net.HttpURLConnection;
import java.net.URL;

/** Source input and partial-response validation, without downloading firmware. */
public final class FirmwareSourceTest {
    private static final class Response extends HttpURLConnection {
        String range = "bytes 0-63/11435790353", encoding;
        long length = 64;
        Response() throws Exception { super(new URL("https://mirror.example/firmware.ipsw")); }
        public String getHeaderField(String name) { return name.equals("Content-Range") ? range : null; }
        public java.util.Map<String, java.util.List<String>> getHeaderFields() {
            return java.util.Collections.singletonMap("Content-Range", java.util.Collections.singletonList(range));
        }
        public long getContentLengthLong() { return length; }
        public String getContentEncoding() { return encoding; }
        public void connect() { }
        public void disconnect() { }
        public boolean usingProxy() { return false; }
    }

    private static void badUrl(String url) {
        try { FirmwareSource.validate(url); throw new AssertionError("accepted " + url); }
        catch (IllegalArgumentException expected) { }
    }

    private static void badRange(Response r) throws Exception {
        try { FirmwareDownload.validateRange(r, 0, 63, 11435790353L); throw new AssertionError("accepted bad response"); }
        catch (IOException expected) { }
    }

    public static void main(String[] args) throws Exception {
        if (!FirmwareSource.validate(" https://mirror.example/f?id=1&token=abc ")
                .equals("https://mirror.example/f?id=1&token=abc")) throw new AssertionError("valid URL");
        for (String url : new String[]{"", "file:///tmp/fw.ipsw", "http://mirror.example/fw.ipsw",
                "https://user:pass@mirror.example/fw.ipsw", "https://mirror.example/#fragment",
                "https:///fw.ipsw", "https://mirror.example/a b.ipsw"}) badUrl(url);
        Response r = new Response();
        FirmwareDownload.validateRange(r, 0, 63, 11435790353L);
        r.range = "bytes 11435724817-11435790352/11435790353";
        r.length = 65536;
        FirmwareDownload.validateRange(r, -65536, -1, 11435790353L);
        r.range = null; badRange(r);
        r.range = "bytes 1-64/11435790353"; r.length = 64; badRange(r);
        r.range = "bytes 0-63/1000"; badRange(r);
        r.range = "bytes 0-63/11435790353"; r.length = 65; badRange(r);
        r.length = 64; r.encoding = "gzip"; badRange(r);
        r.encoding = "identity"; FirmwareDownload.validateRange(r, 0, 63, 11435790353L);
        r.length = -1; FirmwareDownload.validateRange(r, 0, 63, 11435790353L);
        System.out.println("done: firmware URLs, suffix ranges, offsets, file size, length and encoding");
    }
}
