// Offline checks for the calibration prompt (src/game/CalibrationPrompt.h): its states, where
// its panel goes, the panel's corners in an eye, and its image
// (src/render/CalibrationPromptImage.h).
//
//   build\bin\calibration_prompt_selftest.exe

#include <cmath>
#include <cstdio>
#include <vector>

#include "game/CalibrationPrompt.h"
#include "render/CalibrationPromptImage.h"

using namespace tsv;
using namespace tsv::prompt;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

void Near(const char* name, float actual, float expected, float tolerance = 1.0e-3f) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.5f expected=%.5f\n", name, actual, expected);
    }
}

constexpr float kDt = 0.05f;  // the runtime's 20 updates a second

Input Play() {
    Input in;
    in.dt = kDt;
    in.inPlay = true;
    return in;
}

// Updates in play until `event` or `seconds` have passed; the time it took.
float Until(Prompt& p, Event event, float seconds, Input in = Play()) {
    float time = 0.0f;
    while (time < seconds) {
        time += in.dt;
        if (p.Update(in) == event) {
            return time;
        }
    }
    return -1.0f;
}

// A head turned `yaw` radians to the left about +Y.
void Yaw(float yaw, float q[4]) {
    q[0] = 0.0f;
    q[1] = std::sin(0.5f * yaw);
    q[2] = 0.0f;
    q[3] = std::cos(0.5f * yaw);
}

// Updates in play for `seconds`, whatever happens.
void Run(Prompt& p, float seconds, Input in = Play()) {
    for (float time = 0.0f; time < seconds; time += in.dt) {
        p.Update(in);
    }
}

}  // namespace

int main() {
    // Nothing asked: nothing shown.
    {
        Prompt p;
        Check("off: nothing", p.Update(Play()) == Event::None && !p.view().visible && !p.Active());
    }

    // Asked at the start: it waits for play, 2 s of it, then shows.
    {
        Prompt p;
        p.Request();
        Check("start: waiting", p.phase() == Phase::Waiting && !p.Active());
        Input menu = Play();
        menu.inPlay = false;
        for (int i = 0; i < 200; ++i) {
            Check("start: never in a menu", p.Update(menu) == Event::None);
        }
        Check("start: hidden in a menu", !p.view().visible);
        const float t = Until(p, Event::Show, 10.0f);
        Near("start: after kSettleS of play", t, kSettleS, kDt * 1.5f);
        Check("start: active", p.Active() && p.view().visible && !p.view().done);
        Check("start: fades in", p.view().alpha < 1.0f);
        Run(p, 1.0f);
        Near("start: in full after the fade", p.view().alpha, 1.0f);
        // Play broken by a load before kSettleS: they count again from 0.
        Prompt q;
        q.Request();
        Until(q, Event::Show, 1.5f);
        q.Update(menu);
        Near("start: a load starts the wait again", Until(q, Event::Show, 10.0f), kSettleS, kDt * 1.5f);
    }

    // The hold: the bar follows it; finishing shows "Done", which goes after 2 s.
    {
        Prompt p;
        p.Request();
        Until(p, Event::Show, 10.0f);
        Input hold = Play();
        hold.holding = true;
        hold.progress = 0.5f;
        p.Update(hold);
        Near("hold: the bar", p.view().progress, 0.5f);
        hold.progress = 1.7f;
        p.Update(hold);
        Near("hold: at most full", p.view().progress, 1.0f);
        Input let = Play();
        p.Update(let);
        Near("hold: let go, empty", p.view().progress, 0.0f);
        Input finished = hold;
        finished.finished = true;
        Check("hold: finished", p.Update(finished) == Event::Finished);
        Check("hold: done", p.view().done && p.view().visible && !p.Active());
        Near("hold: done is full", p.view().progress, 1.0f);
        const float gone = Until(p, Event::Gone, 5.0f);
        Near("done: gone after 2 s", gone, kDoneS, kDt * 1.5f);
        Check("done: then off", p.phase() == Phase::Off && !p.view().visible);
        Check("done: and quiet", p.Update(Play()) == Event::None);
    }

    // "Done" fades out at its end.
    {
        Prompt p;
        p.Request();
        Until(p, Event::Show, 10.0f);
        Run(p, 1.0f);
        Input finished = Play();
        finished.finished = true;
        p.Update(finished);
        Until(p, Event::Gone, kDoneS - kFadeS * 0.5f - kDt);
        Check("done: fading out", p.view().alpha < 0.7f && p.view().alpha > 0.0f);
    }

    // Skipped: B, or 20 s without a T.
    {
        Prompt p;
        p.Request();
        Until(p, Event::Show, 10.0f);
        Input b = Play();
        b.skip = true;
        Check("skip: B", p.Update(b) == Event::Skipped);
        Check("skip: gone at once", !p.view().visible && !p.Active() && p.phase() == Phase::Off);

        Prompt q;
        q.Request();
        Input early = Play();
        early.skip = true;
        q.Update(early);
        Check("skip: B before it shows does nothing", q.phase() == Phase::Waiting);

        Prompt r;
        r.Request();
        Until(r, Event::Show, 10.0f);
        Near("timeout: 20 s", Until(r, Event::TimedOut, 30.0f), kTimeoutS, kDt * 1.5f);
        Check("timeout: gone", !r.view().visible && r.phase() == Phase::Off);

        // The 20 s count only in play, and not while the T is held.
        Prompt s;
        s.Request();
        Until(s, Event::Show, 10.0f);
        Input menu = Play();
        menu.inPlay = false;
        for (int i = 0; i < 600; ++i) {
            Check("timeout: not in a menu", s.Update(menu) == Event::None);
        }
        Check("timeout: hidden in the menu, still asked", !s.view().visible && s.Active());
        Run(s, kTimeoutS - 1.0f);
        Input hold = Play();
        hold.holding = true;
        hold.progress = 0.3f;
        bool out = false;
        for (int i = 0; i < 100; ++i) {
            out = out || s.Update(hold) == Event::TimedOut;
        }
        Check("timeout: not while holding", !out && s.Active());
        Check("timeout: when let go after it", s.Update(Play()) == Event::TimedOut);
    }

    // Asked again (calibrate_now.txt) after it was skipped: it comes back; asking while it is
    // up changes nothing.
    {
        Prompt p;
        p.Request();
        Until(p, Event::Show, 10.0f);
        p.Request();
        Check("again: still shown", p.phase() == Phase::Shown);
        Input b = Play();
        b.skip = true;
        p.Update(b);
        p.Request();
        Check("again: asked after a skip", p.phase() == Phase::Waiting);
        Check("again: shows again", Until(p, Event::Show, 10.0f) > 0.0f);
    }

    // Long pauses do not count.
    {
        Prompt p;
        p.Request();
        Input slow = Play();
        slow.dt = 5.0f;
        Check("pause: a 5 s gap is not 2 s of play", p.Update(slow) == Event::None &&
                                                          p.phase() == Phase::Waiting);
    }

    // Where the panel goes: ahead along the level forward, a little under the eyes, upright.
    {
        const float head[3] = {0.2f, 1.6f, -0.3f};
        float q[4];
        Yaw(0.0f, q);
        Panel p = Place(head, q);
        Near("place: ahead x", p.centre[0], 0.2f);
        Near("place: below the eyes", p.centre[1], 1.6f - kBelow);
        Near("place: ahead z", p.centre[2], -0.3f - kDistance);
        Near("place: right is +x", p.right[0], kWidth * 0.5f);
        Near("place: up is +y", p.up[1], kHeight * 0.5f);
        Yaw(1.5707963f, q);  // turned to the left: ahead is -x, right is -z
        p = Place(head, q);
        Near("place: turned ahead", p.centre[0], 0.2f - kDistance);
        Near("place: turned right", p.right[2], -kWidth * 0.5f);
        // Looking down 60 degrees: still level, still ahead.
        const float pitch = -1.047f;
        const float down[4] = {std::sin(0.5f * pitch), 0.0f, 0.0f, std::cos(0.5f * pitch)};
        p = Place(head, down);
        Near("place: looking down, level", p.centre[1], 1.6f - kBelow);
        Near("place: looking down, ahead", p.centre[2], -0.3f - kDistance);
        const float straightDown[4] = {-0.7071068f, 0.0f, 0.0f, 0.7071068f};
        p = Place(head, straightDown);
        Check("place: straight down is -Z", std::isfinite(p.centre[2]) && p.centre[2] < -0.3f);
    }

    // Its corners in an eye: centred and the right size in a 90-degree view.
    {
        const float head[3] = {0.0f, 1.6f, 0.0f};
        float q[4];
        Yaw(0.0f, q);
        Panel panel = Place(head, q);
        panel.centre[1] = 1.6f;  // level with the eye, for round numbers
        Eye eye;
        eye.position[1] = 1.6f;
        float c[4][4];
        Corners(panel, eye, c);
        // Half the width 0.5 m at 1.6 m: 0.3125 of the half-view.
        Near("corners: top left x", c[0][0] / c[0][3], -kWidth * 0.5f / kDistance);
        Near("corners: top left y", c[0][1] / c[0][3], kHeight * 0.5f / kDistance);
        Near("corners: bottom right x", c[3][0] / c[3][3], kWidth * 0.5f / kDistance);
        Near("corners: bottom right y", c[3][1] / c[3][3], -kHeight * 0.5f / kDistance);
        Near("corners: w is the distance", c[0][3], kDistance);
        Near("corners: depth in range", c[0][2] / c[0][3], 0.5f);
        // An off-centre field of view moves it.
        Eye wide = eye;
        wide.tanLeft = -1.2f;
        wide.tanRight = 0.8f;
        Corners(panel, wide, c);
        Near("corners: asymmetric view", (c[0][0] + c[1][0]) * 0.5f / c[0][3], 0.2f);
        // Turned away: behind the eye, w is negative (the GPU clips it).
        Eye away = eye;
        Yaw(3.14159265f, away.orientation);
        Corners(panel, away, c);
        Check("corners: behind is clipped", c[0][3] < 0.0f && c[3][3] < 0.0f);
        // Turned 30 degrees left: the panel is to the right.
        Eye left = eye;
        Yaw(0.5235988f, left.orientation);
        Corners(panel, left, c);
        Check("corners: turned left, it is right", (c[0][0] / c[0][3] + c[1][0] / c[1][3]) * 0.5f > 0.4f);
    }

    // The image: it decodes to 512 x 512, has text in both halves, and the bar's rows are empty
    // left of "B: skip".
    {
        std::vector<uint8_t> image(static_cast<size_t>(promptimage::kWidth) * promptimage::kHeight);
        Check("image: decodes exactly", promptimage::Decode(image.data()));
        auto count = [&](int x0, int y0, int x1, int y1) {
            int n = 0;
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    n += image[static_cast<size_t>(y) * promptimage::kWidth + x] > 128 ? 1 : 0;
                }
            }
            return n;
        };
        Check("image: the size", promptimage::kWidth == kImageWidth && promptimage::kHeight == 2 * kImageHalf);
        Check("image: the prompt's text", count(300, 40, 1024, 280) > 8000);
        Check("image: the figure", count(40, 60, 260, 360) > 1200);
        Check("image: the bar's rows are clear", count(0, 424, 1024, 460) == 0);
        Check("image: done's text", count(400, 512 + 100, 1024, 512 + 340) > 8000);
        Check("image: done's bar rows are clear", count(0, 512 + 424, 1024, 512 + 460) == 0);
        // Everything inside a 48 px margin (owner, bout 137: it did not fit in its panel).
        for (int half = 0; half < 2; ++half) {
            const int top = half * 512;
            Check("image: the top margin", count(0, top, 1024, top + 48) == 0);
            Check("image: the bottom margin", count(0, top + 464, 1024, top + 512) == 0);
            Check("image: the left margin", count(0, top, 48, top + 512) == 0);
            Check("image: the right margin", count(976, top, 1024, top + 512) == 0);
        }
    }

    // Before the game (the launcher's step) and the mod's start.
    {
        Check("start: the prompt", InGameStart(false, false, -1.0f) == Start::Prompt);
        Check("start: off", InGameStart(true, true, 5.0f) == Start::Off);
        Check("start: the launcher did it", InGameStart(false, true, 30.0f) == Start::DoneBeforeGame);
        Check("start: a stale marker is not believed", InGameStart(false, true, kMarkerFreshS + 1.0f) == Start::Prompt);
        Check("start: an unreadable age is not believed", InGameStart(false, true, -1.0f) == Start::Prompt);
        Check("before: in VR", BeforeGame(false, false, false));
        Check("before: not flat", !BeforeGame(true, false, false));
        Check("before: not in safe mode", !BeforeGame(false, true, false));
        Check("before: not with the prompt off", !BeforeGame(false, false, true));

        // Once only (the owner, 2026-12-12): a calibration that succeeded is kept.
        const std::string record = "# TsushimaVR auto calibration\ntime=2026-12-12 10:00:00\nreach_scale=1.00\n";
        Check("once: a record is a calibration", CalibratedBefore(record));
        Check("once: no record, none", !CalibratedBefore(""));
        Check("once: an empty time is none", !CalibratedBefore("time=\n"));
        Check("once: a comment is none", !CalibratedBefore("# time=x\n"));
        Check("once: the done file is the record", std::wstring(kDoneFile) == L"calibration.ini");
        Check("once: calibrated before, no prompt", InGameStart(false, false, -1.0f, true) == Start::DoneOnce);
        Check("once: never calibrated, the prompt", InGameStart(false, false, -1.0f, false) == Start::Prompt);
        Check("once: the launcher's fresh marker still says so", InGameStart(false, true, 30.0f, true) == Start::DoneBeforeGame);
        Check("once: off stays off", InGameStart(true, false, -1.0f, false) == Start::Off);
        Check("once: every start has a name", StartName(Start::DoneOnce)[0] != '\0');
        Check("once: the launcher skips it after one", !BeforeGame(false, false, false, true));
        Check("once: Calibrate my body asks again", BeforeGame(false, false, false, true, true));
        Check("once: asked, even with the prompt off", BeforeGame(false, false, true, true, true));
        Check("once: asked, still not flat", !BeforeGame(true, false, false, true, true));
        Check("once: asked, still not in safe mode", !BeforeGame(false, true, false, false, true));

        // The step: answered by Done, a skip or the timeout; gives up without the panel.
        {
            Prompt p;
            BeforeGameStep step;
            p.Request();
            StepEnd end = StepEnd::Running;
            Event e = Event::None;
            float time = 0.0f;
            bool finished = false;
            while (end == StepEnd::Running && time < 200.0f) {
                Input in = Play();
                if (p.phase() == Phase::Shown && time > 5.0f && !finished) {
                    in.finished = true;
                    finished = true;
                }
                e = p.Update(in);
                end = step.Update(in.dt, p.phase(), e);
                time += in.dt;
            }
            Check("step: done answers", end == StepEnd::Answered && e == Event::Gone);
            Near("step: after Done's 2 s", time, 5.0f + kDoneS, 0.2f);
        }
        {
            Prompt p;
            BeforeGameStep step;
            p.Request();
            StepEnd end = StepEnd::Running;
            for (int i = 0; i < 10000 && end == StepEnd::Running; ++i) {
                end = step.Update(kDt, p.phase(), p.Update(Play()));
            }
            Check("step: the timeout answers (a skip)", end == StepEnd::Answered);
            Near("step: after 2 + 20 s", step.Time(), kSettleS + kTimeoutS, 0.2f);
        }
        {
            Prompt p;
            BeforeGameStep step;
            p.Request();
            Input b = Play();
            StepEnd end = StepEnd::Running;
            for (int i = 0; i < 10000 && end == StepEnd::Running; ++i) {
                b.skip = p.phase() == Phase::Shown;
                end = step.Update(kDt, p.phase(), p.Update(b));
            }
            Check("step: B answers", end == StepEnd::Answered && step.Time() < kSettleS + 0.2f);
        }
        {
            Prompt p;
            BeforeGameStep step;
            p.Request();
            Input away = Play();
            away.inPlay = false;  // the headset never in focus
            StepEnd end = StepEnd::Running;
            for (int i = 0; i < 10000 && end == StepEnd::Running; ++i) {
                end = step.Update(kDt, p.phase(), p.Update(away));
            }
            Check("step: no focus gives up", end == StepEnd::GaveUp);
            Near("step: after 40 s", step.Time(), kShowWithinS, 0.2f);
        }
        {
            // Shown, then the headset leaves focus with the T half done: the longest cap.
            Prompt p;
            BeforeGameStep step;
            p.Request();
            StepEnd end = StepEnd::Running;
            for (int i = 0; i < 10000 && end == StepEnd::Running; ++i) {
                Input in = Play();
                in.inPlay = p.phase() != Phase::Shown;
                end = step.Update(kDt, p.phase(), p.Update(in));
            }
            Check("step: at most 120 s", end == StepEnd::GaveUp);
            Near("step: the cap", step.Time(), kLongestS, 0.2f);
        }

        // The quad faces the player.
        const float head[3] = {0.0f, 1.6f, 0.0f};
        float q[4];
        Yaw(0.0f, q);
        Near("quad: ahead is -Z, no turn", QuadYaw(Place(head, q)), 0.0f);
        Yaw(1.5707963f, q);
        Near("quad: turned left", QuadYaw(Place(head, q)), 1.5707963f);
        Yaw(-2.5f, q);
        Near("quad: turned back right", QuadYaw(Place(head, q)), -2.5f);

        // The CPU's pixels: as the shader.
        std::vector<uint8_t> mask(static_cast<size_t>(promptimage::kWidth) * promptimage::kHeight);
        promptimage::Decode(mask.data());
        std::vector<unsigned char> px(static_cast<size_t>(kImageWidth) * kImageHalf * 4);
        ShadePanel(mask.data(), false, 0.5f, 1.0f, false, px.data());
        const auto at = [&](int x, int y) {
            return px.data() + (static_cast<size_t>(y) * kImageWidth + x) * 4;
        };
        Check("pixels: the corner is clear", at(0, 0)[3] < 10);
        Check("pixels: the panel is dark and nearly solid", at(512, 20)[3] > 200 && at(512, 20)[0] < 30);
        Check("pixels: the bar is filled at a quarter", at(256, 440)[1] > 150 && at(256, 440)[0] < 100);
        Check("pixels: and grey past half", at(800, 440)[1] < 80 && at(800, 440)[1] > 30);
        int white = 0;
        for (int y = 60; y < 140; ++y) {
            for (int x = 310; x < 900; ++x) white += at(x, y)[0] > 230 ? 1 : 0;
        }
        Check("pixels: the title is white", white > 4000);
        ShadePanel(mask.data(), true, 0.0f, 1.0f, true, px.data());
        int doneWhite = 0;
        for (int y = 120; y < 280; ++y) {
            for (int x = 410; x < 720; ++x) doneWhite += at(x, y)[2] > 230 ? 1 : 0;
        }
        Check("pixels: Done in the other half", doneWhite > 4000);
        ShadePanel(mask.data(), false, 0.0f, 0.5f, false, px.data());
        Check("pixels: premultiplied", at(512, 20)[3] > 100 && at(512, 20)[3] < 120 &&
                                           at(512, 20)[0] <= at(512, 20)[3]);
    }

    // Handing the headset to the game (the launcher's black after the answer).
    {
        const auto run = [](HandOver& h, HandInput in, float seconds) {
            Hand why = Hand::Keep;
            for (float t = 0.0f; t < seconds && why == Hand::Keep; t += in.dt) {
                why = h.Update(in);
            }
            return why;
        };
        HandInput base;
        base.dt = 0.05f;
        {
            HandOver h;
            Check("hand: black while the game loads", run(h, base, 20.0f) == Hand::Keep);
            HandInput in = base;
            in.starting = true;
            Check("hand: kept while its session starts", run(h, in, 5.0f) == Hand::Keep);
            in.ready = true;
            Check("hand: its first image lets go", h.Update(in) == Hand::GameShown);
        }
        {
            HandOver h;
            HandInput in = base;
            in.focused = false;  // the headset taken off before the game: not the game's doing
            Check("hand: focus lost before the game's session is kept", run(h, in, 10.0f) == Hand::Keep);
            in.starting = true;
            Check("hand: lost to the game's session", h.Update(in) == Hand::LostFocus);
        }
        {
            HandOver h;
            HandInput in = base;
            in.oneApp = true;
            Check("hand: one app, kept until the game's session", run(h, in, 10.0f) == Hand::Keep);
            in.starting = true;
            Check("hand: one app, let go before the game's session", h.Update(in) == Hand::OneAppRuntime);
        }
        {
            HandOver h;
            HandInput in = base;
            in.sessionOver = true;
            Check("hand: the runtime stopped ours", h.Update(in) == Hand::SessionEnded);
        }
        {
            HandOver h;
            HandInput in = base;
            in.gameStarted = false;
            Check("hand: no game, at once", h.Update(in) == Hand::NoGame);
        }
        {
            HandOver h;
            Check("hand: 90 s at most", run(h, base, 200.0f) == Hand::Timeout);
            Near("hand: the time", h.Time(), kHandOverMostS, 0.1f);
        }
        {
            HandOver h;
            run(h, base, 10.0f);
            HandInput in = base;
            in.starting = true;
            h.Update(in);
            in.starting = false;  // the event is read once: it stays seen
            Check("hand: the game's session, no image in 30 s", run(h, in, 60.0f) == Hand::NotReady);
            Near("hand: 30 s after it began", h.Time(), 10.0f + kReadyAfterStartingS, 0.2f);
        }
        {
            HandOver h;
            HandInput in = base;
            in.dt = 5.0f;  // a stall is not time
            for (int i = 0; i < 100; ++i) h.Update(in);
            Check("hand: a stall does not count", h.Time() == 0.0f);
        }
        Check("one app: not VDXR (bout 137: both run)", !OneAppRuntime(L"C:\\Program Files\\VirtualDesktop.Streamer\\OpenXR\\virtualdesktop-openxr.json", false));
        Check("one app: not SteamVR", !OneAppRuntime(L"C:\\Steam\\steamapps\\common\\SteamVR\\steamxr_win64.json", false));
        Check("one app: not Oculus", !OneAppRuntime(L"C:\\Program Files\\Oculus\\Support\\oculus-runtime\\oculus_openxr_64.json", false));
        Check("one app: forced", OneAppRuntime(L"", true));
        Check("hand: every reason has a name", HandName(Hand::NotReady)[0] != '\0');
    }

    std::printf("calibration prompt: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
