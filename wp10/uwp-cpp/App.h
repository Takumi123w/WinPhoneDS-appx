#pragma once

#include "pch.h"
#include "App.g.h"

namespace winrt::MelonDsUwpCpp::implementation
{
    struct App : AppT<App>
    {
        App();
        void OnLaunched(winrt::Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const& e);
        void OnSuspending(winrt::Windows::Foundation::IInspectable const& sender,
                          winrt::Windows::ApplicationModel::SuspendingEventArgs const& e);
        void OnNavigationFailed(winrt::Windows::Foundation::IInspectable const& sender,
                                winrt::Windows::UI::Xaml::Navigation::NavigationFailedEventArgs const& e);
    };
}

namespace winrt::MelonDsUwpCpp::factory_implementation
{
    struct App : AppT<App, implementation::App> {};
}
