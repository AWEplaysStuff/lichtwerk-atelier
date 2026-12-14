plugins {
    id("com.android.application")
}

android {
    namespace = "de.lichtwerk.atelier"
    compileSdk = 36

    defaultConfig {
        applicationId = "de.lichtwerk.atelier"
        minSdk = 33          // P010 decode and encode, ImageDecoder for DNG
        targetSdk = 36
        versionCode = 7
        versionName = "1.6"
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName("debug")
        }
    }

    androidResources {
        noCompress += listOf("bin")  // tables are read straight from the APK
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
