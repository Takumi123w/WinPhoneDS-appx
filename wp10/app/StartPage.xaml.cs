using System;
using Windows.Storage;
using Windows.Storage.AccessCache;
using Windows.Storage.Pickers;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Navigation;

namespace winphoneds
{
    public sealed partial class StartPage : Page
    {
        private const string AppShowKeypadDefaultKey = "app_show_keypad_default";
        private const string AppAudioEnabledKey = "app_audio_enabled";
        private const string AppAudioModeKey = "app_audio_mode";
        private const string AudioModeMss = "mss";
        private const string AudioModeGraph = "audiograph";

        public StartPage()
        {
            this.InitializeComponent();
        }

        protected override void OnNavigatedTo(NavigationEventArgs e)
        {
            base.OnNavigatedTo(e);
            LoadAppSettings();
            Refresh();
        }

        private void LoadAppSettings()
        {
            DefaultKeypadToggleItem.IsChecked = GetBoolSetting(AppShowKeypadDefaultKey, true);
            AudioToggleItem.IsChecked = GetBoolSetting(AppAudioEnabledKey, true);
            ApplyAudioModeChecks(GetStringSetting(AppAudioModeKey, AudioModeMss));
        }

        private static bool GetBoolSetting(string key, bool defaultValue)
        {
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(key, out val) && val is bool)
                return (bool)val;
            return defaultValue;
        }

        private static string GetStringSetting(string key, string defaultValue)
        {
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(key, out val) && val is string)
                return (string)val;
            return defaultValue;
        }

        private void ApplyAudioModeChecks(string mode)
        {
            bool useGraph = string.Equals(mode, AudioModeGraph, StringComparison.OrdinalIgnoreCase);
            AudioModeMssItem.IsChecked = !useGraph;
            AudioModeGraphItem.IsChecked = useGraph;
        }

        private void DefaultKeypadToggleItem_Click(object sender, RoutedEventArgs e)
        {
            ApplicationData.Current.LocalSettings.Values[AppShowKeypadDefaultKey] = DefaultKeypadToggleItem.IsChecked;
        }

        private void AudioToggleItem_Click(object sender, RoutedEventArgs e)
        {
            ApplicationData.Current.LocalSettings.Values[AppAudioEnabledKey] = AudioToggleItem.IsChecked;
        }

        private void AudioModeItem_Click(object sender, RoutedEventArgs e)
        {
            var item = sender as FrameworkElement;
            string mode = (item != null && item.Tag != null) ? item.Tag.ToString() : AudioModeMss;
            if (!string.Equals(mode, AudioModeGraph, StringComparison.OrdinalIgnoreCase))
                mode = AudioModeMss;
            ApplicationData.Current.LocalSettings.Values[AppAudioModeKey] = mode;
            ApplyAudioModeChecks(mode);
        }

        private void Refresh()
        {
            var items = RecentRoms.Load();
            RecentList.ItemsSource = null;
            RecentList.ItemsSource = items;
            EmptyText.Visibility = RecentList.Items.Count == 0
                ? Visibility.Visible : Visibility.Collapsed;
            LoadIconsAsync(items);
        }

        private async void LoadIconsAsync(System.Collections.Generic.IReadOnlyList<RecentRom> items)
        {
            foreach (var rom in items)
            {
                try
                {
                    StorageFile file = await StorageApplicationPermissions.FutureAccessList.GetFileAsync(rom.Token);
                    if (file == null) continue;
                    var icon = await NdsIconHelper.ExtractIconAsync(file);
                    if (icon != null)
                        rom.Icon = icon;
                }
                catch (Exception)
                {
                    // Keep the fallback glyph if the ROM cannot be read right now.
                }
            }
        }

        private async void OpenRomButton_Click(object sender, RoutedEventArgs e)
        {
            var picker = new FileOpenPicker();
            picker.SuggestedStartLocation = PickerLocationId.DocumentsLibrary;
            picker.ViewMode = PickerViewMode.List;
            picker.FileTypeFilter.Add(".nds");

            StorageFile file = await picker.PickSingleFileAsync();
            if (file == null) return;

            string token = RecentRoms.Add(file);
            if (token == null) return;
            Frame.Navigate(typeof(MainPage), token);
        }

        private async void RecentList_SelectionChanged(object sender, SelectionChangedEventArgs e)
        {
            RecentList.SelectedItem = null;
            if (e.AddedItems.Count == 0) return;
            var rom = e.AddedItems[0] as RecentRom;
            if (rom == null) return;

            StorageFile file;
            try
            {
                file = await StorageApplicationPermissions.FutureAccessList.GetFileAsync(rom.Token);
            }
            catch (Exception)
            {
                // File was moved/deleted or permission was revoked: drop it.
                RecentRoms.Remove(rom.Token);
                Refresh();
                return;
            }
            if (file == null)
            {
                RecentRoms.Remove(rom.Token);
                Refresh();
                return;
            }

            RecentRoms.Touch(rom.Token);
            Frame.Navigate(typeof(MainPage), rom.Token);
        }

        private void RemoveRomButton_Click(object sender, RoutedEventArgs e)
        {
            var button = sender as FrameworkElement;
            string token = button?.Tag as string;
            if (string.IsNullOrEmpty(token)) return;
            RecentRoms.Remove(token);
            Refresh();
        }
    }
}
