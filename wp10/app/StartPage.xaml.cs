using System;
using Windows.Storage;
using Windows.Storage.AccessCache;
using Windows.Storage.Pickers;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Navigation;

namespace LumiaApp
{
    public sealed partial class StartPage : Page
    {
        public StartPage()
        {
            this.InitializeComponent();
        }

        protected override void OnNavigatedTo(NavigationEventArgs e)
        {
            base.OnNavigatedTo(e);
            Refresh();
        }

        private void Refresh()
        {
            RecentList.ItemsSource = null;
            RecentList.ItemsSource = RecentRoms.Load();
            EmptyText.Visibility = RecentList.Items.Count == 0
                ? Visibility.Visible : Visibility.Collapsed;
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

        private void ClearButton_Click(object sender, RoutedEventArgs e)
        {
            RecentRoms.Clear();
            Refresh();
        }
    }
}
