// The D3D11/WinRT interop and frame-copy pattern are adapted from Microsoft's
// ScreenCaptureforHWND sample. See LICENSE.microsoft.txt in this directory.
// Source: https://github.com/microsoft/Windows.UI.Composition-Win32-Samples/
// tree/ee50e2ea137dcef7b82ba504eff7435e5ebf5294/cpp/ScreenCaptureforHWND

#include <windows.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.capture.interop.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <inspectable.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include "motion_doubler.h"
#include "svp_probe.h"
#include "window_picker.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

extern "C" HRESULT __stdcall CreateDirect3D11DeviceFromDXGIDevice(
    IDXGIDevice* dxgi_device, IInspectable** graphics_device);

struct __declspec(uuid("A9B3D012-3DF2-4EE3-B8D1-8695F457D3C1"))
    Direct3DInterfaceAccess : IUnknown {
    virtual HRESULT __stdcall GetInterface(GUID const& id, void** object) = 0;
};

namespace capture = winrt::Windows::Graphics::Capture;
namespace graphics = winrt::Windows::Graphics;
namespace directx = winrt::Windows::Graphics::DirectX;
namespace direct3d = winrt::Windows::Graphics::DirectX::Direct3D11;

namespace {

constexpr wchar_t kWindowClass[] = L"FrameceptionPreviewWindow";
constexpr int kPoolSize = 2;
constexpr int kMaxDimension = 8192;
constexpr DWORD kExcludeFromCapture = 0x00000011;

[[noreturn]] void fail_win32(char const* what) {
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), what);
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wp, lp);
    }
}

void validate_size(graphics::SizeInt32 const& size) {
    if (size.Width <= 0 || size.Height <= 0 ||
        size.Width > kMaxDimension || size.Height > kMaxDimension) {
        throw std::runtime_error("Capture size is empty or exceeds the preview limit.");
    }
}

class PreviewWindow {
public:
    PreviewWindow(graphics::SizeInt32 const& size, bool motion) {
        WNDCLASSW klass{};
        klass.lpfnWndProc = window_proc;
        klass.hInstance = GetModuleHandleW(nullptr);
        klass.lpszClassName = kWindowClass;
        klass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        if (!RegisterClassW(&klass)) fail_win32("RegisterClassW");
        constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        RECT rect{0, 0, size.Width, size.Height};
        if (!AdjustWindowRectEx(&rect, style, FALSE, 0)) fail_win32("AdjustWindowRectEx");
        wchar_t const* title = motion ? L"Frameception 2x motion prototype"
                                      : L"Frameception pass-through preview";
        hwnd_ = CreateWindowExW(0, kWindowClass, title,
                                style, CW_USEDEFAULT, CW_USEDEFAULT,
                                rect.right - rect.left, rect.bottom - rect.top,
                                nullptr, nullptr, klass.hInstance, nullptr);
        if (!hwnd_) fail_win32("CreateWindowExW");
        if (!SetWindowDisplayAffinity(hwnd_, kExcludeFromCapture)) {
            std::wcerr << L"Preview exclusion from monitor capture was not available.\n";
        }
        ShowWindow(hwnd_, SW_SHOWNORMAL);
    }

    ~PreviewWindow() {
        if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
    }

    HWND get() const { return hwnd_; }

    void show_stats(std::wstring const& text) {
        SetWindowTextW(hwnd_, text.c_str());
    }

    void resize(graphics::SizeInt32 const& size) {
        auto style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
        RECT rect{0, 0, size.Width, size.Height};
        if (!AdjustWindowRectEx(&rect, style, FALSE, 0)) fail_win32("AdjustWindowRectEx");
        if (!SetWindowPos(hwnd_, nullptr, 0, 0, rect.right - rect.left,
                          rect.bottom - rect.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE)) {
            fail_win32("SetWindowPos");
        }
    }

private:
    HWND hwnd_ = nullptr;
};

struct Wake {
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::atomic<bool> target_closed{false};
    Wake() {
        if (!event) fail_win32("CreateEventW");
    }
    ~Wake() {
        if (event) CloseHandle(event);
    }
    Wake(Wake const&) = delete;
    Wake& operator=(Wake const&) = delete;
};

capture::GraphicsCaptureItem item_for_window(HWND hwnd) {
    auto factory = winrt::get_activation_factory<capture::GraphicsCaptureItem>();
    auto interop = factory.as<IGraphicsCaptureItemInterop>();
    capture::GraphicsCaptureItem item{nullptr};
    winrt::check_hresult(interop->CreateForWindow(
        hwnd, winrt::guid_of<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem>(),
        reinterpret_cast<void**>(winrt::put_abi(item))));
    return item;
}

struct Devices {
    winrt::com_ptr<ID3D11Device> d3d;
    winrt::com_ptr<ID3D11DeviceContext> context;
    direct3d::IDirect3DDevice capture_device{nullptr};
    winrt::com_ptr<IDXGIFactory2> factory;
};

winrt::com_ptr<IDXGIAdapter1> find_adapter(LUID const& requested) {
    winrt::com_ptr<IDXGIFactory1> factory;
    winrt::check_hresult(CreateDXGIFactory1(winrt::guid_of<IDXGIFactory1>(),
                                            factory.put_void()));
    for (UINT index = 0;; ++index) {
        winrt::com_ptr<IDXGIAdapter1> adapter;
        HRESULT result = factory->EnumAdapters1(index, adapter.put());
        if (result == DXGI_ERROR_NOT_FOUND) break;
        winrt::check_hresult(result);
        DXGI_ADAPTER_DESC1 description{};
        winrt::check_hresult(adapter->GetDesc1(&description));
        if ((description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 &&
            description.AdapterLuid.LowPart == requested.LowPart &&
            description.AdapterLuid.HighPart == requested.HighPart) {
            return adapter;
        }
    }
    throw std::runtime_error("The selected graphics adapter is no longer available.");
}

Devices make_devices_on(IDXGIAdapter1* adapter) {
    Devices result;
    winrt::check_hresult(D3D11CreateDevice(
        adapter, adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
        nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr, 0, D3D11_SDK_VERSION, result.d3d.put(), nullptr, result.context.put()));
    auto dxgi_device = result.d3d.as<IDXGIDevice>();
    winrt::com_ptr<IDXGIAdapter> used;
    winrt::check_hresult(dxgi_device->GetAdapter(used.put()));
    DXGI_ADAPTER_DESC description{};
    winrt::check_hresult(used->GetDesc(&description));
    std::wcerr << L"D3D11 adapter: " << description.Description << L'\n';
    winrt::check_hresult(used->GetParent(winrt::guid_of<IDXGIFactory2>(),
                                         result.factory.put_void()));
    winrt::com_ptr<IInspectable> device;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi_device.get(), device.put()));
    result.capture_device = device.as<direct3d::IDirect3DDevice>();
    return result;
}

Devices make_devices(frameception::WindowSelection const& selection) {
    if (!selection.explicit_adapter) return make_devices_on(nullptr);
    try {
        auto requested = find_adapter(selection.adapter_luid);
        return make_devices_on(requested.get());
    } catch (std::exception const& error) {
        std::wcerr << L"The selected graphics adapter failed (" << error.what()
                   << L"); retrying on the Windows default.\n";
    }
    return make_devices_on(nullptr);
}

winrt::com_ptr<IDXGISwapChain1> make_swap_chain(
    Devices const& devices, HWND window, graphics::SizeInt32 const& size) {
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = static_cast<UINT>(size.Width);
    desc.Height = static_cast<UINT>(size.Height);
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    winrt::com_ptr<IDXGISwapChain1> swap;
    winrt::check_hresult(devices.factory->CreateSwapChainForHwnd(
        devices.d3d.get(), window, &desc, nullptr, nullptr, swap.put()));
    return swap;
}

std::int64_t qpc() {
    LARGE_INTEGER value{};
    if (!QueryPerformanceCounter(&value)) fail_win32("QueryPerformanceCounter");
    return value.QuadPart;
}

struct Counters {
    std::uint64_t acquired = 0;
    std::uint64_t superseded = 0;
    std::uint64_t resize_dropped = 0;
    std::uint64_t hidden_dropped = 0;
    std::uint64_t present_ok = 0;
    std::uint64_t present_occluded = 0;
    std::uint64_t original_attempts = 0;
    std::uint64_t intermediate_attempts = 0;
    std::uint64_t intermediate_late = 0;
    std::uint64_t rate_skipped = 0;
    std::int64_t last_capture_100ns = 0;
    std::int64_t last_receipt_qpc = 0;
};

void report(Counters const& count) {
    std::wcerr << L"acquired=" << count.acquired
               << L" superseded=" << count.superseded
               << L" resize_dropped=" << count.resize_dropped
               << L" minimised_dropped=" << count.hidden_dropped
               << L" present_ok=" << count.present_ok
               << L" present_occluded=" << count.present_occluded
               << L" original_attempts=" << count.original_attempts
               << L" intermediate_attempts=" << count.intermediate_attempts
               << L" intermediate_late=" << count.intermediate_late
               << L" rate_skipped=" << count.rate_skipped
               << L" last_capture_100ns=" << count.last_capture_100ns
               << L" last_receipt_qpc=" << count.last_receipt_qpc << L'\n';
}

void run_preview(frameception::WindowSelection const& selection, bool trace) {
    HWND target = selection.window;
    auto mode = selection.mode;
    if (!capture::GraphicsCaptureSession::IsSupported()) {
        throw std::runtime_error("Windows Graphics Capture is not supported.");
    }
    auto item = item_for_window(target);
    auto size = item.Size();
    validate_size(size);
    std::wcerr << L"Creating the D3D11 device and capture resources...\n";
    auto devices = make_devices(selection);
    bool motion = mode != frameception::PreviewMode::pass_through;
    int fps = mode == frameception::PreviewMode::motion_24 ? 24 : 30;
    PreviewWindow preview(size, motion);
    if (preview.get() == target) throw std::runtime_error("Cannot capture the preview window.");
    auto swap = make_swap_chain(devices, preview.get(), size);
    std::unique_ptr<frameception::MotionDoubler> doubler;
    if (motion) {
        std::wcerr << L"Initialising the experimental 2x motion prototype.\n";
        doubler = std::make_unique<frameception::MotionDoubler>(
            devices.d3d.get(), devices.context.get(), swap.get(), size.Width, size.Height, fps);
        std::wcerr << L"Assumed input rate: " << fps
                   << L" fps. This is not decoded-frame detection or audio synchronisation.\n";
    }
    std::wcerr << L"Creating the capture session...\n";
    auto wake = std::make_shared<Wake>();
    auto pool = capture::Direct3D11CaptureFramePool::CreateFreeThreaded(
        devices.capture_device, directx::DirectXPixelFormat::B8G8R8A8UIntNormalized,
        kPoolSize, size);
    auto arrived = pool.FrameArrived(winrt::auto_revoke, [wake](auto const&, auto const&) {
        SetEvent(wake->event);
    });
    auto closed = item.Closed(winrt::auto_revoke, [wake](auto const&, auto const&) {
        wake->target_closed.store(true);
        SetEvent(wake->event);
    });
    auto session = pool.CreateCaptureSession(item);
    session.StartCapture();

    LARGE_INTEGER frequency{};
    if (!QueryPerformanceFrequency(&frequency)) fail_win32("QueryPerformanceFrequency");
    std::wcerr << L"SDR preview started. Close the preview window to stop.\n"
               << L"QPC frequency: " << frequency.QuadPart << L" ticks/s.\n";
    if (trace) {
        std::cout << "sequence,capture_100ns,receipt_qpc,present_begin_qpc,"
                     "present_end_qpc,qpc_hz,width,height,superseded,status\n";
    }
    Counters count;
    auto last_report = std::chrono::steady_clock::now();
    auto last_motion_pair = last_report;
    // Live title statistics are computed over consecutive one-second windows.
    struct StatsWindow {
        std::chrono::steady_clock::time_point start;
        std::uint64_t presents = 0;
    };
    StatsWindow stats{last_report, 0};
    bool running = true;
    bool target_minimised = false;
    while (running) {
        HANDLE event = wake->event;
        DWORD result = MsgWaitForMultipleObjectsEx(
            1, &event, motion ? 50 : 1000, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_FAILED) fail_win32("MsgWaitForMultipleObjectsEx");
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!running || wake->target_closed.load() || !IsWindow(target)) break;
        auto loop_time = std::chrono::steady_clock::now();
        if (doubler && loop_time - last_motion_pair >= std::chrono::milliseconds(50) &&
            !IsIconic(target) && !IsIconic(preview.get())) {
            auto attempts = doubler->flush();
            count.original_attempts += attempts.originals;
            count.present_occluded += attempts.occluded;
            count.present_ok += attempts.originals - attempts.occluded;
            last_motion_pair = loop_time;
        }

        bool now_minimised = IsIconic(target) != FALSE;
        if (now_minimised != target_minimised) {
            std::wcerr << (now_minimised ? L"Target minimised; holding preview.\n"
                                        : L"Target restored; waiting for a fresh frame.\n");
            target_minimised = now_minimised;
        }
        auto frame = pool.TryGetNextFrame();
        std::uint64_t superseded = 0;
        if (frame) {
            ++count.acquired;
            // Keep the newest available frame after a stall, without retaining
            // a reference to a returned frame-pool surface.
            for (int i = 0; i < 8; ++i) {
                auto next = pool.TryGetNextFrame();
                if (!next) break;
                frame.Close();
                frame = next;
                ++count.acquired;
                ++count.superseded;
                ++superseded;
            }
            count.last_receipt_qpc = qpc();
            count.last_capture_100ns = frame.SystemRelativeTime().count();
            auto content = frame.ContentSize();
            if (target_minimised) {
                frame.Close();
                ++count.hidden_dropped;
                if (doubler) doubler->reset();
            } else if (content.Width <= 0 || content.Height <= 0) {
                frame.Close();
                ++count.resize_dropped;
            } else if (content.Width != size.Width || content.Height != size.Height) {
                validate_size(content);
                frame.Close();
                ++count.resize_dropped;
                doubler.reset();
                winrt::check_hresult(swap->ResizeBuffers(
                    2, static_cast<UINT>(content.Width), static_cast<UINT>(content.Height),
                    DXGI_FORMAT_B8G8R8A8_UNORM, 0));
                pool.Recreate(devices.capture_device,
                              directx::DirectXPixelFormat::B8G8R8A8UIntNormalized,
                              kPoolSize, content);
                size = content;
                preview.resize(size);
                if (motion) {
                    doubler = std::make_unique<frameception::MotionDoubler>(
                        devices.d3d.get(), devices.context.get(), swap.get(),
                        size.Width, size.Height, fps);
                }
                std::wcerr << L"Capture resized to " << size.Width << L"x" << size.Height << L'\n';
            } else if (IsIconic(preview.get())) {
                frame.Close();
                ++count.hidden_dropped;
                if (doubler) doubler->reset();
            } else {
                auto access = frame.Surface().as<Direct3DInterfaceAccess>();
                winrt::com_ptr<ID3D11Texture2D> source;
                winrt::check_hresult(access->GetInterface(
                    winrt::guid_of<ID3D11Texture2D>(), source.put_void()));
                D3D11_TEXTURE2D_DESC source_desc{};
                source->GetDesc(&source_desc);
                if (source_desc.Width != static_cast<UINT>(size.Width) ||
                    source_desc.Height != static_cast<UINT>(size.Height) ||
                    source_desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
                    throw std::runtime_error("Unexpected capture surface size or format.");
                }
                if (doubler && (source_desc.MipLevels != 1 || source_desc.ArraySize != 1 ||
                                source_desc.SampleDesc.Count != 1 ||
                                source_desc.SampleDesc.Quality != 0)) {
                    throw std::runtime_error("Unsupported capture texture layout for 2x mode.");
                }
                if (doubler) {
                    auto input = doubler->ingest(source.get(), count.last_capture_100ns);
                    source = nullptr;
                    access = nullptr;
                    frame.Close();
                    if (input == frameception::MotionInput::skipped) {
                        ++count.rate_skipped;
                    } else {
                        auto attempts = doubler->present(input);
                        count.original_attempts += attempts.originals;
                        count.intermediate_attempts += attempts.intermediates;
                        count.intermediate_late += attempts.late;
                        count.present_occluded += attempts.occluded;
                        count.present_ok += attempts.originals + attempts.intermediates
                                            - attempts.occluded;
                        if (input == frameception::MotionInput::pair_ready) {
                            last_motion_pair = std::chrono::steady_clock::now();
                        }
                    }
                } else {
                    {
                        winrt::com_ptr<ID3D11Texture2D> back_buffer;
                        winrt::check_hresult(swap->GetBuffer(
                            0, winrt::guid_of<ID3D11Texture2D>(), back_buffer.put_void()));
                        devices.context->CopyResource(back_buffer.get(), source.get());
                    }
                    source = nullptr;
                    access = nullptr;
                    frame.Close();
                    auto before = qpc();
                    HRESULT status = swap->Present(1, 0);
                    auto after = qpc();
                    winrt::check_hresult(status);
                    ++count.original_attempts;
                    if (status == DXGI_STATUS_OCCLUDED) ++count.present_occluded;
                    else ++count.present_ok;
                    if (trace) {
                        std::cout << count.acquired << ',' << count.last_capture_100ns << ','
                                  << count.last_receipt_qpc << ',' << before << ',' << after << ','
                                  << frequency.QuadPart << ',' << size.Width << ',' << size.Height
                                  << ',' << superseded << ',' << static_cast<std::int32_t>(status)
                                  << '\n';
                    }
                }
            }
        }
        auto now = std::chrono::steady_clock::now();
        if (now - stats.start >= std::chrono::seconds(1)) {
            double seconds = std::chrono::duration<double>(now - stats.start).count();
            std::uint64_t presents = count.original_attempts + count.intermediate_attempts;
            std::uint64_t dropped = count.superseded + count.resize_dropped +
                                    count.hidden_dropped + count.rate_skipped;
            wchar_t title[192];
            if (motion) {
                swprintf_s(title, L"Frameception 2x (%d fps input) | out %.1f/s"
                                  L" | late total %llu | dropped total %llu",
                           fps,
                           static_cast<double>(presents - stats.presents) / seconds,
                           static_cast<unsigned long long>(count.intermediate_late),
                           static_cast<unsigned long long>(dropped));
            } else {
                swprintf_s(title, L"Frameception pass-through | out %.1f/s"
                                  L" | dropped total %llu",
                           static_cast<double>(presents - stats.presents) / seconds,
                           static_cast<unsigned long long>(dropped));
            }
            preview.show_stats(title);
            stats = {now, presents};
        }
        if (now - last_report >= std::chrono::seconds(2)) {
            report(count);
            last_report = now;
        }
    }
    session.Close();
    arrived.revoke();
    closed.revoke();
    pool.Close();
    report(count);
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    bool trace = false;
    if (argc >= 2 && std::wstring(argv[1]) == L"--svp-probe") {
        std::wstring dir = argc >= 3 ? argv[2] : L"";
        try {
            return frameception::run_svp_probe(dir);
        } catch (std::exception const& error) {
            std::wcerr << L"Probe error: " << error.what() << L'\n';
            return 1;
        }
    }
    if (argc == 2 && std::wstring(argv[1]) == L"--trace") trace = true;
    else if (argc != 1) {
        std::wcerr << L"Usage: frameception_preview.exe [--trace]\n"
                   << L"   or: frameception_preview.exe --svp-probe [plugin-dir]\n";
        return 2;
    }
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        SetProcessDPIAware();
        auto selection = frameception::choose_window();
        if (!selection.window) return 0;
        if (trace && selection.mode != frameception::PreviewMode::pass_through) {
            MessageBoxW(nullptr, L"Timing traces are currently available only in pass-through mode.",
                        L"Frameception", MB_OK | MB_ICONINFORMATION);
            return 2;
        }
        run_preview(selection, trace);
        return 0;
    } catch (winrt::hresult_error const& error) {
        std::wcerr << L"Windows error 0x" << std::hex
                   << static_cast<std::uint32_t>(error.code().value) << std::dec
                   << L": " << error.message().c_str() << L'\n';
    } catch (std::exception const& error) {
        std::wcerr << L"Error: " << error.what() << L'\n';
    }
    return 1;
}
