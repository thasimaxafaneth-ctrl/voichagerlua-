#include <dlfcn.h>
#include <stdint.h>
#include <atomic>
#include "dobby.h"

typedef uint32_t DWORD;
typedef void (*DSPPROC)(DWORD, DWORD, void*, DWORD, void*);
typedef DWORD (*RecordStart_t)(DWORD, DWORD, DWORD, void*, void*);
typedef DWORD (*SetDSP_t)(DWORD, DSPPROC, void*, int);

static RecordStart_t origRecordStart;
static SetDSP_t setDSP;
static std::atomic<float> g_pitch{1.0f};

static const int SIZE = 4096, WIN = 1024;
static int16_t ring[SIZE];
static int wpos;
static float delay_;

static int16_t tap(float d) {
    float p = wpos - d - 1;
    if (p < 0) p += SIZE;
    int i = (int)p;
    float f = p - i;
    return (int16_t)(ring[i % SIZE] * (1 - f) + ring[(i + 1) % SIZE] * f);
}

static void pitchDSP(DWORD, DWORD, void* buf, DWORD len, void*) {
    float ratio = g_pitch.load();
    int16_t* s = (int16_t*)buf;
    for (DWORD n = 0; n < len / 2; n++) {
        ring[wpos] = s[n];
        if (ratio != 1.0f) {
            delay_ += 1.0f - ratio;
            if (delay_ < 0) delay_ += WIN;
            if (delay_ >= WIN) delay_ -= WIN;
            float d2 = delay_ + WIN / 2;
            if (d2 >= WIN) d2 -= WIN;
            float x = 2 * delay_ / WIN - 1;
            float g = 1 - (x < 0 ? -x : x);
            s[n] = (int16_t)(tap(delay_) * g + tap(d2) * (1 - g));
        }
        wpos = (wpos + 1) % SIZE;
    }
}

static DWORD hookRecordStart(DWORD freq, DWORD chans, DWORD flags, void* proc, void* user) {
    DWORD h = origRecordStart(freq, chans, flags, proc, user);
    if (h && chans == 1 && !(flags & (1 | 256))) setDSP(h, pitchDSP, nullptr, 0);
    return h;
}

extern "C" __attribute__((visibility("default"))) void vc_set_pitch(float p) {
    if (p < 0.5f) p = 0.5f;
    if (p > 2.0f) p = 2.0f;
    g_pitch.store(p);
}

__attribute__((constructor)) static void init() {
    void* bass = dlopen("libBASS.so", RTLD_NOW);
    if (!bass) return;
    void* rs = dlsym(bass, "BASS_RecordStart");
    setDSP = (SetDSP_t)dlsym(bass, "BASS_ChannelSetDSP");
    //if (rs && setDSP) DobbyHook(rs, (void*)hookRecordStart, (void**)&origRecordStart);
}
