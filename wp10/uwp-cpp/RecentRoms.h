#pragma once

#include "pch.h"

namespace RecentRoms
{
    struct Entry
    {
        winrt::hstring Token;
        winrt::hstring Name;
        winrt::hstring Path;
    };

    std::vector<Entry> Load();
    winrt::hstring Add(winrt::Windows::Storage::StorageFile const& file);
    void Touch(winrt::hstring const& token);
    void Remove(winrt::hstring const& token);
    void Clear();
}
