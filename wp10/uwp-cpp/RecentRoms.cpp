#include "pch.h"
#include "AppSettings.h"
#include "RecentRoms.h"

using namespace Platform;
using namespace Windows::Storage;
using namespace Windows::Storage::AccessCache;

namespace RecentRoms
{
    namespace
    {
        bool IsEmpty(String^ s)
        {
            return !s || s->Length() == 0;
        }

        std::wstring Sanitize(std::wstring s)
        {
            for (wchar_t& c : s)
            {
                if (c == L';' || c == L'|' || c == L'\r' || c == L'\n')
                    c = L' ';
            }
            return s;
        }

        void Save(std::vector<Entry> const& items)
        {
            std::wstring joined;
            for (auto const& item : items)
            {
                if (!joined.empty())
                    joined += L';';
                joined += ToWide(item.Token);
                joined += L'|';
                joined += Sanitize(ToWide(item.Name));
                joined += L'|';
                joined += Sanitize(ToWide(item.Path));
            }
            AppSettings::SetString(AppSettings::RecentRomsKey, ToPlatform(joined));
        }

        bool IsSameFile(Entry const& rom, std::wstring const& name, std::wstring const& path)
        {
            std::wstring romPath = ToWide(rom.Path);
            if (!romPath.empty() && !path.empty())
                return _wcsicmp(romPath.c_str(), path.c_str()) == 0;
            return _wcsicmp(ToWide(rom.Name).c_str(), name.c_str()) == 0;
        }
    }

    std::vector<Entry> Load()
    {
        std::vector<Entry> result;
        String^ raw = AppSettings::GetString(AppSettings::RecentRomsKey, ref new String(L""));
        if (IsEmpty(raw))
            return result;

        auto fal = StorageApplicationPermissions::FutureAccessList;
        std::vector<std::wstring> stale;

        std::wstring data = ToWide(raw);
        size_t start = 0;
        while (start <= data.size())
        {
            size_t end = data.find(L';', start);
            std::wstring line = data.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
            start = (end == std::wstring::npos) ? data.size() + 1 : end + 1;
            if (line.empty())
                continue;

            std::vector<std::wstring> parts;
            size_t p = 0;
            while (p <= line.size())
            {
                size_t q = line.find(L'|', p);
                parts.push_back(line.substr(p, q == std::wstring::npos ? std::wstring::npos : q - p));
                if (q == std::wstring::npos)
                    break;
                p = q + 1;
            }
            if (parts.size() < 2)
                continue;

            String^ token = ToPlatform(parts[0]);
            if (!fal->ContainsItem(token))
            {
                stale.push_back(parts[0]);
                continue;
            }
            Entry e;
            e.Token = token;
            e.Name = ToPlatform(parts[1]);
            e.Path = parts.size() > 2 ? ToPlatform(parts[2]) : ref new String(L"");
            result.push_back(e);
        }

        if (!stale.empty())
        {
            for (auto const& token : stale)
            {
                String^ t = ToPlatform(token);
                if (fal->ContainsItem(t))
                    fal->Remove(t);
            }
            Save(result);
        }
        return result;
    }

    String^ Add(StorageFile^ file)
    {
        if (!file)
            return nullptr;

        std::wstring name = Sanitize(ToWide(file->Name));
        std::wstring path = Sanitize(ToWide(file->Path));
        auto items = Load();
        auto fal = StorageApplicationPermissions::FutureAccessList;

        std::vector<Entry> kept;
        for (auto const& old : items)
        {
            if (IsSameFile(old, name, path))
            {
                if (fal->ContainsItem(old.Token))
                    fal->Remove(old.Token);
                continue;
            }
            kept.push_back(old);
        }

        String^ token = fal->Add(file);
        Entry added;
        added.Token = token;
        added.Name = ToPlatform(name);
        added.Path = ToPlatform(path);
        kept.insert(kept.begin(), added);
        Save(kept);
        return token;
    }

    void Touch(String^ token)
    {
        auto items = Load();
        for (size_t i = 0; i < items.size(); i++)
        {
            if (ToWide(items[i].Token) == ToWide(token))
            {
                if (i == 0)
                    return;
                Entry rom = items[i];
                items.erase(items.begin() + i);
                items.insert(items.begin(), rom);
                Save(items);
                return;
            }
        }
    }

    void Remove(String^ token)
    {
        auto items = Load();
        std::vector<Entry> kept;
        for (auto const& r : items)
        {
            if (ToWide(r.Token) != ToWide(token))
                kept.push_back(r);
        }
        auto fal = StorageApplicationPermissions::FutureAccessList;
        if (fal->ContainsItem(token))
            fal->Remove(token);
        Save(kept);
    }

    void Clear()
    {
        for (auto const& rom : Load())
            Remove(rom.Token);
    }
}
