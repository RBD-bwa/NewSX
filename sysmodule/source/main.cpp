#include <switch.h>
#include <curl/curl.h>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <string>

#define INNER_HEAP_SIZE 0x200000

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

static void setHomeLed(bool enable, u8 cycles) {
    HidsysNotificationLedPattern pattern;
    memset(&pattern, 0, sizeof(pattern));
    if (enable) {
        pattern.baseMiniCycleDuration = 0x8;
        pattern.totalMiniCycles = 0x2;
        pattern.totalFullCycles = cycles;
        pattern.startIntensity = 0x2;
        pattern.miniCycles[0].ledIntensity = 0xF;
        pattern.miniCycles[0].transitionSteps = 0xF;
        pattern.miniCycles[1].ledIntensity = 0x2;
        pattern.miniCycles[1].transitionSteps = 0xF;
    }

    HidsysUniquePadId pads[16];
    s32 count = 0;
    Result rc = hidsysGetUniquePadIds(pads, 16, &count);
    char lbuf[96];
    snprintf(lbuf, sizeof(lbuf), "LED rc=0x%x count=%d", rc, count);
    writeLog(lbuf);

    if (R_SUCCEEDED(rc)) {
        for (s32 i = 0; i < count; i++) {
            hidsysSetNotificationLedPattern(&pattern, pads[i]);
        }
    }
}


static size_t writeCb(void* ptr, size_t size, size_t nmemb, void* userdata) {
    ((std::string*)userdata)->append((char*)ptr, size * nmemb);
    return size * nmemb;
}

static void setHomeLed(bool enable, u8 cycles) {
    HidsysNotificationLedPattern pattern;
    memset(&pattern, 0, sizeof(pattern));
    if (enable) {
        pattern.baseMiniCycleDuration = 0x8;
        pattern.totalMiniCycles = 0x2;
        pattern.totalFullCycles = cycles;
        pattern.startIntensity = 0x2;
        pattern.miniCycles[0].ledIntensity = 0xF;
        pattern.miniCycles[0].transitionSteps = 0xF;
        pattern.miniCycles[1].ledIntensity = 0x2;
        pattern.miniCycles[1].transitionSteps = 0xF;
    }

        HidsysUniquePadId pads[4];
    s32 count = 0;
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_No1, pads, 4, &count))) {
        for (s32 i = 0; i < count; i++) {
            hidsysSetNotificationLedPattern(&pattern, pads[i]);
        }
    }
         count = 0;
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_Handheld, pads, 4, &count))) {
        for (s32 i = 0; i < count; i++) {
            hidsysSetNotificationLedPattern(&pattern, pads[i]);
        }
    }
}

static std::string fetchFirstTitle(const char* url) { 
    CURL* curl = curl_easy_init();
    if (!curl) {
        writeLog("curl_easy_init failed");
        return "";
    }
    std::string xml;
    curl_easy_setopt(curl, CURLOPT_URL, url);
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

    char info[256];
    snprintf(info, sizeof(info), "curl=%d (%s) len=%zu", (int)res, curl_easy_strerror(res), xml.size());
    writeLog(info);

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
    FILE* f = fopen("sdmc:/config/NewSX/last_led.txt", "r");
    if (!f) return "";
    char buf[512] = {0};
    fgets(buf, sizeof(buf) - 1, f);
    fclose(f);
    return std::string(buf);
}

static void saveLastTitle(const std::string& t) {
    mkdir("sdmc:/config", 0777);
    mkdir("sdmc:/config/NewSX", 0777);
    FILE* f = fopen("sdmc:/config/NewSX/last_led.txt", "w");
    if (f) {
        fprintf(f, "%s", t.c_str());
        fclose(f);
    }
}

int main(int argc, char* argv[]) {
    writeLog("NewSX LED started");
    setHomeLed(true, 2); // 2 тестовых вспышки сразу при старте модуля

    curl_global_init(CURL_GLOBAL_DEFAULT);
    svcSleepThread(15000000000ULL);

    while (appletMainLoop()) {
    std::string title = fetchFirstTitle("https://rssexport.rbc.ru/rbcnews/news/30/full.rss");

        if (!title.empty()) {
            writeLog("Title parsed OK");
            std::string prev = loadLastTitle();
            if (title != prev) {
                saveLastTitle(title);
                setHomeLed(true, 0);
            }
        }
        svcSleepThread(180000000000ULL);
    }

    curl_global_cleanup();
    return 0;
}
