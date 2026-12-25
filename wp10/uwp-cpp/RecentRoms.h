#pragma once

#include "pch.h"

namespace RecentRoms
{
    struct Entry
    {
        Platform::String^ Token;
        Platform::String^ Name;
        Platform::String^ Path;
    };

    std::vector<Entry> Load();
    Platform::String^ Add(Windows::Storage::StorageFile^ file);
    void Touch(Platform::String^ token);
    void Remove(Platform::String^ token);
    void Clear();
}
