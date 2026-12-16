#pragma once

// The letters past ASCII on the mod's CPU-drawn panels (debug/DebugPanel.h WideGlyphSource): the
// jutsu's kanji, the torii, the o with its line in "onryo" and "Shurado". Drawn once each, per
// size, from the system's fonts through GDI (GetGlyphOutlineW, grey coverage): Yu Gothic UI, then
// Meiryo UI, MS Gothic, Segoe UI Symbol, Segoe UI, the first that has the letter. No font: the
// letter stays a '?'. Kept for the process's life (a few dozen letters).
namespace tsv::debugpanel::wideglyphs {

// Sets the panels' wide glyph source and the banners' faces (xr/BannerArt.h FaceSource) (once;
// any thread).
void Install();

// Draws the banners' letters at the sizes they use most (xr/BannerArt.h WarmSizes: ASCII in the
// title's and the detail's faces, the seals' kanji) on a thread of its own, once, so the XR thread
// finds them made. Logs how many and how long.
void WarmBannerLetters();

}  // namespace tsv::debugpanel::wideglyphs
