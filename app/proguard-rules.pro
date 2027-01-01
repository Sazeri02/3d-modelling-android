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

# The extended icon artifact ships thousands of generated vector getters.
# Keep every class and member outside that package. Only trim unreachable
# icons, without obfuscating application names or optimizing method bodies.
-dontobfuscate
-dontoptimize
-keep class !androidx.compose.material.icons.**,** { *; }
