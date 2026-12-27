#include "win32hle.h"
#include <SDL2/SDL.h>
#include <vorbis/vorbisfile.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { CHANNELS = 32, SAMPLES = 128, RATE = 44100 };
typedef struct {
    float *pcm;
    unsigned frames, rate;
    int loops;
} Sample;
typedef struct {
    Sample *sample;
    double offset, step;
    int loops, paused;
    float volume, pan;
} Voice;

static SDL_AudioDeviceID output;
static Voice voices[CHANNELS];
static Sample samples[SAMPLES];
static unsigned next_channel;

static void mix(void *opaque, Uint8 *buffer, int length) {
    float *out = (float *)buffer;
    memset(out, 0, length);
    for (int i = 0; i < CHANNELS; i++) {
        Voice *v = &voices[i];
        if (!v->sample || v->paused)
            continue;
        float left = v->volume * fminf(1, 2 * (1 - v->pan));
        float right = v->volume * fminf(1, 2 * v->pan);
        for (int j = 0; j < length / 8; j++) {
            if (v->offset >= v->sample->frames) {
                if (!v->loops) {
                    v->sample = NULL;
                    break;
                }
                if (v->loops > 0)
                    v->loops--;
                v->offset = fmod(v->offset, v->sample->frames);
            }
            unsigned at = (unsigned)v->offset * 2;
            out[2 * j] += v->sample->pcm[at] * left;
            out[2 * j + 1] += v->sample->pcm[at + 1] * right;
            v->offset += v->step;
        }
    }
    for (int j = 0; j < length / 4; j++)
        out[j] = fmaxf(-1, fminf(1, out[j]));
}

static void sound_init(void) {
    if (!output && SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
        SDL_AudioSpec wanted = {
            .freq = RATE, .format = AUDIO_F32SYS, .channels = 2, .samples = 1024, .callback = mix};
        output = SDL_OpenAudioDevice(NULL, 0, &wanted, NULL, 0);
        if (output)
            SDL_PauseAudioDevice(output, 0);
        else
            fprintf(stderr, "Audio: %s\n", SDL_GetError());
    }
    RET(1, 3);
}

static Sample *sample(unsigned handle) {
    return handle && handle <= SAMPLES && samples[handle - 1].pcm ? &samples[handle - 1] : NULL;
}
static int load_wav(Sample *s, const char *path) {
    SDL_AudioSpec spec;
    Uint8 *data;
    Uint32 length;
    if (!SDL_LoadWAV(path, &spec, &data, &length))
        return 0;
    SDL_AudioCVT cvt;
    int ok = SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_F32SYS, 2, spec.freq) >= 0;
    if (ok) {
        cvt.len = length;
        cvt.buf = malloc((size_t)length * cvt.len_mult);
        if (cvt.buf)
            memcpy(cvt.buf, data, length);
        ok = cvt.buf && SDL_ConvertAudio(&cvt) == 0 && cvt.len_cvt >= 8;
        if (ok) {
            s->pcm = (float *)cvt.buf;
            s->frames = cvt.len_cvt / 8;
            s->rate = spec.freq;
        } else
            free(cvt.buf);
    }
    SDL_FreeWAV(data);
    return ok;
}
static int load_ogg(Sample *s, const char *path) {
    OggVorbis_File file;
    if (ov_fopen(path, &file) < 0)
        return 0;
    vorbis_info *info = ov_info(&file, -1);
    ogg_int64_t frames = ov_pcm_total(&file, -1);
    int ok = info && info->channels > 0 && info->rate > 0 && frames > 0 && frames <= RATE * 900;
    if (ok) {
        s->rate = info->rate;
        s->pcm = malloc((size_t)frames * 8);
        ok = s->pcm != NULL;
    }
    while (ok && s->frames < frames) {
        float **channels;
        int section;
        long got = ov_read_float(&file, &channels, (int)fmin(4096, frames - s->frames), &section);
        if (got <= 0) {
            ok = got == 0 && s->frames;
            break;
        }
        for (long j = 0; j < got; j++) {
            s->pcm[2 * s->frames] = channels[0][j];
            s->pcm[2 * s->frames + 1] = channels[info->channels > 1][j];
            s->frames++;
        }
    }
    ov_clear(&file);
    if (!ok) {
        free(s->pcm);
        *s = (Sample){0};
    }
    return ok;
}
static unsigned load_file(const char *guest, int stream, unsigned mode) {
    char path[4096];
    if (!guest || !hle_host_path(guest, path, sizeof path))
        return 0;
    unsigned slot = 0;
    while (slot < SAMPLES && samples[slot].pcm)
        slot++;
    if (slot == SAMPLES)
        return 0;
    Sample s = {.loops = stream && (mode & 2) ? -1 : 0};
    if (!(stream ? load_ogg(&s, path) : load_wav(&s, path)))
        return 0;
    samples[slot] = s;
    if (getenv("ENIGMO_TRACE"))
        fprintf(stderr, "[audio] %s: %u frames at %u Hz\n", strrchr(path, '/') + 1, s.frames, s.rate);
    return slot + 1;
}
static void sound_sample(void) {
    RET(load_file(APTR(1), 0, A32(2)), 5);
}
static void open_stream(void) {
    RET(load_file(APTR(0), 1, A32(1)), 4);
}
static void stop_sample(Sample *s) {
    for (int i = 0; i < CHANNELS; i++)
        if (voices[i].sample == s)
            voices[i].sample = NULL;
}
static void release_sample(void) {
    Sample *s = sample(A32(0));
    if (s) {
        SDL_LockAudioDevice(output);
        stop_sample(s);
        SDL_UnlockAudioDevice(output);
        free(s->pcm);
        *s = (Sample){0};
    }
    RET(1, 1);
}
static void stop_stream(void) {
    SDL_LockAudioDevice(output);
    stop_sample(sample(A32(0)));
    SDL_UnlockAudioDevice(output);
    RET(1, 1);
}
static void loop_count(void) {
    Sample *s = sample(A32(0));
    SDL_LockAudioDevice(output);
    if (s) {
        s->loops = (int)A32(1);
        for (int i = 0; i < CHANNELS; i++)
            if (voices[i].sample == s)
                voices[i].loops = s->loops;
    }
    SDL_UnlockAudioDevice(output);
    RET(s != NULL, 2);
}
static int play(unsigned channel, unsigned handle, int paused) {
    Sample *s = sample(handle);
    if (!s || !output)
        return -1;
    SDL_LockAudioDevice(output);
    if (channel >= CHANNELS) {
        channel = next_channel;
        for (int i = 0; i < CHANNELS; i++) {
            unsigned candidate = (next_channel + i) % CHANNELS;
            if (!voices[candidate].sample) {
                channel = candidate;
                break;
            }
        }
        next_channel = (channel + 1) % CHANNELS;
    }
    voices[channel] = (Voice){.sample = s,
                              .step = (double)s->rate / RATE,
                              .loops = s->loops,
                              .paused = paused,
                              .volume = 1,
                              .pan = .5f};
    SDL_UnlockAudioDevice(output);
    return channel;
}
static void play_sample(void) {
    RET(play(A32(0), A32(1), A32(3)), 4);
}
static void play_stream(void) {
    RET(play(A32(0), A32(1), 0), 2);
}
static void stop_sound(void) {
    unsigned idx = A32(0);
    SDL_LockAudioDevice(output);
    if (idx == UINT32_MAX)
        memset(voices, 0, sizeof voices);
    else if (idx < CHANNELS)
        voices[idx].sample = NULL;
    SDL_UnlockAudioDevice(output);
    RET(1, 1);
}
static void playing(void) {
    unsigned idx = A32(0);
    SDL_LockAudioDevice(output);
    int status = idx < CHANNELS && voices[idx].sample != NULL;
    SDL_UnlockAudioDevice(output);
    RET(status, 1);
}
static void change_voice(int kind) {
    unsigned idx = A32(0), value = A32(1);
    SDL_LockAudioDevice(output);
    for (unsigned i = 0; i < CHANNELS; i++) {
        if (idx != UINT32_MAX && i != idx)
            continue;
        Voice *voice = &voices[i];
        if (!voice->sample)
            continue;
        switch (kind) {
        case 0:
            voice->volume = fminf(value, 255) / 255.f;
            break;
        case 1:
            voice->pan = value <= 255 ? value / 255.f : .5f;
            break;
        case 2:
            if (value > 0 && value < 200000)
                voice->step = (double)value / RATE;
            break;
        case 3:
            voice->paused = value != 0;
            break;
        }
    }
    SDL_UnlockAudioDevice(output);
    RET(1, 2);
}
static void volume(void) {
    change_voice(0);
}
static void pan(void) {
    change_voice(1);
}
static void frequency(void) {
    change_voice(2);
}
static void pause_sound(void) {
    change_voice(3);
}
static void close_sound(void) {
    if (output)
        SDL_CloseAudioDevice(output);
    output = 0;
    memset(voices, 0, sizeof voices);
    for (int i = 0; i < SAMPLES; i++)
        free(samples[i].pcm);
    memset(samples, 0, sizeof samples);
    RET(0, 0);
}
static void sound_zero(void) {
    RET(0, 0);
}
static void sound_one(void) {
    RET(1, 1);
}
static void sound_three(void) {
    RET(1, 3);
}
static void sound_five(void) {
    RET(1, 5);
}
static void sound_eight(void) {
    RET(1, 8);
}
const win32hle_shim enigmo_sound[] = {{"_FSOUND_Sample_Load@20", sound_sample},
                                      {"_FSOUND_Sample_Free@4", release_sample},
                                      {"_FSOUND_StopSound@4", stop_sound},
                                      {"_FSOUND_3D_SetDistanceFactor@4", sound_one},
                                      {"_FSOUND_SetMemorySystem@20", sound_five},
                                      {"_FSOUND_SetDriver@4", sound_one},
                                      {"_FSOUND_SetBufferSize@4", sound_one},
                                      {"_FSOUND_Stream_SetBufferSize@4", sound_one},
                                      {"_FSOUND_SetMaxHardwareChannels@4", sound_one},
                                      {"_FSOUND_GetError@0", sound_zero},
                                      {"_FSOUND_Init@12", sound_init},
                                      {"_FSOUND_Sample_SetMinMaxDistance@12", sound_three},
                                      {"_FSOUND_Stream_Stop@4", stop_stream},
                                      {"_FSOUND_Stream_Close@4", release_sample},
                                      {"_FSOUND_SetVolume@8", volume},
                                      {"_FSOUND_Update@0", sound_zero},
                                      {"_FSOUND_IsPlaying@4", playing},
                                      {"_FSOUND_SetPan@8", pan},
                                      {"_FSOUND_3D_Listener_SetAttributes@32", sound_eight},
                                      {"_FSOUND_SetFrequency@8", frequency},
                                      {"_FSOUND_3D_SetAttributes@12", sound_three},
                                      {"_FSOUND_PlaySoundEx@16", play_sample},
                                      {"_FSOUND_SetPaused@8", pause_sound},
                                      {"_FSOUND_Close@0", close_sound},
                                      {"_FSOUND_SetOutput@4", sound_one},
                                      {"_FSOUND_Stream_SetLoopCount@8", loop_count},
                                      {"_FSOUND_Stream_Play@8", play_stream},
                                      {"_FSOUND_Stream_Open@16", open_stream},
                                      {NULL, NULL}};
