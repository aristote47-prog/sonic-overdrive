#include <genesis.h>

#define SCREEN_W 320
#define SCREEN_H 224
#define HORIZON_Y 104
#define ROAD_LINES (SCREEN_H - HORIZON_Y)

// Tile indices in VRAM
#define TILE_SKY      1
#define TILE_GRASS_L  2
#define TILE_GRASS_D  3
#define TILE_ROAD_L   4
#define TILE_ROAD_D   5
#define TILE_CURB_R   6
#define TILE_CURB_W   7
#define TILE_SONIC    8
#define TILE_SHADOW   12

// 8x8 solid color tile helper
static void loadSolidTile(u16 index, u8 colorIndex)
{
    u32 tile[8];
    u32 row = 0;
    for (int i = 0; i < 8; i++) row = (row << 4) | (colorIndex & 0x0F);
    for (int y = 0; y < 8; y++) tile[y] = row;
    VDP_loadTileData(tile, index, 1, DMA);
}

// 16x16 circle sprite helper for Sonic & shadow
static void loadCircleSprite(u16 baseIndex, u8 fillCol, u8 shineCol, bool flatShadow)
{
    u32 tiles[4][8];
    memset(tiles, 0, sizeof(tiles));

    for (int y = 0; y < 16; y++)
    {
        for (int x = 0; x < 16; x++)
        {
            int dx = x - 8;
            int dy = flatShadow ? (y - 8) * 2 : (y - 8);
            int dist2 = dx * dx + dy * dy;
            u8 col = 0;

            if (dist2 <= 49)
            {
                col = fillCol;
                if (!flatShadow && (dx + 3) * (dx + 3) + (dy + 3) * (dy + 3) <= 9)
                    col = shineCol;
            }

            if (col != 0)
            {
                int tx = x >> 3;
                int ty = y >> 3;
                int tIndex = tx * 2 + ty; // SGDK sprite tiles are column-major
                int px = x & 7;
                int py = y & 7;
                tiles[tIndex][py] |= ((u32)col << ((7 - px) * 4));
            }
        }
    }
    VDP_loadTileData((const u32*)tiles, baseIndex, 4, DMA);
}

// Line scroll buffers
static s16 hScrollB[SCREEN_H];
static s16 vScrollB[SCREEN_H];
static s32 zMap[ROAD_LINES];

// Player & road state
static fix32 playerX = FIX32(0);
static fix32 playerY = FIX32(0);
static fix32 playerVelY = FIX32(0);
static fix32 speed = FIX32(0);
static fix32 trackPos = FIX32(0);

int main(bool hard)
{
    VDP_setScreenWidth320();
    VDP_setScrollingMode(HSCROLL_LINE, VSCROLL_PLANE);

    // Green Hill Zone Palette (PAL0)
    PAL_setColor(0, RGB24_TO_VDPCOLOR(0x2040E0)); // Deep Sonic Blue Sky
    PAL_setColor(1, RGB24_TO_VDPCOLOR(0x40A0FF)); // Light Horizon Sky
    PAL_setColor(2, RGB24_TO_VDPCOLOR(0x20B020)); // Green Hill Grass Light
    PAL_setColor(3, RGB24_TO_VDPCOLOR(0x108010)); // Green Hill Grass Dark
    PAL_setColor(4, RGB24_TO_VDPCOLOR(0xD8A860)); // Tan Dirt Road Light
    PAL_setColor(5, RGB24_TO_VDPCOLOR(0xB88040)); // Tan Dirt Road Dark
    PAL_setColor(6, RGB24_TO_VDPCOLOR(0xE02020)); // Red Curb
    PAL_setColor(7, RGB24_TO_VDPCOLOR(0xF0F0F0)); // White Curb
    PAL_setColor(8, RGB24_TO_VDPCOLOR(0x1030E0)); // Sonic Spin Ball Blue
    PAL_setColor(9, RGB24_TO_VDPCOLOR(0x80C0FF)); // Sonic Highlight
    PAL_setColor(10, RGB24_TO_VDPCOLOR(0x082008)); // Drop Shadow Dark Green
    PAL_setColor(15, RGB24_TO_VDPCOLOR(0xFFFFFF)); // HUD Text White

    loadSolidTile(TILE_SKY, 1);
    loadSolidTile(TILE_GRASS_L, 2);
    loadSolidTile(TILE_GRASS_D, 3);
    loadSolidTile(TILE_ROAD_L, 4);
    loadSolidTile(TILE_ROAD_D, 5);
    loadSolidTile(TILE_CURB_R, 6);
    loadSolidTile(TILE_CURB_W, 7);

    loadCircleSprite(TILE_SONIC, 8, 9, FALSE);
    loadCircleSprite(TILE_SHADOW, 10, 10, TRUE);

    // Build wide 64-tile background map so road can curve left/right without wrapping gaps
    VDP_setPlaneSize(64, 32, TRUE);

    // Top half: Sky
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, TILE_SKY), 0, 0, 64, 13);

    // Bottom half: Alternating Light/Dark Green Hill rows (rows 13..27)
    for (int row = 13; row < 28; row++)
    {
        bool light = (row & 1) == 0;
        u16 grassTile = light ? TILE_GRASS_L : TILE_GRASS_D;
        u16 roadTile  = light ? TILE_ROAD_L  : TILE_ROAD_D;
        u16 curbTile  = light ? TILE_CURB_R  : TILE_CURB_W;

        // Fill grass across all 64 tiles
        VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, grassTile), 0, row, 64, 1);

        // Draw perspective road trapezoid centered at tile X = 32 (pixel 256)
        int distFromHorizon = row - 13; // 0..14
        int halfRoadTiles = 2 + (distFromHorizon * 11) / 14;
        int leftEdge = 32 - halfRoadTiles;
        int rightEdge = 32 + halfRoadTiles;

        VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, roadTile), leftEdge, row, halfRoadTiles * 2, 1);
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, curbTile), leftEdge - 1, row);
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, curbTile), rightEdge, row);
    }

    // Precompute perspective Z depth lookup table for each scanline below horizon
    for (int i = 0; i < ROAD_LINES; i++)
    {
        zMap[i] = (1800 / (i + 8));
    }

    // Initialize Sprites (Sonic + Shadow)
    SPR_init();
    VDP_setSpriteFull(0, 152, 184, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, TRUE, FALSE, FALSE, TILE_SONIC), 1);
    VDP_setSpriteFull(1, 152, 192, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, TILE_SHADOW), 0);

    VDP_drawText("SONIC OVERDRIVE 3D", 1, 1);
    VDP_drawText("UP:GAS  L/R:STEER  A:JUMP", 1, 2);

    while (TRUE)
    {
        u16 joy = JOY_readJoypad(JOY_1);

        // Acceleration & Braking
        if (joy & BUTTON_UP)
        {
            speed += FIX32(0.08);
            if (speed > FIX32(6.5)) speed = FIX32(6.5);
        }
        else if (joy & BUTTON_DOWN)
        {
            speed -= FIX32(0.15);
            if (speed < FIX32(0)) speed = FIX32(0);
        }
        else
        {
            speed -= FIX32(0.04);
            if (speed < FIX32(0)) speed = FIX32(0);
        }

        // Advance along the 3D track
        trackPos += speed;
        s32 trackInt = fix32ToInt(trackPos);

        // Calculate sweeping S-curve based on distance down the track
        s16 curve = sinFix16(trackInt << 1) >> 2; // Smooth curve value

        // Steering + Centrifugal curve pull
        if (joy & BUTTON_LEFT)  playerX -= FIX32(2.8);
        if (joy & BUTTON_RIGHT) playerX += FIX32(2.8);
        playerX -= fix32Mul(speed, FIX32(curve)) >> 6;

        // Clamp Sonic to road shoulders
        if (playerX < FIX32(-115)) playerX = FIX32(-115);
        if (playerX > FIX32(115))  playerX = FIX32(115);

        // Jump physics
        if ((joy & (BUTTON_A | BUTTON_B | BUTTON_C)) && playerY == FIX32(0))
        {
            playerVelY = FIX32(5.2);
        }
        if (playerY > FIX32(0) || playerVelY > FIX32(0))
        {
            playerY += playerVelY;
            playerVelY -= FIX32(0.32);
            if (playerY <= FIX32(0))
            {
                playerY = FIX32(0);
                playerVelY = FIX32(0);
            }
        }

        // Compute per-scanline horizontal curve + perspective stripe animation
        s16 pOffset = fix32ToInt(playerX);
        for (int y = 0; y < SCREEN_H; y++)
        {
            if (y < HORIZON_Y)
            {
                // Parallax sky scroll
                hScrollB[y] = -(curve >> 1);
            }
            else
            {
                int line = y - HORIZON_Y; // 0..119
                s32 z = zMap[line];

                // Perspective road curve bends more toward the horizon
                s16 curveShift = ((120 - line) * (120 - line) * curve) >> 13;

                // Center the 512px wide map (offset -96) + player steering + road curve
                hScrollB[y] = -96 - ((pOffset * line) / 110) + curveShift;
            }
        }

        // Animate rolling 3D stripes using VScroll oscillation synced to trackPos
        s16 stripePhase = ((trackInt >> 1) & 15);
        VDP_setVerticalScroll(BG_B, stripePhase);
        VDP_setHorizontalScrollLine(BG_B, 0, hScrollB, SCREEN_H, DMA);

        // Update Sonic & ground shadow sprite positions
        s16 screenX = 152 + (pOffset >> 2);
        s16 groundY = 188;
        s16 sonicY  = groundY - fix32ToInt(playerY);

        VDP_setSpritePosition(0, screenX, sonicY);
        VDP_setSpritePosition(1, screenX, groundY + 6);
        VDP_updateSprites(2, DMA);

        SYS_doVBlankProcess();
    }

    return 0;
}
