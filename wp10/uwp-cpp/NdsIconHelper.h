#pragma once

#include "pch.h"

// Extracts the 32x32 4bpp tiled icon from a Nintendo DS (.nds) ROM banner.
winrt::Windows::Foundation::IAsyncOperation<
    winrt::Windows::UI::Xaml::Media::Imaging::WriteableBitmap>
ExtractNdsIconAsync(winrt::Windows::Storage::StorageFile const& file);
