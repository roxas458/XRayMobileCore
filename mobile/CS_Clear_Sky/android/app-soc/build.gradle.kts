plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// Separate app for testing Shadow of Chernobyl data on the same engine as
// the Clear Sky port (android/app), without touching that app's package,
// files directory or saved state. Same native engine, same SDL2 glue,
// different applicationId -- see android/prepare.sh for the module
// parameter that fills jniLibs/java for whichever module you point it at.
android {
    namespace = "app.stalker.shadowofchernobyl"
    compileSdk = 35

    defaultConfig {
        applicationId = "app.stalker.shadowofchernobyl"

        minSdk = 28
        targetSdk = 34

        versionCode = 3
        versionName = "1.0006.002 OBT"

        ndk {
            abiFilters += "arm64-v8a"
        }
    }

    sourceSets["main"].jniLibs.srcDirs("src/main/jniLibs")
    val startupAssets = layout.buildDirectory.dir("generated/startupAssets")
    sourceSets["main"].assets.srcDir(startupAssets)
    val stageStartupAssets = tasks.register<Sync>("stageStartupAssets") {
        from("../../res/fsgame_soc.ltx") {
            into("startup")
            // The engine and APK verification expect the runtime name fsgame.ltx.
            rename { "fsgame.ltx" }
        }
        from("../../res/gamedata/shaders/gl") {
            into("startup/shaders/gl")
        }
        from("../../res/gamedata/shaders/gl_r1") {
            into("startup/shaders/gl_r1")
        }
        into(startupAssets)
    }
    tasks.named("preBuild").configure { dependsOn(stageStartupAssets) }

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
}
