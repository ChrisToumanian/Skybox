// Included by sound.cpp inside namespace skybox. Only the game thread touches
// codec state. The audio drivers own submitted PCM buffers until completion.
namespace {
using Microsoft::WRL::ComPtr;

struct AudioCom {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~AudioCom() {
        if (SUCCEEDED(result)) CoUninitialize();
    }
};

struct AudioDevice {
    std::string name;
    std::wstring id;
    UINT wave = WAVE_MAPPER;
};

std::wstring friendlyName(IMMDevice* endpoint) {
    ComPtr<IPropertyStore> properties;
    if (FAILED(endpoint->OpenPropertyStore(STGM_READ, &properties))) return {};
    PROPVARIANT value{};
    std::wstring name;
    if (SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value)) &&
        value.vt == VT_LPWSTR && value.pwszVal) name = value.pwszVal;
    PropVariantClear(&value);
    return name;
}

std::vector<AudioDevice> audioDevices(bool mic) {
    AudioCom com;
    ComPtr<IMMDeviceEnumerator> endpoints;
    CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                     IID_PPV_ARGS(&endpoints));
    std::vector<AudioDevice> list{{"Default", {}, WAVE_MAPPER}};
    auto add = [&](const std::wstring& label, const std::wstring& id, UINT index) {
        const int count = WideCharToMultiByte(CP_UTF8, 0, label.data(), int(label.size()),
                                              nullptr, 0, nullptr, nullptr);
        if (!count) return;
        std::string base(count, '\0');
        WideCharToMultiByte(CP_UTF8, 0, label.data(), int(label.size()), base.data(), count, nullptr, nullptr);
        for (char& c : base)
            if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        std::string name = base;
        int suffix = 2;
        while (std::any_of(list.begin(), list.end(), [&](const AudioDevice& d) { return d.name == name; }))
            name = base + " (" + std::to_string(suffix++) + ")";
        list.push_back({name, id, index});
    };
    if (mic) {
        // WinMM's legacy name field truncates at 31 characters. Ask for the
        // corresponding endpoint to distinguish e.g. two long headset names.
        const UINT count = waveInGetNumDevs();
        for (UINT i = 0; i < count; ++i) {
            HWAVEIN device = reinterpret_cast<HWAVEIN>(UINT_PTR(i));
            DWORD size = 0;
            std::wstring name;
            if (endpoints && !waveInMessage(device, DRV_QUERYFUNCTIONINSTANCEIDSIZE,
                                            reinterpret_cast<DWORD_PTR>(&size), 0) && size && size <= 65536) {
                std::wstring id(size / sizeof(wchar_t) + 1, L'\0');
                ComPtr<IMMDevice> endpoint;
                if (!waveInMessage(device, DRV_QUERYFUNCTIONINSTANCEID,
                                   reinterpret_cast<DWORD_PTR>(id.data()), size) &&
                    SUCCEEDED(endpoints->GetDevice(id.c_str(), &endpoint))) name = friendlyName(endpoint.Get());
            }
            WAVEINCAPSW caps{};
            if (name.empty() && !waveInGetDevCapsW(i, &caps, sizeof(caps))) name = caps.szPname;
            add(name, {}, i);
        }
    } else if (endpoints) {
        ComPtr<IMMDeviceCollection> devices;
        UINT count = 0;
        if (SUCCEEDED(endpoints->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices)))
            devices->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            ComPtr<IMMDevice> endpoint;
            LPWSTR id = nullptr;
            if (SUCCEEDED(devices->Item(i, &endpoint)) && SUCCEEDED(endpoint->GetId(&id))) {
                add(friendlyName(endpoint.Get()), id, WAVE_MAPPER);
                CoTaskMemFree(id);
            }
        }
    }
    return list;
}

bool findAudioDevice(bool mic, const std::string& name, AudioDevice& out) {
    if (name.empty() || name == "Default") return true;
    for (const auto& device : audioDevices(mic)) {
        if (device.name != name) continue;
        out = device;
        return true;
    }
    return false;
}

constexpr int voiceRate = 16000, voiceSamples = voiceRate / 50, maxVoiceBytes = 120;
constexpr WAVEFORMATEX voiceFormat{WAVE_FORMAT_PCM, 1, voiceRate, 2 * voiceRate, 2, 16, 0};
using VoiceFrame = std::array<opus_int16, voiceSamples>;

struct SpeechEncoder {
    std::unique_ptr<OpusEncoder, decltype(&opus_encoder_destroy)> codec{
        opus_encoder_create(voiceRate, 1, OPUS_APPLICATION_VOIP, nullptr), opus_encoder_destroy};
    static constexpr int tail = 10;
    int remaining = 0;

    bool configure() {
        return codec && opus_encoder_ctl(codec.get(), OPUS_SET_BITRATE(16000)) == OPUS_OK &&
               opus_encoder_ctl(codec.get(), OPUS_SET_COMPLEXITY(3)) == OPUS_OK &&
               opus_encoder_ctl(codec.get(), OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE)) == OPUS_OK;
    }

    std::string encode(const VoiceFrame& pcm) {
        // Open near -46 dBFS RMS and keep the final 200 ms of quiet syllables.
        int64_t energy = 0;
        for (int sample : pcm) energy += sample * sample;
        if (energy >= 160 * 160 * voiceSamples) remaining = tail;
        else if (remaining) --remaining;
        else return {};
        unsigned char packet[maxVoiceBytes];
        int size = opus_encode(codec.get(), pcm.data(), voiceSamples, packet, maxVoiceBytes);
        if (size <= 0) return {};
        return {reinterpret_cast<const char*>(packet), size_t(size)};
    }
};

struct Talker {
    std::unique_ptr<OpusDecoder, decltype(&opus_decoder_destroy)> decoder{
        opus_decoder_create(voiceRate, 1, nullptr), opus_decoder_destroy};
    IXAudio2SourceVoice* source = nullptr;
    std::array<VoiceFrame, 6> frames{};
    size_t next = 0;

    ~Talker() {
        if (source) source->DestroyVoice();
    }
    bool open(IXAudio2* engine) {
        return decoder && SUCCEEDED(engine->CreateSourceVoice(&source, &voiceFormat)) &&
               SUCCEEDED(source->Start());
    }
    UINT32 queued() const {
        XAUDIO2_VOICE_STATE state{};
        source->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        return state.BuffersQueued;
    }
    bool submit(IXAudio2MasteringVoice* master, const unsigned char* data, int size, float gain, float pan) {
        // XAudio2 consumes buffers FIFO. Never reuse a slot while it is
        // playing, or grow the queue past 120 ms on a network burst.
        const auto pending = queued();
        if (pending >= frames.size()) return false;
        auto& pcm = frames[next];
        if (opus_decode(decoder.get(), data, size, pcm.data(), voiceSamples, 0) != voiceSamples) return false;
        XAUDIO2_VOICE_DETAILS format{};
        master->GetVoiceDetails(&format);
        if (format.InputChannels >= 2) {
            float matrix[XAUDIO2_MAX_AUDIO_CHANNELS]{};
            matrix[0] = 1.f - std::max(0.f, pan);
            matrix[1] = 1.f + std::min(0.f, pan);
            if (FAILED(source->SetOutputMatrix(master, 1, format.InputChannels, matrix))) return false;
        }
        if (FAILED(source->SetVolume(gain))) return false;
        XAUDIO2_BUFFER buffer{};
        buffer.AudioBytes = sizeof(VoiceFrame);
        // A single silent lead frame absorbs uneven game/network ticks at
        // the beginning of each utterance. It lives outside the PCM ring.
        if (!pending) {
            static constexpr VoiceFrame lead{};
            buffer.pAudioData = reinterpret_cast<const BYTE*>(lead.data());
            if (FAILED(source->SubmitSourceBuffer(&buffer))) return false;
        }
        buffer.pAudioData = reinterpret_cast<const BYTE*>(pcm.data());
        if (FAILED(source->SubmitSourceBuffer(&buffer))) return false;
        next = (next + 1) % frames.size();
        return true;
    }
};
} // namespace

struct Sound::Input {
    SpeechEncoder encoder;
    HWAVEIN handle = nullptr;
    std::string name;
    struct Slot {
        WAVEHDR header{};
        VoiceFrame pcm{};
    };
    std::array<Slot, 6> slots{};
    size_t next = 0;

    ~Input() {
        if (!handle) return;
        waveInReset(handle);
        for (auto& s : slots)
            if (s.header.dwFlags & WHDR_PREPARED) waveInUnprepareHeader(handle, &s.header, sizeof(WAVEHDR));
        waveInClose(handle);
    }

    bool open(const std::string& requested) {
        name = requested;
        AudioDevice device;
        if (!findAudioDevice(true, name, device) || !encoder.configure() ||
            waveInOpen(&handle, device.wave, &voiceFormat, 0, 0, CALLBACK_NULL)) return false;
        for (auto& s : slots) {
            s.header.lpData = reinterpret_cast<LPSTR>(s.pcm.data());
            s.header.dwBufferLength = sizeof(VoiceFrame);
            if (waveInPrepareHeader(handle, &s.header, sizeof(WAVEHDR)) ||
                waveInAddBuffer(handle, &s.header, sizeof(WAVEHDR))) return false;
        }
        return waveInStart(handle) == MMSYSERR_NOERROR;
    }
};

std::vector<std::string> Sound::devices(bool mic) {
    std::vector<std::string> names;
    for (const auto& device : audioDevices(mic)) names.push_back(device.name);
    return names;
}

bool Sound::supportsMicrophone(const std::string& name) {
    AudioDevice device;
    // Format capability only. No input handle is opened and no samples are read.
    return findAudioDevice(true,name,device) &&
           waveInOpen(nullptr,device.wave,&voiceFormat,0,0,WAVE_FORMAT_QUERY)==MMSYSERR_NOERROR;
}

bool Sound::microphone(const std::string& name, bool enable) {
    if (enable && input && input->name == name) return true;
    input.reset();
    if (!enable) return true;
    auto next = std::make_unique<Input>();
    if (!next->open(name)) return false;
    input = std::move(next);
    return true;
}

bool Sound::capturing() const {
    return bool(input);
}

std::vector<std::string> Sound::capture() {
    std::vector<std::string> packets;
    if (!input) return packets;
    for (size_t i = 0; i < input->slots.size(); ++i) {
        auto& slot = input->slots[input->next];
        auto& header = slot.header;
        if (!(header.dwFlags & WHDR_DONE)) break;
        if (header.dwBytesRecorded == sizeof(VoiceFrame)) {
            auto packet = input->encoder.encode(slot.pcm);
            if (!packet.empty()) packets.push_back(std::move(packet));
        }
        header.dwBytesRecorded = 0;
        if (waveInAddBuffer(input->handle, &header, sizeof(header))) {
            input.reset();
            return {};
        }
        input->next = (input->next + 1) % input->slots.size();
    }
    return packets;
}

std::string Sound::voiceProbe() {
    SpeechEncoder encoder;
    VoiceFrame quiet{}, tone{};
    if (!encoder.configure() || !encoder.encode(quiet).empty()) return {};
    for (int i = 0; i < voiceSamples; ++i)
        tone[i] = opus_int16(8500. * sin(6.283185307179586 * 250. * i / voiceRate));
    auto packet = encoder.encode(tone);
    for (int i = 0; i < SpeechEncoder::tail; ++i)
        if (encoder.encode(quiet).empty()) return {};
    if (!encoder.encode(quiet).empty()) return {};
    return packet;
}
