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
- Never install the Android SDK, JDK or Gradle locally (including under `/tmp`); use the remote/provided Android build environment.
- Bump the version string shown on screen (`JUCE_APPLICATION_VERSION_STRING` in `CMakeLists.txt`, `Source/Main.cpp` fallback, and `android/app/CMakeLists.txt`, plus `versionCode` and `versionName` in `android/app/build.gradle`) on every modified build.
- After building a new version, install it on the tablet and start the app on the target.
- Do not run remote screenshot or interaction tests if the implementation is almost certainly correct.
- Put temporary files in a `tmp/` directory inside the project; do not use `/tmp`.

## Tablet (wireless ADB)

Credentials live in `.tablet-credentials` (gitignored). Read them from there.
