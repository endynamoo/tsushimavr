#pragma once

namespace tsv::probe {

// Installs the D3D12/DXGI observation hooks and starts logging.
// Safe to call once, from the loader worker thread.
bool Start();
void Shutdown();

}  // namespace tsv::probe
