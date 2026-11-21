# Copy this file next to tsushimavr.asi as "hw.trigger".
#
# Arms hardware data breakpoints (DR0-DR3) on the camera caller's transform
# object (module+0xB2E09D, observed at the post-process hook module+0xB2E309).
# Nothing is written; the log reports the RIP, module offset, thread and
# registers of every unique access site. See docs/HW-WATCH.md.
#
# rbx=caller  -> newest transform object seen at the hook
# rbx=prev    -> the object it replaced (double buffering)
# rbx=0x...   -> a literal object pointer
rbx=caller

# The buffer of camera-like matrices the object points at, and its entry +0xC0.
[rbx+0x98]:8
[rbx+0x98]+0xC0:8

# Pointer fields: watch the data each one points at (skipped if unmapped).
[rbx+0x20]:8
[rbx+0x26]:8

# Re-evaluate the expressions every 500 ms and re-arm when a pointer moves.
# follow=1
