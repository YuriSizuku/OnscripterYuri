// C interface of ONScripter inside a host app (see EmbedHost.cpp). The game runs
// on a thread of its own; these may be called from any one other thread.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Start a game: its folder (0.txt, 00.txt, nscript.dat, arc.nsa…), where
// saves go, and the font to draw text with. Waits until the game is running.
// Null on success, else an error message to free with ons_embed_free.
char *ons_embed_start(const char *game, const char *saves, const char *font);
// A control command; returns {"result":...} or {"error":"..."} (free it).
//   pointer {"phase":"down|move|up","x":..,"y":..,"button":"left|right"}
//   key {"vk":13,"down":true}   (Windows key codes)
//   screen_text {}              → {"glyphs":[{"t","x","y","w","h","v","l"}]}
char *ons_embed_command(const char *method, const char *params);
// Latest frame (RGBA, top row first) or null; valid until the next call.
const void *ons_embed_frame(unsigned *width, unsigned *height, uint64_t *serial);
// The game is still running.
int ons_embed_live(void);
// Why the game ended when an error ended it, else null (free it).
char *ons_embed_error(void);
// Close the game (it saves as when its window closes) and wait for it, up
// to `wait_ms`; 0 if it hasn't closed by then.
int ons_embed_stop(int wait_ms);
void ons_embed_free(char *text);

#ifdef __cplusplus
}
#endif
