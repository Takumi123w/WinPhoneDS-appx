#pragma once

#include <cstdint>

// Public C ABI of melonds_bridge, shared by the Windows Phone C++/CX frontend and
// any other native host. When MELONDS_BRIDGE_STATIC is defined the bridge is
// linked directly into the app (no DLL exports), so no P/Invoke or dynamic
// loading is involved.
#ifdef MELONDS_BRIDGE_STATIC
#define MELONDS_BRIDGE_API
#else
#define MELONDS_BRIDGE_API __declspec(dllexport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

MELONDS_BRIDGE_API void mel_set_data_dir(const char* dir);
MELONDS_BRIDGE_API void mel_set_save_name(const char* name);
MELONDS_BRIDGE_API int mel_boot_rom(const char* romPath);
MELONDS_BRIDGE_API void mel_run_frame();
MELONDS_BRIDGE_API void mel_copy_frame(uint32_t* dst);
MELONDS_BRIDGE_API void mel_set_render_mode(int mode);
MELONDS_BRIDGE_API int mel_gpu_init(void* swapChainPanel);
MELONDS_BRIDGE_API void mel_gpu_set_size(float widthDip, float heightDip);
MELONDS_BRIDGE_API int mel_gpu_present();
MELONDS_BRIDGE_API void mel_gpu_shutdown();
MELONDS_BRIDGE_API void mel_shutdown();
MELONDS_BRIDGE_API void mel_set_audio_quality(int sampleRate, int interpolation);
MELONDS_BRIDGE_API int mel_get_audio_sample_rate();
MELONDS_BRIDGE_API int mel_get_audio_size();
MELONDS_BRIDGE_API int mel_read_audio(int16_t* dst, int maxSamples);
MELONDS_BRIDGE_API void mel_set_key(int key, int pressed);
MELONDS_BRIDGE_API void mel_set_touch(int x, int y, int pressed);

#ifdef __cplusplus
}
#endif
