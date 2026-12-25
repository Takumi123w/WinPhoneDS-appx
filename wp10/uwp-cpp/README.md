# WinPhoneDS C++/WinRT UWP port

Pure C++ frontend for the melonDS Windows 10 Mobile port. No C#, no .NET, no
P/Invoke: the XAML UI is C++/WinRT and the melonDS core is linked directly into
the app as a static archive via `wp10/bridge`.

## Layout

- `App.xaml`, `App.h`, `App.cpp` — application entry point; calls `mel_set_data_dir` directly.
- `StartPage.xaml`, `StartPage.h`, `StartPage.cpp` — recent ROM list, file picker, icon extraction.
- `MainPage.xaml`, `MainPage.h`, `MainPage.cpp` — emulation loop, rendering, input, perf overlay, log viewer.
- `SettingsPage.xaml`, `SettingsPage.h`, `SettingsPage.cpp` — global preferences.
- `AudioBackend.h`, `AudioBackend.cpp` — MediaStreamSource and AudioGraph audio backends pulling PCM from `mel_read_audio`.
- `RecentRoms.h`, `RecentRoms.cpp` — FutureAccessList-backed recent ROM storage.
- `NdsIconHelper.h`, `NdsIconHelper.cpp` — NDS banner icon decoder.
- `BitmapUtil.h` — direct `IBufferByteAccess` pixel copies into XAML bitmaps.
- `AppSettings.h`, `AppSettings.cpp` — typed LocalSettings access.
- `MelonDsUwpCpp.vcxproj` — C++/WinRT UWP application project (ARM).
- `Package.appxmanifest` — UWP manifest (declares `codeGeneration` for the ARM32 JIT).

## Native bridge

`wp10/bridge/BridgeApi.h` declares the C ABI implemented by `bridge.cpp` and
`Platform_UWP.cpp`. Building `melonds_bridge_static` from `wp10/bridge/CMakeLists.txt`
defines `MELONDS_BRIDGE_STATIC`, which removes `__declspec(dllexport)` and lets the
C++/WinRT app link the core and bridge into one executable.

## Build

The GitHub Actions workflow `.github/workflows/build-wp10-cpp.yml` builds the
ARM32 static bridge with Ninja/MSVC, writes `BridgeLink.props` with all resulting
static libraries, then builds and signs the C++/WinRT `.appx`.

For local builds in Visual Studio 2022:

1. Build `melonds_bridge_static` from `wp10/bridge` for ARM with CMake (see the workflow for flags).
2. Generate `BridgeLink.props` listing the produced `.lib` directories/names.
3. Restore NuGet packages and build `MelonDsUwpCpp.vcxproj` for `Release|ARM`.

`libEGL.dll` and `libGLESv2.dll` are packaged alongside the app for the ANGLE
OpenGL ES 3.x 3D renderer; the app falls back to the software renderer if ANGLE
is unavailable.

## Windows 10 Mobile compatibility

- `Package.appxmanifest` declares `Windows.Universal` `MinVersion="10.0.10586.0"`,
  `mp:PhoneIdentity`, and the `codeGeneration` capability needed for the ARM32 JIT
  (`CreateFileMappingFromApp` with executable protection; falls back to interpreter
  if refused).
- The C++/WinRT app links the UWP CRT statically (`MultiThreaded`) and runs inside
  `/APPCONTAINER`, matching `melonds_bridge_static`.
- Only APIs available on Windows 10 Mobile 10586+ are used. `AudioGraph` (added in
  1607/14393) is guarded with `ApiInformation::IsTypePresent` and falls back to
  `MediaStreamSource`; `SwapChainPanel`, `WriteableBitmap`, `FileOpenPicker`,
  `FutureAccessList`, `MediaElement`, and `CompositionTarget.Rendering` are all
  present on 10586.
- Built as ARM32 (`Release|ARM`), matching the bundled ARM32 ANGLE DLLs and the
  A32 JIT backend in `wp10/core/src/ARMJIT_A32`.
