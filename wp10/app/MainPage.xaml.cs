using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.WindowsRuntime;
using Windows.ApplicationModel.DataTransfer;
using Windows.Media.Core;
using Windows.Media.MediaProperties;
using Windows.Storage;
using Windows.Storage.AccessCache;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Media;
using Windows.UI.Xaml.Media.Imaging;
using Windows.UI.Xaml.Navigation;

namespace LumiaApp
{
    public sealed partial class MainPage : Page
    {
        // Native bridge (melonds_bridge.dll) built from wp10/bridge.
        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern void mel_set_save_name([MarshalAs(UnmanagedType.LPStr)] string name);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern int mel_boot_rom([MarshalAs(UnmanagedType.LPStr)] string romPath);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_run_frame();

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_copy_frame([Out] uint[] dst);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_shutdown();

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_set_key(int key, int pressed);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_set_touch(int x, int y, int pressed);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern int mel_get_audio_sample_rate();

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern int mel_get_audio_size();

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern int mel_read_audio([Out] short[] dst, int maxSamples);

        // Both DS screens stacked: 256 x 192 top, then 256 x 192 bottom.
        private const int ScreenWidth = 256;
        private const int ScreenHeight = 384;
        private const int AudioChunkFrames = 1024;
        private const int AudioSilenceFrames = 512;

        private readonly uint[] frame = new uint[ScreenWidth * ScreenHeight];
        private readonly WriteableBitmap bitmap = new WriteableBitmap(ScreenWidth, ScreenHeight);
        private readonly short[] audioShorts = new short[AudioChunkFrames * 2];
        private readonly byte[] audioBytes = new byte[AudioChunkFrames * 4];
        private MediaStreamSource audioSource;
        private uint audioSampleRate = 48000;
        private TimeSpan audioTimestamp;
        private volatile bool audioActive;
        private bool running;
        private bool navigatingAway;
        private string currentRomKey;
        private int frameskip;
        private int frameCounter;
        private const string RomKeypadPrefix = "rom_keypad_";
        private const string RomFrameskipPrefix = "rom_frameskip_";
        private const string AppShowKeypadDefaultKey = "app_show_keypad_default";
        private const string AppAudioEnabledKey = "app_audio_enabled";

        public MainPage()
        {
            this.InitializeComponent();
            Screen.Source = bitmap;
            this.Unloaded += MainPage_Unloaded;
            if (!string.IsNullOrEmpty(App.NativeInitError))
                StatusText.Text = "Native bridge failed: " + App.NativeInitError;
        }

        // The start page passes a FutureAccessList token so the ROM stays
        // accessible even after the app has been closed and reopened.
        protected override async void OnNavigatedTo(NavigationEventArgs e)
        {
            base.OnNavigatedTo(e);
            string token = e.Parameter as string;
            if (string.IsNullOrEmpty(token)) return;

            StatusText.Text = "Loading ROM...";
            try
            {
                StorageFile source =
                    await StorageApplicationPermissions.FutureAccessList.GetFileAsync(token);
                if (source == null)
                {
                    RecentRoms.Remove(token);
                    StatusText.Text = "ROM is no longer available. Choose it again from Games.";
                    return;
                }

                // Copy into app storage so the native side can open it by path.
                StorageFile copy = await source.CopyAsync(
                    ApplicationData.Current.LocalFolder, "game.nds", NameCollisionOption.ReplaceExisting);

                // The user may have navigated back while the awaits were running.
                if (navigatingAway) return;

                StopEmulation();
                mel_set_save_name(Path.GetFileNameWithoutExtension(source.Name));
                int result = mel_boot_rom(copy.Path);
                if (result != 0)
                {
                    StatusText.Text = "Failed to load ROM (code " + result + ")";
                    return;
                }
                if (navigatingAway)
                {
                    mel_shutdown();
                    return;
                }

                ReleaseAllInput();
                currentRomKey = GetRomKey(source.Name);
                ApplyKeypadVisibility(LoadKeypadVisibility(currentRomKey));
                ApplyFrameskip(LoadFrameskip(currentRomKey));
                StartAudio();
                StatusText.Text = source.Name;
                running = true;
                CompositionTarget.Rendering += OnRendering;
            }
            catch (Exception ex)
            {
                RecentRoms.Remove(token);
                StatusText.Text = "Boot failed: " + ex.GetType().Name + " " + ex.Message;
            }
        }

        private void OnRendering(object sender, object e)
        {
            if (!running) return;

            bool drawFrame = (frameCounter % (frameskip + 1)) == 0;
            frameCounter++;

            try
            {
                mel_run_frame();
                if (!drawFrame) return;
                mel_copy_frame(frame);
            }
            catch (Exception ex)
            {
                running = false;
                CompositionTarget.Rendering -= OnRendering;
                StatusText.Text = "Emulation stopped: " + ex.GetType().Name + " " + ex.Message;
                return;
            }

            byte[] bytes = new byte[frame.Length * 4];
            Buffer.BlockCopy(frame, 0, bytes, 0, bytes.Length);
            using (Stream stream = bitmap.PixelBuffer.AsStream())
            {
                stream.Seek(0, SeekOrigin.Begin);
                stream.Write(bytes, 0, bytes.Length);
            }
            bitmap.Invalidate();
        }

        private void StopEmulation()
        {
            StopAudio();
            if (!running) return;
            running = false;
            CompositionTarget.Rendering -= OnRendering;
        }

        // ---- Audio output (stereo 16-bit PCM via MediaStreamSource) ----

        private void StartAudio()
        {
            StopAudio();
            if (!GetAppBoolSetting(AppAudioEnabledKey, true)) return;
            try
            {
                int rate = mel_get_audio_sample_rate();
                audioSampleRate = rate > 0 ? (uint)rate : 48000;
                audioTimestamp = TimeSpan.Zero;

                var encoding = AudioEncodingProperties.CreatePcm(audioSampleRate, 2, 16);
                var descriptor = new AudioStreamDescriptor(encoding);
                audioSource = new MediaStreamSource(descriptor)
                {
                    BufferTime = TimeSpan.FromMilliseconds(50),
                    CanSeek = false
                };
                audioSource.Starting += AudioSource_Starting;
                audioSource.SampleRequested += AudioSource_SampleRequested;

                audioActive = true;
                AudioPlayer.SetMediaStreamSource(audioSource);
                AudioPlayer.Play();
            }
            catch (Exception)
            {
                // Audio is optional; keep emulation running if the pipeline fails.
                StopAudio();
            }
        }

        private void StopAudio()
        {
            audioActive = false;
            if (audioSource != null)
            {
                audioSource.Starting -= AudioSource_Starting;
                audioSource.SampleRequested -= AudioSource_SampleRequested;
                audioSource = null;
            }
            try
            {
                AudioPlayer.Stop();
                AudioPlayer.Source = null;
            }
            catch (Exception) { }
        }

        private void AudioSource_Starting(MediaStreamSource sender, MediaStreamSourceStartingEventArgs args)
        {
            args.Request.SetActualStartPosition(audioTimestamp);
        }

        private void AudioSource_SampleRequested(MediaStreamSource sender, MediaStreamSourceSampleRequestedEventArgs args)
        {
            if (!audioActive)
            {
                args.Request.Sample = null;
                return;
            }

            try
            {
                int frames = mel_read_audio(audioShorts, AudioChunkFrames);
                int byteCount;
                if (frames > 0)
                {
                    byteCount = frames * 4;
                    Buffer.BlockCopy(audioShorts, 0, audioBytes, 0, byteCount);
                }
                else
                {
                    frames = AudioSilenceFrames;
                    byteCount = frames * 4;
                    Array.Clear(audioBytes, 0, byteCount);
                }

                // Copy into a dedicated buffer because MediaStreamSample retains the IBuffer asynchronously.
                var chunk = new byte[byteCount];
                Buffer.BlockCopy(audioBytes, 0, chunk, 0, byteCount);

                var sample = MediaStreamSample.CreateFromBuffer(chunk.AsBuffer(), audioTimestamp);
                sample.Duration = TimeSpan.FromTicks((long)frames * TimeSpan.TicksPerSecond / audioSampleRate);
                audioTimestamp += sample.Duration;
                args.Request.Sample = sample;
            }
            catch (Exception)
            {
                args.Request.Sample = null;
            }
        }

        private void ReleaseAllInput()
        {
            try
            {
                for (int key = 0; key < 12; key++) mel_set_key(key, 0);
                mel_set_touch(0, 0, 0);
            }
            catch (Exception)
            {
                // Input is optional; never let it break emulation.
            }
        }

        // ---- On-screen DS buttons ----

        private void Key_PointerPressed(object sender, PointerRoutedEventArgs e)
        {
            SetKeyFromTag(sender, 1);
            Capture(sender as UIElement, e, true);
        }

        private void Key_PointerReleased(object sender, PointerRoutedEventArgs e)
        {
            SetKeyFromTag(sender, 0);
            Capture(sender as UIElement, e, false);
        }

        private static void Capture(UIElement element, PointerRoutedEventArgs e, bool capture)
        {
            if (element == null) return;
            try
            {
                if (capture) element.CapturePointer(e.Pointer);
                else element.ReleasePointerCapture(e.Pointer);
            }
            catch (Exception)
            {
                // Capturing is best-effort; the key state is already updated.
            }
        }

        private void SetKeyFromTag(object sender, int pressed)
        {
            var element = sender as FrameworkElement;
            if (element == null || element.Tag == null) return;
            int key;
            if (!int.TryParse(element.Tag.ToString(), out key)) return;
            try
            {
                mel_set_key(key, pressed);
                StatusText.Text = "Key " + key + (pressed == 1 ? " down" : " up");
            }
            catch (Exception) { }
        }

        // ---- Bottom-screen touch ----

        private void Screen_PointerPressed(object sender, PointerRoutedEventArgs e)
        {
            Capture(Screen, e, true);
            SetTouch(e, 1);
        }

        private void Screen_PointerMoved(object sender, PointerRoutedEventArgs e)
        {
            // Mouse hover fires PointerMoved with no contact; only drag while held.
            if (!e.Pointer.IsInContact) return;
            SetTouch(e, 1);
        }

        private void Screen_PointerReleased(object sender, PointerRoutedEventArgs e)
        {
            Capture(Screen, e, false);
            try { mel_set_touch(0, 0, 0); }
            catch (Exception) { }
        }

        private void SetTouch(PointerRoutedEventArgs e, int pressed)
        {
            try
            {
                // The Image uses Stretch=Uniform, so undo the letterboxing to get
                // the pixel inside the 256x384 frame, then offset into the lower
                // (touch) screen.
                double scale = Math.Min(Screen.ActualWidth / ScreenWidth, Screen.ActualHeight / ScreenHeight);
                if (scale <= 0) return;
                var p = e.GetCurrentPoint(Screen).Position;
                double offsetX = (Screen.ActualWidth - ScreenWidth * scale) / 2;
                double offsetY = (Screen.ActualHeight - ScreenHeight * scale) / 2;
                int x = (int)((p.X - offsetX) / scale);
                int y = (int)((p.Y - offsetY) / scale) - 192;

                if (x >= 0 && x < 256 && y >= 0 && y < 192)
                    mel_set_touch(x, y, pressed);
            }
            catch (Exception) { }
        }

        // ---- Per-ROM settings ----

        private static string GetRomKey(string fileName)
        {
            string key = Path.GetFileNameWithoutExtension(fileName ?? "");
            if (key.Length > 200) key = key.Substring(0, 200);
            return key;
        }

        private static bool GetAppBoolSetting(string key, bool defaultValue)
        {
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(key, out val) && val is bool)
                return (bool)val;
            return defaultValue;
        }

        private static bool LoadKeypadVisibility(string romKey)
        {
            bool defaultShow = GetAppBoolSetting(AppShowKeypadDefaultKey, true);
            if (string.IsNullOrEmpty(romKey)) return defaultShow;
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(RomKeypadPrefix + romKey, out val) && val is bool)
                return (bool)val;
            return defaultShow;
        }

        private static void SaveKeypadVisibility(string romKey, bool visible)
        {
            if (string.IsNullOrEmpty(romKey)) return;
            ApplicationData.Current.LocalSettings.Values[RomKeypadPrefix + romKey] = visible;
        }

        private void ApplyKeypadVisibility(bool visible)
        {
            KeypadPanel.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
            KeypadToggleItem.IsChecked = visible;
        }

        private void KeypadToggleItem_Click(object sender, RoutedEventArgs e)
        {
            bool visible = KeypadToggleItem.IsChecked;
            ApplyKeypadVisibility(visible);
            SaveKeypadVisibility(currentRomKey, visible);
        }

        private static int LoadFrameskip(string romKey)
        {
            if (string.IsNullOrEmpty(romKey)) return 0;
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(RomFrameskipPrefix + romKey, out val) && val is int)
            {
                int skip = (int)val;
                if (skip < 0) return 0;
                if (skip > 4) return 4;
                return skip;
            }
            return 0;
        }

        private static void SaveFrameskip(string romKey, int value)
        {
            if (string.IsNullOrEmpty(romKey)) return;
            ApplicationData.Current.LocalSettings.Values[RomFrameskipPrefix + romKey] = value;
        }

        private void ApplyFrameskip(int value)
        {
            frameskip = value;
            frameCounter = 0;
            Frameskip0Item.IsChecked = value == 0;
            Frameskip1Item.IsChecked = value == 1;
            Frameskip2Item.IsChecked = value == 2;
            Frameskip3Item.IsChecked = value == 3;
            Frameskip4Item.IsChecked = value == 4;
        }

        private void FrameskipItem_Click(object sender, RoutedEventArgs e)
        {
            var item = sender as FrameworkElement;
            if (item == null || item.Tag == null) return;
            int value;
            if (!int.TryParse(item.Tag.ToString(), out value)) return;
            ApplyFrameskip(value);
            SaveFrameskip(currentRomKey, value);
        }

        private void GamesButton_Click(object sender, RoutedEventArgs e)
        {
            navigatingAway = true;
            StopEmulation();
            Frame.BackStack.Clear();
            Frame.Navigate(typeof(StartPage));
        }

        private void CopyLogButton_Click(object sender, RoutedEventArgs e)
        {
            string path = Path.Combine(ApplicationData.Current.LocalFolder.Path, "native.log");
            if (!File.Exists(path))
            {
                StatusText.Text = "No emulator log yet. Open a ROM first.";
                return;
            }
            string text = File.ReadAllText(path);
            var package = new DataPackage();
            package.SetText(text);
            Clipboard.SetContent(package);
            StatusText.Text = "Emulator log copied (" + text.Length + " chars). Paste it in the chat.";
        }

        private void MainPage_Unloaded(object sender, RoutedEventArgs e)
        {
            navigatingAway = true;
            // Always detach, even if a pending OnNavigatedTo hadn't set running yet.
            StopAudio();
            running = false;
            CompositionTarget.Rendering -= OnRendering;
            mel_shutdown();
        }
    }
}
