// Widescreen integration tests: the HUD overlay (status bar pieces) and the minimap.
// Sections run in numeric order (see test_wide.cpp) on one shared Ctx: later sections rely on state (fog discovered,
// palettes, RAM) left by earlier ones, so do not reorder them.
#include <memory>
#include "../common/test_wide_common.h"
#include <vector>
#include <cstring>
#include <chrono>
#include <sstream>
#include <fstream>
#include <filesystem>

void section12(Ctx& t) {
    SECTION_BINDINGS
    // 12. The status bar as a transparent overlay (default): the world fills the whole canvas, the four pieces of the
    //     bar are separate overlay pictures placed in the corners.
    {
        auto h_h = std::make_unique<Widescreen>(); Widescreen& h = *h_h; h.init(*nes, err); h.minimapStyle = 2; h.unfogAnim = false; h.cloudShadow = false; h.lighting = false; h.viewHeight = 176;
        CHECK(h.hudOverlay);                                  // on by default
        // a status bar with a single white pixel at (180, 45) [life piece], everything else black
        for (int i = 0; i < Ppu::W * 64; i++) nes->ppu.framebuffer[i] = 0xFF000000;
        nes->ppu.framebuffer[45 * 256 + 180] = 0xFFFFFFFF;
        setState(5, 0x23); nes->ram[0x70] = 120;
        frames(h, 2, aspect);
        CHECK_EQ(c.w, 512); CHECK_EQ(c.h, 176);               // no status bar band: just the world view (176 rows)
        // the game's own screen sits at x=128, row 3 (camera centre = room origin + (128, 85), view 176 high)
        CHECK_EQ(px(128 + 10, 3 + 5), 0xFF123456);
        CHECK(isFog(px(5, 100)));
        CHECK_EQ(h.overlay.images.size(), (size_t)4);
        CHECK_EQ(h.overlay.dim, 0.0f);
        const OverlayImage& life = h.overlay.images[0];
        CHECK_EQ(life.w, 66); CHECK_EQ(life.h, 34);           // 64x32 piece + 1 pixel outline margin
        CHECK(life.anchorX < 0.1f && life.anchorY < 0.1f && life.pivotX == 0.0f);    // top left
        CHECK_EQ(life.heightPerScale, 288); CHECK(life.sharpScale);   // 25% bigger than 3x: 3.75x at 1080p
        CHECK_EQ(life.pixels[(45 - 24 + 1) * life.w + (180 - 176 + 1)], 0xFFFFFFFF);  // the pixel itself
        CHECK_EQ(life.pixels[(45 - 24 + 1) * life.w + (179 - 176 + 1)], 0xC0000000);  // dark outline next to it
        CHECK_EQ(life.pixels[(25 - 24 + 1) * life.w + (230 - 176 + 1)], 0x00000000);  // far away: see-through
        const OverlayImage& items = h.overlay.images[1];
        CHECK_EQ(items.w, 50); CHECK_EQ(items.h, 34);
        CHECK(items.anchorX > 0.9f && items.anchorY < 0.1f && items.pivotX == 1.0f);  // top right
        CHECK_EQ(items.pixels[5 * items.w + 5], 0xB0000000);                          // dark panel behind the item boxes
        const OverlayImage& map = h.overlay.images[2];
        CHECK_EQ(map.heightPerScale, 360); CHECK(!map.sharpScale);                      // the map keeps its size (3x)
        CHECK_EQ(map.w, 132); CHECK_EQ(map.h, 52);             // the overworld map is drawn by us (16x8 cells of 8x6, + margins)
        CHECK(map.anchorX < 0.1f && map.anchorY > 0.9f && map.pivotY == 1.0f);        // bottom left
        const OverlayImage& counters = h.overlay.images[3];
        CHECK_EQ(counters.w, 34); CHECK_EQ(counters.h, 34);
        CHECK(counters.anchorX > 0.9f && counters.anchorY > 0.9f);                    // bottom right

        // Same canvas height whatever the zoom: only the world view changes, never the bar.
        h.viewHeight = 448; frames(h, 2, 16.0 / 9.0);
        CHECK_EQ(c.h, 448);
        CHECK_EQ(h.overlay.images.size(), (size_t)4);
        CHECK_EQ(h.overlay.images[0].heightPerScale, 288);

        // Caves and dungeons: the room is centred in the 256x240 picture (rows 32-207) and the bar is an overlay.
        setState(5, 0x23, 3); frames(h, 2, aspect);                       // steady in a dungeon
        CHECK_EQ(c.w, 256); CHECK_EQ(c.h, 240);
        CHECK_EQ(px(10, 10), 0xFF000000);                                 // nothing where the bar used to be
        CHECK_EQ(px(10, 32 + 5), 0xFF123456); CHECK_EQ(px(10, 207), 0xFF123456); CHECK_EQ(px(10, 208), 0xFF000000);
        CHECK_EQ(h.overlay.images.size(), (size_t)4);
        // The same inside a Boxed picture (a transition at the overworld size)
        setState(5, 0x23); frames(h, 2, aspect);
        setState(4, 0x23, 3); frames(h, 2, aspect);                       // entering the dungeon room... (big)
        // No bar on the menu, the GAME OVER screen, the title screen:
        setState(5, 0x23); frames(h, 2, aspect);
        nes->ram[0xE1] = 8; frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)1);                     // only the inventory box
        nes->ram[0xE1] = 0; frames(h, 2, aspect);
        setState(0, 0x23); frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)0);
        CHECK_EQ(c.w, 256); CHECK_EQ(c.h, 240);                           // title: the plain picture
        // While the game blanks the picture for a moment, the bar stays
        setState(5, 0x23); frames(h, 3, aspect);
        nes->ppu.lineMask[100] = 0;
        frames(h, 1, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)4);
        nes->ppu.lineMask[100] = 0x1E;
        // The original bar can be switched back on
        h.hudOverlay = false; frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)0);
        CHECK_EQ(c.h, 448 + 64);                                           // (the view height set above, plus the bar band)
    }
}

void section13(Ctx& t) {
    SECTION_BINDINGS
    // 13. Details of the overlay HUD: the original-style map has no panel above the map itself, the minimap styles, the
    //     bar being hidden while a game starts, staying during the death sequence, and the fog fading with the picture.
    {
        auto h_h = std::make_unique<Widescreen>(); Widescreen& h = *h_h; h.init(*nes, err); h.unfogAnim = false; h.cloudShadow = false; h.lighting = false; h.viewHeight = 176;
        for (int i = 0; i < Ppu::W * 64; i++) nes->ppu.framebuffer[i] = 0xFF000000;      // an all-black status bar
        setState(5, 0x22); nes->ram[0x70] = 120; frames(h, 2, aspect);              // see screen $22 first
        setState(5, 0x23); nes->ram[0x70] = 120;

        // Style 0 (the game's own map): the dark panel covers only the map rows (24-55), not the 8 rows above it.
        h.minimapStyle = 0; frames(h, 2, aspect);
        { const OverlayImage& m = h.overlay.images[2];
          CHECK_EQ(m.w, 66); CHECK_EQ(m.h, 42);
          CHECK_EQ(m.pixels[(3) * m.w + 10], 0x00000000);          // fb row 18: nothing
          CHECK_EQ(m.pixels[(8 + 1) * m.w + 10], 0xB0000000);      // fb row 24: panel starts here
        }
        // Style 1: grey cells, blue for the screens seen, green for the current one.
        h.minimapStyle = 1; frames(h, 2, aspect);
        { const OverlayImage& m = h.overlay.images[2];
          CHECK_EQ(m.w, 16 * 4 + 4); CHECK_EQ(m.h, 8 * 4 + 4);
          auto cell = [&](int room) { return m.pixels[(size_t)(2 + (room >> 4) * 4) * m.w + 2 + (room & 15) * 4]; };
          CHECK_EQ(cell(0x23), Ppu::nesColor(0x2A));               // current: green
          CHECK_EQ(cell(0x22), Ppu::nesColor(0x12));               // seen before: blue
          CHECK_EQ(cell(0x77), Ppu::nesColor(0x00));               // never seen: grey
        }
        // Style 2: a picture of each screen seen, fog for the rest, a white frame around the current screen.
        h.minimapStyle = 2; frames(h, 4, aspect);
        { const OverlayImage& m = h.overlay.images[2];
          CHECK_EQ(m.w, 132); CHECK_EQ(m.h, 52);
          auto at = [&](int x, int y) { return m.pixels[(size_t)y * m.w + x]; };
          const int cx = 2 + 3 * 8, cy = 2 + 2 * 6;                // cell of room $23
          CHECK_EQ(at(cx - 1, cy - 1), 0xFFFCFCFC); CHECK_EQ(at(cx + 8, cy + 6), 0xFFFCFCFC);   // frame corners
          CHECK_EQ(at(cx - 1, cy + 2), 0xFFFCFCFC); CHECK_EQ(at(cx + 3, cy - 1), 0xFFFCFCFC);
          CHECK(at(cx + 3, cy + 2) != 0xFFFCFCFC);                 // inside the frame: the screen's own picture
          CHECK(at(cx + 3, cy + 2) != 0xFF10131F);                 // (not fog)
          const int fx = 2 + 7 * 8, fy = 2 + 7 * 6;                // room $77: never seen -> fog
          CHECK_EQ(at(fx + 3, fy + 2), 0xFF10131F);
          const int dx = 2 + 2 * 8, dy = 2 + 2 * 6;                // room $22: seen -> same layout/palette as the current one
          CHECK_EQ(at(dx + 3, dy + 2), at(cx + 3, cy + 2));
        }
        // Style 3: the whole-map picture (geomap.h) is the minimap, at the minimap's size on screen. The peek is the same picture and hides it.
        auto findImg = [](const Overlay& o, auto pred) -> const OverlayImage* { for (const OverlayImage& i : o.images) if (pred(i)) return &i; return nullptr; };
        auto isMini3 = [](const OverlayImage& i) { return i.heightPerScale == 709; };
        auto isPeek = [](const OverlayImage& i) { return i.w == 260 && i.heightPerScale == 0; };
        auto plantGeoTiles = [&](Widescreen& w) {                                              // decode a screen as the bake does, change a few squares, bake those
            uint8_t t[OverworldMap::TILES];
            w.overworldMap().decodeRoom(nes->cart.cpuRead(zelda::kAttrsD + 0x23) & 0x7F, false, t);
            auto put = [&](int sx, int sy, uint8_t tile) { for (int c = 0; c < 2; c++) for (int r = 0; r < 2; r++) t[(sx * 2 + c) * 22 + sy * 2 + r] = tile; };
            put(4, 4, 0x90);                                       // a lake square
            put(12, 1, 0x26); put(12, 2, 0x24);                    // a cave mouth with ground above it (away from Link's dot in the peek)
            put(9, 6, 0x90); put(9, 7, 0x24);                      // the foot of a waterfall: water straight above a black square
            put(12, 7, 0x26); put(12, 8, 0x70);                    // stairs
            w.bakeGeoForTest(*nes, 0x23, t);
        };
        nes->ram[0x70] = 120; nes->ram[0x84] = 0x8D; nes->ram[0x15] = 0;                      // Link at square (7, 5); his dot is lit (FrameCounter bit 4 clear)
        h.minimapStyle = 3; frames(h, 4, aspect);                                              // (the first frames bake the screens seen)
        plantGeoTiles(h); frames(h, 2, aspect);
        { const geomap::Room& g = h.geoOf(0x23);
          CHECK(h.geoReady(0x23) && g.sq[4][4] == geomap::kWater);                              // the tiles reach the squares (col 8-9 / row 8-9 = square 4,4)
          CHECK(g.sq[4][5] != geomap::kWater && g.sq[3][4] != geomap::kWater);                  // and only that square
          CHECK(g.sq[2][12] == geomap::kEntrance && g.sq[8][12] == geomap::kEntrance);          // a cave mouth and stairs
          CHECK(g.sq[6][9] == geomap::kWater && g.sq[7][9] == geomap::kWater);                  // the waterfall's cave is water
          CHECK(h.geoReady(0x22) && !h.geoReady(0x77));                                         // baked for the screens seen only
        }
        std::vector<uint32_t> miniPixels;
        { const OverlayImage* m = findImg(h.overlay, isMini3);
          CHECK(m != nullptr);
          if (m) {
              CHECK_EQ(m->w, 260); CHECK_EQ(m->h, 92); CHECK(m->sharpScale);                    // 16 px of the picture per pixel: no detail lost; 709 per scale = the size of the 132 px minimaps
              auto at = [&](int x, int y) { return m->pixels[(size_t)y * m->w + x]; };
              const int rx = 2 + 3 * 16, ry = 2 + 2 * 11;                                       // room $23
              CHECK_EQ(at(rx - 1, ry - 1), 0xFFFCFCFC); CHECK_EQ(at(rx + 16, ry + 11), 0xFFFCFCFC);   // the frame round the current screen
              CHECK_EQ(at(2 + 7 * 16 + 5, 2 + 7 * 11 + 5), 0xFF10131F);                         // never seen: fog
              CHECK(at(rx + 5, ry + 5) != 0xFF10131F);                                          // seen: terrain
              CHECK_EQ(at(rx + 4, ry + 4), geomap::colorOf(geomap::kWater));                    // the lake square
              CHECK_EQ(at(rx + 12, ry + 2), 0xFF000000);                                        // the cave mouth: a black dot
              CHECK_EQ(at(rx + 9, ry + 7), geomap::colorOf(geomap::kWater));                    // the waterfall's: water
              CHECK_EQ(at(rx, ry + 5), at(rx + 1, ry + 5)); CHECK_EQ(at(rx + 5, ry), at(rx + 5, ry + 1));   // no grid lines between the screens
              CHECK_EQ(at(rx + 7, ry + 5), 0xFFFC2020);                                         // Link's dot
              miniPixels = m->pixels;
          } }
        h.peekMap = true; frames(h, 2, aspect);                                                // the peek: the same picture, big; the minimap steps aside
        CHECK(findImg(h.overlay, isMini3) == nullptr);
        { const OverlayImage* pm = findImg(h.overlay, isPeek); CHECK(pm != nullptr); if (pm) CHECK(pm->pixels == miniPixels); }
        h.peekMap = false; frames(h, 2, aspect); CHECK(findImg(h.overlay, isMini3) != nullptr && findImg(h.overlay, isPeek) == nullptr);   // let go: the minimap is back
        for (int style : {0, 1, 2}) {                                                          // every style steps aside, and comes back
            h.minimapStyle = style; h.peekMap = false; frames(h, 4, aspect); const size_t before = h.overlay.images.size();
            h.peekMap = true; frames(h, 2, aspect);
            CHECK(findImg(h.overlay, isPeek) != nullptr); CHECK_EQ(h.overlay.images.size(), before);   // one image out (the map), one in (the peek)
            if (style == 1 || style == 2) CHECK(findImg(h.overlay, [](const OverlayImage& i) { return i.w == 132 || i.w == 68; }) == nullptr);
            h.peekMap = false; frames(h, 2, aspect); CHECK_EQ(h.overlay.images.size(), before);
        }
        h.minimapStyle = 2;
        // The map is made as if no secret had ever been found: a bombed wall or a burnt bush keeps its tile after you open it.
        { const size_t heap0 = 5 * 16384 + (0x9BD8 - 0x8000);                                  // (as section 24: squares of index $18 = primary $E6, a bombable wall)
          auto useSquare = [&](int idx) { nes->cart.patchPrg(heap0, 0x80 | idx); for (int i = 1; i < 11; i++) nes->cart.patchPrg(heap0 + i, (uint8_t)idx); };
          const uint8_t keepFlag = nes->ram[zelda::kWorldFlags + 0x23];
          nes->ram[zelda::kWorldFlags + 0x23] &= 0x7F; nes->cart.cpuWrite(0x6AFE + 0x23, 0);
          nes->cart.patchPrg(0x218, 0xE6); useSquare(0x18);
          auto sx_h = std::make_unique<Widescreen>(); Widescreen& sx = *sx_h; sx.init(*nes, err);   // (a fresh instance sees the patched tables)
          uint8_t a[OverworldMap::TILES], b[OverworldMap::TILES];
          const int lay = nes->cart.cpuRead(zelda::kAttrsD + 0x23) & 0x7F;
          sx.overworldMap().decodeRoom(lay, false, a); sx.overworldMap().decodeRoom(lay, true, b);
          CHECK(std::memcmp(a, b, OverworldMap::TILES) != 0);                                    // (the screen has a secret: found and hidden look different)
          sx.bakeGeoForTest(*nes, 0x23, a); const geomap::Room hidden = sx.geoOf(0x23);
          sx.bakeGeoForTest(*nes, 0x23, b); const geomap::Room found = sx.geoOf(0x23);
          CHECK(std::memcmp(&hidden, &found, sizeof hidden) != 0);                               // (and so do the two on the map)
          nes->ram[zelda::kWorldFlags + 0x23] |= 0x80;                                           // the secret has been found
          sx.bakeGeoNowForTest(*nes, 0x23);
          CHECK(std::memcmp(&hidden, &sx.geoOf(0x23), sizeof hidden) == 0);                      // the map still shows the original tiles
          nes->ram[zelda::kWorldFlags + 0x23] = keepFlag; nes->cart.cpuWrite(0x6AFE + 0x23, 0);
          useSquare(0x10); nes->cart.patchPrg(0x218, 0); }                                       // back to the fake ROM's normal tiles
        // The geography dump (Delete): every screen's squares as kind letter + the four tile ids, the palettes, the entrance type.
        { const char* path = "geo_dump_test.txt"; namespace fs = std::filesystem; std::error_code ec; fs::remove(path, ec);
          { auto fr_h = std::make_unique<Widescreen>(); fr_h->init(*nes, err); CHECK(!fr_h->dumpGeo(*nes, path)); CHECK(!fs::exists(path, ec)); }   // (no overworld picture seen yet: nothing)
          CHECK(h.dumpGeo(*nes, path));
          std::vector<std::string> lines; { std::ifstream in(path); std::string ln; while (std::getline(in, ln)) lines.push_back(ln); }
          int rooms = 0, palettes = 0; size_t at = lines.size();
          for (size_t i = 0; i < lines.size(); i++) {
              if (lines[i].rfind("room ", 0) == 0) { rooms++; if (lines[i].rfind("room 22  ", 0) == 0) at = i; }
              if (lines[i].rfind("palette ", 0) == 0) palettes++;
          }
          CHECK_EQ(rooms, 128); CHECK_EQ(palettes, 4);
          CHECK(at + 12 <= lines.size());
          if (at + 12 <= lines.size()) {
              const int a = nes->cart.cpuRead(zelda::kAttrsA + 0x22) & 3, b = nes->cart.cpuRead(zelda::kAttrsB + 0x22) & 3, v = nes->cart.cpuRead(zelda::kAttrsB + 0x22) & 0xFC;
              const std::string ent = v == 0 ? "none" : v < 0x40 ? "dungeon level " + std::to_string(v >> 2) : "cave type " + std::to_string(v >> 2);
              const std::string want = "column 2 row 2  outer palette " + std::to_string(a) + "  inner palette " + std::to_string(b) + "  entrance: " + ent;
              CHECK(lines[at].find(want) != std::string::npos);
              uint8_t t[OverworldMap::TILES]; h.overworldMap().decodeRoom(nes->cart.cpuRead(zelda::kAttrsD + 0x22) & 0x7F, false, t);
              int good = 0;
              for (int sy = 0; sy < 11; sy++) {
                  std::istringstream ls(lines[at + 1 + sy]); std::string cell; int sx = 0;
                  while (ls >> cell) {
                      if (sx < 16 && cell.size() == 9) {
                          char hex[10]; std::snprintf(hex, sizeof hex, "%02X%02X%02X%02X", t[(sx * 2) * 22 + sy * 2], t[(sx * 2 + 1) * 22 + sy * 2], t[(sx * 2) * 22 + sy * 2 + 1], t[(sx * 2 + 1) * 22 + sy * 2 + 1]);
                          good += cell[0] == ".,swpmghtoaxe"[h.geoOf(0x22).sq[sy][sx]] && cell.substr(1) == hex;
                      }
                      sx++;
                  }
                  CHECK_EQ(sx, 16);
              }
              CHECK_EQ(good, 16 * 11);                                                            // every cell: its kind and its tiles
              bool tileLine = false; for (size_t i = at + 12; i < lines.size() && lines[i].rfind("room ", 0) != 0; i++) tileLine |= lines[i].rfind("  tile ", 0) == 0;
              CHECK(tileLine);                                                                    // and what each tile was taken for
          }
          { uint8_t t[OverworldMap::TILES];                                                          // one square of each fixed kind: the letters of the table
              h.overworldMap().decodeRoom(nes->cart.cpuRead(zelda::kAttrsD + 0x22) & 0x7F, false, t);
              const uint8_t ids[6] = {0x26, 0xBC, 0x75, 0x85, 0x24, 0x90};                          // ground, grave, path, sand, entrance, water
              for (int k = 0; k < 6; k++) for (int c = 0; c < 2; c++) for (int r = 0; r < 2; r++) { t[((k + 1) * 2 + c) * 22 + 1 * 2 + r] = 0x26; t[((k + 1) * 2 + c) * 22 + 2 * 2 + r] = ids[k]; }   // (ground above each: an entrance under water would be a waterfall)
              h.bakeGeoForTest(*nes, 0x22, t);
              CHECK(h.dumpGeo(*nes, path));
              std::ifstream in3(path); std::string l3; std::vector<std::string> block;
              while (std::getline(in3, l3)) { if (l3.rfind("room 22  ", 0) == 0) { for (int i = 0; i < 12 && std::getline(in3, l3); i++) block.push_back(l3); break; } }
              const char want[6] = {'.', 'x', 'p', 's', 'e', 'w'};
              CHECK_EQ((int)block.size(), 12);
              if (block.size() == 12) { std::istringstream rs(block[2]); std::string cell; int sx = 0; int ok = 0;       // row 2 of the squares (block[0] is the first row)
                  while (rs >> cell) { if (sx >= 1 && sx <= 6) ok += cell[0] == want[sx - 1]; sx++; }
                  CHECK_EQ(ok, 6); }
              h.bakeGeoNowForTest(*nes, 0x22); }
          for (size_t i = 0; i < lines.size(); i++) if (lines[i].rfind("room 3C  ", 0) == 0) { CHECK(lines[i].find("column 12 row 3") != std::string::npos); break; }   // (column and row are not mixed up)
          { const uint8_t keep = nes->cart.cpuRead(zelda::kAttrsB + 0x22);                              // the entrance type: dungeon levels below $40, caves from $40
            const struct { int v; const char* text; } cases[] = {{0x00, "entrance: none"}, {0x04, "dungeon level 1"}, {0x0C, "dungeon level 3"}, {0x24, "dungeon level 9"}, {0x3C, "dungeon level 15"}, {0x40, "cave type 16"}, {0x50, "cave type 20"}};
            for (const auto& c : cases) {
                nes->cart.cpuWrite(zelda::kAttrsB + 0x22, (uint8_t)c.v);
                CHECK(h.dumpGeo(*nes, path));
                std::ifstream in2(path); std::string l2; bool found = false;
                while (std::getline(in2, l2)) if (l2.rfind("room 22  ", 0) == 0) { found = l2.find(c.text) != std::string::npos; break; }
                CHECK(found);
            }
            nes->cart.cpuWrite(zelda::kAttrsB + 0x22, keep); }
          fs::remove(path, ec); }
        // The hand-picked corrections (m132) through the bake, with controlled tile art: a brown structure tile and a shore tile.
        { const int ids[3] = {0xA2, 0x78, 0x26}; uint8_t keepPal[32], keepChr[3][16];
          for (int i = 0; i < 32; i++) keepPal[i] = nes->ppu.palette[i];
          for (int k = 0; k < 3; k++) for (int b = 0; b < 16; b++) keepChr[k][b] = nes->cart.ppuRead((uint16_t)(ids[k] * 16 + b));
          for (int sel = 0; sel < 4; sel++) { nes->ppu.palette[(sel << 2) | 1] = 0x17; nes->ppu.palette[(sel << 2) | 2] = 0x37; nes->ppu.palette[(sel << 2) | 3] = 0x29; }   // brown, tan, green
          auto paint = [&](int tile, int rowsFirst, int firstEntry, int restEntry) {                // the first rows one entry, the rest another
              for (int r = 0; r < 8; r++) {
                  const int e = r < rowsFirst ? firstEntry : restEntry;
                  nes->cart.ppuWrite((uint16_t)(tile * 16 + r), (e & 1) ? 0xFF : 0x00); nes->cart.ppuWrite((uint16_t)(tile * 16 + 8 + r), (e & 2) ? 0xFF : 0x00);
              } };
          paint(0x26, 0, 2, 2);                                    // the ground: all entry 2 (tan)
          paint(0xA2, 6, 1, 2);                                    // a structure: 6 rows brown, 2 rows ground colour: brown on its own
          paint(0x78, 8, 1, 1);                                    // a shore tile, brown on its own too
          frames(h, 2, aspect);                                    // (the palette is read from a normal frame)
          auto bake = [&](int room, auto plant) {
              uint8_t t[OverworldMap::TILES]; for (auto& v : t) v = 0x26;
              auto put = [&](int sx, int sy, uint8_t tile) { for (int c = 0; c < 2; c++) for (int r = 0; r < 2; r++) t[(sx * 2 + c) * 22 + sy * 2 + r] = tile; };
              plant(put, t); h.bakeGeoForTest(*nes, room, t); };
          auto plantAll = [&](auto put, uint8_t*) { put(3, 3, 0xA2); put(6, 3, 0x78); put(9, 3, 0xD8); put(11, 3, 0x24); };
          bake(0x22, plantAll);                                    // a screen with no correction: the structure keeps what its colours say, the shore is still ground
          { const geomap::Room& g = h.geoOf(0x22);
            CHECK(g.sq[3][3] == geomap::kBrownWall); CHECK(g.sq[3][6] == geomap::kGround); CHECK(g.sq[3][9] == geomap::kBrownWall); CHECK(g.sq[3][11] == geomap::kEntrance); }
          for (int room : {0x1F, 0x3C, 0x45, 0x10, 0x11, 0x12, 0x13, 0x70}) {                     // the corrected screens
              const geomap::Kind want = geomap::structureKindOverride(room);
              bake(room, plantAll);
              const geomap::Room& g = h.geoOf(room);
              CHECK(g.sq[3][3] == want);                                                           // the structure: the screen's kind
              CHECK(g.sq[3][6] == geomap::kGround);                                                // the shore: ground
              CHECK(g.sq[3][9] == geomap::kBrownWall);                                             // a wall (not a structure tile): untouched
              CHECK(g.sq[3][11] == geomap::kEntrance && g.sq[5][5] == geomap::kGround);            // an entrance and plain ground: untouched
          }
          bake(0x45, [&](auto put, uint8_t* t) { (void)put; t[(3 * 2) * 22 + 3 * 2] = 0xA2; });   // one structure tile in a square is not a structure square
          CHECK(h.geoOf(0x45).sq[3][3] == geomap::kGround);
          bake(0x45, [&](auto put, uint8_t* t) { (void)put; t[(3 * 2) * 22 + 3 * 2] = 0xA2; t[(3 * 2) * 22 + 3 * 2 + 1] = 0xA2; });   // two structure tiles are one
          CHECK(h.geoOf(0x45).sq[3][3] == geomap::structureKindOverride(0x45));
          bake(0x22, [&](auto put, uint8_t* t) { (void)put; t[(3 * 2) * 22 + 3 * 2] = 0x78; t[(3 * 2) * 22 + 3 * 2 + 1] = 0x78;       // two shore tiles make a shore square (ground),
                                                 t[(6 * 2) * 22 + 3 * 2] = 0x78; });                                                     // one alone is still ground, whatever its colours say
          CHECK(h.geoOf(0x22).sq[3][3] == geomap::kGround && h.geoOf(0x22).sq[3][6] == geomap::kGround);
          bake(0x37, plantAll);                                                                    // room $37 has the same stump tiles but is not in the list
          CHECK(h.geoOf(0x37).sq[3][3] == geomap::kBrownWall);
          for (int i = 0; i < 32; i++) nes->ppu.palette[i] = keepPal[i];                           // put the fixture back as it was
          for (int k = 0; k < 3; k++) for (int b = 0; b < 16; b++) nes->cart.ppuWrite((uint16_t)(ids[k] * 16 + b), keepChr[k][b]);
          frames(h, 2, aspect); }
        // The peek on a fresh instance (the minimap on style 2: the peek has to bake the geography itself): the whole map, big, over a
        // dimmed picture, only in the overworld and only while held.
        { auto pk_h = std::make_unique<Widescreen>(); Widescreen& pk = *pk_h; pk.init(*nes, err); pk.unfogAnim = false; pk.cloudShadow = false; pk.lighting = false; pk.viewHeight = 176;
          pk.minimapStyle = 2;
          setState(5, 0x22); nes->ram[0x70] = 120; frames(pk, 2, aspect); setState(5, 0x23); nes->ram[0x70] = 120; nes->ram[0x84] = 0x8D; nes->ram[0x15] = 0;
          frames(pk, 2, aspect);
          for (const OverlayImage& i : pk.overlay.images) CHECK(i.w != 260);                // not held: no big map
          CHECK(!pk.geoReady(0x23));                                                         // and nothing baked for it
          pk.peekMap = true; frames(pk, 4, aspect); plantGeoTiles(pk);
          { Tuning td; td.peek_dim = 0.8f; pk.applyTuning(td, false); frames(pk, 2, aspect); CHECK(pk.overlay.dim >= 0.8f);      // the settings file: how dark the game goes
            pk.applyTuning(Tuning(), false); frames(pk, 2, aspect); CHECK(pk.overlay.dim < 0.8f); }
          bool sawDot = false, sawNoDot = false;
          for (int f = 0; f < 4; f++) {
              nes->ram[0x15] = (f & 1) ? 0x10 : 0x00; frames(pk, 2, aspect);
              const OverlayImage* pm = findImg(pk.overlay, isPeek);
              CHECK(pm != nullptr); if (!pm) break;
              CHECK_EQ(pm->h, 8 * 11 + 4); CHECK(pk.overlay.dim >= 0.5f);
              auto at = [&](int x, int y) { return pm->pixels[(size_t)y * pm->w + x]; };
              const int rx = 2 + 3 * 16, ry = 2 + 2 * 11;
              CHECK_EQ(at(rx + 12, ry + 2), 0xFF000000);                                    // the cave mouth: a black dot
              const uint32_t dot = at(rx + 120 / 16, ry + (0x8D + 8 - 64) / 16);            // Link's square (7, 5)
              if (dot == 0xFFFC2020) sawDot = true; else sawNoDot = true;
          }
          CHECK(sawDot && sawNoDot);                                                        // it blinks
          setState(5, 0x23, 3); frames(pk, 2, aspect);                                      // in a dungeon: no peek (the game's own map)
          for (const OverlayImage& i : pk.overlay.images) CHECK(i.w != 260);
          setState(0xB, 0x23); pk.minimapStyle = 2; nes->ram[0x15] = 0; frames(pk, 2, aspect);   // inside a cave: no peek, and the minimap stays
          CHECK(findImg(pk.overlay, isPeek) == nullptr);
          CHECK(findImg(pk.overlay, [](const OverlayImage& i) { return i.w == 132; }) != nullptr);
          pk.minimapStyle = 3; frames(pk, 2, aspect);                                       // (style 3 there: no blinking dot either)
          { const OverlayImage* cm = findImg(pk.overlay, isMini3); CHECK(cm != nullptr);
            if (cm) { int red = 0; for (uint32_t v : cm->pixels) red += v == 0xFFFC2020; CHECK_EQ(red, 0); } }
          pk.minimapStyle = 2; setState(5, 0x23); frames(pk, 2, aspect);
          CHECK(findImg(pk.overlay, isPeek) != nullptr);                                    // and back outside: the peek is up again (the key is still held)
          setState(5, 0x23); frames(h, 2, aspect);
        }
        // Dungeons keep the game's own map.
        setState(5, 0x23, 3); frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images[2].w, 66);
        setState(5, 0x23); h.minimapStyle = 2; frames(h, 2, aspect);

        // Starting a game: no bar at all while the game loads and the curtain opens (it builds the bar piece by piece).
        setState(2, 0x77, 0); frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)0);
        CHECK_EQ(c.h, 176);                                       // and no band reserved for the original bar either
        setState(3, 0x77, 0); frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)0);
        setState(4, 0x77, 0); frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)4);             // the bar is there once play starts
        // Leaving a dungeon (exit type 2): the bar was already there, so it stays during the curtain.
        setState(3, 0x45, 0); nes->ram[0x5A] = 2; frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)4);

        // The death sequence keeps the overlay bar (never the original one) until the GAME OVER text appears.
        setState(5, 0x23); frames(h, 2, aspect);
        for (int i = Ppu::W * 64; i < Ppu::W * Ppu::H; i++) nes->ppu.framebuffer[i] = 0xFF000000;
        setState(0x11, 0x23); nes->ram[0x13] = 0xB; frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)4);
        CHECK_EQ(c.h, 176);                                       // still the world view, no original bar band
        nes->ppu.framebuffer[120 * 256 + 100] = 0xFFFFFFFF;
        setState(0x11, 0x23); nes->ram[0x13] = 0xC; frames(h, 2, aspect);
        CHECK_EQ(h.overlay.images.size(), (size_t)1);             // only the text
        for (int i = Ppu::W * 64; i < Ppu::W * Ppu::H; i++) nes->ppu.framebuffer[i] = 0xFF123456;

        // The fog fades with the picture: with an all-black palette during a transition it is black too.
        setState(5, 0x23); frames(h, 3, aspect);
        CHECK(isFog(px(c.w - 5, 100)) && px(c.w - 5, 100) != 0xFF000000);   // screen $24 was never seen: fog
        for (int i = 0; i < 32; i++) nes->ppu.palette[i] = 0x0F;
        setState(0x10, 0x23); frames(h, 2, aspect);               // stairs animation, still the overworld view
        CHECK_EQ(px(c.w - 5, 100), 0xFF000000);
    }
}
