#include <switch.h>
#include <curl/curl.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <sys/stat.h>
#include <string>

#define INNER_HEAP_SIZE 0x200000
#define SAMPLERATE 48000

extern "C" {
    u32 __nx_applet_type = AppletType_None;
    u32 __nx_fs_num_sessions = 1;

    void __libnx_initheap(void) {
        static char inner_heap[INNER_HEAP_SIZE];
        extern char* fake_heap_start;
        extern char* fake_heap_end;
        fake_heap_start = inner_heap;
        fake_heap_end   = inner_heap + sizeof(inner_heap);
    }

    void __appInit(void) {
        smInitialize();
        fsInitialize();
        fsdevMountSdmc();
        nifmInitialize(NifmServiceType_User);

        static const SocketInitConfig sockCfg = {
            .tcp_tx_buf_size     = 0x8000,
            .tcp_rx_buf_size     = 0x10000,
            .tcp_tx_buf_max_size = 0x10000,
            .tcp_rx_buf_max_size = 0x20000,
            .udp_tx_buf_size     = 0x2400,
            .udp_rx_buf_size     = 0xA500,
            .sb_efficiency       = 1,
            .num_bsd_sessions    = 1,
            .bsd_service_type    = BsdServiceType_User,
        };
        socketInitialize(&sockCfg);
        hidsysInitialize();
    }

    void __appExit(void) {
        hidsysExit();
        socketExit();
        nifmExit();
        fsdevUnmountAll();
        fsExit();
        smExit();
    }
}

static size_t writeCb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    ((std::string*)userdata)->append((char*)ptr, size * nmemb);
    return size * nmemb;
}

static void triggerHomeLed(void) {
    HidsysNotificationLedPattern pattern;
    memset(&pattern, 0, sizeof(pattern));
    pattern.baseMiniCycleDuration = 0x04;
    pattern.totalMiniCycles = 0x04;
    pattern.totalFullCycles = 0x04;
    pattern.startIntensity = 0x02;
    pattern.miniCycles[0] = {0x0F, 0x08, 0x04};
    pattern.miniCycles[1] = {0x00, 0x08, 0x04};

    u64 timeout = 4000000000ULL; // 4 секунды свечения
    HidsysUniquePadId pads[16];
    s32 count = 0;

    if (R_SUCCEEDED(hidsysGetUniquePadIds(pads, 16, &count))) {
        for (s32 i = 0; i < count; i++) {
            hidsysSetNotificationLedPatternWithTimeout(&pattern, pads[i], timeout);
        }
    }
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_Handheld, pads, 16, &count))) {
        for (s32 i = 0; i < count; i++) {
            hidsysSetNotificationLedPatternWithTimeout(&pattern, pads[i], timeout);
        }
    }
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_No1, pads, 16, &count))) {
        for (s32 i = 0; i < count; i++) {
            hidsysSetNotificationLedPatternWithTimeout(&pattern, pads[i], timeout);
        }
    }
}

static void playChime(void) {
    if (R_FAILED(audoutInitialize())) return;
    if (R_FAILED(audoutStartAudioOut())) {
        audoutExit();
        return;
    }

    AudioOutBuffer audout_buf, *released_buf;
    u32 data_size = SAMPLERATE * 2 * 2 / 2;
    u32 buffer_size = (data_size + 0xfff) & ~0xfff;
    s16* buf = (s16*)aligned_alloc(0x1000, buffer_size);
    if (buf) {
        memset(buf, 0, buffer_size);
        for (int i = 0; i < SAMPLERATE / 2; i++) {
            double t = (double)i / SAMPLERATE;
            double env = 1.0 - (t / 0.5);
            double sample = sin(2.0 * M_PI * ((t < 0.15) ? 880.0 : 1318.5) * t) * env * 0.4;
            s16 val = (s16)(sample * 32767.0);
            buf[i * 2] = buf[i * 2 + 1] = val;
        }
        audout_buf = {NULL, buf, buffer_size, data_size, 0};
        audoutPlayBuffer(&audout_buf, &released_buf);
        svcSleepThread(550000000ULL);
        free(buf);
    }

    audoutStopAudioOut();
    audoutExit();
}

static void triggerRumble(void) {
    if (R_FAILED(hidInitialize())) return;

    HidVibrationDeviceHandle vib[2][2];
    hidInitializeVibrationDevices(vib[0], 2, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld);
    hidInitializeVibrationDevices(vib[1], 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual);

    HidVibrationValue pulse = {0.45f, 160.0f, 0.35f, 320.0f};
    HidVibrationValue stop  = {0.0f,  160.0f, 0.0f,  320.0f};
    HidVibrationValue vals[2]  = {pulse, pulse};
    HidVibrationValue zeros[2] = {stop, stop};

    hidSendVibrationValues(vib[0], vals, 2);
    hidSendVibrationValues(vib[1], vals, 2);
    svcSleepThread(180000000ULL);
    hidSendVibrationValues(vib[0], zeros, 2);
    hidSendVibrationValues(vib[1], zeros, 2);
    svcSleepThread(90000000ULL);
    hidSendVibrationValues(vib[0], vals, 2);
    hidSendVibrationValues(vib[1], vals, 2);
    svcSleepThread(180000000ULL);
    hidSendVibrationValues(vib[0], zeros, 2);
    hidSendVibrationValues(vib[1], zeros, 2);

    hidExit();
}

static void triggerBackgroundAlert(void) {
    triggerHomeLed();
    playChime();
    triggerRumble();
}

static std::string fetchFirstTitle(void) {
    std::string url = std::string("https://") + "rssexport.rbc.ru" + "/rbcnews/news/30/full.rss";
    CURL* curl = curl_easy_init();
    if (!curl) return "";
    std::string xml;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &xml);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || xml.empty()) return "";
    size_t item = xml.find("<item>");
    if (item == std::string::npos) return "";
    size_t ts = xml.find("<title", item);
    if (ts == std::string::npos) return "";
    size_t gt = xml.find('>', ts);
    size_t te = xml.find("</title>", gt);
    if (gt == std::string::npos || te == std::string::npos) return "";
    return xml.substr(gt + 1, te - gt - 1);
}

static std::string loadLastTitle(void) {
    FILE* f = fopen("sdmc:/config/NewSX/last_bg.txt", "r");
    if (!f) return "";
    char buf[512] = {0};
    fgets(buf, sizeof(buf) - 1, f);
    fclose(f);
    return std::string(buf);
}

static void saveLastTitle(const std::string& t) {
    mkdir("sdmc:/config", 0777);
    mkdir("sdmc:/config/NewSX", 0777);
    FILE* f = fopen("sdmc:/config/NewSX/last_bg.txt", "w");
    if (f) {
        fprintf(f, "%s", t.c_str());
        fclose(f);
    }
}

int main(int argc, char* argv[]) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    svcSleepThread(15000000000ULL);

    while (appletMainLoop()) {
        std::string title = fetchFirstTitle();
        if (!title.empty()) {
            std::string prev = loadLastTitle();
            if (title != prev) {
                saveLastTitle(title);
                triggerBackgroundAlert();
            }
        }
        svcSleepThread(180000000000ULL);
    }

    curl_global_cleanup();
    return 0;
}
