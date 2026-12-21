#include "gesture_engine.h"

#include <windows.h>

#include <algorithm>
#include <string>

namespace {

constexpr wchar_t kWindowClass[] = L"ZoomPanAutocadWindow";
constexpr wchar_t kWindowTitle[] = L"Zoom / Pan AutoCAD LT";
constexpr int kToggleButtonId = 1001;
constexpr int kPanPixelsPerNotch = 36;
constexpr UINT kPanVerticalMessage = WM_APP + 1;
constexpr UINT kPanHorizontalMessage = WM_APP + 2;
constexpr UINT kZoomMessage = WM_APP + 3;

HWND g_window = nullptr;
HWND g_autocad_window = nullptr;
HHOOK g_mouse_hook = nullptr;
bool g_enabled = true;
bool g_log_initialized = false;

void log_event(const std::string& text) {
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

int clamp_coordinate(int value, int maximum) {
    const int upper = maximum > 0 ? maximum - 1 : 0;
    return std::clamp(value, 0, upper);
}

void zoom_by(int wheel_delta) {
    if (wheel_delta == 0) {
        return;
    }

    POINT cursor{};
    const HWND target_window = autocad_window_at_cursor(cursor);
    if (target_window == nullptr) {
        log_event("autocad window unavailable for zoom");
        return;
    }

    const WPARAM wheel_data = MAKEWPARAM(0, static_cast<WORD>(wheel_delta));
    SendMessage(target_window, WM_MOUSEWHEEL, wheel_data, point_to_lparam(cursor));
    log_event(
        "zoom message sent target=" + std::to_string(reinterpret_cast<ULONG_PTR>(target_window))
        + " delta=" + std::to_string(wheel_delta));
}

void pan_by(int wheel_delta, bool horizontal) {
    const int distance = zoompan::pan_pixels_for_delta(wheel_delta, kPanPixelsPerNotch);
    log_event("pan distance=" + std::to_string(distance) + " horizontal=" + (horizontal ? "1" : "0"));
    if (distance == 0) {
        return;
    }

    POINT start{};
    const HWND target_window = autocad_window_at_cursor(start);
    if (target_window == nullptr) {
        log_event("autocad window unavailable for pan");
        return;
    }

    POINT target = start;
    if (horizontal) {
        target.x = clamp_coordinate(start.x + distance, GetSystemMetrics(SM_CXSCREEN));
    } else {
        target.y = clamp_coordinate(start.y - distance, GetSystemMetrics(SM_CYSCREEN));
    }

    SendMessage(target_window, WM_MBUTTONDOWN, MK_MBUTTON, point_to_lparam(start));
    constexpr int steps = 12;
    for (int step = 1; step <= steps; ++step) {
        const POINT point{
            start.x + (target.x - start.x) * step / steps,
            start.y + (target.y - start.y) * step / steps,
        };
        SendMessage(target_window, WM_MOUSEMOVE, MK_MBUTTON, point_to_lparam(point));
        Sleep(2);
    }
    SendMessage(target_window, WM_MBUTTONUP, 0, point_to_lparam(target));
    log_event("pan messages sent target=" + std::to_string(reinterpret_cast<ULONG_PTR>(target_window)));
}

LRESULT CALLBACK mouse_hook(int code, WPARAM w_param, LPARAM l_param) {
    if (code == HC_ACTION && g_enabled && g_window != nullptr) {
        const auto* info = reinterpret_cast<MSLLHOOKSTRUCT*>(l_param);
        const bool injected = (info->flags & LLMHF_INJECTED) != 0;
        const bool wheel = w_param == WM_MOUSEWHEEL || w_param == WM_MOUSEHWHEEL;

        if (!injected && wheel) {
            const int delta = static_cast<short>(HIWORD(info->mouseData));
            const bool autocad = is_autocad_lt_foreground();
            const bool control = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            if (autocad) {
                log_event(
                    "wheel delta=" + std::to_string(delta)
                    + " autocad=1"
                    + " control=" + (control ? "1" : "0"));
            }

            const zoompan::GestureSample sample{autocad, control, injected, delta};
            const zoompan::GestureAction action = zoompan::classify_gesture(sample);
            if (action == zoompan::GestureAction::Pan) {
                const UINT message = w_param == WM_MOUSEWHEEL
                    ? kPanVerticalMessage
                    : kPanHorizontalMessage;
                log_event("pan requested");
                PostMessage(g_window, message, 0, static_cast<LPARAM>(delta));
                return 1;
            }
            if (action == zoompan::GestureAction::Zoom) {
                log_event("zoom requested");
                PostMessage(g_window, kZoomMessage, 0, static_cast<LPARAM>(delta));
                return 1;
            }
        }
    }

    return CallNextHookEx(g_mouse_hook, code, w_param, l_param);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM w_param, LPARAM l_param) {
    switch (message) {
    case WM_CREATE: {
        CreateWindowW(
            L"BUTTON",
            L"Désactiver",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            10,
            10,
            180,
            30,
            window,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kToggleButtonId)),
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
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w_param) == kToggleButtonId) {
            g_enabled = !g_enabled;
            SetWindowTextW(GetDlgItem(window, kToggleButtonId), g_enabled ? L"Désactiver" : L"Activer");
            return 0;
        }
        break;
    case kPanVerticalMessage:
        pan_by(static_cast<int>(l_param), false);
        return 0;
    case kPanHorizontalMessage:
        pan_by(static_cast<int>(l_param), true);
        return 0;
    case kZoomMessage:
        zoom_by(static_cast<int>(l_param));
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }

    return DefWindowProc(window, message, w_param, l_param);
}

}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show_command) {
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
        460,
        120,
        nullptr,
        nullptr,
        instance,
        nullptr);
    if (g_window == nullptr) {
        return 1;
    }

    g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook, instance, 0);
    if (g_mouse_hook == nullptr) {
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

    UnhookWindowsHookEx(g_mouse_hook);
    g_mouse_hook = nullptr;
    g_window = nullptr;
    return static_cast<int>(message.wParam);
}
