# Keep JNI entry points and native method signatures intact under R8.
-keepclasseswithmembernames,includedescriptorclasses class * {
    native <methods>;
}

-keep class dev.vorlie.iotastudio.IotaNative {
    *;
}
