#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/Toggler.hpp>

#include "audio.hpp"
#include "level.hpp"
#include "popup.hpp"

using namespace geode::prelude;

// Font của game không có dấu tiếng Việt nên chữ trong game để không dấu.
class SilencePopup : public geode::Popup {
protected:
    Ref<GJGameLevel> m_level;
    TextInput* m_input = nullptr;
    std::function<void()> m_onChange;

    void addLabel(char const* text, float y) {
        auto label = CCLabelBMFont::create(text, "bigFont.fnt");
        label->setScale(.5f);
        label->setAnchorPoint({ 0.f, .5f });
        m_mainLayer->addChildAtPosition(label, Anchor::Left, { 30.f, y });
    }

    bool setup(GJGameLevel* level, std::function<void()> onChange) {
        if (!Popup::init(280.f, 160.f)) return false;
        m_level = level;
        m_onChange = std::move(onChange);
        this->setTitle("Discord Mute");

        this->addLabel("Bat mute", 15.f);
        auto toggle = Toggler::createWithStandardSprites(.8f, [this](Toggler*, bool on) {
            level::setEnabled(m_level, on);
            if (!on) audio::request(false, Mod::get()->getSettingValue<bool>("cue"));
            if (m_onChange) m_onChange();
        });
        toggle->setToggled(level::isEnabled(level));
        m_mainLayer->addChildAtPosition(toggle, Anchor::Right, { -55.f, 15.f });

        this->addLabel("Mute tu %", -30.f);
        m_input = TextInput::create(75.f, "50");
        m_input->setCommonFilter(CommonFilter::UFloat);
        m_input->setMaxCharCount(6);
        m_input->setString(fmt::format("{}", level::percent(level)));
        m_mainLayer->addChildAtPosition(m_input, Anchor::Right, { -60.f, -30.f });

        if (!Mod::get()->getSettingValue<bool>("enabled")) {
            auto warning = CCLabelBMFont::create("Mod dang tat trong setting", "chatFont.fnt");
            warning->setScale(.6f);
            warning->setColor({ 255, 90, 90 });
            m_mainLayer->addChildAtPosition(warning, Anchor::Bottom, { 0.f, 15.f });
        }
        return true;
    }

public:
    // Lưu % khi đóng bảng. Ô trống hoặc không hợp lệ thì giữ mức cũ.
    void onClose(CCObject* sender) override {
        if (auto value = utils::numFromString<float>(std::string(m_input->getString()))) {
            level::setPercent(m_level, value.unwrap());
        }
        Popup::onClose(sender);
    }

    static SilencePopup* create(GJGameLevel* level, std::function<void()> onChange) {
        auto popup = new SilencePopup();
        if (popup->setup(level, std::move(onChange))) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

void showSilencePopup(GJGameLevel* level, std::function<void()> onChange) {
    if (auto popup = SilencePopup::create(level, std::move(onChange))) popup->show();
}
