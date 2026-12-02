// SDL2 front-end: window, input, frame pacing, save-RAM persistence.
#include "util/perf.h"
#include "util/parallel.h"
#include "core/nes.h"
#include "wide/widescreen.h"
#include "shadow/shadow.h"
#include "app/session.h"
#include "app/movie.h"
#include "app/gamepad.h"
#include "app/pad_feedback.h"
#include "game/zelda_ram.h"
#include <SDL.h>
#include <cstdio>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>


static std::string savePathFor(const std::string& rom) {
    size_t dot = rom.find_last_of('.');
    size_t slash = rom.find_last_of("/\\");
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return rom + ".sav";
    return rom.substr(0, dot) + ".sav";
}

static void loadSave(Nes& nes, const std::string& path) {
    if (!nes.cart.hasBattery()) return;
    std::ifstream f(path, std::ios::binary);
    if (!f) return;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto& ram = nes.cart.saveRam();
    if (data.size() == ram.size()) { ram = data; std::printf("Loaded save: %s\n", path.c_str()); }
    else std::fprintf(stderr, "Ignoring save file %s (%zu bytes, expected %zu)\n", path.c_str(), data.size(), ram.size());
}

static void writeSave(Nes& nes, const std::string& path) {
    if (!nes.cart.hasBattery() || !nes.cart.saveRamDirty) return;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) { std::fprintf(stderr, "Could not write save file %s\n", path.c_str()); return; }
    auto& ram = nes.cart.saveRam();
    f.write(reinterpret_cast<const char*>(ram.data()), (std::streamsize)ram.size());
    f.flush();
    if (f) nes.cart.saveRamDirty = false;                                 // (a failed write, a full disk say, is retried next time)
    else std::fprintf(stderr, "Writing save file %s failed\n", path.c_str());
}

// The first connected controller SDL has a mapping for (a DualSense, DualShock 4, Xbox or Switch pad), or null.
static SDL_GameController* openFirstPad() {
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i)) continue;
        SDL_GameController* p = SDL_GameControllerOpen(i);
        if (!p) continue;
        const char* name = SDL_GameControllerName(p);
        const char* link = "?", *rumble = "?", *light = "?";
#if SDL_VERSION_ATLEAST(2, 0, 4)
        link = SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(p)) == SDL_JOYSTICK_POWER_WIRED ? "wired" : "wireless or battery";
#endif
#if SDL_VERSION_ATLEAST(2, 0, 18)
        rumble = SDL_GameControllerHasRumble(p) ? "yes" : "no";
#endif
#if SDL_VERSION_ATLEAST(2, 0, 14)
        light = SDL_GameControllerHasLED(p) ? "yes" : "no";
#endif
        std::printf("Controller: %s (%s; rumble: %s, light: %s)\n", name ? name : "(unnamed)", link, rumble, light);
        return p;
    }
    return nullptr;
}

static PadState readPad(SDL_GameController* pad, const PadState& before) {
    auto btn = [&](SDL_GameControllerButton x) { return SDL_GameControllerGetButton(pad, x) != 0; };
    auto axis = [&](SDL_GameControllerAxis a) { return (int)SDL_GameControllerGetAxis(pad, a); };
    PadState p;
    p.south = btn(SDL_CONTROLLER_BUTTON_A);
    p.east  = btn(SDL_CONTROLLER_BUTTON_B);
    p.west  = btn(SDL_CONTROLLER_BUTTON_X);
    p.north = btn(SDL_CONTROLLER_BUTTON_Y);
    p.back  = btn(SDL_CONTROLLER_BUTTON_BACK);
    p.start = btn(SDL_CONTROLLER_BUTTON_START);
    p.up    = btn(SDL_CONTROLLER_BUTTON_DPAD_UP);
    p.down  = btn(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    p.left  = btn(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    p.right = btn(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    p.l1 = btn(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    p.r1 = btn(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    p.l2 = triggerHeld(before.l2, axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT));
    p.r2 = triggerHeld(before.r2, axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
    p.l3 = btn(SDL_CONTROLLER_BUTTON_LEFTSTICK);
    p.r3 = btn(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
#if SDL_VERSION_ATLEAST(2, 0, 14)
    p.touchpad = btn(SDL_CONTROLLER_BUTTON_TOUCHPAD);              // (DualSense / DualShock 4; other pads report false)
#endif
    p.stickX = (int16_t)axis(SDL_CONTROLLER_AXIS_LEFTX);
    p.stickY = (int16_t)axis(SDL_CONTROLLER_AXIS_LEFTY);
    p.rightX = (int16_t)axis(SDL_CONTROLLER_AXIS_RIGHTX);
    p.rightY = (int16_t)axis(SDL_CONTROLLER_AXIS_RIGHTY);
    return p;
}

static uint8_t readInput(const PadState* pad) {
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    uint8_t b = 0;
    if (k[SDL_SCANCODE_X])                                   b |= BTN_A;
    if (k[SDL_SCANCODE_Z])                                   b |= BTN_B;
    if (k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_TAB] || k[SDL_SCANCODE_BACKSPACE]) b |= BTN_SELECT;
    if (k[SDL_SCANCODE_RETURN])                              b |= BTN_START;
    if (k[SDL_SCANCODE_UP]    || k[SDL_SCANCODE_W])          b |= BTN_UP;
    if (k[SDL_SCANCODE_DOWN]  || k[SDL_SCANCODE_S])          b |= BTN_DOWN;
    if (k[SDL_SCANCODE_LEFT]  || k[SDL_SCANCODE_A])          b |= BTN_LEFT;
    if (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D])          b |= BTN_RIGHT;

    if (pad) b |= padButtons(*pad);
    // Real pads can't press opposite directions at once; keyboards can, and Zelda doesn't like it.
    if ((b & BTN_LEFT) && (b & BTN_RIGHT)) b &= ~(BTN_LEFT | BTN_RIGHT);
    if ((b & BTN_UP) && (b & BTN_DOWN))    b &= ~(BTN_UP | BTN_DOWN);
    return b;
}

int main(int argc, char** argv) {
    std::string romPath, recordPath;
    bool optNoWide = false, optNoFog = false, optNoPadEffects = false, optVerify = false, optTrace = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--no-wide") optNoWide = true;
        else if (a == "--no-fog") optNoFog = true;
        else if (a == "--no-pad-effects") optNoPadEffects = true;
        else if (a == "--verify") optVerify = true;
        else if (a == "--trace") optTrace = true;
        else if (a == "--perf") perf::enabled = true;
        else if (a == "--record" && i + 1 < argc) recordPath = argv[++i];
        else romPath = a;
    }
    if (romPath.empty()) {
        std::fprintf(stderr, "Usage: %s [--no-wide] [--no-fog] [--no-pad-effects] [--verify] [--trace] [--perf] [--record movie.zwm] <path-to-zelda.nes>\n", argv[0]);
        return 1;
    }
    const std::string savePath = savePathFor(romPath);
    std::string fogPath = savePath.substr(0, savePath.size() - 4) + ".fog";

    static Nes nes;                                   // large; keep off the stack
    std::string err;
    if (!nes.cart.load(romPath, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    loadSave(nes, savePath);
    nes.reset();

    static Widescreen wide;
    static ShadowSet shadows;
    wide.shadows = &shadows;
    {
        std::string wideErr;
        if (!wide.init(nes, wideErr)) {
            std::fprintf(stderr, "Widescreen disabled: %s\n", wideErr.c_str());
            wide.enabled = false;
        } else {
            std::printf("Widescreen ready. F2 = fog of war, F3 = widescreen, F4 or +/- = zoom.\n");
        }
    }
    if (optNoWide) wide.enabled = false;
    if (optNoFog) wide.fog = false;
    wide.verify = optVerify;
    wide.trace = optTrace;
    Session session(nes, wide, shadows);
    Movie movie;                                       // --record: the input of this run, written at the end and every few seconds
    bool recording = !recordPath.empty();
    if (recording) {
        auto readFile = [](const std::string& path) { std::ifstream f(path, std::ios::binary); return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); };
        movie.romHash = Movie::romHashOf(nes.cart.prgData());
        movie.spinThreads = (uint16_t)std::clamp(par::maxThreads(), 1, 64);
        movie.flags = (uint8_t)((optNoWide ? Movie::kNoWide : 0) | (optNoFog ? Movie::kNoFog : 0));
        if (nes.cart.hasBattery()) movie.save = nes.cart.saveRam();
        movie.fog = readFile(fogPath);
        movie.beyond = readFile(savePath.substr(0, savePath.size() - 4) + ".beyond.txt");
        if (movie.saveFile(recordPath)) std::printf("Recording the input to %s (written every 10 s and when the window closes)\n", recordPath.c_str());
        else { std::fprintf(stderr, "Cannot write %s: not recording\n", recordPath.c_str()); recording = false; }
    }
    wide.loadFog(fogPath);
    const std::string beyondPath = savePath.substr(0, savePath.size() - 4) + ".beyond.txt";     // optional file replacing the built-in rooms below the map
    auto pollBeyond = [&]() { std::string berr; if (wide.loadBeyondFile(beyondPath, berr)) std::printf(berr.empty() ? "%s loaded (replaces the built-in layout of the rooms below the map)\n" : "%s: %s\n", beyondPath.c_str(), berr.empty() ? "" : berr.c_str()); };
    pollBeyond();

#ifdef SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE
    // A DualSense over Bluetooth only rumbles and lights up with extended input reports (USB needs nothing). The catch: other
    // programs that read the pad the old way may see odd buttons until it is switched off and on again (README, controllers).
    if (!optNoPadEffects) SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");   // crisp pixels

    SDL_Window* win = SDL_CreateWindow("Zelda Wide", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       1280, 720, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED) : nullptr;
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!win || !ren) { std::fprintf(stderr, "Window/renderer failed: %s\n", SDL_GetError()); return 1; }
    SDL_Texture* tex = nullptr;
    int texW = 0, texH = 0;
    // --perf: where does the time of a frame go on this machine? A line per second in the title and in <rom>.perf.txt (with what this machine is).
    std::FILE* perfFile = nullptr;
    if (perf::enabled) {
        perfFile = std::fopen((savePath.substr(0, savePath.size() - 4) + ".perf.txt").c_str(), "w");
        SDL_RendererInfo ri{}; SDL_GetRendererInfo(ren, &ri); SDL_version sv{}; SDL_GetVersion(&sv);
        std::FILE* o = perfFile ? perfFile : stderr;
        std::fprintf(o, "Zelda Wide performance log\nSDL %d.%d.%d, video driver %s, renderer %s (flags 0x%x: %s, %s), max texture %dx%d\n", sv.major, sv.minor, sv.patch,
                     SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?", ri.name ? ri.name : "?", (unsigned)ri.flags,
                     (ri.flags & SDL_RENDERER_ACCELERATED) ? "accelerated" : "NOT accelerated", (ri.flags & SDL_RENDERER_PRESENTVSYNC) ? "vsync" : "no vsync", ri.max_texture_width, ri.max_texture_height);
        std::fprintf(o, "threads for the per-pixel passes: %d\n", par::maxThreads());
#if defined(_MSC_VER)
        std::fprintf(o, "compiler: MSVC %d\n", (int)_MSC_VER);
#elif defined(__VERSION__)
        std::fprintf(o, "compiler: %s\n", __VERSION__);
#endif
#ifdef NDEBUG
        std::fprintf(o, "build: optimized (NDEBUG)\n");
#else
        std::fprintf(o, "build: NOT optimized (no NDEBUG: a Debug build?)\n");
#endif
        std::fprintf(o, "times are ms per frame, averaged over one second: emu = the game, render = the compositor (world includes waterA), prep = clearing the canvas, room = the game's own picture of the screen (sprites, effects), backdrop = the copy kept for the cave box, upload = canvas to the GPU + drawing, present, wait = pacing sleep, shadows = the neighbour screens running (how many are up; step = their games, draw = their sprites and reflections, light = their glow, water passes = shadow screens per frame whose monsters went through the water pass)\n");
        std::fflush(o);
    }
    Canvas canvas;
    constexpr size_t kMaxOverlays = 8;
    struct OverlayTexture { SDL_Texture* tex = nullptr; int w = 0, h = 0; bool linear = false; };
    std::vector<uint32_t> overlayScratch;
    OverlayTexture overlayTex[kMaxOverlays];
    SDL_Texture* mistTex = nullptr; int mistTexW = 0, mistTexH = 0;      // the maze's mist: one window-sized layer, stretched smoothly over everything

    SDL_GameController* pad = openFirstPad();
    SDL_GameController* padLit = nullptr;                      // the pad whose light was last set
    PadState padBefore;
    HoldRepeat zoomOutRepeat, zoomInRepeat;                    // + / - and L1 / R1 zoom steadily while held
    FlickDetector rightFlick;
    TapHold touchpad;                                          // tap = minimap style, hold = the whole map
    bool peekKeyDown = false, warnedRumble = false, warnedLed = false;
    PadFeedbackTracker feedback;
    auto toggleFullscreen = [&] {
        const bool full = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
        SDL_SetWindowFullscreen(win, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    };

    const Uint64 freq = SDL_GetPerformanceFrequency();
    const double frameSeconds = 1.0 / 60.0988;
    Uint64 next = SDL_GetPerformanceCounter();
    Uint64 fpsMark = next;
    int fpsFrames = 0;
    Uint64 lastSave = next, lastBeyond = next, lastMovie = next;
    bool running = true;

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                Session::Command cmd = Session::kCmdNone;      // (the keys that change the game or the picture are commands: a movie records them)
                switch (e.key.keysym.scancode) {
                    case SDL_SCANCODE_ESCAPE: running = false; break;
                    case SDL_SCANCODE_F5: cmd = Session::kCmdReset; break;
                    case SDL_SCANCODE_F2: cmd = Session::kCmdFog; break;
                    case SDL_SCANCODE_F6: cmd = Session::kCmdInteriorsBig; break;
                    case SDL_SCANCODE_F7: cmd = Session::kCmdHudOverlay; break;
                    case SDL_SCANCODE_F8: cmd = Session::kCmdMinimap; break;
                    case SDL_SCANCODE_F10: cmd = Session::kCmdSave; break;
                    case SDL_SCANCODE_F1: cmd = Session::kCmdLighting; break;
                    case SDL_SCANCODE_T: cmd = Session::kCmdSkipTime; break;
                    case SDL_SCANCODE_L: cmd = Session::kCmdLightning; break;
                    case SDL_SCANCODE_N: cmd = Session::kCmdShadows; break;
                    case SDL_SCANCODE_B: cmd = Session::kCmdFadeMode; break;
                    case SDL_SCANCODE_END: cmd = Session::kCmdWaterReflections; break;
                    case SDL_SCANCODE_PAGEDOWN: cmd = Session::kCmdWaterWaves; break;
                    case SDL_SCANCODE_INSERT: cmd = Session::kCmdNesLimits; break;
                    case SDL_SCANCODE_F12: cmd = Session::kCmdClouds; break;
                    case SDL_SCANCODE_F9: cmd = Session::kCmdCaveBox; break;
                    case SDL_SCANCODE_F4: cmd = Session::kCmdZoomCycle; break;
                    case SDL_SCANCODE_F3: cmd = Session::kCmdWidescreen; break;
                    case SDL_SCANCODE_Q: cmd = Session::kCmdItemPrev; break;       // (+ / - zoom while held: polled below)
                    case SDL_SCANCODE_E: cmd = Session::kCmdItemNext; break;
                    case SDL_SCANCODE_PAGEUP: if (shadows.dump("shadow_debug.txt")) std::printf("shadow_debug.txt written: %s\n", shadows.summary().c_str()); break;
                    case SDL_SCANCODE_HOME:   wide.dumpWaterDebug("water_debug.txt"); std::printf("water_debug.txt written\n"); break;
                    case SDL_SCANCODE_DELETE: { std::ofstream bl("beyond_builtin.txt"); bl << beyond::builtinText(); }
                              std::printf(wide.dumpEdges("edge_dump.txt") && wide.dumpSquares("squares.txt", "squares_sheet.bmp") ? "edge_dump.txt, squares.txt, squares_sheet.bmp and beyond_builtin.txt written\n" : "dumps: not available now\n"); break;
                    case SDL_SCANCODE_F11: toggleFullscreen(); break;
                    default: break;
                }
                if (cmd != Session::kCmdNone) { if (recording) movie.recordCommand(cmd); session.command(cmd); }
            } else if (e.type == SDL_CONTROLLERDEVICEADDED) {
                if (!pad) pad = openFirstPad();
            } else if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
                // A pad that switched off or lost its Bluetooth link (a DualSense does this) must be let go, or the next
                // connection would never be picked up; another connected pad takes over.
                if (pad && !SDL_GameControllerGetAttached(pad)) {
                    std::printf("Controller disconnected\n");
                    SDL_GameControllerClose(pad);
                    pad = openFirstPad();
                }
            }
        }

        // While Link glides across a screen border the game stays paused (the compositor draws the glide).
        // SAVE AND QUIT: SELECT while the inventory is open fades the picture to black (the game stays paused), saves, and the
        // title/file select then fades in again. SELECT is not passed to the game in the menu.
        PadState padNow;
        if (pad) padNow = readPad(pad, padBefore);
        const PadState padDown = padPressed(padBefore, padNow);
        const Uint8* keys = SDL_GetKeyboardState(nullptr);
        Session::Command cmds[8]; int nCmds = 0;                  // the front-end commands this frame (recorded in a movie like the keys)
        if (zoomOutRepeat.update(padNow.l1 || keys[SDL_SCANCODE_MINUS] || keys[SDL_SCANCODE_KP_MINUS])) cmds[nCmds++] = Session::kCmdZoomOut;
        if (zoomInRepeat.update(padNow.r1 || keys[SDL_SCANCODE_EQUALS] || keys[SDL_SCANCODE_KP_PLUS])) cmds[nCmds++] = Session::kCmdZoomIn;
        if (padDown.l2) cmds[nCmds++] = Session::kCmdItemPrev;
        if (padDown.r2) cmds[nCmds++] = Session::kCmdItemNext;
        switch (touchpad.update(padNow.touchpad)) {
            case Tap::Tap:       cmds[nCmds++] = Session::kCmdMinimap; break;
            case Tap::HoldStart: cmds[nCmds++] = Session::kCmdPeekOn; break;
            case Tap::HoldEnd:   cmds[nCmds++] = Session::kCmdPeekOff; break;
            case Tap::None:      break;
        }
        if (keys[SDL_SCANCODE_M] != peekKeyDown) { peekKeyDown = keys[SDL_SCANCODE_M]; cmds[nCmds++] = peekKeyDown ? Session::kCmdPeekOn : Session::kCmdPeekOff; }
        switch (rightFlick.update(padNow.rightX, padNow.rightY)) {
            case Flick::Up:    cmds[nCmds++] = Session::kCmdFog; break;
            case Flick::Right: cmds[nCmds++] = Session::kCmdLighting; break;
            case Flick::Down:  cmds[nCmds++] = Session::kCmdClouds; break;
            case Flick::Left:  cmds[nCmds++] = Session::kCmdWater; break;
            case Flick::None:  break;
        }
        for (int i = 0; i < nCmds; i++) { if (recording) movie.recordCommand(cmds[i]); session.command(cmds[i]); }
        if (padFullscreenChord(padBefore, padNow)) toggleFullscreen();
        padBefore = padNow;
        const uint8_t input = readInput(pad ? &padNow : nullptr);
        // The compositor decides the canvas size (it depends on the view mode and the window's shape).
        int ow = 0, oh = 0;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        const int aspect = Session::aspectMilli(oh > 0 ? (double)ow / oh : 4.0 / 3.0);
        if (recording) movie.recordFrame(input, aspect, oh);
        session.stepFrame(input);
        {   // rumble when Link is hurt, the light follows his hearts (nothing of it is recorded: it changes neither game nor picture)
            const PadFeedback fb = feedback.update(nes);
            if (pad != padLit) { padLit = pad; feedback.resendLight(); }
            if (pad && !optNoPadEffects) {
#if SDL_VERSION_ATLEAST(2, 0, 9)
                if (fb.rumble && SDL_GameControllerRumble(pad, fb.low, fb.high, (Uint32)fb.ms) != 0 && !warnedRumble) { warnedRumble = true; std::printf("Controller rumble failed: %s\n", SDL_GetError()); }
#endif
#if SDL_VERSION_ATLEAST(2, 0, 14)
                if (fb.setLed && SDL_GameControllerHasLED(pad) && SDL_GameControllerSetLED(pad, fb.r, fb.g, fb.b) != 0 && !warnedLed) { warnedLed = true; std::printf("Controller light failed: %s\n", SDL_GetError()); }
#endif
            }
        }

        session.render(aspect, canvas);
        const auto pUpload = perf::now();
        if (canvas.w != texW || canvas.h != texH || !tex) {
            texW = canvas.w; texH = canvas.h;
            if (tex) SDL_DestroyTexture(tex);
            // Crisp pixels at the normal size; gentle smoothing when zoomed out (scale is rarely a whole number).
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, texH > Ppu::H ? "1" : "0");
            tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, texW, texH);
            SDL_RenderSetLogicalSize(ren, texW, texH);
        }
        SDL_UpdateTexture(tex, nullptr, canvas.pixels.data(), texW * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, nullptr, nullptr);

        // Overlay pictures (inventory box, GAME OVER text, later the HUD): drawn in window pixels, each at the
        // largest whole-number scale that fits, so they stay crisp and don't change size with the picture zoom.
        const Overlay& ov = wide.overlay;
        if (ov.active()) {
            SDL_RenderSetLogicalSize(ren, 0, 0);
            if (ov.dim > 0.0f) {
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)(ov.dim * 255.0f));
                SDL_RenderFillRect(ren, nullptr);
            }
            for (size_t i = 0; i < ov.images.size() && i < kMaxOverlays; i++) {
                const OverlayImage& img = ov.images[i];
                if (img.w <= 0 || img.h <= 0 || img.pixels.size() < (size_t)img.w * (size_t)img.h) continue;   // (a malformed piece is skipped, never read past its end)
                OverlayTexture& ot = overlayTex[i];
                // Scale: whole numbers, except for pieces that ask for a fractional size (heightPerScale + sharpScale):
                // those are blown up by the next whole number and shrunk smoothly, which stays nearly as crisp.
                float scale;
                if (img.heightPerScale > 0 && img.sharpScale) scale = (float)oh / img.heightPerScale;
                else if (img.heightPerScale > 0)              scale = (float)(oh / img.heightPerScale);
                else scale = (float)(int)std::min(img.maxWidthFrac * ow / img.w, img.maxHeightFrac * oh / img.h);
                if (scale < 1.0f) scale = 1.0f;
                const bool sharp = img.heightPerScale > 0 && img.sharpScale && std::fabs(scale - std::round(scale)) > 0.01f;
                const int k = sharp ? (int)std::ceil(scale) : 1;
                const int tw = img.w * k, th = img.h * k;
                if (!ot.tex || ot.w != tw || ot.h != th || ot.linear != sharp) {
                    if (ot.tex) SDL_DestroyTexture(ot.tex);
                    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, sharp ? "1" : "0");
                    ot.tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, tw, th);
                    SDL_SetTextureBlendMode(ot.tex, SDL_BLENDMODE_BLEND);
                    ot.w = tw; ot.h = th; ot.linear = sharp;
                }
                if (k == 1) {
                    SDL_UpdateTexture(ot.tex, nullptr, img.pixels.data(), img.w * 4);
                } else {
                    overlayScratch.resize((size_t)tw * th);
                    for (int y = 0; y < th; y++)
                        for (int x = 0; x < tw; x++) overlayScratch[(size_t)y * tw + x] = img.pixels[(size_t)(y / k) * img.w + (x / k)];
                    SDL_UpdateTexture(ot.tex, nullptr, overlayScratch.data(), tw * 4);
                }
                SDL_Rect dst;
                dst.w = (int)std::lround(img.w * scale); dst.h = (int)std::lround(img.h * scale);
                dst.x = (int)(img.anchorX * ow - img.pivotX * dst.w);
                dst.y = (int)(img.anchorY * oh - img.pivotY * dst.h);
                SDL_RenderCopy(ren, ot.tex, nullptr, &dst);
            }
            if (ov.mistW > 0 && ov.mist.size() == (size_t)ov.mistW * ov.mistH) {
                if (!mistTex || mistTexW != ov.mistW || mistTexH != ov.mistH) {
                    if (mistTex) SDL_DestroyTexture(mistTex);
                    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
                    mistTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, ov.mistW, ov.mistH);
                    SDL_SetTextureBlendMode(mistTex, SDL_BLENDMODE_BLEND);
                    mistTexW = ov.mistW; mistTexH = ov.mistH;
                }
                SDL_UpdateTexture(mistTex, nullptr, ov.mist.data(), ov.mistW * 4);
                SDL_RenderCopy(ren, mistTex, nullptr, nullptr);                 // (over the picture and the HUD alike)
            }
            SDL_RenderSetLogicalSize(ren, texW, texH);
        }
        {   // fade to / from black around the save
            const int f = session.fadeLevel();
            if (f > 0) {
                SDL_RenderSetLogicalSize(ren, 0, 0);
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)(f * 255 / Session::kFadeFrames));
                SDL_RenderFillRect(ren, nullptr);
                SDL_RenderSetLogicalSize(ren, texW, texH);
            }
        }
        perf::add(perf::kUpload, pUpload);
        const auto pPresent = perf::now();
        SDL_RenderPresent(ren);
        perf::add(perf::kPresent, pPresent);
        const auto pWait = perf::now();

        // Frame pacing (hold ` for fast-forward).
        Uint64 now = SDL_GetPerformanceCounter();
        bool turbo = SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_GRAVE];
        if (turbo) {
            next = now;
        } else {
            next += (Uint64)(frameSeconds * (double)freq);
            if (next > now) {
                double ms = (double)(next - now) * 1000.0 / (double)freq;
                if (ms > 2.0) SDL_Delay((Uint32)(ms - 1.5));
                while (SDL_GetPerformanceCounter() < next) {}
            } else if (now - next > freq / 10) {
                next = now;                           // fell far behind; resync instead of racing to catch up
            }
        }

        perf::add(perf::kWait, pWait);
        fpsFrames++;
        if (now - fpsMark >= freq) {
            char title[96];
            const int scr = wide.currentScreen();
            if (scr >= 0) std::snprintf(title, sizeof title, "Zelda Wide - %d fps - screen column %d, row %d", fpsFrames, scr & 15, scr >> 4);
            else std::snprintf(title, sizeof title, "Zelda Wide - %d fps", fpsFrames);
            SDL_SetWindowTitle(win, title);
            if (perf::enabled) {
                const double f = fpsFrames, *t = perf::total;
                char line[600];
                std::snprintf(line, sizeof line, "%d fps | emu %.1f | render %.1f (world %.1f, waterA %.1f, waterB %.1f, clouds %.1f, light %.1f) | prep %.1f, room %.1f (water %.1f), backdrop %.1f | upload %.1f | present %.1f | wait %.1f | shadows %d up: step %.1f, draw %.1f, light %.1f, water passes %.1f | canvas %dx%d | screen %d",
                              fpsFrames, t[perf::kEmu] / f, t[perf::kRender] / f, t[perf::kWorld] / f, t[perf::kWaterA] / f, t[perf::kWaterB] / f, t[perf::kClouds] / f, t[perf::kLight] / f,
                              t[perf::kPrep] / f, t[perf::kRoom] / f, t[perf::kRoomWater] / f, t[perf::kBackdrop] / f, t[perf::kUpload] / f, t[perf::kPresent] / f, t[perf::kWait] / f, (int)shadows.games().size(), t[perf::kShadowStep] / f, t[perf::kShadowDraw] / f, t[perf::kShadowLight] / f, perf::shadowPasses / f, canvas.w, canvas.h, scr);
                SDL_SetWindowTitle(win, (std::string("Zelda Wide - ") + line).c_str());
                if (perfFile) { std::fprintf(perfFile, "%s\n", line); std::fflush(perfFile); }
                for (double& d : perf::total) d = 0;
                perf::shadowPasses = 0;
            }
            fpsFrames = 0; fpsMark = now;
        }
        if (now - lastBeyond >= freq) { pollBeyond(); lastBeyond = now; }                         // (edit the file while the game runs: it is read again within a second)
        if (recording && now - lastMovie >= 10 * freq) { if (!movie.saveFile(recordPath)) std::fprintf(stderr, "Could not write the movie %s\n", recordPath.c_str()); lastMovie = now; }
        if (now - lastSave >= 3 * freq) { writeSave(nes, savePath); wide.saveFogIfDirty(fogPath); lastSave = now; }
    }

    if (recording) {
        if (movie.saveFile(recordPath)) std::printf("Movie of %u frames written to %s\n", movie.frames(), recordPath.c_str());
        else std::fprintf(stderr, "Could not write the movie %s\n", recordPath.c_str());
    }
    writeSave(nes, savePath);
    wide.saveFogIfDirty(fogPath);
#if SDL_VERSION_ATLEAST(2, 0, 14)
    if (pad && !optNoPadEffects && SDL_GameControllerHasLED(pad)) SDL_GameControllerSetLED(pad, 0, 64, 255);   // the light back to a calm blue
#endif
    if (pad) SDL_GameControllerClose(pad);
    if (tex) SDL_DestroyTexture(tex);
    for (auto& ot : overlayTex) if (ot.tex) SDL_DestroyTexture(ot.tex);
    if (mistTex) SDL_DestroyTexture(mistTex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
