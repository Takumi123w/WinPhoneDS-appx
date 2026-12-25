#include "pch.h"
#include "StartPage.h"
#include "MainPage.h"
#include "SettingsPage.h"
#include "NdsIconHelper.h"
#if __has_include("StartPage.g.cpp")
#include "StartPage.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::AccessCache;
using namespace winrt::Windows::Storage::Pickers;
using namespace winrt::Windows::UI;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Media;
using namespace winrt::Windows::UI::Xaml::Media::Imaging;
using namespace winrt::Windows::UI::Xaml::Navigation;

namespace winrt::MelonDsUwpCpp::implementation
{
    StartPage::StartPage()
    {
        InitializeComponent();
    }

    void StartPage::OnNavigatedTo(NavigationEventArgs const&)
    {
        Refresh();
    }

    void StartPage::AppSettingsButton_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        Frame().Navigate(xaml_typename<MelonDsUwpCpp::SettingsPage>());
    }

    void StartPage::Refresh()
    {
        auto items = RecentRoms::Load();
        RecentList().Items().Clear();
        m_iconImages.clear();
        EmptyText().Visibility(items.empty() ? Visibility::Visible : Visibility::Collapsed);

        for (auto const& rom : items)
        {
            // Build the same card layout in C++ (no C# binding runtime needed).
            auto card = Border();
            card.Background(SolidColorBrush(ColorHelper::FromArgb(255, 26, 26, 26)));
            card.BorderBrush(SolidColorBrush(ColorHelper::FromArgb(255, 45, 45, 45)));
            card.BorderThickness(Thickness(1, 1, 1, 1));
            card.CornerRadius(CornerRadius(10, 10, 10, 10));
            card.Padding(Thickness(10, 8, 10, 8));
            card.Margin(Thickness(0, 4, 0, 4));

            auto columns = Grid();
            auto c0 = ColumnDefinition(); c0.Width(GridLength(1, GridUnitType::Auto));
            auto c1 = ColumnDefinition(); c1.Width(GridLength(1, GridUnitType::Star));
            auto c2 = ColumnDefinition(); c2.Width(GridLength(1, GridUnitType::Auto));
            columns.ColumnDefinitions().Append(c0);
            columns.ColumnDefinitions().Append(c1);
            columns.ColumnDefinitions().Append(c2);

            auto iconBox = Border();
            iconBox.Width(40); iconBox.Height(40); iconBox.CornerRadius(CornerRadius(8, 8, 8, 8));
            iconBox.Background(SolidColorBrush(ColorHelper::FromArgb(255, 38, 38, 38)));
            iconBox.Margin(Thickness(0, 0, 12, 0));
            iconBox.VerticalAlignment(VerticalAlignment::Center);
            Grid::SetColumn(iconBox, 0);

            auto placeholder = TextBlock();
            placeholder.Text(L"\u25A3");
            placeholder.FontSize(20);
            placeholder.Foreground(SolidColorBrush(ColorHelper::FromArgb(255, 0, 171, 169)));
            placeholder.HorizontalAlignment(HorizontalAlignment::Center);
            placeholder.VerticalAlignment(VerticalAlignment::Center);

            auto iconImage = Image();
            iconImage.Width(32); iconImage.Height(32); iconImage.Stretch(Stretch::Uniform);
            iconImage.HorizontalAlignment(HorizontalAlignment::Center);
            iconImage.VerticalAlignment(VerticalAlignment::Center);
            iconImage.Visibility(Visibility::Collapsed);
            m_iconImages.emplace(rom.Token, iconImage);

            auto iconGrid = Grid();
            iconGrid.Children().Append(placeholder);
            iconGrid.Children().Append(iconImage);
            iconBox.Child(iconGrid);
            columns.Children().Append(iconBox);

            auto nameText = TextBlock();
            nameText.Text(rom.Name);
            nameText.FontSize(16);
            nameText.Foreground(SolidColorBrush(Colors::White()));
            nameText.TextTrimming(TextTrimming::CharacterEllipsis);
            nameText.VerticalAlignment(VerticalAlignment::Center);
            Grid::SetColumn(nameText, 1);
            columns.Children().Append(nameText);

            auto removeBorder = Border();
            removeBorder.Background(SolidColorBrush(ColorHelper::FromArgb(255, 179, 38, 30)));
            removeBorder.CornerRadius(CornerRadius(8, 8, 8, 8));
            removeBorder.Margin(Thickness(8, 0, 0, 0));
            removeBorder.VerticalAlignment(VerticalAlignment::Center);
            Grid::SetColumn(removeBorder, 2);

            auto removeButton = Button();
            removeButton.Content(box_value(L"\u2715"));
            removeButton.Tag(box_value(rom.Token));
            removeButton.Click({ this, &StartPage::RemoveRomButton_Click });
            removeButton.Background(SolidColorBrush(Colors::Transparent()));
            removeButton.BorderThickness(Thickness(0, 0, 0, 0));
            removeButton.Foreground(SolidColorBrush(Colors::White()));
            removeButton.FontSize(14);
            removeButton.FontWeight(FontWeights::Bold());
            removeButton.Width(34); removeButton.Height(34); removeButton.Padding(Thickness(0, 0, 0, 0));
            removeBorder.Child(removeButton);
            columns.Children().Append(removeBorder);

            card.Child(columns);

            auto item = ListViewItem();
            item.Content(card);
            item.Tag(box_value(rom.Token));
            item.HorizontalContentAlignment(HorizontalAlignment::Stretch);
            RecentList().Items().Append(item);
        }

        LoadIconsAsync(std::move(items));
    }

    fire_and_forget StartPage::LoadIconsAsync(std::vector<RecentRoms::Entry> items)
    {
        auto lifetime = get_strong();
        auto fal = StorageApplicationPermissions::FutureAccessList();
        for (auto const& rom : items)
        {
            try
            {
                StorageFile file = co_await fal.GetFileAsync(rom.Token);
                if (!file)
                    continue;
                auto bitmap = co_await ExtractNdsIconAsync(file);
                auto it = m_iconImages.find(rom.Token);
                if (bitmap && it != m_iconImages.end())
                {
                    it->second.Source(bitmap);
                    it->second.Visibility(Visibility::Visible);
                    // Hide the fallback glyph in the same icon grid.
                    auto parent = it->second.Parent().try_as<Grid>();
                    if (parent && parent.Children().Size() > 0)
                    {
                        if (auto glyph = parent.Children().GetAt(0).try_as<TextBlock>())
                            glyph.Visibility(Visibility::Collapsed);
                    }
                }
            }
            catch (...)
            {
                // Keep the fallback glyph if the ROM cannot be read right now.
            }
        }
    }

    void StartPage::OpenRomButton_Click(winrt::Windows::Foundation::IInspectable const&, RoutedEventArgs const&)
    {
        OpenRomAsync();
    }

    fire_and_forget StartPage::OpenRomAsync()
    {
        auto lifetime = get_strong();
        FileOpenPicker picker;
        picker.SuggestedStartLocation(PickerLocationId::DocumentsLibrary);
        picker.ViewMode(PickerViewMode::List);
        picker.FileTypeFilter().Append(L".nds");

        StorageFile file = co_await picker.PickSingleFileAsync();
        if (!file)
            co_return;

        hstring token = RecentRoms::Add(file);
        if (token.empty())
            co_return;
        Frame().Navigate(xaml_typename<MelonDsUwpCpp::MainPage>(), box_value(token));
    }

    void StartPage::RecentList_SelectionChanged(winrt::Windows::Foundation::IInspectable const&, SelectionChangedEventArgs const& e)
    {
        RecentList().SelectedItem(nullptr);
        if (e.AddedItems().Size() == 0)
            return;

        auto item = e.AddedItems().GetAt(0).try_as<ListViewItem>();
        if (!item)
            return;
        hstring token = unbox_value_or<hstring>(item.Tag(), L"");
        if (token.empty())
            return;

        SelectRomAsync(token);
    }

    fire_and_forget StartPage::SelectRomAsync(hstring const& token)
    {
        auto lifetime = get_strong();
        try
        {
            StorageFile file = co_await StorageApplicationPermissions::FutureAccessList().GetFileAsync(token);
            if (!file)
            {
                RecentRoms::Remove(token);
                Refresh();
                co_return;
            }
            RecentRoms::Touch(token);
            Frame().Navigate(xaml_typename<MelonDsUwpCpp::MainPage>(), box_value(token));
        }
        catch (...)
        {
            RecentRoms::Remove(token);
            Refresh();
        }
    }

    void StartPage::RemoveRomButton_Click(winrt::Windows::Foundation::IInspectable const& sender, RoutedEventArgs const&)
    {
        auto button = sender.try_as<FrameworkElement>();
        if (!button)
            return;
        hstring token = unbox_value_or<hstring>(button.Tag(), L"");
        if (token.empty())
            return;
        RecentRoms::Remove(token);
        Refresh();
    }
}
