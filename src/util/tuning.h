// The numbers and start-up switches the player may change in `<rom>.settings.txt` (one `key = value` per line, `#` or `;` starts a comment).
// Every key is listed once in ZW_TUNING below (group, kind, name, default, lowest, highest, description): the struct, the parser and the
// template the program writes (Delete key / --settings-template) all come from that one table, so a key that is listed always does something
// and the file can never name a number nobody reads. A value outside its range is clamped with a warning; an unknown key is a warning; a
// missing key keeps its default (so deleting a line restores it). No SDL, no emulator: pure text in, numbers out.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#define ZW_TUNING(X) \
    X("Start-up switches (the F-keys change them while playing; the file sets them when the program starts and when it is saved)", Bool, wide, true, 0, 1, "widescreen (F3)") \
    X("", Bool, fog, true, 0, 1, "fog of war (F2)") \
    X("", Bool, hud_overlay, true, 0, 1, "status bar as a transparent overlay (F7)") \
    X("", Int, minimap_style, 3, 0, 3, "minimap: 0 original, 1 blue screens, 2 scaled picture, 3 geography (F8)") \
    X("", Bool, cave_boxes, true, 0, 1, "caves and shops in a box over the overworld (F9)") \
    X("", Bool, big_interiors, true, 0, 1, "caves and dungeons use the big picture (F6)") \
    X("", Int, view_height, 448, 176, 704, "world pixels visible below the status bar (176 = one screen tall; F4)") \
    X("", Bool, daynight, true, 0, 1, "day/night cycle and lights (F1)") \
    X("", Bool, clouds, true, 0, 1, "cloud shadows (F12)") \
    X("", Bool, water_reflections, true, 0, 1, "reflections in water (End)") \
    X("", Bool, water_waves, true, 0, 1, "waves on lakes and the sea (Page Down)") \
    X("", Bool, shadows, true, 0, 1, "neighbour screens keep running (N)") \
    X("", Int, fade_mode, 0, 0, 2, "edge of the world: 0 fades 0.25 + sea 3.5 screens, 1 fades 1, 2 no fade (B)") \
    X("", Bool, extend_world, true, 0, 1, "terrain and sea beyond the map") \
    X("", Bool, nes_limits, false, 0, 1, "the NES's own sprite limits and slowdown (Insert)") \
    X("", Bool, pad_effects, true, 0, 1, "controller rumble and light (read when the program starts)") \
    X("", Bool, fullscreen, true, 0, 1, "start in fullscreen (read when the program starts)") \
    X("", Bool, vsync, false, 0, 1, "show each frame on the display's refresh (read when the program starts; a high-refresh monitor may look smoother)") \
    X("", Bool, file_menu, true, 0, 1, "file select: pick a save file first, then play, register a name or delete (read when the program starts)") \
    X("Light and day", Int, day_frames, 36000, 600, 20000000, "frames in one whole day (36000 = 10 minutes)") \
    X("", Float, night_floor, 0.17, 0.0, 1.0, "brightness of the overworld at the darkest night") \
    X("", Float, dungeon_lit, 0.55, 0.0, 1.0, "brightness of a lit dungeon room") \
    X("", Float, dungeon_dark, 0.18, 0.0, 1.0, "brightness of a dark dungeon room") \
    X("", Float, cave_ambient, 0.50, 0.0, 1.0, "brightness of caves and shops") \
    X("", Float, sight_inner, 56.0, 0.0, 400.0, "radius (pixels) around Link that is fully lit") \
    X("", Float, sight_outer, 150.0, 0.0, 600.0, "radius (pixels) where Link's light has faded out") \
    X("", Int, lightning_min, 1500, 60, 100000, "fewest frames between two lightning bolts (they come after dark only)") \
    X("", Int, lightning_spread, 3600, 1, 100000, "random extra frames between two bolts") \
    X("Clouds", Float, cloud_edge, 11.0, 1.0, 100.0, "softness of a cloud's edge (world pixels)") \
    X("", Float, cloud_speed, 1.0, 0.0, 10.0, "cloud drift speed, 1 = normal") \
    X("", Int, cloud_shade, 20, 0, 100, "how much darker a shaded pixel gets (percent)") \
    X("Mazes (Lost Woods and Lost Hills)", Int, maze_dim, 120, 0, 255, "brightness the maze picture keeps (of 256; lower = darker)") \
    X("", Int, maze_haze, 70, 0, 255, "strength of the waving haze (of 255)") \
    X("Controller", Bool, pad_swap_ab, false, 0, 1, "swap the face buttons: south / west = B and east / north = A") \
    X("", Int, pad_dead_zone, 12000, 1000, 30000, "left stick dead zone (of 32767; 12000 = 37%)") \
    X("", Int, trigger_press, 16000, 1000, 32000, "a trigger counts as pressed past this (of 32767)") \
    X("", Int, trigger_release, 8000, 500, 31000, "...and as released below this (below the press value)") \
    X("", Int, flick_press, 24000, 2000, 32000, "right stick: a flick is a push past this (of 32767)") \
    X("", Int, flick_release, 8000, 500, 31000, "...and it can flick again once the stick is back below this") \
    X("", Int, zoom_repeat_delay, 12, 1, 120, "zoom keys held: frames before they repeat") \
    X("", Int, zoom_repeat_every, 2, 1, 30, "...then one zoom step every this many frames") \
    X("", Int, touchpad_hold, 15, 3, 120, "touchpad: frames of holding before a tap becomes the map peek") \
    X("", Int, rumble_base, 16384, 0, 65535, "rumble strength when Link loses a half heart (of 65535)") \
    X("", Int, rumble_step, 6144, 0, 20000, "...plus this for every further half heart") \
    X("", Int, rumble_ms, 150, 10, 3000, "rumble length in milliseconds") \
    X("", Int, rumble_ms_step, 40, 0, 1000, "...plus this for every further half heart") \
    X("", Int, rumble_death_ms, 600, 10, 5000, "rumble length when Link dies (full strength)") \
    X("Geography map (peek and minimap style 3)", Color, map_ground, 0xF8D8A0, 0, 0xFFFFFF, "map colour of ground") \
    X("", Color, map_gray_ground, 0x686868, 0, 0xFFFFFF, "map colour of gray ground") \
    X("", Color, map_sand, 0xF0CC50, 0, 0xFFFFFF, "map colour of sand") \
    X("", Color, map_water, 0x2038EC, 0, 0xFFFFFF, "map colour of water") \
    X("", Color, map_path, 0xC8B070, 0, 0xFFFFFF, "map colour of paths") \
    X("", Color, map_brown_wall, 0x784A14, 0, 0xFFFFFF, "map colour of brown walls and mountains") \
    X("", Color, map_green_wall, 0x4E7A38, 0, 0xFFFFFF, "map colour of green walls and mountains") \
    X("", Color, map_gray_wall, 0xA0A0A0, 0, 0xFFFFFF, "map colour of gray walls") \
    X("", Color, map_green_tree, 0x1C8C24, 0, 0xFFFFFF, "map colour of green trees") \
    X("", Color, map_brown_tree, 0x9C5A18, 0, 0xFFFFFF, "map colour of brown trees and stumps") \
    X("", Color, map_gray_tree, 0x8C8CA8, 0, 0xFFFFFF, "map colour of gray trees") \
    X("", Color, map_grave, 0x8C8C98, 0, 0xFFFFFF, "map colour of graves") \
    X("", Color, map_entrance, 0x000000, 0, 0xFFFFFF, "map colour of cave mouths and stairs") \
    X("", Float, peek_dim, 0.55, 0.0, 1.0, "how dark the game goes behind the whole-map peek") \
    X("World beyond the map", Float, fade_land_a, 0.25, 0.0, 2.5, "fade mode 0: how far land fades out past the map edge (screens)") \
    X("", Float, fade_land_b, 1.0, 0.0, 2.5, "fade mode 1: how far land fades out (screens)") \
    X("", Float, fade_sea, 3.5, 0.0, 4.0, "fade modes 0 and 1: how far the sea fades out (screens)") \
    X("", Float, seam_width, 64.0, 16.0, 1024.0, "width (pixels) of the curve where land meets the sea") \
    X("Water", Float, reflect_max, 0.42, 0.0, 1.0, "share of the scenery's reflection right under the shore") \
    X("", Int, reflect_len, 40, 0, 40, "pixels a wall's reflection reaches below the shore (40 at most)")

namespace tuning {
enum class Kind { Bool, Int, Float, Color };
struct Entry {
    const char* group;                  // heading printed before this key in the template ("" = same group as the key above)
    const char* name;
    Kind kind;
    double def, lo, hi;
    const char* desc;
};
const std::vector<Entry>& entries();
constexpr size_t kMaxText = 64 * 1024;  // a settings file longer than this is refused
}

struct Tuning {
#define ZW_TUNING_FIELD(group, kind, name, def, lo, hi, desc) \
    tuning_type_##kind name = (tuning_type_##kind)(def);
    using tuning_type_Bool = bool;
    using tuning_type_Int = int;
    using tuning_type_Float = float;
    using tuning_type_Color = uint32_t;
    ZW_TUNING(ZW_TUNING_FIELD)
#undef ZW_TUNING_FIELD
    // Reads / writes one entry by its index in tuning::entries() (the parser and the template use these).
    double get(size_t index) const;
    void set(size_t index, double value);
};

namespace tuning {
// Reads a settings text into `out` (which starts as the defaults). Never fails on a mistake in a line: the line is skipped and named in
// `warnings` (with its number); returns false only for text that is too long or holds binary bytes (nothing is changed then).
bool parse(const std::string& text, Tuning& out, std::vector<std::string>& warnings);
// The whole file with every key, its description, default and range, set to the values of `current`.
std::string templateText(const Tuning& current);
}
