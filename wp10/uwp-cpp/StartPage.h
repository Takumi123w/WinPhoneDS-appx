#pragma once

#include "pch.h"
#include "StartPage.g.h"
#include "RecentRoms.h"

namespace winrt::MelonDsUwpCpp::implementation
{
    struct StartPage : StartPageT<StartPage>
    {
        StartPage();

        void OnNavigatedTo(winrt::Windows::UI::Xaml::Navigation::NavigationEventArgs const& e);
        void AppSettingsButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                     winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void OpenRomButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                 winrt::Windows::UI::Xaml::RoutedEventArgs const& e);
        void RecentList_SelectionChanged(
            winrt::Windows::Foundation::IInspectable const& sender,
            winrt::Windows::UI::Xaml::Controls::SelectionChangedEventArgs const& e);

    private:
        winrt::fire_and_forget OpenRomAsync();
        winrt::fire_and_forget SelectRomAsync(winrt::hstring const& token);
        winrt::fire_and_forget LoadIconsAsync(std::vector<RecentRoms::Entry> items);
        void Refresh();
        void RemoveRomButton_Click(winrt::Windows::Foundation::IInspectable const& sender,
                                   winrt::Windows::UI::Xaml::RoutedEventArgs const& e);

        std::map<winrt::hstring, winrt::Windows::UI::Xaml::Controls::Image> m_iconImages;
    };
}

namespace winrt::MelonDsUwpCpp::factory_implementation
{
    struct StartPage : StartPageT<StartPage, implementation::StartPage> {};
}
