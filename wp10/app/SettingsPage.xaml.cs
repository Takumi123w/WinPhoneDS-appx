using System;
using Windows.Storage;
using Windows.UI;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Media;
using Windows.UI.Xaml.Navigation;

namespace winphoneds
{
    public sealed partial class SettingsPage : Page
    {
        private const string AppShowKeypadDefaultKey = "app_show_keypad_default";
        private const string AppAudioEnabledKey = "app_audio_enabled";
        private const string AppAudioModeKey = "app_audio_mode";
        private const string AudioModeMss = "mss";
        private const string AudioModeGraph = "audiograph";

        private static readonly SolidColorBrush AccentBrush = new SolidColorBrush(Color.FromArgb(255, 0, 171, 169));
        private static readonly SolidColorBrush InactiveBrush = new SolidColorBrush(Color.FromArgb(255, 38, 38, 38));
        private static readonly SolidColorBrush BlackBrush = new SolidColorBrush(Colors.Black);
        private static readonly SolidColorBrush WhiteBrush = new SolidColorBrush(Colors.White);

        private bool isLoading;

        public SettingsPage()
        {
            this.InitializeComponent();
        }

        protected override void OnNavigatedTo(NavigationEventArgs e)
        {
            base.OnNavigatedTo(e);
            isLoading = true;
            DefaultKeypadSwitch.IsOn = GetBoolSetting(AppShowKeypadDefaultKey, true);
            AudioEnabledSwitch.IsOn = GetBoolSetting(AppAudioEnabledKey, true);
            ApplyAudioModeUI(GetStringSetting(AppAudioModeKey, AudioModeMss));
            isLoading = false;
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

        private void ApplyAudioModeUI(string mode)
        {
            bool useGraph = string.Equals(mode, AudioModeGraph, StringComparison.OrdinalIgnoreCase);
            MssOptionBorder.Background = useGraph ? InactiveBrush : AccentBrush;
            AudioModeMssButton.Foreground = useGraph ? WhiteBrush : BlackBrush;
            GraphOptionBorder.Background = useGraph ? AccentBrush : InactiveBrush;
            AudioModeGraphButton.Foreground = useGraph ? BlackBrush : WhiteBrush;
        }

        private void DefaultKeypadSwitch_Toggled(object sender, RoutedEventArgs e)
        {
            if (isLoading) return;
            ApplicationData.Current.LocalSettings.Values[AppShowKeypadDefaultKey] = DefaultKeypadSwitch.IsOn;
        }

        private void AudioEnabledSwitch_Toggled(object sender, RoutedEventArgs e)
        {
            if (isLoading) return;
            ApplicationData.Current.LocalSettings.Values[AppAudioEnabledKey] = AudioEnabledSwitch.IsOn;
        }

        private void AudioModeButton_Click(object sender, RoutedEventArgs e)
        {
            var button = sender as FrameworkElement;
            string mode = (button != null && button.Tag != null) ? button.Tag.ToString() : AudioModeMss;
            if (!string.Equals(mode, AudioModeGraph, StringComparison.OrdinalIgnoreCase))
                mode = AudioModeMss;
            ApplicationData.Current.LocalSettings.Values[AppAudioModeKey] = mode;
            ApplyAudioModeUI(mode);
        }

        private void BackButton_Click(object sender, RoutedEventArgs e)
        {
            if (Frame.CanGoBack)
                Frame.GoBack();
            else
                Frame.Navigate(typeof(StartPage));
        }
    }
}
