#include "svp_probe.h"

#include "svp_api.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace frameception {
namespace {

using namespace std::chrono_literals;
namespace svp = frameception::svp;

std::string to_ansi(std::wstring const& wide) {
    int needed = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<std::size_t>(needed) - 1, '\0');
    WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, out.data(), needed, nullptr, nullptr);
    return out;
}

bool file_exists(std::wstring const& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring exe_directory() {
    std::vector<wchar_t> buffer(32768);
    DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                      static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) return {};
    std::wstring path(buffer.data(), length);
    auto slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash);
}

// Bounded constant-rate frame ring between a producer and the open-svpflow
// read callback. Reads for a frame that has not arrived yet wait briefly,
// then duplicate the newest available frame at or before the request, so a
// pull-ahead request can neither deadlock nor fail the whole graph.
class FrameRing {
public:
    FrameRing(int width, int height, std::size_t capacity_frames)
        : width_(width), height_(height), capacity_(capacity_frames),
          y_bytes_(static_cast<std::size_t>(width) * height),
          uv_bytes_(static_cast<std::size_t>(width / 2) * (height / 2)) {}

    void push(int index, std::uint8_t const* packed, std::size_t bytes) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            frames_[index].assign(packed, packed + bytes);
            push_times_[index] = std::chrono::steady_clock::now();
            last_pushed_ = index;
            while (frames_.size() > capacity_) {
                frames_.erase(frames_.begin());
                push_times_.erase(push_times_.begin());
            }
        }
        changed_.notify_all();
    }

    void finish() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            finished_ = true;
        }
        changed_.notify_all();
    }

    int produced() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return last_pushed_ + 1;
    }

    bool push_time(int index, std::chrono::steady_clock::time_point& out) const {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = push_times_.find(index);
        if (it == push_times_.end()) return false;
        out = it->second;
        return true;
    }

    bool read(int n, std::uint8_t* const* planes, const std::ptrdiff_t* strides) {
        std::unique_lock<std::mutex> lock(mutex_);
        // Wait for frame n itself (bounded), not merely for any frame.
        // Stop waiting early only if n has already been evicted (every
        // buffered frame is newer), where waiting cannot help.
        changed_.wait_for(lock, 500ms, [&] {
            return finished_ || frames_.find(n) != frames_.end() ||
                   (!frames_.empty() && frames_.begin()->first > n);
        });
        auto it = frames_.find(n);
        if (it == frames_.end()) {
            if (frames_.empty()) return false;
            it = frames_.upper_bound(n);
            if (it == frames_.begin()) {
                it = frames_.begin();  // earliest available frame
            } else {
                --it;  // newest available frame at or before n
            }
        }
        std::uint8_t const* source = it->second.data();
        for (int plane = 0; plane < 3; ++plane) {
            int plane_width = plane == 0 ? width_ : width_ / 2;
            int plane_height = plane == 0 ? height_ : height_ / 2;
            std::size_t plane_bytes = static_cast<std::size_t>(plane_width) * plane_height;
            std::uint8_t const* src = source + (plane == 0 ? 0 : y_bytes_ + (plane - 1) * uv_bytes_);
            for (int row = 0; row < plane_height; ++row) {
                std::memcpy(planes[plane] + static_cast<std::ptrdiff_t>(row) * strides[plane],
                            src + static_cast<std::size_t>(row) * plane_width, plane_width);
                (void)plane_bytes;
            }
        }
        return true;
    }

private:
    int width_;
    int height_;
    std::size_t capacity_;
    std::size_t y_bytes_;
    std::size_t uv_bytes_;
    mutable std::mutex mutex_;
    mutable std::condition_variable changed_;
    std::map<int, std::vector<std::uint8_t>> frames_;
    std::map<int, std::chrono::steady_clock::time_point> push_times_;
    int last_pushed_ = -1;
    bool finished_ = false;
};

std::int32_t read_thunk(void* user, std::int32_t n, std::uint8_t* const* planes,
                        const std::ptrdiff_t* strides) {
    return static_cast<FrameRing*>(user)->read(n, planes, strides) ? 0 : 1;
}

void release_thunk(void*) {}

std::vector<std::uint8_t> make_synthetic_frame(int index, int width, int height) {
    std::size_t y_bytes = static_cast<std::size_t>(width) * height;
    std::size_t uv_bytes = static_cast<std::size_t>(width / 2) * (height / 2);
    std::vector<std::uint8_t> frame(y_bytes + 2 * uv_bytes, 128);
    int box_w = 64, box_h = 48;
    int box_x = (index * 7) % std::max(1, width - box_w);
    int box_y = (index * 5) % std::max(1, height - box_h);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            bool in_box = x >= box_x && x < box_x + box_w && y >= box_y && y < box_y + box_h;
            int value = in_box ? 220 : ((x + y + index * 2) & 0xFF);
            frame[static_cast<std::size_t>(y) * width + x] = static_cast<std::uint8_t>(value);
        }
    }
    std::uint8_t* u = frame.data() + y_bytes;
    std::uint8_t* v = u + uv_bytes;
    for (int y = 0; y < height / 2; ++y) {
        for (int x = 0; x < width / 2; ++x) {
            bool in_box = x >= box_x / 2 && x < box_x / 2 + box_w / 2 &&
                          y >= box_y / 2 && y < box_y / 2 + box_h / 2;
            std::size_t offset = static_cast<std::size_t>(y) * (width / 2) + x;
            u[offset] = in_box ? 90 : 128;
            v[offset] = in_box ? 180 : 128;
        }
    }
    return frame;
}

double mean_abs_diff(std::uint8_t const* a, std::uint8_t const* b, std::size_t count) {
    double total = 0.0;
    std::size_t sampled = 0;
    for (std::size_t i = 0; i < count; i += 4) {
        total += std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i]));
        ++sampled;
    }
    return sampled ? total / static_cast<double>(sampled) : 0.0;
}

}  // namespace

namespace svp {

Api::~Api() {
    if (module_) FreeLibrary(module_);
}

bool Api::load(std::wstring const& dir, std::string& error) {
    directory_ = dir;
    std::wstring path = dir + L"\\open_svpflow.dll";
    module_ = LoadLibraryW(path.c_str());
    if (!module_) {
        error = "cannot load " + to_ansi(path) + " (Win32 error " +
                std::to_string(GetLastError()) +
                "); expected open_svpflow.dll, svpflow1_vs.dll and svpflow2_vs.dll "
                "in the same folder";
        return false;
    }
    auto proc = [this](char const* name) {
        return GetProcAddress(module_, name);
    };
    create = reinterpret_cast<CreateFn>(proc("osvp_create"));
    destroy = reinterpret_cast<DestroyFn>(proc("osvp_destroy"));
    source = reinterpret_cast<SourceFn>(proc("osvp_source"));
    smooth_fps = reinterpret_cast<SmoothFn>(proc("osvp_smooth_fps"));
    clip_info = reinterpret_cast<ClipInfoFn>(proc("osvp_clip_info"));
    clip_free = reinterpret_cast<ClipFreeFn>(proc("osvp_clip_free"));
    get_frame = reinterpret_cast<GetFrameFn>(proc("osvp_get_frame"));
    get_frame_step = reinterpret_cast<GetFrameStepFn>(proc("osvp_get_frame_step"));
    frame_data = reinterpret_cast<FrameDataFn>(proc("osvp_frame_data"));
    frame_stride = reinterpret_cast<FrameStrideFn>(proc("osvp_frame_stride"));
    frame_free = reinterpret_cast<FrameFreeFn>(proc("osvp_frame_free"));
    gpu_info = reinterpret_cast<GpuInfoFn>(proc("osvp_gpu_info"));
    set_threads = reinterpret_cast<SetThreadsFn>(proc("osvp_set_threads"));
    this->error = reinterpret_cast<ErrorFn>(proc("osvp_error"));
    error_callback = reinterpret_cast<ErrorCallbackFn>(proc("osvp_error_callback"));
    clip_set_end = reinterpret_cast<ClipSetEndFn>(proc("osvp_clip_set_end"));
    if (!create || !destroy || !source || !smooth_fps || !clip_info || !clip_free ||
        (!get_frame_step && !get_frame) || !frame_data || !frame_free) {
        error = "open_svpflow.dll is missing required exports";
        return false;
    }
    plugin_dir_ = to_ansi(dir);
    if (plugin_dir_.empty()) {
        error = "plugin directory could not be converted to ANSI";
        return false;
    }
    return true;
}

}  // namespace svp

int run_svp_probe(std::wstring const& plugin_dir) {
    std::wstring dir = plugin_dir;
    if (dir.empty()) {
        std::wstring exe = exe_directory();
        std::vector<std::wstring> candidates{exe, exe + L"\\svp", exe + L"\\open-svpflow"};
        for (auto const& candidate : candidates) {
            if (!candidate.empty() && file_exists(candidate + L"\\open_svpflow.dll")) {
                dir = candidate;
                break;
            }
        }
        if (dir.empty()) dir = exe;
    }
    std::wcout << L"open-svpflow probe, plugin dir: " << dir << L'\n';

    svp::Api api;
    std::string load_error;
    if (!api.load(dir, load_error)) {
        std::wcerr << L"ERROR: " << load_error.c_str() << L'\n';
        return 1;
    }
    if (api.gpu_info) {
        int count = api.gpu_info(0, nullptr);
        std::wcout << L"OpenCL GPUs reported: " << count << L'\n';
        for (int i = 0; i < count && i < 4; ++i) {
            svp::GpuInfo info{};
            info.size = sizeof(info);
            if (api.gpu_info(i, &info)) {
                std::wcout << L"  gpu " << info.index << L": " << info.name
                           << L" (vendor 0x" << std::hex << info.vendor_id << std::dec << L")\n";
            }
        }
    }
    if (api.set_threads) api.set_threads(4);

    constexpr int width = 640;
    constexpr int height = 360;
    constexpr int fps = 30;
    constexpr int input_frames = 300;

    FrameRing ring(width, height, 96);
    svp::Context* context = api.create(api.plugin_dir_ansi().c_str());
    if (!context) {
        std::wcerr << L"ERROR: osvp_create failed: "
                   << (api.error ? api.error() : "?") << '\n';
        return 1;
    }
    svp::VideoInfo info{};
    info.format = svp::kYuv420P8;
    info.width = width;
    info.height = height;
    info.fps_num = fps;
    info.fps_den = 1;
    info.num_frames = input_frames;
    svp::Clip* source = api.source(context, &info, read_thunk, release_thunk, &ring);
    if (!source) {
        std::wcerr << L"ERROR: osvp_source failed: "
                   << (api.error ? api.error() : "?") << '\n';
        api.destroy(context);
        return 1;
    }
    svp::Clip* smooth = api.smooth_fps(context, source, "{gpu:0}", "{}",
                                       "{rate:{num:2,den:1},algo:13}", 0);
    if (!smooth) {
        std::wcerr << L"ERROR: osvp_smooth_fps failed: "
                   << (api.error ? api.error() : "?") << '\n';
        api.clip_free(source);
        api.destroy(context);
        return 1;
    }
    svp::VideoInfo out_info{};
    api.clip_info(smooth, &out_info);
    if (out_info.format != svp::kYuv420P8) {
        std::wcerr << L"ERROR: unexpected output format " << out_info.format
                   << L" (expected YUV420P8); probe metrics would be invalid.\n";
        api.clip_free(smooth);
        api.clip_free(source);
        api.destroy(context);
        return 2;
    }
    int const output_frames = out_info.num_frames > 0 ? out_info.num_frames : input_frames * 2;
    std::wcout << L"Output clip: " << out_info.width << 'x' << out_info.height
               << L" at " << out_info.fps_num << '/' << out_info.fps_den
               << L", " << output_frames << L" frames\n";

    auto producer_start = std::chrono::steady_clock::now();
    std::thread producer([&] {
        for (int i = 0; i < input_frames; ++i) {
            auto frame = make_synthetic_frame(i, width, height);
            ring.push(i, frame.data(), frame.size());
            std::this_thread::sleep_until(
                producer_start + std::chrono::milliseconds(i * 1000 / fps));
        }
        ring.finish();
    });

    int pulled = 0;
    int distinct = 0;
    double latency_total_ms = 0.0;
    double latency_max_ms = 0.0;
    int latency_samples = 0;
    std::vector<std::uint8_t> previous;
    auto probe_start = std::chrono::steady_clock::now();
    for (int m = 0; m < output_frames; ++m) {
        const svp::Frame* frame = api.get_frame_step
                                      ? api.get_frame_step(smooth, m, 1)
                                      : api.get_frame(smooth, m);
        if (!frame) {
            std::wcerr << L"ERROR: output frame " << m << " failed: "
                       << (api.error ? api.error() : "?")
                       << L" (callback failure: "
                       << (api.error_callback ? api.error_callback() : -1) << L")\n";
            break;
        }
        std::uint8_t const* y = api.frame_data(frame, 0);
        std::ptrdiff_t stride = api.frame_stride ? api.frame_stride(frame, 0) : width;
        if (y && stride >= width) {
            std::vector<std::uint8_t> current(static_cast<std::size_t>(width) * height);
            for (int row = 0; row < height; ++row) {
                std::memcpy(current.data() + static_cast<std::size_t>(row) * width,
                            y + static_cast<std::ptrdiff_t>(row) * stride, width);
            }
            if (!previous.empty()) {
                double diff = mean_abs_diff(previous.data(), current.data(), current.size());
                if (diff > 0.05) ++distinct;
            }
            previous = std::move(current);
        }
        api.frame_free(frame);
        ++pulled;
        int needed_source = m * fps / std::max(1, static_cast<int>(out_info.fps_num /
            std::max<std::int64_t>(1, out_info.fps_den))) + 1;
        if (out_info.fps_num <= 0) needed_source = m / 2 + 1;
        std::chrono::steady_clock::time_point pushed_at;
        if (ring.push_time(needed_source, pushed_at)) {
            double ms = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - pushed_at).count();
            latency_total_ms += ms;
            latency_max_ms = std::max(latency_max_ms, ms);
            ++latency_samples;
        }
    }
    producer.join();
    double elapsed_s = std::chrono::duration<double>(
                           std::chrono::steady_clock::now() - probe_start).count();

    api.clip_free(smooth);
    api.clip_free(source);
    api.destroy(context);

    std::wcout << L"pulled=" << pulled << L"/" << output_frames
               << L" distinct=" << distinct
               << L" elapsed=" << elapsed_s << L"s";
    if (latency_samples) {
        std::wcout << L" latency_avg=" << (latency_total_ms / latency_samples) << L"ms"
                   << L" latency_max=" << latency_max_ms << L"ms";
    }
    std::wcout << L"\n";
    bool ok = pulled >= output_frames * 95 / 100 && output_frames > 0 &&
              distinct >= pulled * 4 / 5 && latency_max_ms < 1000.0;
    std::wcout << (ok ? L"PROBE OK (bounded live pull looks feasible at 640x360 CPU)\n"
                      : L"PROBE INCONCLUSIVE/FAILED (see metrics above)\n");
    return ok ? 0 : 2;
}

}  // namespace frameception
