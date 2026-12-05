#pragma once
#include <Geode/Geode.hpp>
#include <functional>

// onChange runs when the player changes a setting, to refresh the dot.
void showSilencePopup(GJGameLevel* level, std::function<void()> onChange);
