#pragma once
#include <Geode/Geode.hpp>
#include <functional>

// onChange được gọi khi người chơi đổi cài đặt, để cập nhật chấm trên nút.
void showSilencePopup(GJGameLevel* level, std::function<void()> onChange);
