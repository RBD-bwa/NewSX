#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include <stdio.h>
#include <string.h>
#include <string>

struct AlertData {
    std::string category = "NewSX";
    std::string headline = "Нет новых уведомлений / No alerts yet";
};

AlertData readLastAlert() {
    AlertData data;
    FILE* f = fopen("sdmc:/config/NewSX/alert.txt", "r");
    if (!f) return data;
    char line[512];
    if (fgets(line, sizeof(line), f)) {
        int cat = 0;
        char* sep = strchr(line, '|');
        if (sep) {
            *sep = '\0';
            cat = atoi(line);
            const char* cats[5] = {"Политика / Politics", "Игры / Games", "Техника / Tech", "Медицина / Medicine", "Обновления / Updates"};
            if (cat >= 0 && cat < 5) data.category = cats[cat];
            data.headline = sep + 1;
            while (!data.headline.empty() && (data.headline.back() == '\n' || data.headline.back() == '\r'))
                data.headline.pop_back();
        }
    }
    fclose(f);
    return data;
}

void triggerOverlayLedTest() {
    HidsysNotificationLedPattern p;
    memset(&p, 0, sizeof(p));
    p.baseMiniCycleDuration = 0x04;
    p.totalMiniCycles = 0x04;
    p.totalFullCycles = 0x02;
    p.startIntensity = 0x02;
    p.miniCycles[0] = {0x0F, 0x08, 0x04};
    p.miniCycles[1] = {0x00, 0x08, 0x04};

    HidsysUniquePadId ids[10];
    s32 total = 0;
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_Handheld, ids, 10, &total)))
        for (int i = 0; i < total; i++) hidsysSetNotificationLedPattern(&p, ids[i]);
    if (R_SUCCEEDED(hidsysGetUniquePadsFromNpad(HidNpadIdType_No1, ids, 10, &total)))
        for (int i = 0; i < total; i++) hidsysSetNotificationLedPattern(&p, ids[i]);
}

class GuiMain : public tsl::Gui {
public:
    GuiMain() {}

    virtual tsl::elm::Element* createUI() override {
        auto frame = new tsl::elm::OverlayFrame("NewSX", "v1.0 // Live Alerts");
        auto list = new tsl::elm::List();

        AlertData alert = readLastAlert();

        list->addItem(new tsl::elm::CategoryHeader("Последнее уведомление / Latest Alert"));

        auto* catItem = new tsl::elm::ListItem(alert.category);
        list->addItem(catItem);

        auto* newsDrawer = new tsl::elm::CustomDrawer([alert](tsl::gfx::Renderer* renderer, s32 x, s32 y, s32 w, s32 h) {
            renderer->drawRect(x, y, w, h, a(0xF111));
            renderer->drawString(alert.headline.c_str(), false, x + 12, y + 32, 18, a(0xFFFF));
        });
        list->addItem(newsDrawer, 90);

        list->addItem(new tsl::elm::CategoryHeader("Действия / Actions"));

        auto* testBtn = new tsl::elm::ListItem("Тест подсветки HOME / Test LED");
        testBtn->setClickListener([](u64 keys) {
            if (keys & HidNpadButton_A) {
                triggerOverlayLedTest();
                return true;
            }
            return false;
        });
        list->addItem(testBtn);

        frame->setContent(list);
        return frame;
    }
};

class NewSXOverlay : public tsl::Overlay {
public:
    virtual void initServices() override {
        hidsysInitialize();
    }
    virtual void exitServices() override {
        hidsysExit();
    }
    virtual std::unique_ptr<tsl::Gui> loadInitialGui() override {
        return initially<GuiMain>();
    }
};

int main(int argc, char** argv) {
    return tsl::loop<NewSXOverlay>(argc, argv);
}
