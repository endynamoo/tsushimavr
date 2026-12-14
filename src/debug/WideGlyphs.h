#pragma once

// The letters past ASCII on the mod's CPU-drawn panels (debug/DebugPanel.h WideGlyphSource): the
// jutsu's kanji, the torii, the o with its line in "onryo" and "Shurado". Drawn once each, per
// size, from the system's fonts through GDI (GetGlyphOutlineW, grey coverage): Yu Gothic UI, then
// Meiryo UI, MS Gothic, Segoe UI Symbol, Segoe UI, the first that has the letter. No font: the
// letter stays a '?'. Kept for the process's life (a few dozen letters).
namespace tsv::debugpanel::wideglyphs {

// Sets the panels' wide glyph source (once; any thread).
void Install();

}  // namespace tsv::debugpanel::wideglyphs
