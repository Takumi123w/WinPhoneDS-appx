using System;
using System.Collections.Generic;
using System.ComponentModel;
using Windows.Storage;
using Windows.Storage.AccessCache;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Media;

namespace winphoneds
{
    public sealed class RecentRom : INotifyPropertyChanged
    {
        private ImageSource _icon;

        public string Token { get; set; }
        public string Name { get; set; }
        public string Path { get; set; }

        public ImageSource Icon
        {
            get { return _icon; }
            set
            {
                if (_icon != value)
                {
                    _icon = value;
                    PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(Icon)));
                    PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(IconVisibility)));
                    PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(nameof(FallbackVisibility)));
                }
            }
        }

        public Visibility IconVisibility => _icon != null ? Visibility.Visible : Visibility.Collapsed;
        public Visibility FallbackVisibility => _icon == null ? Visibility.Visible : Visibility.Collapsed;

        public event PropertyChangedEventHandler PropertyChanged;
    }

    /// <summary>
    /// Persists the list of ROMs the user has opened. A file picked with
    /// FileOpenPicker can only be reopened later if we keep a FutureAccessList
    /// token for it, so tokens (plus display names and paths) are stored in
    /// LocalSettings.
    /// </summary>
    public static class RecentRoms
    {
        private const string SettingsKey = "RecentROMs";
        private const int MaxItems = 10;

        public static IReadOnlyList<RecentRom> Load()
        {
            var result = new List<RecentRom>();
            if (!ApplicationData.Current.LocalSettings.Values.ContainsKey(SettingsKey))
                return result;

            string raw = ApplicationData.Current.LocalSettings.Values[SettingsKey] as string ?? string.Empty;
            var stale = new List<string>();
            foreach (string entry in raw.Split(';'))
            {
                if (string.IsNullOrEmpty(entry)) continue;
                string[] parts = entry.Split('|');
                if (parts.Length < 2) continue;
                string token = parts[0];
                string name = parts[1];
                string path = parts.Length > 2 ? parts[2] : string.Empty;

                // Drop entries whose permission has been revoked or cleaned up.
                if (!StorageApplicationPermissions.FutureAccessList.ContainsItem(token))
                {
                    stale.Add(token);
                    continue;
                }
                result.Add(new RecentRom { Token = token, Name = name, Path = path });
                if (result.Count >= MaxItems) break;
            }

            if (stale.Count > 0)
            {
                foreach (string token in stale)
                {
                    if (StorageApplicationPermissions.FutureAccessList.ContainsItem(token))
                        StorageApplicationPermissions.FutureAccessList.Remove(token);
                }
                Save(result);
            }
            return result;
        }

        public static string Add(StorageFile file)
        {
            if (file == null) return null;
            string name = Sanitize(file.Name);
            string path = Sanitize(file.Path ?? file.Name);
            var items = new List<RecentRom>(Load());

            // Replace an older entry for the same file so the list stays unique.
            foreach (RecentRom old in new List<RecentRom>(items))
            {
                if (IsSameFile(old, name, path))
                {
                    if (StorageApplicationPermissions.FutureAccessList.ContainsItem(old.Token))
                        StorageApplicationPermissions.FutureAccessList.Remove(old.Token);
                    items.Remove(old);
                }
            }

            string token = StorageApplicationPermissions.FutureAccessList.Add(file);
            items.Insert(0, new RecentRom { Token = token, Name = name, Path = path });
            Trim(items);
            Save(items);
            return token;
        }

        public static void Touch(string token)
        {
            var items = new List<RecentRom>(Load());
            int index = items.FindIndex(r => r.Token == token);
            if (index <= 0) return;
            RecentRom rom = items[index];
            items.RemoveAt(index);
            items.Insert(0, rom);
            Save(items);
        }

        public static void Remove(string token)
        {
            var items = new List<RecentRom>(Load());
            items.RemoveAll(r => r.Token == token);
            if (StorageApplicationPermissions.FutureAccessList.ContainsItem(token))
                StorageApplicationPermissions.FutureAccessList.Remove(token);
            Save(items);
        }

        public static void Clear()
        {
            foreach (RecentRom rom in Load())
            {
                if (StorageApplicationPermissions.FutureAccessList.ContainsItem(rom.Token))
                    StorageApplicationPermissions.FutureAccessList.Remove(rom.Token);
            }
            Save(new List<RecentRom>());
        }

        private static bool IsSameFile(RecentRom rom, string name, string path)
        {
            if (!string.IsNullOrEmpty(path) && !string.IsNullOrEmpty(rom.Path))
                return string.Equals(rom.Path, path, StringComparison.OrdinalIgnoreCase);
            return string.Equals(rom.Name, name, StringComparison.OrdinalIgnoreCase);
        }

        private static void Trim(List<RecentRom> items)
        {
            while (items.Count > MaxItems)
            {
                RecentRom last = items[items.Count - 1];
                if (StorageApplicationPermissions.FutureAccessList.ContainsItem(last.Token))
                    StorageApplicationPermissions.FutureAccessList.Remove(last.Token);
                items.RemoveAt(items.Count - 1);
            }
        }

        private static void Save(IReadOnlyList<RecentRom> items)
        {
            var parts = new List<string>();
            foreach (RecentRom rom in items)
                parts.Add(rom.Token + "|" + Sanitize(rom.Name) + "|" + Sanitize(rom.Path));
            ApplicationData.Current.LocalSettings.Values[SettingsKey] = string.Join(";", parts);
        }

        private static string Sanitize(string value)
        {
            if (string.IsNullOrEmpty(value)) return string.Empty;
            return value.Replace(';', ' ').Replace('|', ' ').Replace('\r', ' ').Replace('\n', ' ');
        }
    }
}
