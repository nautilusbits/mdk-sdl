// The Android head of the C++ port (src/Mdk.Android in C#): the Java activities and the C++
// game, libmain.so, built by the root CMakeLists with RetroEng and its SDL inside; SDL's Java
// activity comes from the engine's jar.
//
//   SetupActivity (Java) ─JNI─► src/game, src/formats (libmain.so)
//        └─files─► GameActivity (SDLActivity) ─SDL_main─► Game ─► SDL (libmain.so)
plugins {
    id("com.android.application")
}

// The C++ port's root: CMake, the icon.
val repo: File = rootDir.resolve("..").canonicalFile
val generated: File = layout.buildDirectory.dir("generated/mdk").get().asFile

// A store build (-PstoreBuild=true, C#'s -p:StoreBuild=true): no All files access in the
// manifest (stores reject it for a game); the game files are always copied into the app
// (DataSetup). It selects the "store" flavour instead of "standard", so a build makes one APK
// (each flavour builds the whole game).
val storeBuild = (findProperty("storeBuild") as String?)?.toBoolean() == true
// A bench build (-PbenchId=io.github.nemo22.mdk.bench.cpp): its own
// application id beside the real install, the intent extra "options" (the desktop's), and its
// release signed with the debug key so it installs.
val benchId = findProperty("benchId") as String?
// The RetroEng SDK (-PretroengSdk=<unpacked android-arm64 SDK>): the engine, SDL inside its libraries,
// SDL's Java inside its jar. An SDK has one ABI: -Pabi=x86_64 for the emulator's.
val retroengSdk = (findProperty("retroengSdk") as String?)?.let { file(it).invariantSeparatorsPath }
    ?: error("Set -PretroengSdk to an unpacked RetroEng Android SDK")
val abi = findProperty("abi") as String? ?: "arm64-v8a"
// CMake's version in the Android SDK, when not the default.
val cmakeVersion = findProperty("cmakeVersion") as String? ?: "3.22.1"
// Release key: ANDROID_KEYSTORE_FILE (path), ANDROID_KEYSTORE_PASS,
// ANDROID_KEY_ALIAS (default "mdk"). Without them the release APK stays unsigned.
val keystore = System.getenv("ANDROID_KEYSTORE_FILE")?.let { file(it) }

// The launcher icon (tools/gen_icon.py), shared with the desktop.
val copyIcon by tasks.registering(Sync::class) {
    into(generated.resolve("res"))
    from(repo.resolve("assets")) {
        include("icon.png")
        into("drawable")
    }
}

// The SDK's licence and notices go with every program built on it.
val copyLicences by tasks.registering(Sync::class) {
    into(generated.resolve("assets"))
    from(retroengSdk) {
        include("LICENSE.txt", "THIRD-PARTY-NOTICES.txt")
        into("retroeng")
    }

    from(repo.resolve("third_party/astcenc")) {
        include("LICENSE.txt")
        into("astcenc")
    }
}

android {
    namespace = "io.github.nemo22.mdk"
    compileSdk = 36
    ndkVersion = "27.0.12077973"

    defaultConfig {
        applicationId = benchId ?: "io.github.nemo22.mdk"
        minSdk = 26
        targetSdk = 36
        versionCode = 22
        versionName = "2.1.0"
        ndk { abiFilters += abi }
        buildConfigField("boolean", "BENCH", (benchId != null).toString())
        manifestPlaceholders["label"] = if (benchId != null) "MDK bench C++" else "MDK"
        externalNativeBuild {
            cmake {
                arguments += listOf("-DMDK_BUILD_TESTS=OFF", "-DMDK_RETROENG_SDK=$retroengSdk")
                // The shader compiler, when not the CMakeLists' default (CI).
                System.getenv("DXC")?.let { arguments += "-DDXC=$it" }
            }
        }
    }

    flavorDimensions += "distribution"
    productFlavors {
        create(if (storeBuild) "store" else "standard") {
            dimension = "distribution"
            buildConfigField("boolean", "STORE_BUILD", storeBuild.toString())
        }
    }

    buildFeatures { buildConfig = true }

    signingConfigs {
        if (keystore != null) {
            create("release") {
                storeFile = keystore
                storePassword = System.getenv("ANDROID_KEYSTORE_PASS")
                keyAlias = System.getenv("ANDROID_KEY_ALIAS") ?: "mdk"
                keyPassword = storePassword
            }
        }
    }

    buildTypes {
        getByName("release") {
            if (benchId != null) {
                signingConfig = signingConfigs.getByName("debug")
            } else if (keystore != null) {
                signingConfig = signingConfigs.getByName("release")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            version = cmakeVersion
        }
    }

    sourceSets["main"].apply {
        res.srcDir(generated.resolve("res"))
        assets.srcDir(generated.resolve("assets"))
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    lint { checkReleaseBuilds = false }
}

dependencies {
    implementation(files("$retroengSdk/android/retroeng-android.jar"))
}

tasks.named("preBuild") {
    dependsOn(copyIcon, copyLicences)
}
