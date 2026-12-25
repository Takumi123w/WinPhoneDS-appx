#pragma once

#include "pch.h"

// Extracts the 32x32 4bpp tiled icon from a Nintendo DS (.nds) ROM banner.
// Returns null when the ROM has no usable icon.
concurrency::task<Windows::UI::Xaml::Media::Imaging::WriteableBitmap^>
ExtractNdsIconAsync(Windows::Storage::StorageFile^ file);
