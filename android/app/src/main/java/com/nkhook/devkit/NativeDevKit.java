package com.nkhook.devkit;

import java.io.File;
import java.nio.charset.StandardCharsets;
import org.json.JSONObject;

final class NativeDevKit {
    private NativeDevKit() {}

    static void load() {
        System.loadLibrary("DevKit");
    }

    private static native byte[] execute(byte[] workspace, byte[] request);

    static JSONObject run(File workspace, JSONObject request) throws Exception {
        byte[] reply = execute(workspace.getAbsolutePath().getBytes(StandardCharsets.UTF_8),
                request.toString().getBytes(StandardCharsets.UTF_8));
        if (reply == null) throw new IllegalStateException("The native engine returned no response.");
        return new JSONObject(new String(reply, StandardCharsets.UTF_8));
    }
}
