#pragma once
#include <Geode/Geode.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <algorithm>
#include <string>

// Per-level settings, kept between sessions.
namespace level {
    // % for levels that were never configured.
    constexpr double DEFAULT_PERCENT = 50.0;

    // Editor levels have no ID yet, so use the name.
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

    // Whether mute actually applies to this level.
    inline bool isActive(GJGameLevel* level) {
        return geode::Mod::get()->getSettingValue<bool>("enabled") && isEnabled(level);
    }

    inline double percent(GJGameLevel* level) {
        double value = geode::Mod::get()->getSavedValue<double>(key(level) + "-percent", DEFAULT_PERCENT);
        // older versions stored -1 for "not set"
        if (value < 0.0) return DEFAULT_PERCENT;
        return std::min(value, 100.0);
    }

    // Write to disk now so a crash does not lose it.
    inline void save() {
        if (geode::Mod::get()->saveData().isErr()) {
            geode::log::warn("Could not save level settings");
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
