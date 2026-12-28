#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The campaign in play (Campaign.h, docs/MACRO-LOOP.md 1.1, 9 WP7): the chapter reached, worked out from
// the territory book as it changes, kept beside each of the book's files (<slot>.campaign), told on the
// War page and given to the smith as his gear cap's source. The caps are a proposal the owner has not
// approved (kCapsApproved): the cap given is 120 in every chapter, as before. No switch of its own: it
// follows the book (liberation.txt) and changes nothing but its line and its file.
namespace tsv::campaign {

// The control thread, twice a second: what it joins (once) and the log's lines.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view, the game's thread, after the territory book's loop.
void NoteImage(bool gameplay, bool menu);

// The progress reached (Campaign.h Chapter), as of the last look at the book. Any thread.
struct Progress;
Progress Reached();

// The feature table's row (src/feature/Features.cpp).
feature::Feature& TableRow();

}  // namespace tsv::campaign
