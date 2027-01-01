#include "motion_doubler.h"

#include "frame_rate_gate.h"

#include <d3dcompiler.h>
#include <winrt/base.h>

#include <array>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace frameception {
namespace {

constexpr UINT kBlockSize = 16;

// Backward block matching: for each block in the newer image, find its
// closest location in the older image. Large mismatches repeat the older
// pixels instead of blending across an uncertain transition.
constexpr char kShaders[] = R"hlsl(
cbuffer Parameters : register(b0) {
    uint width;
    uint height;
    uint blocks_x;
    uint blocks_y;
};

Texture2D<float4> previous_frame : register(t0);
Texture2D<float4> current_frame : register(t1);

int2 bounded(int2 p) {
    return clamp(p, int2(0, 0), int2(int(width) - 1, int(height) - 1));
}

#if defined(MOTION_COMPUTE)
RWTexture2D<uint> motion_output : register(u0);

float previous_luma(int2 p) {
    return dot(previous_frame.Load(int3(bounded(p), 0)).rgb,
               float3(0.2126, 0.7152, 0.0722));
}

float current_luma(int2 p) {
    return dot(current_frame.Load(int3(bounded(p), 0)).rgb,
               float3(0.2126, 0.7152, 0.0722));
}

[numthreads(8, 8, 1)]
void EstimateMotion(uint3 id : SV_DispatchThreadID) {
    if (id.x >= blocks_x || id.y >= blocks_y) return;
    int2 origin = int2(id.xy) * 16;
    float best_error = 1000000.0;
    int2 best = int2(0, 0);
    int best_distance = 1000000;
    [loop] for (int dy = -8; dy <= 8; dy += 2) {
        [loop] for (int dx = -8; dx <= 8; dx += 2) {
            float error = 0.0;
            [unroll] for (int y = 2; y < 16; y += 4) {
                [unroll] for (int x = 2; x < 16; x += 4) {
                    int2 p = origin + int2(x, y);
                    error += abs(current_luma(p) - previous_luma(p + int2(dx, dy)));
                }
            }
            int distance = abs(dx) + abs(dy);
            if (error < best_error - 0.000001 ||
                (abs(error - best_error) <= 0.000001 && distance < best_distance)) {
                best_error = error;
                best = int2(dx, dy);
                best_distance = distance;
            }
        }
    }
    uint packed = uint(best.x + 8) | (uint(best.y + 8) << 8);
    if (best_error <= 2.4) packed |= 0x10000;
    motion_output[id.xy] = packed;
}

#elif defined(MOTION_VERTEX)
struct VertexOutput {
    float4 position : SV_POSITION;
};

VertexOutput FullscreenVertex(uint id : SV_VertexID) {
    float2 positions[3] = {
        float2(-1.0, -1.0), float2(-1.0, 3.0), float2(3.0, -1.0)
    };
    VertexOutput output;
    output.position = float4(positions[id], 0.0, 1.0);
    return output;
}

#elif defined(MOTION_PIXEL)
Texture2D<uint> motion_vectors : register(t2);
SamplerState linear_clamp : register(s0);

struct VertexOutput {
    float4 position : SV_POSITION;
};

float4 Interpolate(VertexOutput input) : SV_TARGET {
    uint2 block = min(uint2(input.position.xy) / 16,
                      uint2(blocks_x - 1, blocks_y - 1));
    uint packed = motion_vectors.Load(int3(block, 0));
    if ((packed & 0x10000) == 0) {
        return previous_frame.Load(int3(bounded(int2(input.position.xy)), 0));
    }
    int2 displacement = int2(int(packed & 255), int((packed >> 8) & 255)) - 8;
    float2 dimensions = float2(width, height);
    float2 offset = float2(displacement) * 0.5;
    float2 old_uv = (input.position.xy + offset) / dimensions;
    float2 new_uv = (input.position.xy - offset) / dimensions;
    float4 old_pixel = previous_frame.SampleLevel(linear_clamp, old_uv, 0.0);
    float4 new_pixel = current_frame.SampleLevel(linear_clamp, new_uv, 0.0);
    return (old_pixel + new_pixel) * 0.5;
}
#endif
)hlsl";

class SystemShaderCompiler {
public:
    SystemShaderCompiler() {
        module_ = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module_) throw std::runtime_error("The Windows system shader compiler is unavailable.");
        compile_ = reinterpret_cast<decltype(compile_)>(GetProcAddress(module_, "D3DCompile"));
        if (!compile_) {
            FreeLibrary(module_);
            module_ = nullptr;
            throw std::runtime_error("The Windows system shader compiler is incomplete.");
        }
    }

    ~SystemShaderCompiler() {
        if (module_) FreeLibrary(module_);
    }

    SystemShaderCompiler(SystemShaderCompiler const&) = delete;
    SystemShaderCompiler& operator=(SystemShaderCompiler const&) = delete;

    winrt::com_ptr<ID3DBlob> compile(char const* entry, char const* target,
                                     char const* stage_define) const {
        winrt::com_ptr<ID3DBlob> bytecode;
        winrt::com_ptr<ID3DBlob> errors;
        D3D_SHADER_MACRO defines[]{{stage_define, "1"}, {nullptr, nullptr}};
        HRESULT result = compile_(
            kShaders, sizeof(kShaders) - 1, "frameception-motion", defines, nullptr,
            entry, target, D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3,
            0, bytecode.put(), errors.put());
        if (FAILED(result) && errors) {
            auto* text = static_cast<char const*>(errors->GetBufferPointer());
            std::string message(text, errors->GetBufferSize());
            std::wstring wide(message.begin(), message.end());
            std::wcerr << L"Motion shader compilation failed: " << wide << L'\n';
        }
        winrt::check_hresult(result);
        return bytecode;
    }

private:
    HMODULE module_ = nullptr;
    decltype(&D3DCompile) compile_ = nullptr;
};

}  // namespace

struct MotionDoubler::Impl {
    winrt::com_ptr<ID3D11Device> device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    winrt::com_ptr<IDXGISwapChain1> swap_chain;
    winrt::com_ptr<ID3D11Texture2D> previous;
    winrt::com_ptr<ID3D11Texture2D> current;
    winrt::com_ptr<ID3D11ShaderResourceView> previous_view;
    winrt::com_ptr<ID3D11ShaderResourceView> current_view;
    winrt::com_ptr<ID3D11Texture2D> flow;
    winrt::com_ptr<ID3D11ShaderResourceView> flow_view;
    winrt::com_ptr<ID3D11UnorderedAccessView> flow_output;
    winrt::com_ptr<ID3D11ComputeShader> compute;
    winrt::com_ptr<ID3D11VertexShader> vertex;
    winrt::com_ptr<ID3D11PixelShader> pixel;
    winrt::com_ptr<ID3D11Buffer> parameters;
    winrt::com_ptr<ID3D11SamplerState> sampler;
    winrt::com_ptr<ID3D11RasterizerState> rasterizer;
    FrameRateGate gate;
    UINT width;
    UINT height;
    UINT blocks_x;
    UINT blocks_y;
    bool has_previous = false;
    bool pending_original = false;
    HANDLE timer = nullptr;
    std::chrono::nanoseconds half_period;

    Impl(ID3D11Device* input_device, ID3D11DeviceContext* input_context,
         IDXGISwapChain1* input_swap_chain, int input_width, int input_height, int fps)
        : gate(fps),
          width(static_cast<UINT>(input_width)),
          height(static_cast<UINT>(input_height)),
          blocks_x((width + kBlockSize - 1) / kBlockSize),
          blocks_y((height + kBlockSize - 1) / kBlockSize),
          half_period(fps > 0 ? 500'000'000LL / fps : 0) {
        if (!input_device || !input_context || !input_swap_chain ||
            input_width <= 0 || input_height <= 0 || (fps != 24 && fps != 30)) {
            throw std::invalid_argument("Invalid 2x prototype configuration.");
        }
        if (input_device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) {
            throw std::runtime_error("The 2x prototype requires Direct3D feature level 11.");
        }
        device.copy_from(input_device);
        context.copy_from(input_context);
        swap_chain.copy_from(input_swap_chain);
        create_resources();
        timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                       TIMER_MODIFY_STATE | SYNCHRONIZE);
        if (!timer) {
            timer = CreateWaitableTimerExW(nullptr, nullptr, 0,
                                           TIMER_MODIFY_STATE | SYNCHRONIZE);
        }
        if (!timer) {
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                    "CreateWaitableTimerExW");
        }
    }

    ~Impl() {
        if (timer) CloseHandle(timer);
    }

    void create_resources() {
        D3D11_TEXTURE2D_DESC image{};
        image.Width = width;
        image.Height = height;
        image.MipLevels = 1;
        image.ArraySize = 1;
        image.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        image.SampleDesc.Count = 1;
        image.Usage = D3D11_USAGE_DEFAULT;
        image.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        winrt::check_hresult(device->CreateTexture2D(&image, nullptr, previous.put()));
        winrt::check_hresult(device->CreateTexture2D(&image, nullptr, current.put()));
        winrt::check_hresult(device->CreateShaderResourceView(previous.get(), nullptr,
                                                              previous_view.put()));
        winrt::check_hresult(device->CreateShaderResourceView(current.get(), nullptr,
                                                              current_view.put()));

        D3D11_TEXTURE2D_DESC vector_desc{};
        vector_desc.Width = blocks_x;
        vector_desc.Height = blocks_y;
        vector_desc.MipLevels = 1;
        vector_desc.ArraySize = 1;
        vector_desc.Format = DXGI_FORMAT_R32_UINT;
        vector_desc.SampleDesc.Count = 1;
        vector_desc.Usage = D3D11_USAGE_DEFAULT;
        vector_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        winrt::check_hresult(device->CreateTexture2D(&vector_desc, nullptr, flow.put()));
        winrt::check_hresult(device->CreateShaderResourceView(flow.get(), nullptr, flow_view.put()));
        winrt::check_hresult(device->CreateUnorderedAccessView(flow.get(), nullptr,
                                                              flow_output.put()));

        SystemShaderCompiler compiler;
        auto compute_code = compiler.compile("EstimateMotion", "cs_5_0", "MOTION_COMPUTE");
        auto vertex_code = compiler.compile("FullscreenVertex", "vs_5_0", "MOTION_VERTEX");
        auto pixel_code = compiler.compile("Interpolate", "ps_5_0", "MOTION_PIXEL");
        winrt::check_hresult(device->CreateComputeShader(
            compute_code->GetBufferPointer(), compute_code->GetBufferSize(), nullptr,
            compute.put()));
        winrt::check_hresult(device->CreateVertexShader(
            vertex_code->GetBufferPointer(), vertex_code->GetBufferSize(), nullptr,
            vertex.put()));
        winrt::check_hresult(device->CreatePixelShader(
            pixel_code->GetBufferPointer(), pixel_code->GetBufferSize(), nullptr,
            pixel.put()));

        std::array<UINT, 4> values{width, height, blocks_x, blocks_y};
        D3D11_BUFFER_DESC buffer{};
        buffer.ByteWidth = static_cast<UINT>(sizeof(values));
        buffer.Usage = D3D11_USAGE_IMMUTABLE;
        buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA initial{};
        initial.pSysMem = values.data();
        winrt::check_hresult(device->CreateBuffer(&buffer, &initial, parameters.put()));

        D3D11_SAMPLER_DESC sample{};
        sample.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sample.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        sample.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        sample.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sample.MaxAnisotropy = 1;
        sample.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sample.MaxLOD = D3D11_FLOAT32_MAX;
        winrt::check_hresult(device->CreateSamplerState(&sample, sampler.put()));

        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;
        winrt::check_hresult(device->CreateRasterizerState(&raster, rasterizer.put()));
    }

    bool present_original() {
        winrt::com_ptr<ID3D11Texture2D> back_buffer;
        winrt::check_hresult(swap_chain->GetBuffer(
            0, winrt::guid_of<ID3D11Texture2D>(), back_buffer.put_void()));
        context->CopyResource(back_buffer.get(), previous.get());
        back_buffer = nullptr;
        HRESULT status = swap_chain->Present(1, 0);
        winrt::check_hresult(status);
        return status == DXGI_STATUS_OCCLUDED;
    }

    void estimate_motion() {
        ID3D11ShaderResourceView* images[]{previous_view.get(), current_view.get()};
        ID3D11UnorderedAccessView* output[]{flow_output.get()};
        ID3D11Buffer* constant[]{parameters.get()};
        context->CSSetShader(compute.get(), nullptr, 0);
        context->CSSetConstantBuffers(0, 1, constant);
        context->CSSetShaderResources(0, 2, images);
        context->CSSetUnorderedAccessViews(0, 1, output, nullptr);
        context->Dispatch((blocks_x + 7) / 8, (blocks_y + 7) / 8, 1);
        ID3D11UnorderedAccessView* no_output[]{nullptr};
        ID3D11ShaderResourceView* no_images[]{nullptr, nullptr};
        context->CSSetUnorderedAccessViews(0, 1, no_output, nullptr);
        context->CSSetShaderResources(0, 2, no_images);
        context->CSSetShader(nullptr, nullptr, 0);
    }

    bool wait_for_midpoint(std::chrono::steady_clock::time_point deadline) {
        auto tolerance = half_period / 2;
        auto now = std::chrono::steady_clock::now();
        if (now > deadline + tolerance) return false;
        if (now < deadline) {
            auto remaining = std::chrono::duration_cast<std::chrono::nanoseconds>(
                deadline - now).count();
            LARGE_INTEGER due{};
            due.QuadPart = -((remaining + 99) / 100);
            if (!SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
                throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                        "SetWaitableTimer");
            }
            DWORD waited = WaitForSingleObject(timer, 100);
            if (waited == WAIT_FAILED) {
                throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                        "WaitForSingleObject");
            }
            if (waited != WAIT_OBJECT_0) return false;
        }
        return std::chrono::steady_clock::now() <= deadline + tolerance;
    }

    bool present_intermediate() {
        winrt::com_ptr<ID3D11Texture2D> back_buffer;
        winrt::check_hresult(swap_chain->GetBuffer(
            0, winrt::guid_of<ID3D11Texture2D>(), back_buffer.put_void()));
        winrt::com_ptr<ID3D11RenderTargetView> target;
        winrt::check_hresult(device->CreateRenderTargetView(back_buffer.get(), nullptr,
                                                           target.put()));
        ID3D11RenderTargetView* targets[]{target.get()};
        ID3D11ShaderResourceView* views[]{previous_view.get(), current_view.get(),
                                          flow_view.get()};
        ID3D11Buffer* constant[]{parameters.get()};
        ID3D11SamplerState* samplers[]{sampler.get()};
        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(width);
        viewport.Height = static_cast<float>(height);
        viewport.MaxDepth = 1.0f;
        context->OMSetRenderTargets(1, targets, nullptr);
        context->RSSetState(rasterizer.get());
        context->RSSetViewports(1, &viewport);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertex.get(), nullptr, 0);
        context->PSSetShader(pixel.get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, constant);
        context->PSSetShaderResources(0, 3, views);
        context->PSSetSamplers(0, 1, samplers);
        context->Draw(3, 0);
        ID3D11ShaderResourceView* no_views[]{nullptr, nullptr, nullptr};
        context->PSSetShaderResources(0, 3, no_views);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->VSSetShader(nullptr, nullptr, 0);
        context->PSSetShader(nullptr, nullptr, 0);
        target = nullptr;
        back_buffer = nullptr;
        HRESULT status = swap_chain->Present(1, 0);
        winrt::check_hresult(status);
        return status == DXGI_STATUS_OCCLUDED;
    }
};

MotionDoubler::MotionDoubler(ID3D11Device* device, ID3D11DeviceContext* context,
                             IDXGISwapChain1* swap_chain, int width, int height, int fps)
    : impl_(std::make_unique<Impl>(device, context, swap_chain, width, height, fps)) {}

MotionDoubler::~MotionDoubler() = default;

MotionInput MotionDoubler::ingest(ID3D11Texture2D* source, std::int64_t capture_100ns) {
    if (!source) throw std::invalid_argument("Missing captured texture.");
    GateDecision decision = impl_->gate.offer(capture_100ns);
    if (decision == GateDecision::skip) return MotionInput::skipped;
    if (decision == GateDecision::prime || !impl_->has_previous) {
        impl_->context->CopyResource(impl_->previous.get(), source);
        impl_->has_previous = true;
        return MotionInput::primed;
    }
    impl_->context->CopyResource(impl_->current.get(), source);
    return MotionInput::pair_ready;
}

MotionPresents MotionDoubler::present(MotionInput input) {
    MotionPresents result;
    if (input == MotionInput::skipped) return result;
    auto midpoint_deadline = std::chrono::steady_clock::now() + impl_->half_period;
    result.originals = 1;
    bool occluded = impl_->present_original();
    if (occluded) ++result.occluded;
    impl_->pending_original = false;
    if (input == MotionInput::pair_ready) {
        if (!occluded) {
            impl_->estimate_motion();
            if (impl_->wait_for_midpoint(midpoint_deadline)) {
                result.intermediates = 1;
                if (impl_->present_intermediate()) ++result.occluded;
            } else {
                ++result.late;
            }
        }
        std::swap(impl_->previous, impl_->current);
        std::swap(impl_->previous_view, impl_->current_view);
        impl_->pending_original = true;
    }
    return result;
}

MotionPresents MotionDoubler::flush() {
    MotionPresents result;
    if (!impl_->pending_original) return result;
    result.originals = 1;
    if (impl_->present_original()) ++result.occluded;
    impl_->pending_original = false;
    return result;
}

void MotionDoubler::reset() {
    impl_->gate.reset();
    impl_->has_previous = false;
    impl_->pending_original = false;
}

}  // namespace frameception
