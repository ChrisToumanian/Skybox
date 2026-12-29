#include "sound.hpp"
#include "wildlife_audio.hpp"
#include "net.hpp"
#include <xaudio2.h>
#include <mmsystem.h>
#include <mmddk.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <opus.h>
#include <fstream>
#include <array>
#include <map>
#include <initguid.h>
#include <propkeydef.h>
#include <functiondiscoverykeys_devpkey.h>
namespace skybox {
#include "voice_audio.inl"
namespace {
enum Clip { Sand = 0, Grass = 3, Stone = 6, Wood = 9, Jump = 12, Land, Place, Remove, Wind, Thunder,
            Wild=18, Receiver=Wild+19, Exhaust, Tread, Skid, Gear, Horn, Rain, Count };
enum Channel { WindLoop, ReceiverLoop, RainLoop, EngineLoop, TyreLoop, SlipLoop, FirstShot, Voices=FirstShot+9 };

// Non-resonant, overlapping bands of turbulence. Warm each filter with
// the end of its own noise sequence so neither loop ticks at the seam.
void weatherClips(std::array<std::vector<BYTE>, Count>& clips) {
    for (Clip id:{Wind,Rain}) {
        const int length=(id==Wind ? 17 : 11)*24000;
        auto& out=clips[id];
        out.reserve(length*2);
        double air=0.,mid=0.,low=0.,deep=0.,drops=0.,wash=0.;
        for (int i=-8192;i<length;++i) {
            unsigned index=unsigned(i<0 ? i+length : i);
            unsigned bits=hash32(index+(id==Wind ? 0xac71605bu : 0x893afb21u));
            double white=double(bits&65535)/32768.-1.;
            air=mix(air,white,id==Wind ? .41 : .76);
            mid=mix(mid,air,id==Wind ? .13 : .27);
            low=mix(low,mid,.043);
            deep=mix(deep,low,.014);
            double sample;
            if (id==Wind) {
                sample=.055*(low-deep)+.018*(mid-low)+.006*(air-mid);
            } else {
                // Short nearby impacts over a diffuse wash. The decay of
                // individual drops is much quicker than the runoff below.
                drops*=.994;
                wash*=.9983;
                if ((bits>>16)<145u) {
                    double size=double(bits>>16)/145.;
                    drops+=.24+.8*size;
                    wash+=.28*size;
                }
                sample=(.012+.022*drops)*(air-mid)+(.019+.028*wash)*(mid-low);
            }
            if (i<0) continue;
            int pcm=int(std::clamp(sample,-1.,1.)*32767.);
            out.push_back(BYTE(pcm));
            out.push_back(BYTE(pcm>>8));
        }
    }
}

// Two seconds at 2400 rpm, two firing pulses per crankshaft revolution.
// Vary pressure slightly across the cylinders and engine cycles. The wind,
// rolling tyre and rubber scrub need independent pitches and envelopes.
void motorClips(std::array<std::vector<BYTE>, Count>& clips) {
    constexpr int length=48000;
    constexpr double tau=6.283185307179586;
    auto emit=[&](Clip clip,double value){
        int pcm=int(std::clamp(value,-1.,1.)*32767.);
        clips[clip].push_back(BYTE(pcm));
        clips[clip].push_back(BYTE(pcm >> 8));
    };
    for (auto i : {Exhaust,Tread,Skid}) clips[i].reserve(2*length);
    // Warm the filters with the loop tail so they meet across the splice.
    double fast=0.,mid=0.,low=0.,deep=0.;
    for (int i=-1100;i<length;++i) {
        double white=double(hash32(unsigned((i+length)%length))&65535)/32768.-1.;
        fast=mix(fast,white,.42);
        mid=mix(mid,white,.16);
        low=mix(low,white,.055);
        deep=mix(deep,white,.012);
        if (i<0) continue;
        const double t=tau*i/length;
        const double phase=t*160.+.33*sin(t*3.)+.16*sin(t*9.);
        const double pulse=phase/tau-floor(phase/tau);
        double pressure=(1.-pulse)*(1.-pulse)*sin(pulse*tau*.5);
        double firing=.26*sin(phase)+.18*sin(2.*phase-.7)+.08*sin(phase*.5+.3);
        double rasp=sin(phase*3.)+.75*sin(phase*5.+.7)+1.6*(mid-deep);
        emit(Exhaust,(firing+.52*pressure*rasp)*(1.+.13*sin(phase*.25)+.08*sin(t*13.))+.24*(low-deep));
        emit(Tread,1.85*(low-deep)+.44*(mid-low)+.1*(fast-mid));
        double squeal=t*1710.+2.6*sin(23.*t)+1.9*sin(38.*t);
        emit(Skid,(.11*sin(squeal)+.7*(fast-low)+.12*white)*(.84+.15*sin(t*7.)));
        if (i<3600) {
            // A damped drivetrain knock, followed by a quieter latch.
            double s=i/24000.;
            double hit=exp(-39.*s)*sin(770.*s-1380.*s*s);
            double latch=s>.034 ? exp(-77.*(s-.034))*sin(1490.*(s-.034)) : 0.;
            emit(Gear,(.52*hit+.22*latch)+.53*(fast-low)*exp(-37.*s));
        }
    }
    // Two diaphragm horns on one relay. Their pitches rise independently
    // as each diaphragm starts, then decay into a short metallic ring.
    constexpr int honk=8400;
    clips[Horn].reserve(2*honk);
    for (int i=0;i<honk;++i) {
        const double t=i/24000.;
        auto diaphragm=[&](double hz,double onset,double decay) {
            double s=std::max(0.,t-onset);
            double phase=tau*hz*(s-.00059*(1.-exp(-86.*s)));
            double release=std::max(0.,s-.219);
            double body=sin(phase)+.39*sin(2.*phase+.8)+.21*sin(3.*phase-.2);
            double buzz=.21*sin(4.*phase+.3)+.11*sin(6.*phase-.5);
            return smooth(0.,.014,s)*exp(-decay*release)*(body+buzz*exp(-65.*release));
        };
        double relay=(double(hash32(unsigned(i))&65535)/32768.-1.)*exp(-195.*t);
        emit(Horn,(1.-smooth(.32,.35,t))*(.29*diaphragm(397.,0.,39.)+
                  .24*diaphragm(491.,.006,54.)+.052*relay));
    }
}
int ground(const Body& b, const Planet& p, const Blocks& blocks) {
    for (const auto& o : blocks) {
        Vec q = o.axes.local(b.foot - o.center);
        if (fabs(q.y - o.halfExtents().y) < .039 && o.overlaps(b.foot - o.axes.y * .08))
            return o.finish / 2 == 2 ? Wood : Stone;
    }
    Sample s = sample(p, b.axes.y);
    if (b.foot.length() > p.radius + s.height + .038 || s.rock > .55 || s.heat < .23)
        return Stone;
    return p.ocean && s.height > 1.5 && s.moisture > .37 ? Grass : Sand;
}
} // namespace
struct Sound::Mixer {
    AudioCom com;
    IXAudio2* engine = nullptr;
    IXAudio2MasteringVoice* master = nullptr;
    IXAudio2SourceVoice* voices[Voices]{};
    std::map<std::string, Talker> talkers;
    struct {
        double rpm=810., load=0., tyres=0., skid=0., gain=0., shift=0.;
        int gear=0;
    } car;
    Vec listener{}, right{};
    bool audible=false, submerged=false;
    WildlifeAudio animals;
    std::array<std::vector<BYTE>, Count> clips;
    // Align the impact rather than the beginning of each recording. Values
    // are offsets in milliseconds into the bundled mono recordings.
    static constexpr unsigned lead[] = {50, 85, 95, 115, 108, 115, 65, 65, 61, 67, 75, 95};
    ~Mixer() {
        talkers.clear();
        for (auto voice : voices)
            if (voice)
                voice->DestroyVoice();
        if (master)
            master->DestroyVoice();
        if (engine)
            engine->Release();
    }
    bool init(bool muted, const wchar_t* device) {
        if (FAILED(XAudio2Create(&engine)) ||
            FAILED(engine->CreateMasteringVoice(&master, XAUDIO2_DEFAULT_CHANNELS,
                                                XAUDIO2_DEFAULT_SAMPLERATE, 0, device)))
            return false;
        if (muted && FAILED(master->SetVolume(0)))
            return false;
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, 24000, 48000, 2, 16, 0};
        for (auto& voice : voices)
            if (FAILED(engine->CreateSourceVoice(&voice, &format, XAUDIO2_VOICE_USEFILTER)))
                return false;
        const char* names[] = {"sand0",  "sand1",  "sand2",  "grass0", "grass1", "grass2",
                               "stone0", "stone1", "stone2", "wood0",  "wood1",  "wood2",
                               "jump",   "land",   "place",  "remove", nullptr, "thunder",
                               "thump", "bear", "wolf", "cougar", "fox", "squirrel", "deer", "hiss", "scurry",
                               "warble", "whistle", "chirrup", "hawk", "gull", "gulltrill",
                               "parrot", "chatter", "wings", "shoal"};
        static_assert(std::size(names)==Receiver);
        for (int i = 0; i < Receiver; ++i) {
            if (i==Wind) continue; // Generated with rain to avoid the recording's fixed harmonics.
            // Bundled mono PCM16 files all have a canonical 44 byte RIFF header.
            std::ifstream file(home() / "audio" / (std::string(names[i]) + ".wav"),
                               std::ios::binary | std::ios::ate);
            auto length = file.tellg();
            if (length <= 44 || length > 2000000)
                return false;
            file.seekg(44);
            clips[i].resize(size_t(length) - 44);
            if (!file.read(reinterpret_cast<char*>(clips[i].data()), std::streamsize(clips[i].size())))
                return false;
        }
        // Mono analog receiver noise. A short FIR cuts the rumble and
        // highest frequencies. Wrap the taps so the loop has no splice.
        auto& noise = clips[Receiver];
        constexpr unsigned samples = 3 * 24000;
        noise.reserve(samples * 2);
        auto tap = [=](unsigned i) { return int(hash32(i % samples) & 65535) - 32768; };
        for (unsigned i = 0; i < samples; ++i) {
            int sample = (tap(i) + tap(i + 1) - tap(i + 3) - tap(i + 4)) / 5;
            noise.push_back(BYTE(sample));
            noise.push_back(BYTE(sample >> 8));
        }
        weatherClips(clips);
        motorClips(clips);
        return true;
    }
};
Sound::Sound() = default;
Sound::~Sound() = default;
bool Sound::ready() const {
    return bool(mixer);
}
void Sound::start(bool muted) {
    input.reset();
    mixer.reset();
    mutedOutput = muted;
    selectOutput({});
}
bool Sound::selectOutput(const std::string& name) {
    AudioDevice device;
    if (!findAudioDevice(false, name, device)) return false;
    // Keep the current sink playing if the requested endpoint disappeared.
    auto next = std::make_unique<Mixer>();
    if (!next->init(mutedOutput, device.id.empty() ? nullptr : device.id.c_str())) return false;
    mixer = std::move(next);
    play(Wind, 0);
    play(Rain, 0);
    play(Receiver, 0);
    play(Exhaust, 0);
    play(Tread, 0);
    play(Skid, 0);
    return true;
}
void Sound::silenceVoices() {
    if (mixer) mixer->talkers.clear();
}
bool Sound::hear(const std::string& name, const std::string& packet, float gain, float pan) {
    if (!mixer || !validName(name) || !std::isfinite(gain) || !std::isfinite(pan) ||
        gain <= 0 || packet.empty() || packet.size() > maxVoiceBytes) return false;
    const auto* bytes = reinterpret_cast<const unsigned char*>(packet.data());
    if (opus_packet_get_nb_channels(bytes) != 1 ||
        opus_packet_get_nb_samples(bytes, int(packet.size()), voiceRate) != voiceSamples) return false;

    auto& peers = mixer->talkers;
    auto peer = peers.find(name);
    if (peer == peers.end()) {
        // Bound the number of independent decoders even across player churn.
        if (peers.size() >= 16) {
            auto idle = std::find_if(peers.begin(), peers.end(),
                                     [](const auto& p) { return !p.second.queued(); });
            if (idle == peers.end()) return false;
            peers.erase(idle);
        }
        peer = peers.try_emplace(name).first;
        if (!peer->second.open(mixer->engine)) {
            peers.erase(peer);
            return false;
        }
    }
    return peer->second.submit(mixer->master, bytes, int(packet.size()),
                               std::min(1.f, gain), std::clamp(pan, -1.f, 1.f));
}
void Sound::play(int id, float gain, float pitch, float pan, float cutoff) {
    if (!mixer)
        return;
    int channel=id==Wind ? WindLoop : id==Rain ? RainLoop : id==Receiver ? ReceiverLoop :
                id==Exhaust ? EngineLoop : id==Tread ? TyreLoop : id==Skid ? SlipLoop : FirstShot;
    for (int i = channel; i < Voices; ++i) {
        auto* voice = mixer->voices[i];
        XAUDIO2_VOICE_STATE state{};
        voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (state.BuffersQueued)
            continue;
        auto& data = mixer->clips[id];
        XAUDIO2_BUFFER buffer{};
        buffer.pAudioData = data.data();
        if (id < Jump)
            buffer.PlayBegin = 24 * Mixer::lead[id];
        buffer.AudioBytes = UINT32(data.size());
        buffer.Flags = XAUDIO2_END_OF_STREAM;
        if (channel<FirstShot)
            buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
        XAUDIO2_VOICE_DETAILS format{};
        mixer->master->GetVoiceDetails(&format);
        if (format.InputChannels == 2) {
            float stereo[] = {1.f-std::max(0.f,pan),1.f+std::min(0.f,pan)};
            voice->SetOutputMatrix(mixer->master,1,2,stereo);
        }
        XAUDIO2_FILTER_PARAMETERS filter{LowPassFilter,cutoff,1.f};
        voice->SetFilterParameters(&filter);
        voice->SetVolume(gain);
        voice->SetFrequencyRatio(pitch);
        voice->SubmitSourceBuffer(&buffer);
        if (channel<EngineLoop || channel>=FirstShot)
            voice->Start();
        return;
    }
}
void Sound::wildlife(const WildlifeView& scene,double clock) {
    if (!mixer || !mixer->audible) return;
    const auto cue=mixer->animals.sample(scene,clock,mixer->listener,mixer->right,mixer->submerged);
    if (cue.clip>=0) play(Wild+cue.clip,cue.gain,cue.pitch,cue.pan,cue.cutoff);
}
void Sound::thunder(double distance, double pan, uint32_t seed, bool closedCabin) {
    float volume = float((closedCabin ? .43 : .85) / (1. + distance / 380.));
    float pitch = .93f + .001f * float(hash32(seed) % 120);
    // Distant thunder loses its sharp attack before the low rumble.
    play(Thunder, volume, pitch, float(pan*.72), float((closedCabin ? .42 : 1.) / (1. + distance/185.)));
}
void Sound::horn(Vec point) {
    if (!mixer || !mixer->audible) return;
    Vec offset=point-mixer->listener;
    double distance=offset.length();
    if (distance>=95.) return;
    double level=(1.-smooth(55.,95.,distance))/sqrt(1.+.017*distance*distance);
    double pan=.84*dot(offset,mixer->right)/std::max(3.,distance);
    double cutoff=mixer->submerged ? .097 : 1./(1.+distance/32.);
    play(Horn,float(level*(mixer->submerged ? .038 : .179)),1.f,float(pan),float(cutoff));
}
void Sound::ambience(double dt, bool active, bool underwater, double dust, double gust, bool sheltered, double rain) {
    if (!mixer)
        return;
    // Slow lulls and faster eddies evolve independently of the loop lengths.
    weatherTime += dt;
    auto drift=[&](double span,uint32_t key) {
        const double t=weatherTime/span;
        const auto i=uint32_t(t);
        auto level=[&](unsigned k) { return hash32(k+key)/2147483648.-1.; };
        return mix(level(i),level(i+1),smooth(0.,1.,t-i));
    };
    const double swell=drift(4.87,8911), eddy=drift(1.27,479), patter=drift(.59,7823);
    const bool outside = active && !underwater;
    const double exposure = outside ? std::clamp(dust,0.,1.) * (sheltered ? .16 : 1.) : 0.;
    const double wet = outside ? std::clamp(rain,0.,1.) * (sheltered ? .22 : 1.) : 0.;
    gust = std::clamp(gust, 0., 1.);
    const double breeze=(.30+.125*swell+.067*eddy)*(sheltered ? .36 : 1.)+.13*wet;
    const double storm=exposure*(.81+1.8*gust*gust)*(.96+.15*swell+.09*eddy);
    const double target=active ? (underwater ? .03 : breeze+storm) : 0.;
    // Ease back more slowly between gusts, but quiet promptly on pause or submersion.
    wind=mix(wind,target,1.-exp(-dt*(!outside ? 4. : target>wind ? 3.6 : 1.65)));
    const double rate=outside ? 1.+.043*eddy+.029*swell+exposure*(.22*gust-.07) : 1.;
    windRate=mix(windRate,rate,1.-exp(-dt*3.));
    auto* loop = mixer->voices[WindLoop];
    loop->SetVolume(float(wind));
    loop->SetFrequencyRatio(float(windRate));
    const double shower=wet*(.78+.14*eddy+.085*patter);
    rainLevel=mix(rainLevel,shower,1.-exp(-dt*(outside ? 1.9 : 4.)));
    mixer->voices[RainLoop]->SetVolume(float(rainLevel));
    // Roll off the sharp patter inside, with a short fade on camera cuts.
    weatherCutoff=mix(weatherCutoff,sheltered ? .31 : 1.,1.-exp(-dt*12.));
    XAUDIO2_FILTER_PARAMETERS filter{LowPassFilter,float(weatherCutoff),1.f};
    loop->SetFilterParameters(&filter);
    mixer->voices[RainLoop]->SetFilterParameters(&filter);
    if (!active)
        stepPhase = 0;
}
void Sound::motor(double dt, bool active, const Body& driver, int throttle, bool handbrake) {
    if (!mixer || dt<=0.) return;
    auto& car=mixer->car;
    if (!active && !car.gain) return;
    const Vec local=driver.axes.local(driver.velocity);
    const double speed=fabs(local.z);
    auto* engine=mixer->voices[EngineLoop];
    auto* road=mixer->voices[TyreLoop];
    auto* scrub=mixer->voices[SlipLoop];
    // Automatic shifts use different up/down thresholds. Dipping the load
    // during the change lets the pitch fall before the next gear engages.
    static constexpr double upshift[]={7.,12.5,18.4};
    static constexpr double downshift[]={5.,10.,15.8};
    static constexpr double ratios[]={360.,217.,160.,132.};
    if (!car.gain) {
        while (car.gear<3 && speed>upshift[car.gear]) ++car.gear;
        engine->Start();
        road->Start();
        scrub->Start();
    }
    car.gain=mix(car.gain,active ? 1. : 0.,1.-exp(-dt*19.));
    if (!active && car.gain<.001) {
        for (auto* voice : {engine,road,scrub}) {
            voice->SetVolume(0);
            voice->Stop();
        }
        car={};
        return;
    }
    car.shift=std::max(0.,car.shift-dt);
    if (active && !car.shift) {
        int gear=car.gear;
        if (gear<3 && speed>upshift[gear]) ++gear;
        else if (gear>0 && speed<downshift[gear-1]) --gear;
        if (gear!=car.gear) {
            play(Gear,.047f,gear>car.gear ? .93f : 1.09f);
            car.gear=gear;
            car.shift=.21;
        }
    }
    double coupled=1.-smooth(.02,.21,car.shift);
    bool power=active && !handbrake && throttle && local.z*throttle<=0.;
    car.load=mix(car.load,power ? coupled : 0.,1.-exp(-dt*20.));
    double rpm=810.+speed*ratios[car.gear]+car.load*360.*(1.-smooth(0.,4.,speed));
    car.rpm=mix(car.rpm,std::clamp(rpm,810.,4350.),1.-exp(-dt*11.));
    engine->SetFrequencyRatio(float(car.rpm/2400.));
    double rev=smooth(840.,3600.,car.rpm);
    engine->SetVolume(float(car.gain*(.023+.017*rev+.021*car.load)*(.69+.31*coupled)));
    XAUDIO2_FILTER_PARAMETERS filter{LowPassFilter,float(.16+.29*car.load+.13*rev),1.f};
    engine->SetFilterParameters(&filter);
    car.tyres=mix(car.tyres,smooth(.25,24.,speed),1.-exp(-dt*8.));
    road->SetVolume(float(.023*car.gain*car.tyres));
    road->SetFrequencyRatio(float(.65+.72*car.tyres));
    double slide=smooth(.85,3.6,fabs(local.x));
    double lock=handbrake ? .86*smooth(2.,12.,speed) : 0.;
    car.skid=mix(car.skid,std::max(slide,lock),1.-exp(-dt*14.));
    scrub->SetVolume(float(.025*car.gain*car.skid));
    scrub->SetFrequencyRatio(float(.76+.32*rev+.09*car.skid));
}
void Sound::television(double dt, bool active, bool underwater, Vec listener, Vec right, const Blocks& blocks) {
    // A single shared voice keeps an entire shop of CRTs from adding up to
    // deafening noise. Amplitude follows the closest set, stereo uses all.
    double peak = 0, total = 0, pan = 0;
    if (active && assets[tv].ready) {
        for (const auto& b : blocks) {
            if (b.finish != 2 * tv) continue;
            Vec offset = b.center - listener;
            double d2 = offset.length2();
            if (d2 >= 100.) continue;
            double d = sqrt(d2);
            double gain = (1. - smooth(5., 10., d)) / (1. + .27 * d2);
            peak = std::max(peak, gain);
            total += gain * gain;
            pan += gain * gain * dot(offset,right) / std::max(.3,d);
        }
    }
    double response = 1. - exp(-dt * 38.);
    hiss = mix(hiss, peak * (underwater ? .008 : .095), response);
    balance = mix(balance, total ? .83 * pan / total : 0., response);
    if (!mixer) return;
    // This is the per-frame listener update, including when there is no TV.
    mixer->listener=listener;
    mixer->right=right;
    mixer->audible=active;
    mixer->submerged=underwater;
    auto* voice = mixer->voices[ReceiverLoop];
    voice->SetVolume(float(hiss));
    XAUDIO2_VOICE_DETAILS format{};
    mixer->master->GetVoiceDetails(&format);
    if (format.InputChannels == 2) {
        float stereo[] = {float(1. - std::max(0.,balance)), float(1. + std::min(0.,balance))};
        voice->SetOutputMatrix(mixer->master,1,2,stereo);
    }
}
void Sound::movement(const Body& before, const Body& after, const Planet& p, const Blocks& blocks,
                     bool sprint) {
    if (!mixer || after.swimming(p) || before.swimming(p)) {
        stepPhase = 0;
        return;
    }
    double v = dot(after.velocity, after.axes.y);
    double old = dot(before.velocity, before.axes.y);
    if (v != 0) {
        if (v > 0 && old <= 0)
            play(Jump, .65f);
        stepPhase = 0;
        return;
    }
    if (old < -2.3) {
        play(Land, float(std::clamp(-old * .102, .32, .89)));
        play(ground(after, p, blocks) + int(step++ % 3), .37f, .94f);
        stepPhase = 0;
        return;
    }
    auto travel = (after.foot - before.foot).length();
    if (travel < .001) {
        stepPhase = 0;
        return;
    }
    // Accumulate a continuous gait phase across changes in speed, with a
    // steady cadence on rough ground and reduced motion when pushing a wall.
    double pace = sprint ? p.sprint : p.walk;
    stepPhase += tick * (sprint ? 3.15 : 2.26) * std::min(1., travel / (pace * tick * .74));
    if (stepPhase >= 1.) {
        stepPhase -= 1.;
        int id = ground(after, p, blocks) + int(step++ % 3);
        constexpr float levels[] = {1.f, 1.f, 1.02f, 1.16f, 1.f, .87f, 1.f, .76f, .9f, .91f, .84f, .99f};
        float pitch = .99f + float(hash32(step) % 100) * .0002f;
        play(id, levels[id] * (sprint ? .53f : .42f), pitch);
    }
}
void Sound::edit(bool placed, double metres) {
    if (metres < 13)
        play(placed ? Place : Remove, float(.68 * (1. - smooth(2, 13, metres))), placed ? .95f : 1.08f);
}
} // namespace skybox
