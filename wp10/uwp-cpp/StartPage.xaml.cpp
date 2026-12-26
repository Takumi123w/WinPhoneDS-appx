#include "pch.h"
#include "StartPage.xaml.h"
#include "MainPage.xaml.h"
#include "SettingsPage.xaml.h"
#include "NdsIconHelper.h"

using namespace concurrency;
using namespace Platform;
using namespace Windows::Foundation;
using namespace Windows::Storage;
using namespace Windows::Storage::AccessCache;
using namespace Windows::Storage::Pickers;
using namespace Windows::UI;
using namespace Windows::UI::Core;
using namespace Windows::UI::Xaml::Media::Imaging;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Media;
using namespace Windows::UI::Xaml::Navigation;

namespace MelonDsUwpCpp
{
    namespace
    {
        Thickness MakeThickness(double left, double top, double right, double bottom)
        {
            Thickness t;
            t.Left = left;
            t.Top = top;
            t.Right = right;
            t.Bottom = bottom;
            return t;
        }

        CornerRadius MakeCorner(double radius)
        {
            CornerRadius c;
            c.TopLeft = radius;
            c.TopRight = radius;
            c.BottomRight = radius;
            c.BottomLeft = radius;
            return c;
        }

        GridLength MakeGridLength(double value, GridUnitType type)
        {
            return GridLength(value, type);
        }

        SolidColorBrush^ Brush(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
        {
            return ref new SolidColorBrush(ColorHelper::FromArgb(a, r, g, b));
        }

        String^ TagOrNull(Object^ sender)
        {
            auto element = dynamic_cast<FrameworkElement^>(sender);
            return element ? dynamic_cast<String^>(element->Tag) : nullptr;
        }
    }

    StartPage::StartPage()
    {
        InitializeComponent();
    }

    void StartPage::OnNavigatedTo(NavigationEventArgs^)
    {
        Refresh();
    }

    void StartPage::AppSettingsButton_Click(Object^, RoutedEventArgs^)
    {
        Frame->Navigate(SettingsPage::typeid);
    }

    void StartPage::Refresh()
    {
        auto items = RecentRoms::Load();
        RecentList->Items->Clear();
        m_iconImages.clear();
        EmptyText->Visibility = items.empty() ? Windows::UI::Xaml::Visibility::Visible : Windows::UI::Xaml::Visibility::Collapsed;

        for (auto const& rom : items)
        {
            // Build the same card layout in C++ (no C# binding runtime needed).
            auto card = ref new Border();
            card->Background = Brush(255, 26, 26, 26);
            card->BorderBrush = Brush(255, 45, 45, 45);
            card->BorderThickness = MakeThickness(1, 1, 1, 1);
            card->CornerRadius = MakeCorner(10);
            card->Padding = MakeThickness(10, 8, 10, 8);
            card->Margin = MakeThickness(0, 4, 0, 4);

            auto columns = ref new Grid();
            auto c0 = ref new ColumnDefinition(); c0->Width = MakeGridLength(1, GridUnitType::Auto);
            auto c1 = ref new ColumnDefinition(); c1->Width = MakeGridLength(1, GridUnitType::Star);
            auto c2 = ref new ColumnDefinition(); c2->Width = MakeGridLength(1, GridUnitType::Auto);
            columns->ColumnDefinitions->Append(c0);
            columns->ColumnDefinitions->Append(c1);
            columns->ColumnDefinitions->Append(c2);

            auto iconBox = ref new Border();
            iconBox->Width = 40; iconBox->Height = 40; iconBox->CornerRadius = MakeCorner(8);
            iconBox->Background = Brush(255, 38, 38, 38);
            iconBox->Margin = MakeThickness(0, 0, 12, 0);
            iconBox->VerticalAlignment = Windows::UI::Xaml::VerticalAlignment::Center;
            Grid::SetColumn(iconBox, 0);

            auto placeholder = ref new TextBlock();
            placeholder->Text = ref new String(L"\u25A3");
            placeholder->FontSize = 20;
            placeholder->Foreground = Brush(255, 0, 171, 169);
            placeholder->HorizontalAlignment = Windows::UI::Xaml::HorizontalAlignment::Center;
            placeholder->VerticalAlignment = Windows::UI::Xaml::VerticalAlignment::Center;

            auto iconImage = ref new Image();
            iconImage->Width = 32; iconImage->Height = 32; iconImage->Stretch = Windows::UI::Xaml::Media::Stretch::Uniform;
            iconImage->HorizontalAlignment = Windows::UI::Xaml::HorizontalAlignment::Center;
            iconImage->VerticalAlignment = Windows::UI::Xaml::VerticalAlignment::Center;
            iconImage->Visibility = Windows::UI::Xaml::Visibility::Collapsed;
            m_iconImages.emplace(ToWide(rom.Token), iconImage);

            auto iconGrid = ref new Grid();
            iconGrid->Children->Append(placeholder);
            iconGrid->Children->Append(iconImage);
            iconBox->Child = iconGrid;
            columns->Children->Append(iconBox);

            auto nameText = ref new TextBlock();
            nameText->Text = rom.Name;
            nameText->FontSize = 16;
            nameText->Foreground = ref new SolidColorBrush(Colors::White);
            nameText->TextTrimming = TextTrimming::CharacterEllipsis;
            nameText->VerticalAlignment = Windows::UI::Xaml::VerticalAlignment::Center;
            Grid::SetColumn(nameText, 1);
            columns->Children->Append(nameText);

            auto removeBorder = ref new Border();
            removeBorder->Background = Brush(255, 179, 38, 30);
            removeBorder->CornerRadius = MakeCorner(8);
            removeBorder->Margin = MakeThickness(8, 0, 0, 0);
            removeBorder->VerticalAlignment = Windows::UI::Xaml::VerticalAlignment::Center;
            Grid::SetColumn(removeBorder, 2);

            auto removeButton = ref new Button();
            removeButton->Content = ref new String(L"\u2715");
            removeButton->Tag = rom.Token;
            removeButton->Click += ref new RoutedEventHandler(this, &StartPage::RemoveRomButton_Click);
            removeButton->Background = ref new SolidColorBrush(Colors::Transparent);
            removeButton->BorderThickness = MakeThickness(0, 0, 0, 0);
            removeButton->Foreground = ref new SolidColorBrush(Colors::White);
            removeButton->FontSize = 14;
            removeButton->FontWeight = Windows::UI::Text::FontWeights::Bold;
            removeButton->Width = 34; removeButton->Height = 34;
            removeButton->Padding = MakeThickness(0, 0, 0, 0);
            removeBorder->Child = removeButton;
            columns->Children->Append(removeBorder);

            card->Child = columns;

            auto item = ref new ListViewItem();
            item->Content = card;
            item->Tag = rom.Token;
            item->HorizontalContentAlignment = Windows::UI::Xaml::HorizontalAlignment::Stretch;
            RecentList->Items->Append(item);
        }

        LoadIconsAsync(items);
    }

    void StartPage::LoadIconsAsync(std::vector<RecentRoms::Entry> items)
    {
        StartPage^ self = this;
        for (auto const& rom : items)
        {
            String^ token = rom.Token;
            create_task(StorageApplicationPermissions::FutureAccessList->GetFileAsync(token),
                        task_continuation_context::use_current())
                .then([self, token](StorageFile^ file) -> task<WriteableBitmap^>
            {
                if (!file)
                    return task_from_result<WriteableBitmap^>(nullptr);
                return ExtractNdsIconAsync(file);
            }, task_continuation_context::use_current())
                .then([self, token](task<WriteableBitmap^> t)
            {
                try
                {
                    WriteableBitmap^ bitmap = t.get();
                    auto it = self->m_iconImages.find(ToWide(token));
                    if (bitmap && it != self->m_iconImages.end())
                    {
                        it->second->Source = bitmap;
                        it->second->Visibility = Windows::UI::Xaml::Visibility::Visible;
                        // Hide the fallback glyph in the same icon grid.
                        auto parent = dynamic_cast<Grid^>(it->second->Parent);
                        if (parent && parent->Children->Size > 0)
                        {
                            auto glyph = dynamic_cast<TextBlock^>(parent->Children->GetAt(0));
                            if (glyph)
                                glyph->Visibility = Windows::UI::Xaml::Visibility::Collapsed;
                        }
                    }
                }
                catch (...)
                {
                    // Keep the fallback glyph if the ROM cannot be read right now.
                }
            }, task_continuation_context::use_current());
        }
    }

    namespace
    {
        // XAML ContentDialog on the UI thread; never let error reporting fault the app.
        void ShowRomOpenError(CoreDispatcher^ dispatcher, std::wstring const& message)
        {
            try
            {
                auto show = [message]()
                {
                    try
                    {
                        auto dialog = ref new ContentDialog();
                        dialog->Title = ref new String(L"Open ROM");
                        dialog->Content = ToPlatform(message);
                        dialog->PrimaryButtonText = ref new String(L"OK");
                        dialog->ShowAsync();
                    }
                    catch (...)
                    {
                    }
                };
                if (dispatcher)
                    dispatcher->RunAsync(CoreDispatcherPriority::Normal, ref new DispatchedHandler(show));
                else
                    show();
            }
            catch (...)
            {
            }
        }
    }

    void StartPage::OpenRomButton_Click(Object^, RoutedEventArgs^)
    {
        try
        {
            OpenRomAsync();
        }
        catch (Platform::Exception^ ex)
        {
            ShowRomOpenError(Dispatcher, L"Open ROM failed: " + ToWide(ex->Message));
        }
        catch (...)
        {
            ShowRomOpenError(Dispatcher, L"Open ROM failed for an unknown reason.");
        }
    }

    void StartPage::OpenRomAsync()
    {
        StartPage^ self = this;
        CoreDispatcher^ dispatcher = Dispatcher;
        task<StorageFile^> pickTask;
        try
        {
            // Same picker setup as the working C# frontend. Keep the picker in a
            // member so it stays alive until PickSingleFileAsync completes; on
            // Windows 10 Mobile, releasing it while the picker is opening kills
            // the app before any continuation can run.
            FileOpenPicker^ picker = ref new FileOpenPicker();
            picker->SuggestedStartLocation = PickerLocationId::DocumentsLibrary;
            picker->ViewMode = PickerViewMode::List;
            picker->FileTypeFilter->Append(ref new String(L".nds"));
            m_picker = picker;
            // Apartment-aware task created on the UI STA: the continuation runs
            // on the UI thread by default, with no explicit context override.
            pickTask = create_task(picker->PickSingleFileAsync());
        }
        catch (Platform::Exception^ ex)
        {
            m_picker = nullptr;
            ShowRomOpenError(dispatcher, L"Could not open the file picker: " + ToWide(ex->Message));
            return;
        }
        catch (...)
        {
            m_picker = nullptr;
            ShowRomOpenError(dispatcher, L"Could not open the file picker.");
            return;
        }

        // self->m_picker keeps the picker alive until the operation completes.
        // Dispatch the completion back onto the XAML UI thread so accessing
        // m_picker, Dispatcher, and Frame->Navigate never hits RPC_E_WRONG_THREAD
        // if PPL resumes the task on a worker thread.
        pickTask.then([self, dispatcher](task<StorageFile^> t)
        {
            StorageFile^ file = nullptr;
            std::wstring errorMsg;
            try
            {
                file = t.get();
            }
            catch (Platform::Exception^ ex)
            {
                errorMsg = L"Open ROM failed: " + ToWide(ex->Message);
            }
            catch (...)
            {
                errorMsg = L"Open ROM failed for an unknown reason.";
            }

            auto complete = [self, dispatcher, file, errorMsg]()
            {
                self->m_picker = nullptr;
                if (!errorMsg.empty())
                {
                    ShowRomOpenError(dispatcher, errorMsg);
                    return;
                }
                if (!file)
                    return; // user cancelled the picker
                try
                {
                    self->FinishOpenRom(file);
                }
                catch (Platform::Exception^ ex)
                {
                    ShowRomOpenError(dispatcher, L"Open ROM failed: " + ToWide(ex->Message));
                }
                catch (...)
                {
                    ShowRomOpenError(dispatcher, L"Open ROM failed for an unknown reason.");
                }
            };

            if (dispatcher)
                dispatcher->RunAsync(CoreDispatcherPriority::Normal, ref new DispatchedHandler(complete));
            else
                complete();
        });
    }

    void StartPage::FinishOpenRom(StorageFile^ file)
    {
        CoreDispatcher^ dispatcher = Dispatcher;
        if (!file)
            return;

        String^ fileType = file->FileType;
        if (!fileType || _wcsicmp(fileType->Data(), L".nds") != 0)
        {
            ShowRomOpenError(dispatcher, L"Please choose a .nds ROM file.");
            return;
        }

        String^ token = RecentRoms::Add(file);
        if (!token || token->Length() == 0)
        {
            ShowRomOpenError(dispatcher, L"Could not remember this ROM. Try again.");
            return;
        }

        if (!Frame)
        {
            ShowRomOpenError(dispatcher, L"Could not open the game screen.");
            return;
        }
        Frame->Navigate(MainPage::typeid, token);
    }

    void StartPage::RecentList_SelectionChanged(Object^, SelectionChangedEventArgs^ e)
    {
        RecentList->SelectedItem = nullptr;
        if (e->AddedItems->Size == 0)
            return;

        auto item = dynamic_cast<ListViewItem^>(e->AddedItems->GetAt(0));
        if (!item)
            return;
        String^ token = dynamic_cast<String^>(item->Tag);
        if (!token || token->Length() == 0)
            return;

        SelectRomAsync(token);
    }

    void StartPage::SelectRomAsync(String^ token)
    {
        StartPage^ self = this;
        create_task(StorageApplicationPermissions::FutureAccessList->GetFileAsync(token),
                    task_continuation_context::use_current())
            .then([self, token](task<StorageFile^> t)
        {
            try
            {
                StorageFile^ file = t.get();
                if (!file)
                {
                    RecentRoms::Remove(token);
                    self->Refresh();
                    return;
                }
                RecentRoms::Touch(token);
                self->Frame->Navigate(MainPage::typeid, token);
            }
            catch (...)
            {
                RecentRoms::Remove(token);
                self->Refresh();
            }
        }, task_continuation_context::use_current());
    }

    void StartPage::RemoveRomButton_Click(Object^ sender, RoutedEventArgs^)
    {
        String^ token = TagOrNull(sender);
        if (!token || token->Length() == 0)
            return;
        RecentRoms::Remove(token);
        Refresh();
    }
}
