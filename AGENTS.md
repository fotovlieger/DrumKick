# DrumKick code style

- C++ formatting follows `.clang-format`.
- Use 1TBS brace placement: opening braces stay on the same line as function, control-flow, class/struct, namespace, and lambda headers.
- Put every `else`, `else if`, and `catch` on a new line after the preceding closing brace.
- Braceless `else` also goes on its own line.
- Prefer empty blocks as `{}`.
- Do not add comments unless asked.

## Build

- Only build the debug APK (`./gradlew assembleDebug`); do not build the release APK unless explicitly asked.
