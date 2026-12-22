// The Android head of the C++ port (src/Mdk.Android in C#): the Java activities and the C++
// game, libmain.so, built by the root CMakeLists with SDL inside (third_party/SDL); SDL's Java
// activity comes from the same commit (third_party/SDL/android-project). -PsharedSdl=true uses
// the prebuilt libSDL3.so (third_party/sdl-bin) instead.
//
//   SetupActivity (Java) ─JNI─► src/game, src/formats (libmain.so)
//        └─files─► GameActivity (SDLActivity) ─SDL_main─► Game ─► SDL (libmain.so)
plugins {
    id("com.android.application")
}

// The C++ port's root: CMake, the prebuilt SDL, SDL's Java, the icon.
val repo: File = rootDir.resolve("..").canonicalFile
val generated: File = layout.buildDirectory.dir("generated/mdk").get().asFile
// The prebuilt SDL by ABI: its folders are named by .NET runtime identifier.
val sdlFolders = mapOf("arm64-v8a" to "android-arm64", "x86_64" to "android-x64")

// A store build (-PstoreBuild=true, C#'s -p:StoreBuild=true): no All files access in the
// manifest (stores reject it for a game); the game files are always copied into the app
// (DataSetup). It selects the "store" flavour instead of "standard", so a build makes one APK
// (each flavour builds the whole game for both ABIs).
val storeBuild = (findProperty("storeBuild") as String?)?.toBoolean() == true
val sharedSdl = (findProperty("sharedSdl") as String?)?.toBoolean() == true
// A bench build (-PbenchId=io.github.nemo22.mdk.bench.cpp): its own
// application id beside the real install, the intent extra "options" (the desktop's), and its
// release signed with the debug key so it installs.
val benchId = findProperty("benchId") as String?
// The RetroEng SDK (-PretroengSdk=<unpacked android-arm64 SDK>) draws instead of the port's own
// renderer: SDL is inside its libraries, SDL's Java inside its jar. An SDK has one ABI: -Pabi=x86_64
// for the emulator's.
val retroengSdk = (findProperty("retroengSdk") as String?)?.let { file(it).invariantSeparatorsPath }
val abi = findProperty("abi") as String?
val abis = if (abi != null) setOf(abi) else if (retroengSdk != null) setOf("arm64-v8a") else sdlFolders.keys
// CMake's version in the Android SDK, when not the default.
val cmakeVersion = findProperty("cmakeVersion") as String? ?: "3.22.1"
// Release key (CI: .github/workflows/build.yml): ANDROID_KEYSTORE_FILE (path), ANDROID_KEYSTORE_PASS,
// ANDROID_KEY_ALIAS (default "mdk"). Without them the release APK stays unsigned.
val keystore = System.getenv("ANDROID_KEYSTORE_FILE")?.let { file(it) }

val copySdl by tasks.registering(Sync::class) {
    into(generated.resolve("jniLibs"))
    sdlFolders.filter { sharedSdl }.forEach { (abi, folder) ->
        from(repo.resolve("third_party/sdl-bin/$folder")) {
            include("libSDL3.so")
            into(abi)
        }
    }
}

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
    retroengSdk?.let {
        from(it) {
            include("LICENSE.txt", "THIRD-PARTY-NOTICES.txt")
            into("retroeng")
        }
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
        versionCode = 21
        versionName = "2.0.0"
        ndk { abiFilters += abis }
        buildConfigField("boolean", "BENCH", (benchId != null).toString())
        manifestPlaceholders["label"] = if (benchId != null) "MDK bench C++" else "MDK"
        externalNativeBuild {
            cmake {
                arguments += listOf("-DMDK_BUILD_TESTS=OFF", "-DMDK_STATIC_SDL=${!sharedSdl}")
                // The shader compiler, when not the CMakeLists' default (CI).
                System.getenv("DXC")?.let { arguments += "-DDXC=$it" }
                retroengSdk?.let { arguments += "-DMDK_RETROENG_SDK=$it" }
            }
        }
    }

    flavorDimensions += "distribution"
    productFlavors {
        create(if (storeBuild) "store" else "standard") {
            dimension = "distribution"
            buildConfigField("boolean", "STORE_BUILD", storeBuild.toString())
            buildConfigField("boolean", "SHARED_SDL", sharedSdl.toString())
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
        if (retroengSdk == null) {
            java.srcDir(repo.resolve("third_party/SDL/android-project/app/src/main/java"))
        }
        res.srcDir(generated.resolve("res"))
        jniLibs.srcDir(generated.resolve("jniLibs"))
        assets.srcDir(generated.resolve("assets"))
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    lint { checkReleaseBuilds = false }
}

dependencies {
    retroengSdk?.let { implementation(files("$it/android/retroeng-android.jar")) }
}

tasks.named("preBuild") {
    dependsOn(copySdl, copyIcon, copyLicences)
}
