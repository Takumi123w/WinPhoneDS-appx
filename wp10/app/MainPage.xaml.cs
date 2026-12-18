using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.WindowsRuntime;
using Windows.ApplicationModel.DataTransfer;
using Windows.Storage;
using Windows.Storage.Pickers;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Media;
using Windows.UI.Xaml.Media.Imaging;

namespace LumiaApp
{
    public sealed partial class MainPage : Page
    {
        // Native bridge (melonds_bridge.dll) built from wp10/bridge.
        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern void mel_set_data_dir([MarshalAs(UnmanagedType.LPStr)] string dir);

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

        // Both DS screens stacked: 256 x 192 top, then 256 x 192 bottom.
        private const int ScreenWidth = 256;
        private const int ScreenHeight = 384;

        private readonly uint[] frame = new uint[ScreenWidth * ScreenHeight];
        private readonly WriteableBitmap bitmap = new WriteableBitmap(ScreenWidth, ScreenHeight);
        private bool running;

        public MainPage()
        {
            this.InitializeComponent();
            Screen.Source = bitmap;
            this.Unloaded += MainPage_Unloaded;
            try
            {
                mel_set_data_dir(ApplicationData.Current.LocalFolder.Path);
                StatusText.Text = "Ready. Open a .nds ROM.";
            }
            catch (Exception ex)
            {
                // Shown on screen instead of crashing, so the failure is visible.
                StatusText.Text = "Native bridge failed: " + ex.GetType().Name + " " + ex.Message;
            }
        }

        private async void OpenRomButton_Click(object sender, RoutedEventArgs e)
        {
            var picker = new FileOpenPicker();
            picker.SuggestedStartLocation = PickerLocationId.DocumentsLibrary;
            picker.FileTypeFilter.Add(".nds");

            StorageFile file = await picker.PickSingleFileAsync();
            if (file == null) return;

            // Copy into app storage so the native side can open it by path.
            StorageFile copy = await file.CopyAsync(
                ApplicationData.Current.LocalFolder, "game.nds", NameCollisionOption.ReplaceExisting);

            StopEmulation();
            int result;
            try
            {
                mel_set_save_name(Path.GetFileNameWithoutExtension(file.Name));
                result = mel_boot_rom(copy.Path);
            }
            catch (Exception ex)
            {
                StatusText.Text = "Boot failed: " + ex.GetType().Name + " " + ex.Message;
                return;
            }
            if (result != 0)
            {
                StatusText.Text = "Failed to load ROM (code " + result + ")";
                return;
            }

            // Make sure no control is stuck down from a previous game.
            ReleaseAllInput();

            StatusText.Text = file.Name;
            running = true;
            CompositionTarget.Rendering += OnRendering;
        }

        private void OnRendering(object sender, object e)
        {
            if (!running) return;

            try
            {
                mel_run_frame();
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
            if (!running) return;
            running = false;
            CompositionTarget.Rendering -= OnRendering;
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
                // Visible confirmation that the key event reached the bridge.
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
            StopEmulation();
            mel_shutdown();
        }
    }
}
