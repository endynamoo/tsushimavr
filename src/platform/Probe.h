#pragma once

#include <cstdint>

struct ID3D12Device;
struct ID3D12CommandQueue;
struct ID3D12Resource;

namespace tsv::probe {

// Installs the D3D12/DXGI observation hooks and starts logging.
// Safe to call once, from the loader worker thread.
bool Start();
void Shutdown();

// The game's D3D12 device (the device of its first DIRECT queue once there is one), and
// its first DIRECT queue (referenced by the probe, so it stays valid). Never a COMPUTE or
// COPY queue: those cannot run the mod's draws. May be null until the game creates them.
ID3D12Device* Device();
ID3D12CommandQueue* Queue();

// The direct queue the game's swapchain presents on (the "device" argument of
// CreateSwapChain*). Work submitted here from the Present callback is ordered
// after the frame's rendering. Null until a swapchain exists.
ID3D12CommandQueue* PresentQueue();

// Number of real frames presented so far.
uint64_t FrameIndex();

// ExecuteCommandLists calls on any of the game's queues so far (native stereo's gpu_wait log).
uint64_t ExecuteCalls();

// Called from the Present hook with the current backbuffer, before Present.
// The resource is only valid for the duration of the callback.
using PresentCallback = void (*)(ID3D12Resource* backbuffer, uint32_t width,
                                 uint32_t height, int format);
void SetPresentCallback(PresentCallback callback);

// Native stereo's frame-rate log (game/StereoPerfGame.cpp, docs/NATIVE-STEREO.md B13-perf):
// called on the presenting thread just after each real Present returns, with the time the
// mod's own present work took (the callback above, the cap's wait included) and the time the
// swapchain's Present call itself took, in QueryPerformanceCounter ticks. Null: none.
using PresentTimer = void (*)(int64_t oursTicks, int64_t presentTicks);
void SetPresentTimer(PresentTimer timer);

}  // namespace tsv::probe
