#include "audio.hpp"

#include <windows.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <tlhelp32.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <set>
#include <thread>

namespace {
    std::mutex g_mutex;
    std::condition_variable g_cv;
    bool g_wantMute = false;
    bool g_cue = true;
    bool g_quit = false;
    std::thread* g_thread = nullptr;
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

    // Có tiến trình Discord desktop nào đang chạy không (kể cả thu nhỏ ở khay).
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

    // Gọi fn(control) cho mọi audio session của Discord.
    // flow: eRender = thiết bị phát, eCapture = thiết bị thu (micro).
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

    // Gọi fn(volume, id) cho mọi session phát tiếng của Discord.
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

    // Discord đang thu micro => đang ở trong voice. Tự mute mic trong Discord
    // thường vẫn giữ luồng thu, còn rời voice thì luồng thu dừng.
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

    // Chỉ tắt những session đang có tiếng, để không đụng vào cái bạn tự mute.
    int mute(std::set<std::wstring>& ours) {
        // không mở Discord hoặc không ở trong voice thì không làm gì, cũng không phát âm báo
        if (!discordRunning() || !inVoice()) return 0;

        int changed = 0;
        forEachDiscordSession([&](ISimpleAudioVolume* volume, std::wstring const& id) {
            BOOL muted = FALSE;
            if (FAILED(volume->GetMute(&muted)) || muted) return;
            // ghi dấu trước khi tắt, phòng khi game crash ngay sau đó
            writeMarker();
            if (SUCCEEDED(volume->SetMute(TRUE, nullptr))) {
                ours.insert(id);
                changed++;
            }
        });
        return changed;
    }

    // all = true: dùng để khôi phục sau crash (không còn danh sách trong bộ nhớ).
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

    void playSound(std::wstring const& path) {
        // đi theo âm lượng Windows, không phụ thuộc thanh SFX trong game
        PlaySoundW(path.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
    }

    void worker() {
        bool comReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        std::set<std::wstring> ours;
        bool applied = false;

        std::unique_lock lock(g_mutex);
        while (true) {
            // còn dấu mà không ở trạng thái tắt tiếng => cần khôi phục, thử lại mỗi 3 giây
            if (!applied && markerExists()) {
                lock.unlock();
                if (discordRunning()) unmute(ours, ours.empty());
                // session cũ đã biến mất (Discord khởi động lại) thì lần sau mở tất cả
                if (markerExists()) ours.clear();
                lock.lock();
            }

            auto changed = [&] { return g_quit || g_wantMute != applied; };
            if (!applied && markerExists()) g_cv.wait_for(lock, std::chrono::seconds(3), changed);
            else g_cv.wait(lock, changed);

            if (g_quit) break;
            if (g_wantMute == applied) continue;

            applied = g_wantMute;
            bool cue = g_cue;
            lock.unlock();
            int count = applied ? mute(ours) : unmute(ours, false);
            // chỉ báo khi thật sự có thay đổi
            if (cue && count > 0) playSound(applied ? g_muteSound : g_unmuteSound);
            lock.lock();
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

    void request(bool mute, bool playCue) {
        {
            std::lock_guard lock(g_mutex);
            if (g_wantMute == mute) return;
            g_wantMute = mute;
            g_cue = playCue;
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
