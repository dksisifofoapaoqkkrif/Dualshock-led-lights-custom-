#include <stdint.h>
#include <stdbool.h>
#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

// Converts Hue (0-359) and Brightness (0-255) to RGB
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

void* rainbowLoop(void* arg) {
    sceUserServiceInitialize(NULL);
    scePadInit();

    int userId = 0;
    sceUserServiceGetInitialUser(&userId);

    int padHandle = scePadOpen(userId, 0, 0, NULL);
    if (padHandle < 0) {
        return NULL;
    }

    OrbisPadColor lightColor;
    lightColor.a = 255;

    OrbisPadData padData;
    uint32_t prevButtons = 0;

    int hue = 0;
    int speed = 2;          // Range: 1 (slow) to 15 (fast)
    int brightness = 255;   // Range: 30 (dim) to 255 (max)
    bool paused = false;

    while (true) {
        if (scePadReadState(padHandle, &padData) == 0) {
            uint32_t pressed = padData.buttons & ~prevButtons;
            prevButtons = padData.buttons;

            // R1: Faster | L1: Slower
            if (pressed & ORBIS_PAD_BUTTON_R1) {
                if (speed < 15) speed += 1;
            }
            if (pressed & ORBIS_PAD_BUTTON_L1) {
                if (speed > 1) speed -= 1;
            }

            // D-Pad Up: Brighter | D-Pad Down: Dimmer
            if (pressed & ORBIS_PAD_BUTTON_UP) {
                brightness += 35;
                if (brightness > 255) brightness = 255;
            }
            if (pressed & ORBIS_PAD_BUTTON_DOWN) {
                brightness -= 35;
                if (brightness < 30) brightness = 30;
            }

            // D-Pad Right / Left: Manual color step when paused
            if (pressed & ORBIS_PAD_BUTTON_RIGHT) {
                hue = (hue + 20) % 360;
            }
            if (pressed & ORBIS_PAD_BUTTON_LEFT) {
                hue = (hue + 340) % 360;
            }

            // Touchpad Click (or L3 + R3 combo in-game): Pause / Resume rainbow
            if ((pressed & ORBIS_PAD_BUTTON_TOUCH_PAD) ||
                ((padData.buttons & ORBIS_PAD_BUTTON_L3) && (pressed & ORBIS_PAD_BUTTON_R3))) {
                paused = !paused;
            }
        }

        hsvToRGB(hue, (uint8_t)brightness, lightColor.r, lightColor.g, lightColor.b);
        scePadSetLightBar(padHandle, &lightColor);

        if (!paused) {
            hue = (hue + speed) % 360;
        }

        sceKernelUsleep(16000);
    }

    scePadClose(padHandle);
    return NULL;
}

// Entry point for standalone PS4 .pkg app
int main() {
    rainbowLoop(NULL);
    return 0;
}

// Entry points for GoldHEN .prx plugin (runs in background thread)
extern "C" int module_start(size_t argc, const void* args) {
    OrbisPthread thread;
    scePthreadCreate(&thread, NULL, rainbowLoop, NULL, "DS4RainbowThread");
    return 0;
}

extern "C" int module_stop(size_t argc, const void* args) {
    return 0;
}
