#pragma once

#include <d3d11.h>
#include <dxgi1_2.h>

#include <cstdint>
#include <memory>

namespace frameception {

enum class MotionInput {
    skipped,
    primed,
    pair_ready,
};

struct MotionPresents {
    int originals = 0;
    int intermediates = 0;
    int occluded = 0;
    int late = 0;
};

// Experimental 2x block-matching backend. It owns two input textures and
// writes generated images only to the swap chain, never into the originals.
class MotionDoubler {
public:
    MotionDoubler(ID3D11Device* device, ID3D11DeviceContext* context,
                  IDXGISwapChain1* swap_chain, int width, int height, int fps);
    ~MotionDoubler();

    MotionDoubler(MotionDoubler const&) = delete;
    MotionDoubler& operator=(MotionDoubler const&) = delete;

    // Copies an accepted source into an owned texture. Return the capture
    // frame to WGC before calling present().
    MotionInput ingest(ID3D11Texture2D* source, std::int64_t capture_100ns);
    MotionPresents present(MotionInput input);
    // Show the last accepted original if no newer frame arrives.
    MotionPresents flush();
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace frameception
