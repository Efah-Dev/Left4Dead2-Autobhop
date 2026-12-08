#include "utils.h"

#include <Windows.h>
#include <TlHelp32.h>

#include <cstdint>

namespace {
class ScopedSnapshot {
public:
    explicit ScopedSnapshot(HANDLE handle) noexcept : handle_(handle) {}

    ~ScopedSnapshot() {
        if (valid()) {
            CloseHandle(handle_);
        }
    }

    ScopedSnapshot(const ScopedSnapshot&) = delete;
    ScopedSnapshot& operator=(const ScopedSnapshot&) = delete;

    bool valid() const noexcept {
        return handle_ != nullptr && handle_ != INVALID_HANDLE_VALUE;
    }

    HANDLE get() const noexcept {
        return handle_;
    }

private:
    HANDLE handle_;
};

bool names_equal(const wchar_t* left, const wchar_t* right) noexcept {
    return CompareStringOrdinal(left, -1, right, -1, TRUE) == CSTR_EQUAL;
}
} // namespace

DWORD find_process_id_by_name(const wchar_t* exeName) noexcept {
    ScopedSnapshot snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snapshot.valid()) {
        return 0;
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);

    for (BOOL found = Process32FirstW(snapshot.get(), &entry); found;
         found = Process32NextW(snapshot.get(), &entry)) {
        if (names_equal(entry.szExeFile, exeName)) {
            return entry.th32ProcessID;
        }
    }

    return 0;
}

std::uintptr_t get_module_base_address(DWORD processId, const wchar_t* moduleName) noexcept {
    // While the game is still starting this call can fail with ERROR_BAD_LENGTH
    // or ERROR_PARTIAL_COPY. That is not fatal: the caller simply tries again later.
    ScopedSnapshot snapshot(CreateToolhelp32Snapshot(
        TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
        processId));
    if (!snapshot.valid()) {
        return 0;
    }

    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);

    for (BOOL found = Module32FirstW(snapshot.get(), &entry); found;
         found = Module32NextW(snapshot.get(), &entry)) {
        if (names_equal(entry.szModule, moduleName)) {
            return reinterpret_cast<std::uintptr_t>(entry.modBaseAddr);
        }
    }

    return 0;
}
