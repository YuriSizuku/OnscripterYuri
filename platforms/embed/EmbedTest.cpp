// Mac test of the embedded engine (no window): play a game and act on it.
//   ons_embed_test GAME SAVES FONT action...
// Actions: wait:MS, tap:X,Y, rclick:X,Y, key:VK, shot:FILE (BMP of the
// frame), screen (the text window's characters), restart (stop, start again),
// stop.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "ons_embed.h"

static void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static void command(const char *method, const std::string &params) {
    char *reply = ons_embed_command(method, params.c_str());
    if (std::strcmp(method, "screen_text") == 0) std::printf("screen_text {} -> %s\n", reply);
    ons_embed_free(reply);
}

static void shot(const char *path) {
    unsigned w = 0, h = 0;
    uint64_t serial = 0;
    const unsigned char *rgba = static_cast<const unsigned char *>(ons_embed_frame(&w, &h, &serial));
    if (!rgba) { std::printf("shot: no frame\n"); return; }
    FILE *f = std::fopen(path, "wb");
    if (!f) return;
    const unsigned size = 54 + w * h * 4;
    unsigned char head[54] = {'B', 'M'};
    auto put = [&](int at, unsigned v, int n) { for (int i = 0; i < n; ++i) head[at + i] = (v >> (8 * i)) & 0xff; };
    put(2, size, 4); put(10, 54, 4); put(14, 40, 4); put(18, w, 4); put(22, unsigned(-int(h)), 4);
    put(26, 1, 2); put(28, 32, 2);
    std::fwrite(head, 1, 54, f);
    for (unsigned i = 0; i < w * h; ++i) {
        const unsigned char px[4] = {rgba[i * 4 + 2], rgba[i * 4 + 1], rgba[i * 4], 255};
        std::fwrite(px, 1, 4, f);
    }
    std::fclose(f);
    std::printf("shot %s %ux%u serial %llu\n", path, w, h, (unsigned long long)serial);
}

static bool start(const char *game, const char *saves, const char *font) {
    if (char *error = ons_embed_start(game, saves, font)) {
        std::printf("start failed: %s\n", error);
        ons_embed_free(error);
        return false;
    }
    std::printf("started\n");
    return true;
}

int main(int argc, char **argv) {
    if (argc < 4) { std::fprintf(stderr, "ons_embed_test GAME SAVES FONT action...\n"); return 2; }
    if (!start(argv[1], argv[2], argv[3])) return 1;
    for (int i = 4; i < argc; ++i) {
        std::string a = argv[i];
        if (!ons_embed_live()) {
            char *error = ons_embed_error();
            std::printf("game ended: %s\n", error ? error : "(no error)");
            ons_embed_free(error);
            return 1;
        }
        int x = 0, y = 0;
        if (a.rfind("wait:", 0) == 0) wait(std::atoi(a.c_str() + 5));
        else if (std::sscanf(a.c_str(), "tap:%d,%d", &x, &y) == 2 || std::sscanf(a.c_str(), "rclick:%d,%d", &x, &y) == 2) {
            const char *button = a[0] == 'r' ? "right" : "left";
            char p[128];
            std::snprintf(p, sizeof p, "{\"phase\":\"down\",\"x\":%d,\"y\":%d,\"button\":\"%s\"}", x, y, button);
            command("pointer", p);
            wait(60);
            std::snprintf(p, sizeof p, "{\"phase\":\"up\",\"x\":%d,\"y\":%d,\"button\":\"%s\"}", x, y, button);
            command("pointer", p);
        } else if (a.rfind("key:", 0) == 0) {
            command("key", "{\"vk\":" + a.substr(4) + ",\"down\":true}");
            wait(30);
            command("key", "{\"vk\":" + a.substr(4) + ",\"down\":false}");
        } else if (a.rfind("shot:", 0) == 0) shot(a.c_str() + 5);
        else if (a == "screen") command("screen_text", "{}");
        else if (a == "restart") {
            std::printf("stop -> %d\n", ons_embed_stop(5000));
            if (!start(argv[1], argv[2], argv[3])) return 1;
        } else if (a == "stop") {
            std::printf("stop -> %d\n", ons_embed_stop(5000));
            return 0;
        }
    }
    std::printf("stop -> %d\n", ons_embed_stop(5000));
    return 0;
}
