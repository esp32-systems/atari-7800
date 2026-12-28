// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      atari_sound.c
//      Purpose :   From the sound registers to samples, beside the processor
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      On the board the sound has its own task, on core 1. What the processor writes to it goes in a queue, with the time, and
//      AUDAdvance() says how far it can go. The PC does the same without a task or a queue, at once.
//
//      The sound is made 4 times as often as samples are : each is the average of the level over about 19 colour clocks. A filter makes
//      a sample of the last 24, so what is too high for the samples isn't heard as something else. They wait in a ring
//      for AUDFill(). That is called by the sound's own task, and makes samples slightly shorter or longer to keep the ring about as full
//      as it should be.
//

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "common_module.h"
#include "atari_module.h"
#include "pokey_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define RING            (16384)                                                     // Samples, a power of 2
#define BEHIND_MS       (40)                                                        // More than a frame and a block
#define MOST_MS         (130)                                                       // Any more, and miss some out
#define PART_BITS       (12)                                                        // Of a cycle
#define MOST_CHANGE     (0.015f)
#define TIMES           (4)
#define TAPS            (24)

#define GET(v)          __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)        __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

static int16_t *ring = NULL;
static uint32_t in = 0,out = 0;                                                     // Ever
static int rate = 48000,clockRate = 3579545;
static uint32_t partLength = 0;                                                     // A quarter of a sample, in parts of a colour clock
static bool isMuted = false;

// *******************************************************************************************
//
//                                     Making the samples
//
// *******************************************************************************************

static uint32_t soundAt = 0;                                                        // It is made as far as this
static uint32_t parts = 0;
static int length = 18,left = 18;                                                     // This quarter's cycles, and how many are left
static int32_t area = 0;
static float history[TAPS * 2],taps[TAPS];                                          // (Twice, so that the last 24 are together)
static int place = 0,phase = 0;
static float steady = 0.0f;

static void _MakeTaps(void) {
    float sum = 0.0f;
    for (int i = 0;i < TAPS;i++) {
        const float x = i - (TAPS - 1) / 2.0f,w = 2.0f * 3.14159265f * 0.095f;      // 18kHz of 192
        taps[i] = sinf(w * x) / x * (0.54f + 0.46f * cosf(3.14159265f * x / (TAPS / 2)));
        sum += taps[i];
    }
    for (int i = 0;i < TAPS;i++) taps[i] /= sum;
}

static void KEEPINRAM(_AddQuarter)(float level) {
    history[place] = history[place + TAPS] = level;
    if (++place == TAPS) place = 0;
    if (++phase < TIMES) return;
    phase = 0;
    float s = 0.0f;
    const float *h = &history[place];
    for (int i = 0;i < TAPS;i++) s += h[i] * taps[i];
    steady += (s - steady) * 0.0048f;                                               // Nothing below about 37Hz
    s -= steady;
    if (ring == NULL || in - GET(out) >= RING) return;                              // (Full : it is running flat out.)
    ring[in % RING] = (s > 32000.0f) ? 32000 : (s < -32000.0f) ? -32000 : s;
    SET(in,in + 1);
}

//
//      The loudest that each can be. All of the TIA is as loud as all of a POKEY.
//
#define TIA_LOUDNESS    (14)                                                        // For each of 1024
#define POKEY_LOUDNESS  (120)                                                       // For each of POK_MOST
#define DPC_LOUDNESS    (480)                                                       // For each of 15

static POKEYSOUND pokeys[2];
static int chips = 0,dpc = 0;
static int untilStep = TIA_SOUND_STEP;                                              // Clocks until the TIA's sound moves
static int odd = 0;                                                                 // (A POKEY's cycle is two of these.)

static void KEEPINRAM(_Run)(uint32_t until) {
    int32_t go = (int32_t)(until - soundAt);
    while (go > 0) {
        int n = untilStep;
        if (n > left) n = left;
        if (n > go) n = go;
        area += (tisLevel * TIA_LOUDNESS + dpc * DPC_LOUDNESS) * n;
        if (chips != 0) {
            const int cycles = (n + odd) >> 1;
            odd = (n + odd) & 1;
            for (int i = 0;i < 2 && cycles > 0;i++) if (chips & (1 << i)) area += POKSoundRun(&pokeys[i],cycles) * POKEY_LOUDNESS * 2;
        }
        go -= n;soundAt += n;left -= n;untilStep -= n;
        if (untilStep == 0) { TISStep();untilStep = TIA_SOUND_STEP; }
        if (left > 0) continue;
        _AddQuarter((float)area / length);
        parts += GET(partLength);
        area = 0;length = left = parts >> PART_BITS;parts &= (1 << PART_BITS) - 1;
    }
}

static void KEEPINRAM(_Write)(int address,uint8_t data) {
    if (address < AUD_POKEY1) TISWrite(address,data);
    else if (address < AUD_POKEY2) POKSoundWrite(&pokeys[0],address & 15,data);
    else if (address < AUD_CHIPS) POKSoundWrite(&pokeys[1],address & 15,data);
    else if (address == AUD_CHIPS) { chips = data;for (int i = 0;i < 2;i++) POKSoundReset(&pokeys[i]); }
    else dpc = data;
}

static uint32_t _Length(float change) { return (float)clockRate * (1 << PART_BITS) / (rate * TIMES) * (1.0f + change); }

int AUDTake(int16_t *stereo,int most) {
    int count = 0;
    for (;count < most && out != GET(in);count++) { stereo[0] = stereo[1] = ring[out % RING];stereo += 2;SET(out,out + 1); }
    return count;
}

void AUDFill(int16_t *stereo,int frames) {
    static float average = 0.0f,last = 0.0f;
    static bool isWaiting = true;
    const int usual = rate * BEHIND_MS / 1000;
    const int ready = GET(in) - out;
    if (ready > rate * MOST_MS / 1000) { SET(out,out + ready - usual);average = usual; } // Faster than real
    if (isWaiting && ready >= usual) { isWaiting = false;average = usual; }
    average += ((float)ready - average) * 0.02f;
    float change = (average - usual) / usual * MOST_CHANGE * 2;
    change = (change > MOST_CHANGE) ? MOST_CHANGE : (change < -MOST_CHANGE) ? -MOST_CHANGE : change;
    SET(partLength,_Length(change));
    for (;frames > 0;frames--) {
        if (out == GET(in)) isWaiting = true;
        if (!isWaiting) { last = ring[out % RING];SET(out,out + 1); } else last *= 0.995f; // (Stopped : it goes quietly.)
        *stereo++ = last;*stereo++ = last;
    }
}

// *******************************************************************************************
//
//                                  Beside the main processor
//
// *******************************************************************************************

#ifdef RUNTIME

static bool _QueueInitialise(void) { return true; }
void AUDAdvance(uint32_t now) { if (!isMuted) _Run(now); }
void AUDCatchUp(void) { }
void AUDWrite(int address,uint8_t data,uint32_t now) { if (isMuted) return;_Run(now);_Write(address,data); }

#else

#define EVENTS          (4096)                                                      // A power of 2
#define SOUND_CORE      (1)
#define SOUND_PRIORITY  (3)                                                         // Below drawing, which mostly waits. It can be late, and that can't

typedef struct { uint32_t time;uint16_t address;uint8_t data; } EVENT;

static EVENT *events;
static uint32_t eventsIn = 0,eventsOut = 0;                                         // Ever
static uint32_t reached = 0,done = 0;                                               // How far the processor has got, and this
static bool sleeping = false;
static TaskHandle_t task = NULL;

static void KEEPINRAM(_Work)(void) {
    while (true) {
        const uint32_t to = GET(reached);
        if (eventsOut != GET(eventsIn)) {
            const EVENT *e = &events[eventsOut % EVENTS];
            _Run(e->time);_Write(e->address,e->data);
            SET(eventsOut,eventsOut + 1);
            continue;
        }
        if (to == done) return;
        _Run(to);
        if (eventsOut == GET(eventsIn)) SET(done,to);                               // (Or something came for before then : again)
    }
}

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        _Work();
        SET(sleeping,true);
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        if (GET(reached) == done && eventsOut == GET(eventsIn)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) {
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (GET(sleeping)) xTaskNotifyGive(task);
}

void KEEPINRAM(AUDAdvance)(uint32_t now) { if (isMuted) return;SET(reached,now);_Wake(); }

void KEEPINRAM(AUDCatchUp)(void) {
    _Wake();
    while (GET(done) != reached || GET(eventsOut) != eventsIn) { }
}

void KEEPINRAM(AUDWrite)(int address,uint8_t data,uint32_t now) {
    if (isMuted) return;
    if (eventsIn - GET(eventsOut) >= EVENTS) { _Wake();while (eventsIn - GET(eventsOut) >= EVENTS) { } }
    events[eventsIn % EVENTS] = (EVENT){ now,address,data };
    SET(eventsIn,eventsIn + 1);
}

static bool _QueueInitialise(void) {
    events = heap_caps_malloc(EVENTS * sizeof(EVENT),MALLOC_CAP_SPIRAM);
    if (events == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"sound",4096,NULL,SOUND_PRIORITY,&task,SOUND_CORE);
    return true;
}

#endif

bool AUDInitialise(int sampleRate) {
    #ifdef RUNTIME
    ring = malloc(RING * sizeof(int16_t));
    #else
    ring = heap_caps_malloc(RING * sizeof(int16_t),MALLOC_CAP_SPIRAM);
    #endif
    rate = sampleRate;partLength = _Length(0.0f);
    _MakeTaps();
    return ring != NULL && _QueueInitialise();
}

void AUDMute(bool isOn) { isMuted = isOn; }

void AUDReset(uint32_t now) {
    AUDCatchUp();                                                                   // So it is doing nothing
    clockRate = (MCHRegion() == REGION_NTSC) ? 3579545 : 3546894;
    SET(partLength,_Length(0.0f));
    TISReset();
    chips = dpc = 0;
    soundAt = now;
    #ifndef RUNTIME
    SET(reached,now);SET(done,now);
    #endif
}
