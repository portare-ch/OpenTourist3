#include "platform/audio.h"
#include "platform/frame_step.h"
#include "platform/log.h"
#include "platform/scheduler.h"
#include "platform/settings.h"
#include "engine/sound/native/sound_native.h"
#if defined(__APPLE__)
#include "platform/macos/host_macos.h"
#endif
#include <windows.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

namespace audio {
namespace {
constexpr int kRate=48000,kMaxFrames=16384;
constexpr float kMasterGain=0.63f,kDcPole=0.9995f,kLimit=1.0f,kLimitRelease=2.08e-4f;
constexpr float kVolumeGlide=0.005f,kPauseFade=1.0f/240.0f;
std::atomic<float> g_volume{1.0f};
std::atomic<bool> g_quit{false},g_playing{false};
std::atomic<double> g_latency{0};
std::thread g_thread;
bool g_sdlReady;
#include "platform/audio_stage.inc"
void trace(const char *line){pclog::write("%s",line);}
void run()
{
#if defined(__APPLE__)
    // The feeder sleeps a millisecond between looks at a queue of a few
    // milliseconds: an ordinary macOS thread would sleep up to 2.7 ms longer.
    if(!macos_host::precise_thread(0.001))pclog::write("audio: the feeder thread keeps ordinary wake-ups");
#endif
    // GT3PC_AUDIO_TIMING=1 (a diagnostic): every 10 s, how much sound the
    // device took, how little was left queued when the feeder looked, and
    // how often there was none.
    const char *timingChoice=getenv("GT3PC_AUDIO_TIMING");
    const bool timing=timingChoice && atoi(timingChoice)>0;
    int lowest=INT_MAX,looks=0,empty=0;long long fed=0;double timingNext=sched::now_seconds()+10;
    // The queue holds two blocks. On macOS it grows to two blocks more than
    // the device takes at once: SDL's Core Audio queue takes a whole hardware
    // cycle in one burst, 512 frames by default, whatever block was asked of
    // it. A queue of two 96-frame blocks was empty 94 times a second there,
    // and the device played silence for most of each cycle.
#if defined(__APPLE__)
    const bool grows=true;
#else
    const bool grows=false;
#endif
    int keep=0,filled=-1,burst=0;double hardware=0,looked=0;
    SDL_AudioStream *stream=nullptr;int generation=-1,block=240;
    std::vector<float> mix(2*kMaxFrames);
    double nextSilent=sched::now_seconds(),retry=0;
    while(!g_quit) {
        auto now=sched::now_seconds();int gen=settings::audio_generation();
        if(gen!=generation){if(stream)SDL_DestroyAudioStream(stream);stream=nullptr;generation=gen;retry=0;g_playing=false;}
        if(!stream && g_sdlReady && now>=retry) {
            block=std::clamp((int)std::ceil(settings::audio_buffer_ms()*48),48,960);
            char period[32];snprintf(period,sizeof(period),"%d",block);SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES,period);
            SDL_AudioSpec spec{SDL_AUDIO_F32,2,kRate};
            stream=SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
            if(stream && !SDL_ResumeAudioStreamDevice(stream)){SDL_DestroyAudioStream(stream);stream=nullptr;}
            if(stream){
                int period=0;SDL_AudioSpec actual{};
                SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream),&actual,&period);
                hardware=actual.freq>0?(double)period/actual.freq:0;
                keep=2*block;filled=-1;burst=0;
                g_latency=1000.0*((double)keep/kRate+hardware);
                snd_native_set_output_latency((int)(g_latency*48));g_playing=true;
                pclog::write("audio: SDL / %s, %.1f ms queued and device latency",SDL_GetCurrentAudioDriver(),g_latency.load());
            }else{retry=now+2;pclog::write("audio: %s; retrying in two seconds",SDL_GetError());}
        }
        if(stream) {
            int queued=SDL_GetAudioStreamQueued(stream);
            if(queued<0){SDL_DestroyAudioStream(stream);stream=nullptr;g_playing=false;retry=now+2;continue;}
            int frames=queued/(2*(int)sizeof(float));
            if(timing){
                lowest=std::min(lowest,frames);++looks;if(!frames)++empty;
                if(now>=timingNext){
                    pclog::write("audio: in 10 s the device took %.2f s of sound; the queue held %.2f ms at its lowest of %d looks and was empty at %d",
                        (double)fed/kRate,lowest*1000.0/kRate,looks,empty);
                    lowest=INT_MAX;looks=empty=0;fed=0;timingNext=now+10;
                }
            }
            // What the device took since the last fill, beyond what plays in
            // that time (a late feeder is no burst).
            if(grows && filled>=0 && filled-frames>(now-looked)*kRate+block && filled-frames>burst){
                burst=filled-frames;
                const int wanted=std::min((burst/block+2)*block,kMaxFrames);
                if(wanted>keep){
                    keep=wanted;g_latency=1000.0*((double)keep/kRate+std::max(hardware,(double)burst/kRate));
                    snd_native_set_output_latency((int)(g_latency*48));
                    pclog::write("audio: the device takes %d frames at once: %.1f ms queued and device latency",burst,g_latency.load());
                }
            }
            looked=now;
            while(frames<keep && !g_quit) {
                g_stage.render(mix.data(),block,now+(double)frames/kRate);
                if(!SDL_PutAudioStreamData(stream,mix.data(),block*2*sizeof(float))){
                    SDL_DestroyAudioStream(stream);stream=nullptr;g_playing=false;retry=now+2;break;
                }
                frames+=block;fed+=block;
            }
            filled=frames;nextSilent=now;
        }else if(now>=nextSilent) {
            g_stage.render(mix.data(),240,now);nextSilent=now+0.005;
        }
        SDL_Delay(1);
    }
    if(stream)SDL_DestroyAudioStream(stream);
    g_playing=false;
}
}
void init()
{
    snd_native_init();snd_native_set_scheduled(1,sched::now_seconds);
    if(auto value=getenv("GT3PC_SND_TRACE"))snd_native_set_trace(atoi(value),trace);
    g_stage.open_dump();g_sdlReady=SDL_InitSubSystem(SDL_INIT_AUDIO);g_quit=false;
    g_thread=std::thread(run);
}
void shutdown()
{
    g_quit=true;if(g_thread.joinable())g_thread.join();
    if(g_stage.dump){g_stage.write_header();fclose(g_stage.dump);g_stage.dump=nullptr;}
    if(g_sdlReady)SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
void describe(char *out,size_t n)
{
    SndNativeScheduleInfo info{};snd_native_schedule_info(&info);
    snprintf(out,n,g_playing?"SDL %.1f + %.1f MS":"NONE",g_latency.load(),info.delayMs);
}
}
