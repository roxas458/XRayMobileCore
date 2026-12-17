pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}

rootProject.name = "OpenXRay"
include(":app")

// Separate test app for Shadow of Chernobyl data (soc-support branch): same
// engine and SDL2 glue as :app, its own package so it never touches the
// Clear Sky app's files or saved state. See android/app-soc/build.gradle.kts.
include(":app-soc")

// Oblivion Lost Remake 3.1.5 (SoC data + OLR scripts), same engine; own package.
include(":app-olr")
