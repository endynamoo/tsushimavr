#include "xr/HudSnapshot.h"

#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "render/PngWrite.h"
#include "xr/HudSnapMath.h"

namespace tsv::xr::hudsnap {
namespace {

using Microsoft::WRL::ComPtr;
using namespace tsv::hudsnap;

constexpr uint32_t kEyeWidth = 900;  // each eye's width in the _fov.png

// A copy of one image into a readback buffer.
struct Source {
    ComPtr<ID3D12Resource> readback;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 size = 0;
    int format = 0;
    uint32_t width = 0, height = 0;
    bool copied = false;
};

struct Job {
    uint64_t number = 0;
    bool timed = true;
    SYSTEMTIME time{};
    Source ui, hud;
    Eye eyes[2];
    int eyeCount = 0;
    std::vector<Quad> quads;
    uint32_t projections = 0, cylinders = 0, others = 0;
    uint64_t fenceValue = 0;
    std::wstring dir;
    int keep = 50;
};

// Left alive on purpose (never destroyed): the writer thread is detached and may outlive any
// static destructor at the process's end.
struct State {
    // XR thread
    Config config;
    std::wstring exeDir;
    std::wstring dir;          // where the PNGs go
    FILETIME stamp{};
    bool fileThere = false;
    bool read = false;
    uint64_t lastPoll = 0;
    uint64_t lastShot = 0;
    bool nowPending = false;
    bool armed = false;        // copies recorded this frame: waiting for Layers
    bool skipLogged = false;
    uint64_t number = 0;
    Job pending;
    Source ui, hud;            // the readback buffers, kept between snapshots
    ComPtr<ID3D12Fence> fence;
    uint64_t fenceValue = 0;
    // shared
    std::mutex mutex;
    std::condition_variable wake;
    bool haveJob = false;
    Job job;
    std::atomic<bool> busy{false};  // the writer holds the readback buffers
    bool threadStarted = false;
};

State& S() {
    static State* state = new State();
    return *state;
}

std::wstring Widen(const std::string& text) {
    if (text.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

std::string Narrow(const std::wstring& text) {
    if (text.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n, nullptr, nullptr);
    return out;
}

bool IsDir(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

// The folder for the PNGs: snapshot_dir, else the recordings folder's hud_snaps, else
// %LOCALAPPDATA%\TsushimaVR\hud_snaps; never inside the game folder.
std::wstring ChooseDir(const Config& config, const std::wstring& exeDir) {
    if (!config.dir.empty()) {
        const std::wstring wanted = Widen(config.dir);
        if (!Inside(wanted, exeDir)) return wanted;
        Log("hud snapshot: snapshot_dir %s is inside the game folder: not used (the default instead)",
            config.dir.c_str());
    }
    if (IsDir(L"C:\\Apps\\tsushimavr-recordings")) return L"C:\\Apps\\tsushimavr-recordings\\hud_snaps";
    wchar_t base[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        const std::wstring dir = std::wstring(base) + L"\\TsushimaVR\\hud_snaps";
        if (!Inside(dir, exeDir)) return dir;
    }
    return std::wstring();
}

// hud.txt, looked at once a second and read again when it changes.
void Poll(State& s) {
    const uint64_t now = GetTickCount64();
    if (s.read && now - s.lastPoll < 1000) return;
    s.lastPoll = now;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = GetFileAttributesExW((s.exeDir + L"hud.txt").c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    if (s.read && there == s.fileThere && CompareFileTime(&stamp, &s.stamp) == 0) return;
    const bool first = !s.read;
    s.read = true;
    s.fileThere = there;
    s.stamp = stamp;
    const Config before = s.config;
    s.config = Parse(switches::SwitchText(s.exeDir, L"hud.txt"));
    if (s.config.any()) s.dir = ChooseDir(s.config, s.exeDir);
    if (s.config.now) s.nowPending = true;
    const bool changed = before.on != s.config.on || before.every != s.config.every ||
                         before.keep != s.config.keep || before.dir != s.config.dir || before.now != s.config.now;
    if (s.config.any() && (changed || s.config.now)) {
        Log("hud snapshot: %s%s, keep the newest %d PNGs, to %s", s.config.on ? "every " : "",
            s.config.on ? (std::to_string(static_cast<int>(s.config.every)) + " s").c_str() : "timed snapshots none",
            s.config.keep, s.dir.empty() ? "(no folder: nothing written)" : Narrow(s.dir).c_str());
        if (s.config.now) Log("hud snapshot: snapshot_now in hud.txt: one snapshot now");
    } else if (!s.config.any() && !first && before.any()) {
        Log("hud snapshot: no snapshot word in hud.txt: snapshots none");
    }
}

// The readback buffer for `image` (made again when its size or format changes) and the copy into
// it. `renderTarget`: the image is in RENDER_TARGET (else COMMON, read by implicit promotion).
bool Copy(ID3D12GraphicsCommandList* list, ID3D12Resource* image, bool renderTarget, Source* source) {
    source->copied = false;
    if (!image) return false;
    const D3D12_RESOURCE_DESC desc = image->GetDesc();
    if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || desc.SampleDesc.Count != 1 ||
        !FormatKnown(static_cast<int>(desc.Format))) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            Log("hud snapshot: an image of format %d (%u samples) is not read back", static_cast<int>(desc.Format),
                desc.SampleDesc.Count);
        }
        return false;
    }
    ComPtr<ID3D12Device> device;
    if (FAILED(image->GetDevice(IID_PPV_ARGS(&device)))) return false;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 total = 0;
    device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, &total);
    if (!source->readback || source->size < total) {
        source->readback.Reset();
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC buffer{};
        buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        buffer.Width = total;
        buffer.Height = 1;
        buffer.DepthOrArraySize = 1;
        buffer.MipLevels = 1;
        buffer.SampleDesc = {1, 0};
        buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        const HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                                           D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                           IID_PPV_ARGS(&source->readback));
        if (FAILED(hr)) {
            Log("hud snapshot: a readback buffer of %llu bytes failed (0x%08lX)",
                static_cast<unsigned long long>(total), static_cast<unsigned long>(hr));
            source->readback.Reset();
            source->size = 0;
            return false;
        }
        source->size = total;
    }
    source->footprint = footprint;
    source->format = static_cast<int>(desc.Format);
    source->width = static_cast<uint32_t>(desc.Width);
    source->height = desc.Height;
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = image;
    barrier.Transition.Subresource = 0;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    if (renderTarget) list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = source->readback.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint = footprint;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = image;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    if (renderTarget) {
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        list->ResourceBarrier(1, &barrier);
    }
    source->copied = true;
    return true;
}

// The readback buffer to an 8-bit RGBA image (writer thread).
bool Read(const Source& source, Image* out) {
    if (!source.copied || !source.readback) return false;
    void* data = nullptr;
    const D3D12_RANGE range{0, static_cast<SIZE_T>(source.size)};
    if (FAILED(source.readback->Map(0, &range, &data)) || !data) return false;
    const bool ok = ToRgba8(source.format, static_cast<const uint8_t*>(data) + source.footprint.Offset,
                            source.footprint.Footprint.RowPitch, source.width, source.height, out);
    const D3D12_RANGE none{0, 0};
    source.readback->Unmap(0, &none);
    return ok;
}

bool WritePng(const std::wstring& path, const Image& image) {
    if (!image.width || !image.height) return false;
    const std::vector<uint8_t> file = png::Encode(image.rgba.data(), image.width, image.height,
                                                  static_cast<size_t>(image.width) * 4);
    std::ofstream out(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
    return static_cast<bool>(out);
}

// Only the newest `keep` snapshot PNGs (hud_*.png in the date folders) stay; empty date folders go.
size_t Prune(const std::wstring& root, int keep) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::pair<std::wstring, fs::path>> files;
    std::vector<fs::path> folders;
    for (const fs::directory_entry& day : fs::directory_iterator(fs::path(root), ec)) {
        if (!day.is_directory(ec)) continue;
        folders.push_back(day.path());
        std::error_code inner;
        for (const fs::directory_entry& f : fs::directory_iterator(day.path(), inner)) {
            const std::wstring name = f.path().filename().wstring();
            if (name.size() > 8 && name.compare(0, 4, L"hud_") == 0 &&
                name.compare(name.size() - 4, 4, L".png") == 0) {
                files.emplace_back(day.path().filename().wstring() + L"/" + name, f.path());
            }
        }
    }
    std::sort(files.begin(), files.end());
    const size_t excess = Excess(files.size(), keep);
    size_t removed = 0;
    for (size_t i = 0; i < excess; ++i) {
        if (fs::remove(files[i].second, ec)) ++removed;
    }
    for (const fs::path& folder : folders) {
        if (fs::is_empty(folder, ec)) fs::remove(folder, ec);
    }
    return removed;
}

void Write(State& s, Job& job) {
    const auto started = std::chrono::steady_clock::now();
    if (s.fence && s.fence->GetCompletedValue() < job.fenceValue) {
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (event) {
            s.fence->SetEventOnCompletion(job.fenceValue, event);
            WaitForSingleObject(event, 5000);
            CloseHandle(event);
        }
    }
    if (s.fence && s.fence->GetCompletedValue() < job.fenceValue) {
        Log("hud snapshot #%llu: the GPU did not finish its copies within 5 s: dropped",
            static_cast<unsigned long long>(job.number));
        return;
    }
    Image ui, hud;
    const bool haveUi = Read(job.ui, &ui);
    const bool haveHud = Read(job.hud, &hud);
    // The buffers are copied out: the XR thread may record into them again once this snapshot's
    // files are written (busy is cleared by the caller).
    namespace fs = std::filesystem;
    std::error_code ec;
    wchar_t day[16], stamp[64];
    swprintf_s(day, L"%04u-%02u-%02u", job.time.wYear, job.time.wMonth, job.time.wDay);
    swprintf_s(stamp, L"hud_%02u%02u%02u_%03u_%04llu", job.time.wHour, job.time.wMinute, job.time.wSecond,
               job.time.wMilliseconds, static_cast<unsigned long long>(job.number % 10000));
    const std::wstring folder = job.dir + L"\\" + day;
    fs::create_directories(fs::path(folder), ec);
    const std::wstring base = folder + L"\\" + stamp;
    std::string uiText = "none (no UI pair this frame)";
    std::string hudText = "none (the HUD drew nothing this frame)";
    char line[160];
    if (haveUi) {
        const std::wstring path = base + L"_ui.png";
        const bool ok = WritePng(path, ui);
        std::snprintf(line, sizeof(line), "%ux%u fmt %d", ui.width, ui.height, job.ui.format);
        uiText = std::string(line) + (ok ? " -> " + Narrow(path) : " (write failed)");
    }
    if (haveHud) {
        const std::wstring path = base + L"_swap.png";
        const bool ok = WritePng(path, hud);
        std::snprintf(line, sizeof(line), "%ux%u fmt %d", hud.width, hud.height, job.hud.format);
        hudText = std::string(line) + (ok ? " -> " + Narrow(path) : " (write failed)");
    }
    std::string fovText = "none (no views)";
    std::string quadText;
    if (job.eyeCount == 2) {
        const int count = static_cast<int>(job.quads.size());
        const Image left = ComposeEye(job.eyes[0], job.quads.data(), count, haveHud ? &hud : nullptr, kEyeWidth, 0);
        const Image right = ComposeEye(job.eyes[1], job.quads.data(), count, haveHud ? &hud : nullptr, kEyeWidth, 1);
        const std::wstring path = base + L"_fov.png";
        fovText = WritePng(path, SideBySide(left, right)) ? Narrow(path) : "(write failed)";
        for (int k = 0; k < count; ++k) {
            // The coverage in the eye the quad is shown to (the left for both: its outer edge
            // is the left one).
            const int eye = job.quads[k].eyeOnly == 1 ? 1 : 0;
            quadText += "; " + Describe(k, job.quads[k], Cover(job.eyes[eye], job.quads[k]));
        }
    }
    const size_t removed = Prune(job.dir, job.keep);
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - started).count();
    Log("hud snapshot #%llu (%s): ui %s; swap %s; fov %s; layers %u projection, %u quad, %u cylinder, %u other%s "
        "(%lld ms%s)",
        static_cast<unsigned long long>(job.number), job.timed ? "timed" : "snapshot_now", uiText.c_str(),
        hudText.c_str(), fovText.c_str(), job.projections, static_cast<unsigned>(job.quads.size()), job.cylinders,
        job.others, quadText.c_str(), ms,
        removed ? (", " + std::to_string(removed) + " old PNGs removed").c_str() : "");
}

void Writer() {
    State& s = S();
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(s.mutex);
            s.wake.wait(lock, [&] { return s.haveJob; });
            job = std::move(s.job);
            s.haveJob = false;
        }
        try {
            Write(s, job);
        } catch (...) {
            Log("hud snapshot #%llu: writing failed (an exception)", static_cast<unsigned long long>(job.number));
        }
        s.busy.store(false, std::memory_order_release);
    }
}

Pose ToPose(const XrPosef& pose) {
    Pose p;
    p.p[0] = pose.position.x;
    p.p[1] = pose.position.y;
    p.p[2] = pose.position.z;
    p.q[0] = pose.orientation.x;
    p.q[1] = pose.orientation.y;
    p.q[2] = pose.orientation.z;
    p.q[3] = pose.orientation.w;
    return p;
}

}  // namespace

void Record(ID3D12GraphicsCommandList* list, const std::wstring& exeDir, ID3D12Resource* uiAfter,
            ID3D12Resource* hudImage) {
    State& s = S();
    if (s.exeDir.empty()) s.exeDir = exeDir;
    Poll(s);
    if (!list || !s.config.any() || s.armed) return;
    const uint64_t now = GetTickCount64();
    const bool timed = s.config.on && (s.lastShot == 0 || now - s.lastShot >= static_cast<uint64_t>(s.config.every * 1000.0f));
    if (!timed && !s.nowPending) return;
    if (s.dir.empty()) return;
    if (s.busy.load(std::memory_order_acquire)) {
        if (!s.skipLogged) Log("hud snapshot: skipped (the last one is still being written)");
        s.skipLogged = true;
        return;
    }
    s.skipLogged = false;
    if (!s.fence) {
        ComPtr<ID3D12Device> device;
        if (FAILED(list->GetDevice(IID_PPV_ARGS(&device))) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&s.fence)))) {
            static bool logged = false;
            if (!logged) Log("hud snapshot: its fence failed: snapshots none");
            logged = true;
            s.fence.Reset();
            return;
        }
    }
    Copy(list, uiAfter, false, &s.ui);
    Copy(list, hudImage, true, &s.hud);
    s.pending = Job{};
    s.pending.number = ++s.number;
    s.pending.timed = !s.nowPending;
    GetLocalTime(&s.pending.time);
    s.pending.ui = s.ui;
    s.pending.hud = s.hud;
    s.pending.dir = s.dir;
    s.pending.keep = s.config.keep;
    s.armed = true;
    s.lastShot = now;
    s.nowPending = false;
}

void Layers(ID3D12CommandQueue* queue, XrSpace space, const XrView* views, uint32_t viewCount,
            const XrCompositionLayerBaseHeader* const* layers, uint32_t layerCount, XrSwapchain hudChain) {
    State& s = S();
    if (!s.armed) return;
    s.armed = false;
    if (!queue || !s.fence) return;
    Job& job = s.pending;
    if (views && viewCount >= 2) {
        for (int eye = 0; eye < 2; ++eye) {
            job.eyes[eye].pose = ToPose(views[eye].pose);
            job.eyes[eye].fov.left = views[eye].fov.angleLeft;
            job.eyes[eye].fov.right = views[eye].fov.angleRight;
            job.eyes[eye].fov.up = views[eye].fov.angleUp;
            job.eyes[eye].fov.down = views[eye].fov.angleDown;
        }
        job.eyeCount = 2;
    }
    for (uint32_t i = 0; layers && i < layerCount; ++i) {
        const XrCompositionLayerBaseHeader* layer = layers[i];
        if (!layer) continue;
        if (layer->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION) {
            ++job.projections;
        } else if (layer->type == XR_TYPE_COMPOSITION_LAYER_QUAD) {
            const auto* q = reinterpret_cast<const XrCompositionLayerQuad*>(layer);
            Quad quad;
            quad.pose = ToPose(q->pose);
            quad.width = q->size.width;
            quad.height = q->size.height;
            quad.rectX = q->subImage.imageRect.offset.x;
            quad.rectY = q->subImage.imageRect.offset.y;
            quad.rectW = q->subImage.imageRect.extent.width;
            quad.rectH = q->subImage.imageRect.extent.height;
            quad.hud = hudChain != XR_NULL_HANDLE && q->subImage.swapchain == hudChain;
            quad.unpremultiplied = (q->layerFlags & XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT) != 0;
            quad.placed = q->space == space;
            quad.eyeOnly = q->eyeVisibility == XR_EYE_VISIBILITY_LEFT ? 0 : (q->eyeVisibility == XR_EYE_VISIBILITY_RIGHT ? 1 : -1);
            job.quads.push_back(quad);
        } else if (layer->type == XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR) {
            ++job.cylinders;
        } else {
            ++job.others;
        }
    }
    // After the frame's list on the same queue: the copies are done when this value is reached.
    job.fenceValue = ++s.fenceValue;
    if (FAILED(queue->Signal(s.fence.Get(), job.fenceValue))) return;
    s.busy.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.job = std::move(job);
        s.haveJob = true;
        if (!s.threadStarted) {
            s.threadStarted = true;
            std::thread(Writer).detach();
        }
    }
    s.wake.notify_one();
}

}  // namespace tsv::xr::hudsnap
