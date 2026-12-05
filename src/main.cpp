#include <Geode/Geode.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>

#include "audio.hpp"
#include "level.hpp"
#include "popup.hpp"

using namespace geode::prelude;

static void setSilenced(bool value) {
    audio::request(value, Mod::get()->getSettingValue<bool>("cue"));
}

// how long Discord stays muted after completing a level
static constexpr std::chrono::seconds COMPLETE_DELAY { 5 };

static void loadCustomSounds() {
    audio::setCustomSounds(
        Mod::get()->getSettingValue<asp::fs::Path>("mute-sound").native(),
        Mod::get()->getSettingValue<asp::fs::Path>("unmute-sound").native()
    );
}

$on_mod(Loaded) {
    loadCustomSounds();
    for (auto key : { "mute-sound", "unmute-sound" }) {
        listenForSettingChanges<asp::fs::Path>(key, [](asp::fs::Path) { loadCustomSounds(); });
    }

    auto resources = Mod::get()->getResourcesDir();
    audio::start(
        (Mod::get()->getSaveDir() / "muted.flag").native(),
        (resources / "silence.wav").native(),
        (resources / "restore.wav").native()
    );
}

$on_game(Exiting) {
    audio::shutdown();
}

class $modify(SilencePlayLayer, PlayLayer) {
    bool isFinishing() {
        return m_hasCompletedLevel || m_levelEndAnimationStarted;
    }

    bool shouldSilence() {
        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) return false;
        if (m_level->isPlatformer()) return false;
        if (!level::isEnabled(m_level)) return false;
        if (m_isPracticeMode && !mod->getSettingValue<bool>("in-practice")) return false;
        if (m_isTestMode && !mod->getSettingValue<bool>("in-startpos")) return false;
        if (m_player1 && m_player1->m_isDead) return false;
        if (m_player2 && m_player2->m_isDead) return false;
        return this->getCurrentPercent() >= level::percent(m_level);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        // keep the current state during the ending, levelComplete handles the unmute
        if (this->isFinishing()) return;
        setSilenced(this->shouldSilence());
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        // with noclip or the anticheat spike the player does not really die
        if (player && player->m_isDead) setSilenced(false);
    }

    void resetLevel() {
        setSilenced(false);
        PlayLayer::resetLevel();
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        // restarting or quitting before the delay ends unmutes right away
        audio::unmuteAfter(COMPLETE_DELAY, Mod::get()->getSettingValue<bool>("cue"));
    }

    void pauseGame(bool unfocused) {
        if (!this->isFinishing() && Mod::get()->getSettingValue<bool>("unmute-on-pause")) {
            setSilenced(false);
        }
        PlayLayer::pauseGame(unfocused);
    }

    void onQuit() {
        setSilenced(false);
        PlayLayer::onQuit();
    }
};

// Green dot = mute is on for this level, red = off.
static void paintDot(CCNode* dot, GJGameLevel* level) {
    bool active = level::isActive(level);
    if (auto on = dot->getChildByID("on")) on->setVisible(active);
    if (auto off = dot->getChildByID("off")) off->setVisible(!active);
}

static CCNode* createDot() {
    auto dot = CCNode::create();
    auto on = CCSprite::create("dot-on.png"_spr);
    auto off = CCSprite::create("dot-off.png"_spr);
    if (on) {
        on->setID("on");
        dot->addChild(on);
    }
    if (off) {
        off->setID("off");
        dot->addChild(off);
    }
    return dot;
}

// Pause menu button that opens the mute popup.
class $modify(SilencePauseLayer, PauseLayer) {
    static void onModify(auto& self) {
        // run after Node IDs and other mods, so the left column already exists
        if (!self.setHookPriorityPost("PauseLayer::customSetup", Priority::Late)) {
            log::warn("Could not set PauseLayer::customSetup hook priority");
        }
    }

    void customSetup() {
        PauseLayer::customSetup();

        auto play = PlayLayer::get();
        if (!play || play->m_level->isPlatformer()) return;

        // round green button, same style as the other pause menu mod buttons
        auto sprite = CircleButtonSprite::createWithSprite(
            "headphones.png"_spr, 1.f, CircleBaseColor::Green, CircleBaseSize::Medium
        );
        if (!sprite) return;
        sprite->setScale(28.f / sprite->getContentWidth());

        Ref<CCNode> dot = createDot();
        paintDot(dot, play->m_level);

        auto button = CCMenuItemExt::createSpriteExtra(sprite, [dot](CCMenuItemSpriteExtra*) {
            auto play = PlayLayer::get();
            if (!play) return;
            Ref<GJGameLevel> level = play->m_level;
            showSilencePopup(level, [dot, level] { paintDot(dot, level); });
        });
        button->setID("settings-button"_spr);

        // dot sits at the top right of the button
        dot->setPosition({ button->getContentWidth() * .85f, button->getContentHeight() * .85f });
        button->addChild(dot, 10);

        // join the left button column made by Node IDs
        if (auto menu = this->getChildByID("left-button-menu")) {
            menu->addChild(button);
            menu->updateLayout();
        }
        else {
            // should not happen: use the bottom left corner so nothing gets covered
            log::warn("left-button-menu not found");
            auto ownMenu = CCMenu::create();
            ownMenu->setPosition({ 24.f, 24.f });
            ownMenu->addChild(button);
            this->addChild(ownMenu, 10);
        }
    }
};
