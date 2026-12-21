// SPDX-License-Identifier: AGPL-3.0-or-later
import groovy.json.JsonSlurper
import java.time.LocalDateTime
import java.util.Properties
import java.time.format.DateTimeFormatter

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

// Same version as the firmware, from esp32klokke/version.json.
val versionInfo = JsonSlurper().parse(rootProject.file("../version.json")) as Map<*, *>
val appVersion = versionInfo["version"] as String
// MAJOR.MINOR.PATCH with an optional letter for small changes (0.4.0b).
val versionMatch = Regex("""(\d+)\.(\d+)\.(\d+)([a-z]?)""").matchEntire(appVersion)
    ?: error("version.json: bad version $appVersion")
val (vMajor, vMinor, vPatch) = versionMatch.groupValues.drop(1).take(3).map { it.toInt() }
val vLetter = versionMatch.groupValues[4].let { if (it.isEmpty()) 0 else it[0] - 'a' + 1 }
// The letters run out at z: the next small change needs a new patch number.
if (vLetter == 26) logger.warn("WARNING: version.json is at $appVersion, the last letter: the next version must be a new MAJOR.MINOR.PATCH")
val buildTime: String = LocalDateTime.now().format(DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm"))

// Upload key for Google Play, from android/keystore.properties (not in git).
// Without it, release builds are left unsigned.
val keystoreProps = Properties().apply {
    rootProject.file("keystore.properties").takeIf { it.exists() }?.inputStream()?.use { load(it) }
}

android {
    namespace = "no.roraro.openespwatch"
    compileSdk = 36

    defaultConfig {
        applicationId = "no.roraro.openespwatch"
        // CompanionDeviceService (background presence) needs API 31.
        minSdk = 31
        targetSdk = 36
        versionCode = (vMajor * 10000 + vMinor * 100 + vPatch) * 100 + vLetter
        versionName = appVersion
        buildConfigField("String", "BUILD_TIME", "\"$buildTime\"")
    }

    signingConfigs {
        if (keystoreProps.containsKey("storeFile")) {
            create("release") {
                storeFile = file(keystoreProps.getProperty("storeFile"))
                storePassword = keystoreProps.getProperty("storePassword")
                keyAlias = keystoreProps.getProperty("keyAlias")
                keyPassword = keystoreProps.getProperty("keyPassword")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.findByName("release")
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
        compose = true
        buildConfig = true
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2024.10.01")
    implementation(composeBom)
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.core:core-ktx:1.13.1")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.9.0")
}
