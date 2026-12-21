#include "gesture_engine.h"

#include <windows.h>

#include <algorithm>
#include <string>

namespace {

constexpr wchar_t kWindowClass[] = L"ZoomPanAutocadWindow";
constexpr wchar_t kWindowTitle[] = L"Zoom Pan Autocad";
constexpr int kToggleButtonId = 1001;
constexpr int kLogsButtonId = 1002;
constexpr int kPanPixelsPerNotch = 36;
constexpr int kPanMaxStep = 40;
constexpr int kPanIdleTicks = 10;
constexpr int kPanAccumulatorLimit = 100000;
constexpr UINT kPanMessage = WM_APP + 1;
constexpr UINT kZoomMessage = WM_APP + 2;
constexpr UINT_PTR kPanTimerId = 1;
constexpr UINT_PTR kCtrlTimerId = 2;
constexpr DWORD kSyntheticCtrlTimeoutMs = 1000;
constexpr DWORD kTouchpadContextMs = 500;

HWND g_window = nullptr;
HWND g_toggle_button = nullptr;
HWND g_status_text = nullptr;
HWND g_logs_button = nullptr;
HWND g_autocad_window = nullptr;
HWND g_pan_target = nullptr;
HHOOK g_mouse_hook = nullptr;
HHOOK g_keyboard_hook = nullptr;
bool g_enabled = true;
bool g_logs_enabled = true;
bool g_ctrl_down = false;
bool g_ctrl_synthetic = false;
DWORD g_ctrl_down_time = 0;
DWORD g_last_pan_event_time = 0;
bool g_log_initialized = false;
bool g_pan_active = false;
int g_pan_idle_ticks = 0;
int g_pan_acc_x = 0;
int g_pan_acc_y = 0;
POINT g_pan_cursor{};

void log_event(const std::string& text) {
    if (!g_logs_enabled) {
        return;
    }

    wchar_t temp_path[MAX_PATH]{};
    const DWORD length = GetTempPathW(MAX_PATH, temp_path);
    if (length == 0 || length >= MAX_PATH) {
        return;
    }

    const std::wstring path = std::wstring(temp_path) + L"ZoomPanAutocad.log";
    const DWORD disposition = g_log_initialized ? OPEN_ALWAYS : CREATE_ALWAYS;
    HANDLE file = CreateFileW(
        path.c_str(),
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        disposition,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    g_log_initialized = true;

    const std::string line = text + "\r\n";
    DWORD written = 0;
    WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(file);
}

bool is_autocad_window(HWND window) {
    if (window == nullptr) {
        return false;
    }

    DWORD process_id = 0;
    GetWindowThreadProcessId(window, &process_id);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id);
    if (process == nullptr) {
        return false;
    }

    wchar_t path[MAX_PATH]{};
    DWORD size = MAX_PATH;
    const BOOL succeeded = QueryFullProcessImageNameW(process, 0, path, &size);
    CloseHandle(process);
    if (!succeeded) {
        return false;
    }

    std::wstring name = path;
    const std::wstring::size_type separator = name.find_last_of(L"\\/");
    if (separator != std::wstring::npos) {
        name = name.substr(separator + 1);
    }

    return CompareStringOrdinal(name.c_str(), -1, L"acadlt.exe", -1, TRUE) == CSTR_EQUAL;
}

bool is_autocad_lt_foreground() {
    const HWND foreground = GetForegroundWindow();
    if (!is_autocad_window(foreground)) {
        return false;
    }

    g_autocad_window = foreground;
    return true;
}

bool autocad_window_valid() {
    return g_autocad_window != nullptr && IsWindow(g_autocad_window);
}

HWND autocad_window_at_cursor(POINT& cursor) {
    if (!GetCursorPos(&cursor)) {
        return nullptr;
    }

    const HWND under_cursor = WindowFromPoint(cursor);
    if (is_autocad_window(under_cursor)) {
        return under_cursor;
    }
    if (autocad_window_valid()) {
        return g_autocad_window;
    }
    return nullptr;
}

LPARAM point_to_lparam(const POINT& point) {
    return MAKELPARAM(point.x, point.y);
}

void clamp_to_window(HWND window, POINT& point) {
    RECT rect{};
    if (!GetWindowRect(window, &rect) || rect.right <= rect.left || rect.bottom <= rect.top) {
        return;
    }

    point.x = std::clamp(point.x, rect.left, rect.right - 1);
    point.y = std::clamp(point.y, rect.top, rect.bottom - 1);
}

void end_pan_session() {
    if (!g_pan_active) {
        return;
    }

    if (g_pan_target != nullptr && IsWindow(g_pan_target)) {
        SendMessage(g_pan_target, WM_MBUTTONUP, 0, point_to_lparam(g_pan_cursor));
    }

    g_pan_active = false;
    g_pan_target = nullptr;
    g_pan_acc_x = 0;
    g_pan_acc_y = 0;
    if (g_window != nullptr) {
        KillTimer(g_window, kPanTimerId);
    }
    log_event("pan session ended");
}

void start_pan_session() {
    if (g_pan_active) {
        return;
    }

    POINT cursor{};
    const HWND target = autocad_window_at_cursor(cursor);
    if (target == nullptr) {
        log_event("pan target unavailable");
        return;
    }

    g_pan_target = target;
    g_pan_cursor = cursor;
    g_pan_active = true;
    g_pan_idle_ticks = 0;
    g_pan_acc_x = 0;
    g_pan_acc_y = 0;
    SendMessage(g_pan_target, WM_MBUTTONDOWN, MK_MBUTTON, point_to_lparam(cursor));

    if (g_window == nullptr || SetTimer(g_window, kPanTimerId, 16, nullptr) == 0) {
        end_pan_session();
        return;
    }
    log_event("pan session started");
}

void queue_pan(int delta, bool horizontal) {
    if (!g_enabled || delta == 0) {
        return;
    }

    if (!g_pan_active) {
        start_pan_session();
    }
    if (!g_pan_active) {
        return;
    }

    if (horizontal) {
        g_pan_acc_x = std::clamp(g_pan_acc_x + delta, -kPanAccumulatorLimit, kPanAccumulatorLimit);
    } else {
        g_pan_acc_y = std::clamp(g_pan_acc_y + delta, -kPanAccumulatorLimit, kPanAccumulatorLimit);
    }
    g_pan_idle_ticks = 0;
}

void process_pan_accumulators() {
    if (!g_pan_active || g_pan_target == nullptr || !IsWindow(g_pan_target)) {
        return;
    }

    const int pixels_x = zoompan::pan_pixels_for_delta(g_pan_acc_x, kPanPixelsPerNotch);
    const int pixels_y = zoompan::pan_pixels_for_delta(g_pan_acc_y, kPanPixelsPerNotch);
    const int dx = std::clamp(-pixels_x, -kPanMaxStep, kPanMaxStep);
    const int dy = std::clamp(pixels_y, -kPanMaxStep, kPanMaxStep);

    if (dx != 0) {
        g_pan_acc_x += dx * 120 / kPanPixelsPerNotch;
        g_pan_cursor.x += dx;
    }
    if (dy != 0) {
        g_pan_acc_y -= dy * 120 / kPanPixelsPerNotch;
        g_pan_cursor.y += dy;
    }

    if (dx != 0 || dy != 0) {
        clamp_to_window(g_pan_target, g_pan_cursor);
        SendMessage(g_pan_target, WM_MOUSEMOVE, MK_MBUTTON, point_to_lparam(g_pan_cursor));
    }
}

void on_pan_timer() {
    if (!g_pan_active) {
        return;
    }
    if (g_pan_target == nullptr || !IsWindow(g_pan_target)) {
        end_pan_session();
        return;
    }

    process_pan_accumulators();
    if (g_pan_idle_ticks >= kPanIdleTicks) {
        end_pan_session();
        return;
    }
    ++g_pan_idle_ticks;
}

LRESULT CALLBACK keyboard_hook(int code, WPARAM w_param, LPARAM l_param) {
    if (code == HC_ACTION) {
        const auto* info = reinterpret_cast<KBDLLHOOKSTRUCT*>(l_param);
        const bool ctrl_key = info->vkCode == VK_CONTROL || info->vkCode == VK_LCONTROL || info->vkCode == VK_RCONTROL;
        if (ctrl_key) {
            const bool down = w_param == WM_KEYDOWN || w_param == WM_SYSKEYDOWN;
            const bool up = w_param == WM_KEYUP || w_param == WM_SYSKEYUP;
            const bool injected = (info->flags & LLKHF_INJECTED) != 0;
            if (down) {
                const DWORD now = GetTickCount();
                const bool touchpad_context = g_last_pan_event_time != 0
                    && now - g_last_pan_event_time < kTouchpadContextMs;
                g_ctrl_down = true;
                g_ctrl_synthetic = injected || touchpad_context;
                g_ctrl_down_time = now;
                log_event(
                    std::string("ctrl down synthetic=") + (g_ctrl_synthetic ? "1" : "0")
                    + " injected=" + (injected ? "1" : "0"));
                if (g_ctrl_synthetic && g_pan_active && g_window != nullptr) {
                    PostMessage(g_window, kZoomMessage, 0, 0);
                }
            } else if (up) {
                g_ctrl_down = false;
                g_ctrl_synthetic = false;
                log_event(std::string("ctrl up injected=") + (injected ? "1" : "0"));
            }
        }
    }

    return CallNextHookEx(g_keyboard_hook, code, w_param, l_param);
}

void on_ctrl_timer() {
    if (!g_ctrl_down || !g_ctrl_synthetic) {
        return;
    }

    const DWORD now = GetTickCount();
    if (now - g_ctrl_down_time < kSyntheticCtrlTimeoutMs) {
        return;
    }

    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = VK_CONTROL;
    input.ki.dwFlags = KEYEVENTF_KEYUP;
    if (SendInput(1, &input, sizeof(input)) == 1) {
        g_ctrl_down = false;
        g_ctrl_synthetic = false;
        log_event("synthetic ctrl released");
    } else {
        log_event("synthetic ctrl release failed");
    }
}

LRESULT CALLBACK mouse_hook(int code, WPARAM w_param, LPARAM l_param) {
    if (code == HC_ACTION && g_enabled && g_window != nullptr) {
        const auto* info = reinterpret_cast<MSLLHOOKSTRUCT*>(l_param);
        const bool injected = (info->flags & LLMHF_INJECTED) != 0;
        const bool wheel = w_param == WM_MOUSEWHEEL || w_param == WM_MOUSEHWHEEL;

        if (!injected && wheel) {
            const int delta = static_cast<short>(HIWORD(info->mouseData));
            const bool autocad = is_autocad_lt_foreground();
            const bool control = g_ctrl_down;
            if (autocad) {
                log_event(
                    "wheel delta=" + std::to_string(delta)
                    + " autocad=1"
                    + " control=" + (control ? "1" : "0"));
            }

            const zoompan::GestureSample sample{autocad, control, injected, delta};
            const zoompan::GestureAction action = zoompan::classify_gesture(sample);
            if (action == zoompan::GestureAction::Pan) {
                g_last_pan_event_time = GetTickCount();
                log_event("pan requested");
                PostMessage(g_window, kPanMessage, w_param == WM_MOUSEHWHEEL ? 1 : 0, static_cast<LPARAM>(delta));
                return 1;
            }
            if (action == zoompan::GestureAction::Zoom) {
                log_event("zoom passed through");
                PostMessage(g_window, kZoomMessage, 0, 0);
            }
        }
    }

    return CallNextHookEx(g_mouse_hook, code, w_param, l_param);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w_param, LPARAM l_param) {
    switch (message) {
    case WM_CREATE: {
        SetWindowTextW(window, kWindowTitle);
        g_toggle_button = CreateWindowW(
            L"BUTTON",
            L"Desactiver",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            10,
            10,
            180,
            30,
            window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kToggleButtonId)),
            nullptr,
            nullptr);
        g_logs_button = CreateWindowW(
            L"BUTTON",
            L"Desactiver logs",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            200,
            10,
            180,
            30,
            window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kLogsButtonId)),
            nullptr,
            nullptr);
        CreateWindowW(
            L"STATIC",
            L"Zoom : pincer (Ctrl + molette). Pan : deux doigts / molette seule.",
            WS_CHILD | WS_VISIBLE,
            10,
            50,
            420,
            30,
            window,
            nullptr,
            nullptr,
            nullptr);
        g_status_text = CreateWindowW(
            L"STATIC",
            L"Statut : Actif",
            WS_CHILD | WS_VISIBLE,
            10,
            85,
            420,
            20,
            window,
            nullptr,
            nullptr,
            nullptr);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w_param) == kToggleButtonId) {
            g_enabled = !g_enabled;
            if (!g_enabled) {
                end_pan_session();
            }
            if (g_toggle_button != nullptr) {
                SetWindowTextW(g_toggle_button, g_enabled ? L"Desactiver" : L"Activer");
            }
            if (g_status_text != nullptr) {
                SetWindowTextW(g_status_text, g_enabled ? L"Statut : Actif" : L"Statut : Inactif");
            }
            return 0;
        }
        if (LOWORD(w_param) == kLogsButtonId) {
            g_logs_enabled = !g_logs_enabled;
            if (g_logs_button != nullptr) {
                SetWindowTextW(g_logs_button, g_logs_enabled ? L"Desactiver logs" : L"Activer logs");
            }
            return 0;
        }
        break;
    case kPanMessage:
        queue_pan(static_cast<int>(l_param), w_param != 0);
        return 0;
    case kZoomMessage:
        end_pan_session();
        return 0;
    case WM_TIMER:
        if (w_param == kPanTimerId) {
            on_pan_timer();
            return 0;
        }
        if (w_param == kCtrlTimerId) {
            on_ctrl_timer();
            return 0;
        }
        break;
    case WM_DESTROY:
        KillTimer(window, kCtrlTimerId);
        end_pan_session();
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }

    return DefWindowProc(window, message, w_param, l_param);
}

}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show_command) {
    g_ctrl_down = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    g_ctrl_synthetic = false;

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
    window_class.lpszClassName = kWindowClass;

    if (RegisterClassExW(&window_class) == 0) {
        return 1;
    }

    g_window = CreateWindowExW(
        0,
        kWindowClass,
        kWindowTitle,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        520,
        150,
        nullptr,
        nullptr,
        instance,
        nullptr);
    if (g_window == nullptr) {
        return 1;
    }
    SetWindowTextW(g_window, kWindowTitle);

    g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook, instance, 0);
    if (g_mouse_hook == nullptr) {
        DestroyWindow(g_window);
        return 1;
    }

    g_keyboard_hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboard_hook, instance, 0);
    if (g_keyboard_hook == nullptr) {
        UnhookWindowsHookEx(g_mouse_hook);
        g_mouse_hook = nullptr;
        DestroyWindow(g_window);
        return 1;
    }

    if (SetTimer(g_window, kCtrlTimerId, 100, nullptr) == 0) {
        UnhookWindowsHookEx(g_keyboard_hook);
        g_keyboard_hook = nullptr;
        UnhookWindowsHookEx(g_mouse_hook);
        g_mouse_hook = nullptr;
        DestroyWindow(g_window);
        return 1;
    }
    log_event("hook installed");

    ShowWindow(g_window, show_command);
    UpdateWindow(g_window);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    end_pan_session();
    KillTimer(g_window, kCtrlTimerId);
    UnhookWindowsHookEx(g_keyboard_hook);
    g_keyboard_hook = nullptr;
    UnhookWindowsHookEx(g_mouse_hook);
    g_mouse_hook = nullptr;
    g_window = nullptr;
    return static_cast<int>(message.wParam);
}
