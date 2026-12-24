#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>

using namespace geode::prelude;

namespace {
    struct Spam {
        bool held = false;      // tu dedo
        bool down = false;      // lo que recibe el juego
        bool active = false;    // emparejando tu spam
        int clicks = 0;
        int64_t lastPress = -100000;
        double period = 0.0;    // ticks entre tus toques (media)
        int64_t half = 1;       // ticks pulsado = ticks soltado
        int64_t left = 0;
    };
    Spam s_spam[2];
    int64_t s_tick = 0;
    bool s_injecting = false;

    bool isOn(int p) {
        auto mod = Mod::get();
        return mod->getSettingValue<bool>("enabled")
            && mod->getSettingValue<bool>(p == 0 ? "player1" : "player2");
    }

    int64_t windowTicks() {
        auto mod = Mod::get();
        return mod->getSettingValue<int64_t>("window") * mod->getSettingValue<int64_t>("tps") / 1000;
    }

    int64_t halfOf(double period) {
        return std::max<int64_t>(1, static_cast<int64_t>(period / 2.0 + 0.5));
    }

    void inject(GJBaseGameLayer* game, bool down, int p) {
        s_spam[p].down = down;
        s_injecting = true;
        game->handleButton(down, 1, p == 0);
        s_injecting = false;
    }

    void clearSpam() {
        for (auto& s : s_spam) s = Spam{};
    }
}

class $modify(SpamGame, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        int p = isPlayer1 ? 0 : 1;
        if (s_injecting || button != 1 || !PlayLayer::get() || !isOn(p)) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }
        auto& s = s_spam[p];
        s.held = down;

        if (down) {
            int64_t gap = s_tick - s.lastPress;
            if (gap <= windowTicks()) {
                s.clicks++;
                s.period = s.period == 0.0 ? gap : s.period * 0.6 + gap * 0.4;
            } else {
                s.clicks = 1;
                s.period = 0.0;
            }
            s.lastPress = s_tick;

            if (!s.active && s.clicks >= Mod::get()->getSettingValue<int64_t>("min-clicks")) {
                s.active = true;
                s.half = halfOf(s.period);
                s.left = s.half;
                if (!s.down) {
                    s.down = true;
                    GJBaseGameLayer::handleButton(true, button, isPlayer1);
                }
                return;
            }
        }

        if (s.active) return; // el mod marca el ritmo
        s.down = down;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (!isHalfTick && PlayLayer::get()) {
            s_tick++;
            for (int p = 0; p < 2; p++) {
                auto& s = s_spam[p];
                if (!s.active) continue;

                if (!isOn(p) || s_tick - s.lastPress > windowTicks()) {
                    // dejaste de hacer spam: vuelve a mandar tu dedo
                    s.active = false;
                    s.clicks = 0;
                    if (s.down != s.held) inject(this, s.held, p);
                    continue;
                }
                if (--s.left <= 0) {
                    bool next = !s.down;
                    if (next) s.half = halfOf(s.period); // solo al empezar ciclo
                    s.left = s.half;
                    inject(this, next, p);
                }
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        clearSpam();
        return PlayLayer::init(level, dontCreateObjects);
    }

    void resetLevel() {
        clearSpam();
        PlayLayer::resetLevel();
    }

    void pauseGame(bool unfocused) {
        for (int p = 0; p < 2; p++) {
            if (s_spam[p].active && s_spam[p].down) inject(this, false, p);
        }
        clearSpam();
        PlayLayer::pauseGame(unfocused);
    }

    void onQuit() {
        clearSpam();
        PlayLayer::onQuit();
    }
};

class $modify(SpamPause, PauseLayer) {
    static const char* spamText() {
        return Mod::get()->getSettingValue<bool>("enabled") ? "Spam ON" : "Spam OFF";
    }

    void customSetup() {
        PauseLayer::customSetup();

        auto menu = CCMenu::create();
        auto win = CCDirector::get()->getWinSize();
        menu->setPosition({ 55.f, win.height - 30.f });

        auto toggle = CCMenuItemSpriteExtra::create(
            ButtonSprite::create(spamText()), this, menu_selector(SpamPause::onSpam));
        toggle->setScale(0.6f);
        toggle->m_baseScale = 0.6f;
        menu->addChild(toggle);

        auto settings = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Ajustes"), this, menu_selector(SpamPause::onSpamSettings));
        settings->setScale(0.5f);
        settings->m_baseScale = 0.5f;
        settings->setPosition({ 0.f, -28.f });
        menu->addChild(settings);

        this->addChild(menu, 100);
    }

    void onSpam(CCObject* sender) {
        auto mod = Mod::get();
        mod->setSettingValue<bool>("enabled", !mod->getSettingValue<bool>("enabled"));
        auto item = static_cast<CCMenuItemSpriteExtra*>(sender);
        static_cast<ButtonSprite*>(item->getNormalImage())->setString(spamText());
    }

    void onSpamSettings(CCObject*) {
        openSettingsPopup(Mod::get());
    }
};
