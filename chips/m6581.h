#pragma once
/*#
    # m6581.h

    MOS Technology 6581 emulator (aka SID)

    based on tedplay (c) 2012 Attila Grosz, used under Unlicense http://unlicense.org/

    The oscillators, noise generators and envelope generators are a
    cycle-exact model of the 6581 (OSC3/ENV3 read-back, noise LFSR
    write-back, floating DAC, envelope pipeline delays), the filter
    and mixer are the tedplay ones.

    Do this:
    ~~~C
    #define CHIPS_IMPL
    ~~~
    before you include this file in *one* C or C++ file to create the
    implementation.

    Optionally provide the following macros with your own implementation
    ~~~C
    CHIPS_ASSERT(c)
    ~~~

    ## Emulated Pins

    ***********************************
    *           +-----------+         *
    *    CS --->|           |<--- A0  *
    *    RW --->|           |...      *
    *           |           |<--- A4  *
    *           |   m6581   |         *
    *           |           |<--> D0  *
    *           |           |...      *
    *           |           |<--> D7  *
    *           |           |         *
    *           +-----------+         *
    ***********************************

    The emulation has an additional "virtual pin" which is set to active
    whenever a new sample is ready (M6581_SAMPLE).

    ## Links

    - http://blog.kevtris.org/?p=13

    ## zlib/libpng license

    Copyright (c) 2018 Andre Weissflog
    This software is provided 'as-is', without any express or implied warranty.
    In no event will the authors be held liable for any damages arising from the
    use of this software.
    Permission is granted to anyone to use this software for any purpose,
    including commercial applications, and to alter it and redistribute it
    freely, subject to the following restrictions:
        1. The origin of this software must not be misrepresented; you must not
        claim that you wrote the original software. If you use this software in a
        product, an acknowledgment in the product documentation would be
        appreciated but is not required.
        2. Altered source versions must be plainly marked as such, and must not
        be misrepresented as being the original software.
        3. This notice may not be removed or altered from any source
        distribution.
#*/
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// address bus pins A0..A4
#define M6581_PIN_A0    (0)
#define M6581_PIN_A1    (1)
#define M6581_PIN_A2    (2)
#define M6581_PIN_A3    (3)
#define M6581_PIN_A4    (4)

// data bus pins D0..D7
#define M6581_PIN_D0    (16)
#define M6581_PIN_D1    (17)
#define M6581_PIN_D2    (18)
#define M6581_PIN_D3    (19)
#define M6581_PIN_D4    (20)
#define M6581_PIN_D5    (21)
#define M6581_PIN_D6    (22)
#define M6581_PIN_D7    (23)

// shared control pins
#define M6581_PIN_RW    (24)      /* same as M6502_RW */

// chip-specific pins
#define M6581_PIN_CS        (40)      /* chip-select */
#define M6581_PIN_SAMPLE    (41)      /* virtual "audio sample ready" pin */

// pin bit masks
#define M6581_A0    (1ULL<<M6581_PIN_A0)
#define M6581_A1    (1ULL<<M6581_PIN_A1)
#define M6581_A2    (1ULL<<M6581_PIN_A2)
#define M6581_A3    (1ULL<<M6581_PIN_A3)
#define M6581_A4    (1ULL<<M6581_PIN_A4)
#define M6581_ADDR_MASK (0x1F)
#define M6581_D0    (1ULL<<M6581_PIN_D0)
#define M6581_D1    (1ULL<<M6581_PIN_D1)
#define M6581_D2    (1ULL<<M6581_PIN_D2)
#define M6581_D3    (1ULL<<M6581_PIN_D3)
#define M6581_D4    (1ULL<<M6581_PIN_D4)
#define M6581_D5    (1ULL<<M6581_PIN_D5)
#define M6581_D6    (1ULL<<M6581_PIN_D6)
#define M6581_D7    (1ULL<<M6581_PIN_D7)
#define M6581_RW    (1ULL<<M6581_PIN_RW)
#define M6581_CS        (1ULL<<M6581_PIN_CS)
#define M6581_SAMPLE    (1ULL<<M6581_PIN_SAMPLE)

// registers
#define M6581_V1_FREQ_LO    (0)
#define M6581_V1_FREQ_HI    (1)
#define M6581_V1_PW_LO      (2)
#define M6581_V1_PW_HI      (3)
#define M6581_V1_CTRL       (4)
#define M6581_V1_ATKDEC     (5)
#define M6581_V1_SUSREL     (6)
#define M6581_V2_FREQ_LO    (7)
#define M6581_V2_FREQ_HI    (8)
#define M6581_V2_PW_LO      (9)
#define M6581_V2_PW_HI      (10)
#define M6581_V2_CTRL       (11)
#define M6581_V2_ATKDEC     (12)
#define M6581_V2_SUSREL     (13)
#define M6581_V3_FREQ_LO    (14)
#define M6581_V3_FREQ_HI    (15)
#define M6581_V3_PW_LO      (16)
#define M6581_V3_PW_HI      (17)
#define M6581_V3_CTRL       (18)
#define M6581_V3_ATKDEC     (19)
#define M6581_V3_SUSREL     (20)
#define M6581_FC_LO         (21)
#define M6581_FC_HI         (22)
#define M6581_RES_FILT      (23)
#define M6581_MODE_VOL      (24)
#define M6581_POT_X         (25)
#define M6581_POT_Y         (26)
#define M6581_OSC3RAND      (27)
#define M6581_ENV3          (28)
#define M6581_INV_0         (29)
#define M6581_INV_1         (30)
#define M6581_INV_2         (31)
#define M6581_NUM_REGS (32)

// voice control bits
#define M6581_CTRL_GATE     (1<<0)
#define M6581_CTRL_SYNC     (1<<1)
#define M6581_CTRL_RINGMOD  (1<<2)
#define M6581_CTRL_TEST     (1<<3)
#define M6581_CTRL_TRIANGLE (1<<4)
#define M6581_CTRL_SAWTOOTH (1<<5)
#define M6581_CTRL_PULSE    (1<<6)
#define M6581_CTRL_NOISE    (1<<7)

// filter routing bits
#define M6581_FILTER_FILT1  (1<<0)
#define M6581_FILTER_FILT2  (1<<1)
#define M6581_FILTER_FILT3  (1<<2)
#define M6581_FILTER_FILTEX (1<<3)

// filter mode bits
#define M6581_FILTER_LP     (1<<0)
#define M6581_FILTER_BP     (1<<1)
#define M6581_FILTER_HP     (1<<2)
#define M6581_FILTER_3OFF   (1<<3)

// setup parameters for m6581_init()
typedef struct {
    int tick_hz;        // frequency at which m6581_tick() will be called in Hz
    int sound_hz;       // sound sample frequency
    float magnitude;    // output sample magnitude (0=silence to 1=max volume)
} m6581_desc_t;

// envelope generator state
typedef enum {
    M6581_ENV_FROZEN,       // (unused, the counter freezes at zero in DECAY or RELEASE)
    M6581_ENV_ATTACK,
    M6581_ENV_DECAY,        // decay and sustain
    M6581_ENV_RELEASE
} m6581_env_state_t;

// voice state
typedef struct {
    bool muted;
    // wave generator state
    uint16_t freq;
    uint16_t pulse_width;
    uint8_t ctrl;
    bool sync;                      // accumulator MSB went high in this tick (hard sync source)
    uint32_t noise_shift;           // 23 bit noise LFSR
    uint32_t noise_latch;           // LFSR value latched in shift phase 1
    uint32_t noise_output;          // 12 bit noise waveform (LFSR output bits)
    uint32_t wav_accum;             // 24 bit phase accumulator
    uint32_t wav_output;            // 12 bit waveform DAC input
    uint32_t pulse_output;          // pulse comparator output, 0 or 0xFFF (one tick late)
    uint32_t osc3;                  // 12 bit waveform value seen by the OSC3 register
    uint32_t shift_pipeline;        // ticks until the delayed noise LFSR shift
    uint32_t shift_reset_ttl;       // TEST bit set: ticks until the LFSR bits fade to 1
    uint32_t floating_ttl;          // waveform 0: ticks until the floating DAC input fades
    bool test_or_reset;             // TEST bit latched for noise shift phase 2

    // envelope generator state
    m6581_env_state_t env_state;
    m6581_env_state_t env_next_state;
    uint32_t env_attack_add;        // attack rate (0..15)
    uint32_t env_decay_sub;         // decay rate (0..15)
    uint32_t env_sustain_level;     // sustain level (0x00, 0x11 .. 0xFF)
    uint32_t env_release_sub;       // release rate (0..15)
    uint32_t env_cur_level;         // 8 bit envelope counter
    uint32_t env3;                  // envelope counter as seen by the ENV3 register
    uint32_t env_counter;           // 15 bit rate counter (LFSR)
    uint32_t env_exp_counter;       // exponential counter
    uint32_t env_exp_period;        // exponential counter period
    uint32_t env_counter_compare;   // current rate (0..15)
    uint8_t env_state_pipeline;     // ticks until a state change completes
    uint8_t env_pipeline;           // ticks until the next envelope counter step
    uint8_t env_exp_pipeline;       // ticks until the exponential counter fires
    bool env_gate;
    bool env_new_gate;
    bool env_counter_enabled;       // false: counter frozen at zero
    bool env_reset_lfsr;            // rate counter matched in the previous tick
} m6581_voice_t;

// filter state
typedef struct {
    uint16_t cutoff;
    uint8_t resonance;
    uint8_t voices;
    uint8_t mode;
    uint8_t volume;
    int nyquist_freq;
    int resonance_coeff_div_1024;
    int w0;
    int v_hp;
    int v_bp;
    int v_lp;
} m6581_filter_t;

// m6581 instance state
typedef struct {
    int sound_hz;
    /* reading a write-only register returns the last value
       on the SID data bus (the last write, or the last read of
       a read-only register) for about 0x2000 ticks
    */
    uint8_t bus_value;
    uint16_t bus_decay;
    // potentiometer values ($D419/$D41A), 0xFF: nothing connected
    uint8_t pot_x;
    uint8_t pot_y;
    // voice state
    m6581_voice_t voice[3];
    // filter state
    m6581_filter_t filter;
    // sample generation state
    int sample_period;
    int sample_counter;
    float sample_accum;
    float sample_accum_count;
    float sample_mag;
    float sample;
    // debug inspection
    uint64_t pins;
} m6581_t;

// initialize a new m6581_t instance
void m6581_init(m6581_t* sid, const m6581_desc_t* desc);
// reset a m6581_t instance
void m6581_reset(m6581_t* sid);
// tick a m6581_t instance
uint64_t m6581_tick(m6581_t* sid, uint64_t pins);

#ifdef __cplusplus
} // extern "C"
#endif

/*-- IMPLEMENTATION ----------------------------------------------------------*/
#ifdef CHIPS_IMPL
#include <string.h>
#ifdef _MSC_VER
#define _USE_MATH_DEFINES
#endif
#include <math.h>   /* tanh */
#ifndef CHIPS_ASSERT
    #include <assert.h>
    #define CHIPS_ASSERT(c) assert(c)
#endif

/* extract 8-bit data bus from 64-bit pins */
#define M6581_GET_DATA(p) ((uint8_t)(((p)&0xFF0000ULL)>>16))
/* merge 8-bit data bus value into 64-bit pins */
#define M6581_SET_DATA(p,d) {p=(((p)&~0xFF0000ULL)|(((d)<<16)&0xFF0000ULL));}
/* fixed point precision for sample period */
#define M6581_FIXEDPOINT_SCALE (16)
/* move bit into first position */
#define M6581_BIT(val,bitnr) ((val>>bitnr)&1)
/* filter constants */
#define M6581_DCWAVE (0) // (0x380)
#define M6581_DCMIXER (0) // (((-0xFFF*0xFF)/18) / (1<<7))
#define M6581_DCVOICE (0) // (0x800*0xFF)

/* envelope rate counter periods in ticks (rates 0..15) */
static const uint16_t _m6581_rate_count_period[16] = {
    9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251
};
/* the 15-bit rate counter is an LFSR: the values it is compared with,
   computed in m6581_init() from the periods above */
static uint16_t _m6581_rate_lfsr[16];

/* 6581 timing constants (measured on real chips, in ticks) */
#define M6581_FLOATING_OUTPUT_TTL   (54000)     /* waveform 0: DAC input starts to fade */
#define M6581_FLOATING_OUTPUT_FADE  (1400)      /* ...then loses one more bit per period */
#define M6581_SHIFT_REGISTER_RESET  (50000)     /* TEST bit: noise LFSR starts to fill with 1s */
#define M6581_SHIFT_REGISTER_FADE   (15000)     /* ...one more bit per period */
#define M6581_BUS_TTL               (0x2000)    /* data bus value decay time */

/* noise LFSR bits that drive the 8 noise waveform outputs (waveform bits 11..4) */
#define M6581_NOISE_BITS ((1<<20)|(1<<18)|(1<<14)|(1<<11)|(1<<9)|(1<<5)|(1<<2)|(1<<0))

static float _m6581_cutoff_freq[2048];

static inline uint32_t _m6581_noise(uint32_t s);

/* power-on state of a voice; the accumulator, noise LFSR and envelope
   counter are not changed by a reset */
static void _m6581_init_voice(m6581_voice_t* v) {
    memset(v, 0, sizeof(*v));
    v->wav_accum = 0x555555;    /* all bits 1, odd bits stored inverted */
    v->noise_shift = 0x7FFFFE;
    v->noise_latch = v->noise_shift;
    v->noise_output = _m6581_noise(v->noise_shift);
    v->env_counter = 0x7FFF;
}

static void _m6581_reset_voice(m6581_voice_t* v) {
    v->muted = false;
    v->freq = 0;
    v->pulse_width = 0;
    v->ctrl = 0;
    v->sync = false;
    v->pulse_output = 0;
    v->shift_pipeline = 0;
    v->shift_reset_ttl = 0;
    v->floating_ttl = 0;
    v->test_or_reset = false;
    v->env_state = M6581_ENV_RELEASE;
    v->env_next_state = M6581_ENV_RELEASE;
    v->env_attack_add = 0;
    v->env_decay_sub = 0;
    v->env_sustain_level = 0;
    v->env_release_sub = 0;
    v->env_counter_compare = 0;
    v->env_exp_counter = 0;
    v->env_exp_period = 1;
    v->env_state_pipeline = 0;
    v->env_pipeline = 0;
    v->env_exp_pipeline = 0;
    v->env_gate = false;
    v->env_new_gate = false;
    v->env_counter_enabled = (v->env_cur_level != 0);
    v->env_reset_lfsr = true;
}

static void _m6581_init_rate_table(void) {
    /* the rate counter LFSR value reached after (period-1) shifts from 0x7FFF */
    for (int i = 0; i < 16; i++) {
        uint32_t lfsr = 0x7FFF;
        for (int k = 1; k < _m6581_rate_count_period[i]; k++) {
            lfsr = (lfsr >> 1) | (((lfsr << 14) ^ (lfsr << 13)) & 0x4000);
        }
        _m6581_rate_lfsr[i] = (uint16_t)lfsr;
    }
}

static void _m6581_init_cutoff_table() {
    for (int i = 0; i < 2048; i++) {
        float x = i / 8.0f;
        float cf = -0.0156f * x * x + 48.473f * x - 45.074f;
        _m6581_cutoff_freq[i] = cf <= 0 ? 0 : cf;
    }
}

static void _m6581_set_filter_cutoff(m6581_filter_t*);
static void _m6581_set_resonance(m6581_filter_t*);

static void _m6581_init_filter(m6581_filter_t* f, int sound_hz) {
    memset(f, 0, sizeof(*f));
    f->nyquist_freq = sound_hz / 2;
    _m6581_set_filter_cutoff(f);
    _m6581_set_resonance(f);
}

void m6581_init(m6581_t* sid, const m6581_desc_t* desc) {
    CHIPS_ASSERT(sid && desc);
    CHIPS_ASSERT(desc->tick_hz > 0);
    CHIPS_ASSERT(desc->sound_hz > 0);
    memset(sid, 0, sizeof(*sid));
    sid->sound_hz = desc->sound_hz;
    sid->sample_period = (desc->tick_hz * M6581_FIXEDPOINT_SCALE) / desc->sound_hz;
    sid->sample_counter = sid->sample_period;
    sid->sample_mag = desc->magnitude;
    sid->sample_accum_count = 1.0f;
    sid->pot_x = sid->pot_y = 0xFF;
    for (int i = 0; i < 3; i++) {
        _m6581_init_voice(&sid->voice[i]);
        _m6581_reset_voice(&sid->voice[i]);
    }
    _m6581_init_rate_table();
    _m6581_init_cutoff_table();
    _m6581_init_filter(&sid->filter, sid->sound_hz);
}

void m6581_reset(m6581_t* sid) {
    CHIPS_ASSERT(sid);
    sid->bus_value = 0;
    sid->bus_decay = 0;
    for (int i = 0; i < 3; i++) {
        _m6581_reset_voice(&sid->voice[i]);
    }
    _m6581_init_filter(&sid->filter, sid->sound_hz);
    sid->sample_counter = sid->sample_period;
    sid->sample = 0.0f;
    sid->sample_accum = 0.0f;
    sid->sample_accum_count = 1.0f;
    sid->pins = 0;
}

/*--- VOICE IMPLEMENTATION ---------------------------------------------------*/
static inline void _m6581_set_freq_lo(m6581_voice_t* v, uint8_t data) {
    v->freq = (v->freq & 0xFF00) | data;
}

static inline void _m6581_set_freq_hi(m6581_voice_t* v, uint8_t data) {
    v->freq = (data<<8) | (v->freq & 0x00FF);
}

static inline void _m6581_set_pw_lo(m6581_voice_t* v, uint8_t data) {
    v->pulse_width = (v->pulse_width & 0x0F00) | data;
}

static inline void _m6581_set_pw_hi(m6581_voice_t* v, uint8_t data) {
    v->pulse_width = ((data & 0x0F)<<8) | (v->pulse_width & 0x00FF);
}

/* the noise waveform: 8 LFSR bits on waveform bits 11..4 */
static inline uint32_t _m6581_noise(uint32_t s) {
    return (M6581_BIT(s,20)<<11) |
           (M6581_BIT(s,18)<<10) |
           (M6581_BIT(s,14)<<9) |
           (M6581_BIT(s,11)<<8) |
           (M6581_BIT(s,9)<<7) |
           (M6581_BIT(s,5)<<6) |
           (M6581_BIT(s,2)<<5) |
           (M6581_BIT(s,0)<<4);
}

/* AND mask that writes a (combined) waveform output back into the noise LFSR */
static inline uint32_t _m6581_noise_writeback(uint32_t out) {
    return (~(uint32_t)M6581_NOISE_BITS) |
           (M6581_BIT(out,11)<<20) |
           (M6581_BIT(out,10)<<18) |
           (M6581_BIT(out,9)<<14) |
           (M6581_BIT(out,8)<<11) |
           (M6581_BIT(out,7)<<9) |
           (M6581_BIT(out,6)<<5) |
           (M6581_BIT(out,5)<<2) |
           (M6581_BIT(out,4)<<0);
}

/* does a waveform change write the previous combined output into the LFSR
   when it is shifted (6581)? */
static inline bool _m6581_pre_writeback(uint32_t wav_old, uint32_t wav_new) {
    if (wav_old <= 8) {
        return false;   // no combined waveform with noise
    }
    if ((wav_new == 8) || (wav_old == 0xC)) {
        return false;
    }
    return true;
}

/* noise LFSR shift, second phase: the latched value is shifted in */
static void _m6581_shift_phase2(m6581_voice_t* v, uint32_t wav_old, uint32_t wav_new) {
    if (_m6581_pre_writeback(wav_old, wav_new)) {
        v->noise_latch &= _m6581_noise_writeback(v->wav_output);
    }
    // the TEST bit forces the bit 22 input of the feedback XOR to 1
    const uint32_t bit22 = (v->test_or_reset ? 1 : 0) | (v->noise_latch >> 22);
    const uint32_t bit0 = (bit22 ^ (v->noise_latch >> 17)) & 1;
    v->noise_shift = ((v->noise_latch << 1) | bit0) & 0x7FFFFF;
    v->noise_output = _m6581_noise(v->noise_shift);
}

/* set the exponential counter period when the envelope counter reaches a breakpoint */
static inline void _m6581_env_set_exp_period(m6581_voice_t* v) {
    switch (v->env_cur_level) {
        case 0xFF: case 0x00: v->env_exp_period = 1; break;
        case 0x5D: v->env_exp_period = 2; break;
        case 0x36: v->env_exp_period = 4; break;
        case 0x1A: v->env_exp_period = 8; break;
        case 0x0E: v->env_exp_period = 16; break;
        case 0x06: v->env_exp_period = 30; break;
        default: break;
    }
}

static inline void _m6581_set_atkdec(m6581_voice_t* v, uint8_t data) {
    v->env_attack_add = data >> 4;
    v->env_decay_sub = data & 0x0F;
    if (v->env_state == M6581_ENV_ATTACK) {
        v->env_counter_compare = v->env_attack_add;
    }
    else if (v->env_state == M6581_ENV_DECAY) {
        v->env_counter_compare = v->env_decay_sub;
    }
}

static inline void _m6581_set_susrel(m6581_voice_t* v, uint8_t data) {
    v->env_sustain_level = (data >> 4) * 0x11;
    v->env_release_sub = data & 0x0F;
    if (v->env_state == M6581_ENV_RELEASE) {
        v->env_counter_compare = v->env_release_sub;
    }
}

static inline void _m6581_set_ctrl(m6581_voice_t* v, uint8_t data) {
    const uint32_t wav_old = v->ctrl >> 4;
    const uint32_t wav_new = data >> 4;
    const bool test_old = 0 != (v->ctrl & M6581_CTRL_TEST);
    const bool test_new = 0 != (data & M6581_CTRL_TEST);

    /* waveform 0: the DAC input floats and holds its value for a while */
    if ((wav_new != wav_old) && (wav_new == 0)) {
        v->floating_ttl = M6581_FLOATING_OUTPUT_TTL;
    }
    if (test_new != test_old) {
        if (test_new) {
            /* TEST bit on: reset the accumulator, hold the noise LFSR */
            v->wav_accum = 0;
            v->shift_pipeline = 0;
            v->noise_latch = v->noise_shift;
            v->shift_reset_ttl = M6581_SHIFT_REGISTER_RESET;
        }
        else {
            /* TEST bit off: completes the second phase of a noise LFSR shift */
            _m6581_shift_phase2(v, wav_old, wav_new);
        }
    }
    /* the envelope generator sees the new gate bit in the next tick */
    v->env_new_gate = 0 != (data & M6581_CTRL_GATE);
    v->ctrl = data;
}

/* envelope state changes take 1..3 ticks to complete */
static void _m6581_env_state_change(m6581_voice_t* v) {
    v->env_state_pipeline--;
    switch (v->env_next_state) {
        case M6581_ENV_ATTACK:
            if (v->env_state_pipeline == 1) {
                /* the decay rate is active during the first tick of attack */
                v->env_counter_compare = v->env_decay_sub;
            }
            else if (v->env_state_pipeline == 0) {
                v->env_state = M6581_ENV_ATTACK;
                v->env_counter_compare = v->env_attack_add;
                v->env_counter_enabled = true;
            }
            break;
        case M6581_ENV_DECAY:
            if (v->env_state_pipeline == 0) {
                v->env_state = M6581_ENV_DECAY;
                v->env_counter_compare = v->env_decay_sub;
            }
            break;
        case M6581_ENV_RELEASE:
            if (((v->env_state == M6581_ENV_ATTACK) && (v->env_state_pipeline == 0)) ||
                ((v->env_state == M6581_ENV_DECAY) && (v->env_state_pipeline == 1)))
            {
                v->env_state = M6581_ENV_RELEASE;
                v->env_counter_compare = v->env_release_sub;
            }
            break;
        default:
            break;
    }
}

/* tick the envelope generator */
static void _m6581_env_tick(m6581_voice_t* v) {
    /* ENV3 is read from the counter value of the previous tick */
    v->env3 = v->env_cur_level;

    if (v->env_new_gate != v->env_gate) {
        v->env_gate = v->env_new_gate;
        /* the rate counter is not reset, so the first step comes after a delay */
        if (v->env_gate) {
            v->env_next_state = M6581_ENV_ATTACK;
            v->env_state_pipeline = 2;
            if (v->env_reset_lfsr || (v->env_exp_pipeline == 2)) {
                v->env_pipeline = ((v->env_exp_period == 1) || (v->env_exp_pipeline == 2)) ? 2 : 4;
            }
            else if (v->env_exp_pipeline == 1) {
                v->env_state_pipeline = 3;
            }
        }
        else {
            v->env_next_state = M6581_ENV_RELEASE;
            v->env_state_pipeline = (v->env_pipeline > 0) ? 3 : 2;
        }
    }
    if (v->env_state_pipeline) {
        _m6581_env_state_change(v);
    }

    if (v->env_pipeline && (--v->env_pipeline == 0)) {
        /* envelope counter step */
        if (v->env_counter_enabled) {
            if (v->env_state == M6581_ENV_ATTACK) {
                v->env_cur_level = (v->env_cur_level + 1) & 0xFF;
                if (v->env_cur_level == 0xFF) {
                    v->env_next_state = M6581_ENV_DECAY;
                    v->env_state_pipeline = 3;
                }
            }
            else if ((v->env_state == M6581_ENV_DECAY) || (v->env_state == M6581_ENV_RELEASE)) {
                /* may wrap from 0x00 to 0xFF after an attack->release switch */
                v->env_cur_level = (v->env_cur_level - 1) & 0xFF;
                if (v->env_cur_level == 0) {
                    v->env_counter_enabled = false;
                }
            }
            _m6581_env_set_exp_period(v);
        }
    }
    else if (v->env_exp_pipeline && (--v->env_exp_pipeline == 0)) {
        /* exponential counter period reached */
        v->env_exp_counter = 0;
        if (((v->env_state == M6581_ENV_DECAY) && (v->env_cur_level != v->env_sustain_level)) ||
            (v->env_state == M6581_ENV_RELEASE))
        {
            v->env_pipeline = 1;
        }
    }
    else if (v->env_reset_lfsr) {
        /* rate counter period reached */
        v->env_counter = 0x7FFF;
        v->env_reset_lfsr = false;
        if (v->env_state == M6581_ENV_ATTACK) {
            /* attack ignores (and resets) the exponential counter */
            v->env_exp_counter = 0;
            v->env_pipeline = 2;
        }
        else if (v->env_counter_enabled && (++v->env_exp_counter == v->env_exp_period)) {
            v->env_exp_pipeline = (v->env_exp_period != 1) ? 2 : 1;
        }
    }

    /* the 15-bit rate counter LFSR; if the rate is changed to a period
       the counter has already passed, it runs through all 0x7FFF states
       first (the "ADSR delay bug")
    */
    if (v->env_counter != _m6581_rate_lfsr[v->env_counter_compare & 0x0F]) {
        v->env_counter = (v->env_counter >> 1) | (((v->env_counter << 14) ^ (v->env_counter << 13)) & 0x4000);
    }
    else {
        v->env_reset_lfsr = true;
    }
}

/* tick the oscillator (phase accumulator and noise LFSR) */
static void _m6581_wave_tick(m6581_voice_t* v) {
    if (v->ctrl & M6581_CTRL_TEST) {
        /* with the TEST bit held, the LFSR bits slowly fade to 1 */
        if (v->shift_reset_ttl && (--v->shift_reset_ttl == 0)) {
            v->noise_shift |= v->noise_shift >> 1;
            v->noise_shift |= 0x400000;
            if (v->noise_shift != 0x7FFFFF) {
                v->shift_reset_ttl = M6581_SHIFT_REGISTER_FADE;
            }
            v->noise_latch = v->noise_shift;
            v->noise_output = _m6581_noise(v->noise_shift);
        }
        v->test_or_reset = true;
        /* the TEST bit sets the pulse output high */
        v->pulse_output = 0xFFF;
        v->sync = false;
    }
    else {
        const uint32_t prev_accum = v->wav_accum;
        v->wav_accum = (v->wav_accum + v->freq) & 0x00FFFFFF;
        const uint32_t bits_set = ~prev_accum & v->wav_accum;
        v->sync = 0 != (bits_set & 0x00800000);
        /* the noise LFSR is shifted 2 ticks after accumulator bit 19 goes high */
        if (bits_set & 0x00080000) {
            v->shift_pipeline = 2;
        }
        else if (v->shift_pipeline) {
            if (--v->shift_pipeline == 1) {
                /* shift phase 1: latch the LFSR */
                v->test_or_reset = false;
                v->noise_latch = v->noise_shift;
            }
            else {
                const uint32_t wav = v->ctrl >> 4;
                _m6581_shift_phase2(v, wav, wav);
            }
        }
    }
}

/* hard sync: a rising accumulator MSB resets the next voice's accumulator */
static inline void _m6581_voice_sync(m6581_t* sid, int voice_index) {
    const m6581_voice_t* v = &sid->voice[voice_index];
    m6581_voice_t* v_dst = &sid->voice[(voice_index+1)%3];
    const m6581_voice_t* v_src = &sid->voice[(voice_index+2)%3];
    /* no sync if this voice is itself synced in the same tick */
    if (v->sync && (v_dst->ctrl & M6581_CTRL_SYNC) && !((v->ctrl & M6581_CTRL_SYNC) && v_src->sync)) {
        v_dst->wav_accum = 0;
    }
}

/* 6581 combined waveforms pull neighbouring bits low (approximation) */
static inline uint32_t _m6581_combined(uint32_t sm) {
    return (sm >> 1) & (sm << 1) & 0x0FFF;
}

/* compute the waveform output (DAC input and OSC3) */
static void _m6581_wave_output(m6581_voice_t* v, const m6581_voice_t* v_ring) {
    const uint32_t wav = v->ctrl >> 4;
    if (wav) {
        /* ring modulation replaces the triangle MSB with MSB ^ ~ring source MSB
           (only without sawtooth) */
        const uint32_t ring_msb = ((v->ctrl & M6581_CTRL_RINGMOD) && !(v->ctrl & M6581_CTRL_SAWTOOTH)) ? 0x00800000 : 0;
        const uint32_t ix = ((v->wav_accum ^ (~v_ring->wav_accum & ring_msb)) >> 12) & 0x0FFF;
        const uint32_t tri = ((ix & 0x800) ? (ix ^ 0x0FFF) : ix) << 1 & 0x0FFF;
        const uint32_t saw = ix;
        uint32_t out;
        switch (wav & 7) {
            case 1: out = tri; break;
            case 2: out = saw; break;
            case 3: out = _m6581_combined(tri & saw); break;
            case 4: out = v->pulse_output; break;
            case 5: out = _m6581_combined(tri & v->pulse_output); break;
            case 6: out = _m6581_combined(saw & v->pulse_output); break;
            case 7: out = _m6581_combined(tri & saw & v->pulse_output); break;
            default: out = 0x0FFF; break;
        }
        if (wav & 8) {
            out &= v->noise_output;
        }
        v->wav_output = out;
        v->osc3 = out;
        /* 6581: when a combined waveform pulls the sawtooth MSB low, the
           accumulator MSB is driven low too */
        if ((wav & 2) && !(out & 0x800)) {
            v->wav_accum &= 0x7FFFFF;
            v->sync = false;
        }
        /* combined waveforms with noise write their output back into the LFSR */
        if ((wav > 8) && !(v->ctrl & M6581_CTRL_TEST) && (v->shift_pipeline != 1)) {
            v->noise_shift &= _m6581_noise_writeback(out);
            v->noise_output &= out;
        }
    }
    else if (v->floating_ttl && (--v->floating_ttl == 0)) {
        /* waveform 0: the floating DAC input loses its bits one by one */
        v->wav_output &= v->wav_output >> 1;
        v->osc3 = v->wav_output;
        if (v->wav_output) {
            v->floating_ttl = M6581_FLOATING_OUTPUT_FADE;
        }
    }
    /* the pulse comparator output is delayed by one tick */
    v->pulse_output = ((v->wav_accum >> 12) >= v->pulse_width) ? 0x0FFF : 0;
}

/*--- FILTER IMPLEMENTATION ---------------------------------------------------*/
static void _m6581_set_filter_cutoff(m6581_filter_t* f) {
    const float freq_domain_div_coeff = 2.0f * ((float)M_PI) * 1.048576f;
    f->w0 = (int) (_m6581_cutoff_freq[f->cutoff] * freq_domain_div_coeff);
    const float nyquist_freq = (float) f->nyquist_freq;
    const float max_cutoff = nyquist_freq > 16000.0f ? 16000.0f : nyquist_freq;
    const int w0_max_dt = (int)(max_cutoff * freq_domain_div_coeff);
    if (f->w0 > w0_max_dt) {
        f->w0 = w0_max_dt;
    }
}

static void _m6581_set_resonance(m6581_filter_t* f) {
    f->resonance_coeff_div_1024 = (int) (1024.0f/(0.707f + 1.9f * ((float)f->resonance) / 15.0f) + 0.5f);
}

static void _m6581_set_cutoff_lo(m6581_filter_t* f, uint8_t data) {
    if ((data ^ f->cutoff) & 7) {
        f->cutoff = (f->cutoff & 0x7F8) | (data & 7);
        _m6581_set_filter_cutoff(f);
    }
}

static void _m6581_set_cutoff_hi(m6581_filter_t* f, uint8_t data) {
    f->cutoff = (data<< 3) | (f->cutoff & 7);
    _m6581_set_filter_cutoff(f);
}

static void _m6581_set_resfilt(m6581_filter_t* f, uint8_t data) {
    f->voices = data & 7;
    f->resonance = data >> 4;
    _m6581_set_resonance(f);
}

static void _m6581_set_modevol(m6581_t* sid, uint8_t data) {
    sid->filter.volume = data & 0x0F;
    sid->filter.mode = data >> 4;
    sid->voice[2].muted = 0 != (sid->filter.mode & M6581_FILTER_3OFF);
}

static inline int _m6581_filter_output(m6581_filter_t* f, int vi) {
    int w0_dt = f->w0 / (1<<6);
    vi = vi / (1<<7);

    int d_vlp = (w0_dt * f->v_bp) / (1<<14);
    f->v_lp -= d_vlp;
    int d_vbp = (w0_dt * f->v_hp) / (1<<14);
    f->v_bp -= d_vbp;
    f->v_hp = ((f->v_bp * f->resonance_coeff_div_1024) / (1<<10)) - f->v_lp - vi;

    int vf = 0;
    if (f->mode & M6581_FILTER_LP) {
        vf += f->v_lp;
    }
    if (f->mode & M6581_FILTER_BP) {
        vf += f->v_bp;
    }
    if (f->mode & M6581_FILTER_HP) {
        vf += f->v_hp;
    }
    return vf * (1<<7);
}

/* tick the sound generation, return true when new sample ready */
static uint64_t _m6581_tick(m6581_t* sid, uint64_t pins) {
    /* decay the last written register value */
    if (sid->bus_decay > 0) {
        if (--sid->bus_decay == 0) {
            sid->bus_value = 0;
        }
    }

    /* tick envelope generators, oscillators, hard sync, then waveform outputs */
    for (int i = 0; i < 3; i++) {
        _m6581_env_tick(&sid->voice[i]);
    }
    for (int i = 0; i < 3; i++) {
        _m6581_wave_tick(&sid->voice[i]);
    }
    for (int i = 0; i < 3; i++) {
        _m6581_voice_sync(sid, i);
    }
    for (int i = 0; i < 3; i++) {
        _m6581_wave_output(&sid->voice[i], &sid->voice[(i+2)%3]);
    }
    /* filter */
    int sum_filtered_outp = 0;
    int sum_outp = 0;
    for (int i = 0; i < 3; i++) {
        m6581_voice_t* v = &sid->voice[i];
        int wav_out = (int) v->wav_output;
        int env_out = (int) v->env_cur_level;
        if (sid->filter.voices & (1<<i)) {
            sum_filtered_outp += (wav_out - M6581_DCWAVE) * env_out + M6581_DCVOICE;
        }
        else {
            if (v->muted) {
                sum_outp += (0 - M6581_DCWAVE) * env_out + M6581_DCVOICE;
            }
            else {
                sum_outp += (wav_out - M6581_DCWAVE) * env_out + M6581_DCVOICE;
            }
        }
    }
    int accu = (sum_outp + _m6581_filter_output(&sid->filter, sum_filtered_outp) + M6581_DCMIXER) * sid->filter.volume;
    int sample = accu / (1<<12);
    sid->sample_accum += (sample / 16384.0f);
    sid->sample_accum_count += 1.0f;

    /* new sample? */
    sid->sample_counter -= M6581_FIXEDPOINT_SCALE;
    if (sid->sample_counter <= 0) {
        sid->sample_counter += sid->sample_period;
        float s = sid->sample_accum / sid->sample_accum_count;
        sid->sample = sid->sample_mag * s;
        sid->sample_accum = 0.0f;
        sid->sample_accum_count = 0.0f;
        pins |= M6581_SAMPLE;
    }
    else {
        pins &= ~M6581_SAMPLE;
    }
    return pins;
}

/* read a register */
static uint64_t _m6581_read(m6581_t* sid, uint64_t pins) {
    uint8_t reg = pins & M6581_ADDR_MASK;
    uint8_t data;
    switch (reg) {
        case M6581_POT_X:
            data = sid->pot_x;
            break;
        case M6581_POT_Y:
            data = sid->pot_y;
            break;
        case M6581_OSC3RAND:
            data = (uint8_t)(sid->voice[2].osc3 >> 4);
            break;
        case M6581_ENV3:
            data = (uint8_t)sid->voice[2].env3;
            break;
        default:
            /* write-only or unused register: the value left on the data bus */
            M6581_SET_DATA(pins, sid->bus_value);
            return pins;
    }
    /* a read of a read-only register refreshes the data bus */
    sid->bus_value = data;
    sid->bus_decay = M6581_BUS_TTL;
    M6581_SET_DATA(pins, data);
    return pins;
}

/* write a register */
static void _m6581_write(m6581_t* sid, uint64_t pins) {
    uint8_t reg = pins & M6581_ADDR_MASK;
    uint8_t data = M6581_GET_DATA(pins);
    sid->bus_value = data;
    sid->bus_decay = M6581_BUS_TTL;
    switch (reg) {
        case M6581_V1_FREQ_LO:
            _m6581_set_freq_lo(&sid->voice[0], data);
            break;
        case M6581_V1_FREQ_HI:
            _m6581_set_freq_hi(&sid->voice[0], data);
            break;
        case M6581_V1_PW_LO:
            _m6581_set_pw_lo(&sid->voice[0], data);
            break;
        case M6581_V1_PW_HI:
            _m6581_set_pw_hi(&sid->voice[0], data);
            break;
        case M6581_V1_CTRL:
            _m6581_set_ctrl(&sid->voice[0], data);
            break;
        case M6581_V1_ATKDEC:
            _m6581_set_atkdec(&sid->voice[0], data);
            break;
        case M6581_V1_SUSREL:
            _m6581_set_susrel(&sid->voice[0], data);
            break;
        case M6581_V2_FREQ_LO:
            _m6581_set_freq_lo(&sid->voice[1], data);
            break;
        case M6581_V2_FREQ_HI:
            _m6581_set_freq_hi(&sid->voice[1], data);
            break;
        case M6581_V2_PW_LO:
            _m6581_set_pw_lo(&sid->voice[1], data);
            break;
        case M6581_V2_PW_HI:
            _m6581_set_pw_hi(&sid->voice[1], data);
            break;
        case M6581_V2_CTRL:
            _m6581_set_ctrl(&sid->voice[1], data);
            break;
        case M6581_V2_ATKDEC:
            _m6581_set_atkdec(&sid->voice[1], data);
            break;
        case M6581_V2_SUSREL:
            _m6581_set_susrel(&sid->voice[1], data);
            break;
        case M6581_V3_FREQ_LO:
            _m6581_set_freq_lo(&sid->voice[2], data);
            break;
        case M6581_V3_FREQ_HI:
            _m6581_set_freq_hi(&sid->voice[2], data);
            break;
        case M6581_V3_PW_LO:
            _m6581_set_pw_lo(&sid->voice[2], data);
            break;
        case M6581_V3_PW_HI:
            _m6581_set_pw_hi(&sid->voice[2], data);
            break;
        case M6581_V3_CTRL:
            _m6581_set_ctrl(&sid->voice[2], data);
            break;
        case M6581_V3_ATKDEC:
            _m6581_set_atkdec(&sid->voice[2], data);
            break;
        case M6581_V3_SUSREL:
            _m6581_set_susrel(&sid->voice[2], data);
            break;
        case M6581_FC_LO:
            _m6581_set_cutoff_lo(&sid->filter, data);
            break;
        case M6581_FC_HI:
            _m6581_set_cutoff_hi(&sid->filter, data);
            break;
        case M6581_RES_FILT:
            _m6581_set_resfilt(&sid->filter, data);
            break;
        case M6581_MODE_VOL:
            _m6581_set_modevol(sid, data);
            break;
    }
}

/* the all-in-one tick function */
uint64_t m6581_tick(m6581_t* sid, uint64_t pins) {
    CHIPS_ASSERT(sid);

    /* first perform the regular per-tick actions */
    pins = _m6581_tick(sid, pins);

    /* register read/write */
    if (pins & M6581_CS) {
        if (pins & M6581_RW) {
            pins = _m6581_read(sid, pins);
        }
        else {
            _m6581_write(sid, pins);
        }
    }
    sid->pins = pins;
    return pins;
}

#endif /* CHIPS_IMPL */
