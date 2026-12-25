#include "pch.h"
#include "AppSettings.h"

using namespace winrt;
using namespace winrt::Windows::Foundation::Collections;
using namespace winrt::Windows::Storage;

namespace AppSettings
{
    namespace
    {
        IPropertySet Values()
        {
            return ApplicationData::Current().LocalSettings().Values();
        }
    }

    bool GetBool(wchar_t const* key, bool defaultValue)
    {
        auto values = Values();
        if (values.HasKey(key))
        {
            try { return unbox_value_or<bool>(values.Lookup(key), defaultValue); }
            catch (...) {}
        }
        return defaultValue;
    }

    void SetBool(wchar_t const* key, bool value)
    {
        Values().Insert(key, box_value(value));
    }

    int32_t GetInt(wchar_t const* key, int32_t defaultValue)
    {
        auto values = Values();
        if (values.HasKey(key))
        {
            try { return unbox_value_or<int32_t>(values.Lookup(key), defaultValue); }
            catch (...) {}
        }
        return defaultValue;
    }

    void SetInt(wchar_t const* key, int32_t value)
    {
        Values().Insert(key, box_value(value));
    }

    hstring GetString(wchar_t const* key, hstring const& defaultValue)
    {
        auto values = Values();
        if (values.HasKey(key))
        {
            try { return unbox_value_or<hstring>(values.Lookup(key), defaultValue); }
            catch (...) {}
        }
        return defaultValue;
    }

    void SetString(wchar_t const* key, hstring const& value)
    {
        Values().Insert(key, box_value(value));
    }
}
