// process_audio.exe: records the sound of one process (and the processes it starts) to a WAV,
// through Windows' process loopback (Windows 10 build 20348 or later, Windows 11). Unlike the
// system loopback in tools/record_game_audio.py, nothing else the PC plays (music, calls,
// notifications) gets in.
//
//   process_audio.exe --process GhostOfTsushima.exe --out bout221_game.wav
//   process_audio.exe --pid 1234 --out test.wav
//
// It waits for the process to exist, then writes 48 kHz 16-bit stereo PCM. OUT.start holds the
// wall-clock time (epoch seconds, "%.6f", as record_game_audio.py writes it) of the first sample,
// to line the sound up with the video. Process loopback delivers no packets while the process is
// silent, so the gaps are filled with zeros by the wall clock: the WAV's length stays equal to
// the time recorded. The header's sizes are rewritten every second, so a crash leaves a playable
// file. It stops when OUT.stop appears, when the process exits, or on Ctrl+C.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <propidl.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

namespace {

constexpr UINT32 kRate = 48000;
constexpr UINT32 kChannels = 2;
constexpr UINT32 kFrameBytes = kChannels * 2;  // 16-bit stereo
// Silence is filled only up to this far behind the wall clock, so that packets still on their
// way (process loopback delivers them some milliseconds late) land in their own place.
constexpr int64_t kFillLagFrames = kRate / 5;  // 200 ms
// Packets this close to the write position are appended as they are (no gap, no trim): the
// timestamps jitter by a few frames.
constexpr int64_t kPlaceToleranceFrames = kRate / 50;  // 20 ms

volatile LONG g_ctrlC = 0;

BOOL WINAPI OnCtrl(DWORD)
{
    InterlockedExchange(&g_ctrlC, 1);
    return TRUE;
}

void Log(const char* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    std::fputs("process_audio: ", stderr);
    std::vfprintf(stderr, fmt, args);
    std::fputc('\n', stderr);
    va_end(args);
    std::fflush(stderr);
}

bool FileExists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

int64_t QpcNow()
{
    LARGE_INTEGER v;
    QueryPerformanceCounter(&v);
    return v.QuadPart;
}

int64_t QpcFrequency()
{
    LARGE_INTEGER v;
    QueryPerformanceFrequency(&v);
    return v.QuadPart;
}

double EpochNow()
{
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    const uint64_t t = (uint64_t(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return double(t - 116444736000000000ull) / 1e7;
}

bool NameMatches(const wchar_t* exe, const std::wstring& want)
{
    if (_wcsicmp(exe, want.c_str()) == 0)
        return true;
    const std::wstring withExe = want + L".exe";
    return _wcsicmp(exe, withExe.c_str()) == 0;
}

// The first process with this executable name, or 0. `count` gets how many there are.
DWORD FindProcess(const std::wstring& name, int& count)
{
    count = 0;
    DWORD found = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (NameMatches(pe.szExeFile, name)) {
            if (!found)
                found = pe.th32ProcessID;
            ++count;
        }
    }
    CloseHandle(snap);
    return found;
}

// Receives the audio client from ActivateAudioInterfaceAsync. The completion handler must be
// agile (callable from any thread), hence IAgileObject.
class ActivateHandler final : public IActivateAudioInterfaceCompletionHandler, public IAgileObject {
public:
    ActivateHandler() { done_ = CreateEventW(nullptr, TRUE, FALSE, nullptr); }
    ~ActivateHandler()
    {
        if (client_)
            client_->Release();
        CloseHandle(done_);
    }

    STDMETHODIMP QueryInterface(REFIID riid, void** out) override
    {
        if (!out)
            return E_POINTER;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IActivateAudioInterfaceCompletionHandler)) {
            *out = static_cast<IActivateAudioInterfaceCompletionHandler*>(this);
        } else if (riid == __uuidof(IAgileObject)) {
            *out = static_cast<IAgileObject*>(this);
        } else {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&refs_); }
    STDMETHODIMP_(ULONG) Release() override
    {
        const LONG n = InterlockedDecrement(&refs_);
        if (n == 0)
            delete this;
        return n;
    }

    STDMETHODIMP ActivateCompleted(IActivateAudioInterfaceAsyncOperation* op) override
    {
        IUnknown* unk = nullptr;
        HRESULT activated = E_FAIL;
        result_ = op->GetActivateResult(&activated, &unk);
        if (SUCCEEDED(result_))
            result_ = activated;
        if (SUCCEEDED(result_) && unk)
            result_ = unk->QueryInterface(__uuidof(IAudioClient), reinterpret_cast<void**>(&client_));
        if (unk)
            unk->Release();
        SetEvent(done_);
        return S_OK;
    }

    // Waits for the activation; returns the client (with a reference for the caller) or null.
    IAudioClient* Wait(HRESULT& hr)
    {
        if (WaitForSingleObject(done_, 10000) != WAIT_OBJECT_0) {
            hr = HRESULT_FROM_WIN32(WAIT_TIMEOUT);
            return nullptr;
        }
        hr = result_;
        IAudioClient* c = client_;
        client_ = nullptr;
        return SUCCEEDED(hr) ? c : nullptr;
    }

private:
    LONG refs_ = 1;
    HANDLE done_ = nullptr;
    HRESULT result_ = E_FAIL;
    IAudioClient* client_ = nullptr;
};

// A 16-bit stereo WAV whose header is kept true while it grows.
class WavWriter {
public:
    bool Open(const std::wstring& path)
    {
        file_ = _wfopen(path.c_str(), L"wb");
        if (!file_)
            return false;
        WriteHeader();
        return true;
    }

    void Write(const int16_t* samples, int64_t frames)
    {
        if (frames <= 0)
            return;
        std::fwrite(samples, kFrameBytes, size_t(frames), file_);
        frames_ += frames;
    }

    void WriteSilence(int64_t frames)
    {
        static const int16_t zeros[4800 * kChannels] = {};
        while (frames > 0) {
            const int64_t n = std::min<int64_t>(frames, 4800);
            Write(zeros, n);
            frames -= n;
        }
    }

    // Rewrites the sizes and flushes, so the file on disk is a valid WAV up to here.
    void Commit()
    {
        _fseeki64(file_, 0, SEEK_SET);
        WriteHeader();
        _fseeki64(file_, 0, SEEK_END);
        std::fflush(file_);
    }

    void Close()
    {
        if (!file_)
            return;
        Commit();
        std::fclose(file_);
        file_ = nullptr;
    }

    int64_t Frames() const { return frames_; }

private:
    void WriteHeader()
    {
        const uint64_t data64 = uint64_t(frames_) * kFrameBytes;
        const uint32_t data = uint32_t(std::min<uint64_t>(data64, 0xFFFFFFFFull - 36));
        uint8_t h[44];
        auto put32 = [&](int at, uint32_t v) { std::memcpy(h + at, &v, 4); };
        auto put16 = [&](int at, uint16_t v) { std::memcpy(h + at, &v, 2); };
        std::memcpy(h + 0, "RIFF", 4);
        put32(4, 36 + data);
        std::memcpy(h + 8, "WAVE", 4);
        std::memcpy(h + 12, "fmt ", 4);
        put32(16, 16);
        put16(20, 1);  // PCM
        put16(22, uint16_t(kChannels));
        put32(24, kRate);
        put32(28, kRate * kFrameBytes);
        put16(32, uint16_t(kFrameBytes));
        put16(34, 16);
        std::memcpy(h + 36, "data", 4);
        put32(40, data);
        std::fwrite(h, 1, sizeof(h), file_);
    }

    FILE* file_ = nullptr;
    int64_t frames_ = 0;
};

int Usage()
{
    std::fputs(
        "usage: process_audio.exe (--process NAME.exe | --pid PID) --out OUT.wav [--verbose]\n"
        "Records the process tree's sound (48 kHz 16-bit stereo). Waits for the process,\n"
        "writes OUT.wav.start (epoch of the first sample), stops on OUT.wav.stop, the\n"
        "process's exit or Ctrl+C. --verbose logs each gap or overlap placed;\n"
        "--test-drop-packets throws every packet away (a test of the silence fill).\n",
        stderr);
    return 1;
}

}  // namespace

int wmain(int argc, wchar_t** argv)
{
    std::wstring processName, out;
    DWORD pid = 0;
    bool verbose = false;
    bool dropPackets = false;  // test of the silence fill: every packet thrown away
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if ((a == L"--process" || a == L"-p") && i + 1 < argc)
            processName = argv[++i];
        else if (a == L"--verbose" || a == L"-v")
            verbose = true;
        else if (a == L"--test-drop-packets")
            dropPackets = true;
        else if (a == L"--pid" && i + 1 < argc)
            pid = DWORD(std::wcstoul(argv[++i], nullptr, 10));
        else if ((a == L"--out" || a == L"-o") && i + 1 < argc)
            out = argv[++i];
        else
            return Usage();
    }
    if (out.empty() || (processName.empty() && pid == 0))
        return Usage();

    SetConsoleCtrlHandler(OnCtrl, TRUE);
    const std::wstring stopPath = out + L".stop";
    const std::wstring startPath = out + L".start";
    DeleteFileW(stopPath.c_str());
    DeleteFileW(startPath.c_str());

    // Wait for the process.
    if (pid == 0) {
        Log("waiting for %ls", processName.c_str());
        for (;;) {
            int count = 0;
            pid = FindProcess(processName, count);
            if (pid) {
                if (count > 1)
                    Log("%d processes named %ls; taking PID %lu", count, processName.c_str(), pid);
                break;
            }
            if (g_ctrlC || FileExists(stopPath)) {
                Log("stopped before %ls started", processName.c_str());
                return 2;
            }
            Sleep(250);
        }
    }
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!process)
        Log("cannot watch PID %lu for its exit (error %lu); stop with %ls", pid, GetLastError(),
            stopPath.c_str());

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
        Log("CoInitializeEx failed 0x%08lx", hr);
        return 1;
    }

    // Activate a loopback client on the process tree.
    AUDIOCLIENT_ACTIVATION_PARAMS params{};
    params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    params.ProcessLoopbackParams.TargetProcessId = pid;
    params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT activation{};
    activation.vt = VT_BLOB;
    activation.blob.cbSize = sizeof(params);
    activation.blob.pBlobData = reinterpret_cast<BYTE*>(&params);

    auto* handler = new ActivateHandler();
    IActivateAudioInterfaceAsyncOperation* op = nullptr;
    hr = ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient),
                                     &activation, handler, &op);
    IAudioClient* client = nullptr;
    if (SUCCEEDED(hr))
        client = handler->Wait(hr);
    if (op)
        op->Release();
    handler->Release();
    if (!client) {
        Log("process loopback activation failed 0x%08lx (needs Windows 10 build 20348+)", hr);
        return 1;
    }

    // Process loopback has no mix format of its own: it converts to the format asked for. Ask
    // for 16-bit PCM; if refused, take 32-bit float and convert.
    bool isFloat = false;
    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = WORD(kChannels);
    fmt.nSamplesPerSec = kRate;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = WORD(kFrameBytes);
    fmt.nAvgBytesPerSec = kRate * kFrameBytes;
    const DWORD flags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
                        AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    const REFERENCE_TIME bufferTime = 10000000;  // 1 s
    hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, bufferTime, 0, &fmt, nullptr);
    if (FAILED(hr)) {
        isFloat = true;
        fmt.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
        fmt.wBitsPerSample = 32;
        fmt.nBlockAlign = WORD(kChannels * 4);
        fmt.nAvgBytesPerSec = kRate * fmt.nBlockAlign;
        hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, bufferTime, 0, &fmt, nullptr);
    }
    if (FAILED(hr)) {
        Log("IAudioClient::Initialize failed 0x%08lx", hr);
        return 1;
    }
    HANDLE packetEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    client->SetEventHandle(packetEvent);
    IAudioCaptureClient* capture = nullptr;
    hr = client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void**>(&capture));
    if (FAILED(hr)) {
        Log("GetService(IAudioCaptureClient) failed 0x%08lx", hr);
        return 1;
    }

    WavWriter wav;
    if (!wav.Open(out)) {
        Log("cannot write %ls", out.c_str());
        return 1;
    }

    // The timeline: sample 0 is the moment capture starts.
    const int64_t qpcFreq = QpcFrequency();
    const int64_t qpc0 = QpcNow();
    const double epoch0 = EpochNow();
    hr = client->Start();
    if (FAILED(hr)) {
        Log("IAudioClient::Start failed 0x%08lx", hr);
        return 1;
    }
    if (FILE* f = _wfopen(startPath.c_str(), L"w")) {
        std::fprintf(f, "%.6f", epoch0);
        std::fclose(f);
    }
    Log("recording PID %lu to %ls (%s)", pid, out.c_str(), isFloat ? "float -> 16-bit" : "16-bit");

    // Frames since sample 0 at a QPC tick count (or at a GetBuffer position in 100 ns units).
    auto framesAtQpc = [&](int64_t qpc) { return (qpc - qpc0) * int64_t(kRate) / qpcFreq; };
    const int64_t qpc0In100ns = int64_t(double(qpc0) * 1e7 / double(qpcFreq));
    auto framesAt100ns = [&](uint64_t t) { return (int64_t(t) - qpc0In100ns) * int64_t(kRate) / 10000000; };

    std::vector<int16_t> convert;
    int64_t packets = 0, gapsFilled = 0, framesTrimmed = 0, maxLateMs = 0;
    int64_t lastCommit = QpcNow(), stopQpc = 0;
    const char* why = "stop file";
    int64_t endLimit = INT64_MAX;  // after the stop: nothing past the moment it was seen

    auto drain = [&]() {
        for (;;) {
            UINT32 next = 0;
            if (FAILED(capture->GetNextPacketSize(&next)) || next == 0)
                return;
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD bufFlags = 0;
            UINT64 devPos = 0, qpcPos = 0;
            if (FAILED(capture->GetBuffer(&data, &frames, &bufFlags, &devPos, &qpcPos)))
                return;
            ++packets;
            if (dropPackets) {
                capture->ReleaseBuffer(frames);
                continue;
            }
            int64_t skip = 0;
            if (qpcPos != 0 && !(bufFlags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)) {
                // Place the packet where its timestamp says: fill a gap before it, or drop the
                // part that falls before what has been written already.
                const int64_t at = framesAt100ns(qpcPos);
                const int64_t lateMs = (framesAtQpc(QpcNow()) - at) * 1000 / kRate;
                maxLateMs = std::max(maxLateMs, lateMs);
                if (at > wav.Frames() + kPlaceToleranceFrames) {
                    if (verbose)
                        Log("gap: packet at %.3f s, written to %.3f s, late %lld ms, flags 0x%lx",
                            double(at) / kRate, double(wav.Frames()) / kRate, lateMs, bufFlags);
                    wav.WriteSilence(std::min(at, endLimit) - wav.Frames());
                    ++gapsFilled;
                } else if (at + kPlaceToleranceFrames < wav.Frames()) {
                    skip = std::min<int64_t>(frames, wav.Frames() - at);
                    framesTrimmed += skip;
                    if (verbose)
                        Log("trim: packet at %.3f s, written to %.3f s, late %lld ms, %lld frames dropped",
                            double(at) / kRate, double(wav.Frames()) / kRate, lateMs, skip);
                }
            }
            const int64_t keep = std::min(int64_t(frames) - skip, endLimit - wav.Frames());
            if (keep > 0) {
                if (bufFlags & AUDCLNT_BUFFERFLAGS_SILENT) {
                    wav.WriteSilence(keep);
                } else if (isFloat) {
                    const float* src = reinterpret_cast<const float*>(data) + skip * kChannels;
                    convert.resize(size_t(keep) * kChannels);
                    for (size_t i = 0; i < convert.size(); ++i) {
                        const float s = std::clamp(src[i], -1.0f, 1.0f);
                        convert[i] = int16_t(std::lrintf(s * 32767.0f));
                    }
                    wav.Write(convert.data(), keep);
                } else {
                    wav.Write(reinterpret_cast<const int16_t*>(data) + skip * kChannels, keep);
                }
            }
            capture->ReleaseBuffer(frames);
        }
    };

    for (;;) {
        WaitForSingleObject(packetEvent, 20);
        drain();

        const int64_t now = QpcNow();
        const int64_t due = framesAtQpc(now) - kFillLagFrames;
        if (due > wav.Frames())
            wav.WriteSilence(due - wav.Frames());

        if (now - lastCommit >= qpcFreq) {
            wav.Commit();
            lastCommit = now;
        }
        if (FileExists(stopPath))
            why = "stop file";
        else if (g_ctrlC)
            why = "Ctrl+C";
        else if (process && WaitForSingleObject(process, 0) == WAIT_OBJECT_0)
            why = "process exited";
        else
            continue;
        stopQpc = now;
        break;
    }

    // Take what is still on its way, up to the moment the stop was seen, and fill to it: the
    // WAV ends exactly there.
    const int64_t end = framesAtQpc(stopQpc);
    endLimit = end;
    Sleep(50);
    drain();
    if (end > wav.Frames())
        wav.WriteSilence(end - wav.Frames());
    client->Stop();
    wav.Close();
    Log("stopped (%s): %.3f s, %lld packets, %lld gaps placed, %lld frames trimmed, latest packet %lld ms",
        why, double(wav.Frames()) / kRate, packets, gapsFilled, framesTrimmed, maxLateMs);

    capture->Release();
    client->Release();
    CloseHandle(packetEvent);
    if (process)
        CloseHandle(process);
    CoUninitialize();
    return 0;
}
