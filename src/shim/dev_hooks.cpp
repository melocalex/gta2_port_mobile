// Test aids for scripted headless runs (GTA2PORT_SCRIPT "tick:DEV:..."). Adapted from gta2-browser's dev_hooks.cpp
// (MIT, (c) 2026 M1sterMo): the same game calls, trimmed to three probes. These are NOT game features: they put a
// car next to the player (so a scripted test does not have to find one), move the player, and print player state.
#include <stdio.h>

#include "Car_BC.hpp"
#include "CarInfo_808.hpp"
#include "Game_0x40.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "map_0x370.hpp"
#include "sprite.hpp"

namespace
{
Ped* PlayerPed()
{
    if (!gGame_0x40_67E008 || !gGame_0x40_67E008->field_38_orf1)
    {
        return nullptr;
    }
    return gGame_0x40_67E008->field_38_orf1->field_2C4_player_ped;
}

Sprite* PlayerSprite(Ped* ped)
{
    if (Car_BC* car = ped->get_car_416B60())
    {
        return car->field_50_car_sprite;
    }
    return ped->field_168_game_object ? ped->field_168_game_object->field_80_sprite_ptr : nullptr;
}
} // namespace

extern "C" {

// Spawns a car of the given model at the player's position plus (dx, dy) blocks, facing `rot` (Ang16 units, 0..1439).
int gta2_dev_spawn_car(int model, int dx, int dy, int rot)
{
    Ped* ped = PlayerPed();
    Sprite* s = ped ? PlayerSprite(ped) : nullptr;
    if (!s || !gCar_6C_677930)
    {
        return 0;
    }
    // Models without data in this district's style (placeholder slots: 9, 15, 20, 43, 87, 88, 200 ...) and the ones that
    // need a rail (trains 59-61, the boxcar 6) crashed the game: refuse them instead.
    const bool hasData = model >= 0 && model < 256 && gCarInfo_808_678098 && gCarInfo_808_678098->field_0_ptr_array[model] &&
        gCarInfo_808_678098->field_404_model_physics_array[model];
    if (!hasData || model == 6 || (model >= 59 && model <= 61))
    {
        fprintf(stderr, "[dev] spawncar: model %d has no usable car data here: refused\n", model);
        return 0;
    }
    Car_BC* car = gCar_6C_677930->SpawnCarAt_446230(s->field_14_xy.x + Fix16(dx), s->field_14_xy.y + Fix16(dy), s->field_1C_zpos, Ang16(rot),
                                                    model, Fix16(1));
    return car ? 1 : 0;
}

// Moves the player (on foot) to the centre of block (x, y).
int gta2_dev_teleport(int x, int y)
{
    Ped* ped = PlayerPed();
    if (!ped || ped->get_car_416B60())
    {
        return 0;
    }
    ped->TeleportToCoord_45BC10(Fix16(x) + Fix16(0x2000, 0), Fix16(y) + Fix16(0x2000, 0));
    return 1;
}


// Finds the longest straight run of plain road blocks with nothing on top (as gta2-browser's findRoad), moves the
// player `offset` blocks into it. Returns the road length. Spawn the car a few frames later (spawncar/<model>/1/0/0 for a
// road along y). Ang16 0 drives +y, 360 drives +x.
int gta2_dev_roadtest(int model, int offset)
{
    if (!gMap_0x370_6F6268)
    {
        return 0;
    }
    auto isRoad = [](s32 x, s32 y, s32 z) {
        gmp_block_info* b = gMap_0x370_6F6268->get_block_4DFE10(x, y, z);
        gmp_block_info* above = z < 7 ? gMap_0x370_6F6268->get_block_4DFE10(x, y, z + 1) : nullptr;
        return b && (b->field_B_slope_type & 3) == ROAD && (b->field_B_slope_type >> 2) == 0 && (!above || (above->field_B_slope_type & 3) == AIR);
    };
    s32 best[5] = {0, 0, 0, 0, 0};
    for (s32 dir = 0; dir < 2; ++dir)
    {
        for (s32 z = 0; z < 7; ++z)
        {
            for (s32 a = 0; a < 256; ++a)
            {
                s32 run = 0;
                for (s32 b = 0; b < 256; ++b)
                {
                    const bool road = dir ? isRoad(a, b, z) : isRoad(b, a, z);
                    run = road ? run + 1 : 0;
                    if (run > best[3])
                    {
                        best[0] = dir ? a : b - run + 1;
                        best[1] = dir ? b - run + 1 : a;
                        best[2] = z;
                        best[3] = run;
                        best[4] = dir;
                    }
                }
            }
        }
    }
    fprintf(stderr, "[dev] longest straight road: starts at block (%d,%d) level %d, %d blocks long, along %s\n", best[0], best[1], best[2], best[3],
            best[4] ? "y" : "x");
    if (best[3] < 12 + offset)
    {
        return 0;
    }
    const int px = best[4] ? best[0] : best[0] + offset, py = best[4] ? best[1] + offset : best[1];
    if (!gta2_dev_teleport(px, py))
    {
        return 0;
    }
    (void)model; // the car is spawned a few frames later by the script (spawncar), once the camera has settled on the new position
    return best[3];
}

void gta2_dev_print_state(unsigned frame)
{
    Ped* ped = PlayerPed();
    if (!ped)
    {
        fprintf(stderr, "[state] frame %u: no player yet\n", frame);
        return;
    }
    Sprite* s = PlayerSprite(ped);
    Car_BC* car = ped->get_car_416B60();
    if (!s)
    {
        fprintf(stderr, "[state] frame %u: player without sprite\n", frame);
        return;
    }
    fprintf(stderr, "[state] frame %u: x=%.3f y=%.3f z=%.2f (blocks) rot=%d in_car=%d speed=%.4f blocks/tick\n", frame,
            s->field_14_xy.x.mValue / 16384.0, s->field_14_xy.y.mValue / 16384.0, s->field_1C_zpos.mValue / 16384.0,
            static_cast<int>(s->field_0.rValue), car ? 1 : 0, car ? car->GetCarLinearSpeed_43A240().mValue / 16384.0 : 0.0);
}

} // extern "C"
