#pragma once

#include "pch.h"
#include "App.g.h"

namespace MelonDsUwpCpp
{
    public ref class App sealed
    {
    internal:
        App();

    protected:
        virtual void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs^ args) override;

    private:
        void OnSuspending(Platform::Object^ sender, Windows::ApplicationModel::SuspendingEventArgs^ e);
        void OnNavigationFailed(Platform::Object^ sender,
                                Windows::UI::Xaml::Navigation::NavigationFailedEventArgs^ e);
    };
}
