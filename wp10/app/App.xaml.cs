using System;
using System.Runtime.InteropServices;
using Windows.ApplicationModel.Activation;
using Windows.Storage;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;

namespace winphoneds
{
    sealed partial class App : Application
    {
        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        private static extern void mel_set_data_dir([MarshalAs(UnmanagedType.LPStr)] string dir);

        public static string NativeInitError { get; private set; }

        public App()
        {
            this.InitializeComponent();
            try
            {
                // Done once per app launch: the bridge truncates native.log here.
                mel_set_data_dir(ApplicationData.Current.LocalFolder.Path);
            }
            catch (Exception ex)
            {
                NativeInitError = ex.GetType().Name + " " + ex.Message;
            }
        }

        protected override void OnLaunched(LaunchActivatedEventArgs e)
        {
            Frame rootFrame = Window.Current.Content as Frame;
            if (rootFrame == null)
            {
                rootFrame = new Frame();
                Window.Current.Content = rootFrame;
            }
            if (rootFrame.Content == null)
            {
                rootFrame.Navigate(typeof(StartPage), e.Arguments);
            }
            Window.Current.Activate();
        }
    }
}
