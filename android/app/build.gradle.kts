plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "com.nkhook.android"
    compileSdk = 34
    ndkVersion = "26.3.11579264"

    defaultConfig {
        applicationId = "com.nkhook.android"
        minSdk = 24
        targetSdk = 34
        versionCode = 1
        versionName = "0.1.0"

        // BTD5 ships both arm64-v8a and armeabi-v7a, so the launcher is built
        // for both and picks whichever the device runs. The x86/x86_64 emulator
        // builds of the game are different binaries and are not supported.
        //
        // The mod hooks currently carry an address table for arm64-v8a only
        // (see signatures.hpp); on a 32-bit device the game still runs, but mods
        // are reported as unavailable rather than hooked at wrong addresses.
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a")
        }

        externalNativeBuild {
            cmake {
                arguments += "-DANDROID_STL=c++_static"
                cppFlags += "-O2"
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }

    buildFeatures {
        buildConfig = true
    }
    // The default debug signing config is used; AGP creates
    // ~/.android/debug.keystore on first build if it is missing.
}

dependencies {
    // No third-party runtime dependencies: the launcher uses only the
    // framework and our own native modules.
}
