// ONScripter inside a host app (see ons_embed.h): the game runs on a thread of its
// own, drawing into memory (ons_embed_present hands each frame over); touches and
// keys reach it as SDL events; the text window's characters are kept for the
// host to read (screen_text). A game's exit() comes back here as an
// exception, so the app goes on and the next game starts clean.
#include "ons_embed.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#include <atomic>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ONScripter.h"
#include "sjis2utf16.h"

// What ONScripter's own main() defines.
Coding2UTF16 *coding2utf16 = nullptr;
std::string g_stdoutpath;
std::string g_stderrpath;
// The game running now (the built-in layer effects ask it things).
ONScripter *ons_embed_current = nullptr;

namespace {

struct Exit {
    int code;
};

struct Glyph {
    std::string text;
    int x, y, w, h;
};

std::mutex lock;
std::condition_variable changed;
std::thread runner;
bool running = false;   // the game's thread is going
bool started = false;   // init went through
std::string start_error;
std::string end_error;
std::string last_error; // the game's latest error message
std::string log_path;

// The frame, as the game last presented it.
std::vector<unsigned char> frame;
unsigned frame_width = 0, frame_height = 0;
uint64_t frame_serial = 0;
std::vector<unsigned char> handed; // what ons_embed_frame returned

// The text window: its characters, and whether it shows.
std::vector<Glyph> glyphs;
bool text_shown = false;

std::atomic<int> mouse_x{0}, mouse_y{0};
std::atomic<Uint32> mouse_buttons{0};

char *copy(const std::string &text) {
    char *out = static_cast<char *>(std::malloc(text.size() + 1));
    std::memcpy(out, text.c_str(), text.size() + 1);
    return out;
}

std::string escape(const std::string &text) {
    std::string out;
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            out += buf;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

// A field of the host's (flat, generated) JSON params: the text after
// "name": up to the next , or }, quotes taken off.
std::string field(const char *params, const char *name) {
    if (!params) return "";
    std::string key = std::string("\"") + name + "\"";
    const char *at = std::strstr(params, key.c_str());
    if (!at) return "";
    at += key.size();
    while (*at == ' ' || *at == ':') ++at;
    if (*at == '"') {
        const char *end = std::strchr(at + 1, '"');
        return end ? std::string(at + 1, end) : "";
    }
    const char *end = at;
    while (*end && *end != ',' && *end != '}') ++end;
    return std::string(at, end);
}

void push(SDL_Event &event) {
    {
        std::lock_guard<std::mutex> guard(lock);
        if (!running || !started) return;
    }
    SDL_PushEvent(&event);
}

void pointer(const char *params) {
    const std::string phase = field(params, "phase");
    const int x = std::atoi(field(params, "x").c_str());
    const int y = std::atoi(field(params, "y").c_str());
    const Uint8 button = field(params, "button") == "right" ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
    mouse_x = x;
    mouse_y = y;
    SDL_Event motion{};
    motion.type = SDL_MOUSEMOTION;
    motion.motion.x = x;
    motion.motion.y = y;
    if (phase == "down") {
        // Over the spot first (buttons light up and are picked by where
        // the pointer is), then the press.
        push(motion);
        mouse_buttons = SDL_BUTTON(button);
        SDL_Event press{};
        press.type = SDL_MOUSEBUTTONDOWN;
        press.button.button = button;
        press.button.state = SDL_PRESSED;
        press.button.clicks = 1;
        press.button.x = x;
        press.button.y = y;
        push(press);
    } else if (phase == "move") {
        motion.motion.state = mouse_buttons;
        push(motion);
    } else if (phase == "up") {
        push(motion);
        mouse_buttons = 0;
        SDL_Event release{};
        release.type = SDL_MOUSEBUTTONUP;
        release.button.button = button;
        release.button.state = SDL_RELEASED;
        release.button.clicks = 1;
        release.button.x = x;
        release.button.y = y;
        push(release);
    }
}

// Windows key codes (what the host sends) as SDL's.
SDL_Keycode keycode(int vk) {
    switch (vk) {
    case 8: return SDLK_BACKSPACE;
    case 9: return SDLK_TAB;
    case 13: return SDLK_RETURN;
    case 16: return SDLK_LSHIFT;
    case 17: return SDLK_LCTRL;
    case 27: return SDLK_ESCAPE;
    case 32: return SDLK_SPACE;
    case 33: return SDLK_PAGEUP;
    case 34: return SDLK_PAGEDOWN;
    case 37: return SDLK_LEFT;
    case 38: return SDLK_UP;
    case 39: return SDLK_RIGHT;
    case 40: return SDLK_DOWN;
    default:
        if (vk >= 'A' && vk <= 'Z') return vk - 'A' + 'a';
        if (vk >= '0' && vk <= '9') return vk;
        if (vk >= 112 && vk <= 123) return SDLK_F1 + (vk - 112);
        return SDLK_UNKNOWN;
    }
}

void key(const char *params) {
    const SDL_Keycode sym = keycode(std::atoi(field(params, "vk").c_str()));
    if (sym == SDLK_UNKNOWN) return;
    SDL_Event event{};
    event.type = field(params, "down") == "false" ? SDL_KEYUP : SDL_KEYDOWN;
    event.key.state = event.type == SDL_KEYDOWN ? SDL_PRESSED : SDL_RELEASED;
    event.key.keysym.sym = sym;
    push(event);
}

std::string screen_text() {
    std::lock_guard<std::mutex> guard(lock);
    std::string out = "{\"glyphs\":[";
    if (text_shown) {
        bool first = true;
        for (const Glyph &g : glyphs) {
            if (!first) out += ',';
            first = false;
            char box[96];
            std::snprintf(box, sizeof box, "\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"v\":false,\"l\":1", g.x, g.y, g.w, g.h);
            out += "{\"t\":\"" + escape(g.text) + "\"," + box + "}";
        }
    }
    out += "]}";
    return out;
}

// The game's whole run, on its own thread.
void play(std::string game, std::string saves, std::string font) {
    ONScripter *ons = new ONScripter();
    ons_embed_current = ons;
    if (!coding2utf16) coding2utf16 = new SJIS2UTF16();
    ons->setArchivePath(game.c_str());
    ons->setSaveDir(saves.c_str());
    ons->setFontFile(font.c_str());
    std::string error;
    bool quit_cleanly = false;
    try {
        if (ons->openScript()) throw Exit{-1};
        if (ons->init()) throw Exit{-1};
        {
            std::lock_guard<std::mutex> guard(lock);
            started = true;
        }
        changed.notify_all();
        ons->executeLabel();
        quit_cleanly = true;
    } catch (const Exit &exit) {
        quit_cleanly = exit.code == 0;
    } catch (const std::exception &e) {
        error = e.what();
    } catch (...) {
        error = "the engine failed";
    }
    if (!quit_cleanly && error.empty()) {
        std::lock_guard<std::mutex> guard(lock);
        error = last_error.empty() ? "the game stopped" : last_error;
    }
    // An error ended it without the engine's own closing: close what it
    // opened (the next game opens them again).
    if (SDL_WasInit(SDL_INIT_AUDIO)) Mix_CloseAudio();
    if (TTF_WasInit()) TTF_Quit();
    if (SDL_WasInit(0)) SDL_Quit();
    // The engine's own objects stay: after an exit() from deep in a
    // command their state is half done, and freeing them can crash.
    (void)ons;
    std::lock_guard<std::mutex> guard(lock);
    if (!started) start_error = error.empty() ? "the game couldn't start" : error;
    else end_error = error;
    running = false;
    glyphs.clear();
    text_shown = false;
    changed.notify_all();
}

} // namespace

// ---- What the engine calls (ons_embed_hooks.h) ---------------------------------

#if defined(__APPLE__) && TARGET_OS_IPHONE
// SDL's audio asks this of its video code, which isn't built (the host
// shows the frames): the phone/tablet difference doesn't matter to it here.
extern "C" SDL_bool SDL_IsIPad(void) { return SDL_FALSE; }
#endif

void ons_embed_present(SDL_Surface *surface, bool shown) {
    if (!surface) return;
    std::lock_guard<std::mutex> guard(lock);
    frame_width = surface->w;
    frame_height = surface->h;
    frame.resize(size_t(surface->w) * surface->h * 4);
    SDL_LockSurface(surface);
    for (int row = 0; row < surface->h; ++row) {
        std::memcpy(&frame[size_t(row) * surface->w * 4],
                    static_cast<unsigned char *>(surface->pixels) + size_t(row) * surface->pitch,
                    size_t(surface->w) * 4);
    }
    SDL_UnlockSurface(surface);
    ++frame_serial;
    text_shown = shown;
}

void ons_embed_text_glyph(const char *utf8, int x, int y, int w, int h) {
    if (!utf8 || !*utf8 || std::strcmp(utf8, " ") == 0 || std::strcmp(utf8, "\xe3\x80\x80") == 0) return;
    std::lock_guard<std::mutex> guard(lock);
    // Drawn again where one was (the page redrawn): this one.
    for (auto it = glyphs.begin(); it != glyphs.end();) {
        if (it->x == x && it->y == y) it = glyphs.erase(it);
        else ++it;
    }
    glyphs.push_back({utf8, x, y, w, h});
}

void ons_embed_text_clear() {
    std::lock_guard<std::mutex> guard(lock);
    glyphs.clear();
}

void ons_embed_mouse(int *x, int *y) {
    *x = mouse_x;
    *y = mouse_y;
}

void ons_embed_exit(int code) {
    throw Exit{code};
}

void ons_embed_log(bool error, const char *format, va_list ap) {
    char line[1024];
    std::vsnprintf(line, sizeof line, format, ap);
    std::string path;
    {
        std::lock_guard<std::mutex> guard(lock);
        if (error) {
            last_error = line;
            while (!last_error.empty() && (last_error.back() == '\n' || last_error.back() == ' ')) last_error.pop_back();
        }
        path = log_path;
    }
    if (!path.empty()) {
        if (FILE *file = std::fopen(path.c_str(), "a")) {
            std::fputs(error ? "error: " : "", file);
            std::fputs(line, file);
            std::fclose(file);
        }
    }
#ifndef __APPLE__
    std::fputs(line, stderr);
#else
    if (std::getenv("ONS_EMBED_STDERR")) std::fputs(line, stderr);
#endif
}

// ---- The host's side (ons_embed.h) -----------------------------------------

extern "C" char *ons_embed_start(const char *game, const char *saves, const char *font) {
    if (!game || !saves || !font) return copy("missing paths");
    std::unique_lock<std::mutex> guard(lock);
    if (running) return copy("a game is already running");
    if (runner.joinable()) {
        std::thread done = std::move(runner);
        guard.unlock();
        done.join();
        guard.lock();
        if (running) return copy("a game is already running");
    }
    running = true;
    started = false;
    start_error.clear();
    end_error.clear();
    last_error.clear();
    glyphs.clear();
    text_shown = false;
    frame.clear();
    frame_width = frame_height = 0;
    log_path = std::string(saves) + "/ons.log";
    if (FILE *file = std::fopen(log_path.c_str(), "w")) std::fclose(file);
    runner = std::thread(play, std::string(game), std::string(saves), std::string(font));
    changed.wait(guard, [] { return started || !running; });
    if (!started) {
        const std::string error = start_error;
        std::thread done = std::move(runner);
        guard.unlock();
        done.join();
        return copy(error);
    }
    return nullptr;
}

extern "C" char *ons_embed_command(const char *method, const char *params) {
    const std::string name = method ? method : "";
    if (name == "pointer") {
        pointer(params);
        return copy("{\"result\":true}");
    }
    if (name == "key") {
        key(params);
        return copy("{\"result\":true}");
    }
    if (name == "screen_text") return copy("{\"result\":" + screen_text() + "}");
    return copy("{\"error\":\"unknown method\"}");
}

extern "C" const void *ons_embed_frame(unsigned *width, unsigned *height, uint64_t *serial) {
    std::lock_guard<std::mutex> guard(lock);
    if (frame.empty()) return nullptr;
    handed = frame;
    *width = frame_width;
    *height = frame_height;
    *serial = frame_serial;
    return handed.data();
}

extern "C" int ons_embed_live(void) {
    std::lock_guard<std::mutex> guard(lock);
    return running ? 1 : 0;
}

extern "C" char *ons_embed_error(void) {
    std::lock_guard<std::mutex> guard(lock);
    return end_error.empty() ? nullptr : copy(end_error);
}

extern "C" int ons_embed_stop(int wait_ms) {
    std::unique_lock<std::mutex> guard(lock);
    if (running && started) {
        guard.unlock();
        // As when the game's window closes: it saves, then exits.
        SDL_Event quit{};
        quit.type = SDL_QUIT;
        SDL_PushEvent(&quit);
        guard.lock();
    }
    const bool closed = changed.wait_for(guard, std::chrono::milliseconds(wait_ms), [] { return !running; });
    // The thread is joined once, by whoever takes it first.
    if (closed && runner.joinable()) {
        std::thread done = std::move(runner);
        guard.unlock();
        done.join();
    }
    return closed ? 1 : 0;
}

extern "C" void ons_embed_free(char *text) {
    std::free(text);
}
