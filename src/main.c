#include <genesis.h>

#define SCREEN_W 320
#define SCREEN_H 224
#define HORIZON_Y 104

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

// ============================================================================
// SONIC 1 STYLE YM2612 FM SYNTH & PSG SEQUENCER (NO EXTERNAL FILES NEEDED)
// ============================================================================

// YM2612 F-Numbers for Octave 4 (C4 to B4)
static const u16 fmNotes[12] = {
    644, 681, 722, 765, 810, 858, 910, 964, 1021, 1081, 1146, 1214
};

// Load a classic Sonic 1 style bright FM Synth Brass/Lead patch on Channel 0
// and punchy FM Slap Bass patch on Channel 1
static void initSonic1Instruments(void)
{
    Z80_requestBus(TRUE);

    // Channel 0: Sonic 1 Bright Synth Lead (Algorithm 4: 2 carriers, 2 modulators)
    YM2612_writeReg(0, 0xB0, 0x34); // Feedback = 6, Algorithm = 4
    YM2612_writeReg(0, 0xB4, 0xC0); // Stereo L+R output

    // Operator 1 (Modulator)
    YM2612_writeReg(0, 0x30, 0x02); // DT=0, MUL=2
    YM2612_writeReg(0, 0x40, 0x22); // Total Level (Modulation depth)
    YM2612_writeReg(0, 0x50, 0x1F); // Attack Rate = 31
    YM2612_writeReg(0, 0x60, 0x08); // Decay 1 Rate
    YM2612_writeReg(0, 0x70, 0x04); // Decay 2 Rate
    YM2612_writeReg(0, 0x80, 0x2F); // Sustain Level = 2, Release = 15

    // Operator 3 (Carrier 1)
    YM2612_writeReg(0, 0x38, 0x01); // DT=0, MUL=1
    YM2612_writeReg(0, 0x48, 0x10); // Total Level (Volume)
    YM2612_writeReg(0, 0x58, 0x1F); // Attack Rate = 31
    YM2612_writeReg(0, 0x68, 0x06); // Decay 1 Rate
    YM2612_writeReg(0, 0x78, 0x02); // Decay 2 Rate
    YM2612_writeReg(0, 0x88, 0x1F); // Sustain Level = 1, Release = 15

    // Operator 2 (Modulator 2)
    YM2612_writeReg(0, 0x34, 0x04); // DT=0, MUL=4
    YM2612_writeReg(0, 0x44, 0x2A); // Total Level
    YM2612_writeReg(0, 0x54, 0x1F); // Attack Rate
    YM2612_writeReg(0, 0x64, 0x0A); // Decay 1
    YM2612_writeReg(0, 0x74, 0x05); // Decay 2
    YM2612_writeReg(0, 0x84, 0x3F); // Sustain / Release

    // Operator 4 (Carrier 2)
    YM2612_writeReg(0, 0x3C, 0x01); // DT=0, MUL=1
    YM2612_writeReg(0, 0x4C, 0x12); // Total Level (Volume)
    YM2612_writeReg(0, 0x5C, 0x1F); // Attack Rate
    YM2612_writeReg(0, 0x6C, 0x06); // Decay 1
    YM2612_writeReg(0, 0x7C, 0x02); // Decay 2
    YM2612_writeReg(0, 0x8C, 0x1F); // Sustain / Release

    // Channel 1: Sonic 1 Punchy FM Bass (Algorithm 2)
    YM2612_writeReg(0, 0xB1, 0x32); // Feedback = 6, Algorithm = 2
    YM2612_writeReg(0, 0xB5, 0xC0); // Stereo L+R

    // Op 1, 2, 3 (Modulators for punchy slap attack)
    YM2612_writeReg(0, 0x31, 0x01); YM2612_writeReg(0, 0x41, 0x1C);
    YM2612_writeReg(0, 0x51, 0x1F); YM2612_writeReg(0, 0x61, 0x12);
    YM2612_writeReg(0, 0x71, 0x08); YM2612_writeReg(0, 0x81, 0x4F);

    YM2612_writeReg(0, 0x35, 0x02); YM2612_writeReg(0, 0x45, 0x24);
    YM2612_writeReg(0, 0x55, 0x1F); YM2612_writeReg(0, 0x65, 0x10);
    YM2612_writeReg(0, 0x75, 0x06); YM2612_writeReg(0, 0x85, 0x3F);

    YM2612_writeReg(0, 0x39, 0x01); YM2612_writeReg(0, 0x49, 0x28);
    YM2612_writeReg(0, 0x59, 0x1F); YM2612_writeReg(0, 0x69, 0x0C);
    YM2612_writeReg(0, 0x79, 0x04); YM2612_writeReg(0, 0x89, 0x2F);

    // Op 4 (Bass Carrier)
    YM2612_writeReg(0, 0x3D, 0x01); YM2612_writeReg(0, 0x4D, 0x0E);
    YM2612_writeReg(0, 0x5D, 0x1F); YM2612_writeReg(0, 0x6D, 0x08);
    YM2612_writeReg(0, 0x7D, 0x04); YM2612_writeReg(0, 0x8D, 0x2F);

    Z80_releaseBus();

    // Setup PSG Noise channel for crisp hi-hat rhythm
    PSG_setNoise(PSG_NOISE_TYPE_WHITE, PSG_NOISE_FREQ_CLOCK2);
    PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
}

static void playFMNote(u8 ch, u8 midiNote)
{
    Z80_requestBus(TRUE);
    YM2612_writeReg(0, 0x28, ch); // Key off
    if (midiNote > 0)
    {
        u8 octave = (midiNote / 12) - 1;
        u8 semitone = midiNote % 12;
        u16 fnum = fmNotes[semitone];
        u8 blockFnumH = ((octave & 0x07) << 3) | ((fnum >> 8) & 0x07);
        u8 fnumL = fnum & 0xFF;

        YM2612_writeReg(0, 0xA4 + ch, blockFnumH);
        YM2612_writeReg(0, 0xA0 + ch, fnumL);
        YM2612_writeReg(0, 0x28, 0xF0 | ch); // Key on all 4 operators
    }
    Z80_releaseBus();
}

// 32-step Green Hill Zone inspired melody & bassline (MIDI note numbers, 0 = rest/hold)
static const u8 leadSeq[32] = {
    72, 69, 72, 71, 72, 71, 67,  0,
    69, 76, 74, 72, 71, 72, 71, 67,
    72, 69, 72, 71, 72, 71, 67,  0,
    69, 65, 69, 67, 69, 67, 60,  0
};

static const u8 bassSeq[32] = {
    36,  0, 48, 36, 41,  0, 53, 41,
    38,  0, 50, 38, 43,  0, 55, 43,
    36,  0, 48, 36, 41,  0, 53, 41,
    41,  0, 53, 41, 43,  0, 55, 43
};

static u8 musicTimer = 0;
static u8 musicStep = 0;
static u8 jumpSfxTimer = 0;

static void updateAudio(void)
{
    // Update Sonic Jump SFX on PSG Channel 0
    if (jumpSfxTimer > 0)
    {
        u16 freq = 180 + (18 - jumpSfxTimer) * 38;
        PSG_setTone(0, freq);
        PSG_setEnvelope(0, 2);
        jumpSfxTimer--;
        if (jumpSfxTimer == 0) PSG_setEnvelope(0, PSG_ENVELOPE_MIN);
    }

    // Advance music every 8 frames (~187 BPM upbeat Sonic tempo)
    musicTimer++;
    if (musicTimer >= 8)
    {
        musicTimer = 0;

        u8 leadNote = leadSeq[musicStep];
        if (leadNote > 0) playFMNote(0, leadNote);

        u8 bassNote = bassSeq[musicStep];
        if (bassNote > 0) playFMNote(1, bassNote);

        // Crisp PSG Hi-Hat on every step
        PSG_setEnvelope(3, (musicStep & 1) ? 10 : 6);

        musicStep = (musicStep + 1) & 31;
    }
    else if (musicTimer == 2)
    {
        // Short decay on PSG hi-hat
        PSG_setEnvelope(3, PSG_ENVELOPE_MIN);
    }
}

// ============================================================================
// GRAPHICS & 3D ROAD ENGINE (USING CPU TRANSFER SO STACK TILES RENDER CLEANLY)
// ============================================================================

static void loadSolidTile(u16 index, u8 colorIndex)
{
    u32 tile[8];
    u32 row = 0;
    for (int i = 0; i < 8; i++) row = (row << 4) | (colorIndex & 0x0F);
    for (int y = 0; y < 8; y++) tile[y] = row;
    VDP_loadTileData(tile, index, 1, CPU);
}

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
                int tIndex = tx * 2 + ty;
                int px = x & 7;
                int py = y & 7;
                tiles[tIndex][py] |= ((u32)col << ((7 - px) * 4));
            }
        }
    }
    VDP_loadTileData((const u32*)tiles, baseIndex, 4, CPU);
}

static s16 hScrollB[SCREEN_H];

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

    // Wide 64-tile background map
    VDP_setPlaneSize(64, 32, TRUE);

    // Top half: Sky
    VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, TILE_SKY), 0, 0, 64, 13);

    // Bottom half: Alternating Light/Dark Green Hill rows
    for (int row = 13; row < 28; row++)
    {
        bool light = (row & 1) == 0;
        u16 grassTile = light ? TILE_GRASS_L : TILE_GRASS_D;
        u16 roadTile  = light ? TILE_ROAD_L  : TILE_ROAD_D;
        u16 curbTile  = light ? TILE_CURB_R  : TILE_CURB_W;

        VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, grassTile), 0, row, 64, 1);

        int distFromHorizon = row - 13;
        int halfRoadTiles = 2 + (distFromHorizon * 11) / 14;
        int leftEdge = 32 - halfRoadTiles;
        int rightEdge = 32 + halfRoadTiles;

        VDP_fillTileMapRect(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, roadTile), leftEdge, row, halfRoadTiles * 2, 1);
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, curbTile), leftEdge - 1, row);
        VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, curbTile), rightEdge, row);
    }

    // Initialize Sprites
    SPR_init();
    VDP_setSpriteFull(0, 152, 184, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, TRUE, FALSE, FALSE, TILE_SONIC), 1);
    VDP_setSpriteFull(1, 152, 192, SPRITE_SIZE(2, 2), TILE_ATTR_FULL(PAL0, FALSE, FALSE, FALSE, TILE_SHADOW), 0);

    // Initialize Sonic 1 YM2612 FM + PSG Music
    initSonic1Instruments();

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
        s32 trackInt = F32_toInt(trackPos);

        // Sweeping S-curve
        s16 curve = sinFix16(trackInt << 1) >> 2;

        // Steering + Centrifugal curve pull
        if (joy & BUTTON_LEFT)  playerX -= FIX32(2.8);
        if (joy & BUTTON_RIGHT) playerX += FIX32(2.8);
        playerX -= F32_mul(speed, FIX32(curve)) >> 6;

        if (playerX < FIX32(-115)) playerX = FIX32(-115);
        if (playerX > FIX32(115))  playerX = FIX32(115);

        // Jump physics + trigger Sonic Jump SFX
        if ((joy & (BUTTON_A | BUTTON_B | BUTTON_C)) && playerY == FIX32(0))
        {
            playerVelY = FIX32(5.2);
            jumpSfxTimer = 18;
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

        // Per-scanline horizontal curve
        s16 pOffset = F32_toInt(playerX);
        for (int y = 0; y < SCREEN_H; y++)
        {
            if (y < HORIZON_Y)
            {
                hScrollB[y] = -(curve >> 1);
            }
            else
            {
                int line = y - HORIZON_Y;
                s16 curveShift = ((120 - line) * (120 - line) * curve) >> 13;
                hScrollB[y] = -96 - ((pOffset * line) / 110) + curveShift;
            }
        }

        s16 stripePhase = ((trackInt >> 1) & 15);
        VDP_setVerticalScroll(BG_B, stripePhase);
        VDP_setHorizontalScrollLine(BG_B, 0, hScrollB, SCREEN_H, CPU);

        // Update Sonic & ground shadow sprite positions
        s16 screenX = 152 + (pOffset >> 2);
        s16 groundY = 188;
        s16 sonicY  = groundY - F32_toInt(playerY);

        VDP_setSpritePosition(0, screenX, sonicY);
        VDP_setSpritePosition(1, screenX, groundY + 6);
        VDP_updateSprites(2, CPU);

        // Play Sonic 1 FM music & SFX
        updateAudio();

        SYS_doVBlankProcess();
    }

    return 0;
}
