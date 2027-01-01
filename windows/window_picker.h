#pragma once

#include <windows.h>

namespace frameception {

enum class PreviewMode {
    pass_through,
    motion_24,
    motion_30,
};

struct WindowSelection {
    HWND window = nullptr;
    PreviewMode mode = PreviewMode::pass_through;
    bool explicit_adapter = false;
    LUID adapter_luid{};
};

// Returns a selection with a null window when the user cancels.
WindowSelection choose_window();

}  // namespace frameception
