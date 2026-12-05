#pragma once
#include <string>

namespace audio {
    // Khởi động luồng nền. Nếu lần chơi trước bị crash lúc đang tắt tiếng thì khôi phục.
    void start(std::wstring marker, std::wstring muteSound, std::wstring unmuteSound);
    // Yêu cầu tắt/mở tiếng Discord. Trả về ngay, không làm khựng game.
    void request(bool mute, bool playCue);
    // Mở tiếng lại và dừng luồng nền.
    void shutdown();
}
