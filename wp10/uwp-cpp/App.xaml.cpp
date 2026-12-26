#include "pch.h"
#include "App.xaml.h"
#include "App.g.hpp"
#include "StartPage.xaml.h"

using namespace Platform;
using namespace Windows::ApplicationModel;
using namespace Windows::ApplicationModel::Activation;
using namespace Windows::Storage;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Navigation;

namespace MelonDsUwpCpp
{
    App::App()
    {
        InitializeComponent();
        Suspending += ref new SuspendingEventHandler(this, &App::OnSuspending);

        // Direct C++ call into the statically linked melonDS core bridge.
        // No C# / .NET and no P/Invoke marshaling.
        try
        {
            std::string dataDir = ToUtf8(ApplicationData::Current->LocalFolder->Path);
            mel_set_data_dir(dataDir.c_str());
        }
        catch (...)
        {
            // The bridge will log to debug output only; emulation can still run.
        }
    }

    void App::OnLaunched(LaunchActivatedEventArgs^ args)
    {
        auto rootFrame = dynamic_cast<Frame^>(Window::Current->Content);
        if (!rootFrame)
        {
            rootFrame = ref new Frame();
            rootFrame->NavigationFailed += ref new NavigationFailedEventHandler(this, &App::OnNavigationFailed);
            Window::Current->Content = rootFrame;
        }

        if (!rootFrame->Content)
        {
            rootFrame->Navigate(StartPage::typeid, args->Arguments);
        }
        Window::Current->Activate();
    }

    void App::OnSuspending(Object^ sender, SuspendingEventArgs^ e)
    {
        auto deferral = e->SuspendingOperation->GetDeferral();
        deferral->Complete();
    }

    void App::OnNavigationFailed(Object^ sender, NavigationFailedEventArgs^ e)
    {
        std::wstring message = std::wstring(L"Failed to load Page ") + e->SourcePageType.Name->Data();
        throw ref new FailureException(ref new String(message.c_str()));
    }
}
