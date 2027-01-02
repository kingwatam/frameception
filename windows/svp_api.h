#pragma once

// Minimal declarations for the open-svpflow C API (Apache-2.0,
// Z1xus/open-svpflow, crates/svpflow-capi/include/open_svpflow.h).
// Only the entry points Frameception uses are declared here. The DLLs are
// built from pinned open-svpflow source by the CI workflow in
// windows/open-svpflow.workflow.yml; they are never downloaded binaries.

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace frameception::svp {

struct Context;
struct Clip;
struct Frame;

enum Format : std::int32_t {
    kYuv420P8 = 0,
    kYuv444P8 = 1,
    kYuv420P10 = 2,
    kYuv420P16 = 3,
    kYuv444P16 = 4,
    kYuv444P10 = 5,
};

struct VideoInfo {
    std::int32_t format = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::int64_t fps_num = 0;
    std::int64_t fps_den = 0;
    std::int32_t num_frames = 0;
};

struct GpuInfo {
    std::uint32_t size = 0;
    std::int32_t index = 0;
    std::uint32_t vendor_id = 0;
    std::uint32_t compute_units = 0;
    std::int32_t unified_memory = 0;
    std::uint32_t flags = 0;
    char name[256]{};
    char driver[128]{};
    std::uint8_t uuid[16]{};
    std::uint32_t pci[4]{};
};

using ReadFn = std::int32_t (*)(void* user, std::int32_t n,
                                std::uint8_t* const* planes,
                                const std::ptrdiff_t* strides);
using ReleaseFn = void (*)(void* user);
using CreateFn = Context* (*)(const char* plugin_dir);
using DestroyFn = void (*)(Context*);
using SourceFn = Clip* (*)(const Context*, const VideoInfo*, ReadFn, ReleaseFn, void*);
using SmoothFn = Clip* (*)(const Context*, const Clip*, const char* super_opt,
                           const char* analyse_opt, const char* smooth_opt,
                           std::int32_t half_analysis);
using ClipInfoFn = void (*)(const Clip*, VideoInfo*);
using ClipFreeFn = void (*)(Clip*);
using GetFrameFn = const Frame* (*)(const Clip*, std::int32_t);
using GetFrameStepFn = const Frame* (*)(const Clip*, std::int32_t, std::int32_t);
using FrameDataFn = const std::uint8_t* (*)(const Frame*, std::int32_t);
using FrameStrideFn = std::ptrdiff_t (*)(const Frame*, std::int32_t);
using FrameFreeFn = void (*)(const Frame*);
using GpuInfoFn = std::int32_t (*)(std::int32_t, GpuInfo*);
using SetThreadsFn = void (*)(std::int32_t);
using ErrorFn = const char* (*)();
using ErrorCallbackFn = std::int32_t (*)();
using ClipSetEndFn = void (*)(const Clip*, std::int32_t);

class Api {
public:
    Api() = default;
    Api(Api const&) = delete;
    Api& operator=(Api const&) = delete;
    ~Api();

    // Loads open_svpflow.dll from dir (wide path). The same directory must
    // contain svpflow1_vs.dll and svpflow2_vs.dll, which osvp_create loads.
    bool load(std::wstring const& dir, std::string& error);

    CreateFn create = nullptr;
    DestroyFn destroy = nullptr;
    SourceFn source = nullptr;
    SmoothFn smooth_fps = nullptr;
    ClipInfoFn clip_info = nullptr;
    ClipFreeFn clip_free = nullptr;
    GetFrameFn get_frame = nullptr;
    GetFrameStepFn get_frame_step = nullptr;
    FrameDataFn frame_data = nullptr;
    FrameStrideFn frame_stride = nullptr;
    FrameFreeFn frame_free = nullptr;
    GpuInfoFn gpu_info = nullptr;
    SetThreadsFn set_threads = nullptr;
    ErrorFn error = nullptr;
    ErrorCallbackFn error_callback = nullptr;
    ClipSetEndFn clip_set_end = nullptr;

    std::string plugin_dir_ansi() const { return plugin_dir_; }
    std::wstring const& directory() const { return directory_; }

private:
    HMODULE module_ = nullptr;
    std::wstring directory_;
    std::string plugin_dir_;
};

}  // namespace frameception::svp
