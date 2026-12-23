using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.WindowsRuntime;
using Windows.ApplicationModel.DataTransfer;
using Windows.Foundation;
using Windows.Media;
using Windows.Media.Audio;
using Windows.Media.Core;
using Windows.Media.MediaProperties;
using Windows.Media.Render;
using Windows.Storage;
using Windows.Storage.AccessCache;
using Windows.UI.Xaml;
using Windows.UI.Xaml.Controls;
using Windows.UI.Xaml.Input;
using Windows.UI.Xaml.Media;
using Windows.UI.Xaml.Media.Imaging;
using Windows.UI.Xaml.Navigation;

namespace winphoneds
{
    [ComImport]
    [Guid("5B0D3235-4DBA-4D44-865E-8F1D0E4FD04D")]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    internal unsafe interface IMemoryBufferByteAccess
    {
        void GetBuffer(out byte* buffer, out uint capacity);
    }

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
        private static extern void mel_set_render_mode(int mode);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_log_app([MarshalAs(UnmanagedType.LPStr)] string msg);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern int mel_gpu_init(IntPtr swapChainPanel);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_gpu_set_size(float widthDip, float heightDip);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern int mel_gpu_present();

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_gpu_shutdown();

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_shutdown();

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_set_key(int key, int pressed);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_set_touch(int x, int y, int pressed);

        [DllImport("melonds_bridge.dll", CallingConvention = CallingConvention.Cdecl)]
        private static extern void mel_set_audio_quality(int sampleRate, int interpolation);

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
        private const string AppRenderModeKey = "app_render_mode";
        private const string RenderModeCpu = "cpu";
        private const string RenderModeAngle = "angle";
        private const string AppPerfOverlayKey = "app_perf_overlay";
        private bool gpuPresenterActive;
        private bool angleForced;
        private bool perfOverlayEnabled = true;
        private readonly System.Diagnostics.Stopwatch perfWatch = new System.Diagnostics.Stopwatch();
        private readonly System.Diagnostics.Stopwatch perfSampleWatch = new System.Diagnostics.Stopwatch();
        private long perfLastReportTicks;
        private int perfFramesInWindow;
        private int perfDrawnInWindow;
        private double perfCpuMsAccum;
        private double perfGpuMsAccum;

        private readonly uint[] frame = new uint[ScreenWidth * ScreenHeight];
        private readonly byte[] frameBytes = new byte[ScreenWidth * ScreenHeight * 4];
        private readonly WriteableBitmap bitmap = new WriteableBitmap(ScreenWidth, ScreenHeight);
        private readonly short[] audioShorts = new short[AudioChunkFrames * 2];
        private readonly byte[] audioBytes = new byte[AudioChunkFrames * 4];
        private readonly byte[][] mssChunkPool = new byte[][]
        {
            new byte[AudioChunkFrames * 4],
            new byte[AudioChunkFrames * 4],
            new byte[AudioChunkFrames * 4],
            new byte[AudioChunkFrames * 4],
        };
        private int mssChunkIndex;
        private readonly short[] discardAudioShorts = new short[AudioChunkFrames * 2];
        private short[] graphAudioShorts = new short[4096 * 2];
        private short lastAudioL;
        private short lastAudioR;
        private MediaStreamSource audioSource;
        private AudioGraph audioGraph;
        private AudioFrameInputNode audioFrameInputNode;
        private AudioDeviceOutputNode audioDeviceOutputNode;
        private int audioSessionId;
        private uint audioSampleRate = 48000;
        private TimeSpan audioTimestamp;
        private volatile bool audioActive;
        private bool audioSyncEnabled = true;
        private int audioSyncMaxFrames;
        private bool running;
        private bool navigatingAway;
        private string currentRomKey;
        private const int FrameskipDynamic = -1;
        private const int MaxDynamicSkip = 4;
        private const double TargetFrameMs = 1000.0 / 60.0;
        private int frameskip = FrameskipDynamic;
        private int dynamicSkip;
        private int frameCounter;
        private readonly System.Diagnostics.Stopwatch frameWatch = new System.Diagnostics.Stopwatch();
        private const string RomKeypadPrefix = "rom_keypad_";
        private const string RomFrameskipPrefix = "rom_frameskip_";
        private const string AppShowKeypadDefaultKey = "app_show_keypad_default";
        private const string AppAudioEnabledKey = "app_audio_enabled";
        private const string AppAudioModeKey = "app_audio_mode";
        private const string AppAudioSyncKey = "app_audio_sync";
        private const string AppAudioLatencyMsKey = "app_audio_latency_ms";
        private const string AppAudioSampleRateKey = "app_audio_sample_rate";
        private const string AppAudioInterpKey = "app_audio_interpolation";
        private const string AudioModeMss = "mss";
        private const string AudioModeGraph = "audiograph";
        private const int DefaultAudioLatencyMs = 50;
        private const int DefaultAudioSampleRate = 48000;
        private const int DefaultAudioInterp = 0;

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
                var romIcon = await NdsIconHelper.ExtractIconAsync(copy);
                if (navigatingAway)
                {
                    mel_shutdown();
                    return;
                }
                if (romIcon != null)
                {
                    RomIconImage.Source = romIcon;
                    RomIconBorder.Visibility = Visibility.Visible;
                }
                else
                {
                    RomIconBorder.Visibility = Visibility.Collapsed;
                }
                if (!await InitRenderPresenterAsync())
                {
                    mel_shutdown();
                    return;
                }
                ApplyPerfOverlayVisibility(GetAppBoolSetting(AppPerfOverlayKey, true));
                perfSampleWatch.Restart();
                perfLastReportTicks = perfSampleWatch.ElapsedTicks;
                perfFramesInWindow = 0;
                perfDrawnInWindow = 0;
                perfCpuMsAccum = 0;
                perfGpuMsAccum = 0;
                StartAudio();
                StatusText.Text = source.Name;
                running = true;
                CompositionTarget.Rendering += OnRendering;
            }
            catch (Exception ex)
            {
                RecentRoms.Remove(token);
                string details = "Boot failed: " + ex.ToString();
                System.Diagnostics.Debug.WriteLine(details);
                // Write to the native melonDS log, one line at a time.
                foreach (string line in details.Split(new[] { "\r\n", "\n" }, StringSplitOptions.None))
                {
                    try { mel_log_app(line); }
                    catch (Exception) { }
                }
                try
                {
                    File.AppendAllText(
                        System.IO.Path.Combine(ApplicationData.Current.LocalFolder.Path, "boot-error.log"),
                        DateTime.Now.ToString("o") + " " + details + "\r\n");
                }
                catch (Exception) { }
                StatusText.Text = "Boot failed: " + ex.GetType().Name + " " + ex.Message;
            }
        }

        private void OnRendering(object sender, object e)
        {
            if (!running) return;

            if (audioActive && audioSyncEnabled && audioSyncMaxFrames > 0)
            {
                try
                {
                    if (mel_get_audio_size() > audioSyncMaxFrames)
                        return;
                }
                catch (Exception) { }
            }

            int activeSkip = frameskip == FrameskipDynamic ? dynamicSkip : frameskip;
            bool drawFrame = (frameCounter % (activeSkip + 1)) == 0;
            frameCounter++;

            if (frameskip == FrameskipDynamic)
                frameWatch.Restart();

            bool measurePerf = perfOverlayEnabled;
            if (measurePerf)
                perfWatch.Restart();

            try
            {
                mel_run_frame();
                if (drawFrame && !gpuPresenterActive)
                    mel_copy_frame(frame);
            }
            catch (Exception ex)
            {
                running = false;
                CompositionTarget.Rendering -= OnRendering;
                StatusText.Text = "Emulation stopped: " + ex.GetType().Name + " " + ex.Message;
                return;
            }

            if (measurePerf)
            {
                perfWatch.Stop();
                perfCpuMsAccum += perfWatch.Elapsed.TotalMilliseconds;
                perfFramesInWindow++;
            }

            if (drawFrame)
            {
                if (measurePerf)
                    perfWatch.Restart();

                if (gpuPresenterActive)
                {
                    if (mel_gpu_present() == 0)
                    {
                        if (angleForced)
                        {
                            // ANGLE was selected explicitly: stop with an error, no CPU fallback.
                            running = false;
                            CompositionTarget.Rendering -= OnRendering;
                            StatusText.Text = "ANGLE rendering failed. Choose another render mode in Settings.";
                            return;
                        }
                        SwitchToCpuPresenter();
                        mel_copy_frame(frame);
                        PresentCpuFrame();
                    }
                }
                else
                {
                    PresentCpuFrame();
                }

                if (measurePerf)
                {
                    perfWatch.Stop();
                    perfGpuMsAccum += perfWatch.Elapsed.TotalMilliseconds;
                    perfDrawnInWindow++;
                }
            }

            if (measurePerf)
            {
                long nowTicks = perfSampleWatch.ElapsedTicks;
                double windowSec = (nowTicks - perfLastReportTicks) / (double)System.Diagnostics.Stopwatch.Frequency;
                if (windowSec >= 0.5)
                {
                    double fps = perfFramesInWindow / windowSec;
                    double avgCpuMs = perfFramesInWindow > 0 ? perfCpuMsAccum / perfFramesInWindow : 0;
                    double cpuPct = Math.Min(999, (avgCpuMs / TargetFrameMs) * 100.0);
                    double avgGpuMs = perfDrawnInWindow > 0 ? perfGpuMsAccum / perfDrawnInWindow : 0;
                    double gpuPct = Math.Min(999, (avgGpuMs / TargetFrameMs) * 100.0);
                    string mode = gpuPresenterActive ? "D3D11" : "SW";

                    PerfOverlayText.Text = string.Format(
                        "FPS {0:0} | FS {1}\nCPU {2:0.0}ms ({3:0}%)\nGPU {4:0.0}ms ({5:0}%) {6}",
                        fps, activeSkip, avgCpuMs, cpuPct, avgGpuMs, gpuPct, mode);

                    perfLastReportTicks = nowTicks;
                    perfFramesInWindow = 0;
                    perfDrawnInWindow = 0;
                    perfCpuMsAccum = 0;
                    perfGpuMsAccum = 0;
                }
            }

            if (frameskip == FrameskipDynamic)
            {
                frameWatch.Stop();
                double elapsedMs = frameWatch.Elapsed.TotalMilliseconds;
                if (elapsedMs > TargetFrameMs * 1.15 && dynamicSkip < MaxDynamicSkip)
                    dynamicSkip++;
                else if (drawFrame && elapsedMs < TargetFrameMs * 0.85 && dynamicSkip > 0)
                    dynamicSkip--;
            }
        }

        private void PresentCpuFrame()
        {
            Buffer.BlockCopy(frame, 0, frameBytes, 0, frameBytes.Length);
            using (Stream stream = bitmap.PixelBuffer.AsStream())
            {
                stream.Seek(0, SeekOrigin.Begin);
                stream.Write(frameBytes, 0, frameBytes.Length);
            }
            bitmap.Invalidate();
        }

        private async System.Threading.Tasks.Task<bool> InitRenderPresenterAsync()
        {
            int renderMode = 1; // 0=CPU, 1=CPU+GPU (D3D11), 2=GPU (ANGLE)
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(AppRenderModeKey, out val) && val is string)
            {
                string modeStr = (string)val;
                if (string.Equals(modeStr, RenderModeCpu, StringComparison.OrdinalIgnoreCase))
                    renderMode = 0;
                else if (string.Equals(modeStr, RenderModeAngle, StringComparison.OrdinalIgnoreCase))
                    renderMode = 2;
            }

            try { mel_set_render_mode(renderMode); }
            catch (Exception) { }

            angleForced = renderMode == 2;

            if (renderMode == 0)
            {
                SwitchToCpuPresenter();
                return true;
            }

            Screen.Visibility = Visibility.Collapsed;
            GpuScreen.Visibility = Visibility.Visible;

            // ANGLE needs the SwapChainPanel laid out with a real size before
            // eglCreateWindowSurface, otherwise it fails with EGL_BAD_NATIVE_WINDOW.
            if (angleForced)
                await WaitForGpuScreenLayoutAsync();
            UpdateGpuScreenSize();

            gpuPresenterActive = TryInitGpuPresenter();
            if (!gpuPresenterActive && angleForced)
            {
                // One retry after a short delay in case the panel was still settling.
                await System.Threading.Tasks.Task.Delay(500);
                UpdateGpuScreenSize();
                gpuPresenterActive = TryInitGpuPresenter();
            }

            if (!gpuPresenterActive)
            {
                if (angleForced)
                {
                    // ANGLE was selected explicitly: report the failure, do not fall back.
                    try { mel_gpu_shutdown(); }
                    catch (Exception) { }
                    GpuScreen.Visibility = Visibility.Collapsed;
                    Screen.Visibility = Visibility.Visible;
                    StatusText.Text = "ANGLE failed to start. Choose another render mode in Settings.";
                    return false;
                }
                SwitchToCpuPresenter();
            }
            else
            {
                UpdateGpuScreenSize();
            }
            return true;
        }

        private bool TryInitGpuPresenter()
        {
            IntPtr panelPtr = IntPtr.Zero;
            try
            {
                panelPtr = Marshal.GetIUnknownForObject(GpuScreen);
                return mel_gpu_init(panelPtr) != 0;
            }
            catch (Exception)
            {
                return false;
            }
            finally
            {
                if (panelPtr != IntPtr.Zero)
                    Marshal.Release(panelPtr);
            }
        }

        private async System.Threading.Tasks.Task WaitForGpuScreenLayoutAsync()
        {
            // Do not use GpuScreen.IsLoaded: on this device it throws InvalidCastException
            // (SwapChainPanel cannot be cast to IFrameworkElement7). Instead wait, one
            // composition frame at a time, until the host has a real size (up to ~1 s).
            for (int i = 0; i < 60; i++)
            {
                if (ScreenHost.ActualWidth > 0 && ScreenHost.ActualHeight > 0)
                    return;

                var rendered = new System.Threading.Tasks.TaskCompletionSource<bool>();
                EventHandler<object> onRendering = null;
                onRendering = (s, e) => { CompositionTarget.Rendering -= onRendering; rendered.TrySetResult(true); };
                CompositionTarget.Rendering += onRendering;
                await rendered.Task;
            }
        }

        private void SwitchToCpuPresenter()
        {
            gpuPresenterActive = false;
            GpuScreen.Visibility = Visibility.Collapsed;
            Screen.Visibility = Visibility.Visible;
            try { mel_gpu_shutdown(); }
            catch (Exception) { }
        }

        private void ScreenHost_SizeChanged(object sender, SizeChangedEventArgs e)
        {
            UpdateGpuScreenSize();
        }

        private void UpdateGpuScreenSize()
        {
            double availW = ScreenHost.ActualWidth;
            double availH = ScreenHost.ActualHeight;
            if (availW <= 0 || availH <= 0) return;

            double scale = Math.Min(availW / ScreenWidth, availH / ScreenHeight);
            double w = Math.Max(1, Math.Floor(ScreenWidth * scale));
            double h = Math.Max(1, Math.Floor(ScreenHeight * scale));
            GpuScreen.Width = w;
            GpuScreen.Height = h;

            if (gpuPresenterActive)
            {
                try { mel_gpu_set_size((float)w, (float)h); }
                catch (Exception) { }
            }
        }

        private void ApplyPerfOverlayVisibility(bool visible)
        {
            perfOverlayEnabled = visible;
            PerfOverlay.Visibility = visible ? Visibility.Visible : Visibility.Collapsed;
            PerfOverlayToggleItem.IsChecked = visible;
        }

        private void PerfOverlayToggleItem_Click(object sender, RoutedEventArgs e)
        {
            bool visible = PerfOverlayToggleItem.IsChecked;
            ApplicationData.Current.LocalSettings.Values[AppPerfOverlayKey] = visible;
            ApplyPerfOverlayVisibility(visible);
        }

        private void StopEmulation()
        {
            StopAudio();
            if (!running) return;
            running = false;
            CompositionTarget.Rendering -= OnRendering;
        }

        // ---- Audio output (switchable: MediaStreamSource or AudioGraph) ----

        private void StartAudio()
        {
            StopAudio();
            string mode = LoadAudioMode();
            ApplyAudioModeChecks(mode);
            if (!GetAppBoolSetting(AppAudioEnabledKey, true)) return;

            try { mel_set_audio_quality(LoadAudioSampleRate(), LoadAudioInterpolation()); }
            catch (Exception) { }

            int rate = mel_get_audio_sample_rate();
            audioSampleRate = rate > 0 ? (uint)rate : 48000;
            audioSyncEnabled = GetAppBoolSetting(AppAudioSyncKey, true);
            audioSyncMaxFrames = (int)(audioSampleRate * Math.Max(LoadAudioLatencyMs(), 20) / 1000);
            audioSessionId++;
            int sessionId = audioSessionId;

            if (string.Equals(mode, AudioModeGraph, StringComparison.OrdinalIgnoreCase))
            {
                var _ = StartAudioGraphAsync(sessionId);
            }
            else
            {
                StartMediaStreamSourceAudio();
            }
        }

        private void StartMediaStreamSourceAudio()
        {
            try
            {
                audioTimestamp = TimeSpan.Zero;
                lastAudioL = 0;
                lastAudioR = 0;
                int latencyMs = audioSyncEnabled ? LoadAudioLatencyMs() : Math.Max(LoadAudioLatencyMs(), 60);

                var encoding = AudioEncodingProperties.CreatePcm(audioSampleRate, 2, 16);
                var descriptor = new AudioStreamDescriptor(encoding);
                audioSource = new MediaStreamSource(descriptor)
                {
                    BufferTime = TimeSpan.FromMilliseconds(latencyMs),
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

        private async System.Threading.Tasks.Task StartAudioGraphAsync(int sessionId)
        {
            try
            {
                int latencyMs = LoadAudioLatencyMs();
                var settings = new AudioGraphSettings(AudioRenderCategory.GameEffects);
                if (!audioSyncEnabled || latencyMs <= 50)
                {
                    settings.QuantumSizeSelectionMode = QuantumSizeSelectionMode.LowestLatency;
                }
                else if (latencyMs <= 100)
                {
                    settings.QuantumSizeSelectionMode = QuantumSizeSelectionMode.SystemDefault;
                }
                else
                {
                    settings.QuantumSizeSelectionMode = QuantumSizeSelectionMode.ClosestToDesired;
                    settings.DesiredSamplesPerQuantum = (int)(audioSampleRate * latencyMs / 1000);
                }

                var createResult = await AudioGraph.CreateAsync(settings);
                if (navigatingAway || sessionId != audioSessionId)
                {
                    if (createResult.Status == AudioGraphCreationStatus.Success && createResult.Graph != null)
                        createResult.Graph.Dispose();
                    return;
                }
                if (createResult.Status != AudioGraphCreationStatus.Success)
                {
                    StatusText.Text = "AudioGraph unavailable (" + createResult.Status + ")";
                    return;
                }

                var graph = createResult.Graph;
                var outputResult = await graph.CreateDeviceOutputNodeAsync();
                if (navigatingAway || sessionId != audioSessionId)
                {
                    graph.Dispose();
                    return;
                }
                if (outputResult.Status != AudioDeviceNodeCreationStatus.Success)
                {
                    graph.Dispose();
                    StatusText.Text = "AudioGraph output unavailable (" + outputResult.Status + ")";
                    return;
                }

                var nodeEncoding = AudioEncodingProperties.CreatePcm(audioSampleRate, 2, 32);
                nodeEncoding.Subtype = MediaEncodingSubtypes.Float;
                var inputNode = graph.CreateFrameInputNode(nodeEncoding);
                var outputNode = outputResult.DeviceOutputNode;
                inputNode.AddOutgoingConnection(outputNode);

                audioGraph = graph;
                audioFrameInputNode = inputNode;
                audioDeviceOutputNode = outputNode;
                audioActive = true;
                graph.QuantumStarted += AudioGraph_QuantumStarted;
                graph.Start();
            }
            catch (Exception ex)
            {
                if (sessionId == audioSessionId)
                {
                    StopAudio();
                    StatusText.Text = "AudioGraph failed: " + ex.GetType().Name;
                }
            }
        }

        private void TrimAudioBacklogForNonSync()
        {
            if (audioSyncEnabled || audioSyncMaxFrames <= 0) return;
            int maxQueued = Math.Max(audioSyncMaxFrames * 3, AudioChunkFrames * 4);
            for (int i = 0; i < 4; i++)
            {
                int queued = mel_get_audio_size();
                if (queued <= maxQueued) break;
                int toDrop = queued - maxQueued;
                if (toDrop > AudioChunkFrames) toDrop = AudioChunkFrames;
                if (mel_read_audio(discardAudioShorts, toDrop) <= 0) break;
            }
        }

        private unsafe void AudioGraph_QuantumStarted(AudioGraph sender, object args)
        {
            if (!audioActive) return;
            var inputNode = audioFrameInputNode;
            if (inputNode == null) return;

            try
            {
                TrimAudioBacklogForNonSync();

                int frames = sender.SamplesPerQuantum;
                if (frames <= 0) frames = AudioSilenceFrames;
                int totalSamples = frames * 2;
                if (graphAudioShorts.Length < totalSamples)
                    graphAudioShorts = new short[totalSamples];

                int readFrames = mel_read_audio(graphAudioShorts, frames);
                int readSamples = readFrames > 0 ? readFrames * 2 : 0;
                if (readFrames > 0)
                {
                    lastAudioL = graphAudioShorts[(readFrames - 1) * 2];
                    lastAudioR = graphAudioShorts[(readFrames - 1) * 2 + 1];
                }

                uint byteSize = (uint)(totalSamples * sizeof(float));
                var audioFrame = new AudioFrame(byteSize);
                using (var buffer = audioFrame.LockBuffer(AudioBufferAccessMode.Write))
                using (var reference = buffer.CreateReference())
                {
                    byte* dataInBytes;
                    uint capacityInBytes;
                    ((IMemoryBufferByteAccess)reference).GetBuffer(out dataInBytes, out capacityInBytes);
                    float* outSamples = (float*)dataInBytes;
                    int maxFloats = (int)(capacityInBytes / sizeof(float));
                    int count = totalSamples < maxFloats ? totalSamples : maxFloats;

                    if (!audioSyncEnabled && readSamples < count)
                    {
                        for (int i = 0; i < readSamples; i++)
                            outSamples[i] = graphAudioShorts[i] / 32768.0f;
                        for (int i = readSamples; i + 1 < count; i += 2)
                        {
                            lastAudioL = (short)((lastAudioL * 15) >> 4);
                            lastAudioR = (short)((lastAudioR * 15) >> 4);
                            outSamples[i] = lastAudioL / 32768.0f;
                            outSamples[i + 1] = lastAudioR / 32768.0f;
                        }
                    }
                    else
                    {
                        for (int i = 0; i < count; i++)
                            outSamples[i] = i < readSamples ? graphAudioShorts[i] / 32768.0f : 0.0f;
                    }
                }
                inputNode.AddFrame(audioFrame);
            }
            catch (Exception)
            {
                // Ignore transient errors inside real-time audio callback.
            }
        }

        private void StopAudio()
        {
            audioActive = false;
            audioSessionId++;

            if (audioGraph != null)
            {
                audioGraph.QuantumStarted -= AudioGraph_QuantumStarted;
                try { audioGraph.Stop(); }
                catch (Exception) { }
                try { audioGraph.Dispose(); }
                catch (Exception) { }
                audioGraph = null;
            }
            audioFrameInputNode = null;
            audioDeviceOutputNode = null;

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
                TrimAudioBacklogForNonSync();

                int targetFrames = AudioChunkFrames;
                int readFrames = mel_read_audio(audioShorts, targetFrames);
                int frames;
                int byteCount;

                if (readFrames > 0)
                {
                    lastAudioL = audioShorts[(readFrames - 1) * 2];
                    lastAudioR = audioShorts[(readFrames - 1) * 2 + 1];
                    if (readFrames < targetFrames)
                    {
                        // Pad partial chunk with smooth decay so MediaStreamSample duration stays constant.
                        for (int i = readFrames; i < targetFrames; i++)
                        {
                            lastAudioL = (short)((lastAudioL * 15) >> 4);
                            lastAudioR = (short)((lastAudioR * 15) >> 4);
                            audioShorts[i * 2] = lastAudioL;
                            audioShorts[i * 2 + 1] = lastAudioR;
                        }
                    }
                    frames = targetFrames;
                    byteCount = frames * 4;
                    Buffer.BlockCopy(audioShorts, 0, audioBytes, 0, byteCount);
                }
                else
                {
                    frames = audioSyncEnabled ? AudioSilenceFrames : AudioChunkFrames;
                    byteCount = frames * 4;
                    if (!audioSyncEnabled)
                    {
                        for (int i = 0; i < frames; i++)
                        {
                            lastAudioL = (short)((lastAudioL * 15) >> 4);
                            lastAudioR = (short)((lastAudioR * 15) >> 4);
                            audioShorts[i * 2] = lastAudioL;
                            audioShorts[i * 2 + 1] = lastAudioR;
                        }
                        Buffer.BlockCopy(audioShorts, 0, audioBytes, 0, byteCount);
                    }
                    else
                    {
                        Array.Clear(audioBytes, 0, byteCount);
                    }
                }

                // Rotate a fixed buffer pool to avoid GC allocations on every audio callback.
                var chunk = mssChunkPool[mssChunkIndex];
                mssChunkIndex = (mssChunkIndex + 1) & 3;
                Buffer.BlockCopy(audioBytes, 0, chunk, 0, byteCount);

                var sample = MediaStreamSample.CreateFromBuffer(chunk.AsBuffer(0, byteCount), audioTimestamp);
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
            FrameworkElement target = gpuPresenterActive ? (FrameworkElement)GpuScreen : Screen;
            Capture(target, e, true);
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
            FrameworkElement target = gpuPresenterActive ? (FrameworkElement)GpuScreen : Screen;
            Capture(target, e, false);
            try { mel_set_touch(0, 0, 0); }
            catch (Exception) { }
        }

        private void SetTouch(PointerRoutedEventArgs e, int pressed)
        {
            try
            {
                FrameworkElement target = gpuPresenterActive ? (FrameworkElement)GpuScreen : Screen;
                double w = target.ActualWidth;
                double h = target.ActualHeight;
                if (w <= 0 || h <= 0) return;

                var p = e.GetCurrentPoint(target).Position;
                int x, y;
                if (gpuPresenterActive)
                {
                    // GpuScreen's swap chain is scaled directly to fill (w, h) in DIPs.
                    x = (int)(p.X * ScreenWidth / w);
                    y = (int)(p.Y * ScreenHeight / h) - 192;
                }
                else
                {
                    // Undo any letterboxing on the Stretch="Uniform" Image to get the pixel
                    // inside the 256x384 frame, then offset into the lower (touch) screen.
                    double scale = Math.Min(w / ScreenWidth, h / ScreenHeight);
                    if (scale <= 0) return;
                    double offsetX = (w - ScreenWidth * scale) / 2;
                    double offsetY = (h - ScreenHeight * scale) / 2;
                    x = (int)((p.X - offsetX) / scale);
                    y = (int)((p.Y - offsetY) / scale) - 192;
                }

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
            if (string.IsNullOrEmpty(romKey)) return FrameskipDynamic;
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(RomFrameskipPrefix + romKey, out val) && val is int)
            {
                int skip = (int)val;
                if (skip < FrameskipDynamic) return FrameskipDynamic;
                if (skip > 4) return 4;
                return skip;
            }
            return FrameskipDynamic;
        }

        private static void SaveFrameskip(string romKey, int value)
        {
            if (string.IsNullOrEmpty(romKey)) return;
            ApplicationData.Current.LocalSettings.Values[RomFrameskipPrefix + romKey] = value;
        }

        private void ApplyFrameskip(int value)
        {
            frameskip = value;
            dynamicSkip = 0;
            frameCounter = 0;
            FrameskipDynamicItem.IsChecked = value == FrameskipDynamic;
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

        private static int LoadAudioSampleRate()
        {
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(AppAudioSampleRateKey, out val) && val is int)
            {
                int rate = (int)val;
                if (rate == 22050 || rate == 32768 || rate == 44100 || rate == 48000)
                    return rate;
            }
            return DefaultAudioSampleRate;
        }

        private static int LoadAudioInterpolation()
        {
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(AppAudioInterpKey, out val) && val is int)
            {
                int interp = (int)val;
                if (interp >= 0 && interp <= 3)
                    return interp;
            }
            return DefaultAudioInterp;
        }

        private static int LoadAudioLatencyMs()
        {
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(AppAudioLatencyMsKey, out val) && val is int)
            {
                int ms = (int)val;
                if (ms >= 20 && ms <= 200)
                    return ms;
            }
            return DefaultAudioLatencyMs;
        }

        private static string LoadAudioMode()
        {
            object val;
            if (ApplicationData.Current.LocalSettings.Values.TryGetValue(AppAudioModeKey, out val) && val is string)
            {
                string mode = (string)val;
                if (string.Equals(mode, AudioModeGraph, StringComparison.OrdinalIgnoreCase))
                    return AudioModeGraph;
            }
            return AudioModeMss;
        }

        private static void SaveAudioMode(string mode)
        {
            ApplicationData.Current.LocalSettings.Values[AppAudioModeKey] = mode;
        }

        private void ApplyAudioModeChecks(string mode)
        {
            bool useGraph = string.Equals(mode, AudioModeGraph, StringComparison.OrdinalIgnoreCase);
            AudioModeMssItem.IsChecked = !useGraph;
            AudioModeGraphItem.IsChecked = useGraph;
        }

        private void AudioModeItem_Click(object sender, RoutedEventArgs e)
        {
            var item = sender as FrameworkElement;
            string mode = (item != null && item.Tag != null) ? item.Tag.ToString() : AudioModeMss;
            if (!string.Equals(mode, AudioModeGraph, StringComparison.OrdinalIgnoreCase))
                mode = AudioModeMss;
            SaveAudioMode(mode);
            ApplyAudioModeChecks(mode);
            if (running)
            {
                StartAudio();
                StatusText.Text = "Audio: " + (mode == AudioModeGraph ? "AudioGraph" : "MediaStreamSource");
            }
        }

        private void GamesButton_Click(object sender, RoutedEventArgs e)
        {
            navigatingAway = true;
            StopEmulation();
            Frame.BackStack.Clear();
            Frame.Navigate(typeof(StartPage));
        }

        private void LogButton_Click(object sender, RoutedEventArgs e)
        {
            string path = Path.Combine(ApplicationData.Current.LocalFolder.Path, "native.log");
            if (!File.Exists(path))
            {
                LogText.Text = "No emulator log yet. Open a ROM first.";
            }
            else
            {
                LogText.Text = File.ReadAllText(path);
            }
            CopyLogButton.Content = "Copy";
            LogOverlay.Visibility = Visibility.Visible;
        }

        private void CloseLogButton_Click(object sender, RoutedEventArgs e)
        {
            LogOverlay.Visibility = Visibility.Collapsed;
        }

        private void CopyLogButton_Click(object sender, RoutedEventArgs e)
        {
            string path = Path.Combine(ApplicationData.Current.LocalFolder.Path, "native.log");
            if (!File.Exists(path))
            {
                LogText.Text = "No emulator log yet. Open a ROM first.";
                return;
            }
            string text = File.ReadAllText(path);
            var package = new DataPackage();
            package.SetText(text);
            Clipboard.SetContent(package);
            CopyLogButton.Content = "Copied!";
            StatusText.Text = "Emulator log copied (" + text.Length + " chars). Paste it in the chat.";
        }

        private void MainPage_Unloaded(object sender, RoutedEventArgs e)
        {
            navigatingAway = true;
            // Always detach, even if a pending OnNavigatedTo hadn't set running yet.
            StopAudio();
            running = false;
            CompositionTarget.Rendering -= OnRendering;
            try { mel_gpu_shutdown(); }
            catch (Exception) { }
            mel_shutdown();
        }
    }
}
