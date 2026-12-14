// ==WindhawkMod==
// @id              china-holidays-offline
// @name            China Holidays (Offline)
// @name:zh-CN      中国放假与补班（离线）
// @description     Show Chinese holidays and adjusted workdays in the Windows 11 calendar using a built-in schedule.
// @description:zh-CN 在 Windows 11 任务栏日历中标记中国放假日和补班日，数据内置，插件不联网。
// @version         1.0.0
// @author          dcsmf (original), iwtem (offline adaptation)
// @github          https://github.com/iwtem
// @include         ShellExperienceHost.exe
// @include         ShellHost.exe
// @architecture    x86-64
// @compilerOptions -lole32 -loleaut32 -lruntimeobject
// @license         GPL-3.0-only
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
请在 Windows 设置的「时间和语言 → 日期和时间 → 在任务栏中显示其他日历」
中选择「简体中文（农历）」。放假日显示蓝色节日名，补班日显示红色「补班」。
仅标注下方年度表中的日期。更新年度表后需重新编译。请勿同时启用原版插件。
*/
// ==/WindhawkModReadme==

// Modified 2026-12-14. Offline derivative of dcsmf's Chinese Holiday Calendar 1.0.
// ramensoftware/windhawk-mods@e7a09ebf5fe30a8385441d1fa34ea4ccc77983da
// Replaced online feeds, generic rules and lunar conversion with the official schedule.
//
// The way the calendar window is found - hooking CreateWindowInBand(Ex), running on the
// window's own UI thread and walking the XAML tree from Window::Current() - follows the
// "Agenda in Calendar View" mod by lonfro, which is licensed under GPL-3.0:
//
//   Copyright (C) 2026 lonfro
//
// The helper which runs code on another window's thread is taken from the "Windows 11
// Notification Center Styler" mod by m417z, also GPL-3.0:
//
//   Copyright (C) 2026 m417z
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 3 of the License.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.

#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

#undef GetCurrentTime

#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.h>

thread_local bool g_initializedForThread;

// What this mod deliberately does not do: it is not a consumer of the XAML Diagnostics
// TAP (InitializeXamlDiagnosticsEx). Only one consumer of it can be active in a process
// at a time, so a mod which uses it stops working as soon as the next one is enabled -
// and the popular styling mods of this very process (Windows 11 Notification Center
// Styler, for one) are consumers. The calendar window is reached the way "Agenda in
// Calendar View" does it instead: CreateWindowInBand(Ex) and ShowWindow are hooked, the
// mod runs on the window's own UI thread, and the XAML tree is read from
// Window::Current() there (see CollectDayItemsOnCurrentThread).

////////////////////////////////////////////////////////////////////////////////

#pragma region winrt_hpp

#include <Unknwn.h>

#include <winrt/base.h>
#include <winrt/Windows.UI.Xaml.Controls.h>

// forward declare namespaces we alias
namespace winrt {
    namespace Windows {
        namespace Foundation {}
        namespace UI::Xaml {}
    }
}

// alias some long namespaces for convenience
namespace wf = winrt::Windows::Foundation;
namespace wuc = winrt::Windows::UI::Core;
namespace wux = winrt::Windows::UI::Xaml;

#pragma endregion  // winrt_hpp

#include <windhawk_utils.h>

////////////////////////////////////////////////////////////////////////////////

#include <chrono>
#include <cstdlib>
#include <cwctype>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Media.h>

namespace wuxc = winrt::Windows::UI::Xaml::Controls;
namespace wuxd = winrt::Windows::UI::Xaml::Data;
namespace wuxm = winrt::Windows::UI::Xaml::Media;

// 年度数据。每行包含起止日期（含首尾，YYYYMMDD）和显示内容。
// 跨月的假期按月份拆分。只有补班日写“补班”。日期按升序排列。
struct ScheduleEntry {
    int first;
    int last;
    const wchar_t* label;
};

constexpr ScheduleEntry kSchedule[] = {
    // 国办发明电〔2025〕7号
    {20260101, 20260103, L"元旦"},
    {20260104, 20260104, L"补班"},
    {20260214, 20260214, L"补班"},
    {20260215, 20260223, L"春节"},
    {20260228, 20260228, L"补班"},
    {20260404, 20260406, L"清明节"},
    {20260501, 20260505, L"劳动节"},
    {20260509, 20260509, L"补班"},
    {20260619, 20260621, L"端午节"},
    {20260920, 20260920, L"补班"},
    {20260925, 20260927, L"中秋节"},
    {20261001, 20261007, L"国庆节"},
    {20261010, 20261010, L"补班"},
    // 国办发明电〔2026〕10号
    {20270101, 20270103, L"元旦"},
    {20270131, 20270131, L"补班"},
    {20270205, 20270213, L"春节"},
    {20270214, 20270214, L"补班"},
    {20270403, 20270405, L"清明节"},
    {20270501, 20270505, L"劳动节"},
    {20270508, 20270508, L"补班"},
    {20270609, 20270609, L"端午节"},
    {20270915, 20270915, L"中秋节"},
    {20270926, 20270926, L"补班"},
    {20271001, 20271007, L"国庆节"},
    {20271009, 20271009, L"补班"},
};

constexpr bool ValidSchedule() {
    int previous = 0;
    for (const auto& row : kSchedule) {
        if (row.first <= previous || row.last < row.first ||
            row.first / 100 != row.last / 100 || !row.label[0]) {
            return false;
        }
        const auto y = row.first / 10000;
        const auto m = row.first / 100 % 100;
        const bool leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
        const int days[] = {0, 31, leap ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (y < 1900 || y > 9999 || m < 1 || m > 12 ||
            row.first % 100 == 0 || row.last % 100 > days[m]) {
            return false;
        }
        previous = row.last;
    }
    return true;
}
static_assert(ValidSchedule(), "Check date order, ranges and overlapping holidays");

constexpr const wchar_t* HolidayLabel(int key) {
    for (const auto& row : kSchedule) {
        if (key < row.first) break;
        if (key <= row.last) return row.label;
    }
    return L"";
}

std::wstring TrimWhitespace(std::wstring const& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && iswspace(text[begin])) {
        begin++;
    }
    while (end > begin && iswspace(text[end - 1])) {
        end--;
    }
    return text.substr(begin, end - begin);
}

int32_t MakeDateKey(int year, int month, int day) {
    return year * 10000 + month * 100 + day;
}

void SweepDayItems();
void StartSweepTimer();
bool CalendarIsShownNow();
std::atomic<bool> g_shuttingDown{false};
////////////////////////////////////////////////////////////////////////////////
// Calendar UI

////////////////////////////////////////////////////////////////////////////////
// Looking inside a day cell

// The date a day cell stands for.
//
// CalendarViewDayItem.Date is a Windows.Foundation.DateTime: 100 ns ticks since 1601, with
// no zone attached, so the same value can be read in two ways, and the two differ by the
// local UTC offset:
//
//   * the ticks name local midnight of the date the cell was made for, which is what the
//     shell does when it fills a cell for a calendar date;
//   * the ticks name midnight UTC of that date.
//
// Which one Windows uses cannot be observed on this machine, and does not have to be: the
// choice below is right either way, in every time zone.
//
//   * On or east of UTC, the local reading is the cell's date under both readings of the
//     ticks. With local midnight it is the date itself, and with midnight UTC the local
//     time of 00:00Z is still the same date in the same zone (an hour or more of the same
//     day, never the day before).
//   * West of UTC, the UTC reading is the cell's date under both. With midnight UTC it is
//     the date itself, and with local midnight the two readings name the same date anyway:
//     local midnight lies behind UTC, but less than a day behind.
//
// So "west of UTC ? the UTC date : the local date" is right in all four combinations, and
// it is a property of the cell alone - nothing is remembered and nothing is guessed, which
// also means a day cell the shell is still filling in cannot be read against a day number
// left over from the date it had before.
//
// Which side of UTC the machine is on is taken from the two readings of this very value,
// not from the time zone of the process: the local wall clock is behind the UTC wall clock
// exactly when the offset is negative, and the difference carries the offset in force on
// that date, daylight saving included.
//
// A conversion which fails returns 0, and the caller skips that cell: writing nothing is
// better than writing the wrong date.
int32_t DateKeyFromDateTime(wf::DateTime const& dateTime) {
    ULARGE_INTEGER uli;
    uli.QuadPart = static_cast<ULONGLONG>(dateTime.time_since_epoch().count());

    FILETIME fileTime;
    fileTime.dwLowDateTime = uli.LowPart;
    fileTime.dwHighDateTime = uli.HighPart;

    SYSTEMTIME systemTimeUtc{};
    if (!FileTimeToSystemTime(&fileTime, &systemTimeUtc)) {
        return 0;
    }

    SYSTEMTIME systemTimeLocal{};
    if (!SystemTimeToTzSpecificLocalTime(nullptr, &systemTimeUtc,
                                         &systemTimeLocal)) {
        return 0;
    }

    // Both wall-clock readings as ticks: the local one is behind the UTC one exactly when
    // this machine is west of UTC on that date.
    auto ticksOf = [](SYSTEMTIME const& systemTime, ULONGLONG& ticks) -> bool {
        FILETIME fileTimeOfSystemTime{};
        if (!SystemTimeToFileTime(&systemTime, &fileTimeOfSystemTime)) {
            return false;
        }
        ULARGE_INTEGER value;
        value.LowPart = fileTimeOfSystemTime.dwLowDateTime;
        value.HighPart = fileTimeOfSystemTime.dwHighDateTime;
        ticks = value.QuadPart;
        return true;
    };

    ULONGLONG localTicks = 0;
    ULONGLONG utcTicks = 0;
    if (!ticksOf(systemTimeLocal, localTicks) || !ticksOf(systemTimeUtc, utcTicks)) {
        return 0;
    }

    const SYSTEMTIME& date =
        localTicks < utcTicks ? systemTimeUtc : systemTimeLocal;
    return MakeDateKey(date.wYear, date.wMonth, date.wDay);
}

// The name the Windows 11 calendar gives the text block which holds the lunar date,
// solar term or festival name. This is the only block the mod writes into: a build
// which does not have it is left alone instead of guessed at.
constexpr PCWSTR kLunarTextBlockName = L"LunarTextBlock";

struct FoundElement {
    wux::DependencyObject element{nullptr};
    int depth = 0;
};

// Walks the visual tree of a day cell. The limits (256 elements, 24 levels) are purely
// defensive and are never reached by a cell of three or four elements; what they guard
// against is an element being destroyed by the shell while the walk is in progress.
void CollectDescendants(wux::DependencyObject const& root,
                        std::vector<FoundElement>& out) {
    out.push_back({root, 0});

    for (size_t i = 0; i < out.size() && i < 256; i++) {
        wux::DependencyObject current = out[i].element;
        int depth = out[i].depth;
        if (!current || depth > 24) {
            continue;
        }

        int count = 0;
        try {
            count = wuxm::VisualTreeHelper::GetChildrenCount(current);
        } catch (...) {
            continue;
        }

        for (int childIndex = 0; childIndex < count; childIndex++) {
            wux::DependencyObject child = nullptr;
            try {
                child = wuxm::VisualTreeHelper::GetChild(current, childIndex);
            } catch (...) {
                continue;
            }
            if (!child) {
                continue;
            }
            out.push_back({child, depth + 1});
        }
    }
}

std::wstring ElementName(wux::DependencyObject const& element) {
    if (auto frameworkElement = element.try_as<wux::FrameworkElement>()) {
        try {
            return frameworkElement.Name().c_str();
        } catch (...) {
        }
    }
    return {};
}

std::wstring ElementText(wuxc::TextBlock const& textBlock) {
    try {
        return TrimWhitespace(textBlock.Text().c_str());
    } catch (...) {
        return {};
    }
}

// Whether the element is laid out and visible. A collapsed or not-yet-measured
// element is not a line the calendar is showing.
bool IsElementVisible(wux::DependencyObject const& element) {
    auto frameworkElement = element.try_as<wux::FrameworkElement>();
    if (!frameworkElement) {
        return false;
    }
    try {
        if (frameworkElement.Visibility() != wux::Visibility::Visible ||
            frameworkElement.Opacity() <= 0) {
            return false;
        }
        return frameworkElement.ActualWidth() > 0 && frameworkElement.ActualHeight() > 0;
    } catch (...) {
        return false;
    }
}

// Whether the shell has filled the day cell in at all. A day item which was just
// created has no content yet, and there is nothing to report about it.
bool DayItemHasContent(wuxc::CalendarViewDayItem const& item) {
    try {
        return wuxm::VisualTreeHelper::GetChildrenCount(item) > 0;
    } catch (...) {
    }
    return false;
}

// Finds the text block which holds the shell's lunar/solar-term text. Only a
// non-empty block Windows names "LunarTextBlock" is accepted; a text block picked
// by its font size or contents would be a guess, and an empty template is not a
// line the calendar is showing.
//
// This is done again on every pass rather than remembered: the shell takes the
// text blocks out of a day item and puts new ones in when it reuses the item for
// another month, and a text block which is no longer in the calendar takes an
// update to nowhere. A day cell has three or four children, so walking it is
// cheap.
wuxc::TextBlock FindLabelTextBlock(wuxc::CalendarViewDayItem const& item,
                                   void* preferredId) {
    std::vector<FoundElement> descendants;
    CollectDescendants(item, descendants);

    wuxc::TextBlock named = nullptr;
    for (const auto& found : descendants) {
        auto textBlock = found.element.try_as<wuxc::TextBlock>();
        if (!textBlock || ElementName(textBlock) != kLunarTextBlockName) {
            continue;
        }
        // A named block which has no text is not a usable second line yet: the
        // shell may not have filled the cell in, or this build may keep an empty
        // template here. Writing a holiday name into it would put text into a
        // line the calendar is not showing.
        if (ElementText(textBlock).empty()) {
            continue;
        }
        if (!IsElementVisible(textBlock)) {
            continue;
        }
        // The block the mod wrote to before wins while it is still there, so that
        // what was written there is not written a second time.
        if (preferredId && winrt::get_abi(textBlock) == preferredId) {
            return textBlock;
        }
        if (!named) {
            named = textBlock;
        }
    }
    return named;
}

////////////////////////////////////////////////////////////////////////////////
// The state of the day cells

// The state of one day cell. The shell recycles day items and replaces the text
// blocks inside them, so the state is kept here and looked up by the day item's
// identity instead of by remembering the elements themselves.
struct DayCell {
    winrt::weak_ref<wuxc::CalendarViewDayItem> item{nullptr};
    // The text block the mod writes to, and the callback which notices the shell
    // writing its own lunar text over the mod's holiday name.
    winrt::weak_ref<wuxc::TextBlock> label{nullptr};
    void* labelId = nullptr;
    int64_t labelChangedToken = 0;
    // The date this state was computed for. A day item which now shows another
    // date was filled in by the shell again, so the per-date state is refreshed.
    int32_t key = 0;
    // The binding the shell's template had on Text before the mod replaced it with a
    // local value. Re-applying it lets the shell's own data source - ShortTitle or
    // LunarTitle - supply the text again instead of the mod writing it back.
    wuxd::BindingBase savedTextBinding{nullptr};
    bool hasSavedTextBinding = false;
    // The brush the label carried before the mod wrote its own colour, when it
    // carried one of its own, and whether it did at all. Held by a strong
    // reference: the shell drops its own reference to a brush once it is applied,
    // and a brush which is gone can't be put back.
    wuxm::Brush savedForeground{nullptr};
    bool hasSavedForeground = false;
    bool savedForegroundWasLocal = false;
    // The brush the mod itself wrote, if it wrote one. The colour on the label is
    // compared with this one to tell the mod's own colour from the colour of the
    // shell - two brushes which hold the same colour are still two brushes. The
    // reference stays alive, so the object it names can't be reused by another
    // brush and make a later comparison wrong.
    wuxm::Brush ownBrush{nullptr};
    // The text the mod wants the cell to show, if any: the mod's own text is told
    // from the shell's by this, both when the cell is recycled and when the shell
    // writes over it.
    std::wstring appliedText;
    // Whether the mod's colour is on the label right now. This belongs to the
    // label element rather than to the date: an element the shell reuses for
    // another month still carries the mod's brush.
    bool hadColor = false;
    int64_t dateChangedToken = 0;
    bool busy = false;
};

// A day item of this thread, with the identity it is tracked by. The walk comes across
// the same day item on every pass - a month change puts the same ones back into the
// calendar - so an item is tracked here only once.
struct TrackedDayItem {
    void* id = nullptr;
    winrt::weak_ref<wuxc::CalendarViewDayItem> item{nullptr};
};

// The most day items to keep an eye on. The walk finds every day item the calendar holds,
// and the calendar holds more than the six weeks a month view shows. A full list makes a
// pass drop the cells it found first, so the limit has to leave room for the tree; it is
// there for a shell which keeps day items alive in a pool the calendar no longer shows.
// A day item which is gone is released and dropped on the next pass, and one which is
// shown again is found again by the walk, and tracked again.
constexpr size_t kMaxTrackedDayItems = 512;

// The state of every day cell of this thread, keyed by the day item's identity.
// Two references to the same XAML element compare unequal, and the element's Tag
// belongs to the shell, so the raw interface pointer is what identifies a cell.
// The cells are held behind a pointer: adding a cell while another one is being
// worked on must not move it.
thread_local std::unordered_map<void*, std::unique_ptr<DayCell>> t_cells;
thread_local std::vector<TrackedDayItem> t_dayItems;
// The day item which owns a text block, so that a text change can be traced back
// to the cell it belongs to. The parent chain is not usable for this: the text
// block of a day cell reports no parent at all.
thread_local std::unordered_map<void*, winrt::weak_ref<wuxc::CalendarViewDayItem>>
    t_labelOwners;
// A day cell the mod could not find the named second-line block in is worth reporting
// once per thread.
thread_local bool t_loggedMissingTextBlock = false;
// Whether the shell's lunar line turned out to be a binding, reported once.
thread_local bool t_loggedTextBinding = false;
thread_local bool t_loggedRestoreBinding = false;
thread_local bool t_loggedNoTextBinding = false;

void LogMissingSecondLine() {
    if (!t_loggedMissingTextBlock) {
        t_loggedMissingTextBlock = true;
        Wh_Log(L"No lunar label. Check the additional calendar setting.");
    }
}

// Hitting the limit of tracked day items says that the shell is holding on to
// day items which the calendar no longer shows, which is worth reporting once.
thread_local bool t_loggedTrackLimit = false;
// Set by whatever a pass over a cell actually writes - the text, the colour, or the
// colour being taken back. SweepDayItems() uses it to tell "the shell is still rewriting
// the cells" from "nothing has happened for a while", which is what stops the timer again.
thread_local bool t_applyWrote = false;
// Set while a sweep sees a second-line text which is not the text the mod wrote
// for that cell - that is, a text the shell still owns. If a sweep finds cells
// without a holiday rule but no such text, the system's second line is gone and
// the mod's holiday names have to be taken off.
thread_local bool t_seenNativeSecondLine = false;
thread_local bool t_seenCellWithoutInfo = false;
// Whether the window which hosts the calendar of this thread is on screen. A closed
// flyout keeps its day cells alive and lets the shell empty their lunar text, which
// looks exactly like a calendar whose additional calendar was switched off. Only the
// window itself tells the two apart, and only a shown calendar may be read as "the
// second line is gone".
thread_local bool t_calendarShown = true;

void ApplyToDayItem(wuxc::CalendarViewDayItem const& item);

void* CellId(wuxc::CalendarViewDayItem const& item) {
    return winrt::get_abi(item);
}

DayCell& CellFor(wuxc::CalendarViewDayItem const& item) {
    std::unique_ptr<DayCell>& entry = t_cells[CellId(item)];
    if (entry && entry->item.get() != item) {
        // The day item this state was kept for is gone, and another one is
        // using its address: the state belongs to the old one.
        entry = nullptr;
    }
    if (!entry) {
        entry = std::make_unique<DayCell>();
        entry->item = winrt::make_weak(item);
    }
    return *entry;
}

// Remembers a day item the walk found. Finding a day item which is already tracked
// again only makes it the most recent one, so that the list holds the day items the
// calendar used last.
void TrackDayItem(wuxc::CalendarViewDayItem const& item) {
    void* id = winrt::get_abi(item);

    for (auto it = t_dayItems.begin(); it != t_dayItems.end(); ++it) {
        if (it->id != id) {
            continue;
        }
        if (it->item.get()) {
            TrackedDayItem tracked = *it;
            t_dayItems.erase(it);
            t_dayItems.push_back(tracked);
        } else {
            // The day item was released, and its address is in use again.
            it->item = winrt::make_weak(item);
        }
        return;
    }

    if (t_dayItems.size() >= kMaxTrackedDayItems) {
        if (!t_loggedTrackLimit) {
            t_loggedTrackLimit = true;
            Wh_Log(L"Tracking is at its limit of %zu day items",
                   kMaxTrackedDayItems);
        }
        t_dayItems.erase(t_dayItems.begin());
    }
    t_dayItems.push_back({id, winrt::make_weak(item)});
}

// Whether two brushes are the same object. This is what tells the mod's own colour
// apart from the colour of the shell: two brushes which hold the same colour are
// still two different brushes, and only the object shows which one it is.
bool SameBrush(wuxm::Brush const& left, wuxm::Brush const& right) {
    return left && right && winrt::get_abi(left) == winrt::get_abi(right);
}

// Whether the colour the label carries right now is the one the mod itself wrote.
// The effective value is compared rather than the local one: a local value which is
// not a brush (a binding, for example) resolves to the brush below and is never the
// mod's own, which is the answer this is used for.
bool IsOwnBrush(wuxc::TextBlock const& textBlock, wuxm::Brush const& ownBrush) {
    if (!ownBrush) {
        return false;
    }
    try {
        return SameBrush(textBlock.Foreground(), ownBrush);
    } catch (...) {
        return false;
    }
}

// The foreground is written only when it differs: a write which changes nothing
// still costs a layout pass, and it would count as a write for the sweep which is
// watching the shell rewrite the cells (see kSweepQuietTicksToStop).
// A new SolidColorBrush is created instead of the shell's brush being modified: the
// shell may share one brush between several elements of a template, and changing it
// would change them as well. The shell's own brush is kept as it is and put back on
// the day the mod stops marking the cell.
//
// The brush which is on the label afterwards is returned, so that the caller can
// tell the mod's own colour from the shell's later. A brush which was already
// there counts as the mod's own only when it is the very brush written before
// (previousOwn): claiming a brush of the shell's which happens to hold the same
// colour would clear the shell's own value on the day the mod stops marking.
wuxm::Brush SetForegroundIfDifferent(wuxc::TextBlock const& textBlock,
                                     winrt::Windows::UI::Color const& color,
                                     wuxm::Brush const& previousOwn) {
    try {
        if (auto current = textBlock.Foreground().try_as<wuxm::SolidColorBrush>()) {
            if (current.Color() == color) {
                return SameBrush(current, previousOwn) ? previousOwn : nullptr;
            }
        }
        wuxm::SolidColorBrush brush(color);
        textBlock.Foreground(brush);
        t_applyWrote = true;
        return brush;
    } catch (...) {
        return nullptr;
    }
}

// Remembers the colour the label carried before the mod wrote its own, once per
// label element. The value is read from the local-value store instead of by
// reading the property back: reading the property back gives the effective value,
// which is the mod's own brush once the shell has rewritten the text of a cell the
// mod has already coloured, and which would also be pinned as a local value of the
// label although it never was one.
//
// Why the local value is read: the shell's Foreground can be a local value written on
// the element, which is how the days of the neighbouring months are dimmed, or a style
// and inherited value, and telling those two apart is what keeps the restore from
// dropping the first one to the colour of its parent. A local value which is not a
// brush, a binding for instance, counts as no local value: the mod only has to take its
// own layer of colour off.
void SaveForeground(DayCell& cell, wuxc::TextBlock const& label) {
    if (cell.hasSavedForeground) {
        return;
    }
    try {
        // A brush of the mod's own is not an original colour: it is what an earlier
        // pass wrote, and saving it would make the mod put its own blue back on the
        // day the cell stops being a holiday. A recycled day item is what runs into
        // this, because the shell gives it its new date without touching a colour
        // the mod has already put on the label. Nothing is saved then, and a later
        // pass saves whatever the shell has set by the time it looks again; as long
        // as nothing was saved, the restore falls back to clearing the property.
        if (IsOwnBrush(label, cell.ownBrush)) {
            return;
        }
        wf::IInspectable value =
            label.ReadLocalValue(wuxc::TextBlock::ForegroundProperty());
        if (auto brush = value.try_as<wuxm::Brush>()) {
            cell.savedForeground = brush;
            cell.savedForegroundWasLocal = true;
        }
        cell.hasSavedForeground = true;
    } catch (...) {
        // Nothing was saved: the colour is then taken back by clearing the
        // property, which is what the cell falls back to anyway.
    }
}

// Puts the colour of the label back the way the shell had it. A label whose
// colour came from a local value gets that value back; a label which had none gets
// the property cleared, so that the style and the inheritance it used before apply
// again.
void RestoreForeground(wuxc::TextBlock const& label, DayCell const& cell) {
    try {
        // Only a colour the mod itself wrote is taken back. A value the shell has
        // set since - the dimmed colour of the days of the neighbouring months, for
        // example - is left alone: the mod's colour is already gone from the label
        // by then, and clearing the property would take the shell's own value away
        // with it.
        if (!IsOwnBrush(label, cell.ownBrush)) {
            return;
        }
        if (cell.savedForegroundWasLocal && cell.savedForeground) {
            label.Foreground(cell.savedForeground);
        } else {
            label.ClearValue(wuxc::TextBlock::ForegroundProperty());
        }
        t_applyWrote = true;
    } catch (...) {
    }
}

// Puts the shell's own text back. The calendar's LunarTextBlock is bound to the day
// model in the shell's template; writing a local value replaces that binding. Putting
// the binding back makes the shell's own data source supply the text again, which is
// the value the system would draw for its current calendar settings. Returns false when
// no binding was saved; the caller then takes the mod's text off instead.
bool RestoreLabelBinding(wuxc::TextBlock const& label, DayCell& cell) {
    if (!cell.hasSavedTextBinding || !cell.savedTextBinding) {
        return false;
    }

    try {
        label.SetBinding(wuxc::TextBlock::TextProperty(), cell.savedTextBinding);
        cell.savedTextBinding = nullptr;
        cell.hasSavedTextBinding = false;
        t_applyWrote = true;
        if (!t_loggedRestoreBinding) {
            t_loggedRestoreBinding = true;
            Wh_Log(L"Restored the second line by re-applying the shell's binding");
        }
        return true;
    } catch (...) {
        return false;
    }
}

// The shell's lunar text of a cell which was reused for another month is written
// after the mod has put the holiday name there, and that would take the name away
// again. The text callback is what catches it: when the text is not the one the
// mod wrote, the cell is applied to once more.
// The callback only applies to the cell once more; the real decisions are all in
// ApplyToDayItem, which refuses to re-enter while it is running, so the write the mod
// does itself does not come back as another change.
void OnLabelTextChanged(wux::DependencyObject const& sender) {
    auto it = t_labelOwners.find(winrt::get_abi(sender));
    if (it == t_labelOwners.end()) {
        return;
    }
    if (auto item = it->second.get()) {
        ApplyToDayItem(item);
        // The shell has just written its own text over the mod's: the moment the sweep
        // exists for, so it gets the full quiet period again.
        StartSweepTimer();
    }
}

void ApplyToDayItem(wuxc::CalendarViewDayItem const& item) {
    if (!item) {
        return;
    }

    int32_t key = DateKeyFromDateTime(item.Date());
    if (!key) {
        return;
    }

    DayCell& cell = CellFor(item);
    if (cell.busy) {
        return;
    }
    cell.busy = true;
    struct BusyGuard {
        bool& busy;
        ~BusyGuard() { busy = false; }
    } guard{cell.busy};

    // Read once per cell: only a calendar which is on screen may be read as "the
    // system's second line is gone". A closed flyout keeps the cells alive but lets
    // the shell empty their text, and clearing the mod's text then would wipe the
    // calendar the user is about to open.
    const bool calendarShown = CalendarIsShownNow();

    // A day item which now shows another date was filled in by the shell again. A
    // binding saved for the label element still applies and is kept; the colour state
    // stays too, because it belongs to the label element, which is still the same one
    // and still carries the mod's brush.
    //
    // The text the mod wrote is kept when a binding was saved: writing it as a local
    // value detached that binding, so the shell cannot update the line for the new date
    // until the binding is put back. Keeping appliedText lets the restore branch
    // recognise its own text and do that. Without a saved binding there is nothing to
    // put back, and the shell's own text is what the new date should show.
    //
    // The saved colour value is dropped, but the brush the mod wrote itself
    // (ownBrush) is kept: the shell re-templates a recycled cell for its new date
    // without touching a colour the mod has put there, so a value saved for the old
    // date may be stale, while ownBrush is what still tells the mod's own colour
    // from a colour the shell has set for the new date. That is what keeps
    // SaveForeground() from saving the mod's own blue as the original colour of the
    // new date, and RestoreForeground() from clearing a colour the shell has put
    // there in the meantime.
    if (cell.key != key) {
        cell.key = key;
        if (!cell.hasSavedTextBinding) {
            cell.appliedText.clear();
        }
        cell.savedForeground = nullptr;
        cell.hasSavedForeground = false;
        cell.savedForegroundWasLocal = false;
    }

    const std::wstring desired = HolidayLabel(key);
    const bool hasInfo = !desired.empty();

    // The shell recycles day items, and a recycled item keeps whatever the mod
    // put into it, so a new date is applied to as well.
    if (cell.dateChangedToken == 0) {
        try {
            cell.dateChangedToken = item.RegisterPropertyChangedCallback(
                wuxc::CalendarViewDayItem::DateProperty(),
                [](wux::DependencyObject const& sender,
                   wux::DependencyProperty const&) {
                    if (auto dayItem =
                            sender.try_as<wuxc::CalendarViewDayItem>()) {
                        ApplyToDayItem(dayItem);
                        StartSweepTimer();
                    }
                });
        } catch (...) {
            Wh_Log(L"Failed to register the date callback: %08X",
                   winrt::to_hresult());
        }
    }

    // The shell's named lunar/solar-term text block.
    wuxc::TextBlock label = FindLabelTextBlock(item, cell.labelId);
    if (!label) {
        if (calendarShown && !hasInfo && DayItemHasContent(item)) {
            t_seenCellWithoutInfo = true;
        }
        // Only a calendar which is on screen can be showing a stale holiday name.
        // A closed flyout keeps the cells alive but lets the shell empty their
        // second line, which must not be mistaken for the line being switched off.
        if (calendarShown) {
            // A block the mod wrote to before can still be in the cell while the
            // named block is gone, hidden or empty. Do not leave the holiday name
            // behind in it.
            if (auto previous = cell.label.get()) {
                if (!cell.appliedText.empty() &&
                    ElementText(previous) == cell.appliedText) {
                    try {
                        previous.Text(L"");
                        cell.appliedText.clear();
                        t_applyWrote = true;
                    } catch (...) {
                    }
                }
            }
            if (DayItemHasContent(item)) {
                LogMissingSecondLine();
            }
        }
        return;
    }

    // A text block which wasn't seen before: register the callback which notices
    // the shell writing its own text, so that the holiday name survives it.
    if (cell.label.get() != label) {
        if (auto previous = cell.label.get()) {
            if (!cell.appliedText.empty() &&
                ElementText(previous) == cell.appliedText) {
                try {
                    previous.Text(L"");
                    t_applyWrote = true;
                } catch (...) {
                }
            }
            if (cell.labelChangedToken) {
                try {
                    previous.UnregisterPropertyChangedCallback(
                        wuxc::TextBlock::TextProperty(), cell.labelChangedToken);
                } catch (...) {
                }
            }
            t_labelOwners.erase(winrt::get_abi(previous));
        }
        cell.labelChangedToken = 0;

        cell.label = winrt::make_weak(label);
        cell.labelId = winrt::get_abi(label);
        cell.appliedText.clear();
        cell.savedTextBinding = nullptr;
        cell.hasSavedTextBinding = false;
        cell.savedForeground = nullptr;
        cell.hasSavedForeground = false;
        cell.savedForegroundWasLocal = false;
        // A text block the shell has replaced carries no colour of the mod's, so
        // nothing of the mod is left on it to recognise or to take back.
        cell.ownBrush = nullptr;
        cell.hadColor = false;
        t_labelOwners[cell.labelId] = winrt::make_weak(item);

        try {
            cell.labelChangedToken = label.RegisterPropertyChangedCallback(
                wuxc::TextBlock::TextProperty(),
                [](wux::DependencyObject const& sender,
                   wux::DependencyProperty const&) {
                    OnLabelTextChanged(sender);
                });
        } catch (...) {
            Wh_Log(L"Failed to register the text callback: %08X",
                   winrt::to_hresult());
        }

    }

    std::wstring current = ElementText(label);
    if (calendarShown && !hasInfo) {
        t_seenCellWithoutInfo = true;
    }
    if (calendarShown && !current.empty() && current != cell.appliedText) {
        t_seenNativeSecondLine = true;
    }
    if (current.empty() && hasInfo) {
        // The shell can clear the line after the lookup above. An empty second
        // line is not a place to write a holiday name or a colour.
        if (calendarShown) {
            LogMissingSecondLine();
        }
        return;
    }

    if (!desired.empty() && current != desired) {
        if (current != cell.appliedText) {
            // Remember the binding the shell's text came from, before the local value
            // below replaces it. The shell writes this line through a binding to the
            // day model, so putting that binding back is what makes the shell supply
            // the text again.
            try {
                bool savedBinding = false;
                if (auto expression =
                        label.GetBindingExpression(
                            wuxc::TextBlock::TextProperty())) {
                    if (auto binding = expression.ParentBinding()) {
                        cell.savedTextBinding = binding;
                        cell.hasSavedTextBinding = true;
                        savedBinding = true;
                        if (!t_loggedTextBinding) {
                            t_loggedTextBinding = true;
                            Wh_Log(L"Saved native text binding");
                        }
                    }
                }
                if (!savedBinding && !t_loggedNoTextBinding) {
                    t_loggedNoTextBinding = true;
                    Wh_Log(L"Native text binding unavailable");
                }
            } catch (...) {
            }
        }
        try {
            label.Text(desired);
            cell.appliedText = desired;
            t_applyWrote = true;
        } catch (...) {
        }
    } else if (desired.empty() && !cell.appliedText.empty() &&
               current == cell.appliedText) {
        // The mod's text is not wanted any more: put the shell's binding back, or
        // take the text off when this build did not give the line a binding.
        if (!RestoreLabelBinding(label, cell)) {
            try {
                label.Text(L"");
                t_applyWrote = true;
            } catch (...) {
            }
        }
    }

    // Never claim a matching label that Windows supplied itself.
    if (desired.empty() || cell.appliedText != desired) {
        cell.appliedText.clear();
    }

    if (hasInfo) {
        const auto color = desired == L"补班"
            ? winrt::Windows::UI::Color{255, 247, 96, 93}
            : winrt::Windows::UI::Color{255, 78, 161, 255};
        SaveForeground(cell, label);
        cell.ownBrush = SetForegroundIfDifferent(label, color, cell.ownBrush);
        cell.hadColor = true;
    } else if (cell.hadColor) {
        RestoreForeground(label, cell);
        cell.hadColor = false;
    }

}

// Takes off the texts this mod wrote while the system's second line is no longer
// present. This is the fallback for a shell which leaves the last text in cells
// instead of clearing the line when the additional calendar is switched off.
size_t ClearModTextOnCurrentThread() {
    size_t cleared = 0;
    for (auto& entry : t_cells) {
        DayCell& cell = *entry.second;
        auto item = cell.item.get();
        if (!item || !IsElementVisible(item)) {
            continue;
        }
        auto label = cell.label.get();
        if (!label || cell.appliedText.empty() ||
            ElementText(label) != cell.appliedText) {
            continue;
        }

        // The system's line is gone, so the binding - if the shell uses one - will
        // evaluate to an empty value. Putting the binding back is still better than
        // leaving a local empty value on the block: when the line comes back, the
        // binding follows the shell again instead of staying detached.
        if (!RestoreLabelBinding(label, cell)) {
            try {
                label.Text(L"");
                t_applyWrote = true;
            } catch (...) {
            }
        }

        cell.appliedText.clear();
        cleared++;

        if (cell.hadColor) {
            RestoreForeground(label, cell);
            cell.hadColor = false;
        }
    }
    return cleared;
}

////////////////////////////////////////////////////////////////////////////////
// Keeping the calendar up to date

// The shell writes the lunar text of a day cell which it reused for another month
// asynchronously - after the mod has put the holiday name there - and it may
// replace the text block as well, in which case the mod's text and its text
// callback are gone. The cells are therefore looked at again a few times after
// everything which can start such a rewrite. Only a cell whose text the shell took
// back is written to, so a pass over an unchanged calendar costs a few comparisons.
thread_local winrt::Windows::System::DispatcherQueueTimer t_sweepTimer{nullptr};
thread_local winrt::Windows::System::DispatcherQueueTimer::Tick_revoker
    t_sweepTimerRevoker;

constexpr int kSweepIntervalMs = 1000;

// How many passes without a write end the sweep. One second per pass, so the calendar is
// watched for about five seconds after the last write. Why a limit at all: the shell keeps
// the day cells of the flyout alive after it is closed, so a timer which only stops when
// the tracked list becomes empty would wake the shell process once a second for the rest
// of the session. Why five seconds are enough: the rewrite the sweep exists for follows
// an event the mod already sees - a day item being put back into the calendar, the date
// of a cell changing, or the text of a cell changing - and each of those starts the timer
// again with the full period. Do not shorten the interval, which would touch the shell's
// elements more often, and do not drop the sweep, which is what covers a text block the
// shell replaced together with its callback.
constexpr int kSweepQuietTicksToStop = 5;

thread_local int t_sweepQuietTicks = 0;

void StopSweepTimer() {
    t_sweepQuietTicks = 0;

    if (t_sweepTimer) {
        try {
            t_sweepTimer.Stop();
        } catch (...) {
        }
    }
}

// Starts the periodic re-check again, if it isn't running already, and gives the quiet
// count a fresh start: this is called from everything which the shell's late rewrite
// follows (see kSweepQuietTicksToStop).
// The re-check is also what finds the day cells, so a caller which knows that the
// calendar can have changed - a window which appeared, an activation, a changed setting -
// starts it even when no day item is tracked yet, which is the state before a calendar
// was found for the first time. Nothing here reads the calendar: a caller which wants the
// marks right away rather than on the next pass calls SweepDayItems() as well.
void StartSweepTimer() {
    t_sweepQuietTicks = 0;

    try {
        if (!t_sweepTimer) {
            auto dispatcherQueue =
                winrt::Windows::System::DispatcherQueue::GetForCurrentThread();
            if (!dispatcherQueue) {
                Wh_Log(L"No dispatcher queue: the calendar cannot be watched");
                return;
            }

            t_sweepTimer = dispatcherQueue.CreateTimer();
            t_sweepTimer.Interval(std::chrono::milliseconds{kSweepIntervalMs});
            t_sweepTimerRevoker = t_sweepTimer.Tick(
                winrt::auto_revoke,
                [](winrt::Windows::System::DispatcherQueueTimer const&,
                   wf::IInspectable const&) { SweepDayItems(); });
        }

        if (!t_sweepTimer.IsRunning()) {
            t_sweepTimer.Start();
        }
    } catch (...) {
        Wh_Log(L"Failed to create the sweep timer: %08X", winrt::to_hresult());
    }
}

////////////////////////////////////////////////////////////////////////////////
// Finding the calendar and its day cells

// The CoreWindow of this thread, with the two events which say that the calendar can
// have been opened. They are taken lazily and given back on the same thread: a handler
// is a delegate into this module's image, so one which is left behind makes the shell
// call into an unmapped module the next time the flyout is opened.
struct CoreWindowTriggers {
    wuc::CoreWindow coreWindow{nullptr};
    winrt::event_token activatedToken{};
    winrt::event_token visibilityChangedToken{};
};

thread_local CoreWindowTriggers t_windowTriggers;

// The calls above arrive in bursts - an activation, a change of visibility and the
// window being shown are one open - so they are debounced (see
// OnCalendarOpenedOnCurrentThread).
constexpr ULONGLONG kCalendarOpenedDebounceMs = 500;
thread_local ULONGLONG t_lastCalendarOpenedTick = 0;

void OnCalendarOpenedOnCurrentThread();

// Defined with the rest of the process plumbing.
void InitializeForCurrentThread();

// Takes the activation events of this thread's CoreWindow, once. A CoreWindow which is
// not there yet is neither an error nor the end of it: the ShellHost target has none at
// all, and when a CoreWindow is created the object is not necessarily there the moment
// its window is (the window hook runs before XAML gets that far), so this is asked for
// again on every pass of the sweep until it works.
void RegisterCalendarTriggersOnCurrentThread() {
    try {
        if (t_windowTriggers.coreWindow) {
            return;
        }

        auto coreWindow = wuc::CoreWindow::GetForCurrentThread();
        if (!coreWindow) {
            return;
        }

        // The window is remembered before the events are registered, so that a
        // registration which throws halfway through still has the tokens it did get
        // revoked when the thread is uninitialized.
        t_windowTriggers.coreWindow = coreWindow;
        t_windowTriggers.activatedToken = coreWindow.Activated(
            [](wuc::CoreWindow const&, wuc::WindowActivatedEventArgs const& args) {
                if (args.WindowActivationState() !=
                    wuc::CoreWindowActivationState::Deactivated) {
                    OnCalendarOpenedOnCurrentThread();
                } else {
                    t_calendarShown = false;
                }
            });
        t_windowTriggers.visibilityChangedToken = coreWindow.VisibilityChanged(
            [](wuc::CoreWindow const&,
               wuc::VisibilityChangedEventArgs const& args) {
                if (args.Visible()) {
                    OnCalendarOpenedOnCurrentThread();
                } else {
                    t_calendarShown = false;
                }
            });

        Wh_Log(L"Watching the window of thread %u", GetCurrentThreadId());
    } catch (...) {
        Wh_Log(L"Failed to register the window events: %08X", winrt::to_hresult());
    }
}

// Gives the events back, on the thread which took them.
void UnregisterCalendarTriggersOnCurrentThread() {
    try {
        auto coreWindow = t_windowTriggers.coreWindow;
        if (coreWindow) {
            if (t_windowTriggers.activatedToken.value != 0) {
                coreWindow.Activated(t_windowTriggers.activatedToken);
            }
            if (t_windowTriggers.visibilityChangedToken.value != 0) {
                coreWindow.VisibilityChanged(
                    t_windowTriggers.visibilityChangedToken);
            }
        }
    } catch (...) {
    }

    t_windowTriggers = {};
}

bool IsCalendarWindowClass(PCWSTR className);

// The cheap answer for a cell which is being worked on right now: the CoreWindow knows
// its own visibility without a walk, and the newer target uses what the last sweep found
// out. A text callback can arrive while the flyout is closing, before the next sweep has
// looked at the window, so the window is asked here rather than only once per pass.
bool CalendarIsShownNow() {
    if (t_windowTriggers.coreWindow) {
        try {
            return t_calendarShown && t_windowTriggers.coreWindow.Visible();
        } catch (...) {
        }
    }
    return t_calendarShown;
}

// Whether the calendar of this thread is on screen. The CoreWindow answers this where
// there is one; the newer target has no CoreWindow, so its window is looked for by the
// thread it was created on. A thread without a calendar window at all is not a reason to
// believe the calendar is hidden.
bool CalendarWindowIsShownOnCurrentThread() {
    if (t_windowTriggers.coreWindow) {
        try {
            return t_windowTriggers.coreWindow.Visible();
        } catch (...) {
        }
    }

    struct WindowSearch {
        bool found = false;
        bool visible = false;
    } search;

    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND hWnd, LPARAM lParam) -> BOOL {
            WindowSearch& search = *reinterpret_cast<WindowSearch*>(lParam);
            WCHAR className[32];
            if (!GetClassName(hWnd, className, ARRAYSIZE(className)) ||
                !IsCalendarWindowClass(className)) {
                return TRUE;
            }

            search.found = true;
            if (IsWindowVisible(hWnd)) {
                search.visible = true;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));

    return !search.found || search.visible;
}

// A window which was just shown does not have its calendar yet: the day cells come with the
// layout which follows. The root element is watched until they are found, which is what
// makes the marks appear together with the calendar rather than up to one pass of the sweep
// later - the walk of the sweep is the fallback for a window whose layout does not change
// again, and for a flyout which keeps the day cells it already has.
thread_local wux::FrameworkElement t_layoutUpdatedElement{nullptr};
thread_local winrt::event_token t_layoutUpdatedToken{};
thread_local ULONGLONG t_layoutUpdatedStartTick = 0;
thread_local ULONGLONG t_lastLayoutUpdatedPassTick = 0;

// How long a watch stays armed, and how often it is allowed to walk. The window is not
// watched forever: a calendar which is not found in this time is not there, and the walk
// is repeated by the sweep anyway.
constexpr ULONGLONG kLayoutUpdatedWatchMs = 5000;
constexpr ULONGLONG kLayoutUpdatedThrottleMs = 100;

void RevokeLayoutUpdatedWatch() {
    if (t_layoutUpdatedToken.value != 0) {
        auto element = t_layoutUpdatedElement;
        if (element) {
            try {
                element.LayoutUpdated(t_layoutUpdatedToken);
            } catch (...) {
            }
        }
    }

    t_layoutUpdatedToken = {};
    t_layoutUpdatedElement = nullptr;
}

void OnCalendarLayoutUpdatedOnCurrentThread() {
    const ULONGLONG now = GetTickCount64();
    if (now - t_layoutUpdatedStartTick > kLayoutUpdatedWatchMs) {
        RevokeLayoutUpdatedWatch();
        return;
    }

    // A layout pass of the shell arrives in bursts as well, and one walk per burst says
    // the same thing as one walk per pass.
    if (now - t_lastLayoutUpdatedPassTick < kLayoutUpdatedThrottleMs) {
        return;
    }
    t_lastLayoutUpdatedPassTick = now;

    SweepDayItems();

    // Found: the marks are on the calendar, and the sweep is what watches it from here.
    if (!t_dayItems.empty()) {
        RevokeLayoutUpdatedWatch();
    }
}

// Arms the watch above for the window of this thread. Called with every open, so that a
// flyout which was closed and shown again is watched again; an armed watch is left alone.
void WatchCalendarLayoutOnCurrentThread() {
    if (t_layoutUpdatedToken.value != 0) {
        return;
    }

    try {
        auto window = wux::Window::Current();
        if (!window) {
            return;
        }

        auto root = window.Content().try_as<wux::FrameworkElement>();
        if (!root) {
            return;
        }

        t_layoutUpdatedElement = root;
        t_layoutUpdatedStartTick = GetTickCount64();
        t_lastLayoutUpdatedPassTick = 0;
        t_layoutUpdatedToken = root.LayoutUpdated(
            [](wf::IInspectable const&, wf::IInspectable const&) {
                OnCalendarLayoutUpdatedOnCurrentThread();
            });
    } catch (...) {
        RevokeLayoutUpdatedWatch();
    }
}

// How far a walk over a window goes. The limits are wide for a tree the calendar is in -
// the notification list above it can be long - and what they guard against is the window
// which has no calendar at all (the hardware flyouts of the same process share this code)
// and a tree the shell is changing while it is being read. A walk which stops at these
// limits is a walk which found nothing, not a wrong answer, and the next pass tries again.
constexpr size_t kMaxScannedElements = 16384;
constexpr int kMaxScanDepth = 96;

// A thread without a XAML window is worth reporting once: "the mod does nothing" is
// otherwise hard to tell from "this month has no holidays".
thread_local bool t_loggedNoWindow = false;

void CollectDayItemsFromElement(wux::DependencyObject const& root,
                                size_t& budget,
                                int depth) {
    if (!root || budget == 0 || depth > kMaxScanDepth) {
        return;
    }
    budget--;

    // A day cell is neither looked into nor looked past: what is inside it is the day
    // number and the lunar text of that one day, and there is no calendar below it.
    if (auto dayItem = root.try_as<wuxc::CalendarViewDayItem>()) {
        TrackDayItem(dayItem);
        return;
    }

    int count = 0;
    try {
        count = wuxm::VisualTreeHelper::GetChildrenCount(root);
    } catch (...) {
        return;
    }

    for (int childIndex = 0; childIndex < count; childIndex++) {
        wux::DependencyObject child = nullptr;
        try {
            child = wuxm::VisualTreeHelper::GetChild(root, childIndex);
        } catch (...) {
            continue;
        }

        CollectDayItemsFromElement(child, budget, depth + 1);
    }
}

// Finds the day cells of the calendar by walking the XAML tree of the window of this
// thread, and tracks them: the pass which follows applies the holiday data to them.
//
// This walk is what replaced the XAML diagnostics. The diagnostics reported every day
// cell as it appeared, which is precise, but it costs a diagnostics consumer for the
// whole session and that is a consumer no other mod of this process can have. A walk on
// every pass of the sweep costs a walk of the calendar tree for the few seconds the sweep
// runs after a calendar can have changed, and it does not miss a cell the shell recycles,
// because it does not remember cells: it looks at what is there.
//
// Runs on the UI thread of a calendar window.
void CollectDayItemsOnCurrentThread() {
    wux::Window window = nullptr;
    try {
        window = wux::Window::Current();
    } catch (...) {
        return;
    }

    if (!window) {
        if (!t_loggedNoWindow) {
            t_loggedNoWindow = true;
            Wh_Log(L"No XAML window on thread %u", GetCurrentThreadId());
        }
        return;
    }

    try {
        size_t budget = kMaxScannedElements;

        if (auto content = window.Content()) {
            CollectDayItemsFromElement(content, budget, 0);
        }

        // A flyout can be a popup rather than part of the window's content.
        for (auto popup : wuxm::VisualTreeHelper::GetOpenPopups(window)) {
            if (budget == 0) {
                break;
            }
            if (auto child = popup.Child()) {
                CollectDayItemsFromElement(child, budget, 0);
            }
        }
    } catch (...) {
    }
}

// Everything which says that the calendar of this thread can have been opened or changed:
// a window which appeared, an activation, the window being shown, a changed setting. The
// cells are marked right away rather than on the next pass of the sweep, so that the
// flyout does not open with the marks missing for a second.
// Runs on the UI thread of a calendar window.
void OnCalendarOpenedOnCurrentThread() {
    // Every thread whose state this arms is initialized here, so that the unload takes that
    // state apart again: this path is reached from a window which was shown, and that is not
    // necessarily a window the CreateWindowInBand(Ex) hooks ever saw.
    InitializeForCurrentThread();

    const ULONGLONG now = GetTickCount64();
    if (now - t_lastCalendarOpenedTick < kCalendarOpenedDebounceMs) {
        return;
    }
    t_lastCalendarOpenedTick = now;

    RegisterCalendarTriggersOnCurrentThread();
    SweepDayItems();
    StartSweepTimer();
    WatchCalendarLayoutOnCurrentThread();
}

// Applies the mod's data to every day item of this thread. Runs on every timer
// tick while the calendar is settling.
// Again, only a cell which does not show what the mod wants is written to, so a pass
// over an unchanged calendar does nothing at all.
void SweepDayItems() {
    // Everything a pass writes sets this, so that a pass which only reads can be told
    // from one which changed something (see kSweepQuietTicksToStop).
    t_applyWrote = false;
    t_seenNativeSecondLine = false;
    t_seenCellWithoutInfo = false;

    // A pass arms state on this thread - the window events, the tracked cells and their
    // callbacks, the timer which called it - so the thread is initialized first: the unload
    // only takes apart what it finds on a thread which is marked as initialized.
    InitializeForCurrentThread();

    // The day cells are looked for on every pass rather than remembered from a report, and
    // the window events are asked for again until the CoreWindow of this thread is there
    // to be watched.
    RegisterCalendarTriggersOnCurrentThread();
    {
        const bool shown = CalendarWindowIsShownOnCurrentThread();
        if (shown != t_calendarShown) {
            Wh_Log(L"The calendar window is now %s",
                   shown ? L"shown" : L"hidden");
            t_calendarShown = shown;
        }
    }
    CollectDayItemsOnCurrentThread();

    // The list is only indexed, never iterated over: applying to a day item can
    // put another one into it.
    for (size_t i = 0; i < t_dayItems.size();) {
        auto item = t_dayItems[i].item.get();
        if (!item) {
            t_dayItems.erase(t_dayItems.begin() + i);
            continue;
        }

        ApplyToDayItem(item);
        i++;
    }

    // The shell can leave the mod's text in the cells after the additional
    // calendar is switched off. If no ordinary cell still has a second-line text
    // of its own, take the mod's text off instead of leaving it on screen.
    if (CalendarIsShownNow() &&
        !t_seenNativeSecondLine && t_seenCellWithoutInfo) {
        const size_t cleared = ClearModTextOnCurrentThread();
        if (cleared) {
            Wh_Log(L"The system's second line is gone; cleared %zu holiday text(s)",
                   cleared);
        }
    }
    for (auto it = t_cells.begin(); it != t_cells.end();) {
        if (it->second->item.get()) {
            ++it;
        } else {
            it = t_cells.erase(it);
        }
    }

    for (auto it = t_labelOwners.begin(); it != t_labelOwners.end();) {
        if (it->second.get()) {
            ++it;
        } else {
            it = t_labelOwners.erase(it);
        }
    }

    // A pass which wrote nothing is one more reason to believe the shell is done with
    // rewriting the cells, and the timer stops once enough of them follow each other.
    // Without that the timer would run for the rest of the session, because the shell
    // keeps the day cells of a closed flyout alive.
    // A pass which found no day item at all counts as a quiet one instead of stopping the
    // timer on the spot: the calendar of a window which was just created is usually not
    // built yet when it is first asked, and the pass which finds it comes later.
    if (t_applyWrote) {
        t_sweepQuietTicks = 0;
    } else if (++t_sweepQuietTicks >= kSweepQuietTicksToStop) {
        StopSweepTimer();
    }
}

// Undoes everything the mod did to the day cells of this thread: unregisters the two
// property callbacks, puts the shell's binding and colour back while the cell still shows
// what the mod wrote, clears the state and stops the timer. A cell the shell has
// already repainted is left alone. Only cells which are still alive are handled; one
// the shell has destroyed is filled in by the shell itself. Nothing here changes the
// element tree, so the worst case is that the text and the colour are repainted a
// moment later.
void UninitializeDayItemsForCurrentThread() {
    for (auto& entry : t_cells) {
        DayCell& cell = *entry.second;
        auto item = cell.item.get();
        if (!item) {
            continue;
        }

        if (cell.dateChangedToken != 0) {
            try {
                item.UnregisterPropertyChangedCallback(
                    wuxc::CalendarViewDayItem::DateProperty(),
                    cell.dateChangedToken);
            } catch (...) {
            }
            cell.dateChangedToken = 0;
        }

        if (auto label = cell.label.get()) {
            if (cell.labelChangedToken) {
                try {
                    label.UnregisterPropertyChangedCallback(
                        wuxc::TextBlock::TextProperty(), cell.labelChangedToken);
                } catch (...) {
                }
                cell.labelChangedToken = 0;
            }
            try {
                // Only take back a text the mod wrote and the shell has not
                // repainted since. A known binding is re-applied and the shell
                // supplies the current value; without one, the mod's text is taken
                // off rather than left in a cell the shell owns again.
                if (!cell.appliedText.empty() &&
                    ElementText(label) == cell.appliedText) {
                    if (!RestoreLabelBinding(label, cell)) {
                        label.Text(L"");
                    }
                }
                if (cell.hadColor) {
                    RestoreForeground(label, cell);
                }
            } catch (...) {
            }
        }
    }

    // Swapped with an empty container instead of cleared: clear() keeps the buckets and
    // the capacity on a UI thread of the shell, which outlives the mod, so the memory of
    // a full calendar would stay allocated after every unload. (Assigning "{}" would do
    // the same, but for a map whose mapped type is a unique_ptr it picks the
    // initializer-list assignment, which does not compile.)
    {
        decltype(t_cells) empty;
        empty.swap(t_cells);
    }
    {
        decltype(t_dayItems) empty;
        empty.swap(t_dayItems);
    }
    {
        decltype(t_labelOwners) empty;
        empty.swap(t_labelOwners);
    }
    t_sweepQuietTicks = 0;

    try {
        if (t_sweepTimer) {
            t_sweepTimer.Stop();
        }
    } catch (...) {
    }
    t_sweepTimerRevoker.revoke();
    t_sweepTimer = nullptr;
}

////////////////////////////////////////////////////////////////////////////////
// Process plumbing

enum class Target {
    ShellExperienceHost,
    ShellHost,
};

Target g_target = Target::ShellExperienceHost;

// The message RunFromWindowThreadViaPostMessage posts. Registered by Wh_ModInit before any
// hook of this mod can post, and kept here rather than inside that function because the
// unload asks for the same message: a post which is still queued when the mod is unloaded
// has to be retrieved while this module is still mapped (see
// DrainPendingRunFromWindowThreadPostsOnCurrentThread). A read which saw the zero of a
// registration which never happened would skip that drain, so the variable is atomic: the
// hook procedures and the unload read it on other threads than the one which registers it.
std::atomic<UINT> g_runFromWindowThreadViaPostMessageMsg{0};

// Registers the message if it is not registered yet. Wh_ModInit calls this once, where there
// is a single thread and no hook of this mod can be running; the registration left here is
// the fallback for a load which never got that far.
UINT RunFromWindowThreadViaPostMessageMsg() {
    UINT message = g_runFromWindowThreadViaPostMessageMsg.load();
    if (!message) {
        message =
            RegisterWindowMessage(L"Windhawk_RunFromWindowThreadViaPostMessage_" WH_MOD_ID);
        g_runFromWindowThreadViaPostMessageMsg.store(message);
    }

    return message;
}

// The hooks of the posts which have not been retrieved yet. A post whose window is gone
// before its thread retrieves it is dropped with its hook still installed, and a hook whose
// procedure is in a module which is being unmapped takes the shell down with it, so
// Wh_ModUninit unhooks whatever is left.
//
// The parameter of a post which is unhooked that way is left to the process: whether the
// hook procedure is running at that moment cannot be told from here, and freeing a
// parameter which it is about to free itself would be a double free.
std::mutex g_pendingPostHooksMutex;
std::vector<HHOOK> g_pendingPostHooks;

void RememberPendingPostHook(HHOOK hook) {
    std::lock_guard<std::mutex> lock(g_pendingPostHooksMutex);
    g_pendingPostHooks.push_back(hook);
}

// Called from the hook procedure, before the callback runs: the hook is the procedure's own
// from that point on, and an unload which runs at the same time must not unhook it as well.
void ForgetPendingPostHook(HHOOK hook) {
    std::lock_guard<std::mutex> lock(g_pendingPostHooksMutex);
    for (auto it = g_pendingPostHooks.begin(); it != g_pendingPostHooks.end(); ++it) {
        if (*it == hook) {
            g_pendingPostHooks.erase(it);
            break;
        }
    }
}

void UnhookPendingPostHooks() {
    std::vector<HHOOK> hooks;
    {
        std::lock_guard<std::mutex> lock(g_pendingPostHooksMutex);
        hooks.swap(g_pendingPostHooks);
    }

    for (HHOOK hook : hooks) {
        Wh_Log(L"Unhooking a post which was never retrieved: %08X",
               (DWORD)(ULONG_PTR)hook);
        UnhookWindowsHookEx(hook);
    }
}

// Retrieves the posts of RunFromWindowThreadViaPostMessage which are still queued for this
// thread, so that their callbacks run now rather than after this thread was torn down: a
// callback which ran then would arm the window events, a sweep timer, the layout watch and
// the day cells of a thread the unload has already taken apart, nothing would take them
// apart again, and the sweep timer it left behind would fire into the unmapped module.
// Retrieving the message runs the WH_GETMESSAGE hook of the post, and that hook procedure is
// what runs the callback, removes the hook and frees its parameter. The teardown which
// follows in UninitializeForCurrentThread then sees whatever the callback armed.
//
// PeekMessage dispatches the sent messages of this thread as well, which is harmless here:
// this runs on a thread which is alive, and the sent messages of this thread are the other
// RunFromWindowThread calls.
void DrainPendingRunFromWindowThreadPostsOnCurrentThread() {
    const UINT message = g_runFromWindowThreadViaPostMessageMsg.load();
    if (!message) {
        return;
    }

    MSG msg;
    while (PeekMessage(&msg, nullptr, message, message, PM_REMOVE)) {
    }
}

void InitializeForCurrentThread() {
    if (g_initializedForThread) {
        return;
    }

    g_initializedForThread = true;

    // The events of this thread's window, taken here and asked for again on every pass of
    // the sweep: a CoreWindow is not necessarily there yet when its window is.
    RegisterCalendarTriggersOnCurrentThread();
}

void UninitializeForCurrentThread() {
    // Before the flag is looked at: a post which is still queued for this thread runs its
    // callback here, while this module is still mapped, and the state that callback arms is
    // then taken apart by the teardown below - which is why the callback initializes the
    // thread it runs on (see OnCalendarOpenedOnCurrentThread).
    DrainPendingRunFromWindowThreadPostsOnCurrentThread();

    if (!g_initializedForThread) {
        return;
    }

    // On this thread: the window events are delegates into this module, and the day cells
    // are XAML objects of the thread they were found on.
    UnregisterCalendarTriggersOnCurrentThread();
    RevokeLayoutUpdatedWatch();
    UninitializeDayItemsForCurrentThread();

    g_initializedForThread = false;
}

using RunFromWindowThreadProc_t = void(WINAPI*)(PVOID parameter);

bool RunFromWindowThread(HWND hWnd,
                         RunFromWindowThreadProc_t proc,
                         PVOID procParam) {
    static const UINT runFromWindowThreadRegisteredMsg =
        RegisterWindowMessage(L"Windhawk_RunFromWindowThread_" WH_MOD_ID);

    struct RUN_FROM_WINDOW_THREAD_PARAM {
        RunFromWindowThreadProc_t proc;
        PVOID procParam;
    };

    DWORD dwThreadId = GetWindowThreadProcessId(hWnd, nullptr);
    if (dwThreadId == 0) {
        return false;
    }

    if (dwThreadId == GetCurrentThreadId()) {
        proc(procParam);
        return true;
    }

    HHOOK hook = SetWindowsHookEx(
        WH_CALLWNDPROC,
        [](int nCode, WPARAM wParam, LPARAM lParam) -> LRESULT {
            if (nCode == HC_ACTION) {
                const CWPSTRUCT* cwp = (const CWPSTRUCT*)lParam;
                if (cwp->message == runFromWindowThreadRegisteredMsg) {
                    RUN_FROM_WINDOW_THREAD_PARAM* param =
                        (RUN_FROM_WINDOW_THREAD_PARAM*)cwp->lParam;
                    param->proc(param->procParam);
                }
            }

            return CallNextHookEx(nullptr, nCode, wParam, lParam);
        },
        nullptr, dwThreadId);
    if (!hook) {
        return false;
    }

    RUN_FROM_WINDOW_THREAD_PARAM param;
    param.proc = proc;
    param.procParam = procParam;
    SendMessage(hWnd, runFromWindowThreadRegisteredMsg, 0, (LPARAM)&param);

    UnhookWindowsHookEx(hook);

    return true;
}

bool RunFromWindowThreadViaPostMessage(HWND hWnd,
                                       RunFromWindowThreadProc_t proc,
                                       PVOID procParam) {
    struct RUN_FROM_WINDOW_THREAD_PARAM {
        RunFromWindowThreadProc_t proc;
        PVOID procParam;
        HHOOK hook;
    };

    const UINT message = RunFromWindowThreadViaPostMessageMsg();

    DWORD dwThreadId = GetWindowThreadProcessId(hWnd, nullptr);
    if (dwThreadId == 0) {
        return false;
    }

    HHOOK hook = SetWindowsHookEx(
        WH_GETMESSAGE,
        [](int nCode, WPARAM wParam, LPARAM lParam) -> LRESULT {
            if (nCode == HC_ACTION && wParam == PM_REMOVE) {
                MSG* msg = (MSG*)lParam;
                if (msg->message ==
                    g_runFromWindowThreadViaPostMessageMsg.load()) {
                    auto* param = (RUN_FROM_WINDOW_THREAD_PARAM*)msg->lParam;
                    if (param) {
                        ForgetPendingPostHook(param->hook);
                        param->proc(param->procParam);
                        UnhookWindowsHookEx(param->hook);
                        delete param;
                        msg->lParam = 0;
                    }
                }
            }

            return CallNextHookEx(nullptr, nCode, wParam, lParam);
        },
        nullptr, dwThreadId);
    if (!hook) {
        return false;
    }

    auto* param = new RUN_FROM_WINDOW_THREAD_PARAM{
        .proc = proc,
        .procParam = procParam,
        .hook = hook,
    };
    RememberPendingPostHook(hook);
    if (!PostMessage(hWnd, message, 0, (LPARAM)param)) {
        ForgetPendingPostHook(hook);
        UnhookWindowsHookEx(hook);
        delete param;
        return false;
    }

    return true;
}

// Whether a window of this process is one the calendar is looked for in. The two targets
// name their window differently: ShellExperienceHost uses the CoreWindow of the flyout,
// ShellHost the ControlCenterWindow the newer builds moved it to.
bool IsCalendarWindowClass(PCWSTR className) {
    switch (g_target) {
        case Target::ShellExperienceHost:
            return _wcsicmp(className, L"Windows.UI.Core.CoreWindow") == 0;

        case Target::ShellHost:
            return _wcsicmp(className, L"ControlCenterWindow") == 0;
    }

    return false;
}

void OnWindowCreated(HWND hWnd, LPCWSTR lpClassName, PCSTR funcName) {
    // Nothing is posted while the mod is being unloaded, for the same reason as in
    // OnWindowShown.
    if (g_shuttingDown) {
        return;
    }

    // The class name is only a string when the caller passed one: the same call also
    // accepts a numeric atom, which names no class to compare against.
    BOOL bTextualClassName = ((ULONG_PTR)lpClassName & ~(ULONG_PTR)0xffff) != 0;
    if (!bTextualClassName || !IsCalendarWindowClass(lpClassName)) {
        return;
    }

    Wh_Log(L"Initializing - created calendar window: %08X via %S",
           (DWORD)(ULONG_PTR)hWnd, funcName);

    // Posted rather than sent, for the reason the ShellHost target always had: the window
    // exists before its XAML does, so this runs once the thread is free to run it. The
    // first pass of it usually finds nothing yet - the calendar is built when the flyout
    // is opened - which is what the sweep it arms is for.
    RunFromWindowThreadViaPostMessage(
        hWnd,
        [](PVOID) {
            InitializeForCurrentThread();
            OnCalendarOpenedOnCurrentThread();
        },
        nullptr);
}

using CreateWindowInBand_t = HWND(WINAPI*)(DWORD dwExStyle,
                                           LPCWSTR lpClassName,
                                           LPCWSTR lpWindowName,
                                           DWORD dwStyle,
                                           int X,
                                           int Y,
                                           int nWidth,
                                           int nHeight,
                                           HWND hWndParent,
                                           HMENU hMenu,
                                           HINSTANCE hInstance,
                                           PVOID lpParam,
                                           DWORD dwBand);
CreateWindowInBand_t CreateWindowInBand_Original;
HWND WINAPI CreateWindowInBand_Hook(DWORD dwExStyle,
                                    LPCWSTR lpClassName,
                                    LPCWSTR lpWindowName,
                                    DWORD dwStyle,
                                    int X,
                                    int Y,
                                    int nWidth,
                                    int nHeight,
                                    HWND hWndParent,
                                    HMENU hMenu,
                                    HINSTANCE hInstance,
                                    PVOID lpParam,
                                    DWORD dwBand) {
    HWND hWnd = CreateWindowInBand_Original(
        dwExStyle, lpClassName, lpWindowName, dwStyle, X, Y, nWidth, nHeight,
        hWndParent, hMenu, hInstance, lpParam, dwBand);
    if (!hWnd) {
        return hWnd;
    }

    OnWindowCreated(hWnd, lpClassName, __FUNCTION__);
    return hWnd;
}

using CreateWindowInBandEx_t = HWND(WINAPI*)(DWORD dwExStyle,
                                             LPCWSTR lpClassName,
                                             LPCWSTR lpWindowName,
                                             DWORD dwStyle,
                                             int X,
                                             int Y,
                                             int nWidth,
                                             int nHeight,
                                             HWND hWndParent,
                                             HMENU hMenu,
                                             HINSTANCE hInstance,
                                             PVOID lpParam,
                                             DWORD dwBand,
                                             DWORD dwTypeFlags);
CreateWindowInBandEx_t CreateWindowInBandEx_Original;
HWND WINAPI CreateWindowInBandEx_Hook(DWORD dwExStyle,
                                      LPCWSTR lpClassName,
                                      LPCWSTR lpWindowName,
                                      DWORD dwStyle,
                                      int X,
                                      int Y,
                                      int nWidth,
                                      int nHeight,
                                      HWND hWndParent,
                                      HMENU hMenu,
                                      HINSTANCE hInstance,
                                      PVOID lpParam,
                                      DWORD dwBand,
                                      DWORD dwTypeFlags) {
    HWND hWnd = CreateWindowInBandEx_Original(
        dwExStyle, lpClassName, lpWindowName, dwStyle, X, Y, nWidth, nHeight,
        hWndParent, hMenu, hInstance, lpParam, dwBand, dwTypeFlags);
    if (!hWnd) {
        return hWnd;
    }

    OnWindowCreated(hWnd, lpClassName, __FUNCTION__);
    return hWnd;
}

// The window being shown is the moment the flyout is opened, and it is the signal both
// targets have in common: the newer builds moved the calendar into a window which is not
// a CoreWindow, so the activation events are not available there.
void OnWindowShown(HWND hWnd) {
    // Nothing is posted while the mod is being unloaded: the post would have to be drained
    // or unhooked again, and the calendar is not marked after this point anyway.
    if (g_shuttingDown) {
        return;
    }

    DWORD dwProcessId = 0;
    if (!hWnd || !GetWindowThreadProcessId(hWnd, &dwProcessId) ||
        dwProcessId != GetCurrentProcessId()) {
        return;
    }

    WCHAR szClassName[32];
    if (GetClassName(hWnd, szClassName, ARRAYSIZE(szClassName)) == 0 ||
        !IsCalendarWindowClass(szClassName)) {
        return;
    }

    // Posted, not sent: this runs inside window management, and blocking it on the UI
    // thread which is being told about its own window is a deadlock waiting to happen.
    RunFromWindowThreadViaPostMessage(
        hWnd, [](PVOID) { OnCalendarOpenedOnCurrentThread(); }, nullptr);
}

// The window being hidden is the moment the flyout is closed. The cells stay alive and
// the shell may empty their second line on the way out; recording the hide keeps that
// from being read as the additional calendar having been switched off.
void OnWindowHidden(HWND hWnd) {
    if (g_shuttingDown) {
        return;
    }

    DWORD dwProcessId = 0;
    if (!hWnd || !GetWindowThreadProcessId(hWnd, &dwProcessId) ||
        dwProcessId != GetCurrentProcessId()) {
        return;
    }

    WCHAR szClassName[32];
    if (GetClassName(hWnd, szClassName, ARRAYSIZE(szClassName)) == 0 ||
        !IsCalendarWindowClass(szClassName)) {
        return;
    }

    RunFromWindowThreadViaPostMessage(
        hWnd, [](PVOID) { t_calendarShown = false; }, nullptr);
}

using ShowWindow_t = decltype(&ShowWindow);
ShowWindow_t ShowWindow_Original;

// The return value of ShowWindow says whether the window was visible before, not whether
// the call worked, so it is passed through and not tested.
BOOL WINAPI ShowWindow_Hook(HWND hWnd, int nCmdShow) {
    const BOOL wasVisible = ShowWindow_Original(hWnd, nCmdShow);

    if (nCmdShow == SW_HIDE) {
        OnWindowHidden(hWnd);
    } else {
        OnWindowShown(hWnd);
    }

    return wasVisible;
}

std::vector<HWND> GetCalendarWindows() {
    struct ENUM_WINDOWS_PARAM {
        std::vector<HWND>* hWnds;
    };

    std::vector<HWND> hWnds;
    ENUM_WINDOWS_PARAM param = {&hWnds};
    EnumWindows(
        [](HWND hWnd, LPARAM lParam) -> BOOL {
            ENUM_WINDOWS_PARAM& param = *(ENUM_WINDOWS_PARAM*)lParam;

            DWORD dwProcessId = 0;
            if (!GetWindowThreadProcessId(hWnd, &dwProcessId) ||
                dwProcessId != GetCurrentProcessId()) {
                return TRUE;
            }

            WCHAR szClassName[32];
            if (GetClassName(hWnd, szClassName, ARRAYSIZE(szClassName)) == 0) {
                return TRUE;
            }

            if (IsCalendarWindowClass(szClassName)) {
                param.hWnds->push_back(hWnd);
            }

            return TRUE;
        },
        (LPARAM)&param);

    return hWnds;
}

////////////////////////////////////////////////////////////////////////////////
// Windhawk lifecycle

// Installs one hook and says so when it does not work. A hook which silently does
// not get installed shows up much later, as "the mod does nothing", which is far
// harder to read than the line this writes. The name is a narrow string because
// GetProcAddress takes one, and %S prints it from this wide format.
//
// The hook, the original and the target all carry the same Prototype, so the compiler
// checks the signatures: a hook whose signature has drifted from the function it
// replaces is an error here rather than a crash inside the shell.
template <typename Prototype>
bool InstallHook(HMODULE module,
                 PCSTR functionName,
                 Prototype* hook,
                 Prototype** original) {
    if (!module) {
        Wh_Log(L"Initialization is incomplete: the module of %S is not loaded",
               functionName);
        return false;
    }

    Prototype* target =
        reinterpret_cast<Prototype*>(GetProcAddress(module, functionName));
    if (!target) {
        Wh_Log(L"Initialization is incomplete: %S is not in its module",
               functionName);
        return false;
    }

    if (!WindhawkUtils::SetFunctionHook(target, hook, original)) {
        Wh_Log(L"Initialization is incomplete: the hook of %S could not be set",
               functionName);
        return false;
    }

    return true;
}

// Why the hooks are set here: the window has to be hooked before it is created or shown,
// otherwise a window which existed before the mod was loaded, or one being made while it
// loads, is missed and never gets its holiday marks.
BOOL Wh_ModInit() {
    Wh_Log(L">");

    g_shuttingDown = false;

    g_target = Target::ShellExperienceHost;

    WCHAR moduleFilePath[MAX_PATH];
    switch (GetModuleFileName(nullptr, moduleFilePath, ARRAYSIZE(moduleFilePath))) {
        case 0:
        case ARRAYSIZE(moduleFilePath):
            Wh_Log(L"GetModuleFileName failed");
            return FALSE;

        default:
            if (PCWSTR moduleFileName = wcsrchr(moduleFilePath, L'\\')) {
                moduleFileName++;
                if (_wcsicmp(moduleFileName, L"ShellHost.exe") == 0) {
                    g_target = Target::ShellHost;
                }
            } else {
                Wh_Log(L"GetModuleFileName returned an unsupported path");
                return FALSE;
            }
            break;
    }

    // Registered here rather than on the first post: this runs on one thread, before any
    // hook of this mod can post, so the message every other thread reads is written once
    // and does not change afterwards (see RunFromWindowThreadViaPostMessageMsg).
    RunFromWindowThreadViaPostMessageMsg();

    HMODULE user32Module =
        LoadLibraryEx(L"user32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    InstallHook(user32Module, "CreateWindowInBand", CreateWindowInBand_Hook,
                &CreateWindowInBand_Original);
    InstallHook(user32Module, "CreateWindowInBandEx",
                CreateWindowInBandEx_Hook, &CreateWindowInBandEx_Original);
    // The flyout being shown is what says that the calendar is about to be looked at
    // again: the days of a month are drawn when it is opened, and the day cells of the
    // last time can be gone by then.
    InstallHook(user32Module, "ShowWindow", ShowWindow_Hook, &ShowWindow_Original);

    return TRUE;
}

void Wh_ModAfterInit() {
    Wh_Log(L">");

    for (auto hCoreWnd : GetCalendarWindows()) {
        Wh_Log(L"Initializing for %08X", (DWORD)(ULONG_PTR)hCoreWnd);
        RunFromWindowThread(
            hCoreWnd,
            [](PVOID) {
                InitializeForCurrentThread();
                OnCalendarOpenedOnCurrentThread();
            },
            nullptr);
    }
}

void Wh_ModUninit() {
    Wh_Log(L">");

    g_shuttingDown = true;

    // One thread at a time, and on the thread which took the window events: the day cells
    // are XAML objects of the thread they were found on, and the window events are
    // delegates into this module, which is about to be unmapped.
    for (auto hCoreWnd : GetCalendarWindows()) {
        Wh_Log(L"Uninitializing for %08X", (DWORD)(ULONG_PTR)hCoreWnd);
        RunFromWindowThread(
            hCoreWnd, [](PVOID) { UninitializeForCurrentThread(); }, nullptr);
    }

    // A post whose window is gone before its thread retrieved it is left with its hook
    // installed, and the procedure of that hook is in this module.
    UnhookPendingPostHooks();
}
