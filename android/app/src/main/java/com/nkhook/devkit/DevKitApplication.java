package com.nkhook.devkit;

import android.app.Application;
import android.os.Handler;
import android.os.Looper;
import java.io.File;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import org.json.JSONArray;
import org.json.JSONObject;

/** One serial worker and operation state survive Activity rotation. */
public final class DevKitApplication extends Application {
    interface Task { JSONObject run() throws Exception; }
    final ExecutorService worker = Executors.newSingleThreadExecutor();
    final Handler main = new Handler(Looper.getMainLooper());
    final List<String> projects = new ArrayList<>();
    boolean busy;
    boolean assetsReady;
    boolean engineReady;
    boolean failed;
    String status = "Ready to create";
    String log = "NKHook5 DevKit · Android\nImport your game assets to get started.\n";
    String selectedProject = "";
    String lastOutput = "";
    String editorPath = "JSON/test.json";
    String editorDraft = "";
    String newProject = "";
    int editorRevision;
    int selectedFormat;
    int tab;
    JSONArray pendingFiles;
    Runnable observer;

    @Override public void onCreate() {
        super.onCreate();
        selectedProject = getSharedPreferences("workspace", MODE_PRIVATE).getString("project", "");
        editorPath = getSharedPreferences("workspace", MODE_PRIVATE).getString("editorPath", editorPath);
        try {
            NativeDevKit.load();
            engineReady = true;
        } catch (LinkageError error) {
            failed = true;
            status = "Native engine unavailable";
            log += error + "\nInstall an APK matching your device ABI.\n";
        }
        if (engineReady) submit("Loading workspace", () -> {
            WorkspaceFiles.recoverWorkspace(workspace());
            return NativeDevKit.run(workspace(), request("list"));
        });
    }

    File workspace() { return new File(getFilesDir(), "workspace"); }

    static JSONObject request(String action) throws Exception {
        return new JSONObject().put("action", action);
    }

    void nativeTask(String label, JSONObject request) {
        if ("package".equals(request.optString("action"))) lastOutput = "";
        submit(label, () -> {
            JSONObject result = NativeDevKit.run(workspace(), request);
            if (result.optBoolean("ok") && "create".equals(request.optString("action")))
                result.put("activeProject", request.getString("project"));
            return result;
        });
    }

    void submit(String label, Task task) {
        if (busy || !engineReady) return;
        busy = true;
        failed = false;
        status = label + "…";
        appendLog("\n› " + label + "\n");
        notifyObserver();
        worker.execute(() -> {
            JSONObject result;
            JSONObject listing = null;
            try {
                result = task.run();
            } catch (Exception error) {
                result = new JSONObject();
                try {
                    result.put("ok", false).put("message", error.getMessage() == null ? error.toString() : error.getMessage());
                } catch (Exception ignored) { /* JSONObject accepts these values. */ }
            }
            try { listing = NativeDevKit.run(workspace(), request("list")); }
            catch (Exception ignored) { /* Retain previous workspace status on failure. */ }
            final JSONObject completed = result;
            final JSONObject workspaceState = listing;
            main.post(() -> {
                busy = false;
                failed = !completed.optBoolean("ok");
                status = failed ? completed.optString("message", "Operation failed") : label + " complete";
                appendLog(completed.optString("log", "") + (failed ? "Error: " + status : "✓ " + label + " complete") + "\n");
                if (!failed) {
                    if (completed.has("activeProject")) selectedProject = completed.optString("activeProject");
                    if (completed.has("output")) lastOutput = completed.optString("output");
                    if (completed.has("files")) pendingFiles = completed.optJSONArray("files");
                    if (completed.has("content")) {
                        editorDraft = completed.optString("content");
                        editorRevision++;
                    }
                }
                if (workspaceState != null && workspaceState.optBoolean("ok")) {
                    assetsReady = workspaceState.optBoolean("assetsReady");
                    projects.clear();
                    JSONArray names = workspaceState.optJSONArray("projects");
                    if (names != null) for (int i = 0; i < names.length(); i++) projects.add(names.optString(i));
                    if (!projects.contains(selectedProject)) selectedProject = projects.isEmpty() ? "" : projects.get(0);
                }
                persist();
                notifyObserver();
            });
        });
    }

    void persist() {
        getSharedPreferences("workspace", MODE_PRIVATE).edit().putString("project", selectedProject)
                .putString("editorPath", editorPath).apply();
    }

    void appendLog(String text) {
        log += text;
        if (log.length() > 200000) log = "[Older log output trimmed]\n" + log.substring(log.length() - 150000);
    }

    void notifyObserver() { if (observer != null) observer.run(); }
}
