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
static void paintDot(CCDrawNode* dot, GJGameLevel* level) {
    auto color = level::isActive(level)
        ? ccColor4F { .15f, .9f, .25f, 1.f }
        : ccColor4F { .95f, .2f, .2f, 1.f };
    dot->clear();
    dot->drawDot({ 0.f, 0.f }, 5.f, ccColor4F { 1.f, 1.f, 1.f, 1.f });
    dot->drawDot({ 0.f, 0.f }, 3.8f, color);
}

// Pause menu button that opens the mute popup.
class $modify(SilencePauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto play = PlayLayer::get();
        if (!play || play->m_level->isPlatformer()) return;

        // round green button, same style as the other pause menu mod buttons
        auto sprite = CircleButtonSprite::createWithSprite(
            "headphones.png"_spr, 1.f, CircleBaseColor::Green, CircleBaseSize::Medium
        );
        if (!sprite) return;
        sprite->setScale(36.f / sprite->getContentWidth());

        Ref<CCDrawNode> dot = CCDrawNode::create();
        paintDot(dot, play->m_level);

        auto button = CCMenuItemExt::createSpriteExtra(sprite, [dot](CCMenuItemSpriteExtra*) {
            auto play = PlayLayer::get();
            if (!play) return;
            Ref<GJGameLevel> level = play->m_level;
            showSilencePopup(level, [dot, level] { paintDot(dot, level); });
        });
        button->setID("settings-button"_spr);

        // dot sits at the top right of the button
        dot->setPosition({ button->getContentWidth() * .87f, button->getContentHeight() * .87f });
        button->addChild(dot, 10);

        // join the left button column (Node IDs mod), or make our own in the same place
        auto menu = this->getChildByID("left-button-menu");
        if (menu) {
            menu->addChild(button);
            menu->updateLayout();
        }
        else {
            auto ownMenu = CCMenu::create();
            ownMenu->setPosition({ 36.f, CCDirector::get()->getWinSize().height / 2 });
            ownMenu->addChild(button);
            this->addChild(ownMenu, 10);
        }
    }
};
