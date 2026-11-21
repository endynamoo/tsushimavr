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

// First observed D3D12 device/queue (borrowed; owned by the game). May be null
// until the game creates them.
ID3D12Device* Device();
ID3D12CommandQueue* Queue();

// Called from the Present hook with the current backbuffer, before Present.
// The resource is only valid for the duration of the callback.
using PresentCallback = void (*)(ID3D12Resource* backbuffer, uint32_t width,
                                 uint32_t height, int format);
void SetPresentCallback(PresentCallback callback);

}  // namespace tsv::probe
