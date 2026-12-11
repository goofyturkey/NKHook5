// Google hosts a read-through mirror of Maven Central. Shared CI runners get
// rate-limited hard by repo.maven.apache.org (HTTP 429 for minutes at a time,
// which wastes a whole build), so try the mirror first and keep the canonical
// repository as the fallback.
pluginManagement {
    repositories {
        google()
        maven("https://maven-central.storage-download.googleapis.com/maven2/")
        mavenCentral()
        gradlePluginPortal()
    }
}

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        maven("https://maven-central.storage-download.googleapis.com/maven2/")
        mavenCentral()
    }
}

rootProject.name = "NKHook5Android"
include(":app")
