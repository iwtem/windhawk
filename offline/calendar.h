// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "engine_control.h"
#include "storage_manager.h"

namespace calendar {

inline constexpr auto kMod = L"china-holidays-offline";
inline constexpr auto kHosts = L"ShellExperienceHost.exe|ShellHost.exe";
inline constexpr auto kStartupValue = L"ChinaCalendar";

// Don't let a partial extraction fall back to the engine's default scope.
inline std::unique_ptr<PortableSettings> CheckPackage() {
    auto& storage = StorageManager::GetInstance();
    auto root = std::filesystem::path(wil::GetModuleFileName<std::wstring>()).parent_path();
    auto data = root / L"Data" / L"Engine";
    IniFileSettings engine((root / L"Engine" / L"engine.ini").c_str(), L"Storage", false);
    IniFileSettings settings((data / L"settings.ini").c_str(), L"Settings", false);
    if (!storage.IsPortable() || engine.GetInt(L"Portable") != 1 ||
        storage.GetEnginePath() != root / L"Engine" / L"64" ||
        storage.GetEngineAppDataPath() != data ||
        settings.GetString(L"Exclude") != L"*" ||
        settings.GetString(L"Include") != kHosts ||
        !std::filesystem::is_regular_file(storage.GetEnginePath() / L"windhawk.dll") ||
        !std::filesystem::is_regular_file(data / L"Mods" / L"64" / L"china-holidays-offline.dll")) {
        throw std::runtime_error("Invalid calendar package");
    }
    auto mod = storage.GetEngineModConfig(kMod, false);
    if (mod->GetString(L"Include") != kHosts ||
        mod->GetString(L"Architecture") != L"x86-64" ||
        mod->GetString(L"LibraryFileName") != L"china-holidays-offline.dll") {
        throw std::runtime_error("Invalid calendar mod");
    }
    return mod;
}

class Calendar {
   public:
    void Initialize() {
        auto disabled = CheckPackage()->GetInt(L"Disabled");
        if (disabled != 0 && disabled != 1) {
            throw std::runtime_error("Invalid calendar setting");
        }
        if (*disabled == 0) {
            engine.emplace();
            enabled = true;
        }
    }

    bool Enabled() const { return enabled; }

    void Toggle() {
        CheckPackage();
        if (!engine) {
            engine.emplace();
        }
        // Windhawk watches the mod directory. Keep the session alive so the
        // shell can unload the mod and restore the original calendar cells.
        auto mod = StorageManager::GetInstance().GetEngineModConfig(kMod, true);
        mod->SetInt(L"Disabled", enabled ? 1 : 0);
        enabled = !enabled;
        Refresh();
    }

    void Refresh() {
        if (enabled) {
            engine->HandleNewProcesses();
        }
    }

   private:
    bool enabled = false;
    std::optional<EngineControl> engine;
};

inline std::wstring StartupCommand() {
    return L"\"" + wil::GetModuleFileName<std::wstring>() + L"\"";
}

inline void SetStartup(PortableSettings& settings, bool enable) {
    auto command = StartupCommand();
    auto current = settings.GetString(kStartupValue);
    if (current && *current != command) {
        throw std::runtime_error("Startup entry belongs to another copy");
    }
    if (enable) {
        if (command.size() >= MAX_PATH) {
            throw std::runtime_error("Startup path too long");
        }
        settings.SetString(kStartupValue, command.c_str());
    } else if (current) {
        settings.Remove(kStartupValue);
    }
}

}  // namespace calendar
