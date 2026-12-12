package com.nkhook.devkit;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.*;
import java.io.*;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.json.JSONObject;

/** Native widgets, no WebView, terminal subprocess, or broad storage access. */
public final class MainActivity extends Activity {
    private static final int BG = Color.rgb(11, 18, 32);
    private static final int CARD = Color.rgb(21, 31, 48);
    private static final int INK = Color.rgb(236, 242, 250);
    private static final int MUTED = Color.rgb(147, 164, 186);
    private static final int ACCENT = Color.rgb(77, 224, 184);
    private static final int GAME_ZIP = 101, MOD_ZIP = 102, EXPORT = 103;
    private static final String[] FORMATS = {"nkh", "jet", "assetbundles", "unpacked"};
    private static final String[] FORMAT_INFO = {
        "Small JSON patches, textures and locale changes. Requires the Windows NKHook5 runtime to load.",
        "Encrypted game-data archive with merged JSON and vanilla assets. Replaces game data; do not redistribute copyrighted assets.",
        "A ZIP containing an encrypted .jet and packages.json. Installing it into a game is a separate, manual step.",
        "A complete project-source ZIP, including Vanilla assets and metadata. Keep private if it contains copyrighted game data."
    };
    private DevKitApplication app;
    private final List<Button> actions = new ArrayList<>();
    private final List<String> displayedProjects = new ArrayList<>();
    private final View[] panels = new View[4];
    private final Button[] tabs = new Button[4];
    private TextView status, assetStatus, activeProject, output, logs, formatInfo;
    private ProgressBar progress;
    private Spinner projectPicker, formatPicker;
    private EditText newName, path, editor;
    private Button export;
    private int editorRevision = -1;
    private String pendingProject = "", pendingOutput = "";

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        app = (DevKitApplication) getApplication();
        if (state != null) {
            pendingProject = state.getString("pendingProject", "");
            pendingOutput = state.getString("pendingOutput", "");
        }
        getWindow().setStatusBarColor(BG);
        getWindow().setNavigationBarColor(BG);
        getWindow().getDecorView().setSystemUiVisibility(0);
        LinearLayout root = column();
        root.setBackgroundColor(BG);
        // Handle Android 15's enforced edge-to-edge without covering navigation.
        root.setOnApplyWindowInsetsListener((view, insets) -> {
            view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                    insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
            return insets;
        });
        setContentView(root);
        LinearLayout header = column();
        header.setPadding(dp(22), dp(20), dp(22), dp(12));
        TextView brand = text("NKHOOK5  /  DEVKIT", 12, ACCENT);
        brand.setLetterSpacing(0.16f);
        brand.setTypeface(null, Typeface.BOLD);
        header.addView(brand);
        header.addView(text("Your modding workspace.", 25, INK));
        header.addView(text("ANDROID  ·  " + Build.SUPPORTED_ABIS[0].toUpperCase(java.util.Locale.ROOT), 11, MUTED));
        root.addView(header);

        LinearLayout stateBar = row();
        stateBar.setPadding(dp(22), dp(2), dp(22), dp(12));
        progress = new ProgressBar(this);
        stateBar.addView(progress, new LinearLayout.LayoutParams(dp(20), dp(20)));
        status = text("Ready", 13, MUTED);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        LinearLayout.LayoutParams statusLayout = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1);
        statusLayout.leftMargin = dp(10);
        stateBar.addView(status, statusLayout);
        root.addView(stateBar);

        FrameLayout content = new FrameLayout(this);
        root.addView(content, new LinearLayout.LayoutParams(-1, 0, 1));
        panels[0] = projectsPanel();
        panels[1] = editorPanel();
        panels[2] = buildPanel();
        panels[3] = logsPanel();
        for (View panel : panels) content.addView(panel, new FrameLayout.LayoutParams(-1, -1));
        LinearLayout navigation = row();
        navigation.setPadding(dp(8), dp(6), dp(8), dp(8));
        String[] names = {"Projects", "Editor", "Build", "Logs"};
        for (int i = 0; i < names.length; i++) {
            final int tab = i;
            Button button = new Button(this);
            button.setText(names[i]);
            button.setTextSize(12);
            button.setAllCaps(false);
            button.setOnClickListener(v -> showTab(tab));
            navigation.addView(button, new LinearLayout.LayoutParams(0, dp(48), 1));
            tabs[i] = button;
        }
        root.addView(navigation);
        render();
        showTab(app.tab);
    }

    @Override protected void onResume() {
        super.onResume();
        app.observer = this::render;
        render();
    }

    @Override protected void onPause() {
        app.observer = null;
        app.persist();
        super.onPause();
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        state.putString("pendingProject", pendingProject);
        state.putString("pendingOutput", pendingOutput);
        super.onSaveInstanceState(state);
    }

    private ScrollView page(LinearLayout body) {
        ScrollView scroll = new ScrollView(this);
        scroll.setFillViewport(true);
        body.setPadding(dp(18), dp(2), dp(18), dp(20));
        scroll.addView(body);
        return scroll;
    }

    private View projectsPanel() {
        LinearLayout body = column();
        LinearLayout assets = card(body, "01  /  SOURCE ASSETS", "Bring your own game data");
        assetStatus = text("No assets imported", 14, ACCENT);
        assets.addView(assetStatus);
        assets.addView(text("Choose an unencrypted ZIP with Assets/ (or assets/) at its root. Files stay in this app’s private workspace.", 14, MUTED));
        action(assets, "Import game-assets ZIP", false, () -> confirm("Replace source assets?",
                "Existing projects are unchanged until you update their Vanilla assets. Import can need several gigabytes of free storage.",
                () -> pickZip(GAME_ZIP)));

        LinearLayout projects = card(body, "02  /  PROJECTS", "Make something new");
        newName = field("Project name", false);
        newName.setText(app.newProject);
        watch(newName, () -> app.newProject = newName.getText().toString());
        projects.addView(newName);
        action(projects, "Create project", true, () -> {
            String name = newName.getText().toString().trim();
            if (!WorkspaceFiles.validProject(name)) {
                message("Use 1–64 letters, numbers, spaces, hyphens or underscores. Start and end without spaces.");
                return;
            }
            run("Creating " + name, "create", name);
        });
        projects.addView(text("CURRENT PROJECT", 11, MUTED));
        projectPicker = new Spinner(this);
        projects.addView(projectPicker, new LinearLayout.LayoutParams(-1, dp(48)));
        projectPicker.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if (position < displayedProjects.size()) app.selectedProject = displayedProjects.get(position);
                renderProjectLabel();
                app.persist();
            }
            @Override public void onNothingSelected(AdapterView<?> parent) {}
        });
        action(projects, "Update Vanilla assets", false, () -> {
            if (!hasProject()) return;
            confirm("Update Vanilla assets?", "This copies the currently imported game assets into " + app.selectedProject + "/Vanilla. Mod files are not replaced.",
                    () -> run("Updating Vanilla", "update", app.selectedProject));
        });
        action(projects, "Import mod-assets ZIP", false, () -> {
            if (!hasProject()) return;
            confirm("Replace Mod assets?", "This replaces all Mod files for " + app.selectedProject + ". Export a project-source package first if you need a backup. ZIP contents should be JSON/, Textures/, Loc/ or Mod/.", () -> {
                pendingProject = app.selectedProject;
                pickZip(MOD_ZIP);
            });
        });
        body.addView(text("No root access. No game injection. Uninstalling the app deletes its private workspace—export your work first.", 12, MUTED));
        return page(body);
    }

    private View editorPanel() {
        LinearLayout body = column();
        LinearLayout panel = card(body, "03  /  JSON EDITOR", "Change the details");
        activeProject = text("Select a project", 14, ACCENT);
        panel.addView(activeProject);
        panel.addView(text("Browse project JSON or enter a path relative to Mod. Open falls back to Vanilla; Save writes to Mod. Use modinfo.json to edit project metadata. Limit: 1 MiB.", 14, MUTED));
        path = field("JSON/path/to/file.json", false);
        path.setText(app.editorPath);
        watch(path, () -> app.editorPath = path.getText().toString());
        panel.addView(path);
        action(panel, "Browse project JSON", false, () -> {
            if (hasProject()) run("Listing JSON files", "files", app.selectedProject);
        });
        action(panel, "Open JSON", false, this::openJson);
        editor = field("Open a document or write new JSON…", true);
        editor.setTypeface(Typeface.MONOSPACE);
        editor.setTextSize(13);
        editor.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(1024 * 1024)});
        editor.setMinHeight(dp(260));
        editor.setGravity(Gravity.TOP | Gravity.START);
        editor.setText(app.editorDraft);
        watch(editor, () -> app.editorDraft = editor.getText().toString());
        panel.addView(editor, new LinearLayout.LayoutParams(-1, dp(300)));
        action(panel, "Validate & save JSON", true, () -> nativeWithPath("Saving JSON", "save"));
        action(panel, "Preview JSON merge in logs", false, () -> {
            if (!hasProject()) return;
            confirm("Preview saved files?", "Merge preview uses the last saved Mod file and its Vanilla counterpart. Unsaved editor changes are not included.", () -> {
                nativeWithPath("Previewing merge", "merge");
                showTab(3);
            });
        });
        return page(body);
    }

    private View buildPanel() {
        LinearLayout body = column();
        LinearLayout panel = card(body, "04  /  PACKAGE", "Ready to ship.");
        panel.addView(text("Packages use the current project selected in Projects. Save editor changes first.", 14, MUTED));
        formatPicker = new Spinner(this);
        formatPicker.setAdapter(new ArrayAdapter<>(this, android.R.layout.simple_spinner_dropdown_item,
                new String[]{"NKHook5  ·  .nkh", "Game archive  ·  .jet", "AssetBundles  ·  .zip", "Project sources  ·  .zip"}));
        panel.addView(formatPicker, new LinearLayout.LayoutParams(-1, dp(52)));
        formatInfo = text("", 14, MUTED);
        panel.addView(formatInfo);
        formatPicker.setSelection(app.selectedFormat);
        formatPicker.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                app.selectedFormat = position;
                formatInfo.setText(FORMAT_INFO[position]);
            }
            @Override public void onNothingSelected(AdapterView<?> parent) {}
        });
        action(panel, "Build package", true, () -> {
            if (!hasProject()) return;
            try {
                app.nativeTask("Building " + FORMATS[app.selectedFormat], request("package", app.selectedProject)
                        .put("format", FORMATS[app.selectedFormat]));
                showTab(3);
            } catch (Exception error) { message(error.toString()); }
        });
        output = text("No package built in this session", 14, ACCENT);
        panel.addView(output);
        export = action(panel, "Export latest package…", false, () -> {
            if (app.lastOutput.isEmpty()) return;
            pendingOutput = app.lastOutput;
            Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT).setType("application/octet-stream")
                    .addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_TITLE, pendingOutput);
            startActivityForResult(intent, EXPORT);
        });
        body.addView(text("An .nkh file needs the Windows NKHook5 loader. This app packages assets; it does not install mods into or modify another Android app.", 13, MUTED));
        return page(body);
    }

    private View logsPanel() {
        LinearLayout body = column();
        LinearLayout panel = card(body, "05  /  OUTPUT", "Every step, in view.");
        panel.addView(text("Native logs appear when an operation finishes. Keep the app open during long imports or builds; Android may stop background processes.", 13, MUTED));
        LinearLayout controls = row();
        panel.addView(controls);
        Button copy = new Button(this);
        copy.setText("Copy log");
        copy.setAllCaps(false);
        copy.setOnClickListener(v -> {
            ((ClipboardManager) getSystemService(CLIPBOARD_SERVICE)).setPrimaryClip(ClipData.newPlainText("DevKit log", app.log));
            Toast.makeText(this, "Log copied", Toast.LENGTH_SHORT).show();
        });
        controls.addView(copy);
        Button clear = new Button(this);
        clear.setText("Clear");
        clear.setAllCaps(false);
        clear.setOnClickListener(v -> { app.log = ""; render(); });
        controls.addView(clear);
        logs = text("", 12, MUTED);
        logs.setTypeface(Typeface.MONOSPACE);
        logs.setTextIsSelectable(true);
        panel.addView(logs);
        return page(body);
    }

    private void openJson() {
        if (!hasProject()) return;
        if (app.editorDraft.isEmpty()) nativeWithPath("Opening JSON", "read");
        else confirm("Replace editor contents?", "Save any unsaved edits before opening another document.",
                () -> nativeWithPath("Opening JSON", "read"));
    }

    private void nativeWithPath(String label, String action) {
        if (!hasProject()) return;
        try {
            JSONObject request = request(action, app.selectedProject).put("path", path.getText().toString().trim());
            if (action.equals("save")) request.put("content", editor.getText().toString());
            app.nativeTask(label, request);
        } catch (Exception error) { message(error.toString()); }
    }

    private JSONObject request(String action, String project) throws Exception {
        return DevKitApplication.request(action).put("project", project);
    }

    private void run(String label, String action, String project) {
        try { app.nativeTask(label, request(action, project)); }
        catch (Exception error) { message(error.toString()); }
    }

    private boolean hasProject() {
        if (!app.projects.contains(app.selectedProject)) { message("Create or select a project in Projects first."); return false; }
        return true;
    }

    private void pickZip(int code) {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
        intent.putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"application/zip", "application/x-zip-compressed", "application/octet-stream"});
        startActivityForResult(intent, code);
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        final Uri uri = data.getData();
        if (requestCode == GAME_ZIP || requestCode == MOD_ZIP) {
            final String project = pendingProject;
            final boolean game = requestCode == GAME_ZIP;
            app.submit(game ? "Importing source assets" : "Importing mod assets", () -> {
                File destination;
                if (game) destination = new File(app.workspace(), "game");
                else {
                    if (!WorkspaceFiles.validProject(project)) throw new IOException("Select a valid project.");
                    destination = WorkspaceFiles.within(app.workspace(), project + "/Mod");
                    if (!new File(destination.getParentFile(), "modinfo.json").isFile()) throw new IOException("Project no longer exists.");
                }
                File parent = destination.getParentFile();
                if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("Cannot create workspace.");
                int count;
                try (InputStream input = getContentResolver().openInputStream(uri)) {
                    if (input == null) throw new IOException("The selected document cannot be opened.");
                    count = WorkspaceFiles.importZip(input, destination, game);
                }
                return new JSONObject().put("ok", true).put("log", "Imported " + count + " files.\n");
            });
        } else if (requestCode == EXPORT) {
            final String name = pendingOutput;
            app.submit("Exporting package", () -> {
                File source = WorkspaceFiles.within(app.workspace(), name);
                if (!source.isFile()) throw new IOException("Build a package before exporting.");
                try (InputStream input = new FileInputStream(source);
                     OutputStream output = getContentResolver().openOutputStream(uri, "wt")) {
                    if (output == null) throw new IOException("The chosen destination is not writable.");
                    WorkspaceFiles.copy(input, output);
                }
                return new JSONObject().put("ok", true).put("log", "Exported " + name + "\n");
            });
        }
    }

    private void render() {
        if (status == null) return;
        status.setText(app.status);
        status.setTextColor(app.failed ? Color.rgb(255, 152, 152) : MUTED);
        progress.setVisibility(app.busy ? View.VISIBLE : View.GONE);
        for (Button button : actions) button.setEnabled(!app.busy && app.engineReady);
        projectPicker.setEnabled(!app.busy);
        formatPicker.setEnabled(!app.busy);
        path.setEnabled(!app.busy);
        editor.setEnabled(!app.busy);
        newName.setEnabled(!app.busy);
        assetStatus.setText(app.assetsReady ? "●  Source assets ready" : "○  No source assets imported");
        if (!displayedProjects.equals(app.projects)) {
            displayedProjects.clear();
            displayedProjects.addAll(app.projects);
            projectPicker.setAdapter(new ArrayAdapter<>(this, android.R.layout.simple_spinner_dropdown_item,
                    displayedProjects.isEmpty() ? Arrays.asList("No projects yet") : new ArrayList<>(displayedProjects)));
        }
        int position = displayedProjects.indexOf(app.selectedProject);
        if (position >= 0 && projectPicker.getSelectedItemPosition() != position) projectPicker.setSelection(position);
        renderProjectLabel();
        output.setText(app.lastOutput.isEmpty() ? "No package built in this session" : "Ready to export: " + app.lastOutput);
        export.setEnabled(!app.busy && !app.lastOutput.isEmpty());
        logs.setText(app.log);
        if (editorRevision != app.editorRevision) {
            editor.setText(app.editorDraft);
            editorRevision = app.editorRevision;
        }
        if (app.pendingFiles != null && !isFinishing()) {
            org.json.JSONArray available = app.pendingFiles;
            app.pendingFiles = null;
            String[] names = new String[available.length()];
            for (int i = 0; i < names.length; i++) names[i] = available.optString(i);
            new AlertDialog.Builder(this).setTitle("Project JSON files")
                    .setItems(names, (dialog, selected) -> {
                        path.setText(names[selected]);
                        showTab(1);
                        openJson();
                    }).setNegativeButton("Cancel", null).show();
        }
    }

    private void renderProjectLabel() {
        if (activeProject != null) activeProject.setText(app.selectedProject.isEmpty() ? "Select a project" : "Editing: " + app.selectedProject);
    }

    private void showTab(int selected) {
        app.tab = selected;
        for (int i = 0; i < panels.length; i++) {
            panels[i].setVisibility(i == selected ? View.VISIBLE : View.GONE);
            tabs[i].setTextColor(i == selected ? ACCENT : MUTED);
            tabs[i].setBackground(shape(i == selected ? CARD : BG, 10));
        }
    }

    private void confirm(String title, String text, Runnable accepted) {
        new AlertDialog.Builder(this).setTitle(title).setMessage(text)
                .setNegativeButton("Cancel", null).setPositiveButton("Continue", (dialog, which) -> accepted.run()).show();
    }

    private void message(String message) {
        new AlertDialog.Builder(this).setTitle("DevKit").setMessage(message).setPositiveButton("OK", null).show();
    }

    private LinearLayout column() { LinearLayout layout = new LinearLayout(this); layout.setOrientation(LinearLayout.VERTICAL); return layout; }
    private LinearLayout row() { LinearLayout layout = new LinearLayout(this); layout.setOrientation(LinearLayout.HORIZONTAL); layout.setGravity(Gravity.CENTER_VERTICAL); return layout; }
    private int dp(int value) { return Math.round(value * getResources().getDisplayMetrics().density); }
    private GradientDrawable shape(int color, int radius) {
        GradientDrawable shape = new GradientDrawable(); shape.setColor(color); shape.setCornerRadius(dp(radius)); return shape;
    }
    private TextView text(String value, int size, int color) {
        TextView view = new TextView(this); view.setText(value); view.setTextSize(size); view.setTextColor(color);
        view.setPadding(0, dp(5), 0, dp(9)); view.setLineSpacing(dp(2), 1); return view;
    }
    private LinearLayout card(LinearLayout body, String eyebrow, String title) {
        LinearLayout panel = column(); panel.setBackground(shape(CARD, 18)); panel.setPadding(dp(18), dp(14), dp(18), dp(16));
        LinearLayout.LayoutParams layout = new LinearLayout.LayoutParams(-1, -2); layout.bottomMargin = dp(16); body.addView(panel, layout);
        TextView category = text(eyebrow, 10, ACCENT); category.setLetterSpacing(0.12f); panel.addView(category);
        panel.addView(text(title, 22, INK)); return panel;
    }
    private EditText field(String hint, boolean multiline) {
        EditText field = new EditText(this); field.setHint(hint); field.setHintTextColor(MUTED); field.setTextColor(INK);
        field.setTextSize(15); field.setPadding(dp(10), dp(12), dp(10), dp(12));
        field.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS |
                (multiline ? InputType.TYPE_TEXT_FLAG_MULTI_LINE : 0));
        field.setSingleLine(!multiline); return field;
    }
    private Button action(LinearLayout panel, String title, boolean primary, Runnable callback) {
        Button button = new Button(this); button.setText(title); button.setAllCaps(false); button.setTextSize(14);
        button.setTextColor(primary ? BG : INK); button.setBackgroundTintList(android.content.res.ColorStateList.valueOf(primary ? ACCENT : Color.rgb(35, 49, 69)));
        button.setOnClickListener(v -> callback.run());
        LinearLayout.LayoutParams layout = new LinearLayout.LayoutParams(-1, -2); layout.topMargin = dp(8); panel.addView(button, layout);
        actions.add(button); return button;
    }
    private void watch(EditText field, Runnable changed) {
        field.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) { changed.run(); }
            @Override public void afterTextChanged(Editable s) {}
        });
    }
}
