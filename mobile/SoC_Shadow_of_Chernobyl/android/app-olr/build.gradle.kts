plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// Separate app for testing Oblivion Lost Remake data on the same engine as
// the Clear Sky port (android/app), without touching that app's package,
// files directory or saved state. Same native engine, same SDL2 glue,
// different applicationId -- see android/prepare.sh for the module
// parameter that fills jniLibs/java for whichever module you point it at.
android {
    namespace = "app.stalker.oblivionlost"
    compileSdk = 35

    defaultConfig {
        applicationId = "app.stalker.oblivionlost"

        minSdk = 28
        targetSdk = 34

        // Версия мода и номер патча порта: 3.1.6 -- Oblivion Lost Remake, дальше -- как у ТЧ (app-soc).
        versionCode = 4
        versionName = "3.1.6.002.15 OBT"

        ndk {
            abiFilters += (project.findProperty("abi") as String?) ?: "arm64-v8a"
        }
    }

    sourceSets["main"].jniLibs.srcDirs("src/main/jniLibs", "libs-native")

    buildTypes {
        release {
            isMinifyEnabled = false
            isDebuggable = true
            signingConfig = signingConfigs.getByName("debug")
        }
    }

    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }
}

dependencies {
    implementation("androidx.core:core-ktx:1.13.1")
    // Установка модов из zip/7z/rar/rar5 (ModInstaller.kt): 7-Zip-JBinding -- jar в libs, .so в libs-native (сборка без сети).
    implementation(fileTree(mapOf("dir" to "libs", "include" to listOf("*.jar"))))
}
