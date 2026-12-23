// Plays the wav files in AVIator\sounds: one channel for the voice, one for the horn. 16-bit mono PCM.
//
// No threads and no callbacks: ViceHook unloads the plugin between two frames, and nothing of ours may still run then.
// Buffers live on the process heap and are left behind on unload, so a clip that is playing just finishes.
#pragma once
#include <windows.h>
#include <mmsystem.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace snd {

struct Clip {
    std::string name;
    int rate = 0;
    std::vector<int16_t> pcm;
};

inline bool loadWav(const std::wstring& path, Clip& c) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    std::vector<uint8_t> b(std::min<DWORD>(GetFileSize(f, nullptr), 4u << 20));
    DWORD got = 0;
    const bool read = !b.empty() && ReadFile(f, b.data(), DWORD(b.size()), &got, nullptr) && got == b.size();
    CloseHandle(f);
    if (!read || b.size() < 44 || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4))
        return false;
    const auto u32 = [&](size_t i) {
        uint32_t v;
        std::memcpy(&v, &b[i], 4);
        return v;
    };
    const auto u16 = [&](size_t i) {
        uint16_t v;
        std::memcpy(&v, &b[i], 2);
        return v;
    };
    bool format = false;
    for (size_t i = 12; i + 8 <= b.size();) {
        const size_t len = u32(i + 4), body = i + 8;
        if (!std::memcmp(&b[i], "fmt ", 4) && len >= 16 && body + 16 <= b.size()) {
            c.rate = int(u32(body + 4));
            format = u16(body) == 1 && u16(body + 2) == 1 && u16(body + 14) == 16 && c.rate >= 8000 && c.rate <= 48000;
        } else if (!std::memcmp(&b[i], "data", 4)) {
            const size_t n = std::min(len, b.size() - body) / 2;
            c.pcm.resize(n);
            if (n) std::memcpy(c.pcm.data(), &b[body], n * 2);
        }
        i = body + len + (len & 1);
    }
    return format && !c.pcm.empty();
}

// One after the other, at the rate of the second.
inline Clip join(const Clip& a, const Clip& b) {
    Clip c;
    c.name = b.name;
    c.rate = b.rate;
    const double step = double(a.rate) / b.rate;
    for (double at = 0; at + 1 < double(a.pcm.size()); at += step) {
        const size_t i = size_t(at);
        c.pcm.push_back(int16_t(a.pcm[i] + (a.pcm[i + 1] - a.pcm[i]) * (at - double(i))));
    }
    c.pcm.insert(c.pcm.end(), b.pcm.begin(), b.pcm.end());
    return c;
}

class Channel {
public:
    bool busy() const { return s_ && s_->playing && !(s_->hdr.dwFlags & WHDR_DONE); }
    void stop() {
        if (busy()) waveOutReset(s_->dev);
        done();
    }
    bool play(const Clip& c, double volume) {
        if (!s_)
            s_ = static_cast<State*>(
                HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(State)));  // never freed: see above
        if (!s_) return false;
        stop();
        if (s_->dev && s_->rate != c.rate) {
            waveOutClose(s_->dev);
            s_->dev = nullptr;
        }
        if (!s_->dev) {
            const DWORD now = GetTickCount();
            if (retry_ && int(now - retry_) < 0) return false;
            WAVEFORMATEX f{};
            f.wFormatTag = WAVE_FORMAT_PCM;
            f.nChannels = 1;
            f.nSamplesPerSec = DWORD(c.rate);
            f.wBitsPerSample = 16;
            f.nBlockAlign = 2;
            f.nAvgBytesPerSec = f.nSamplesPerSec * 2;
            if (waveOutOpen(&s_->dev, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
                s_->dev = nullptr;
                retry_ = (now + 15000) | 1;
                return false;
            }
            s_->rate = c.rate;
        }
        const size_t n = std::min(c.pcm.size(), std::size(s_->pcm));
        for (size_t i = 0; i < n; ++i) s_->pcm[i] = int16_t(c.pcm[i] * volume);
        s_->hdr = {};
        s_->hdr.lpData = reinterpret_cast<LPSTR>(s_->pcm);
        s_->hdr.dwBufferLength = DWORD(n * 2);
        // device gone: opened again next time
        if (waveOutPrepareHeader(s_->dev, &s_->hdr, sizeof s_->hdr) != MMSYSERR_NOERROR ||
            waveOutWrite(s_->dev, &s_->hdr, sizeof s_->hdr) != MMSYSERR_NOERROR) {
            waveOutClose(s_->dev);
            s_->dev = nullptr;
            return false;
        }
        s_->playing = true;
        return true;
    }

private:
    struct State {
        HWAVEOUT dev;
        WAVEHDR hdr;
        int rate;
        bool playing;
        int16_t pcm[48000 * 4];
    };
    State* s_ = nullptr;
    DWORD retry_ = 0;
    void done() {
        if (s_ && s_->playing) {
            waveOutUnprepareHeader(s_->dev, &s_->hdr, sizeof s_->hdr);
            s_->playing = false;
        }
    }
};
}  // namespace snd
