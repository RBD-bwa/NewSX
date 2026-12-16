#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include <string>
#include <curl/curl.h>
#include <switch.h>

#define SAMPLERATE 48000
#define INNER_HEAP_SIZE 0x80000 // 512 КБ ОЗУ для фонового модуля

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


struct BgConfig {
    bool isRussian = true;
    bool categories[5] = {true, true, true, false, true};
    int soundIndex = 0;
    int ledStyle = 0;
    std::string lastHeadline = "";
};

void loadBgConfig(BgConfig& cfg) {
    FILE* f = fopen("sdmc:/config/NewSX/config.ini", "r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        int val = 0, c[5] = {0};
        if (sscanf(line, "lang=%d", &val) == 1) cfg.isRussian = (val == 1);
        else if (sscanf(line, "cat=%d,%d,%d,%d,%d", &c[0], &c[1], &c[2], &c[3], &c[4]) == 5) {
            for (int i = 0; i < 5; i++) cfg.categories[i] = (c[i] != 0);
        }
        else if (sscanf(line, "sound=%d", &val) == 1) cfg.soundIndex = val % 5;
        else if (sscanf(line, "led=%d", &val) == 1) cfg.ledStyle = val % 3;
        else if (strncmp(line, "last=", 5) == 0) {
            cfg.lastHeadline = line + 5;
            while (!cfg.lastHeadline.empty() && (cfg.lastHeadline.back() == '\n' || cfg.lastHeadline.back() == '\r'))
                cfg.lastHeadline.pop_back();
        }
    }
    fclose(f);
}

void saveBgState(const BgConfig& cfg, int cat, const std::string& newTitle) {
    mkdir("sdmc:/config", 0777);
    mkdir("sdmc:/config/NewSX", 0777);
    FILE* f = fopen("sdmc:/config/NewSX/config.ini", "w");
    if (f) {
        fprintf(f, "lang=%d\ncat=%d,%d,%d,%d,%d\nsound=%d\nled=%d\nlast=%s\n",
            cfg.isRussian ? 1 : 0,
            cfg.categories[0], cfg.categories[1], cfg.categories[2], cfg.categories[3], cfg.categories[4],
            cfg.soundIndex, cfg.ledStyle, newTitle.c_str());
        fclose(f);
    }
    FILE* fa = fopen("sdmc:/config/NewSX/alert.txt", "w");
    if (fa) {
        fprintf(fa, "%d|%s\n", cat, newTitle.c_str());
        fclose(fa);
    }    mkdir("sdmc:/config/ultrahand", 0777);
    mkdir("sdmc:/config/ultrahand/notifications", 0777);
    std::string safeTitle = newTitle;
    for (char& ch : safeTitle) {
        if (ch == '"' || ch == '\\') ch = '\'';
        if (ch == '\n' || ch == '\r') ch = ' ';
    }
    char notifyPath[128];
    snprintf(notifyPath, sizeof(notifyPath),
             "sdmc:/config/ultrahand/notifications/NewSX-%llu.notify",
             (unsigned long long)svcGetSystemTick());
    FILE* fn = fopen(notifyPath, "w");
    if (fn) {
        fprintf(fn,
            "{\n"
            "  \"text\": \"%s\",\n"
            "  \"font_size\": 24,\n"
            "  \"split_type\": \"word\",\n"
            "  \"alignment\": \"left\",\n"
            "  \"duration\": 4000,\n"
            "  \"title\": \"NewSX\",\n"
            "  \"show_time\": \"true\",\n"
            "  \"priority\": 20,\n"
            "  \"live\": false\n"
            "}\n",
            safeTitle.c_str());
        fclose(fn);
    }

}

size_t bgWriteCb(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    std::string* str = (std::string*)userp;
    if (str->size() < 32768) str->append((char*)contents, total);
    return total;
}

std::string fetchFirstTitle(const char* url) {
    CURL* curl = curl_easy_init();
    std::string xml;
    if (!curl) return "";
        curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, bgWriteCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &xml);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
        CURLcode res = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);

    FILE* fd = fopen("sdmc:/config/NewSX/bg_debug.txt", "a");
    if (fd) {
        fprintf(fd, "URL: %s | curl=%d (%s) | http=%ld | len=%zu | head=%.100s\n",
                url, (int)res, curl_easy_strerror(res), httpCode, xml.size(), xml.c_str());
        fclose(fd);
    }
    size_t item = xml.find("<item>");
    if (item == std::string::npos) return "";
    size_t ts = xml.find("<title", item);

    if (ts == std::string::npos) return "";
    ts = xml.find(">", ts);
    if (ts == std::string::npos) return "";
    ts++;
    size_t te = xml.find("</title>", ts);
    if (te == std::string::npos) return "";
    std::string raw = xml.substr(ts, te - ts);
    size_t cdata = raw.find("<![CDATA[");
    if (cdata != std::string::npos) {
        raw = raw.substr(cdata + 9);
        size_t cend = raw.find("]]>");
        if (cend != std::string::npos) raw = raw.substr(0, cend);
    }
    return raw;
}

void triggerBgAlert(int soundIndex, int ledStyle) {
    HidsysNotificationLedPattern p;
    memset(&p, 0, sizeof(p));
    if (ledStyle == 0) {
        p.baseMiniCycleDuration = 0x04; p.totalMiniCycles = 0x04; p.totalFullCycles = 0x03; p.startIntensity = 0x02;
        p.miniCycles[0] = {0x0F, 0x08, 0x04}; p.miniCycles[1] = {0x00, 0x08, 0x04};
    } else if (ledStyle == 1) {
        p.baseMiniCycleDuration = 0x02; p.totalMiniCycles = 0x02; p.totalFullCycles = 0x05; p.startIntensity = 0x0F;
        p.miniCycles[0] = {0x0F, 0x01, 0x02}; p.miniCycles[1] = {0x00, 0x01, 0x02};
    } else {
        p.baseMiniCycleDuration = 0x08; p.totalMiniCycles = 0x02; p.totalFullCycles = 0x03; p.startIntensity = 0x00;
        p.miniCycles[0] = {0x0F, 0x0F, 0x08}; p.miniCycles[1] = {0x00, 0x0F, 0x08};
    }
    HidsysUniquePadId ids[10];
    s32 total = 0;
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_Handheld, ids, 10, &total)))
        for (int i = 0; i < total; i++) hidsysSetNotificationLedPattern(&p, ids[i]);
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_No1, ids, 10, &total)))
        for (int i = 0; i < total; i++) hidsysSetNotificationLedPattern(&p, ids[i]);

        if (soundIndex == 4) return;
    if (R_FAILED(audoutInitialize())) return;
    if (R_FAILED(audoutStartAudioOut())) {
        audoutExit();
        return;
    }

    AudioOutBuffer audout_buf, *released_buf;
    u32 data_size = SAMPLERATE * 2 * 2 / 2;
    u32 buffer_size = (data_size + 0xfff) & ~0xfff;
    s16 *buf = (s16*)aligned_alloc(0x1000, buffer_size);
    if (!buf) {
        audoutStopAudioOut();
        audoutExit();
        return;
    }
    memset(buf, 0, buffer_size);
    for (int i = 0; i < SAMPLERATE / 2; i++) {
        double t = (double)i / SAMPLERATE, sample = 0.0, env = 1.0 - (t / 0.5);
        if (soundIndex == 0) sample = sin(2.0 * M_PI * ((t < 0.15) ? 880.0 : 1318.5) * t) * env * 0.4;
        else if (soundIndex == 1) sample = ((t < 0.12) || (t > 0.20 && t < 0.32)) ? sin(2.0 * M_PI * 1046.5 * t) * 0.4 : 0.0;
        else if (soundIndex == 2) {
            double f = (t < 0.1) ? 440.0 : ((t < 0.25) ? 554.37 : 659.25);
            sample = (sin(2.0 * M_PI * f * t) + 0.5 * sin(4.0 * M_PI * f * t)) * env * 0.3;
        } else if (soundIndex == 3) sample = sin(2.0 * M_PI * 784.0 * t) * exp(-t * 6.0) * 0.5;
        s16 val = (s16)(sample * 32767.0);
        buf[i * 2] = buf[i * 2 + 1] = val;
    }
    audout_buf = {NULL, buf, buffer_size, data_size, 0};
    audoutPlayBuffer(&audout_buf, &released_buf);
    svcSleepThread(550000000ULL);
    free(buf);
    audoutStopAudioOut();
    audoutExit();
}


int main(int argc, char* argv[]) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    svcSleepThread(15000000000ULL); // Ждём 15 сек после старта консоли

    std::string urlsRU[5] = {
        std::string("https://") + "rssexport.rbc.ru" + "/rbcnews/news/30/full.rss",
        std::string("https://") + "igromania.ru" + "/rss/news.xml",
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

    while (true) {
        BgConfig cfg;
        loadBgConfig(cfg);

        for (int i = 0; i < 5; i++) {
            if (!cfg.categories[i]) continue;
            std::string url = cfg.isRussian ? urlsRU[i] : urlsEN[i];
            std::string title = fetchFirstTitle(url.c_str());
            if (!title.empty() && title != cfg.lastHeadline) {
                cfg.lastHeadline = title;
                saveBgState(cfg, i, title);
                triggerBgAlert(cfg.soundIndex, cfg.ledStyle);
                break;
            }
        }
        svcSleepThread(300000000000ULL); // Проверка каждые 5 минут
    }

    curl_global_cleanup();
    return 0;
}
