// Embedded mode: ONScripter runs inside a host app, with no window of its
// own; the host shows the frames and sends the touches (platforms/embed/EmbedHost.cpp).
// Included first in every ONScripter source when ONS_EMBED is defined.
#pragma once
#ifdef ONS_EMBED
#include <stdlib.h>
#include <cstdlib>
#include <SDL.h>

// The frame is ready (ARGB as the surface's format says); `text_shown`: the
// text window is showing.
void ons_embed_present(SDL_Surface *surface, bool text_shown);
// Characters of the text window: one drawn (UTF-8, its cell in screen
// pixels), or all gone (the window was cleared).
void ons_embed_text_glyph(const char *utf8, int x, int y, int w, int h);
void ons_embed_text_clear();
// Where the pointer is (game pixels): SDL has no mouse without video.
void ons_embed_mouse(int *x, int *y);
// The game ends (or fails): back to the host instead of ending the app.
[[noreturn]] void ons_embed_exit(int code);
#define exit(code) ons_embed_exit(code)
#endif
