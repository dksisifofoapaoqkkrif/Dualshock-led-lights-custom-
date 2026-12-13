#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>

#define WIDTH 1920
#define HEIGHT 1080
#define FB_SIZE (WIDTH * HEIGHT * 4)

// HSV (Hue 0-359, Brightness 0-255) zu RGB
void hsvToRGB(int hue, uint8_t brightness, uint8_t &r, uint8_t &g, uint8_t &b) {
    int region = hue / 60;
    int remainder = (hue % 60) * 255 / 60;
    uint8_t baseR = 0, baseG = 0, baseB = 0;

    switch (region) {
        case 0:  baseR = 255;             baseG = remainder;       baseB = 0;               break;
        case 1:  baseR = 255 - remainder; baseG = 255;             baseB = 0;               break;
        case 2:  baseR = 0;               baseG = 255;             baseB = remainder;       break;
        case 3:  baseR = 0;               baseG = 255 - remainder; baseB = 255;             break;
        case 4:  baseR = remainder;       baseG = 0;               baseB = 255;             break;
        default: baseR = 255;             baseG = 0;               baseB = 255 - remainder; break;
    }

    r = (uint8_t)((baseR * brightness) / 255);
    g = (uint8_t)((baseG * brightness) / 255);
    b = (uint8_t)((baseB * brightness) / 255);
}

// Zeichnet ein gefülltes Rechteck auf den TV-Bildschirm
void drawRect(uint32_t* fb, int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > WIDTH) w = WIDTH - x;
    if (y + h > HEIGHT) h = HEIGHT - y;

    uint32_t color = (0xFF << 24) | (r << 16) | (g << 8) | b;
    for (int py = y; py < y + h; py++) {
        uint32_t* row = fb + (py * WIDTH) + x;
        for (int px = 0; px < w; px++) {
            row[px] = color;
        }
    }
}

// Zeichnet einen Rahmen
void drawBorder(uint32_t* fb, int x, int y, int w, int h, int thickness, uint8_t r, uint8_t g, uint8_t b) {
    drawRect(fb, x, y, w, thickness, r, g, b);
    drawRect(fb, x, y + h - thickness, w, thickness, r, g, b);
    drawRect(fb, x, y, thickness, h, r, g, b);
    drawRect(fb, x + w - thickness, y, thickness, h, r, g, b);
}

int main() {
    sceUserServiceInitialize(NULL);
    scePadInit();

    int userId = 0;
    sceUserServiceGetInitialUser(&userId);
    int padHandle = scePadOpen(userId, 0, 0, NULL);

    // PS4 VideoOut für TV-Menü initialisieren
    int video = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, NULL);
    int flipQueue = sceKernelCreateEqueue(&flipQueue, "FlipQueue");
    sceVideoOutAddFlipEvent(flipQueue, video, NULL);

    off_t directMemOff = 0;
    size_t directMemSize = FB_SIZE * 2;
    sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), directMemSize, 0x200000, 0, &directMemOff);

    void* videoMem = NULL;
    sceKernelMapDirectMemory(&videoMem, directMemSize, 0x33, 0, directMemOff, 0x200000);

    uint32_t* buffers[2] = {
        (uint32_t*)videoMem,
        (uint32_t*)((uint8_t*)videoMem + FB_SIZE)
    };

    OrbisVideoOutBufferAttribute attr;
    sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, WIDTH, HEIGHT, WIDTH);
    sceVideoOutRegisterBuffers(video, 0, (void**)buffers, 2, &attr);

    int frameIdx = 0;
    OrbisPadColor lightColor = {0, 0, 0, 255};
    OrbisPadData padData;
    uint32_t prevButtons = 0;

    // Menü-Variablen
    int selectedRow = 0;      // 0: Modus, 1: Speed, 2: Helligkeit, 3: Feste Farbe
    int mode = 0;             // 0: Regenbogen, 1: Pulsieren, 2: Stroboskop, 3: Feste Farbe
    int speed = 3;            // 1 bis 15
    int brightness = 255;     // 25 bis 255
    int presetColor = 0;      // 0: Rot, 1: Blau, 2: Grün, 3: Lila, 4: Cyan, 5: Weiß
    bool paused = false;

    int hue = 0;
    int pulseVal = 255;
    int pulseDir = -5;
    int strobeCounter = 0;

    const int presetHues[6] = {0, 240, 120, 285, 180, 0};

    while (true) {
        if (padHandle >= 0 && scePadReadState(padHandle, &padData) == 0) {
            uint32_t pressed = padData.buttons & ~prevButtons;
            prevButtons = padData.buttons;

            // Menü-Zeile wechseln (Hoch / Runter)
            if (pressed & ORBIS_PAD_BUTTON_DOWN) selectedRow = (selectedRow + 1) % 4;
            if (pressed & ORBIS_PAD_BUTTON_UP)   selectedRow = (selectedRow + 3) % 4;

            // Wert ändern (Links / Rechts)
            if (pressed & ORBIS_PAD_BUTTON_RIGHT) {
                if (selectedRow == 0) mode = (mode + 1) % 4;
                if (selectedRow == 1 && speed < 15) speed++;
                if (selectedRow == 2) { brightness += 25; if (brightness > 255) brightness = 255; }
                if (selectedRow == 3) { presetColor = (presetColor + 1) % 6; mode = 3; }
            }
            if (pressed & ORBIS_PAD_BUTTON_LEFT) {
                if (selectedRow == 0) mode = (mode + 3) % 4;
                if (selectedRow == 1 && speed > 1) speed--;
                if (selectedRow == 2) { brightness -= 25; if (brightness < 25) brightness = 25; }
                if (selectedRow == 3) { presetColor = (presetColor + 5) % 6; mode = 3; }
            }

            // X oder Touchpad: Pause / Start
            if ((pressed & ORBIS_PAD_BUTTON_CROSS) || (pressed & ORBIS_PAD_BUTTON_TOUCH_PAD)) {
                paused = !paused;
            }
        }

        // Farbe je nach Modus berechnen
        if (mode == 0) { // Regenbogen
            hsvToRGB(hue, (uint8_t)brightness, lightColor.r, lightColor.g, lightColor.b);
            if (!paused) hue = (hue + speed) % 360;
        } else if (mode == 1) { // Pulsieren
            hsvToRGB(hue, (uint8_t)((pulseVal * brightness) / 255), lightColor.r, lightColor.g, lightColor.b);
            if (!paused) {
                pulseVal += pulseDir * (speed / 2 + 1);
                if (pulseVal <= 20) { pulseVal = 20; pulseDir = 4; hue = (hue + 45) % 360; }
                if (pulseVal >= 255) { pulseVal = 255; pulseDir = -4; }
            }
        } else if (mode == 2) { // Stroboskop
            strobeCounter++;
            if (!paused && (strobeCounter % (18 - speed) == 0)) {
                hue = (hue + 60) % 360;
            }
            if ((strobeCounter / (17 - speed)) % 2 == 0 || paused) {
                hsvToRGB(hue, (uint8_t)brightness, lightColor.r, lightColor.g, lightColor.b);
            } else {
                lightColor.r = 0; lightColor.g = 0; lightColor.b = 0;
            }
        } else { // Feste Farbe
            if (presetColor == 5) {
                lightColor.r = lightColor.g = lightColor.b = (uint8_t)brightness;
            } else {
                hsvToRGB(presetHues[presetColor], (uint8_t)brightness, lightColor.r, lightColor.g, lightColor.b);
            }
        }

        if (padHandle >= 0) {
            scePadSetLightBar(padHandle, &lightColor);
        }

        // TV-Menü zeichnen
        uint32_t* fb = buffers[frameIdx];
        drawRect(fb, 0, 0, WIDTH, HEIGHT, 16, 18, 26); // Dunkler Hintergrund

        // Obere Live-Lightbar-Vorschau
        drawBorder(fb, 360, 100, 1200, 160, 6, 255, 255, 255);
        drawRect(fb, 370, 110, 1180, 140, lightColor.r, lightColor.g, lightColor.b);

        // Menü-Box in der Mitte
        drawRect(fb, 360, 320, 1200, 620, 26, 30, 42);
        drawBorder(fb, 360, 320, 1200, 620, 4, 90, 100, 130);

        // Auswahl-Rahmen für aktive Zeile
        int rowY[4] = {370, 500, 630, 760};
        drawBorder(fb, 400, rowY[selectedRow] - 15, 1120, 105, 5, 0, 220, 255);

        // Zeile 1: Modus (4 Kästchen: Regenbogen, Pulsieren, Strobe, Feste Farbe)
        for (int m = 0; m < 4; m++) {
            int bx = 440 + (m * 265);
            if (m == mode) drawRect(fb, bx, rowY[0], 235, 75, 0, 200, 255);
            else drawRect(fb, bx, rowY[0], 235, 75, 55, 62, 82);
        }

        // Zeile 2: Geschwindigkeit (Fortschrittsbalken 1-15)
        drawRect(fb, 440, rowY[1] + 15, 1040, 45, 50, 55, 75);
        drawRect(fb, 440, rowY[1] + 15, (1040 * speed) / 15, 45, 80, 240, 140);

        // Zeile 3: Helligkeit (Fortschrittsbalken)
        drawRect(fb, 440, rowY[2] + 15, 1040, 45, 50, 55, 75);
        drawRect(fb, 440, rowY[2] + 15, (1040 * brightness) / 255, 45, 255, 200, 60);

        // Zeile 4: 6 Farb-Presets (Rot, Blau, Grün, Lila, Cyan, Weiß)
        uint8_t pColors[6][3] = {{255,30,30}, {30,90,255}, {30,230,80}, {190,40,255}, {30,230,240}, {255,255,255}};
        for (int c = 0; c < 6; c++) {
            int cx = 440 + (c * 175);
            drawRect(fb, cx, rowY[3], 150, 75, pColors[c][0], pColors[c][1], pColors[c][2]);
            if (mode == 3 && presetColor == c) {
                drawBorder(fb, cx - 6, rowY[3] - 6, 162, 87, 5, 255, 255, 255);
            }
        }

        sceVideoOutSubmitFlip(video, frameIdx, 1, 0);
        frameIdx = (frameIdx + 1) % 2;
        sceKernelUsleep(16000);
    }

    return 0;
}
