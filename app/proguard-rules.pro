# Preserve JNI bridge class and all native entry points
-keep class com.sazeri.thumbmesh.core.NativeEngine {
    native <methods>;
    *;
}
-keepclasseswithmembernames,includedescriptorclasses class * {
    native <methods>;
}
# Preserve JSON/native DTOs and enums used across engine boundaries
-keep class com.sazeri.thumbmesh.core.** { *; }
