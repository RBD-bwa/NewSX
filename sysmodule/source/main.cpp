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

struct BgConfig {
    bool isRussian = true;
    bool categories[5] = {true, true, true, false, true};
    int soundIndex = 0;
    int ledStyle = 0;
    int vibStyle = 0;
};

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

static BgConfig loadBgConfig(void) {
    BgConfig cfg;
    FILE* f = fopen("sdmc:/config/NewSX/config.ini", "r");
    if (!f) return cfg;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        int val = 0, c[5] = {0};
        if (sscanf(line, "lang=%d", &val) == 1) cfg.isRussian = (val == 1);
        else if (sscanf(line, "cat=%d,%d,%d,%d,%d", &c[0], &c[1], &c[2], &c[3], &c[4]) == 5) {
            for (int i = 0; i < 5; i++) cfg.categories[i] = (c[i] != 0);
        }
        else if (sscanf(line, "sound=%d", &val) == 1) cfg.soundIndex = val % 5;
        else if (sscanf(line, "led=%d", &val) == 1) cfg.ledStyle = val % 3;
        else if (sscanf(line, "vib=%d", &val) == 1) cfg.vibStyle = val % 6;
    }
    fclose(f);
    return cfg;
}

static size_t writeCb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    ((std::string*)userdata)->append((char*)ptr, size * nmemb);
    return size * nmemb;
}

static void triggerHomeLed(int style) {
    HidsysNotificationLedPattern p;
    memset(&p, 0, sizeof(p));
    if (style == 0) {
        p.baseMiniCycleDuration = 0x04; p.totalMiniCycles = 0x04; p.totalFullCycles = 0x04; p.startIntensity = 0x02;
        p.miniCycles[0] = {0x0F, 0x08, 0x04}; p.miniCycles[1] = {0x00, 0x08, 0x04};
    } else if (style == 1) {
        p.baseMiniCycleDuration = 0x02; p.totalMiniCycles = 0x02; p.totalFullCycles = 0x06; p.startIntensity = 0x0F;
        p.miniCycles[0] = {0x0F, 0x01, 0x02}; p.miniCycles[1] = {0x00, 0x01, 0x02};
    } else {
        p.baseMiniCycleDuration = 0x08; p.totalMiniCycles = 0x02; p.totalFullCycles = 0x04; p.startIntensity = 0x00;
        p.miniCycles[0] = {0x0F, 0x0F, 0x08}; p.miniCycles[1] = {0x00, 0x0F, 0x08};
    }

    u64 timeout = 4000000000ULL;
    HidsysUniquePadId pads[16];
    s32 count = 0;
    if (R_SUCCEEDED(hidsysGetUniquePadIds(pads, 16, &count))) {
        for (s32 i = 0; i < count; i++) hidsysSetNotificationLedPatternWithTimeout(&p, pads[i], timeout);
    }
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_No1, pads, 16, &count))) {
        for (s32 i = 0; i < count; i++) hidsysSetNotificationLedPatternWithTimeout(&p, pads[i], timeout);
    }
}
static void triggerSyncAlert(const BgConfig& cfg) {
    triggerHomeLed(cfg.ledStyle);

    bool hasAudio = false;
    AudioOutBuffer audout_buf, *released_buf;
    s16* buf = NULL;
    if (cfg.soundIndex != 4 && R_SUCCEEDED(audoutInitialize())) {
        if (R_SUCCEEDED(audoutStartAudioOut())) {
            u32 data_size = SAMPLERATE * 2 * 2 / 2;
            u32 buffer_size = (data_size + 0xfff) & ~0xfff;
            buf = (s16*)aligned_alloc(0x1000, buffer_size);
            if (buf) {
                memset(buf, 0, buffer_size);
                for (int i = 0; i < SAMPLERATE / 2; i++) {
                    double t = (double)i / SAMPLERATE, sample = 0.0, env = 1.0 - (t / 0.5);
                    if (cfg.soundIndex == 0) sample = sin(2.0 * M_PI * ((t < 0.15) ? 880.0 : 1318.5) * t) * env * 0.45;
                    else if (cfg.soundIndex == 1) sample = ((t < 0.12) || (t > 0.20 && t < 0.32)) ? sin(2.0 * M_PI * 1046.5 * t) * 0.45 : 0.0;
                    else if (cfg.soundIndex == 2) {
                        double f = (t < 0.1) ? 440.0 : ((t < 0.25) ? 554.37 : 659.25);
                        sample = (sin(2.0 * M_PI * f * t) + 0.5 * sin(4.0 * M_PI * f * t)) * env * 0.35;
                    } else if (cfg.soundIndex == 3) sample = sin(2.0 * M_PI * 784.0 * t) * exp(-t * 6.0) * 0.55;
                    s16 val = (s16)(sample * 32767.0);
                    buf[i * 2] = buf[i * 2 + 1] = val;
                }
                audout_buf = {NULL, buf, buffer_size, data_size, 0};
                hasAudio = true;
            } else {
                audoutStopAudioOut();
                audoutExit();
            }
        } else {
            audoutExit();
        }
    }

    bool hasHid = (cfg.vibStyle != 5 && R_SUCCEEDED(hidInitialize()));
    HidVibrationDeviceHandle vib[2][2];
    if (hasHid) {
        hidInitializeVibrationDevices(vib[0], 2, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld);
        hidInitializeVibrationDevices(vib[1], 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual);
    }

    auto sendAll = [&](HidVibrationValue v) {
        if (!hasHid) return;
        HidVibrationValue vals[2] = {v, v};
        hidSendVibrationValues(vib[0], vals, 2);
        hidSendVibrationValues(vib[1], vals, 2);
    };
    HidVibrationValue stop = {0.0f, 160.0f, 0.0f, 320.0f};

    if (hasAudio) audoutPlayBuffer(&audout_buf, &released_buf);

    if (cfg.vibStyle == 0) {
        HidVibrationValue click = {0.85f, 320.0f, 0.85f, 320.0f};
        sendAll(click); svcSleepThread(60000000ULL);
        sendAll(stop);  if (hasAudio) svcSleepThread(490000000ULL);
    } else if (cfg.vibStyle == 1) {
        HidVibrationValue p = {0.55f, 160.0f, 0.45f, 320.0f};
        sendAll(p);    svcSleepThread(180000000ULL);
        sendAll(stop); svcSleepThread(90000000ULL);
        sendAll(p);    svcSleepThread(180000000ULL);
        sendAll(stop); if (hasAudio) svcSleepThread(100000000ULL);
    } else if (cfg.vibStyle == 2) {
        HidVibrationValue strong = {0.85f, 160.0f, 0.70f, 320.0f};
        sendAll(strong); svcSleepThread(1200000000ULL);
        sendAll(stop);
    } else if (cfg.vibStyle == 3) {
        HidVibrationValue knock = {0.75f, 160.0f, 0.60f, 320.0f};
        for (int k = 0; k < 3; k++) {
            sendAll(knock); svcSleepThread(140000000ULL);
            sendAll(stop);  svcSleepThread(100000000ULL);
        }
    } else if (cfg.vibStyle == 4) {
        HidVibrationValue soft = {0.35f, 160.0f, 0.25f, 320.0f};
        sendAll(soft); svcSleepThread(450000000ULL);
        sendAll(stop); svcSleepThread(150000000ULL);
        sendAll(soft); svcSleepThread(450000000ULL);
        sendAll(stop);
    } else if (hasAudio) {
        svcSleepThread(550000000ULL);
    }

    if (hasHid) hidExit();
    if (hasAudio) {
        free(buf);
        audoutStopAudioOut();
        audoutExit();
    }
}

static std::string fetchCategoryTitle(bool isRussian, int cat) {
    std::string urlsRU[5] = {
        std::string("https://") + "rssexport.rbc.ru" + "/rbcnews/news/30/full.rss",
        std::string("https://") + "www.igromania.ru" + "/rss/news.xml",
        std::string("https://") + "3dnews.ru" + "/news/rss/",
        std::string("https://") + "naked-science.ru" + "/article/medicine/feed",
        std::string("https://") + "4pda.to" + "/feed/"
    };
    std::string urlsEN[5] = {
        std::string("http://") + "feeds.bbci.co.uk" + "/news/world/rss.xml",
        std::string("https://") + "nintendolife.com" + "/feeds/latest",
        std::string("https://") + "theverge.com" + "/rss/index.xml",
        std::string("https://") + "medicalnewstoday.com" + "/rss",
        std::string("https://") + "gbatemp.net" + "/forums/nintendo-switch.283/index.rss"
    };
    std::string url = isRussian ? urlsRU[cat] : urlsEN[cat];
    CURL* curl = curl_easy_init();
    if (!curl) return "";
    std::string xml;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &xml);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 8L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || xml.empty()) return "";
    size_t item = xml.find("<item");
    if (item == std::string::npos) return "";
    size_t ts = xml.find("<title", item);
    if (ts == std::string::npos) return "";
    size_t gt = xml.find('>', ts);
    size_t te = xml.find("</title>", gt);
    if (gt == std::string::npos || te == std::string::npos) return "";
    return xml.substr(gt + 1, te - gt - 1);
}

static std::string loadCatTitle(int cat) {
    char path[128];
    snprintf(path, sizeof(path), "sdmc:/config/NewSX/last_%d.txt", cat);
    FILE* f = fopen(path, "r");
    if (!f) return "";
    char buf[512] = {0};
    fgets(buf, sizeof(buf) - 1, f);
    fclose(f);
    return std::string(buf);
}

static void saveCatTitle(int cat, const std::string& t) {
    mkdir("sdmc:/config", 0777);
    mkdir("sdmc:/config/NewSX", 0777);
    char path[128];
    snprintf(path, sizeof(path), "sdmc:/config/NewSX/last_%d.txt", cat);
    FILE* f = fopen(path, "w");
    if (f) {
        fprintf(f, "%s", t.c_str());
        fclose(f);
    }
}

int main(int argc, char* argv[]) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    svcSleepThread(10000000000ULL);

    while (appletMainLoop()) {
        BgConfig cfg = loadBgConfig();
        bool anyNew = false;
        for (int i = 0; i < 5; i++) {
            if (!cfg.categories[i]) continue;
            std::string title = fetchCategoryTitle(cfg.isRussian, i);
            if (!title.empty()) {
                std::string prev = loadCatTitle(i);
                if (title != prev) {
                    saveCatTitle(i, title);
                    anyNew = true;
                }
            }
        }
        if (anyNew) triggerSyncAlert(cfg);
        svcSleepThread(90000000000ULL);
    }

    curl_global_cleanup();
    return 0;
}
