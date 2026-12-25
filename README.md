# WinPhoneDS Windows 10 Mobile fork MelonDS
Fork of [melonDS Android](https://github.com/rafaelvcaetano/melonDS-android) that from [melonDS](https://melonds.kuribo64.net/), a DS and DSi emulator.

[Get it on GitHub](https://github.com/Takumi123w/WinPhoneDS-appx/releases/latest)

# Performance
Perfomance lack since dont have proper JIT

# C++ UWP port (branch `cpp-port`)
`wp10/uwp-cpp/` contains a pure C++/WinRT UWP frontend that links the melonDS C++ core statically through `wp10/bridge` (no C#, no P/Invoke). CI: `.github/workflows/build-wp10-cpp.yml`.
