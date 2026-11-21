#pragma once

struct ID3D12Device;
struct ID3D12CommandQueue;

namespace tsv::probe {

// Installs the D3D12/DXGI observation hooks and starts logging.
// Safe to call once, from the loader worker thread.
bool Start();
void Shutdown();

// First observed D3D12 device/queue (borrowed; owned by the game). May be null
// until the game creates them.
ID3D12Device* Device();
ID3D12CommandQueue* Queue();

}  // namespace tsv::probe
