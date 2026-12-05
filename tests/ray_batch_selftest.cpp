// Offline checks for the swing rays cast on the game's own threads (src/game/RayBatch.h,
// bout 163): what is cast, the order questions are answered in, each answer taken once, the
// oldest dropped when the box is full, and a poster and a caster on two threads.
//
//   build\bin\ray_batch_selftest.exe

#include <atomic>
#include <cstdio>
#include <thread>

#include "game/RayBatch.h"

namespace rb = tsv::raybatch;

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

struct Hit {
    float at = 0.0f;
};

int g_blades = 0;
int g_props = 0;

// A wall at x = 5: a ray from below 5 to above it meets it.
bool Blade(const float from[3], const float to[3], uintptr_t ignore, Hit* out) {
    ++g_blades;
    if (ignore != 7 || !(from[0] < 5.0f && to[0] > 5.0f)) {
        return false;
    }
    out->at = 5.0f;
    return true;
}

// A pot at x = 2.
uintptr_t Prop(const float from[3], const float to[3], uintptr_t, Hit* out, int* type) {
    ++g_props;
    if (!(from[0] < 2.0f && to[0] > 2.0f)) {
        return 0;
    }
    out->at = 2.0f;
    *type = 41;
    return 0x1234;
}

rb::Ask Make(uint32_t id, int count) {
    rb::Ask ask;
    ask.id = id;
    ask.count = count;
    ask.ignore = 7;
    for (int i = 0; i < count && i < rb::kRays; ++i) {
        ask.from[i][0] = static_cast<float>(i);
        ask.to[i][0] = static_cast<float>(i) + 1.5f;
        ask.use[i] = true;
    }
    return ask;
}

void TestCast() {
    rb::Ask ask = Make(9, 6);  // rays 0..5 span [i, i + 1.5]
    ask.use[4] = false;        // too slow there: 4 would meet the wall at 5
    ask.props = true;
    rb::Answer<Hit> answer;
    g_blades = g_props = 0;
    rb::Cast(ask, &answer, &Blade, &Prop);
    Check("cast: the id comes back", answer.id == 9 && answer.count == 6);
    Check("cast: an unused ray is not cast", g_blades == 5 && g_props == 5);
    Check("cast: the unused ray has no hit", !answer.hit[4] && answer.prop[4] == 0);
    Check("cast: ray 5 meets nothing", !answer.hit[5]);
    Check("cast: rays 0 to 3 miss the wall", !answer.hit[0] && !answer.hit[3]);
    // Every ray is cast, also after one that meets something: Meet decides (RealHit.cpp).
    ask.use[4] = true;
    rb::Cast(ask, &answer, &Blade, &Prop);
    Check("cast: ray 4 meets the wall", answer.hit[4] && answer.blade[4].at == 5.0f);
    Check("cast: and ray 5 is still cast", g_blades == 11);
    Check("cast: the pot on rays 1", answer.prop[1] == 0x1234 && answer.propType[1] == 41 &&
                                         answer.propHit[1].at == 2.0f);
    Check("cast: no pot on ray 3", answer.prop[3] == 0 && answer.propType[3] == -1);
    ask.props = false;
    g_props = 0;
    rb::Cast(ask, &answer, &Blade, &Prop);
    Check("cast: no props unless asked", g_props == 0 && answer.prop[1] == 0);
    ask.count = rb::kRays + 10;
    rb::Cast(ask, &answer, &Blade, &Prop);
    Check("cast: never more than kRays", answer.count == rb::kRays);
}

void TestBox() {
    static rb::Box<Hit> box;
    rb::Ask got;
    Check("box: nothing waits at first", !box.Waiting() && !box.Claim(&got));
    box.Post(Make(1, 2));
    box.Post(Make(2, 3));
    Check("box: questions wait", box.Waiting());
    Check("box: the oldest first", box.Claim(&got) && got.id == 1 && got.count == 2);
    Check("box: then the next", box.Claim(&got) && got.id == 2);
    Check("box: each question once", !box.Claim(&got) && !box.Waiting());
    for (uint32_t id = 10; id < 10 + rb::kSlots + 2; ++id) {
        box.Post(Make(id, 1));
    }
    Check("box: a full box drops its oldest", box.dropped() == 2);
    Check("box: the kept start after the dropped", box.Claim(&got) && got.id == 12);
    box.Clear();
    Check("box: cleared", !box.Waiting() && !box.Claim(&got));

    rb::Answer<Hit> answer, taken;
    answer.id = 5;
    answer.count = 1;
    answer.hit[0] = true;
    box.Give(answer);
    Check("box: not another's answer", !box.Take(6, &taken));
    Check("box: its answer", box.Take(5, &taken) && taken.hit[0] && taken.count == 1);
    Check("box: each answer once", !box.Take(5, &taken));
    for (uint32_t id = 20; id < 20 + rb::kSlots + 1; ++id) {
        answer.id = id;
        box.Give(answer);
    }
    Check("box: the oldest answer goes when full", !box.Take(20, &taken));
    Check("box: the newest is kept", box.Take(20 + rb::kSlots, &taken));
    // Ids that wrap: 0xFFFFFFFF is older than 0.
    box.Clear();
    for (uint32_t id : {0xFFFFFFFDu, 0xFFFFFFFEu, 0xFFFFFFFFu, 0u, 1u}) {
        answer.id = id;
        box.Give(answer);
    }
    Check("box: wrapped ids, the oldest goes", !box.Take(0xFFFFFFFDu, &taken) &&
                                                   box.Take(1u, &taken) &&
                                                   box.Take(0xFFFFFFFFu, &taken));
}

void TestPending() {
    rb::Pending<3> pending;
    for (uint32_t id = 1; id <= rb::kSlots + 1; ++id) {
        pending.Add(id)->swing = id * 10;
    }
    Check("pending: at most kSlots", pending.count() == rb::kSlots);
    Check("pending: the oldest went", pending.at(0).id == 2 && pending.at(0).swing == 20);
    pending.Remove(1);
    Check("pending: removed in the middle", pending.count() == rb::kSlots - 1 &&
                                                pending.at(1).id == 4);
    Check("pending: a new one is empty", pending.Add(9)->count == 0);
    pending.Clear();
    Check("pending: cleared", pending.count() == 0);
}

// A poster (the camera's thread) and a caster (a thread of the game's) at once: every answer
// taken is the one for its question.
void TestThreads() {
    static rb::Box<Hit> box;
    std::atomic<bool> done{false};
    std::atomic<int> cast{0};
    std::thread caster([&] {
        static rb::Ask ask;
        static rb::Answer<Hit> answer;
        while (!done.load() || box.Waiting()) {
            while (box.Claim(&ask)) {
                rb::Cast(ask, &answer, &Blade, &Prop);
                // The id in the answer's first place too, to check the pair.
                answer.blade[0].at = static_cast<float>(ask.id);
                box.Give(answer);
                cast.fetch_add(1);
            }
            std::this_thread::yield();
        }
    });
    static rb::Answer<Hit> taken;
    int matched = 0, wrong = 0;
    for (uint32_t id = 1; id <= 2000; ++id) {
        box.Post(Make(id, 6));
        for (uint32_t back = id; back + 4 > id && back >= 1; --back) {
            if (box.Take(back, &taken)) {
                (taken.id == back && taken.blade[0].at == static_cast<float>(back) ? matched
                                                                                    : wrong)++;
            }
        }
    }
    done.store(true);
    caster.join();
    for (uint32_t back = 2000; back > 1990; --back) {
        if (box.Take(back, &taken)) {
            (taken.id == back ? matched : wrong)++;
        }
    }
    Check("threads: every taken answer is its question's", wrong == 0);
    Check("threads: answers came", matched > 0 && cast.load() > 0);
    Check("threads: nothing waits at the end", !box.Waiting());
}

}  // namespace

int main() {
    TestCast();
    TestBox();
    TestPending();
    TestThreads();
    std::printf("ray_batch_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
