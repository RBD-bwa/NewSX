#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <string>
#include <switch.h>

#define SAMPLERATE 48000
#define CHANNELCOUNT 2
#define BYTESPERSAMPLE 2

struct AppConfig {
    bool isRussian = true;
    bool categories[5] = {true, true, true, false, true}; // Politics, Games, Tech, Medicine, Updates
    int soundIndex = 0; // 0: Chime, 1: Double Beep, 2: DedSec Synth, 3: Soft Bell, 4: Silent
    int ledStyle = 0;   // 0: Pulse, 1: Fast Blink, 2: Smooth Breathe
};

// Генератор коротких звуковых сигналов уведомлений через audout
void playNotificationSound(int style) {
    if (style == 4) return;

    AudioOutBuffer audout_buf;
    AudioOutBuffer *released_buf;
    u32 data_size = SAMPLERATE * CHANNELCOUNT * BYTESPERSAMPLE / 2;
    u32 buffer_size = (data_size + 0xfff) & ~0xfff;
    s16 *buf = (s16*)aligned_alloc(0x1000, buffer_size);
    if (!buf) return;
    memset(buf, 0, buffer_size);

    int totalSamples = SAMPLERATE / 2;
    for (int i = 0; i < totalSamples; i++) {
        double t = (double)i / SAMPLERATE;
        double sample = 0.0;
        double env = 1.0 - (t / 0.5);

        if (style == 0) { // Дзинь (880Hz -> 1320Hz)
            double freq = (t < 0.15) ? 880.0 : 1318.5;
            sample = sin(2.0 * M_PI * freq * t) * env * 0.4;
        } else if (style == 1) { // Двойной бип
            bool active = (t < 0.12) || (t > 0.20 && t < 0.32);
            sample = active ? sin(2.0 * M_PI * 1046.5 * t) * 0.4 : 0.0;
        } else if (style == 2) { // DedSec Synth
            double freq = (t < 0.1) ? 440.0 : ((t < 0.25) ? 554.37 : 659.25);
            sample = (sin(2.0 * M_PI * freq * t) + 0.5 * sin(4.0 * M_PI * freq * t)) * env * 0.3;
        } else if (style == 3) { // Мягкий колокольчик
            sample = sin(2.0 * M_PI * 784.0 * t) * exp(-t * 6.0) * 0.5;
        }

        s16 val = (s16)(sample * 32767.0);
        buf[i * 2] = val;
        buf[i * 2 + 1] = val;
    }

    audout_buf.next = NULL;
    audout_buf.buffer = buf;
    audout_buf.buffer_size = buffer_size;
    audout_buf.data_size = data_size;
    audout_buf.data_offset = 0;

    audoutPlayBuffer(&audout_buf, &released_buf);
    svcSleepThread(550000000ULL);
    free(buf);
}

// Зажигаем светодиод кнопки Home на правом Joy-Con
void triggerHomeLed(int style) {
    HidsysNotificationLedPattern pattern;
    memset(&pattern, 0, sizeof(pattern));

    if (style == 0) { // Пульс
        pattern.baseMiniCycleDuration = 0x04;
        pattern.totalMiniCycles = 0x04;
        pattern.totalFullCycles = 0x02;
        pattern.startIntensity = 0x02;
        pattern.miniCycles[0].ledIntensity = 0x0F;
        pattern.miniCycles[0].transitionSteps = 0x08;
        pattern.miniCycles[0].finalStepDuration = 0x04;
        pattern.miniCycles[1].ledIntensity = 0x00;
        pattern.miniCycles[1].transitionSteps = 0x08;
        pattern.miniCycles[1].finalStepDuration = 0x04;
    } else if (style == 1) { // Быстрая вспышка
        pattern.baseMiniCycleDuration = 0x02;
        pattern.totalMiniCycles = 0x02;
        pattern.totalFullCycles = 0x04;
        pattern.startIntensity = 0x0F;
        pattern.miniCycles[0].ledIntensity = 0x0F;
        pattern.miniCycles[0].transitionSteps = 0x01;
        pattern.miniCycles[0].finalStepDuration = 0x02;
        pattern.miniCycles[1].ledIntensity = 0x00;
        pattern.miniCycles[1].transitionSteps = 0x01;
        pattern.miniCycles[1].finalStepDuration = 0x02;
    } else { // Плавное дыхание
        pattern.baseMiniCycleDuration = 0x08;
        pattern.totalMiniCycles = 0x02;
        pattern.totalFullCycles = 0x02;
        pattern.startIntensity = 0x00;
        pattern.miniCycles[0].ledIntensity = 0x0F;
        pattern.miniCycles[0].transitionSteps = 0x0F;
        pattern.miniCycles[0].finalStepDuration = 0x08;
        pattern.miniCycles[1].ledIntensity = 0x00;
        pattern.miniCycles[1].transitionSteps = 0x0F;
        pattern.miniCycles[1].finalStepDuration = 0x08;
    }

    HidsysUniquePadId padIds[10];
    s32 totalEntries = 0;
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_Handheld, padIds, 10, &totalEntries))) {
        for (int i = 0; i < totalEntries; i++) {
            hidsysSetNotificationLedPattern(&pattern, padIds[i]);
        }
    }
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_No1, padIds, 10, &totalEntries))) {
        for (int i = 0; i < totalEntries; i++) {
            hidsysSetNotificationLedPattern(&pattern, padIds[i]);
        }
    }
}

int main(int argc, char* argv[]) {
    consoleInit(NULL);
    hidsysInitialize();
    audoutInitialize();
    audoutStartAudioOut();

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    AppConfig cfg;
    int cursor = 0;
    const int maxItems = 8;

    const char* catNamesRU[5] = {"Politika (Politics)", "Igry (Games)", "Tehnika (Tech)", "Medicina (Medicine)", "Obnovleniya (Updates)"};
    const char* catNamesEN[5] = {"Politics", "Games", "Tech", "Medicine", "Updates"};

    const char* soundNamesRU[5] = {"1. Korotkiy Dzin (Chime)", "2. Dvoynoy Bip (Double Beep)", "3. DedSec Synth", "4. Myagkiy Kolokolchik (Bell)", "5. Bez zvuka (Silent)"};
    const char* soundNamesEN[5] = {"1. Short Chime", "2. Double Beep", "3. DedSec Synth", "4. Soft Bell", "5. Silent (LED Only)"};

    const char* ledNamesRU[3] = {"Puls (Pulse)", "Bystraya vspyshka (Fast Blink)", "Plavnoe dyhanie (Breathe)"};
    const char* ledNamesEN[3] = {"Pulse", "Fast Blink", "Smooth Breathe"};

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);

        if (kDown & HidNpadButton_Plus) break;
        if (kDown & HidNpadButton_Down) cursor = (cursor + 1) % maxItems;
        if (kDown & HidNpadButton_Up) cursor = (cursor - 1 + maxItems) % maxItems;

        if (kDown & HidNpadButton_A) {
            if (cursor < 5) {
                cfg.categories[cursor] = !cfg.categories[cursor];
            } else if (cursor == 5) {
                cfg.isRussian = !cfg.isRussian;
            } else if (cursor == 6) {
                cfg.soundIndex = (cfg.soundIndex + 1) % 5;
                playNotificationSound(cfg.soundIndex);
            } else if (cursor == 7) {
                cfg.ledStyle = (cfg.ledStyle + 1) % 3;
                triggerHomeLed(cfg.ledStyle);
            }
        }

        if (kDown & HidNpadButton_Y) {
            triggerHomeLed(cfg.ledStyle);
            playNotificationSound(cfg.soundIndex);
        }

        consoleClear();
        printf("\x1b[1;36m====================================================\x1b[0m\n");
        printf("\x1b[1;32m   NewSX v0.1  |  Smart News & Home LED Notifier\x1b[0m\n");
        printf("\x1b[1;36m====================================================\x1b[0m\n\n");

        if (cfg.isRussian) {
            printf("Vyberi rubriki novostey i nastroyki (Knopka [A]):\n\n");
        } else {
            printf("Select news categories & notification settings ([A]):\n\n");
        }

        for (int i = 0; i < 5; i++) {
            printf(" %s [%c] %s\n",
                (cursor == i) ? "\x1b[1;33m>\x1b[0m" : " ",
                cfg.categories[i] ? 'X' : ' ',
                cfg.isRussian ? catNamesRU[i] : catNamesEN[i]);
        }

        printf("\n----------------------------------------------------\n");
        printf(" %s %s: \x1b[1;36m%s\x1b[0m\n",
            (cursor == 5) ? "\x1b[1;33m>\x1b[0m" : " ",
            cfg.isRussian ? "Yazyk (Language)" : "Language",
            cfg.isRussian ? "RU (Russkiy)" : "EN (English)");

        printf(" %s %s: \x1b[1;35m%s\x1b[0m\n",
            (cursor == 6) ? "\x1b[1;33m>\x1b[0m" : " ",
            cfg.isRussian ? "Zvuk uvedomleniya" : "Notification Sound",
            cfg.isRussian ? soundNamesRU[cfg.soundIndex] : soundNamesEN[cfg.soundIndex]);

        printf(" %s %s: \x1b[1;34m%s\x1b[0m\n",
            (cursor == 7) ? "\x1b[1;33m>\x1b[0m" : " ",
            cfg.isRussian ? "Podsvetka knopki HOME" : "HOME Button LED",
            cfg.isRussian ? ledNamesRU[cfg.ledStyle] : ledNamesEN[cfg.ledStyle]);

        printf("\n====================================================\n");
        if (cfg.isRussian) {
            printf(" [A] Izmenit / Proslushat   [Y] TEST SVETA I ZVUKA\n");
            printf(" [+] Vyhod v menyu\n");
        } else {
            printf(" [A] Toggle / Preview       [Y] TEST LED & SOUND\n");
            printf(" [+] Exit\n");
        }

        consoleUpdate(NULL);
    }

    audoutStopAudioOut();
    audoutExit();
    hidsysExit();
    consoleExit(NULL);
    return 0;
}
