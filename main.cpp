#include "utils.h"

#include <Windows.h>
#include <mmsystem.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <type_traits>

// timeBeginPeriod / timeEndPeriod. winmm.dll ships with Windows, so the build stays a single EXE.
#pragma comment(lib, "winmm.lib")

namespace {
constexpr wchar_t kGameExeName[] = L"left4dead2.exe";
constexpr wchar_t kClientModuleName[] = L"client.dll";
constexpr wchar_t kSingleInstanceMutexName[] = L"Local\\Left4Dead2-Autobhop";
constexpr wchar_t kConsoleTitle[] = L"Left4Dead2-Autobhop";
constexpr char kProjectUrl[] = "https://github.com/Efah-Dev/Left4Dead2-Autobhop";

// Offsets are intentionally hard-coded.
constexpr std::uintptr_t kPlayerBaseOffset = 0x726BD8;
constexpr std::uintptr_t kMFlagsOffset = 0xF0;

// Source engine m_fFlags bit that is set while the player stands on the ground.
constexpr std::uint32_t kFlOnGround = 0x1;

constexpr WPARAM kSpaceKey = VK_SPACE;
constexpr LPARAM kJumpLParam = 0x390000; // Scan code 0x39 = Space.

constexpr int kToggleKey = VK_F8;        // Toggle autobhop (only while the game is focused).
constexpr int kExitKey = VK_F9;          // Ctrl+F9 exits the program.

constexpr DWORD kIdleSleepMs = 1;
constexpr DWORD kWaitPollMs = 100;
constexpr int kProcessSearchEveryNPolls = 5; // About every 500 ms.
constexpr UINT kSendTimeoutMs = 100;

struct HandleCloser {
    void operator()(HANDLE handle) const noexcept {
        if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
    }
};

using UniqueHandle = std::unique_ptr<std::remove_pointer_t<HANDLE>, HandleCloser>;

class TimerResolutionGuard {
public:
    TimerResolutionGuard() noexcept : active_(timeBeginPeriod(1) == TIMERR_NOERROR) {}

    ~TimerResolutionGuard() {
        if (active_) {
            timeEndPeriod(1);
        }
    }

    TimerResolutionGuard(const TimerResolutionGuard&) = delete;
    TimerResolutionGuard& operator=(const TimerResolutionGuard&) = delete;

private:
    bool active_;
};

bool is_key_down(int virtualKey) noexcept {
    return (GetAsyncKeyState(virtualKey) & 0x8000) != 0;
}

// Reports a key only once per physical press.
class KeyEdge {
public:
    explicit KeyEdge(int virtualKey) noexcept : virtualKey_(virtualKey) {}

    bool pressed() noexcept {
        const bool down = is_key_down(virtualKey_);
        const bool justPressed = down && !wasDown_;
        wasDown_ = down;
        return justPressed;
    }

private:
    int virtualKey_;
    bool wasDown_ = false;
};

bool exit_requested(KeyEdge& exitKey) noexcept {
    // Always sample the edge so its state stays in sync, then require Ctrl.
    const bool exitPressed = exitKey.pressed();
    return exitPressed && is_key_down(VK_CONTROL);
}

// The console stays open while the program runs. Give it a title, a fixed size,
// and turn off QuickEdit.
void setup_console() noexcept {
    SetConsoleTitleW(kConsoleTitle);

    // With QuickEdit on, a click into the console starts a text selection, which pauses
    // all console output. The next status line would then freeze the whole program.
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (input != nullptr && input != INVALID_HANDLE_VALUE && GetConsoleMode(input, &mode)) {
        SetConsoleMode(input, (mode & ~static_cast<DWORD>(ENABLE_QUICK_EDIT_MODE)) | ENABLE_EXTENDED_FLAGS);
    }

    HWND consoleWindow = GetConsoleWindow();
    if (consoleWindow == nullptr) {
        return;
    }

    // No resizing border and no maximize button.
    LONG_PTR style = GetWindowLongPtrW(consoleWindow, GWL_STYLE);
    style &= ~static_cast<LONG_PTR>(WS_SIZEBOX | WS_MAXIMIZEBOX);
    SetWindowLongPtrW(consoleWindow, GWL_STYLE, style);

    // Also remove "Size" and "Maximize" from the window menu (Alt+Space).
    if (HMENU systemMenu = GetSystemMenu(consoleWindow, FALSE)) {
        DeleteMenu(systemMenu, SC_SIZE, MF_BYCOMMAND);
        DeleteMenu(systemMenu, SC_MAXIMIZE, MF_BYCOMMAND);
    }

    SetWindowPos(
        consoleWindow,
        nullptr,
        0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

template <typename T>
bool read_process_value(HANDLE process, std::uintptr_t address, T& value) noexcept {
    SIZE_T bytesRead = 0;
    return ReadProcessMemory(
        process,
        reinterpret_cast<LPCVOID>(address),
        &value,
        sizeof(T),
        &bytesRead) != FALSE &&
        bytesRead == sizeof(T);
}

bool has_exited(HANDLE process) noexcept {
    return WaitForSingleObject(process, 0) == WAIT_OBJECT_0;
}

DWORD window_process_id(HWND window) noexcept {
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    return processId;
}

UniqueHandle open_game_process(DWORD processId) {
    UniqueHandle process(OpenProcess(PROCESS_VM_READ | SYNCHRONIZE, FALSE, processId));
    if (!process) {
        if (GetLastError() == ERROR_ACCESS_DENIED) {
            throw std::runtime_error(
                "Could not open the game process (access denied).\n"
                "If the game runs as administrator, run this program as administrator too.");
        }

        throw std::runtime_error("Could not open the game process!");
    }

    return process;
}

struct GameSession {
    DWORD processId = 0;
    UniqueHandle process;
    std::uintptr_t clientBaseAddress = 0;
};

enum class WaitResult { Ready, ExitRequested };

// Waits until left4dead2.exe is running and has loaded client.dll.
// Works for both the Direct3D 9 and the Vulkan renderer because it does not depend on the window title.
WaitResult wait_for_game(GameSession& session, KeyEdge& exitKey) {
    bool loadingAnnounced = false;

    for (int poll = 0;; ++poll) {
        if (exit_requested(exitKey)) {
            return WaitResult::ExitRequested;
        }

        if (poll % kProcessSearchEveryNPolls == 0) {
            if (!session.process) {
                const DWORD processId = find_process_id_by_name(kGameExeName);
                if (processId != 0) {
                    session.process = open_game_process(processId);
                    session.processId = processId;
                    std::cout << "Game found! (PID " << processId << ")\n";
                }
            }

            if (session.process) {
                if (has_exited(session.process.get())) {
                    // The game closed while it was still loading; start over.
                    session = GameSession{};
                    loadingAnnounced = false;
                }
                else {
                    session.clientBaseAddress = get_module_base_address(session.processId, kClientModuleName);
                    if (session.clientBaseAddress != 0) {
                        return WaitResult::Ready;
                    }

                    if (!loadingAnnounced) {
                        std::cout << "Game loading...\n";
                        loadingAnnounced = true;
                    }
                }
            }
        }

        Sleep(kWaitPollMs);
    }
}

void send_jump_key(HWND gameWindow, UINT message) noexcept {
    // Like SendMessage, but cannot hang forever if the game stops responding.
    SendMessageTimeoutW(
        gameWindow,
        message,
        kSpaceKey,
        kJumpLParam,
        SMTO_NORMAL | SMTO_ABORTIFHUNG,
        kSendTimeoutMs,
        nullptr);
}

void run_bhop_tick(HWND gameWindow, HANDLE process, std::uintptr_t clientBaseAddress) noexcept {
    std::uint32_t playerBasePointer = 0;
    if (!read_process_value(process, clientBaseAddress + kPlayerBaseOffset, playerBasePointer)) {
        return;
    }

    // No local player yet (main menu, loading screen).
    if (playerBasePointer == 0) {
        return;
    }

    std::uint32_t flags = 0;
    if (!read_process_value(process, static_cast<std::uintptr_t>(playerBasePointer) + kMFlagsOffset, flags)) {
        return;
    }

    // Press Space on the ground, release it in the air, so every landing is a fresh press.
    const bool onGround = (flags & kFlOnGround) != 0;
    send_jump_key(gameWindow, onGround ? WM_KEYDOWN : WM_KEYUP);
}

enum class LoopResult { GameClosed, ExitRequested };

LoopResult run_bhop_loop(
    const GameSession& session,
    KeyEdge& toggleKey,
    KeyEdge& exitKey,
    bool& enabled) {
    while (true) {
        if (has_exited(session.process.get())) {
            return LoopResult::GameClosed;
        }

        if (exit_requested(exitKey)) {
            return LoopResult::ExitRequested;
        }

        // Compare by process id instead of a cached window handle, so it keeps working
        // even if the game recreates its window (e.g. after changing video settings).
        HWND foregroundWindow = GetForegroundWindow();
        const bool gameFocused =
            foregroundWindow != nullptr && window_process_id(foregroundWindow) == session.processId;

        const bool togglePressed = toggleKey.pressed();
        if (gameFocused && togglePressed) {
            enabled = !enabled;
            std::cout << (enabled ? "Autobhop: ON\n" : "Autobhop: OFF\n") << std::flush;
            Beep(enabled ? 880 : 440, 80);
        }

        if (!enabled || !gameFocused || !is_key_down(VK_SPACE)) {
            Sleep(kIdleSleepMs);
            continue;
        }

        run_bhop_tick(foregroundWindow, session.process.get(), session.clientBaseAddress);

        // Keep Sleep(0) while actively bhopping: non-zero sleeps can break continuous bhop.
        Sleep(0);
    }
}

int run() {
    HANDLE rawMutex = CreateMutexW(nullptr, FALSE, kSingleInstanceMutexName);
    const DWORD mutexError = GetLastError();
    UniqueHandle singleInstanceMutex(rawMutex);
    if (!singleInstanceMutex) {
        throw std::runtime_error("Could not create the single-instance mutex!");
    }
    if (mutexError == ERROR_ALREADY_EXISTS) {
        throw std::runtime_error("Autobhop is already running.");
    }

    const TimerResolutionGuard timerResolution;

    std::cout << "Left4Dead2-Autobhop\n"
        << "  " << kProjectUrl << "\n\n"
        << "Preset base address parameters:\n"
        << "  PlayerBase offset = " << std::hex << std::uppercase << kPlayerBaseOffset << "\n"
        << "  mFlags offset = " << kMFlagsOffset << "\n"
        << std::dec << std::nouppercase
        << "  Process = left4dead2.exe (Direct3D 9 and Vulkan)\n\n"
        << "Hotkeys:\n"
        << "  Hold Space  autobhop\n"
        << "  F8          turn autobhop on/off (beeps: high = on, low = off)\n"
        << "  Ctrl+F9     exit\n\n"
        << "Launch the game from Steam.\n";

    KeyEdge toggleKey(kToggleKey);
    KeyEdge exitKey(kExitKey);
    bool enabled = true;

    while (true) {
        std::cout << "Waiting for Left 4 Dead 2...\n";

        GameSession session;
        if (wait_for_game(session, exitKey) == WaitResult::ExitRequested) {
            break;
        }

        std::cout << "Autobhop is now functional!" << (enabled ? "\n" : " (currently OFF, press F8)\n");

        if (run_bhop_loop(session, toggleKey, exitKey, enabled) == LoopResult::ExitRequested) {
            break;
        }

        // The game was closed: go back to waiting so a restarted game is picked up again.
        std::cout << "Game closed.\n";
    }

    Beep(330, 150);
    return EXIT_SUCCESS;
}
} // namespace

int main() {
    setup_console();

    try {
        return run();
    }
    catch (const std::exception& exception) {
        std::cerr << "Error: " << exception.what() << "\n\nPress Enter to exit...";
        std::cin.get();
        return EXIT_FAILURE;
    }
}
