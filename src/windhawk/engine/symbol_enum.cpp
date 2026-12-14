#include "stdafx.h"

#include "logger.h"
#include "pe_image.h"
#include "storage_manager.h"
#include "symbol_enum.h"
#include "var_init_once.h"

void MySysFreeString(BSTR bstrString) {
    // Avoid having oleaut32.dll in the import table, since it might not be
    // available in all cases, e.g. sandboxed processes.
    using SysFreeString_t = decltype(&SysFreeString);

    LOAD_LIBRARY_GET_PROC_ADDRESS_ONCE(
        SysFreeString_t, pSysFreeString, L"oleaut32.dll",
        LOAD_LIBRARY_SEARCH_SYSTEM32, "SysFreeString");

    if (!pSysFreeString) {
        LOG(L"Failed to get SysFreeString, skipping");
        return;
    }

    pSysFreeString(bstrString);
}

// The offline calendar does not use debug symbols. Do not invoke DIA or
// resolve user-supplied symbol paths (including remote and UNC paths).
SymbolEnum::SymbolEnum(HMODULE module, PCWSTR, UndecorateMode mode, Callbacks)
    : m_moduleBase(module), m_undecorateMode(mode) {}

SymbolEnum::SymbolEnum(PCWSTR, HMODULE module, PCWSTR, UndecorateMode mode,
                       Callbacks)
    : m_moduleBase(module), m_undecorateMode(mode) {}

std::optional<SymbolEnum::Symbol> SymbolEnum::GetNextSymbol() {
    return std::nullopt;
}
