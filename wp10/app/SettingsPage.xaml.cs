using System;
using System.Runtime.InteropServices;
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
        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_set_jit(int enabled);

        private const string AppJitEnabledKey = "app_jit_enabled";
        private const string AppShowKeypadDefaultKey = "app_show_keypad_default";
        private const string AppAudioEnabledKey = "app_audio_enabled";
        private const string AppAudioModeKey = "app_audio_mode";
        private const string AppAudioLatencyMsKey = "app_audio_latency_ms";
        private const string AppAudioSampleRateKey = "app_audio_sample_rate";
        private const string AppAudioInterpKey = "app_audio_interpolation";
        private const string AudioModeMss = "mss";
        private const string AudioModeGraph = "audiograph";
        private const int DefaultAudioLatencyMs = 50;
        private const int DefaultAudioSampleRate = 48000;
        private const int DefaultAudioInterp = 0;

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
            bool jit = GetBoolSetting(AppJitEnabledKey, false);
            JitSwitch.IsOn = jit;
            ApplyJit(jit);
            DefaultKeypadSwitch.IsOn = GetBoolSetting(AppShowKeypadDefaultKey, true);
            AudioEnabledSwitch.IsOn = GetBoolSetting(AppAudioEnabledKey, true);
            ApplyAudioModeUI(GetStringSetting(AppAudioModeKey, AudioModeMss));
            ApplyAudioLatencyUI(GetIntSetting(AppAudioLatencyMsKey, DefaultAudioLatencyMs));
            ApplyAudioSampleRateUI(GetIntSetting(AppAudioSampleRateKey, DefaultAudioSampleRate));
            ApplyAudioInterpUI(GetIntSetting(AppAudioInterpKey, DefaultAudioInterp));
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

        private static int GetIntSetting(string key, int defaultValue)
        {
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(key, out val) && val is int)
                return (int)val;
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

        private void ApplyAudioLatencyUI(int latencyMs)
        {
            SetOptionState(Latency20Border, Latency20Button, latencyMs == 20);
            SetOptionState(Latency50Border, Latency50Button, latencyMs == 50);
            SetOptionState(Latency100Border, Latency100Button, latencyMs == 100);
            SetOptionState(Latency200Border, Latency200Button, latencyMs == 200);
        }

        private void ApplyAudioSampleRateUI(int sampleRate)
        {
            SetOptionState(Rate22Border, Rate22Button, sampleRate == 22050);
            SetOptionState(Rate32Border, Rate32Button, sampleRate == 32768);
            SetOptionState(Rate48Border, Rate48Button, sampleRate == 48000);
        }

        private void ApplyAudioInterpUI(int interp)
        {
            SetOptionState(Interp0Border, Interp0Button, interp == 0);
            SetOptionState(Interp1Border, Interp1Button, interp == 1);
            SetOptionState(Interp2Border, Interp2Button, interp == 2);
            SetOptionState(Interp3Border, Interp3Button, interp == 3);
        }

        private static void SetOptionState(Border border, Button button, bool active)
        {
            border.Background = active ? AccentBrush : InactiveBrush;
            button.Foreground = active ? BlackBrush : WhiteBrush;
        }

        private static void ApplyJit(bool enabled)
        {
            try { mel_set_jit(enabled ? 1 : 0); }
            catch (Exception) { } // normal (interpreter-only) builds have no such export
        }

        private void JitSwitch_Toggled(object sender, RoutedEventArgs e)
        {
            if (isLoading) return;
            bool enabled = JitSwitch.IsOn;
            ApplicationData.Current.LocalSettings.Values[AppJitEnabledKey] = enabled;
            ApplyJit(enabled);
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

        private void AudioLatencyButton_Click(object sender, RoutedEventArgs e)
        {
            var button = sender as FrameworkElement;
            int latencyMs;
            if (button == null || button.Tag == null || !int.TryParse(button.Tag.ToString(), out latencyMs))
                latencyMs = DefaultAudioLatencyMs;
            ApplicationData.Current.LocalSettings.Values[AppAudioLatencyMsKey] = latencyMs;
            ApplyAudioLatencyUI(latencyMs);
        }

        private void AudioSampleRateButton_Click(object sender, RoutedEventArgs e)
        {
            var button = sender as FrameworkElement;
            int sampleRate;
            if (button == null || button.Tag == null || !int.TryParse(button.Tag.ToString(), out sampleRate))
                sampleRate = DefaultAudioSampleRate;
            ApplicationData.Current.LocalSettings.Values[AppAudioSampleRateKey] = sampleRate;
            ApplyAudioSampleRateUI(sampleRate);
        }

        private void AudioInterpButton_Click(object sender, RoutedEventArgs e)
        {
            var button = sender as FrameworkElement;
            int interp;
            if (button == null || button.Tag == null || !int.TryParse(button.Tag.ToString(), out interp))
                interp = DefaultAudioInterp;
            ApplicationData.Current.LocalSettings.Values[AppAudioInterpKey] = interp;
            ApplyAudioInterpUI(interp);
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
