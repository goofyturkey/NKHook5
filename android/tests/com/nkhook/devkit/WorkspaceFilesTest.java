package com.nkhook.devkit;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

public final class WorkspaceFilesTest {
    private static byte[] zip(String path, String content) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (ZipOutputStream zip = new ZipOutputStream(bytes)) {
            zip.putNextEntry(new ZipEntry(path));
            zip.write(content.getBytes(StandardCharsets.UTF_8));
            zip.closeEntry();
        }
        return bytes.toByteArray();
    }

    private static void require(boolean condition, String description) {
        if (!condition) throw new AssertionError(description);
    }

    public static void main(String[] args) throws Exception {
        File workspace = Files.createTempDirectory("devkit-android-files-").toFile();
        try {
            require(WorkspaceFiles.validProject("Example mod-1"), "Valid project rejected");
            for (String name : new String[]{"", ".", "..", "../outside", "name/child", " name", "name "})
                require(!WorkspaceFiles.validProject(name), "Unsafe project accepted: " + name);
            File game = new File(workspace, "game");
            WorkspaceFiles.importZip(new ByteArrayInputStream(zip("Assets/JSON/test.json", "{\"value\":1}")), game, true);
            File json = new File(game, "Assets/JSON/test.json");
            require(json.isFile(), "Missing imported JSON");
            for (String path : new String[]{"Assets/../../escape.json", "/absolute.json", "Assets/..\\escape.json", "Assets/C:/escape.json", "not-assets/file"}) {
                try {
                    WorkspaceFiles.importZip(new ByteArrayInputStream(zip(path, "bad")), game, true);
                    throw new AssertionError("Unsafe ZIP accepted: " + path);
                } catch (IOException expected) {
                    require(json.isFile(), "Failed import replaced existing source assets");
                }
            }
            WorkspaceFiles.importZip(new ByteArrayInputStream(zip("assets/JSON/lower.json", "{}")), game, true);
            require(new File(game, "Assets/JSON/lower.json").isFile(), "Android assets/ root not normalized");
            require(!json.exists(), "Old source files were not replaced");
            File backup = new File(workspace, ".game-backup");
            require(game.renameTo(backup), "Could not simulate interrupted swap");
            WorkspaceFiles.recoverWorkspace(workspace);
            require(new File(game, "Assets/JSON/lower.json").isFile(), "Interrupted import was not recovered");
            File mod = new File(workspace, "Example/Mod");
            require(mod.getParentFile().mkdirs(), "Cannot create project fixture");
            WorkspaceFiles.importZip(new ByteArrayInputStream(zip("Mod/JSON/edit.json", "{}")), mod, false);
            require(new File(mod, "JSON/edit.json").isFile(), "Mod/ wrapper not removed");
            ByteArrayOutputStream copied = new ByteArrayOutputStream();
            require(WorkspaceFiles.copy(new ByteArrayInputStream(new byte[]{1, 2, 3}), copied) == 3, "Export copy failed");
            require(copied.toByteArray().length == 3, "Export data length mismatch");
            System.out.println("Android workspace/import/export tests passed");
        } finally {
            WorkspaceFiles.removeTree(workspace);
        }
    }
}
