#include "pch.h"
#include "App.h"
#if __has_include("App.g.cpp")
#include "App.g.cpp"
#endif
#include "MainPage.h"
#include "StartPage.h"

using namespace winrt;
using namespace winrt::Windows::ApplicationModel;
using namespace winrt::Windows::ApplicationModel::Activation;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Navigation;

namespace winrt::MelonDsUwpCpp::implementation
{
    App::App()
    {
        InitializeComponent();
        Suspending({ this, &App::OnSuspending });

#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
        UnhandledException([](winrt::Windows::Foundation::IInspectable const&, UnhandledExceptionEventArgs const& e) {
            if (IsDebuggerPresent())
            {
                auto message = e.Message();
                (void)message;
                __debugbreak();
            }
        });
#endif

        // Direct C++ call into the statically linked melonDS core bridge.
        // No C# / .NET and no P/Invoke marshaling.
        try
        {
            std::string dataDir = winrt::to_string(ApplicationData::Current().LocalFolder().Path());
            mel_set_data_dir(dataDir.c_str());
        }
        catch (...)
        {
            // The bridge will log to debug output only; emulation can still run.
        }
    }

    void App::OnLaunched(LaunchActivatedEventArgs const& e)
    {
        auto rootFrame = Window::Current().Content().try_as<Frame>();
        if (!rootFrame)
        {
            rootFrame = Frame();
            rootFrame.NavigationFailed({ this, &App::OnNavigationFailed });
            Window::Current().Content(rootFrame);
        }

        if (!rootFrame.Content())
        {
            rootFrame.Navigate(xaml_typename<MelonDsUwpCpp::StartPage>(), box_value(e.Arguments()));
        }
        Window::Current().Activate();
    }

    void App::OnSuspending(winrt::Windows::Foundation::IInspectable const&, SuspendingEventArgs const& e)
    {
        auto deferral = e.SuspendingOperation().GetDeferral();
        deferral.Complete();
    }

    void App::OnNavigationFailed(winrt::Windows::Foundation::IInspectable const&, NavigationFailedEventArgs const& e)
    {
        throw hresult_error(E_FAIL, hstring(L"Failed to load Page ") + e.SourcePageType().Name);
    }
}
