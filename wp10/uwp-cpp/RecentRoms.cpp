#include "pch.h"
#include "AppSettings.h"
#include "RecentRoms.h"

using namespace winrt;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::AccessCache;

namespace RecentRoms
{
    namespace
    {
        hstring Sanitize(hstring const& value)
        {
            std::wstring s(value.c_str());
            for (wchar_t& c : s)
            {
                if (c == L';' || c == L'|' || c == L'\r' || c == L'\n')
                    c = L' ';
            }
            return hstring(s);
        }

        void Save(std::vector<Entry> const& items)
        {
            std::wstring joined;
            for (auto const& item : items)
            {
                if (!joined.empty())
                    joined += L';';
                joined += item.Token.c_str();
                joined += L'|';
                joined += Sanitize(item.Name).c_str();
                joined += L'|';
                joined += Sanitize(item.Path).c_str();
            }
            AppSettings::SetString(AppSettings::RecentRomsKey, hstring(joined));
        }

        bool IsSameFile(Entry const& rom, hstring const& name, hstring const& path)
        {
            if (!rom.Path.empty() && !path.empty())
                return _wcsicmp(rom.Path.c_str(), path.c_str()) == 0;
            return _wcsicmp(rom.Name.c_str(), name.c_str()) == 0;
        }
    }

    std::vector<Entry> Load()
    {
        std::vector<Entry> result;
        hstring raw = AppSettings::GetString(AppSettings::RecentRomsKey, L"");
        if (raw.empty())
            return result;

        auto fal = StorageApplicationPermissions::FutureAccessList();
        std::vector<hstring> stale;

        std::wstring data(raw.c_str());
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
                if (q == std::wstring::npos) break;
                p = q + 1;
            }
            if (parts.size() < 2)
                continue;

            hstring token(parts[0]);
            if (!fal.ContainsItem(token))
            {
                stale.push_back(token);
                continue;
            }
            result.push_back({ token, hstring(parts[1]), parts.size() > 2 ? hstring(parts[2]) : hstring() });
        }

        if (!stale.empty())
        {
            for (auto const& token : stale)
            {
                if (fal.ContainsItem(token))
                    fal.Remove(token);
            }
            Save(result);
        }
        return result;
    }

    hstring Add(StorageFile const& file)
    {
        if (!file)
            return {};

        hstring name = Sanitize(file.Name());
        hstring path = Sanitize(file.Path());
        auto items = Load();
        auto fal = StorageApplicationPermissions::FutureAccessList();

        items.erase(std::remove_if(items.begin(), items.end(), [&](Entry const& old) {
            if (!IsSameFile(old, name, path))
                return false;
            if (fal.ContainsItem(old.Token))
                fal.Remove(old.Token);
            return true;
        }), items.end());

        hstring token = fal.Add(file);
        items.insert(items.begin(), { token, name, path });
        Save(items);
        return token;
    }

    void Touch(hstring const& token)
    {
        auto items = Load();
        auto it = std::find_if(items.begin(), items.end(), [&](Entry const& r) { return r.Token == token; });
        if (it == items.end() || it == items.begin())
            return;
        Entry rom = *it;
        items.erase(it);
        items.insert(items.begin(), rom);
        Save(items);
    }

    void Remove(hstring const& token)
    {
        auto items = Load();
        items.erase(std::remove_if(items.begin(), items.end(), [&](Entry const& r) { return r.Token == token; }),
                    items.end());
        auto fal = StorageApplicationPermissions::FutureAccessList();
        if (fal.ContainsItem(token))
            fal.Remove(token);
        Save(items);
    }

    void Clear()
    {
        for (auto const& rom : Load())
            Remove(rom.Token);
    }
}
