// Widescreen::applyTuning: the player's settings file (util/tuning.h) reaches the compositor here, and only here.
#include "wide/widescreen.h"
#include <algorithm>

void Widescreen::applyTuning(const Tuning& t, bool switches) {
    tune = t;
    dayClock.dayFrames = t.day_frames; dayClock.boltMin = t.lightning_min; dayClock.boltSpread = t.lightning_spread;
    const uint32_t colors[geomap::kKinds] = {t.map_ground, t.map_gray_ground, t.map_sand, t.map_water, t.map_path, t.map_brown_wall, t.map_green_wall, t.map_gray_wall,
                                             t.map_green_tree, t.map_brown_tree, t.map_gray_tree, t.map_grave, t.map_entrance};
    for (int k = 0; k < geomap::kKinds; k++) geomap::gKindColors[k] = 0xFF000000u | colors[k];
    beyond::gFadeModes[0] = {t.fade_land_a, t.fade_sea}; beyond::gFadeModes[1] = {t.fade_land_b, t.fade_sea}; beyond::gSeamWidth = t.seam_width;
    clouds.setLook(t.cloud_edge, t.cloud_speed);
    clouds.maxDark = std::clamp(256 * t.cloud_shade / 100, 0, 256);
    if (!switches) return;
    enabled = t.wide; fog = t.fog; hudOverlay = t.hud_overlay; minimapStyle = t.minimap_style; caveBox = t.cave_boxes;
    interiorsBig = t.big_interiors; viewHeight = std::clamp(t.view_height, MIN_VIEW_HEIGHT, MAX_VIEW_HEIGHT); lighting = t.daynight;
    cloudShadow = t.clouds; waterReflections = t.water_reflections; waterWaves = t.water_waves; fadeMode = t.fade_mode;
    extendWorld = t.extend_world; nesLimits = t.nes_limits; fileMenu = t.file_menu;
}
