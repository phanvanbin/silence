#pragma once
#include <chrono>
#include <string>

namespace audio {
    // Starts the worker thread. Restores audio if the game crashed while muted.
    void start(std::wstring marker, std::wstring muteSound, std::wstring unmuteSound);
    // Sets the player's own sound files. A missing or unplayable file uses the built-in one.
    void setCustomSounds(std::wstring muteSound, std::wstring unmuteSound);
    // Requests Discord mute/unmute. Returns immediately to avoid stutter.
    void request(bool mute, bool playCue);
    // Stays muted for the given time, then unmutes. Any later request() cancels this.
    void unmuteAfter(std::chrono::milliseconds delay, bool playCue);
    // Unmutes and stops the worker thread.
    void shutdown();
}
