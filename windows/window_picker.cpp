#include "window_picker.h"

#include <dxgi1_2.h>
#include <winrt/base.h>

#include <algorithm>
#include <array>
#include <cwctype>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace frameception {
namespace {

constexpr wchar_t kPickerClass[] = L"FrameceptionWindowPicker";
constexpr int kSearchId = 100;
constexpr int kListId = 101;
constexpr int kRefreshId = 102;
constexpr int kModeId = 103;
constexpr int kAdapterId = 104;
constexpr int kCaptureId = IDOK;
constexpr int kCancelId = IDCANCEL;

[[noreturn]] void fail_win32(char const* what) {
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), what);
}

struct WindowChoice {
    HWND handle = nullptr;
    DWORD process_id = 0;
    std::wstring title;
    std::wstring process;
    bool minimised = false;
};

struct WindowList {
    std::vector<WindowChoice> windows;
    bool failed = false;
};

struct AdapterChoice {
    LUID luid{};
    UINT vendor = 0;
    std::wstring name;
};

std::vector<AdapterChoice> enumerate_adapters() {
    winrt::com_ptr<IDXGIFactory1> factory;
    winrt::check_hresult(CreateDXGIFactory1(winrt::guid_of<IDXGIFactory1>(),
                                            factory.put_void()));
    std::vector<AdapterChoice> adapters;
    for (UINT index = 0;; ++index) {
        winrt::com_ptr<IDXGIAdapter1> adapter;
        HRESULT result = factory->EnumAdapters1(index, adapter.put());
        if (result == DXGI_ERROR_NOT_FOUND) break;
        winrt::check_hresult(result);
        DXGI_ADAPTER_DESC1 description{};
        winrt::check_hresult(adapter->GetDesc1(&description));
        if ((description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) continue;
        adapters.push_back({description.AdapterLuid, description.VendorId,
                            description.Description});
    }
    return adapters;
}

std::wstring process_name(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    std::array<wchar_t, 4096> path{};
    DWORD length = static_cast<DWORD>(path.size());
    bool found = QueryFullProcessImageNameW(process, 0, path.data(), &length) != FALSE;
    CloseHandle(process);
    if (!found) return {};
    std::wstring name(path.data(), length);
    auto separator = name.find_last_of(L"\\/");
    return separator == std::wstring::npos ? name : name.substr(separator + 1);
}

BOOL CALLBACK collect_window(HWND hwnd, LPARAM parameter) {
    auto& list = *reinterpret_cast<WindowList*>(parameter);
    if (!IsWindowVisible(hwnd)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) return TRUE;
    try {
        int length = (std::min)((std::max)(GetWindowTextLengthW(hwnd), 0), 1024);
        std::wstring title(static_cast<std::size_t>(length) + 1, L'\0');
        int copied = GetWindowTextW(hwnd, title.data(), length + 1);
        title.resize(static_cast<std::size_t>((std::max)(copied, 0)));
        for (auto& ch : title) {
            if (ch < L' ') ch = L' ';
        }
        list.windows.push_back({hwnd, pid, std::move(title), process_name(pid),
                                IsIconic(hwnd) != FALSE});
    } catch (...) {
        list.failed = true;
        return FALSE;
    }
    return TRUE;
}

std::vector<WindowChoice> enumerate_windows() {
    WindowList list;
    if (!EnumWindows(collect_window, reinterpret_cast<LPARAM>(&list)) || list.failed) {
        throw std::runtime_error("Could not enumerate windows.");
    }
    std::stable_sort(list.windows.begin(), list.windows.end(),
                     [](WindowChoice const& a, WindowChoice const& b) {
        if (a.title.empty() != b.title.empty()) return !a.title.empty();
        if (a.title != b.title) return a.title < b.title;
        return a.process < b.process;
    });
    return std::move(list.windows);
}

std::wstring folded(std::wstring text) {
    std::transform(text.begin(), text.end(), text.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(static_cast<wint_t>(ch)));
    });
    return text;
}

std::wstring label_for(WindowChoice const& choice) {
    std::wstring label = choice.title.empty() ? L"(Untitled window)" : choice.title;
    if (!choice.process.empty()) {
        label += L"  (" + choice.process + L")";
    } else {
        label += L"  (process " + std::to_wstring(choice.process_id) + L")";
    }
    if (choice.minimised) label += L"  [minimised]";
    return label;
}

struct PickerState {
    HWND window = nullptr;
    HWND search_label = nullptr;
    HWND search = nullptr;
    HWND adapter_label = nullptr;
    HWND adapter = nullptr;
    HWND mode_label = nullptr;
    HWND mode = nullptr;
    HWND list = nullptr;
    HWND status = nullptr;
    HWND refresh = nullptr;
    HWND capture = nullptr;
    HWND cancel = nullptr;
    WindowSelection selected;
    std::vector<WindowChoice> choices;
    std::vector<AdapterChoice> adapters;
    bool finished = false;
    bool failed = false;

    ~PickerState() {
        if (window && IsWindow(window)) DestroyWindow(window);
    }
};

HWND make_control(HWND parent, wchar_t const* type, wchar_t const* text,
                  DWORD style, DWORD extended_style, int id) {
    HWND control = CreateWindowExW(
        extended_style, type, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
        parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        GetModuleHandleW(nullptr), nullptr);
    if (!control) fail_win32("CreateWindowExW");
    SendMessageW(control, WM_SETFONT,
                 reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
    return control;
}

void layout(PickerState const& state, int width, int height) {
    int const margin = 16;
    int const content_width = (std::max)(0, width - 2 * margin);
    int const button_width = 105;
    int const button_y = (std::max)(0, height - 46);
    int const status_y = (std::max)(0, button_y - 28);
    int const list_top = 198;
    int const list_height = (std::max)(0, status_y - list_top - 8);

    MoveWindow(state.search_label, margin, 12, content_width, 20, TRUE);
    MoveWindow(state.search, margin, 35, content_width, 27, TRUE);
    MoveWindow(state.adapter_label, margin, 73, content_width, 20, TRUE);
    MoveWindow(state.adapter, margin, 96, content_width, 220, TRUE);
    MoveWindow(state.mode_label, margin, 132, content_width, 20, TRUE);
    MoveWindow(state.mode, margin, 155, content_width, 220, TRUE);
    MoveWindow(state.list, margin, list_top, content_width, list_height, TRUE);
    MoveWindow(state.status, margin, status_y, content_width, 22, TRUE);
    MoveWindow(state.refresh, margin, button_y, button_width, 30, TRUE);
    MoveWindow(state.cancel, (std::max)(margin, width - margin - button_width),
               button_y, button_width, 30, TRUE);
    MoveWindow(state.capture, (std::max)(margin, width - margin - 2 * button_width - 8),
               button_y, button_width, 30, TRUE);
}

void show_choices(PickerState& state) {
    int length = GetWindowTextLengthW(state.search);
    std::wstring search(static_cast<std::size_t>((std::max)(length, 0)) + 1, L'\0');
    int copied = GetWindowTextW(state.search, search.data(), length + 1);
    search.resize(static_cast<std::size_t>((std::max)(copied, 0)));
    search = folded(std::move(search));

    SendMessageW(state.list, LB_RESETCONTENT, 0, 0);
    std::size_t shown = 0;
    for (std::size_t index = 0; index < state.choices.size(); ++index) {
        auto const& choice = state.choices[index];
        std::wstring label = label_for(choice);
        if (!search.empty() && folded(label).find(search) == std::wstring::npos) continue;
        LRESULT row = SendMessageW(state.list, LB_ADDSTRING, 0,
                                   reinterpret_cast<LPARAM>(label.c_str()));
        if (row == LB_ERR || row == LB_ERRSPACE) {
            throw std::runtime_error("Could not add a window to the picker.");
        }
        LRESULT stored = SendMessageW(state.list, LB_SETITEMDATA,
                                      static_cast<WPARAM>(row), static_cast<LPARAM>(index));
        if (stored == LB_ERR) throw std::runtime_error("Could not store a window selection.");
        ++shown;
    }
    std::wstring status = std::to_wstring(shown) + L" visible window(s). ";
    status += L"Restore a minimised window before capturing it.";
    SetWindowTextW(state.status, status.c_str());
}

void refresh_choices(PickerState& state) {
    state.choices = enumerate_windows();
    show_choices(state);
}

void accept_selection(PickerState& state) {
    LRESULT row = SendMessageW(state.list, LB_GETCURSEL, 0, 0);
    if (row == LB_ERR) {
        MessageBoxW(state.window, L"Select a window first.", L"Frameception",
                    MB_OK | MB_ICONINFORMATION);
        return;
    }
    LRESULT data = SendMessageW(state.list, LB_GETITEMDATA, static_cast<WPARAM>(row), 0);
    if (data == LB_ERR || static_cast<std::size_t>(data) >= state.choices.size()) {
        throw std::runtime_error("The selected window could not be found.");
    }
    auto const& choice = state.choices[static_cast<std::size_t>(data)];
    DWORD current_pid = 0;
    GetWindowThreadProcessId(choice.handle, &current_pid);
    if (!IsWindow(choice.handle) || !IsWindowVisible(choice.handle) ||
        current_pid != choice.process_id) {
        MessageBoxW(state.window, L"That window is no longer available. The list will be refreshed.",
                    L"Frameception", MB_OK | MB_ICONINFORMATION);
        refresh_choices(state);
        return;
    }
    if (IsIconic(choice.handle)) {
        MessageBoxW(state.window, L"Restore the minimised window, then select it again.",
                    L"Frameception", MB_OK | MB_ICONINFORMATION);
        return;
    }
    LRESULT mode = SendMessageW(state.mode, CB_GETCURSEL, 0, 0);
    if (mode == CB_ERR || mode > 2) throw std::runtime_error("Invalid preview mode.");
    state.selected.window = choice.handle;
    state.selected.mode = mode == 1 ? PreviewMode::motion_24
                        : mode == 2 ? PreviewMode::motion_30
                                    : PreviewMode::pass_through;
    LRESULT adapter_index = SendMessageW(state.adapter, CB_GETCURSEL, 0, 0);
    if (adapter_index == CB_ERR ||
        (adapter_index > 0 &&
         static_cast<std::size_t>(adapter_index - 1) >= state.adapters.size())) {
        throw std::runtime_error("Invalid graphics adapter selection.");
    }
    if (adapter_index > 0) {
        state.selected.explicit_adapter = true;
        state.selected.adapter_luid =
            state.adapters[static_cast<std::size_t>(adapter_index - 1)].luid;
    }
    DestroyWindow(state.window);
}

LRESULT CALLBACK picker_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    auto* state = reinterpret_cast<PickerState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
        state = static_cast<PickerState*>(create->lpCreateParams);
        state->window = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(hwnd, message, wp, lp);

    try {
        switch (message) {
        case WM_CREATE: {
            state->search_label = make_control(hwnd, L"STATIC", L"Search windows (optional):",
                                               0, 0, 0);
            state->search = make_control(hwnd, L"EDIT", L"",
                                         WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                         kSearchId);
            SendMessageW(state->search, EM_SETLIMITTEXT, 256, 0);
            state->adapter_label = make_control(
                hwnd, L"STATIC", L"Graphics adapter (NVIDIA preferred when available):", 0, 0, 0);
            state->adapter = make_control(hwnd, L"COMBOBOX", L"",
                                          WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                                          0, kAdapterId);
            LRESULT automatic = SendMessageW(
                state->adapter, CB_ADDSTRING, 0,
                reinterpret_cast<LPARAM>(L"Automatic (Windows default)"));
            if (automatic == CB_ERR || automatic == CB_ERRSPACE) {
                throw std::runtime_error("Could not add the automatic graphics adapter.");
            }
            try {
                state->adapters = enumerate_adapters();
            } catch (winrt::hresult_error const& error) {
                std::wcerr << L"Graphics adapter enumeration failed: "
                           << error.message().c_str() << L'\n';
                SetWindowTextW(state->adapter_label,
                               L"Graphics adapter (list unavailable; Windows default only):");
            }
            WPARAM preferred = 0;
            for (std::size_t index = 0; index < state->adapters.size(); ++index) {
                auto const& adapter = state->adapters[index];
                LRESULT added = SendMessageW(state->adapter, CB_ADDSTRING, 0,
                                             reinterpret_cast<LPARAM>(adapter.name.c_str()));
                if (added == CB_ERR || added == CB_ERRSPACE) {
                    throw std::runtime_error("Could not add a graphics adapter.");
                }
                if (preferred == 0 && adapter.vendor == 0x10de) {
                    preferred = static_cast<WPARAM>(index + 1);
                }
            }
            SendMessageW(state->adapter, CB_SETCURSEL, preferred, 0);
            state->mode_label = make_control(hwnd, L"STATIC", L"Preview mode:", 0, 0, 0);
            state->mode = make_control(hwnd, L"COMBOBOX", L"",
                                       WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                                       0, kModeId);
            for (auto text : {L"Pass-through (no interpolation)",
                              L"2x block-motion prototype (24 fps input)",
                              L"2x block-motion prototype (30 fps input)"}) {
                LRESULT added = SendMessageW(state->mode, CB_ADDSTRING, 0,
                                             reinterpret_cast<LPARAM>(text));
                if (added == CB_ERR || added == CB_ERRSPACE) {
                    throw std::runtime_error("Could not add a preview mode.");
                }
            }
            SendMessageW(state->mode, CB_SETCURSEL, 0, 0);
            state->list = make_control(hwnd, L"LISTBOX", L"",
                                       WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY |
                                       LBS_NOINTEGRALHEIGHT, WS_EX_CLIENTEDGE, kListId);
            state->status = make_control(hwnd, L"STATIC", L"", 0, 0, 0);
            state->refresh = make_control(hwnd, L"BUTTON", L"Refresh",
                                          WS_TABSTOP | BS_PUSHBUTTON, 0, kRefreshId);
            state->capture = make_control(hwnd, L"BUTTON", L"Capture",
                                          WS_TABSTOP | BS_DEFPUSHBUTTON, 0, kCaptureId);
            state->cancel = make_control(hwnd, L"BUTTON", L"Cancel",
                                         WS_TABSTOP | BS_PUSHBUTTON, 0, kCancelId);
            refresh_choices(*state);
            RECT rect{};
            GetClientRect(hwnd, &rect);
            layout(*state, rect.right - rect.left, rect.bottom - rect.top);
            return 0;
        }
        case WM_SIZE:
            if (state->cancel) layout(*state, LOWORD(lp), HIWORD(lp));
            return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lp);
            info->ptMinTrackSize.x = 560;
            info->ptMinTrackSize.y = 480;
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == kSearchId && HIWORD(wp) == EN_CHANGE && state->list) {
                show_choices(*state);
            } else if (LOWORD(wp) == kRefreshId && HIWORD(wp) == BN_CLICKED) {
                refresh_choices(*state);
            } else if ((LOWORD(wp) == kCaptureId && HIWORD(wp) == BN_CLICKED) ||
                       (LOWORD(wp) == kListId && HIWORD(wp) == LBN_DBLCLK)) {
                accept_selection(*state);
            } else if (LOWORD(wp) == kCancelId && HIWORD(wp) == BN_CLICKED) {
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            state->finished = true;
            state->window = nullptr;
            return 0;
        default:
            return DefWindowProcW(hwnd, message, wp, lp);
        }
    } catch (...) {
        state->failed = true;
        MessageBoxW(hwnd, L"Could not show the window list. Please report this error.",
                    L"Frameception", MB_OK | MB_ICONERROR);
        if (message == WM_CREATE) return -1;
        DestroyWindow(hwnd);
        return 0;
    }
}

}  // namespace

WindowSelection choose_window() {
    WNDCLASSW klass{};
    klass.lpfnWndProc = picker_proc;
    klass.hInstance = GetModuleHandleW(nullptr);
    klass.lpszClassName = kPickerClass;
    klass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    klass.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    if (!RegisterClassW(&klass)) fail_win32("RegisterClassW");

    PickerState state;
    HWND picker = CreateWindowExW(
        WS_EX_CONTROLPARENT, kPickerClass, L"Frameception - choose a window",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 780, 680,
        nullptr, nullptr, klass.hInstance, &state);
    if (!picker) throw std::runtime_error("Could not create the window picker.");
    ShowWindow(picker, SW_SHOWNORMAL);
    SetForegroundWindow(picker);
    SetFocus(state.search);

    while (!state.finished) {
        MSG message{};
        BOOL result = GetMessageW(&message, nullptr, 0, 0);
        if (result == -1) fail_win32("GetMessageW");
        if (result == 0) break;
        if (!IsDialogMessageW(picker, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (state.failed) throw std::runtime_error("The window picker failed.");
    return state.selected;
}

}  // namespace frameception
