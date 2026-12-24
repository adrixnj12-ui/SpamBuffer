#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>

using namespace geode::prelude;

namespace {
    struct Spam {
        bool held = false;   // el dedo está pulsando
        bool down = false;   // lo que el juego cree
        int64_t pos = 0;     // posición en el ciclo (enteros: sin deriva)
    };
    Spam s_spam[2];
    bool s_injecting = false;

    bool isOn(int p) {
        auto mod = Mod::get();
        return mod->getSettingValue<bool>("enabled")
            && mod->getSettingValue<bool>(p == 0 ? "player1" : "player2");
    }

    void clearSpam() {
        for (auto& s : s_spam) s = Spam{};
    }
}

class $modify(SpamGame, GJBaseGameLayer) {
    void inject(bool down, int p) {
        s_spam[p].down = down;
        s_injecting = true;
        GJBaseGameLayer::handleButton(down, 1, p == 0);
        s_injecting = false;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        // solo el salto, y solo dentro de un nivel (no en el editor)
        if (s_injecting || button != 1 || !PlayLayer::get()) {
            return GJBaseGameLayer::handleButton(down, button, isPlayer1);
        }
        auto& s = s_spam[isPlayer1 ? 0 : 1];
        s.held = down;
        s.down = down;
        s.pos = 0;
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (!isHalfTick && PlayLayer::get()) {
            auto mod = Mod::get();
            int64_t cycle = mod->getSettingValue<int64_t>("tps") * 10;
            int64_t step = static_cast<int64_t>(mod->getSettingValue<double>("cps") * 10.0 + 0.5);
            step = std::min(step, cycle / 2); // un clic necesita 2 ticks
            int64_t duty = mod->getSettingValue<int64_t>("duty");

            for (int p = 0; p < 2; p++) {
                auto& s = s_spam[p];
                if (!s.held) continue;
                bool want = true; // si se desactiva, vuelve a "mantenido"
                if (isOn(p)) {
                    s.pos = (s.pos + step) % cycle;
                    want = s.pos * 100 < cycle * duty;
                }
                if (want != s.down) this->inject(want, p);
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};

class SpamButton : public CCLayer {
protected:
    CCNode* m_root = nullptr;
    CCScale9Sprite* m_bg = nullptr;
    CCLabelBMFont* m_label = nullptr;
    CCPoint m_start;
    CCPoint m_origin;
    bool m_dragged = false;
    bool m_held = false;

    bool init() override {
        if (!CCLayer::init()) return false;

        m_root = CCNode::create();
        m_bg = CCScale9Sprite::create("square02b_001.png");
        m_bg->setContentSize({ 70.f, 30.f });
        m_root->addChild(m_bg);
        m_label = CCLabelBMFont::create("", "bigFont.fnt");
        m_root->addChild(m_label);
        this->addChild(m_root);

        auto win = CCDirector::get()->getWinSize();
        auto mod = Mod::get();
        m_root->setPosition({
            std::clamp(mod->getSavedValue<float>("x", 50.f), 0.f, win.width),
            std::clamp(mod->getSavedValue<float>("y", win.height - 50.f), 0.f, win.height)
        });

        this->setTouchEnabled(true);
        this->scheduleUpdate();
        this->update(0.f);
        return true;
    }

    void registerWithTouchDispatcher() override {
        CCTouchDispatcher::get()->addTargetedDelegate(this, -500, true);
    }

    void update(float) override {
        auto mod = Mod::get();
        bool on = mod->getSettingValue<bool>("enabled");
        auto opacity = static_cast<GLubyte>(mod->getSettingValue<int64_t>("button-opacity"));

        m_root->setVisible(mod->getSettingValue<bool>("show-button"));
        m_root->setScale(static_cast<float>(mod->getSettingValue<double>("button-scale")));
        m_bg->setColor(on ? ccColor3B{ 30, 170, 60 } : ccColor3B{ 170, 40, 40 });
        m_bg->setOpacity(opacity);
        m_label->setString(on ? "SPAM ON" : "SPAM OFF");
        m_label->setScale(0.35f);
        m_label->setOpacity(opacity);
    }

    void onHold(float) {
        m_held = true;
        if (m_dragged) return;
        if (auto play = PlayLayer::get()) {
            play->pauseGame(false);
            openSettingsPopup(Mod::get());
        }
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        auto play = PlayLayer::get();
        if (!play || play->m_isPaused || !m_root->isVisible()) return false;

        auto p = this->convertTouchToNodeSpace(touch);
        float scale = m_root->getScale();
        auto pos = m_root->getPosition();
        if (std::abs(p.x - pos.x) > 35.f * scale || std::abs(p.y - pos.y) > 15.f * scale) return false;

        m_start = p;
        m_origin = pos;
        m_dragged = false;
        m_held = false;
        this->scheduleOnce(schedule_selector(SpamButton::onHold), 0.6f);
        return true;
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        if (Mod::get()->getSettingValue<bool>("lock-button")) return;
        auto delta = this->convertTouchToNodeSpace(touch) - m_start;
        if (!m_dragged && delta.getLength() < 6.f) return;
        m_dragged = true;
        this->unschedule(schedule_selector(SpamButton::onHold));
        m_root->setPosition(m_origin + delta);
    }

    void ccTouchEnded(CCTouch*, CCEvent*) override {
        this->unschedule(schedule_selector(SpamButton::onHold));
        auto mod = Mod::get();
        if (m_dragged) {
            mod->setSavedValue<float>("x", m_root->getPositionX());
            mod->setSavedValue<float>("y", m_root->getPositionY());
        } else if (!m_held) {
            mod->setSettingValue<bool>("enabled", !mod->getSettingValue<bool>("enabled"));
        }
    }

    void ccTouchCancelled(CCTouch*, CCEvent*) override {
        this->unschedule(schedule_selector(SpamButton::onHold));
    }

public:
    static SpamButton* create() {
        auto ret = new SpamButton();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        clearSpam();
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        if (m_uiLayer) m_uiLayer->addChild(SpamButton::create(), 1000);
        return true;
    }

    void resetLevel() {
        clearSpam();
        PlayLayer::resetLevel();
    }

    void pauseGame(bool unfocused) {
        clearSpam();
        PlayLayer::pauseGame(unfocused);
    }

    void onQuit() {
        clearSpam();
        PlayLayer::onQuit();
    }
};
