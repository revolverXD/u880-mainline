/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * u880_dsp.c — Ultra-lightweight PipeWire LADSPA stereo audio DSP plugin for U880.
 *
 * Replaces EasyEffects + LSP/Calf chains with a single in-process PipeWire filter-chain
 * plugin (~20 KB binary, ~2 KB state, 0% CPU when idle/bypassed, zero extra daemons).
 *
 * Signal chain (when bypass == 0):
 *   Input Gain -> 5-Band Parametric EQ (IIR TDF-II) -> Bass Enhancer ->
 *   Stereo Widener (M/S) -> Stereo-Linked Compressor -> Peak Limiter -> Output Gain
 */

#include "ladspa_abi.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define NUM_EQ_BANDS 10
#define DENORM_EPS   1e-24

enum {
    PORT_IN_L = 0,
    PORT_IN_R,
    PORT_OUT_L,
    PORT_OUT_R,

    PORT_BYPASS,
    PORT_IN_GAIN,
    PORT_OUT_GAIN,

    PORT_EQ_ENABLE,
    PORT_EQ0_TYPE, PORT_EQ0_FREQ, PORT_EQ0_GAIN, PORT_EQ0_Q,
    PORT_EQ1_TYPE, PORT_EQ1_FREQ, PORT_EQ1_GAIN, PORT_EQ1_Q,
    PORT_EQ2_TYPE, PORT_EQ2_FREQ, PORT_EQ2_GAIN, PORT_EQ2_Q,
    PORT_EQ3_TYPE, PORT_EQ3_FREQ, PORT_EQ3_GAIN, PORT_EQ3_Q,
    PORT_EQ4_TYPE, PORT_EQ4_FREQ, PORT_EQ4_GAIN, PORT_EQ4_Q,
    PORT_EQ5_TYPE, PORT_EQ5_FREQ, PORT_EQ5_GAIN, PORT_EQ5_Q,
    PORT_EQ6_TYPE, PORT_EQ6_FREQ, PORT_EQ6_GAIN, PORT_EQ6_Q,
    PORT_EQ7_TYPE, PORT_EQ7_FREQ, PORT_EQ7_GAIN, PORT_EQ7_Q,
    PORT_EQ8_TYPE, PORT_EQ8_FREQ, PORT_EQ8_GAIN, PORT_EQ8_Q,
    PORT_EQ9_TYPE, PORT_EQ9_FREQ, PORT_EQ9_GAIN, PORT_EQ9_Q,

    PORT_BASS_ENABLE,
    PORT_BASS_AMOUNT,
    PORT_BASS_HARMONICS,
    PORT_BASS_SCOPE,
    PORT_BASS_FLOOR,

    PORT_STEREO_ENABLE,
    PORT_STEREO_WIDTH,

    PORT_COMP_ENABLE,
    PORT_COMP_THRESHOLD,
    PORT_COMP_RATIO,
    PORT_COMP_KNEE,
    PORT_COMP_ATTACK,
    PORT_COMP_RELEASE,
    PORT_COMP_MAKEUP,

    PORT_LIM_ENABLE,
    PORT_LIM_THRESHOLD,
    PORT_LIM_RELEASE,

    PORT_COUNT
};

/* EQ band filter types */
enum {
    EQ_OFF      = 0,
    EQ_HIGHPASS = 1, /* 4th-order (24 dB/oct) cascaded Butterworth HPF */
    EQ_BELL     = 2, /* Peaking EQ */
    EQ_LOSHELF  = 3, /* Low shelf */
    EQ_HISHELF  = 4, /* High shelf */
    EQ_LOWPASS  = 5  /* 2nd-order (12 dB/oct) Butterworth LPF */
};

typedef struct {
    double b0, b1, b2, a1, a2;
    double z1_l, z2_l;
    double z1_r, z2_r;
} Biquad;

typedef struct {
    Biquad stage1;
    Biquad stage2; /* Used for 24 dB/oct HPF (2nd cascaded biquad) */
    int type;
    float last_type;
    float last_freq;
    float last_gain;
    float last_q;
    int valid;
} EqBand;

typedef struct {
    double sr;
    LADSPA_Data *ports[PORT_COUNT];

    EqBand eq[NUM_EQ_BANDS];

    /* Bass enhancer filters */
    Biquad bass_lp;
    Biquad bass_hp;
    Biquad bass_post_hp;
    float last_bass_scope;
    float last_bass_floor;
    int bass_valid;

    /* Compressor envelope (linear gain reduction state in dB) */
    double comp_env_db;

    /* Limiter gain reduction envelope (linear 0..1) */
    double lim_gain;
} U880Dsp;

static inline double clampd(double x, double lo, double hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

static inline double db_to_lin(double db) {
    return pow(10.0, db * 0.05);
}

static inline double lin_to_db(double lin) {
    return 20.0 * log10(lin > 1e-12 ? lin : 1e-12);
}

static inline void biquad_reset(Biquad *b) {
    b->z1_l = b->z2_l = 0.0;
    b->z1_r = b->z2_r = 0.0;
}

static inline void biquad_identity(Biquad *b) {
    b->b0 = 1.0; b->b1 = 0.0; b->b2 = 0.0;
    b->a1 = 0.0; b->a2 = 0.0;
}

static void biquad_calc(Biquad *b, int type, double sr, double freq, double gain_db, double q) {
    double f = clampd(freq, 15.0, sr * 0.45);
    double Q = clampd(q, 0.2, 12.0);
    double w0 = 2.0 * M_PI * f / sr;
    double cw = cos(w0);
    double sw = sin(w0);
    double alpha = sw / (2.0 * Q);
    double A = pow(10.0, clampd(gain_db, -24.0, 24.0) / 40.0);

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a0 = 1.0, a1 = 0.0, a2 = 0.0;

    switch (type) {
    case EQ_HIGHPASS:
        b0 = (1.0 + cw) * 0.5;
        b1 = -(1.0 + cw);
        b2 = (1.0 + cw) * 0.5;
        a0 = 1.0 + alpha;
        a1 = -2.0 * cw;
        a2 = 1.0 - alpha;
        break;
    case EQ_LOWPASS:
        b0 = (1.0 - cw) * 0.5;
        b1 = 1.0 - cw;
        b2 = (1.0 - cw) * 0.5;
        a0 = 1.0 + alpha;
        a1 = -2.0 * cw;
        a2 = 1.0 - alpha;
        break;
    case EQ_BELL:
        b0 = 1.0 + alpha * A;
        b1 = -2.0 * cw;
        b2 = 1.0 - alpha * A;
        a0 = 1.0 + alpha / A;
        a1 = -2.0 * cw;
        a2 = 1.0 - alpha / A;
        break;
    case EQ_LOSHELF: {
        double beta = 2.0 * sqrt(A) * alpha;
        b0 = A * ((A + 1.0) - (A - 1.0) * cw + beta);
        b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cw);
        b2 = A * ((A + 1.0) - (A - 1.0) * cw - beta);
        a0 = (A + 1.0) + (A - 1.0) * cw + beta;
        a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cw);
        a2 = (A + 1.0) + (A - 1.0) * cw - beta;
        break;
    }
    case EQ_HISHELF: {
        double beta = 2.0 * sqrt(A) * alpha;
        b0 = A * ((A + 1.0) + (A - 1.0) * cw + beta);
        b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cw);
        b2 = A * ((A + 1.0) + (A - 1.0) * cw - beta);
        a0 = (A + 1.0) - (A - 1.0) * cw + beta;
        a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cw);
        a2 = (A + 1.0) - (A - 1.0) * cw - beta;
        break;
    }
    default:
        biquad_identity(b);
        return;
    }

    double inv_a0 = 1.0 / a0;
    b->b0 = b0 * inv_a0;
    b->b1 = b1 * inv_a0;
    b->b2 = b2 * inv_a0;
    b->a1 = a1 * inv_a0;
    b->a2 = a2 * inv_a0;
}

static inline void biquad_process_stereo(Biquad *b, double *l, double *r) {
    double xl = *l;
    double yl = b->b0 * xl + b->z1_l;
    b->z1_l = b->b1 * xl - b->a1 * yl + b->z2_l;
    b->z2_l = b->b2 * xl - b->a2 * yl;
    if (fabs(b->z1_l) < DENORM_EPS) b->z1_l = 0.0;
    if (fabs(b->z2_l) < DENORM_EPS) b->z2_l = 0.0;
    *l = yl;

    double xr = *r;
    double yr = b->b0 * xr + b->z1_r;
    b->z1_r = b->b1 * xr - b->a1 * yr + b->z2_r;
    b->z2_r = b->b2 * xr - b->a2 * yr;
    if (fabs(b->z1_r) < DENORM_EPS) b->z1_r = 0.0;
    if (fabs(b->z2_r) < DENORM_EPS) b->z2_r = 0.0;
    *r = yr;
}

static inline float read_port(const U880Dsp *d, int port, float fallback) {
    if (!d->ports[port]) return fallback;
    float v = *(d->ports[port]);
    return isfinite(v) ? v : fallback;
}

static void update_eq_bands(U880Dsp *d) {
    for (int i = 0; i < NUM_EQ_BANDS; i++) {
        int base = PORT_EQ0_TYPE + i * 4;
        float ft = read_port(d, base + 0, 0.0f);
        float ff = read_port(d, base + 1, 1000.0f);
        float fg = read_port(d, base + 2, 0.0f);
        float fq = read_port(d, base + 3, 0.71f);

        EqBand *b = &d->eq[i];
        if (b->valid && ft == b->last_type && ff == b->last_freq &&
            fg == b->last_gain && fq == b->last_q) {
            continue;
        }

        int new_type = (int)lrintf(ft);
        if (new_type < EQ_OFF || new_type > EQ_LOWPASS) new_type = EQ_OFF;

        if (!b->valid || new_type != b->type) {
            biquad_reset(&b->stage1);
            biquad_reset(&b->stage2);
        }

        b->type = new_type;
        b->last_type = ft;
        b->last_freq = ff;
        b->last_gain = fg;
        b->last_q = fq;
        b->valid = 1;

        if (new_type == EQ_OFF) {
            biquad_identity(&b->stage1);
            biquad_identity(&b->stage2);
        } else if (new_type == EQ_HIGHPASS) {
            /* 4th-order Butterworth HPF (two cascaded 2nd-order sections) */
            biquad_calc(&b->stage1, EQ_HIGHPASS, d->sr, ff, 0.0, 0.5411961);
            biquad_calc(&b->stage2, EQ_HIGHPASS, d->sr, ff, 0.0, 1.3065630);
        } else {
            biquad_calc(&b->stage1, new_type, d->sr, ff, fg, fq);
            biquad_identity(&b->stage2);
        }
    }
}

static void update_bass_filters(U880Dsp *d) {
    float scope = read_port(d, PORT_BASS_SCOPE, 160.0f);
    float floor_hz = read_port(d, PORT_BASS_FLOOR, 90.0f);
    if (d->bass_valid && scope == d->last_bass_scope && floor_hz == d->last_bass_floor) {
        return;
    }
    double sc = clampd(scope, 40.0, 320.0);
    double fl = clampd(floor_hz, 20.0, sc * 0.85);
    biquad_calc(&d->bass_lp, EQ_LOWPASS, d->sr, sc, 0.0, 0.7071);
    biquad_calc(&d->bass_hp, EQ_HIGHPASS, d->sr, fl, 0.0, 0.7071);
    biquad_calc(&d->bass_post_hp, EQ_HIGHPASS, d->sr, fl, 0.0, 0.7071);
    d->last_bass_scope = scope;
    d->last_bass_floor = floor_hz;
    d->bass_valid = 1;
}

static LADSPA_Handle u880_instantiate(const LADSPA_Descriptor *desc, unsigned long sr) {
    (void)desc;
    U880Dsp *d = (U880Dsp *)calloc(1, sizeof(U880Dsp));
    if (!d) return NULL;
    d->sr = (double)(sr > 0 ? sr : 48000);
    d->lim_gain = 1.0;
    return d;
}

static void u880_connect_port(LADSPA_Handle inst, unsigned long port, LADSPA_Data *loc) {
    U880Dsp *d = (U880Dsp *)inst;
    if (port < PORT_COUNT) {
        d->ports[port] = loc;
    }
}

static void u880_activate(LADSPA_Handle inst) {
    U880Dsp *d = (U880Dsp *)inst;
    for (int i = 0; i < NUM_EQ_BANDS; i++) {
        biquad_reset(&d->eq[i].stage1);
        biquad_reset(&d->eq[i].stage2);
        d->eq[i].valid = 0;
    }
    biquad_reset(&d->bass_lp);
    biquad_reset(&d->bass_hp);
    biquad_reset(&d->bass_post_hp);
    d->bass_valid = 0;
    d->comp_env_db = -120.0;
    d->lim_gain = 1.0;
}

static void u880_run(LADSPA_Handle inst, unsigned long nframes) {
    U880Dsp *d = (U880Dsp *)inst;
    const LADSPA_Data *in_l = d->ports[PORT_IN_L];
    const LADSPA_Data *in_r = d->ports[PORT_IN_R];
    LADSPA_Data *out_l = d->ports[PORT_OUT_L];
    LADSPA_Data *out_r = d->ports[PORT_OUT_R];

    if (!in_l || !in_r || !out_l || !out_r || nframes == 0) return;

    int bypass = read_port(d, PORT_BYPASS, 1.0f) >= 0.5f;
    if (bypass) {
        if (out_l != in_l) memcpy(out_l, in_l, nframes * sizeof(LADSPA_Data));
        if (out_r != in_r) memcpy(out_r, in_r, nframes * sizeof(LADSPA_Data));
        return;
    }

    double in_gain = db_to_lin(clampd(read_port(d, PORT_IN_GAIN, 0.0f), -24.0, 24.0));
    double out_gain = db_to_lin(clampd(read_port(d, PORT_OUT_GAIN, 0.0f), -24.0, 24.0));

    int eq_on = read_port(d, PORT_EQ_ENABLE, 0.0f) >= 0.5f;
    if (eq_on) update_eq_bands(d);

    int bass_on = read_port(d, PORT_BASS_ENABLE, 0.0f) >= 0.5f;
    double bass_mix = 0.0, bass_drive = 1.0;
    if (bass_on) {
        update_bass_filters(d);
        double amt = clampd(read_port(d, PORT_BASS_AMOUNT, 0.0f), 0.0, 12.0);
        double harm = clampd(read_port(d, PORT_BASS_HARMONICS, 5.0f), 0.0, 10.0);
        bass_mix = (db_to_lin(amt) - 1.0) * 0.45;
        bass_drive = 1.0 + harm * 0.55;
    }

    int stereo_on = read_port(d, PORT_STEREO_ENABLE, 0.0f) >= 0.5f;
    double side_scale = 1.0 + clampd(read_port(d, PORT_STEREO_WIDTH, 0.0f), -1.0, 1.0);

    int comp_on = read_port(d, PORT_COMP_ENABLE, 0.0f) >= 0.5f;
    double comp_thresh = -18.0, comp_ratio = 2.5, comp_knee = 6.0;
    double comp_atk_c = 0.0, comp_rel_c = 0.0, comp_makeup = 1.0;
    if (comp_on) {
        comp_thresh = clampd(read_port(d, PORT_COMP_THRESHOLD, -18.0f), -48.0, 0.0);
        comp_ratio  = clampd(read_port(d, PORT_COMP_RATIO, 2.5f), 1.0, 20.0);
        comp_knee   = clampd(fabs(read_port(d, PORT_COMP_KNEE, 6.0f)), 0.0, 24.0);
        double atk_ms = clampd(read_port(d, PORT_COMP_ATTACK, 12.0f), 0.5, 200.0);
        double rel_ms = clampd(read_port(d, PORT_COMP_RELEASE, 80.0f), 10.0, 1000.0);
        comp_atk_c = exp(-1.0 / (atk_ms * 0.001 * d->sr));
        comp_rel_c = exp(-1.0 / (rel_ms * 0.001 * d->sr));
        comp_makeup = db_to_lin(clampd(read_port(d, PORT_COMP_MAKEUP, 0.0f), -12.0, 18.0));
    }

    int lim_on = read_port(d, PORT_LIM_ENABLE, 1.0f) >= 0.5f;
    double lim_ceil = 0.89125; /* -1 dB */
    double lim_atk_c = 0.0, lim_rel_c = 0.0;
    if (lim_on) {
        lim_ceil = db_to_lin(clampd(read_port(d, PORT_LIM_THRESHOLD, -1.0f), -12.0, 0.0));
        double rel_ms = clampd(read_port(d, PORT_LIM_RELEASE, 5.0f), 1.0, 200.0);
        lim_atk_c = exp(-1.0 / (0.0002 * d->sr)); /* 0.2 ms fast attack */
        lim_rel_c = exp(-1.0 / (rel_ms * 0.001 * d->sr));
    }

    for (unsigned long n = 0; n < nframes; n++) {
        double l = (double)in_l[n] * in_gain;
        double r = (double)in_r[n] * in_gain;

        /* 1. 5-band parametric EQ */
        if (eq_on) {
            for (int i = 0; i < NUM_EQ_BANDS; i++) {
                int t = d->eq[i].type;
                if (t == EQ_OFF) continue;
                biquad_process_stereo(&d->eq[i].stage1, &l, &r);
                if (t == EQ_HIGHPASS) {
                    biquad_process_stereo(&d->eq[i].stage2, &l, &r);
                }
            }
        }

        /* 2. Bass enhancer (psychoacoustic harmonic generator) */
        if (bass_on && bass_mix > 0.0) {
            double bl = l, br = r;
            biquad_process_stereo(&d->bass_lp, &bl, &br);
            biquad_process_stereo(&d->bass_hp, &bl, &br);
            /* Generate warm 2nd + 3rd harmonics without harsh clipping */
            double hl = tanh(bl * bass_drive) + 0.25 * bl * fabs(bl);
            double hr = tanh(br * bass_drive) + 0.25 * br * fabs(br);
            biquad_process_stereo(&d->bass_post_hp, &hl, &hr);
            l += hl * bass_mix;
            r += hr * bass_mix;
        }

        /* 3. Stereo widener (Mid/Side) */
        if (stereo_on) {
            double mid = 0.5 * (l + r);
            double side = 0.5 * (l - r) * side_scale;
            l = mid + side;
            r = mid - side;
        }

        /* 4. Stereo-linked downward compressor with soft knee */
        if (comp_on) {
            double peak = fabs(l) > fabs(r) ? fabs(l) : fabs(r);
            double in_db = lin_to_db(peak);
            double c = (in_db > d->comp_env_db) ? comp_atk_c : comp_rel_c;
            d->comp_env_db = c * d->comp_env_db + (1.0 - c) * in_db;

            double over = d->comp_env_db - comp_thresh;
            double gr_db = 0.0;
            if (comp_knee > 0.0 && over > -comp_knee * 0.5 && over < comp_knee * 0.5) {
                double x = over + comp_knee * 0.5;
                gr_db = (1.0 / comp_ratio - 1.0) * (x * x) / (2.0 * comp_knee);
            } else if (over >= comp_knee * 0.5) {
                gr_db = (1.0 / comp_ratio - 1.0) * over;
            }
            double g = db_to_lin(gr_db) * comp_makeup;
            l *= g;
            r *= g;
        }

        /* 5. Stereo-linked peak limiter + safety ceiling */
        if (lim_on) {
            double peak = fabs(l) > fabs(r) ? fabs(l) : fabs(r);
            double target_g = (peak > lim_ceil) ? (lim_ceil / peak) : 1.0;
            double c = (target_g < d->lim_gain) ? lim_atk_c : lim_rel_c;
            d->lim_gain = c * d->lim_gain + (1.0 - c) * target_g;
            l *= d->lim_gain;
            r *= d->lim_gain;
            /* Hard safety clamp at ceiling to prevent inter-sample overs */
            if (l > lim_ceil) l = lim_ceil;
            else if (l < -lim_ceil) l = -lim_ceil;
            if (r > lim_ceil) r = lim_ceil;
            else if (r < -lim_ceil) r = -lim_ceil;
        }

        l *= out_gain;
        r *= out_gain;

        /* Final NaN/clip guard */
        if (!isfinite(l)) l = 0.0;
        if (!isfinite(r)) r = 0.0;
        out_l[n] = (LADSPA_Data)clampd(l, -1.0, 1.0);
        out_r[n] = (LADSPA_Data)clampd(r, -1.0, 1.0);
    }
}

static void u880_cleanup(LADSPA_Handle inst) {
    free(inst);
}

static const LADSPA_PortDescriptor g_port_descriptors[PORT_COUNT] = {
    LADSPA_PORT_INPUT  | LADSPA_PORT_AUDIO,
    LADSPA_PORT_INPUT  | LADSPA_PORT_AUDIO,
    LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO,
    LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO,

    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* bypass */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* input_gain */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* output_gain */

    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* eq_enable */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,

    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* bass_enable */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* bass_amount */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* bass_harmonics */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* bass_scope */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* bass_floor */

    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* stereo_enable */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* stereo_width */

    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* comp_enable */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* comp_threshold */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* comp_ratio */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* comp_knee */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* comp_attack */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* comp_release */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* comp_makeup */

    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* lim_enable */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, /* lim_threshold */
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL  /* lim_release */
};

static const char *const g_port_names[PORT_COUNT] = {
    "In L", "In R", "Out L", "Out R",
    "bypass", "input_gain", "output_gain",
    "eq_enable",
    "eq0_type", "eq0_freq", "eq0_gain", "eq0_q",
    "eq1_type", "eq1_freq", "eq1_gain", "eq1_q",
    "eq2_type", "eq2_freq", "eq2_gain", "eq2_q",
    "eq3_type", "eq3_freq", "eq3_gain", "eq3_q",
    "eq4_type", "eq4_freq", "eq4_gain", "eq4_q",
    "eq5_type", "eq5_freq", "eq5_gain", "eq5_q",
    "eq6_type", "eq6_freq", "eq6_gain", "eq6_q",
    "eq7_type", "eq7_freq", "eq7_gain", "eq7_q",
    "eq8_type", "eq8_freq", "eq8_gain", "eq8_q",
    "eq9_type", "eq9_freq", "eq9_gain", "eq9_q",
    "bass_enable", "bass_amount", "bass_harmonics", "bass_scope", "bass_floor",
    "stereo_enable", "stereo_width",
    "comp_enable", "comp_threshold", "comp_ratio", "comp_knee", "comp_attack", "comp_release", "comp_makeup",
    "lim_enable", "lim_threshold", "lim_release"
};

#define H_TOGGLE_0  { LADSPA_HINT_TOGGLED | LADSPA_HINT_DEFAULT_0, 0.0f, 1.0f }
#define H_TOGGLE_1  { LADSPA_HINT_TOGGLED | LADSPA_HINT_DEFAULT_1, 0.0f, 1.0f }
#define H_GAIN      { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_0, -18.0f, 18.0f }
#define H_EQ_TYPE   { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_INTEGER | LADSPA_HINT_DEFAULT_0, 0.0f, 5.0f }
#define H_EQ_FREQ   { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_LOGARITHMIC | LADSPA_HINT_DEFAULT_MIDDLE, 20.0f, 20000.0f }
#define H_EQ_Q      { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_1, 0.2f, 10.0f }

static const LADSPA_PortRangeHint g_port_hints[PORT_COUNT] = {
    { 0, 0.0f, 0.0f }, { 0, 0.0f, 0.0f }, { 0, 0.0f, 0.0f }, { 0, 0.0f, 0.0f },

    H_TOGGLE_1, /* bypass = 1 (Off by default) */
    H_GAIN,
    H_GAIN,

    H_TOGGLE_0,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,
    H_EQ_TYPE, H_EQ_FREQ, H_GAIN, H_EQ_Q,

    H_TOGGLE_0,
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_0, 0.0f, 12.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_MIDDLE, 0.0f, 10.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_100, 40.0f, 300.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_LOW, 20.0f, 150.0f },

    H_TOGGLE_0,
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_0, -1.0f, 1.0f },

    H_TOGGLE_0,
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_MIDDLE, -48.0f, 0.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_LOW, 1.0f, 20.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_LOW, 0.0f, 24.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_LOW, 0.5f, 200.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_LOW, 10.0f, 1000.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_0, -6.0f, 18.0f },

    H_TOGGLE_1,
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_HIGH, -12.0f, 0.0f },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_LOW, 1.0f, 200.0f }
};

static const LADSPA_Descriptor g_descriptor = {
    .UniqueID            = 0x00008801UL,
    .Label               = "u880_dsp",
    .Properties          = LADSPA_PROPERTY_HARD_RT_CAPABLE,
    .Name                = "U880 Lightweight Stereo DSP",
    .Maker               = "u880-mainline",
    .Copyright           = "GPL-2.0-or-later",
    .PortCount           = PORT_COUNT,
    .PortDescriptors     = g_port_descriptors,
    .PortNames           = g_port_names,
    .PortRangeHints      = g_port_hints,
    .ImplementationData  = NULL,
    .instantiate         = u880_instantiate,
    .connect_port        = u880_connect_port,
    .activate            = u880_activate,
    .run                 = u880_run,
    .run_adding          = NULL,
    .set_run_adding_gain = NULL,
    .deactivate          = NULL,
    .cleanup             = u880_cleanup
};

const LADSPA_Descriptor *ladspa_descriptor(unsigned long Index) {
    return Index == 0 ? &g_descriptor : NULL;
}
