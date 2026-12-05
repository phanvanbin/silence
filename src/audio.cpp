#include "audio.hpp"

#include <windows.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <tlhelp32.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <set>
#include <thread>

namespace {
    std::mutex g_mutex;
    std::condition_variable g_cv;
    bool g_wantMute = false;
    bool g_cue = true;
    bool g_quit = false;
    std::thread* g_thread = nullptr;
    // bumped on every new request so the worker wakes up
    unsigned g_version = 0;
    std::optional<std::chrono::steady_clock::time_point> g_unmuteAt;
    std::wstring g_customMute, g_customUnmute;
    std::wstring g_marker, g_muteSound, g_unmuteSound;

    template <class T>
    struct Com {
        T* ptr = nullptr;
        Com() = default;
        Com(Com const&) = delete;
        ~Com() { if (ptr) ptr->Release(); }
        T* operator->() const { return ptr; }
        T** out() { return &ptr; }
        void** outVoid() { return reinterpret_cast<void**>(&ptr); }
    };

    bool isDiscordName(wchar_t const* name) {
        for (auto target : { L"Discord.exe", L"DiscordPTB.exe", L"DiscordCanary.exe" }) {
            if (_wcsicmp(name, target) == 0) return true;
        }
        return false;
    }

    // Is any Discord desktop process running (including minimized to tray)?
    bool discordRunning() {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return false;

        PROCESSENTRY32W entry {};
        entry.dwSize = sizeof(entry);
        bool found = false;
        for (BOOL ok = Process32FirstW(snapshot, &entry); ok && !found; ok = Process32NextW(snapshot, &entry)) {
            found = isDiscordName(entry.szExeFile);
        }
        CloseHandle(snapshot);
        return found;
    }

    bool isDiscord(DWORD pid) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) return false;
        wchar_t path[1024];
        DWORD size = 1024;
        bool ok = QueryFullProcessImageNameW(process, 0, path, &size);
        CloseHandle(process);
        if (!ok) return false;

        std::wstring full(path, size);
        auto name = full.substr(full.find_last_of(L'\\') + 1);
        return isDiscordName(name.c_str());
    }

    // Calls fn(control) for every Discord audio session.
    // flow: eRender = output devices, eCapture = input devices (microphones).
    template <class F>
    void forEachDiscordControl(EDataFlow flow, F fn) {
        Com<IMMDeviceEnumerator> enumerator;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                __uuidof(IMMDeviceEnumerator), enumerator.outVoid()))) return;

        Com<IMMDeviceCollection> devices;
        if (FAILED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, devices.out()))) return;

        UINT deviceCount = 0;
        devices->GetCount(&deviceCount);
        for (UINT d = 0; d < deviceCount; d++) {
            Com<IMMDevice> device;
            if (FAILED(devices->Item(d, device.out()))) continue;

            Com<IAudioSessionManager2> manager;
            if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL,
                    nullptr, manager.outVoid()))) continue;

            Com<IAudioSessionEnumerator> sessions;
            if (FAILED(manager->GetSessionEnumerator(sessions.out()))) continue;

            int sessionCount = 0;
            sessions->GetCount(&sessionCount);
            for (int s = 0; s < sessionCount; s++) {
                Com<IAudioSessionControl> control;
                if (FAILED(sessions->GetSession(s, control.out()))) continue;

                Com<IAudioSessionControl2> control2;
                if (FAILED(control->QueryInterface(__uuidof(IAudioSessionControl2), control2.outVoid()))) continue;

                DWORD pid = 0;
                if (FAILED(control2->GetProcessId(&pid)) || !isDiscord(pid)) continue;

                fn(control2.ptr);
            }
        }
    }

    // Calls fn(volume, id) for every Discord playback session.
    template <class F>
    void forEachDiscordSession(F fn) {
        forEachDiscordControl(eRender, [&](IAudioSessionControl2* control) {
            Com<ISimpleAudioVolume> volume;
            if (FAILED(control->QueryInterface(__uuidof(ISimpleAudioVolume), volume.outVoid()))) return;

            LPWSTR rawId = nullptr;
            if (FAILED(control->GetSessionInstanceIdentifier(&rawId))) return;
            std::wstring id = rawId;
            CoTaskMemFree(rawId);

            fn(volume.ptr, id);
        });
    }

    // Discord capturing the mic => in voice. Self-muting in Discord normally
    // keeps the capture stream open, while leaving voice stops it.
    bool inVoice() {
        bool active = false;
        forEachDiscordControl(eCapture, [&](IAudioSessionControl2* control) {
            AudioSessionState state;
            if (SUCCEEDED(control->GetState(&state)) && state == AudioSessionStateActive) active = true;
        });
        return active;
    }

    bool markerExists() {
        return GetFileAttributesW(g_marker.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

    void writeMarker() {
        HANDLE file = CreateFileW(g_marker.c_str(), GENERIC_WRITE, 0, nullptr,
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }

    // Only mute audible sessions, so ones the user muted are left alone.
    int mute(std::set<std::wstring>& ours) {
        // no Discord or not in voice: do nothing and play no sound
        if (!discordRunning() || !inVoice()) return 0;

        int changed = 0;
        forEachDiscordSession([&](ISimpleAudioVolume* volume, std::wstring const& id) {
            BOOL muted = FALSE;
            if (FAILED(volume->GetMute(&muted)) || muted) return;
            // write the marker before muting, in case the game crashes right after
            writeMarker();
            if (SUCCEEDED(volume->SetMute(TRUE, nullptr))) {
                ours.insert(id);
                changed++;
            }
        });
        return changed;
    }

    // all = true: crash recovery (the in-memory list is gone).
    int unmute(std::set<std::wstring>& ours, bool all) {
        int changed = 0;
        forEachDiscordSession([&](ISimpleAudioVolume* volume, std::wstring const& id) {
            if (!all && !ours.count(id)) return;
            if (SUCCEEDED(volume->SetMute(FALSE, nullptr))) changed++;
        });
        if (changed > 0) {
            ours.clear();
            DeleteFileW(g_marker.c_str());
        }
        return changed;
    }

    // follows Windows volume, independent of the in-game SFX slider
    bool tryPlay(std::wstring const& path) {
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
        return PlaySoundW(path.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    }

    void playSound(std::wstring const& custom, std::wstring const& builtIn) {
        if (!tryPlay(custom)) tryPlay(builtIn);
    }

    void worker() {
        bool comReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        std::set<std::wstring> ours;
        bool applied = false;

        std::unique_lock lock(g_mutex);
        while (!g_quit) {
            if (g_unmuteAt && std::chrono::steady_clock::now() >= *g_unmuteAt) {
                g_unmuteAt.reset();
                g_wantMute = false;
            }

            if (g_wantMute != applied) {
                applied = g_wantMute;
                bool cue = g_cue;
                auto custom = applied ? g_customMute : g_customUnmute;
                lock.unlock();
                int count = applied ? mute(ours) : unmute(ours, false);
                // only play a sound if something actually changed
                if (cue && count > 0) playSound(custom, applied ? g_muteSound : g_unmuteSound);
                lock.lock();
                continue;
            }

            // marker present while not muting => restore needed, retry every 3 seconds
            if (!applied && markerExists()) {
                lock.unlock();
                if (discordRunning()) unmute(ours, ours.empty());
                // old sessions are gone (Discord restarted): unmute all next time
                if (markerExists()) ours.clear();
                lock.lock();
            }

            // a request may have arrived while the lock was released
            if (g_quit || g_wantMute != applied) continue;

            unsigned seen = g_version;
            auto woken = [&] { return g_quit || g_version != seen; };
            if (g_unmuteAt) {
                auto deadline = *g_unmuteAt;
                g_cv.wait_until(lock, deadline, woken);
            }
            else if (!applied && markerExists()) g_cv.wait_for(lock, std::chrono::seconds(3), woken);
            else g_cv.wait(lock, woken);
        }
        lock.unlock();

        if (!ours.empty()) unmute(ours, false);
        if (comReady) CoUninitialize();
    }
}

namespace audio {
    void start(std::wstring marker, std::wstring muteSound, std::wstring unmuteSound) {
        if (g_thread) return;
        g_marker = std::move(marker);
        g_muteSound = std::move(muteSound);
        g_unmuteSound = std::move(unmuteSound);
        g_thread = new std::thread(worker);
    }

    void setCustomSounds(std::wstring muteSound, std::wstring unmuteSound) {
        std::lock_guard lock(g_mutex);
        g_customMute = std::move(muteSound);
        g_customUnmute = std::move(unmuteSound);
    }

    void request(bool mute, bool playCue) {
        {
            std::lock_guard lock(g_mutex);
            // called every frame: do nothing unless something changes
            if (g_wantMute == mute && !g_unmuteAt) return;
            g_unmuteAt.reset();
            g_wantMute = mute;
            g_cue = playCue;
            g_version++;
        }
        g_cv.notify_one();
    }

    void unmuteAfter(std::chrono::milliseconds delay, bool playCue) {
        {
            std::lock_guard lock(g_mutex);
            if (!g_wantMute) return;
            g_unmuteAt = std::chrono::steady_clock::now() + delay;
            g_cue = playCue;
            g_version++;
        }
        g_cv.notify_one();
    }

    void shutdown() {
        if (!g_thread) return;
        {
            std::lock_guard lock(g_mutex);
            g_quit = true;
        }
        g_cv.notify_one();
        g_thread->join();
        delete g_thread;
        g_thread = nullptr;
    }
}
