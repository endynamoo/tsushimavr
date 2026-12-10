// Offline checks for the one-owner lease (src/feature/Arbiter.h): grants, renewals, priority,
// release by the holder only, and expiry so a stuck owner cannot hold for ever.
//   build\bin\arbiter_selftest.exe

#include <atomic>
#include <cstdio>
#include <thread>
#include <vector>

#include "feature/Arbiter.h"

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

enum class Who { A, B, C };
using Arb = tsv::feature::Arbiter<Who>;

void TestGrant() {
    Arb a;
    Check("free: allows anyone", a.Allows(Who::A, 0) && a.Allows(Who::B, 0));
    Check("free: no owner", !a.Owner(0).has_value());
    const Arb::Lease l = a.Ask(Who::A, 0, 0, 1000);
    Check("free: granted", l.granted() && static_cast<bool>(l));
    Check("held: owner A", a.Owner(10) == Who::A);
    Check("held: allows A", a.Allows(Who::A, 10));
    Check("held: not B", !a.Allows(Who::B, 10));
    Check("held: B at the same priority refused", !a.Ask(Who::B, 0, 10, 2000).granted());
    Check("held: still A", a.Owner(20) == Who::A);
}

void TestRenewAndExpiry() {
    Arb a;
    const Arb::Lease l = a.Ask(Who::A, 0, 0, 1000);
    const Arb::Lease r = a.Ask(Who::A, 0, 900, 1900);
    Check("renewal: same serial", r.granted() && r.serial == l.serial);
    Check("renewal: held past the first expiry", a.Owner(1500) == Who::A);
    Check("expiry: lapsed at untilMs", !a.Owner(1900).has_value());
    Check("expiry: counted", a.Lapsed() == 1);
    Check("expiry: B may ask", a.Ask(Who::B, 0, 2000, 3000).granted());
    Check("expiry: the stale lease does not free B's", !a.Release(l) && a.Owner(2100) == Who::B);
}

void TestPriority() {
    Arb a;
    const Arb::Lease low = a.Ask(Who::A, 1, 0, 1000);
    const Arb::Lease high = a.Ask(Who::B, 5, 10, 1000);
    Check("priority: higher takes over", high.granted() && a.Owner(20) == Who::B);
    Check("priority: counted", a.Preempted() == 1);
    Check("priority: A's old lease frees nothing", !a.Release(low) && a.Owner(20) == Who::B);
    Check("priority: lower refused", !a.Ask(Who::C, 4, 30, 1000).granted());
    Check("release: by owner", a.Release(Who::B) && !a.Owner(40).has_value());
    Check("release: twice does nothing", !a.Release(Who::B));
}

void TestReleaseByLease() {
    Arb a;
    const Arb::Lease l = a.Ask(Who::A, 0, 0, 1000);
    Check("release: not by another owner", !a.Release(Who::B) && a.Owner(1) == Who::A);
    Check("release: by its lease", a.Release(l) && a.Allows(Who::B, 2));
    Check("release: an ungranted lease does nothing", !a.Release(Arb::Lease{}));
}

void TestThreads() {
    Arb a;
    std::vector<std::thread> threads;
    std::atomic<int> grants{0};
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&, t] {
            for (int i = 0; i < 2000; ++i) {
                const Who w = static_cast<Who>(t % 3);
                if (a.Ask(w, 0, i, i + 5).granted()) {
                    grants.fetch_add(1);
                    a.Release(w);
                }
            }
        });
    }
    for (std::thread& th : threads) th.join();
    Check("threads: some grants, no crash", grants.load() > 0);
}

}  // namespace

int main() {
    TestGrant();
    TestRenewAndExpiry();
    TestPriority();
    TestReleaseByLease();
    TestThreads();
    std::printf("arbiter_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
