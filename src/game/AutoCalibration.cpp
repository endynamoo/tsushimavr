#include "game/AutoCalibration.h"
#include "core/SwitchFiles.h"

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
#include "game/CalibrationWrite.h"
#include "game/CameraProbe.h"
#include "xr/HeadTracking.h"

namespace tsv::autocal {
namespace {

std::wstring g_dir;
std::atomic<bool> g_running{false};
std::thread g_thread;
std::atomic<const char*> g_requested{nullptr};  // RequestNow's why, until the thread takes it

bool Exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Seconds since the file was last written; a large number if that cannot be read.
float FileAgeSeconds(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) {
        return 1.0e9f;
    }
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    const auto ticks = [](const FILETIME& t) {
        return (static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    const unsigned long long a = ticks(now), b = ticks(data.ftLastWriteTime);
    return a > b ? static_cast<float>(static_cast<double>(a - b) / 1.0e7) : 0.0f;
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
        s.grip[hand] = xr::GripValue(hand);  // a finger resting on it is not a squeeze
    }
    s.halfIpdM = xr::HalfIpdMetres();
    s.floorM = xr::FloorHeightMetres();
    return s;
}

// Writes what one calibration derived (CalibrationWrite.h, shared with the launcher).
void Finish(const Session& session, const JinBody& jin) {
    const Outcome o = Derive(session.Result(), jin, session.ChaseKnown(), session.ChaseResult());
    WriteCalibration(g_dir, o, jin, [](const char* line) { Log("%s", line); });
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
    bool wasPlay = false;
    // On the first start only (2026-12-12): the prompt, unless no_calibration_prompt.txt, the
    // launcher already did it in the headset before the game started (its marker, fresh), or a
    // calibration succeeded on an earlier start (calibration.ini). Later: the VR main menu's
    // Recalibrate (RequestNow).
    {
        const std::wstring markerPath = g_dir + prompt::kMarkerFile;
        const bool promptOff = switches::SwitchOn(g_dir, L"no_calibration_prompt.txt");
        const bool marker = Exists(markerPath);
        const float age = marker ? FileAgeSeconds(markerPath) : -1.0f;
        const bool calibrated =
            prompt::CalibratedBefore(ReadFileText(g_dir + prompt::kDoneFile));
        if (marker) {
            DeleteFileW(markerPath.c_str());  // for this start only
        }
        const prompt::Start start = prompt::InGameStart(promptOff, marker, age, calibrated);
        switch (start) {
            case prompt::Start::Prompt:
                prompted.Request();
                Log("calibrate: start: %s: the prompt waits for the game in play (%.0f s in play "
                    "first)%s", prompt::StartName(start), prompt::kSettleS,
                    marker ? "; the launcher's marker was stale" : "");
                break;
            case prompt::Start::DoneBeforeGame:
                Log("calibrate: start: %s (%.0f s ago): no prompt in the game",
                    prompt::StartName(start), age);
                break;
            default:
                Log("calibrate: start: %s; the VR main menu's Recalibrate asks again",
                    prompt::StartName(start));
                break;
        }
        Log("calibrate: tuning: hold %.1f s (gesture %.1f s), drift head %.0f cm hands %.0f cm, "
            "wobble %.1f s, grip squeezed at %.2f, level %.0f cm, pitch %.0f deg",
            kHoldAskedS, kHoldGestureS, 100.0f * kStillHeadM, 100.0f * kStillHandM, kWobbleS,
            kGripFirm, 100.0f * kLevelM, std::asin(kPitchSin) * 57.2958f);
    }
    while (g_running.load(std::memory_order_relaxed)) {
        const std::wstring askedPath = g_dir + L"calibrate_now.txt";
        const bool fileAsked = Exists(askedPath);
        const bool gesture = switches::SwitchOn(g_dir, L"auto_calibrate.txt");
        if (fileAsked != wasAsked) {
            Log("calibrate: %s", fileAsked ? "asked (calibrate_now.txt): the prompt shows in play"
                                           : "no longer asked");
            if (fileAsked) {
                prompted.Request();  // the launcher's "Calibrate my body" shows it too
            }
            wasAsked = fileAsked;
        }
        if (const char* why = g_requested.exchange(nullptr)) {
            prompted.Request();
            Log("calibrate: asked (%s): the prompt shows once the game is in play", why);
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
        // While the prompt is up, and the game in play (never in a menu or a load), the T is
        // taken as asked (kHoldAskedS). A file alone waits for it.
        const bool inPlay = xr::GameInPlay();
        if (inPlay != wasPlay && prompted.phase() != prompt::Phase::Off) {
            Log("calibrate: the game is %s", inPlay ? "in play" : "not in play (a menu or a load)");
        }
        wasPlay = inPlay;
        const bool asked = prompted.Active() && inPlay;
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
            case Event::Paused:
                Log("calibrate: paused at %.1f of %.1f s (%s): it goes on when back in the pose "
                    "within %.1f s", session.Held(), asked ? kHoldAskedS : kHoldGestureS,
                    WhyName(session.LastWhy()), kWobbleS);
                break;
            case Event::Resumed:
                Log("calibrate: resumed at %.1f s", session.Held());
                break;
            case Event::Broken:
                Log("calibrate: let go before the end at %.1f s (%s)", session.Held(),
                    asked || gesture ? WhyName(session.LastWhy()) : "no longer asked");
                break;
            case Event::Finished:
                if (now.live) {
                    jin = now;
                }
                Log("calibrate: held %.1f s: done", session.Held());
                Finish(session, jin);
                Log("calibrate: done once: %ls remembers it; later starts use it with no prompt "
                    "(the VR main menu's Recalibrate asks again)", prompt::kDoneFile);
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
        in.inPlay = inPlay;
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
                Log("calibrate: prompt shown: stand up straight, arms out in a T, hands open, look "
                    "ahead (B or %.0f s without a T skips it)", prompt::kTimeoutS);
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

void RequestNow(const char* why) {
    g_requested.store(why ? why : "asked", std::memory_order_relaxed);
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
