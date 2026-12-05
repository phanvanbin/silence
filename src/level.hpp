#pragma once
#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <algorithm>
#include <string>

// Cài đặt riêng cho từng level, được lưu lại giữa các lần chơi.
namespace level {
    // % cho level chưa từng đặt.
    constexpr double DEFAULT_PERCENT = 50.0;

    // Level đang tự làm chưa có ID nên dùng tên.
    inline std::string key(GJGameLevel* level) {
        int id = level->m_levelID.value();
        if (level->m_levelType != GJLevelType::Editor && id > 0) {
            return "level-" + std::to_string(id);
        }
        return "editor-" + std::string(level->m_levelName);
    }

    inline bool isEnabled(GJGameLevel* level) {
        return geode::Mod::get()->getSavedValue<bool>(key(level) + "-on", true);
    }

    // Mute có thật sự hoạt động ở level này không.
    inline bool isActive(GJGameLevel* level) {
        return geode::Mod::get()->getSettingValue<bool>("enabled") && isEnabled(level);
    }

    inline double percent(GJGameLevel* level) {
        double value = geode::Mod::get()->getSavedValue<double>(key(level) + "-percent", DEFAULT_PERCENT);
        // bản cũ lưu -1 nghĩa là chưa đặt
        if (value < 0.0) return DEFAULT_PERCENT;
        return std::min(value, 100.0);
    }

    // Ghi ra đĩa ngay, để game có crash cũng không mất.
    inline void save() {
        if (geode::Mod::get()->saveData().isErr()) {
            geode::log::warn("Khong luu duoc cai dat level");
        }
    }

    inline void setEnabled(GJGameLevel* level, bool value) {
        geode::Mod::get()->setSavedValue<bool>(key(level) + "-on", value);
        save();
    }

    inline void setPercent(GJGameLevel* level, double value) {
        geode::Mod::get()->setSavedValue<double>(key(level) + "-percent", std::clamp(value, 0.0, 100.0));
        save();
    }
}
