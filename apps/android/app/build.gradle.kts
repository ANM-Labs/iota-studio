import java.util.Properties

plugins {
  alias(libs.plugins.android.application)
  alias(libs.plugins.compose.compiler)
}

val localProps = Properties().apply {
  val f = rootProject.file("local.properties")
  if (f.isFile) {
    f.inputStream().use { load(it) }
  }
}

fun resolveSigningProp(name: String): String? =
  System.getenv(name)?.takeIf { it.isNotBlank() }
    ?: localProps.getProperty(name)?.takeIf { it.isNotBlank() }

val abiList = (findProperty("IOTA_ABIS") as? String)
  ?.split(",")
  ?.map { it.trim() }
  ?.filter { it.isNotEmpty() }
  ?: listOf("arm64-v8a", "x86_64")

val resolvedVersionCode = (findProperty("IOTA_VERSION_CODE") as? String)?.toIntOrNull() ?: 1
val resolvedVersionName = (findProperty("IOTA_VERSION_NAME") as? String)?.takeIf { it.isNotBlank() } ?: "0.1.0-alpha"

android {
  namespace = "dev.vorlie.iotastudio"
  compileSdk = 36
  ndkVersion = "27.2.12479018"

  defaultConfig {
    applicationId = "dev.vorlie.iotastudio"
    minSdk = 26
    targetSdk = 35
    versionCode = resolvedVersionCode
    versionName = resolvedVersionName

    ndk {
      abiFilters += abiList
    }

    externalNativeBuild {
      cmake {
        arguments += listOf(
          "-DANDROID_STL=c++_shared",
          "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
          "-DFETCHCONTENT_QUIET=OFF"
        )
      }
    }
  }

  externalNativeBuild {
    cmake {
      path = file("src/main/cpp/CMakeLists.txt")
      version = "3.24.0+"
    }
  }

  sourceSets {
    getByName("main") {
      assets.srcDirs(file("../../../assets/templates"))
    }
  }

  signingConfigs {
    val storePath = resolveSigningProp("IOTA_STORE_FILE")
    val storePass = resolveSigningProp("IOTA_STORE_PASSWORD")
    val keyAliasName = resolveSigningProp("IOTA_KEY_ALIAS")
    val keyPass = resolveSigningProp("IOTA_KEY_PASSWORD")
    if (storePath != null && storePass != null && keyAliasName != null && keyPass != null) {
      val storeFileObj = file(storePath)
      if (storeFileObj.isFile) {
        create("release") {
          storeFile = storeFileObj
          storePassword = storePass
          keyAlias = keyAliasName
          keyPassword = keyPass
        }
      }
    }
  }

  buildTypes {
    release {
      isMinifyEnabled = true
      isShrinkResources = true
      proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
      signingConfigs.findByName("release")?.let { signingConfig = it }
    }
  }

  compileOptions {
    sourceCompatibility = JavaVersion.VERSION_17
    targetCompatibility = JavaVersion.VERSION_17
  }

  buildFeatures {
    compose = true
    aidl = false
    buildConfig = false
    shaders = false
  }

  packaging {
    resources {
      excludes += "/META-INF/{AL2.0,LGPL2.1}"
    }
  }
}

kotlin {
  jvmToolchain(17)
}

dependencies {
  val composeBom = platform(libs.androidx.compose.bom)
  implementation(composeBom)

  implementation(libs.androidx.core.ktx)
  implementation(libs.androidx.lifecycle.runtime.ktx)
  implementation(libs.androidx.activity.compose)
  implementation(libs.androidx.lifecycle.runtime.compose)

  implementation(libs.androidx.compose.ui)
  implementation(libs.androidx.compose.ui.tooling.preview)
  implementation(libs.androidx.compose.material3)
  debugImplementation(libs.androidx.compose.ui.tooling)
}
