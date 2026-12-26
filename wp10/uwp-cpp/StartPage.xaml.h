#pragma once

#include "pch.h"
#include "StartPage.g.h"
#include "RecentRoms.h"

namespace MelonDsUwpCpp
{
    public ref class StartPage sealed
    {
    public:
        StartPage();
        void OnNavigatedTo(Windows::UI::Xaml::Navigation::NavigationEventArgs^ e) override;

    private:
        void AppSettingsButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void OpenRomButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);
        void RecentList_SelectionChanged(Platform::Object^ sender,
                                         Windows::UI::Xaml::Controls::SelectionChangedEventArgs^ e);
        void RemoveRomButton_Click(Platform::Object^ sender, Windows::UI::Xaml::RoutedEventArgs^ e);

        static void SehOpenRom(StartPage^ page, bool* ok);
        void OpenRomAsync();
        void FinishOpenRom(Windows::Storage::StorageFile^ file);
        void SelectRomAsync(Platform::String^ token);
        void LoadIconsAsync(std::vector<RecentRoms::Entry> items);
        void Refresh();

        std::map<std::wstring, Windows::UI::Xaml::Controls::Image^> m_iconImages;
        // Keep the picker alive for the whole PickSingleFileAsync operation.
        Windows::Storage::Pickers::FileOpenPicker^ m_picker;
    };
}
