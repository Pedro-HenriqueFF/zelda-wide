// Input movies: what a player pressed, frame by frame, plus the few settings that change what the game or the picture does, and the state the
// run started from. The game is deterministic, so the same movie on the same ROM gives the same game and picture on any machine: the replay
// (replay.h) prints a hash of both for every frame, which is how a change to the program is checked against the real game without the ROM
// leaving the player's PC. No SDL here; the format is little-endian and every field is checked on loading.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Movie {
    static constexpr uint32_t kMagic = 0x314D575A;            // "ZWM1"
    static constexpr uint8_t kVersion = 3;                  // 2: adds the settings text; 3: recorded with the save-file-first file select (older files are still read; replay.cpp plays them with the game's own file select)
    uint8_t version = kVersion;                               // of the file it was read from (a new recording has the current one)
    enum Flag : uint8_t { kNoWide = 1, kNoFog = 2 };          // the command line options of the recorded run
    enum EventKind : uint8_t { kEvCommand = 1, kEvAspect = 2, kEvWindow = 3 };   // command: before the frame runs (value = Session::Command); aspect: from this frame's picture on (value = 1000 x width / height); window: the window's height in pixels (only used to draw the overlay in picture dumps; it does not change any hash)
    struct Event { uint32_t frame = 0; uint8_t kind = 0; int32_t value = 0; };

    uint64_t romHash = 0;                                     // romHash(PRG) of the ROM it was recorded on
    uint16_t spinThreads = 1;                                 // thread count of the recording machine: the neighbour screens' spin-up speed depends on it
    uint8_t flags = 0;
    std::vector<uint8_t> save;                                // battery RAM at the start (the .sav), empty = a fresh game
    std::vector<uint8_t> fog;                                 // the .fog file at the start, empty = none
    std::vector<uint8_t> beyond;                              // the .beyond.txt at the start, empty = the built-in rooms
    std::vector<uint8_t> settings;                            // the <rom>.settings.txt at the start, empty = the defaults
    std::vector<uint8_t> buttons;                             // one byte (BTN_* bits) per frame
    std::vector<Event> events;                                // sorted by frame

    uint32_t frames() const { return (uint32_t)buttons.size(); }
    std::vector<uint8_t> toBytes() const;
    static bool fromBytes(const std::vector<uint8_t>& bytes, Movie& out, std::string& error);
    bool saveFile(const std::string& path) const;
    static bool loadFile(const std::string& path, Movie& out, std::string& error);

    // Recording: call command() for a hotkey (before the frame it takes effect on), then frame() once per real frame.
    void recordCommand(uint8_t cmd) { events.push_back({frames(), kEvCommand, cmd}); }
    void recordFrame(uint8_t input, int aspectMilli, int windowHeight = 0);

    static uint64_t fnv(const void* data, size_t n, uint64_t h = 1469598103934665603ull);
    static uint64_t romHashOf(const std::vector<uint8_t>& prg) { return fnv(prg.data(), prg.size()); }
};
