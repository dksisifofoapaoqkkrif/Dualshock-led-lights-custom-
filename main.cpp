#include <stdint.h>
#include <orbis/libkernel.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

void hueToRGB(int hue, uint8_t &r, uint8_t &g, uint8_t &b) {
    int region = hue / 60;
    int remainder = (hue % 60) * 255 / 60;

    switch (region) {
        case 0:  r = 255;             g = remainder;       b = 0;               break;
        case 1:  r = 255 - remainder; g = 255;             b = 0;               break;
        case 2:  r = 0;               g = 255;             b = remainder;       break;
        case 3:  r = 0;               g = 255 - remainder; b = 255;             break;
        case 4:  r = remainder;       g = 0;               b = 255;             break;
        default: r = 255;             g = 0;               b = 255 - remainder; break;
    }
}

int main() {
    sceUserServiceInitialize(NULL);
    scePadInit();

    int userId = 0;
    sceUserServiceGetInitialUser(&userId);

    int padHandle = scePadOpen(userId, 0, 0, NULL);
    if (padHandle < 0) {
        return -1;
    }

    OrbisPadColor lightColor;
    lightColor.a = 255;

    int hue = 0;

    while (true) {
        hueToRGB(hue, lightColor.r, lightColor.g, lightColor.b);
        scePadSetLightBar(padHandle, &lightColor);

        hue = (hue + 2) % 360;
        sceKernelUsleep(16000);
    }

    scePadClose(padHandle);
    return 0;
}
