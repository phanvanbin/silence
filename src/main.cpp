#include <Geode/Geode.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/binding/ButtonSprite.hpp>

#include "audio.hpp"
#include "level.hpp"
#include "popup.hpp"

using namespace geode::prelude;

static void setSilenced(bool value) {
    audio::request(value, Mod::get()->getSettingValue<bool>("cue"));
}

$on_mod(Loaded) {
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
    bool shouldSilence() {
        auto mod = Mod::get();
        if (!mod->getSettingValue<bool>("enabled")) return false;
        if (m_level->isPlatformer()) return false;
        if (!level::isEnabled(m_level)) return false;
        if (m_isPracticeMode && !mod->getSettingValue<bool>("in-practice")) return false;
        if (m_isTestMode && !mod->getSettingValue<bool>("in-startpos")) return false;
        if (m_hasCompletedLevel || m_levelEndAnimationStarted) return false;
        if (m_player1 && m_player1->m_isDead) return false;
        if (m_player2 && m_player2->m_isDead) return false;
        return this->getCurrentPercent() >= level::percent(m_level);
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        setSilenced(this->shouldSilence());
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        // noclip hoặc spike chống cheat thì player không chết thật
        if (player && player->m_isDead) setSilenced(false);
    }

    void resetLevel() {
        setSilenced(false);
        PlayLayer::resetLevel();
    }

    void levelComplete() {
        setSilenced(false);
        PlayLayer::levelComplete();
    }

    void pauseGame(bool unfocused) {
        if (Mod::get()->getSettingValue<bool>("unmute-on-pause")) setSilenced(false);
        PlayLayer::pauseGame(unfocused);
    }

    void onQuit() {
        setSilenced(false);
        PlayLayer::onQuit();
    }
};

// Chấm xanh = mute đang bật cho level này, đỏ = đang tắt.
static void paintDot(CCDrawNode* dot, GJGameLevel* level) {
    auto color = level::isActive(level)
        ? ccColor4F { .15f, .9f, .25f, 1.f }
        : ccColor4F { .95f, .2f, .2f, 1.f };
    dot->clear();
    dot->drawDot({ 0.f, 0.f }, 5.f, ccColor4F { 1.f, 1.f, 1.f, 1.f });
    dot->drawDot({ 0.f, 0.f }, 3.8f, color);
}

// Nút mở bảng bật/tắt mute trong menu pause.
class $modify(SilencePauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto play = PlayLayer::get();
        if (!play || play->m_level->isPlatformer()) return;

        auto sprite = ButtonSprite::create("Discord");
        sprite->setScale(.5f);

        Ref<CCDrawNode> dot = CCDrawNode::create();
        paintDot(dot, play->m_level);

        auto button = geode::Button::createWithNode(sprite, [dot](geode::Button*) {
            auto play = PlayLayer::get();
            if (!play) return;
            Ref<GJGameLevel> level = play->m_level;
            showSilencePopup(level, [dot, level] { paintDot(dot, level); });
        });
        button->setID("settings-button"_spr);

        // chấm nằm ở góc trên bên phải của nút
        dot->setPosition({ button->getContentWidth() - 1.f, button->getContentHeight() - 1.f });
        button->addChild(dot, 10);

        this->addChildAtPosition(button, Anchor::TopLeft, { 50.f, -20.f }, false);
    }
};
