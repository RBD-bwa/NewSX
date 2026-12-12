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
#include <switch.h>

#define SCREEN_W 1280
#define SCREEN_H 720
#define SAMPLERATE 48000
#define CHANNELCOUNT 2
#define BYTESPERSAMPLE 2

struct AppConfig {
    bool isRussian = true;
    bool categories[5] = {true, true, true, false, true};
    int soundIndex = 0;
    int ledStyle = 0;
    std::string lastHeadline = "";
};

struct NewsItem {
    int category;
    std::string title;
};

void saveConfig(const AppConfig& cfg) {
    mkdir("sdmc:/config", 0777);
    mkdir("sdmc:/config/NewSX", 0777);
    FILE* f = fopen("sdmc:/config/NewSX/config.ini", "w");
    if (!f) return;
    fprintf(f, "lang=%d\n", cfg.isRussian ? 1 : 0);
    fprintf(f, "cat=%d,%d,%d,%d,%d\n",
        cfg.categories[0], cfg.categories[1], cfg.categories[2], cfg.categories[3], cfg.categories[4]);
    fprintf(f, "sound=%d\n", cfg.soundIndex);
    fprintf(f, "led=%d\n", cfg.ledStyle);
    fprintf(f, "last=%s\n", cfg.lastHeadline.c_str());
    fclose(f);
}

void loadConfig(AppConfig& cfg) {
    FILE* f = fopen("sdmc:/config/NewSX/config.ini", "r");
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        int val = 0;
        int c[5] = {0};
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

size_t curlWriteCb(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    std::string* str = (std::string*)userp;
    if (str->size() < 65536) str->append((char*)contents, total);
    return total;
}

std::string fetchUrl(const char* url) {
    CURL* curl = curl_easy_init();
    std::string response;
    if (!curl) return response;

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "NewSX/0.3 (Nintendo Switch)");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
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
    size_t p;
    while ((p = raw.find("&quot;")) != std::string::npos) raw.replace(p, 6, "\"");
    while ((p = raw.find("&amp;")) != std::string::npos) raw.replace(p, 5, "&");
    while ((p = raw.find("&#039;")) != std::string::npos) raw.replace(p, 6, "'");
    while ((p = raw.find("&laquo;")) != std::string::npos) raw.replace(p, 7, "«");
    while ((p = raw.find("&raquo;")) != std::string::npos) raw.replace(p, 7, "»");
    return raw;
}

std::vector<std::string> parseRssTitles(const std::string& xml, int maxCount) {
    std::vector<std::string> titles;
    size_t pos = xml.find("<item");
    if (pos == std::string::npos) pos = xml.find("<entry");

    while (pos != std::string::npos && (int)titles.size() < maxCount) {
        size_t tStart = xml.find("<title", pos);
        if (tStart == std::string::npos) break;
        tStart = xml.find(">", tStart);
        if (tStart == std::string::npos) break;
        tStart++;

        size_t tEnd = xml.find("</title>", tStart);
        if (tEnd == std::string::npos) break;

        std::string clean = cleanXmlText(xml.substr(tStart, tEnd - tStart));
        if (!clean.empty()) titles.push_back(clean);
        pos = tEnd + 8;
    }
    return titles;
}

std::vector<NewsItem> fetchAllNews(const AppConfig& cfg) {
    std::string urlsRU[5] = {
        std::string("https://") + "lenta.ru" + "/rss/news",
        std::string("https://") + "stopgame.ru" + "/rss/rss_news.xml",
        std::string("https://") + "ixbt.com" + "/export/news.rss",
        std::string("https://") + "naked-science.ru" + "/feed",
        std::string("https://") + "4pda.to" + "/feed/"
    };
    std::string urlsEN[5] = {
        std::string("http://") + "feeds.bbci.co.uk" + "/news/world/rss.xml",
        std::string("https://") + "nintendolife.com" + "/feeds/latest",
        std::string("https://") + "feedburner.com" + "/TechCrunch/",
        std::string("https://") + "medicalnewstoday.com" + "/rss",
        std::string("https://") + "gbatemp.net" + "/forums/nintendo-switch.283/index.rss"
    };

    std::vector<NewsItem> feed;
    for (int i = 0; i < 5; i++) {
        if (!cfg.categories[i]) continue;
        std::string url = cfg.isRussian ? urlsRU[i] : urlsEN[i];
        std::string xml = fetchUrl(url.c_str());
        auto titles = parseRssTitles(xml, 3);
        for (const auto& t : titles) feed.push_back({i, t});
    }
    return feed;
}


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

        if (style == 0) {
            double freq = (t < 0.15) ? 880.0 : 1318.5;
            sample = sin(2.0 * M_PI * freq * t) * env * 0.4;
        } else if (style == 1) {
            bool active = (t < 0.12) || (t > 0.20 && t < 0.32);
            sample = active ? sin(2.0 * M_PI * 1046.5 * t) * 0.4 : 0.0;
        } else if (style == 2) {
            double freq = (t < 0.1) ? 440.0 : ((t < 0.25) ? 554.37 : 659.25);
            sample = (sin(2.0 * M_PI * freq * t) + 0.5 * sin(4.0 * M_PI * freq * t)) * env * 0.3;
        } else if (style == 3) {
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

void triggerHomeLed(int style) {
    HidsysNotificationLedPattern pattern;
    memset(&pattern, 0, sizeof(pattern));

    if (style == 0) {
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
    } else if (style == 1) {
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
    } else {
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
        for (int i = 0; i < totalEntries; i++) hidsysSetNotificationLedPattern(&pattern, padIds[i]);
    }
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_No1, padIds, 10, &totalEntries))) {
        for (int i = 0; i < totalEntries; i++) hidsysSetNotificationLedPattern(&pattern, padIds[i]);
    }
}

void drawText(SDL_Renderer* ren, TTF_Font* font, const char* text, int x, int y, SDL_Color color) {
    if (!font || !text || !text[0]) return;
    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text, color);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, surf);
    SDL_Rect dst = {x, y, surf->w, surf->h};
    SDL_RenderCopy(ren, tex, NULL, &dst);
    SDL_DestroyTexture(tex);
    SDL_FreeSurface(surf);
}

void drawRect(SDL_Renderer* ren, int x, int y, int w, int h, SDL_Color col, bool fill = true) {
    SDL_SetRenderDrawColor(ren, col.r, col.g, col.b, col.a);
    SDL_Rect r = {x, y, w, h};
    if (fill) SDL_RenderFillRect(ren, &r);
    else SDL_RenderDrawRect(ren, &r);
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
    TTF_Init();

    SDL_Window* win = SDL_CreateWindow("NewSX", 0, 0, SCREEN_W, SCREEN_H, 0);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    PlFontData fontData;
    plGetSharedFontByType(&fontData, PlSharedFontType_Standard);
    TTF_Font* fontBig = TTF_OpenFontRW(SDL_RWFromMem(fontData.address, fontData.size), 1, 32);
    TTF_Font* fontMed = TTF_OpenFontRW(SDL_RWFromMem(fontData.address, fontData.size), 1, 24);
    TTF_Font* fontSmall = TTF_OpenFontRW(SDL_RWFromMem(fontData.address, fontData.size), 1, 19);

    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    AppConfig cfg;
    loadConfig(cfg);

    int cursor = 0, feedScroll = 0;
    bool inFeedView = false;
    std::vector<NewsItem> newsFeed;

    const char* catNamesRU[5] = {"Политика", "Игры", "Техника", "Медицина", "Обновления"};
    const char* catNamesEN[5] = {"Politics", "Games", "Tech", "Medicine", "Updates"};
    const char* soundNamesRU[5] = {"Короткий дзинь", "Двойной бип", "DedSec Synth", "Мягкий колокольчик", "Без звука (только свет)"};
    const char* soundNamesEN[5] = {"Short Chime", "Double Beep", "DedSec Synth", "Soft Bell", "Silent (LED Only)"};
    const char* ledNamesRU[3] = {"Пульс", "Быстрая вспышка", "Плавное дыхание"};
    const char* ledNamesEN[3] = {"Pulse", "Fast Blink", "Smooth Breathe"};

    SDL_Color cBg = {16, 18, 26, 255}, cCard = {26, 30, 44, 255}, cCardSel = {38, 46, 70, 255};
    SDL_Color cAccent = {0, 230, 140, 255}, cCyan = {0, 195, 255, 255}, cWhite = {240, 244, 250, 255};
    SDL_Color cGray = {145, 155, 175, 255}, cRed = {235, 75, 95, 255};

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 kDown = padGetButtonsDown(&pad);
        if (kDown & HidNpadButton_Plus) break;

        if (!inFeedView) {
            if (kDown & HidNpadButton_Down) cursor = (cursor + 1) % 8;
            if (kDown & HidNpadButton_Up) cursor = (cursor + 7) % 8;
            if (kDown & HidNpadButton_Right && cursor < 5) cursor = 5;
            if (kDown & HidNpadButton_Left && cursor >= 5) cursor = 0;

            if (kDown & HidNpadButton_A) {
                if (cursor < 5) cfg.categories[cursor] = !cfg.categories[cursor];
                else if (cursor == 5) cfg.isRussian = !cfg.isRussian;
                else if (cursor == 6) { cfg.soundIndex = (cfg.soundIndex + 1) % 5; playNotificationSound(cfg.soundIndex); }
                else if (cursor == 7) { cfg.ledStyle = (cfg.ledStyle + 1) % 3; triggerHomeLed(cfg.ledStyle); }
                saveConfig(cfg);
            }
            if (kDown & HidNpadButton_Y) { triggerHomeLed(cfg.ledStyle); playNotificationSound(cfg.soundIndex); }
            if (kDown & HidNpadButton_X) {
                drawRect(ren, 0, 0, SCREEN_W, SCREEN_H, cBg);
                drawText(ren, fontBig, cfg.isRussian ? "Загрузка свежих новостей по Wi-Fi..." : "Fetching live news via Wi-Fi...", 360, 330, cAccent);
                SDL_RenderPresent(ren);
                newsFeed = fetchAllNews(cfg);
                feedScroll = 0;
                inFeedView = true;
                if (!newsFeed.empty() && newsFeed[0].title != cfg.lastHeadline) {
                    cfg.lastHeadline = newsFeed[0].title;
                    saveConfig(cfg);
                    triggerHomeLed(cfg.ledStyle);
                    playNotificationSound(cfg.soundIndex);
                }
            }
        } else {
            if (kDown & HidNpadButton_B) inFeedView = false;
            if (kDown & HidNpadButton_Down && feedScroll + 6 < (int)newsFeed.size()) feedScroll++;
            if (kDown & HidNpadButton_Up && feedScroll > 0) feedScroll--;
            if (kDown & HidNpadButton_X) {
                newsFeed = fetchAllNews(cfg);
                feedScroll = 0;
                triggerHomeLed(cfg.ledStyle);
                playNotificationSound(cfg.soundIndex);
            }
        }

        drawRect(ren, 0, 0, SCREEN_W, SCREEN_H, cBg);
        drawRect(ren, 0, 0, SCREEN_W, 84, {22, 25, 38, 255});
        drawRect(ren, 0, 82, SCREEN_W, 2, cAccent);
        drawText(ren, fontBig, "NewSX", 45, 22, cAccent);
        drawText(ren, fontMed, cfg.isRussian ? "v0.3  |  Умные новости и подсветка кнопки HOME" : "v0.3  |  Smart News & HOME LED Notifier", 175, 28, cGray);

        if (!inFeedView) {
            drawText(ren, fontMed, cfg.isRussian ? "РУБРИКИ НОВОСТЕЙ" : "NEWS CATEGORIES", 45, 110, cCyan);
            for (int i = 0; i < 5; i++) {
                int y = 155 + i * 82;
                drawRect(ren, 45, y, 560, 68, (cursor == i) ? cCardSel : cCard);
                if (cursor == i) drawRect(ren, 45, y, 560, 68, cAccent, false);
                drawText(ren, fontMed, cfg.isRussian ? catNamesRU[i] : catNamesEN[i], 70, y + 18, cWhite);
                bool on = cfg.categories[i];
                drawRect(ren, 475, y + 16, 105, 36, on ? cAccent : cRed);
                drawText(ren, fontSmall, on ? (cfg.isRussian ? "ВКЛ" : "ON") : (cfg.isRussian ? "ВЫКЛ" : "OFF"), on ? 505 : 498, y + 22, {15, 20, 25, 255});
            }

            drawText(ren, fontMed, cfg.isRussian ? "НАСТРОЙКИ СИГНАЛА" : "NOTIFICATION SETTINGS", 655, 110, cCyan);
            drawRect(ren, 655, 155, 580, 95, (cursor == 5) ? cCardSel : cCard);
            if (cursor == 5) drawRect(ren, 655, 155, 580, 95, cAccent, false);
            drawText(ren, fontSmall, cfg.isRussian ? "Язык интерфейса и новостей" : "Interface & News Language", 680, 170, cGray);
            drawText(ren, fontMed, cfg.isRussian ? "Русский (RU)" : "English (EN)", 680, 203, cAccent);

            drawRect(ren, 655, 270, 580, 95, (cursor == 6) ? cCardSel : cCard);
            if (cursor == 6) drawRect(ren, 655, 270, 580, 95, cAccent, false);
            drawText(ren, fontSmall, cfg.isRussian ? "Звук уведомления (нажми A)" : "Notification Sound (press A)", 680, 285, cGray);
            drawText(ren, fontMed, cfg.isRussian ? soundNamesRU[cfg.soundIndex] : soundNamesEN[cfg.soundIndex], 680, 318, cCyan);

            drawRect(ren, 655, 385, 580, 95, (cursor == 7) ? cCardSel : cCard);
            if (cursor == 7) drawRect(ren, 655, 385, 580, 95, cAccent, false);
            drawText(ren, fontSmall, cfg.isRussian ? "Режим подсветки кнопки HOME" : "HOME Button LED Pattern", 680, 400, cGray);
            drawText(ren, fontMed, cfg.isRussian ? ledNamesRU[cfg.ledStyle] : ledNamesEN[cfg.ledStyle], 680, 433, cWhite);

            drawRect(ren, 655, 500, 580, 65, {22, 28, 40, 255});
            drawText(ren, fontSmall, cfg.isRussian ? "Нажми [X], чтобы загрузить свежие новости!" : "Press [X] to fetch live news now!", 680, 520, cAccent);
        } else {
            drawText(ren, fontMed, cfg.isRussian ? "СВЕЖИЕ ЗАГОЛОВКИ ПО ВЫБРАННЫМ РУБРИКАМ" : "LIVE HEADLINES BY SELECTED CATEGORIES", 45, 105, cCyan);
            if (newsFeed.empty()) {
                drawRect(ren, 45, 160, 1190, 120, cCard);
                drawText(ren, fontMed, cfg.isRussian ? "Нет подключения к Wi-Fi или выключены все рубрики." : "No Wi-Fi connection or all categories are OFF.", 75, 205, cRed);
            } else {
                for (int i = feedScroll, shown = 0; i < (int)newsFeed.size() && shown < 6; i++, shown++) {
                    int y = 150 + shown * 82;
                    drawRect(ren, 45, y, 1190, 70, cCard);
                    drawRect(ren, 60, y + 16, 150, 38, cAccent);
                    drawText(ren, fontSmall, cfg.isRussian ? catNamesRU[newsFeed[i].category] : catNamesEN[newsFeed[i].category], 72, y + 22, {15, 20, 25, 255});
                    std::string title = newsFeed[i].title;
                    if (title.size() > 82) title = title.substr(0, 82) + "...";
                    drawText(ren, fontMed, title.c_str(), 230, y + 20, cWhite);
                }
            }
        }

        drawRect(ren, 0, 655, SCREEN_W, 65, {22, 25, 38, 255});
        drawText(ren, fontSmall, !inFeedView
            ? (cfg.isRussian ? "[A] Изменить / Прослушать    [X] Читать новости (Wi-Fi)    [Y] Тест кнопки HOME и звука    [+] Выход"
                             : "[A] Toggle / Preview         [X] Live News (Wi-Fi)         [Y] Test HOME LED & Sound       [+] Exit")
            : (cfg.isRussian ? "[Вверх/Вниз] Листать    [X] Обновить ленту    [B] Назад в настройки    [+] Выход"
                             : "[Up/Down] Scroll        [X] Refresh Feed       [B] Back to Settings     [+] Exit"),
            45, 676, cWhite);
        SDL_RenderPresent(ren);
    }

    TTF_CloseFont(fontBig); TTF_CloseFont(fontMed); TTF_CloseFont(fontSmall); TTF_Quit();
    SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); SDL_Quit();
    audoutStopAudioOut(); audoutExit(); hidsysExit(); curl_global_cleanup(); socketExit(); plExit(); nifmExit();
    return 0;
}

