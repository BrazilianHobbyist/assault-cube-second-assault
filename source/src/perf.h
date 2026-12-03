#ifndef __PERF_H__
#define __PERF_H__

#include <stdint.h>

enum PerfStage
{
    PERF_STAGE_INPUT = 0,
    PERF_STAGE_WORLD,
    PERF_STAGE_AUDIO,
    PERF_STAGE_RENDER,
    PERF_STAGE_READDEPTH,
    PERF_STAGE_R_SETUP,
    PERF_STAGE_R_WORLD,
    PERF_STAGE_R_MODELS,
    PERF_STAGE_R_WATER_FX,
    PERF_STAGE_R_POSTFX,
    PERF_STAGE_R_HUD,
    PERF_STAGE_SWAP,
    PERF_STAGE_PACE,
    PERF_STAGE_COUNT
};

struct PerfStats
{
    uint64_t sample_count;
    double avg_fps;
    double low1_fps;
    double avg_ms;
    double p99_ms;
    double max_ms;
    double stage_avg_ms[PERF_STAGE_COUNT];
};

extern int showperf;

uint64_t perf_now_ticks();
uint64_t perf_frequency();
double perf_ticks_to_us(uint64_t delta_ticks);

void perf_init();
void perf_reset();
void perf_begin_frame();
void perf_add_stage_ticks(PerfStage stage, uint64_t delta_ticks);
void perf_end_frame(uint64_t frame_total_ticks);

PerfStats perf_compute_stats(uint64_t window_frames = 512);
const PerfStats &perf_cached_stats();
int perf_copy_history_ms(float *out_ms, int max_count);
void perf_log_report(const char *tag, uint64_t window_frames = 512);
bool perf_export_report(const char *filepath, const char *tag, const char *mapname, int screenw, int screenh, uint64_t window_frames = 512);

struct ScopedPerfStage
{
    PerfStage stage;
    uint64_t start_ticks;
    explicit ScopedPerfStage(PerfStage s) : stage(s), start_ticks(perf_now_ticks()) {}
    ~ScopedPerfStage() { perf_add_stage_ticks(stage, perf_now_ticks() - start_ticks); }
};

#endif
