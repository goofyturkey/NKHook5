package com.nkhook.devkit;

import java.io.*;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** Pure Java file operations: never convert a content URI to a filesystem path. */
final class WorkspaceFiles {
    private static final long MAX_TOTAL = 2L * 1024 * 1024 * 1024;
    private static final long MAX_FILE = 512L * 1024 * 1024;
    private static final int MAX_ENTRIES = 50000;
    private WorkspaceFiles() {}

    static boolean validProject(String name) {
        return name != null && name.matches("[A-Za-z0-9_-](?:[A-Za-z0-9 _-]{0,62}[A-Za-z0-9_-])?");
    }

    static File within(File root, String relative) throws IOException {
        if (relative.isEmpty() || relative.startsWith("/") || relative.contains("\\") || relative.contains(":"))
            throw new IOException("Invalid archive path: " + relative);
        for (String part : relative.split("/"))
            if (part.equals("..") || part.equals(".")) throw new IOException("Parent paths are not allowed.");
        File result = new File(root, relative).getCanonicalFile();
        if (!result.getPath().startsWith(root.getCanonicalPath() + File.separator))
            throw new IOException("The file would leave its destination directory.");
        return result;
    }

    static long copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[65536];
        long total = 0;
        int count;
        while ((count = in.read(buffer)) != -1) {
            total += count;
            if (total > MAX_TOTAL) throw new IOException("The file exceeds the 2 GiB limit.");
            out.write(buffer, 0, count);
        }
        return total;
    }

    static void removeTree(File file) throws IOException {
        if (!file.exists()) return;
        if (file.isDirectory()) {
            File[] children = file.listFiles();
            if (children == null) throw new IOException("Cannot read " + file.getName());
            for (File child : children) removeTree(child);
        }
        if (!file.delete()) throw new IOException("Cannot remove " + file.getName());
    }

    static void recoverWorkspace(File workspace) throws IOException {
        if (!workspace.isDirectory() && !workspace.mkdirs()) throw new IOException("Cannot create workspace.");
        recoverImport(new File(workspace, "game"));
        File[] projects = workspace.listFiles();
        if (projects != null) for (File project : projects)
            if (project.isDirectory() && validProject(project.getName()) && new File(project, "modinfo.json").isFile())
                recoverImport(new File(project, "Mod"));
    }

    private static void recoverImport(File destination) throws IOException {
        File backup = new File(destination.getParentFile(), "." + destination.getName() + "-backup");
        if (!destination.exists() && backup.exists() && !backup.renameTo(destination))
            throw new IOException("Could not restore the previous import.");
        removeTree(new File(destination.getParentFile(), "." + destination.getName() + "-import"));
        removeTree(backup);
    }

    /** Stage the complete import before replacing the previous directory. */
    static int importZip(InputStream input, File destination, boolean gameAssets) throws IOException {
        File stage = new File(destination.getParentFile(), "." + destination.getName() + "-import");
        File backup = new File(destination.getParentFile(), "." + destination.getName() + "-backup");
        // Recover an interrupted swap before starting a new import.
        recoverImport(destination);
        if (!stage.mkdirs()) throw new IOException("Cannot create import staging directory.");
        int files = 0;
        long total = 0;
        try {
            try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(input))) {
                ZipEntry entry;
                int entries = 0;
                byte[] buffer = new byte[65536];
                while ((entry = zip.getNextEntry()) != null) {
                    if (++entries > MAX_ENTRIES) throw new IOException("ZIP contains too many entries.");
                    String name = entry.getName();
                    // Validate original paths too, before stripping known roots.
                    within(stage, name);
                    if (entry.isDirectory() && zip.read() != -1)
                        throw new IOException("ZIP directory entries must not contain file data.");
                    if (gameAssets) {
                        if (name.equals("Assets/") || name.equals("assets/")) continue;
                        if (name.startsWith("Assets/")) name = name.substring(7);
                        else if (name.startsWith("assets/")) name = name.substring(7);
                        else throw new IOException("Game ZIP must contain Assets/ or assets/ at its root.");
                        name = "Assets/" + name;
                    } else {
                        if (name.equals("Mod/")) continue;
                        if (name.startsWith("Mod/")) name = name.substring(4);
                    }
                    File target = within(stage, name);
                    if (entry.isDirectory()) {
                        if (!target.isDirectory() && !target.mkdirs()) throw new IOException("Cannot create ZIP directory.");
                        continue;
                    }
                    if (entry.getSize() > MAX_FILE) throw new IOException("A ZIP entry exceeds 512 MiB.");
                    File parent = target.getParentFile();
                    if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("Cannot create ZIP directory.");
                    long written = 0;
                    try (OutputStream output = new BufferedOutputStream(new FileOutputStream(target))) {
                        int count;
                        while ((count = zip.read(buffer)) != -1) {
                            written += count;
                            total += count;
                            if (written > MAX_FILE || total > MAX_TOTAL)
                                throw new IOException("ZIP exceeds the import size limits.");
                            output.write(buffer, 0, count);
                        }
                    }
                    files++;
                }
            }
            if (files == 0) throw new IOException("No files were found. Choose an unencrypted ZIP archive.");
            if (destination.exists() && !destination.renameTo(backup))
                throw new IOException("Cannot preserve the previous import.");
            if (!stage.renameTo(destination)) {
                if (backup.exists() && !backup.renameTo(destination))
                    throw new IOException("Import swap failed. Previous files remain in " + backup.getName());
                throw new IOException("Could not finish the import.");
            }
            removeTree(backup);
            return files;
        } finally {
            removeTree(stage);
        }
    }
}
