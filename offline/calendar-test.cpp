// SPDX-License-Identifier: GPL-3.0-only
// Linked instead of engine_control.cpp. Run only on a disposable package copy.
#include "stdafx.h"
#include "calendar.h"

namespace {
int sessions, refreshes;

void Check(bool passed, const char* message) {
    if (!passed) {
        throw std::runtime_error(message);
    }
}
}  // namespace

EngineControl::EngineControl() { ++sessions; }
EngineControl::~EngineControl() { --sessions; }
BOOL EngineControl::HandleNewProcesses() {
    ++refreshes;
    return TRUE;
}

int wmain() try {
    auto data = StorageManager::GetInstance().GetEngineAppDataPath();
    {
        calendar::Calendar app;
        app.Initialize();
        Check(app.Enabled() && sessions == 1, "default startup");
        app.Refresh();
        app.Toggle();
        app.Refresh();
        Check(!app.Enabled() && refreshes == 1, "pause");
    }
    Check(sessions == 0, "exit");
    {
        calendar::Calendar app;
        app.Initialize();
        Check(!app.Enabled() && sessions == 0, "remember disabled");
        app.Toggle();
        Check(app.Enabled() && sessions == 1 && refreshes == 2, "resume");
        app.Toggle();
        app.Toggle();
        Check(sessions == 1 && refreshes == 3, "reuse session");
    }
    // Use a disposable INI in place of the user's startup key.
    IniFileSettings run((data / L"test.ini").c_str(), L"Test", true);
    calendar::SetStartup(run, true);
    Check(run.GetString(calendar::kStartupValue) ==
              std::format(L"\"{}\"", wil::GetModuleFileName<std::wstring>()),
          "quoted startup command");
    calendar::SetStartup(run, false);
    Check(!run.GetString(calendar::kStartupValue), "remove startup");
    run.SetString(calendar::kStartupValue, L"another copy");
    try {
        calendar::SetStartup(run, false);
    } catch (const std::exception&) {
    }
    Check(run.GetString(calendar::kStartupValue) == L"another copy", "preserve other copy");
    IniFileSettings settings((data / L"settings.ini").c_str(), L"Settings", true);
    settings.Remove(L"Exclude");
    bool rejected = false;
    try {
        calendar::Calendar app;
        app.Initialize();
    } catch (const std::exception&) {
        rejected = true;
    }
    Check(rejected && sessions == 0, "reject missing scope");
    puts("Calendar controller tests passed");
    return 0;
} catch (const std::exception& e) {
    fprintf(stderr, "Test failed: %s\n", e.what());
    return 1;
}
