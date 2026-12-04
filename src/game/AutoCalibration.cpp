#include "game/AutoCalibration.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "game/AutoCalibrate.h"
#include "game/CameraMath.h"
#include "game/CalibrationPrompt.h"
#include "game/CameraProbe.h"
#include "xr/HeadTracking.h"

namespace tsv::autocal {
namespace {

std::wstring g_dir;
std::atomic<bool> g_running{false};
std::thread g_thread;

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string ReadAll(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    return file ? std::string((std::istreambuf_iterator<char>(file)),
                              std::istreambuf_iterator<char>())
                : std::string();
}

bool WriteAll(const std::wstring& path, const std::string& text) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    return static_cast<bool>(file);
}

// One sample of the player, from the headset's newest poses. The hands unscaled: the reach
// scale of an earlier calibration must not measure itself.
Sample Take() {
    Sample s;
    cameramath::HeadSample head;
    if (xr::LatestHead(&head)) {
        s.headValid = true;
        for (int i = 0; i < 3; ++i) {
            s.head[i] = head.position[i];
        }
        for (int i = 0; i < 4; ++i) {
            s.headQ[i] = head.orientation[i];
        }
    }
    const uint64_t now = GetTickCount64();
    for (int hand = 0; hand < 2; ++hand) {
        const uint64_t tick = xr::HandPoseTickMs(hand);
        s.handValid[hand] = tick != 0 && now - tick <= 100 && xr::RawHandPose(hand, s.hand[hand]);
        s.gripHeld[hand] = xr::GripHeld(hand);
    }
    s.halfIpdM = xr::HalfIpdMetres();
    s.floorM = xr::FloorHeightMetres();
    return s;
}

std::string Now() {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char text[32];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay,
                  t.wHour, t.wMinute, t.wSecond);
    return text;
}

// Writes what one calibration derived. Each file that is there and was not written by the
// last calibration is copied aside first, so a value set by hand is never lost.
void Finish(const Session& session, const JinBody& jin) {
    const Body body = Measure(session.Result());
    const float reach = ReachScale(body, jin);
    const Chase chase = session.ChaseResult();
    const bool chaseKnown = session.ChaseKnown() && ChasePlausible(chase);
    const std::vector<Write> plan = Plan(reach, chaseKnown, chase);
    const std::wstring recordPath = g_dir + kRecordFile;
    const std::string record = ReadAll(recordPath);
    std::vector<Write> written;
    for (const Write& w : plan) {
        const std::wstring path = g_dir + w.file;
        const bool exists = Exists(path);
        const std::string current = exists ? ReadAll(path) : std::string();
        if (NeedsBackup(exists, current, LastWritten(record, w.file))) {
            const std::wstring backup = path + kBackupSuffix;
            if (!CopyFileW(path.c_str(), backup.c_str(), FALSE)) {
                Log("calibrate: could not copy %ls aside (error %lu): left as it is", w.file,
                    GetLastError());
                continue;  // never overwrite what could not be kept
            }
            Log("calibrate: %ls copied to %ls%ls first", w.file, w.file, kBackupSuffix);
        }
        if (WriteAll(path, w.text)) {
            written.push_back(w);
        } else {
            Log("calibrate: could not write %ls", w.file);
        }
    }
    const std::string when = Now();
    WriteAll(recordPath, RecordText(body, jin, reach, chaseKnown, chase, written, when.c_str()));
    if (std::isfinite(body.eyeHeightCm)) {
        Log("calibrate: eye height %.1f cm (floor), span %.1f cm (about %.0f cm tall), shoulders "
            "%.1f cm below and %.1f cm behind the eyes, eye distance %.1f mm",
            body.eyeHeightCm, body.spanCm, body.heightCm, body.dropCm, body.backCm, body.ipdMm);
    } else {
        Log("calibrate: no floor; span %.1f cm (about %.0f cm tall), shoulders %.1f cm below and "
            "%.1f cm behind the eyes, eye distance %.1f mm",
            body.spanCm, body.heightCm, body.dropCm, body.backCm, body.ipdMm);
    }
    Log("calibrate: Jin %s: shoulders %.1f cm each side, arm %.1f cm, %.1f below and %.1f behind "
        "his eyes; reach scale %.2f",
        jin.live ? "live" : "estimate", jin.shoulderHalfCm, jin.armCm, jin.dropCm, jin.backCm, reach);
    if (chaseKnown) {
        Log("calibrate: chase camera to his head %.0f forward, %.0f left, %.0f up (cm)",
            chase.forward, chase.left, chase.up);
    } else {
        Log("calibrate: Jin was not read: the head anchor's files are left as they are");
    }
    Log("calibrate: wrote %d of %d files, record in calibration.ini", static_cast<int>(written.size()),
        static_cast<int>(plan.size()));
}

void Run() {
    Session session;
    prompt::Prompt prompted;
    prompt::Panel panel;
    LARGE_INTEGER frequency{}, last{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&last);
    bool wasAsked = false;
    bool wasGesture = false;
    uint64_t lastWhyLog = 0;
    uint64_t lastB = xr::BPressTick();
    JinBody jin = DefaultJin();
    // At every start of the game: the prompt, unless no_calibration_prompt.txt.
    if (!Exists(g_dir + L"no_calibration_prompt.txt")) {
        prompted.Request();
        Log("calibrate: the prompt waits for the game in play (no_calibration_prompt.txt turns "
            "it off)");
    } else {
        Log("calibrate: no prompt at the start (no_calibration_prompt.txt)");
    }
    while (g_running.load(std::memory_order_relaxed)) {
        const std::wstring askedPath = g_dir + L"calibrate_now.txt";
        const bool fileAsked = Exists(askedPath);
        const bool gesture = Exists(g_dir + L"auto_calibrate.txt");
        if (fileAsked != wasAsked) {
            Log("calibrate: %s", fileAsked ? "asked (calibrate_now.txt): the prompt shows in play"
                                           : "no longer asked");
            if (fileAsked) {
                prompted.Request();  // the launcher's "Calibrate my body" shows it too
            }
            wasAsked = fileAsked;
        }
        if (gesture != wasGesture) {
            Log("calibrate: the T-pose gesture %s (auto_calibrate.txt)", gesture ? "ON" : "off");
            wasGesture = gesture;
        }
        LARGE_INTEGER time{};
        QueryPerformanceCounter(&time);
        const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                            static_cast<double>(frequency.QuadPart));
        last = time;
        if (!fileAsked && !gesture && !session.Holding() &&
            prompted.phase() == prompt::Phase::Off) {
            Sleep(250);
            continue;
        }
        if (!xr::Active()) {
            Sleep(250);
            continue;
        }
        // While the prompt is up, the T is taken as asked (2 s). A file alone waits for it.
        const bool asked = prompted.Active();
        const Sample sample = Take();
        Chase chase;
        JinBody now;
        const bool chaseKnown = camera::CalibrationJin(&now, &chase);
        const Event event = session.Update(sample, dt, asked, gesture, chaseKnown ? &chase : nullptr);
        switch (event) {
            case Event::Started:
                jin = now;
                xr::CueHands(0.3f, 40000000);
                Log("calibrate: holding the T-pose (%s)", asked ? "prompted" : "gesture");
                break;
            case Event::Second:
                if (now.live) {
                    jin = now;
                }
                xr::CueHands(0.3f, 20000000);
                break;
            case Event::Broken:
                Log("calibrate: let go before the end (%s)", WhyName(session.LastWhy()));
                break;
            case Event::Finished:
                if (now.live) {
                    jin = now;
                }
                Finish(session, jin);
                if (Exists(askedPath) && !DeleteFileW(askedPath.c_str())) {
                    Log("calibrate: could not remove calibrate_now.txt (error %lu)", GetLastError());
                }
                // Upright and looking ahead: the best moment to recenter, so crouching and
                // leaning are measured from this height.
                xr::RequestRecenter();
                xr::CueHands(1.0f, 300000000);
                break;
            default:
                break;
        }
        // The prompt: B (pressed since the last look) skips it while it asks for the T.
        const uint64_t b = xr::BPressTick();
        prompt::Input in;
        in.dt = dt;
        in.inPlay = xr::GameInPlay();
        in.skip = b != lastB;
        lastB = b;
        in.holding = session.Holding();
        in.progress = session.Held() / kHoldAskedS;
        in.finished = event == Event::Finished && asked;
        const prompt::Event shown = prompted.Update(in);
        switch (shown) {
            case prompt::Event::Show: {
                cameramath::HeadSample head;
                if (xr::LatestHead(&head)) {
                    panel = prompt::Place(head.position, head.orientation);
                }
                xr::CueHands(0.5f, 120000000);
                Log("calibrate: prompt shown: stand up straight, arms out in a T, look ahead "
                    "(B or %.0f s without a T skips it)", prompt::kTimeoutS);
                break;
            }
            case prompt::Event::Skipped:
            case prompt::Event::TimedOut:
                Log("calibrate: prompt %s: the last calibration (or the defaults) stays",
                    prompt::EventName(shown));
                if (Exists(askedPath)) {
                    DeleteFileW(askedPath.c_str());  // the request is answered either way
                }
                break;
            case prompt::Event::Finished:
            case prompt::Event::Gone:
                Log("calibrate: prompt %s", prompt::EventName(shown));
                break;
            default:
                break;
        }
        xr::SetCalibrationPrompt(prompted.view(), panel);
        if (asked && !session.Holding()) {
            const uint64_t tick = GetTickCount64();
            if (tick - lastWhyLog >= 5000) {
                lastWhyLog = tick;
                Log("calibrate: waiting for the T-pose: %s", WhyName(session.LastWhy()));
            }
        }
        Sleep(50);
    }
}

}  // namespace

void Start(const std::wstring& moduleDir) {
    if (g_running.exchange(true)) {
        return;
    }
    g_dir = moduleDir;
    g_thread = std::thread(Run);
}

void Stop() {
    if (!g_running.exchange(false)) {
        return;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

}  // namespace tsv::autocal
