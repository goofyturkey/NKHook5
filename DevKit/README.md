# NKHook5 Mod Dev Kit (MDK)
This folder contains all of the files you need to get started, or even port over your existing mod, to NKHook5.

# Graphical interface
Starting `devkit.exe` without any arguments (or with `--gui`) opens a graphical frontend instead of the console:

- The **Mod** dropdown lists every folder in the current directory that contains a `modinfo.json` file. **Refresh** rescans the directory.
- The action buttons run the same features as the command line: *Setup*, *Create Mod*, *Update Mod*, *Test Merge*, *Package*, *Split Sprites* and *Launch Game*.
- Questions a feature asks (the game path during setup, the package format, ...) pop up as dialogs instead of console prompts.
- All output is shown in the log pane at the bottom of the window.

The command line interface stays available: any flag-based invocation (for example `devkit.exe --package <mod-name>`) behaves exactly as before.

# Android
`DevKit/android/` contains an Android app (arm64-v8a + armeabi-v7a) with the
same graphical frontend: the mod picker with **Refresh**, the action buttons
(*Setup*, *Create Mod*, *Update Mod*, *Test Merge*, *Package*,
*Split Sprites*), the prompt dialogs and the monospace log pane — all driven
by the same shared C++ feature core over JNI (`libdevkit.so`). *Launch Game*
is not available because it launches a Windows process; everything else works
the same way.

The app keeps its working directory in the app's own files folder
(`getExternalFilesDir`), where it stores settings, projects and mod
workspaces. CI builds both ABIs into an APK artifact via the
`DevKit Android build` workflow.

# Getting started
To ensure these tools work properly, make sure you have the following installed:

1. Python 3
2. Visual Studio Code
3. NKHook5 (in your game's folder)

# Setting up the MDK
To setup the NKH5 MDK, simply open this folder in Command Prompt, and run the following command:
```
devkit.exe --setup
```
This will ask you a few questions and then close. It will create an "mdkconf.json" file, which holds the responses you gave.

# Creating a mod
To create a new mod, run the following command:
```
devkit.exe --create-mod <mod-name>
```
Replace `<mod-name>` with the name of your mod. This will create a new mod workspace containing the
vanilla assets inside of the "Vanilla" folder. It will also create a "Mod" folder which will hold all of
your mod's assets. You will notice it comes with a "modinfo.json" file, which holds the name, version, description, author(s),
and any other information about your mod. Place your custom assets here.

# Testing your mod
To test your mod, run the following command:
```
devkit.exe --run-mod <mod-name>
```
This will launch your configured game (Bloons TD 5 or Bloons Monkey City) with the specified mod loaded.

# Packaging your mod
To create a mod package to distribute your mod, run the following command:
```
devkit.exe --package <mod-name>
```
This will calculate the difference between your modded json documents (and other files), generate new stripped json
documents with only the changed fields, and then put all necessary files into a `.zip` file. You can then share the .zip
file with anyone who has NKHook5. They simply place it into the "mods" folder, and launch the game.

# Updating your mod
To update your mod, simply run the following command:
```
devkit.exe --update <mod-name>
```
This will take the dump that was last made and update the mod to have that for the Vanilla resources instead.