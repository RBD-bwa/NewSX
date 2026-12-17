#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include <vector>
#include <string>
#include <algorithm>
#include <curl/curl.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <SDL2/SDL_image.h>
#include <switch.h>
#include "font_ttf.h"

#define SCREEN_W 1280
#define SCREEN_H 720
#define SAMPLERATE 48000

struct AppConfig {
    bool isRussian = true;
    bool categories[5] = {true, true, true, false, true};
    int soundIndex = 0;
    int ledStyle = 0;
    int vibStyle = 0;
    std::string lastHeadline = "";
};

struct NewsItem {
    int category;
    std::string title;
    std::string summary;
    std::string imageUrl;
};

static HidVibrationDeviceHandle g_vibHandles[2][2];
static bool g_vibReady = false;

void initRumble(void) {
    hidInitializeVibrationDevices(g_vibHandles[0], 2, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld);
    hidInitializeVibrationDevices(g_vibHandles[1], 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual);
    g_vibReady = true;
}

void triggerNotificationRumble(int style) {
    if (!g_vibReady || style == 5) return;
    auto sendAll = [&](HidVibrationValue v) {
        HidVibrationValue vals[2] = {v, v};
        hidSendVibrationValues(g_vibHandles[0], vals, 2);
        hidSendVibrationValues(g_vibHandles[1], vals, 2);
    };
    HidVibrationValue stop = {0.0f, 160.0f, 0.0f, 320.0f};

    if (style == 0) {
        HidVibrationValue click = {0.85f, 320.0f, 0.85f, 320.0f};
        sendAll(click); svcSleepThread(60000000ULL);
        sendAll(stop);
    } else if (style == 1) {
        HidVibrationValue p = {0.55f, 160.0f, 0.45f, 320.0f};
        sendAll(p); svcSleepThread(180000000ULL);
        sendAll(stop); svcSleepThread(90000000ULL);
        sendAll(p); svcSleepThread(180000000ULL);
        sendAll(stop);
    } else if (style == 2) {
        HidVibrationValue strong = {0.85f, 160.0f, 0.70f, 320.0f};
        sendAll(strong);
        svcSleepThread(1200000000ULL);
        sendAll(stop);
    } else if (style == 3) {
        HidVibrationValue knock = {0.75f, 160.0f, 0.60f, 320.0f};
        for (int k = 0; k < 3; k++) {
            sendAll(knock); svcSleepThread(140000000ULL);
            sendAll(stop);  svcSleepThread(100000000ULL);
        }
    } else if (style == 4) {
        HidVibrationValue soft = {0.35f, 160.0f, 0.25f, 320.0f};
        sendAll(soft); svcSleepThread(450000000ULL);
        sendAll(stop); svcSleepThread(150000000ULL);
        sendAll(soft); svcSleepThread(450000000ULL);
        sendAll(stop);
    }
}

void saveConfig(const AppConfig& cfg) {
    mkdir("sdmc:/config", 0777);
    mkdir("sdmc:/config/NewSX", 0777);
    FILE* f = fopen("sdmc:/config/NewSX/config.ini", "w");
    if (!f) return;
    fprintf(f, "lang=%d\ncat=%d,%d,%d,%d,%d\nsound=%d\nled=%d\nvib=%d\nlast=%s\n",
        cfg.isRussian ? 1 : 0,
        cfg.categories[0], cfg.categories[1], cfg.categories[2], cfg.categories[3], cfg.categories[4],
        cfg.soundIndex, cfg.ledStyle, cfg.vibStyle, cfg.lastHeadline.c_str());
    fclose(f);
}

void loadConfig(AppConfig& cfg) {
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
        else if (sscanf(line, "vib=%d", &val) == 1) cfg.vibStyle = val % 6;
        else if (strncmp(line, "last=", 5) == 0) {
            cfg.lastHeadline = line + 5;
            while (!cfg.lastHeadline.empty() && (cfg.lastHeadline.back() == '\n' || cfg.lastHeadline.back() == '\r'))
                cfg.lastHeadline.pop_back();
        }
    }
    fclose(f);
}

size_t curlWriteCb(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    std::string* str = (std::string*)userp;
    if (str->size() < 262144) str->append((char*)contents, total);
    return total;
}

std::string fetchUrl(const char* url) {
    CURL* curl = curl_easy_init();
    std::string response;
    if (!curl) return response;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    return response;
}
std::string cleanXmlText(std::string raw) {
    size_t cdata = raw.find("<![CDATA[");
    if (cdata != std::string::npos) {
        raw = raw.substr(cdata + 9);
        size_t cend = raw.find("]]>");
        if (cend != std::string::npos) raw = raw.substr(0, cend);
    }
    std::string out;
    bool inTag = false;
    for (char ch : raw) {
        if (ch == '<') inTag = true;
        else if (ch == '>') inTag = false;
        else if (!inTag && ch != '\r' && ch != '\n') out += ch;
    }
    size_t p;
    while ((p = out.find("&quot;")) != std::string::npos) out.replace(p, 6, "\"");
    while ((p = out.find("&amp;")) != std::string::npos) out.replace(p, 5, "&");
    while ((p = out.find("&#039;")) != std::string::npos) out.replace(p, 6, "'");
    while ((p = out.find("&apos;")) != std::string::npos) out.replace(p, 6, "'");
    while ((p = out.find("&laquo;")) != std::string::npos) out.replace(p, 7, "«");
    while ((p = out.find("&raquo;")) != std::string::npos) out.replace(p, 7, "»");
    while ((p = out.find("&nbsp;")) != std::string::npos) out.replace(p, 6, " ");
    return out;
}

std::string extractTag(const std::string& block, const char* openTag, const char* closeTag) {
    size_t s = block.find(openTag);
    if (s == std::string::npos) return "";
    s = block.find(">", s);
    if (s == std::string::npos) return "";
    s++;
    size_t e = block.find(closeTag, s);
    if (e == std::string::npos) return "";
    return cleanXmlText(block.substr(s, e - s));
}

std::string extractImgUrl(const std::string& block) {
    size_t p = block.find("<enclosure");
    if (p == std::string::npos) p = block.find("<media:content");
    if (p == std::string::npos) p = block.find("<img");
    if (p == std::string::npos) return "";
    size_t u = block.find("url=\"", p);
    if (u == std::string::npos) u = block.find("src=\"", p);
    if (u == std::string::npos) return "";
    u += 5;
    size_t e = block.find("\"", u);
    if (e == std::string::npos) return "";
    return block.substr(u, e - u);
}

std::vector<NewsItem> parseRssItems(const std::string& xml, int cat, int maxCount) {
    std::vector<NewsItem> items;
    size_t pos = xml.find("<item");
    while (pos != std::string::npos && (int)items.size() < maxCount) {
        size_t endItem = xml.find("</item>", pos);
        if (endItem == std::string::npos) break;
        std::string block = xml.substr(pos, endItem - pos);
        std::string title = extractTag(block, "<title", "</title>");
        std::string desc = extractTag(block, "<description", "</description>");
        std::string img = extractImgUrl(block);
        if (!title.empty()) items.push_back({cat, title, desc.empty() ? title : desc, img});
        pos = endItem + 7;
    }
    return items;
}

std::vector<NewsItem> fetchAllNews(const AppConfig& cfg) {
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

    std::vector<NewsItem> feed;
    for (int i = 0; i < 5; i++) {
        if (!cfg.categories[i]) continue;
        std::string url = cfg.isRussian ? urlsRU[i] : urlsEN[i];
        std::string xml = fetchUrl(url.c_str());
        auto parsed = parseRssItems(xml, i, 4);
        feed.insert(feed.end(), parsed.begin(), parsed.end());
    }
    return feed;
}

void playNotificationSound(int style) {
    if (style == 4) return;
    AudioOutBuffer audout_buf, *released_buf;
    u32 data_size = SAMPLERATE * 2 * 2 / 2;
    u32 buffer_size = (data_size + 0xfff) & ~0xfff;
    s16 *buf = (s16*)aligned_alloc(0x1000, buffer_size);
    if (!buf) return;
    memset(buf, 0, buffer_size);
    for (int i = 0; i < SAMPLERATE / 2; i++) {
        double t = (double)i / SAMPLERATE, sample = 0.0, env = 1.0 - (t / 0.5);
        if (style == 0) sample = sin(2.0 * M_PI * ((t < 0.15) ? 880.0 : 1318.5) * t) * env * 0.4;
        else if (style == 1) sample = ((t < 0.12) || (t > 0.20 && t < 0.32)) ? sin(2.0 * M_PI * 1046.5 * t) * 0.4 : 0.0;
        else if (style == 2) {
            double f = (t < 0.1) ? 440.0 : ((t < 0.25) ? 554.37 : 659.25);
            sample = (sin(2.0 * M_PI * f * t) + 0.5 * sin(4.0 * M_PI * f * t)) * env * 0.3;
        } else if (style == 3) sample = sin(2.0 * M_PI * 784.0 * t) * exp(-t * 6.0) * 0.5;
        s16 val = (s16)(sample * 32767.0);
        buf[i * 2] = buf[i * 2 + 1] = val;
    }
    audout_buf = {NULL, buf, buffer_size, data_size, 0};
    audoutPlayBuffer(&audout_buf, &released_buf);
    svcSleepThread(550000000ULL);
    free(buf);
}

void triggerHomeLed(int style) {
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
    HidsysUniquePadId ids[10];
    s32 total = 0;
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_Handheld, ids, 10, &total)))
        for (int i = 0; i < total; i++) hidsysSetNotificationLedPattern(&p, ids[i]);
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_No1, ids, 10, &total)))
        for (int i = 0; i < total; i++) hidsysSetNotificationLedPattern(&p, ids[i]);
}

void triggerAllAlerts(const AppConfig& cfg) {
    triggerHomeLed(cfg.ledStyle);
    if (g_vibReady && cfg.vibStyle != 5) {
        HidVibrationValue v = (cfg.vibStyle == 0) ? HidVibrationValue{0.85f, 320.0f, 0.85f, 320.0f}
                            : (cfg.vibStyle == 4) ? HidVibrationValue{0.35f, 160.0f, 0.25f, 320.0f}
                                                  : HidVibrationValue{0.75f, 160.0f, 0.60f, 320.0f};
        HidVibrationValue vals[2] = {v, v};
        hidSendVibrationValues(g_vibHandles[0], vals, 2);
        hidSendVibrationValues(g_vibHandles[1], vals, 2);
    }
    playNotificationSound(cfg.soundIndex);
    if (g_vibReady) {
        HidVibrationValue stop = {0.0f, 160.0f, 0.0f, 320.0f};
        HidVibrationValue zeros[2] = {stop, stop};
        hidSendVibrationValues(g_vibHandles[0], zeros, 2);
        hidSendVibrationValues(g_vibHandles[1], zeros, 2);
    }
}

int main(int argc, char* argv[]) {
    plInitialize(PlServiceType_User);
    nifmInitialize(NifmServiceType_User);
    socketInitializeDefault();
    curl_global_init(CURL_GLOBAL_DEFAULT);
    hidsysInitialize();
    audoutInitialize();
    audoutStartAudioOut();
    SDL_Init(SDL_INIT_VIDEO);
    IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG);
    TTF_Init();

    SDL_Window* win = SDL_CreateWindow("NewSX", 0, 0, SCREEN_W, SCREEN_H, 0);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    TTF_Font* fontBig = TTF_OpenFontRW(SDL_RWFromConstMem(font_ttf, font_ttf_len), 1, 30);
    TTF_Font* fontMed = TTF_OpenFontRW(SDL_RWFromConstMem(font_ttf, font_ttf_len), 1, 22);
    TTF_Font* fontSmall = TTF_OpenFontRW(SDL_RWFromConstMem(font_ttf, font_ttf_len), 1, 18);

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    initRumble();

    AppConfig cfg;
    loadConfig(cfg);

    int cursor = 0, viewState = 0, feedCursor = 0, feedScroll = 0;
    bool autoMonitor = false;
    u32 lastPollTick = SDL_GetTicks();
    std::vector<NewsItem> newsFeed;
    SDL_Texture* articleTex = NULL;

    const char* catRU[5] = {"Политика", "Игры", "Техника", "Медицина", "Обновления"};
    const char* catEN[5] = {"Politics", "Games", "Tech", "Medicine", "Updates"};
    const char* sndRU[5] = {"Короткий дзинь", "Двойной бип", "DedSec Synth", "Мягкий колокольчик", "Без звука"};
    const char* sndEN[5] = {"Short Chime", "Double Beep", "DedSec Synth", "Soft Bell", "Silent"};
    const char* ledRU[3] = {"Пульс", "Быстрая вспышка", "Плавное дыхание"};
    const char* ledEN[3] = {"Pulse", "Fast Blink", "Smooth Breathe"};
    const char* vibRU[6] = {"Быстрый клик (60мс)", "Двойной импульс", "Долгая волна (1.2с)", "Тройной стук", "Мягкий пульс", "Без вибрации"};
    const char* vibEN[6] = {"Quick Click (60ms)", "Double Pulse", "Long Wave (1.2s)", "Triple Knock", "Soft Pulse", "No Rumble"};

    SDL_Color cBlack = {0, 0, 0, 255}, cCard = {18, 18, 18, 255}, cSel = {36, 36, 36, 255};
    SDL_Color cWhite = {255, 255, 255, 255}, cGray = {150, 150, 150, 255}, cBorder = {75, 75, 75, 255};

    auto drawText = [&](TTF_Font* font, const char* text, int x, int y, SDL_Color col, int wrapW = 0) {
        if (!font || !text || !text[0]) return;
        SDL_Surface* surf = (wrapW > 0)
            ? TTF_RenderUTF8_Blended_Wrapped(font, text, col, wrapW)
            : TTF_RenderUTF8_Blended(font, text, col);
        if (!surf) return;
        SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, surf);
        SDL_Rect dst = {x, y, surf->w, surf->h};
        SDL_RenderCopy(ren, tex, NULL, &dst);
        SDL_DestroyTexture(tex);
        SDL_FreeSurface(surf);
    };

    auto drawRect = [&](int x, int y, int w, int h, SDL_Color col, bool fill = true) {
        SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, col.a);
        SDL_Rect r = {x, y, w, h};
        if (fill) SDL_RenderFillRect(ren, &r); else SDL_RenderDrawRect(ren, &r);
    };

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;

        if (kDown & HidNpadButton_R) {
            autoMonitor = !autoMonitor;
            lastPollTick = SDL_GetTicks();
            if (autoMonitor) {
                newsFeed = fetchAllNews(cfg);
                if (!newsFeed.empty()) {
                    cfg.lastHeadline = newsFeed[0].title;
                    saveConfig(cfg);
                    if (viewState == 0) { feedCursor = feedScroll = 0; viewState = 1; }
                }
                triggerAllAlerts(cfg);
            }
        }

        if (autoMonitor && (SDL_GetTicks() - lastPollTick >= 90000)) {
            lastPollTick = SDL_GetTicks();
            auto fresh = fetchAllNews(cfg);
            if (!fresh.empty()) {
                newsFeed = fresh;
                if (newsFeed[0].title != cfg.lastHeadline) {
                    cfg.lastHeadline = newsFeed[0].title;
                    saveConfig(cfg);
                    if (viewState == 1) { feedCursor = feedScroll = 0; }
                    triggerAllAlerts(cfg);
                }
            }
        }
        if (viewState == 0) {
            if (kDown & HidNpadButton_Down) cursor = (cursor + 1) % 9;
            if (kDown & HidNpadButton_Up) cursor = (cursor + 8) % 9;
            if (kDown & HidNpadButton_Right && cursor < 5) cursor = 5;
            if (kDown & HidNpadButton_Left && cursor >= 5) cursor = 0;

            if (kDown & HidNpadButton_A) {
                if (cursor < 5) cfg.categories[cursor] = !cfg.categories[cursor];
                else if (cursor == 5) cfg.isRussian = !cfg.isRussian;
                else if (cursor == 6) { cfg.soundIndex = (cfg.soundIndex + 1) % 5; playNotificationSound(cfg.soundIndex); }
                else if (cursor == 7) { cfg.vibStyle = (cfg.vibStyle + 1) % 6; triggerNotificationRumble(cfg.vibStyle); }
                else if (cursor == 8) { cfg.ledStyle = (cfg.ledStyle + 1) % 3; triggerHomeLed(cfg.ledStyle); }
                saveConfig(cfg);
            }
            if (kDown & HidNpadButton_Y) triggerAllAlerts(cfg);
            if (kDown & HidNpadButton_X) {
                drawRect(0, 0, SCREEN_W, SCREEN_H, cBlack);
                drawText(fontBig, cfg.isRussian ? "Загрузка свежих новостей..." : "Fetching live news...", 430, 335, cWhite);
                SDL_RenderPresent(ren);
                newsFeed = fetchAllNews(cfg);
                feedCursor = feedScroll = 0;
                viewState = 1;
                if (!newsFeed.empty() && newsFeed[0].title != cfg.lastHeadline) {
                    cfg.lastHeadline = newsFeed[0].title;
                    saveConfig(cfg);
                    triggerAllAlerts(cfg);
                }
            }
        } else if (viewState == 1) {
            if (kDown & HidNpadButton_B) viewState = 0;
            if (!newsFeed.empty()) {
                if (kDown & HidNpadButton_Down && feedCursor + 1 < (int)newsFeed.size()) {
                    feedCursor++;
                    if (feedCursor >= feedScroll + 6) feedScroll++;
                }
                if (kDown & HidNpadButton_Up && feedCursor > 0) {
                    feedCursor--;
                    if (feedCursor < feedScroll) feedScroll--;
                }
                if (kDown & HidNpadButton_A) {
                    if (articleTex) { SDL_DestroyTexture(articleTex); articleTex = NULL; }
                    if (!newsFeed[feedCursor].imageUrl.empty()) {
                        std::string imgBytes = fetchUrl(newsFeed[feedCursor].imageUrl.c_str());
                        if (!imgBytes.empty()) {
                            SDL_RWops* rw = SDL_RWFromConstMem(imgBytes.data(), imgBytes.size());
                            SDL_Surface* surf = IMG_Load_RW(rw, 1);
                            if (surf) {
                                articleTex = SDL_CreateTextureFromSurface(ren, surf);
                                SDL_FreeSurface(surf);
                            }
                        }
                    }
                    viewState = 2;
                }
            }
            if (kDown & HidNpadButton_X) {
                newsFeed = fetchAllNews(cfg);
                feedCursor = feedScroll = 0;
                triggerAllAlerts(cfg);
            }
        } else if (viewState == 2) {
            if (kDown & HidNpadButton_B) viewState = 1;
        }
        drawRect(0, 0, SCREEN_W, SCREEN_H, cBlack);
        drawRect(0, 80, SCREEN_W, 2, cWhite);
        drawText(fontBig, "NewSX", 45, 22, cWhite);
        drawText(fontMed, cfg.isRussian ? "v1.2  //  Синхронный отклик, 6 режимов HD Rumble и фон 90с" : "v1.2  //  Sync Alert, 6 HD Rumble Modes & 90s BG", 170, 28, cGray);

        if (autoMonitor) {
            int leftSec = 90 - (int)((SDL_GetTicks() - lastPollTick) / 1000);
            if (leftSec < 0) leftSec = 0;
            char monBuf[96];
            snprintf(monBuf, sizeof(monBuf), cfg.isRussian ? "МОНИТОРИНГ: %dс" : "MONITOR: %ds", leftSec);
            drawRect(1015, 20, 220, 42, cWhite);
            drawText(fontSmall, monBuf, 1035, 29, cBlack);
        }

        if (viewState == 0) {
            drawText(fontSmall, cfg.isRussian ? "РУБРИКИ НОВОСТЕЙ" : "NEWS CATEGORIES", 45, 108, cGray);
            for (int i = 0; i < 5; i++) {
                int y = 148 + i * 82;
                bool sel = (cursor == i);
                drawRect(45, y, 560, 68, sel ? cSel : cCard);
                drawRect(45, y, 560, 68, sel ? cWhite : cBorder, false);
                drawText(fontMed, cfg.isRussian ? catRU[i] : catEN[i], 70, y + 18, cWhite);
                bool on = cfg.categories[i];
                drawRect(480, y + 16, 100, 36, on ? cWhite : cBlack);
                if (!on) drawRect(480, y + 16, 100, 36, cGray, false);
                drawText(fontSmall, on ? (cfg.isRussian ? "ВКЛ" : "ON") : (cfg.isRussian ? "ВЫКЛ" : "OFF"),
                    on ? 512 : 504, y + 22, on ? cBlack : cGray);
            }

            drawText(fontSmall, cfg.isRussian ? "НАСТРОЙКИ ФОНА И ПРИЛОЖЕНИЯ (СОХРАНЯЮТСЯ)" : "BACKGROUND & APP SETTINGS (SAVED)", 655, 108, cGray);
            int ys[4] = {148, 232, 316, 400};
            const char* lbl[4] = {
                cfg.isRussian ? "Язык новостей и интерфейса" : "News & Interface Language",
                cfg.isRussian ? "Звук уведомления (нажми A)" : "Notification Sound (press A)",
                cfg.isRussian ? "Режим вибрации HD Rumble (нажми A)" : "HD Rumble Pattern (press A)",
                cfg.isRussian ? "Подсветка кнопки HOME" : "HOME Button LED Pattern"
            };
            const char* val[4] = {
                cfg.isRussian ? "Русский (RU)" : "English (EN)",
                cfg.isRussian ? sndRU[cfg.soundIndex] : sndEN[cfg.soundIndex],
                cfg.isRussian ? vibRU[cfg.vibStyle] : vibEN[cfg.vibStyle],
                cfg.isRussian ? ledRU[cfg.ledStyle] : ledEN[cfg.ledStyle]
            };
            for (int k = 0; k < 4; k++) {
                bool sel = (cursor == 5 + k);
                drawRect(655, ys[k], 580, 74, sel ? cSel : cCard);
                drawRect(655, ys[k], 580, 74, sel ? cWhite : cBorder, false);
                drawText(fontSmall, lbl[k], 680, ys[k] + 10, cGray);
                drawText(fontMed, val[k], 680, ys[k] + 38, cWhite);
            }
            drawRect(655, 488, 580, 56, cCard);
            drawRect(655, 488, 580, 56, cWhite, false);
            drawText(fontSmall, cfg.isRussian ? "[X] Читать новости   |   [R] Авто-мониторинг (90с)"
                                              : "[X] Read news        |   [R] Auto-monitor (90s)", 680, 505, cWhite);
        } else if (viewState == 1) {
            drawText(fontSmall, cfg.isRussian ? "ЛЕНТА НОВОСТЕЙ ([A] СТАТЬЯ, [R] АВТО-МОНИТОРИНГ 90С)" : "LIVE FEED ([A] ARTICLE, [R] AUTO-MONITOR 90S)", 45, 105, cGray);
            if (newsFeed.empty()) {
                drawRect(45, 155, 1190, 110, cCard);
                drawRect(45, 155, 1190, 110, cBorder, false);
                drawText(fontMed, cfg.isRussian ? "Нет подключения к Wi-Fi или выключены все рубрики." : "No Wi-Fi connection or all categories are OFF.", 75, 196, cWhite);
            } else {
                for (int i = feedScroll, shown = 0; i < (int)newsFeed.size() && shown < 6; i++, shown++) {
                    int y = 145 + shown * 82;
                    bool sel = (i == feedCursor);
                    drawRect(45, y, 1190, 70, sel ? cSel : cCard);
                    drawRect(45, y, 1190, 70, sel ? cWhite : cBorder, false);
                    drawRect(60, y + 16, 145, 38, cWhite);
                    drawText(fontSmall, cfg.isRussian ? catRU[newsFeed[i].category] : catEN[newsFeed[i].category], 72, y + 22, cBlack);
                    std::string title = newsFeed[i].title;
                    if (title.size() > 80) title = title.substr(0, 80) + "...";
                    drawText(fontMed, title.c_str(), 225, y + 20, cWhite);
                }
            }
        } else if (viewState == 2 && !newsFeed.empty()) {
            const NewsItem& item = newsFeed[feedCursor];
            drawRect(45, 105, 1190, 525, cCard);
            drawRect(45, 105, 1190, 525, cWhite, false);
            drawRect(70, 128, 150, 36, cWhite);
            drawText(fontSmall, cfg.isRussian ? catRU[item.category] : catEN[item.category], 82, 134, cBlack);
            drawText(fontBig, item.title.c_str(), 70, 178, cWhite, articleTex ? 720 : 1130);
            std::string body = (item.summary == item.title)
                ? (cfg.isRussian ? "Краткая сводка новости. Подробности доступны в источнике." : "Brief news summary. Full coverage in source feed.")
                : item.summary;
            drawText(fontMed, body.c_str(), 70, 325, cGray, articleTex ? 720 : 1130);

            if (articleTex) {
                drawRect(825, 175, 380, 260, cWhite, false);
                SDL_Rect imgDst = {827, 177, 376, 256};
                SDL_RenderCopy(ren, articleTex, NULL, &imgDst);
            }
        }

        drawRect(0, 653, SCREEN_W, 2, cBorder);
        const char* hint = "";
        if (viewState == 0) hint = cfg.isRussian ? "[A] Изменить / Тест   [X] Новости   [Y] Общий тест   [R] Мониторинг 90с   [+] Выход"
                                                 : "[A] Toggle / Test     [X] News      [Y] Full Test    [R] Monitor 90s      [+] Exit";
        else if (viewState == 1) hint = cfg.isRussian ? "[A] Статья с фото   [X] Обновить   [R] Мониторинг 90с   [B] Назад   [+] Выход"
                                                      : "[A] Read + Photo    [X] Refresh    [R] Monitor 90s      [B] Back    [+] Exit";
        else hint = cfg.isRussian ? "[B] Назад к списку новостей   [+] Выход" : "[B] Back to News List   [+] Exit";
        drawText(fontSmall, hint, 45, 675, cWhite);
        SDL_RenderPresent(ren);
    }

    if (articleTex) SDL_DestroyTexture(articleTex);
    TTF_CloseFont(fontBig); TTF_CloseFont(fontMed); TTF_CloseFont(fontSmall); TTF_Quit();
    IMG_Quit();
    SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); SDL_Quit();
    audoutStopAudioOut(); audoutExit(); hidsysExit(); curl_global_cleanup(); socketExit(); nifmExit(); plExit();
    return 0;
}
