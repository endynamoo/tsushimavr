#pragma once

#include <string>

namespace tsv::guard {

// Watches three trigger files next to the module (polled every 100 ms):
//
//   guard.trigger  one hex address. Arms PAGE_GUARD on the containing 4 KB page
//                  and logs the first faulting RIP, access type and registers.
//
//   hw.trigger     hardware data breakpoints (DR0-DR3) on up to four addresses,
//                  armed on every thread (including threads created later) and
//                  logged with the full register set at the first unique
//                  access sites. The file holds one item per line; '#' starts a
//                  comment, 'key=value' sets an option:
//
//                    rbx=caller        transform object from the camera hook
//                    rbx=prev          the previous object (double buffering)
//                    rbx=0x1F4A2B3C400 a literal transform object
//                    follow=1          re-arm when a pointer moves (default 0)
//                    [rbx+0x98]        qword at rbx+0x98 used as the address
//                    [rbx+0x98]+0xC0   dereference plus offset
//                    rbx+0x20          the field itself (no brackets)
//                    0x203C90E81A0     a plain address
//                    ...:N             watch N bytes (1..32, default 8)
//
//                  Every address is validated with VirtualQuery first; entries
//                  that are unmapped, unreadable or overlapping are skipped and
//                  logged. Nothing is ever written.
//
//   hw.stop        any content disarms the hardware watch and clears DR0-DR7.
//
// See docs/HW-WATCH.md for the log format and the live-test procedure.
void Start(const std::wstring& moduleDir);
void Stop();

}  // namespace tsv::guard
