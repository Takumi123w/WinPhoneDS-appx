#include "pch.h"
#include "AppSettings.h"

using namespace Platform;
using namespace Windows::Foundation;
using namespace Windows::Foundation::Collections;
using namespace Windows::Storage;

namespace AppSettings
{
    namespace
    {
        IPropertySet^ Values()
        {
            return ApplicationData::Current->LocalSettings->Values;
        }
    }

    bool GetBool(wchar_t const* key, bool defaultValue)
    {
        auto values = Values();
        auto k = ref new String(key);
        if (values->HasKey(k))
        {
            auto box = dynamic_cast<IBox<bool>^>(values->Lookup(k));
            if (box)
                return box->Value;
        }
        return defaultValue;
    }

    void SetBool(wchar_t const* key, bool value)
    {
        Values()->Insert(ref new String(key), PropertyValue::CreateBoolean(value));
    }

    int32_t GetInt(wchar_t const* key, int32_t defaultValue)
    {
        auto values = Values();
        auto k = ref new String(key);
        if (values->HasKey(k))
        {
            auto box = dynamic_cast<IBox<int32>^>(values->Lookup(k));
            if (box)
                return box->Value;
        }
        return defaultValue;
    }

    void SetInt(wchar_t const* key, int32_t value)
    {
        Values()->Insert(ref new String(key), PropertyValue::CreateInt32(value));
    }

    String^ GetString(wchar_t const* key, String^ defaultValue)
    {
        auto values = Values();
        auto k = ref new String(key);
        if (values->HasKey(k))
        {
            auto box = dynamic_cast<IBox<String^>^>(values->Lookup(k));
            if (box)
                return box->Value;
        }
        return defaultValue;
    }

    void SetString(wchar_t const* key, String^ value)
    {
        Values()->Insert(ref new String(key), PropertyValue::CreateString(value));
    }
}
