/*
 * The sound of the DS port. Effects are the pack's 16-bit samples, each on a hardware
 * channel. The music is IMA ADPCM read from NitroFS, decoded once a frame into a ring that
 * a looping channel plays; a hardware timer says how far the channel has got.
 */
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include "audio.h"
#include "pack.h"

#define MUS_RATE         16000
/* bus ticks (33.5 MHz) a sample: the channel runs at 16756991 / 1047 Hz */
#define TICKS_PER_SAMPLE (2 * (16756991 / MUS_RATE))
#define RING             16384
#define BLOCK            1024

static const char *sndNames[SND_COUNT] = {
    "snd/eat_ghost",       "snd/eat_pelletB",  "snd/eat_pelletB2", "snd/eat_pelletF", "snd/eat_pelletF2",
    "snd/eat_superpellet", "snd/extra_appear", "snd/extra_eaten",  "snd/extra_life",  "snd/gameover",
    "snd/ghost_starts",    "snd/level_clear",  "snd/player_die",   "snd/pop",         "snd/running_home",
    "snd/scared",
};
static const char *musNames[MUS_COUNT] = {
    "Pacland", "PacManiac", "PacDreamer", "Loopback", "PacTitle", "Ending",
};

typedef struct {
    const s16 *data;
    u32 bytes;
    int rate;
    u32 ticks;
} Sample;
static Sample samples[SND_COUNT];
static int chan[SND_COUNT];  /* the channel it last played on, -1 none */
static u32 until[SND_COUNT]; /* when it ends, in ticks */
static u8 looping[SND_COUNT];
static float sndVolume = 0.7f, musVolume = 0.3f;

static char musicDir[64];
static FILE *mf;
static long dataStart;
static int track = -1, want, ended, loopTrack;
static int musChan = -1;

static s16 ring[RING] ALIGN(32);
static u32 played, written; /* samples since the channel started */
static u32 lastTick, tickRest, endAt;
static u8 block[BLOCK];
static s16 decoded[2 * BLOCK];
static int ndecoded, decodedPos;

static const s16 stepTable[89] = {
    7,    8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,   34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,  143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,  598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272, 2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
};
static const s8 indexTable[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

static u32 now(void)
{
    return cpuGetTiming();
}

void audio_init(const char *dir)
{
    snprintf(musicDir, sizeof musicDir, "%s", dir);
    soundEnable();
    cpuStartTiming(0); /* timers 0 and 1 */
    for (int i = 0; i < SND_COUNT; i++) {
        chan[i] = -1;
        const PackEntry *e = pack_find(sndNames[i]);
        if (!e) continue;
        samples[i].data = (const s16 *)pack_data(e);
        samples[i].bytes = e->size & ~3u;
        samples[i].rate = e->rate;
        samples[i].ticks = (u32)((u64)(e->size / 2) * 33513982u / (e->rate ? e->rate : 22050));
        DC_FlushRange(samples[i].data, e->size);
    }
}

/* ------------------------------------------------------------------ effects */

static int playing(int id)
{
    return chan[id] >= 0 && (looping[id] || (s32)(until[id] - now()) > 0);
}

void snd_stop(int id)
{
    if (id < 0 || id >= SND_COUNT) return;
    if (playing(id)) soundKill(chan[id]);
    chan[id] = -1;
}

static void play(int id, int loop)
{
    if (id < 0 || id >= SND_COUNT || !samples[id].data) return;
    snd_stop(id);
    chan[id] = soundPlaySample(samples[id].data, SoundFormat_16Bit, samples[id].bytes, samples[id].rate,
                               (u8)(sndVolume * 127), 64, loop, 0);
    until[id] = now() + samples[id].ticks;
    looping[id] = loop;
}

void snd_play(int id)
{
    play(id, 0);
}
void snd_play_loop(int id)
{
    play(id, 1);
}

void snd_stop_all(void)
{
    for (int i = 0; i < SND_COUNT; i++)
        snd_stop(i);
}

int snd_is_playing(int id)
{
    return id >= 0 && id < SND_COUNT && playing(id);
}
void snd_set_volume(float v)
{
    sndVolume = v;
}

/* ------------------------------------------------------------------ music */

/* decodes the next ADPCM block of the .wav; 0 at its end */
static int next_block(void)
{
    size_t n = fread(block, 1, BLOCK, mf);
    if (n < 5) return 0;
    int pred = (s16)(block[0] | (block[1] << 8)), index = block[2] > 88 ? 88 : block[2];
    int out = 0;
    decoded[out++] = (s16)pred;
    for (size_t i = 4; i < n; i++)
        for (int half = 0; half < 2; half++) {
            int code = half ? block[i] >> 4 : block[i] & 15;
            int step = stepTable[index];
            int diff = step >> 3;
            if (code & 4) diff += step;
            if (code & 2) diff += step >> 1;
            if (code & 1) diff += step >> 2;
            pred += code & 8 ? -diff : diff;
            pred = pred > 32767 ? 32767 : pred < -32768 ? -32768 : pred;
            index += indexTable[code & 7];
            index = index < 0 ? 0 : index > 88 ? 88 : index;
            decoded[out++] = (s16)pred;
        }
    ndecoded = out;
    decodedPos = 0;
    return 1;
}

static int open_track(int t)
{
    char path[128];
    snprintf(path, sizeof path, "%s/%s.wav", musicDir, musNames[t]);
    mf = fopen(path, "rb");
    if (!mf) return 0;
    /* skip to the data chunk */
    u8 head[12], c[8];
    if (fread(head, 1, 12, mf) != 12) goto bad;
    while (fread(c, 1, 8, mf) == 8) {
        u32 size = c[4] | (c[5] << 8) | (c[6] << 16) | ((u32)c[7] << 24);
        if (!memcmp(c, "data", 4)) {
            dataStart = ftell(mf);
            ndecoded = decodedPos = 0;
            return 1;
        }
        fseek(mf, (size + 1) & ~1u, SEEK_CUR);
    }
bad:
    fclose(mf);
    mf = NULL;
    return 0;
}

/* writes the ring up to `target` samples; silence after the end of the track */
static void fill(u32 target)
{
    while (written < target) {
        u32 at = written % RING;
        u32 room = RING - at, n = target - written;
        if (n > room) n = room;
        if (!ended && decodedPos >= ndecoded && !next_block()) {
            if (loopTrack) {
                fseek(mf, dataStart, SEEK_SET);
                if (!next_block()) ended = 1;
            } else {
                ended = 1;
            }
            if (ended) endAt = written;
        }
        if (ended) {
            memset(ring + at, 0, n * 2);
        } else {
            if (n > (u32)(ndecoded - decodedPos)) n = ndecoded - decodedPos;
            memcpy(ring + at, decoded + decodedPos, n * 2);
            decodedPos += n;
        }
        DC_FlushRange(ring + at, n * 2);
        written += n;
    }
}

static void silence(void)
{
    if (musChan >= 0) soundKill(musChan);
    musChan = -1;
}

static void start_channel(void)
{
    silence();
    played = written = 0;
    tickRest = 0;
    ended = 0;
    fill(RING / 2);
    musChan = soundPlaySample(ring, SoundFormat_16Bit, sizeof ring, MUS_RATE, (u8)(musVolume * 127), 64, true, 0);
    lastTick = now();
}

void audio_update(void)
{
    if (musChan < 0 || !want) return;
    u32 t = now(), d = t - lastTick + tickRest;
    lastTick = t;
    played += d / TICKS_PER_SAMPLE;
    tickRest = d % TICKS_PER_SAMPLE;
    if (ended && played >= endAt) {
        silence();
        return;
    }
    if (played > written) written = played; /* we were away too long */
    fill(played + RING / 2);
}

void mus_play(int t, int loop)
{
    if (t < 0 || t >= MUS_COUNT) return;
    silence();
    if (mf) {
        fclose(mf);
        mf = NULL;
    }
    track = t;
    loopTrack = loop;
    want = 1;
    ended = 1;
    endAt = 0;
    if (open_track(t)) start_channel();
}

void mus_stop(void)
{
    want = 0; /* the file keeps its place for mus_resume */
    silence();
}

void mus_resume(void)
{
    if (track < 0 || !mf || want || ended) return;
    want = 1;
    start_channel();
}

int mus_is_playing(void)
{
    return want && mf && (!ended || played < endAt);
}
int mus_current(void)
{
    return track;
}

void mus_set_volume(float v)
{
    musVolume = v;
    if (musChan >= 0) soundSetVolume(musChan, (u8)(v * 127));
}
