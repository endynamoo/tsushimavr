// Offline checks for the view in the game's own moves (src/game/MoveView.h).
//
//   build\bin\move_view_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/CameraMath.h"
#include "game/MoveView.h"

using namespace tsv;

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

float Distance(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                     (a[2] - b[2]) * (a[2] - b[2]));
}

constexpr float kDt = 1.0f / 120.0f;  // a game image at 120 fps

// Jin standing at `x`, his head `forward` cm ahead of his root and 166 cm up.
struct Jin {
    float root[3] = {0.0f, 0.0f, 0.0f};
    float forward = 7.0f;
    void Head(float out[3]) const {
        out[0] = root[0] + forward;
        out[1] = root[1];
        out[2] = root[2] + 166.0f;
    }
};

}  // namespace

int main() {
    // Outside a move it is HeadAnchor, image for image: walking and bob as before.
    {
        moveview::MoveAnchor anchor;
        cameramath::HeadAnchor plain;
        Jin jin;
        float worst = 0.0f;
        for (int i = 0; i < 600; ++i) {
            jin.root[0] += 400.0f * kDt;
            jin.forward = 7.0f + 4.0f * std::sin(static_cast<float>(i) * 0.2f);
            float head[3], a[3], b[3];
            jin.Head(head);
            anchor.Update(jin.root, jin.root, head, kDt, false, true, a);
            plain.Update(jin.root, jin.root, head, kDt, b);
            worst = std::fmax(worst, Distance(a, b));
        }
        Near("outside a move: the same as HeadAnchor", worst, 0.0f, 1.0e-4f);
        moveview::Stats stats;
        Check("outside a move: nothing to log", !anchor.Finished(false, &stats));
    }

    // Bout 19: the game's animation carries his head 340 cm in a second while his root
    // stays (the worst case for the smoothing). In the move the view is on his head.
    {
        moveview::MoveAnchor anchor;
        Jin jin;
        float head[3], out[3];
        for (int i = 0; i < 120; ++i) {  // standing, settled
            jin.Head(head);
            anchor.Update(jin.root, jin.root, head, kDt, false, true, out);
        }
        float worstAfterIn = 0.0f, biggestStep = 0.0f, last[3] = {out[0], out[1], out[2]};
        for (int i = 0; i < 120; ++i) {  // the move
            jin.forward += 340.0f * kDt;
            jin.Head(head);
            anchor.Update(jin.root, jin.root, head, kDt, true, true, out);
            if (static_cast<float>(i + 1) * kDt > moveview::MoveAnchor::kIn + 1.0e-4f) {
                worstAfterIn = std::fmax(worstAfterIn, Distance(out, head));
            }
            biggestStep = std::fmax(biggestStep, Distance(out, last));
            for (int k = 0; k < 3; ++k) last[k] = out[k];
        }
        Near("a lunge: on his head once in", worstAfterIn, 0.0f, 1.0e-3f);
        Near("a lunge: fully in", anchor.share(), 1.0f);
        // His head moves 2.8 cm an image; going in may add a little, never a jump.
        Check("a lunge: no jump going in", biggestStep < 340.0f * kDt * 2.5f);
        moveview::Stats stats;
        Check("a lunge: no log while it runs", !anchor.Finished(true, &stats));

        // END: the next image is where his head is, the smoothing goes on from there.
        float endStep = 0.0f, maxFromHead = 0.0f;
        int images = 0;
        bool logged = false;
        for (int i = 0; i < 120 && !logged; ++i) {
            jin.Head(head);  // he stands where the move left him
            anchor.Update(jin.root, jin.root, head, kDt, false, true, out);
            if (i == 0) {
                endStep = Distance(out, last);
            }
            maxFromHead = std::fmax(maxFromHead, Distance(out, head));
            ++images;
            logged = anchor.Finished(false, &stats);
        }
        Near("after END: no jump", endStep, 0.0f, 1.0e-3f);
        Near("after END: still on his head when he stands", maxFromHead, 0.0f, 1.0e-3f);
        Check("after END: logged once the blend back is over", logged);
        Check("after END: about kOut of blend back",
              std::fabs(static_cast<float>(images) * kDt - moveview::MoveAnchor::kOut) <
                  2.0f * kDt);
        Check("after END: logged once only", !anchor.Finished(false, &stats));
        Check("the log: the old smoothing lagged by most of a metre", stats.oldLag > 60.0f);
        Check("the log: the view did not (only going in)", stats.lag < 340.0f * kDt * 8.0f);
        Near("the log: his root was his pose's", stats.rootGap, 0.0f);
        Check("the log: every image counted", stats.images == 120 + images);
        Check("the log: none lost", stats.lost == 0);
    }

    // The game moves his root (a dash, the finisher's pull): no lag either way, and his
    // newest root ahead of his pose's is counted.
    {
        moveview::MoveAnchor anchor;
        Jin jin;
        float head[3], out[3];
        jin.Head(head);
        anchor.Update(jin.root, jin.root, head, kDt, true, true, out);
        float worst = 0.0f;
        for (int i = 0; i < 60; ++i) {
            const float pose[3] = {jin.root[0], jin.root[1], jin.root[2]};
            jin.Head(head);  // the pose: one image older than his root
            jin.root[0] += 500.0f * kDt;
            anchor.Update(jin.root, pose, head, kDt, true, true, out);
            const float expected[3] = {jin.root[0] + jin.forward, 0.0f, 166.0f};
            worst = std::fmax(worst, Distance(out, expected));
        }
        Near("a dash: on his newest root plus his head", worst, 0.0f, 1.0e-3f);
        moveview::Stats stats;
        for (int i = 0; i < 100 && !anchor.Finished(false, &stats); ++i) {
            jin.Head(head);
            anchor.Update(jin.root, jin.root, head, kDt, false, true, out);
        }
        Near("a dash: his root ahead of the pose by an image", stats.rootGap, 500.0f * kDt,
             1.0e-2f);
    }

    // The switch off: the smoothing as before, in moves too, and the log says the same.
    {
        moveview::MoveAnchor anchor;
        cameramath::HeadAnchor plain;
        Jin jin;
        float head[3], a[3], b[3], worst = 0.0f;
        for (int i = 0; i < 240; ++i) {
            const bool moving = i >= 60 && i < 180;
            if (moving) {
                jin.forward += 300.0f * kDt;
            }
            jin.Head(head);
            anchor.Update(jin.root, jin.root, head, kDt, moving, false, a);
            plain.Update(jin.root, jin.root, head, kDt, b);
            worst = std::fmax(worst, Distance(a, b));
        }
        Near("switched off: HeadAnchor in a move too", worst, 0.0f, 1.0e-4f);
        moveview::Stats stats;
        Check("switched off: the move is still logged", anchor.Finished(false, &stats));
        Near("switched off: its lag is the old one", stats.lag, stats.oldLag, 1.0e-3f);
        Check("switched off: and large", stats.lag > 40.0f);
    }

    // Jin cannot be read for a few images in a move: counted, and the move logged once.
    {
        moveview::MoveAnchor anchor;
        Jin jin;
        float head[3], out[3];
        for (int i = 0; i < 30; ++i) {
            jin.forward += 100.0f * kDt;
            jin.Head(head);
            if (i >= 10 && i < 14) {
                anchor.Lost(true);
            } else {
                anchor.Update(jin.root, jin.root, head, kDt, true, true, out);
            }
        }
        Near("lost: back on his head at once", Distance(out, head), 0.0f, 1.0e-3f);
        moveview::Stats stats;
        int logs = 0;
        for (int i = 0; i < 100; ++i) {
            jin.Head(head);
            anchor.Update(jin.root, jin.root, head, kDt, false, true, out);
            logs += anchor.Finished(false, &stats) ? 1 : 0;
        }
        Check("lost: one log", logs == 1);
        Check("lost: four images without Jin", stats.lost == 4);
    }

    // A gap (menu, load) starts again on his head.
    {
        moveview::MoveAnchor anchor;
        Jin jin;
        float head[3], out[3];
        jin.Head(head);
        anchor.Update(jin.root, jin.root, head, kDt, false, true, out);
        jin.forward = 40.0f;
        jin.Head(head);
        anchor.Update(jin.root, jin.root, head, 2.0f, false, true, out);
        Near("a gap: on his head", Distance(out, head), 0.0f, 1.0e-3f);
    }

    std::printf("moveview: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
