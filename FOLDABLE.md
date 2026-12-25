# Experimental Azahar foldable branch

Unofficial Android-specific adaptation for book-style foldables (including the Motorola Razr Fold).

## Usage
- In the game drawer, select **Foldable layout → Automatic**. The emulator adapts to the cover/inner display aspect ratio and to horizontal or vertical separating folding features.
- Rotate the opened phone to place the hinge horizontally for tabletop play. The top game screen occupies the upper pane and the lower game touchscreen and controls occupy the lower pane.
- If the system doesn't report the hinge, **Force tabletop** supplies a manual center split.
- **Cover-screen shoulder buttons** requests a rear-facing WindowArea presentation with L/R and ZL/ZR touch zones while the phone is unfolded. This requires manufacturer support for simultaneous interactive rear presentation. The front shoulder controls are restored when the rear presentation closes.
- Select **Off** to return to stock layouts. Switching to manual layout/rotation or manual overlay editing turns off the adaptive layout. Primary stereoscopic rendering falls back to stock layout.
- When using a physical controller, hiding the virtual controls expands the game screens into the reserved control area.

The foldable geometry passed 19,515 standalone C++20 validation cases, including the published Razr Fold display resolutions. The renderer and overlay now share the same disjoint regions: movement controls on the left, face buttons on the right, and START/SELECT in a dedicated footer below the lower screen. Every control has a separate slot, clipped to the actual overlay's safe bounds. Tests cover simulated cutouts and the reported 2484×2232 device screenshot with an overlay ending near y=2080. Stock/manual positions are unchanged. On-device integration and Motorola rear display support are experimental and have not yet been verified.

## Test build

The Android-only GitHub Actions workflow builds the `vanillaRelWithDebInfo` variant for ARM64 and verifies the APK signature. That variant has the upstream `.debug` application ID suffix, allowing installation alongside the normal release. It does not use a production signing secret. The CI test build uses the API 36 compiler SDK as a fallback if the upstream API 37 SDK package is unavailable, but still targets API 37 and retains the Android 17 local-network permission declaration and runtime prompts. A Kotlin preflight runs before the lengthy native build. Download the artifact from the relevant Actions run.

To build manually or run the tests, see the upstream Azahar build instructions:
https://github.com/azahar-emu/azahar/wiki/Building-from-Source

```bash
g++ -std=c++20 -Wall -Wextra -Werror -pedantic -I src foldable-tests/test_foldable_geometry.cpp -o /tmp/foldable-test
/tmp/foldable-test
cd src/android
./gradlew assembleVanillaRelWithDebInfo
```

This branch is licensed under GPLv3 or later, in accordance with the upstream project. The AndroidX 1.3 rear presentation API is also used by https://github.com/tahirwrth/azahar-fold; this implementation is independent. This is not an official Azahar or Motorola release.
