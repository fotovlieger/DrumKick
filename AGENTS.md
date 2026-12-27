# DrumKick code style

- C++ formatting follows `.clang-format`.
- Use 1TBS brace placement: opening braces stay on the same line as function, control-flow, class/struct, namespace, and lambda headers.
- Put every `else`, `else if`, and `catch` on a new line after the preceding closing brace.
- Braceless `else` also goes on its own line.
- Prefer empty blocks as `{}`.
- Do not add comments unless asked.

## Build

- Only build the debug APK (`./gradlew assembleDebug`); do not build the release APK unless explicitly asked.
- Use the environment's provided Java, Android SDK and `adb`; do not look for local JDK/SDK copies in `/tmp` or inspect `/usr/local/bin` internals.
- Bump the version string shown on screen (`JUCE_APPLICATION_VERSION_STRING` in `CMakeLists.txt`, `Source/Main.cpp` fallback, and `android/app/CMakeLists.txt`, plus `versionCode` and `versionName` in `android/app/build.gradle`) on every modified build.
- After building a new version, install it on the tablet and start the app on the target.

## Tablet (wireless ADB)

- IP: `192.168.0.5`
- Connect port: `33541`
- Pairing: port `43831`, code `012184`
