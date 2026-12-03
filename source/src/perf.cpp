#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "cube.h"
#include "perf.h"

VARP(showperf, 0, 1, 2);

namespace
{
    constexpr size_t kPerfHistorySize = 4096;

    struct PerfSample
    {
        double frame_us;
        double stage_us[PERF_STAGE_COUNT];
    };

    uint64_t g_freq = 0;
    double g_ticks_to_us = 0.0;

    std::array<PerfSample, kPerfHistorySize> g_history = {};
    size_t g_write_idx = 0;
    uint64_t g_total_recorded = 0;

    PerfSample g_current = {};
    PerfStats g_cached = {};
    uint64_t g_last_cache_ticks = 0;
}

uint64_t perf_now_ticks()
{
    return SDL_GetPerformanceCounter();
}

uint64_t perf_frequency()
{
    if(!g_freq) perf_init();
    return g_freq;
}

double perf_ticks_to_us(uint64_t delta_ticks)
{
    if(!g_freq) perf_init();
    return double(delta_ticks) * g_ticks_to_us;
}

void perf_init()
{
    g_freq = SDL_GetPerformanceFrequency();
    if(!g_freq) g_freq = 1000000ULL;
    g_ticks_to_us = 1000000.0 / double(g_freq);
}

void perf_reset()
{
    g_write_idx = 0;
    g_total_recorded = 0;
    g_current = {};
    g_cached = {};
    g_last_cache_ticks = 0;
}

void perf_begin_frame()
{
    g_current = {};
}

void perf_add_stage_ticks(PerfStage stage, uint64_t delta_ticks)
{
    if(stage < 0 || stage >= PERF_STAGE_COUNT) return;
    g_current.stage_us[stage] += perf_ticks_to_us(delta_ticks);
}

void perf_end_frame(uint64_t frame_total_ticks)
{
    g_current.frame_us = perf_ticks_to_us(frame_total_ticks);
    g_history[g_write_idx] = g_current;
    g_write_idx = (g_write_idx + 1) % kPerfHistorySize;
    g_total_recorded++;

    uint64_t now = perf_now_ticks();
    if(!g_last_cache_ticks || perf_ticks_to_us(now - g_last_cache_ticks) >= 200000.0)
    {
        g_cached = perf_compute_stats(256);
        g_last_cache_ticks = now;
    }
}

PerfStats perf_compute_stats(uint64_t window_frames)
{
    PerfStats out = {};
    size_t count = static_cast<size_t>(std::min<uint64_t>(
        std::min<uint64_t>(window_frames, kPerfHistorySize),
        g_total_recorded));
    if(count == 0) return out;

    out.sample_count = count;
    std::vector<double> sorted_us;
    sorted_us.reserve(count);

    double sum_us = 0.0;
    double max_us = 0.0;
    double stage_sum[PERF_STAGE_COUNT] = {};

    for(size_t i = 0; i < count; i++)
    {
        size_t idx = (g_write_idx + kPerfHistorySize - 1 - i) % kPerfHistorySize;
        const PerfSample &s = g_history[idx];
        sorted_us.push_back(s.frame_us);
        sum_us += s.frame_us;
        if(s.frame_us > max_us) max_us = s.frame_us;
        for(int st = 0; st < PERF_STAGE_COUNT; st++)
            stage_sum[st] += s.stage_us[st];
    }

    std::sort(sorted_us.begin(), sorted_us.end());

    const double avg_us = sum_us / double(count);
    const size_t p99_idx = std::min(count - 1, static_cast<size_t>(std::floor(0.99 * double(count - 1))));
    const double p99_us = sorted_us[p99_idx];

    // 1% low FPS = average FPS of the slowest 1% of frames (at least 1 frame)
    const size_t slow_count = std::max<size_t>(1, count / 100);
    double slow_sum_us = 0.0;
    for(size_t i = count - slow_count; i < count; i++) slow_sum_us += sorted_us[i];
    const double slow_avg_us = slow_sum_us / double(slow_count);

    out.avg_ms = avg_us / 1000.0;
    out.p99_ms = p99_us / 1000.0;
    out.max_ms = max_us / 1000.0;
    out.avg_fps = avg_us > 0.0 ? (1000000.0 / avg_us) : 0.0;
    out.low1_fps = slow_avg_us > 0.0 ? (1000000.0 / slow_avg_us) : 0.0;
    for(int st = 0; st < PERF_STAGE_COUNT; st++)
        out.stage_avg_ms[st] = (stage_sum[st] / double(count)) / 1000.0;

    return out;
}

const PerfStats &perf_cached_stats()
{
    if(g_cached.sample_count == 0 && g_total_recorded > 0)
        g_cached = perf_compute_stats(256);
    return g_cached;
}

int perf_copy_history_ms(float *out_ms, int max_count)
{
    if(!out_ms || max_count <= 0) return 0;
    const size_t count = static_cast<size_t>(std::min<uint64_t>(
        std::min<uint64_t>(static_cast<uint64_t>(max_count), kPerfHistorySize),
        g_total_recorded));
    const size_t oldest = (g_write_idx + kPerfHistorySize - count) % kPerfHistorySize;
    for(size_t i = 0; i < count; i++)
    {
        const size_t idx = (oldest + i) % kPerfHistorySize;
        out_ms[i] = static_cast<float>(g_history[idx].frame_us / 1000.0);
    }
    return static_cast<int>(count);
}

void perf_log_report(const char *tag, uint64_t window_frames)
{
    PerfStats s = perf_compute_stats(window_frames);
    clientlogf("[PERF %s] frames=%llu avg_fps=%.1f 1pct_low=%.1f avg=%.3fms p99=%.3fms max=%.3fms | input=%.3fms world=%.3fms audio=%.3fms render=%.3fms (setup=%.3f wld=%.3f mdl=%.3f depth=%.3f fx=%.3f pfx=%.3f hud=%.3f) swap=%.3fms pace=%.3fms",
        tag ? tag : "report",
        (unsigned long long)s.sample_count,
        s.avg_fps,
        s.low1_fps,
        s.avg_ms,
        s.p99_ms,
        s.max_ms,
        s.stage_avg_ms[PERF_STAGE_INPUT],
        s.stage_avg_ms[PERF_STAGE_WORLD],
        s.stage_avg_ms[PERF_STAGE_AUDIO],
        s.stage_avg_ms[PERF_STAGE_RENDER],
        s.stage_avg_ms[PERF_STAGE_R_SETUP],
        s.stage_avg_ms[PERF_STAGE_R_WORLD],
        s.stage_avg_ms[PERF_STAGE_R_MODELS],
        s.stage_avg_ms[PERF_STAGE_READDEPTH],
        s.stage_avg_ms[PERF_STAGE_R_WATER_FX],
        s.stage_avg_ms[PERF_STAGE_R_POSTFX],
        s.stage_avg_ms[PERF_STAGE_R_HUD],
        s.stage_avg_ms[PERF_STAGE_SWAP],
        s.stage_avg_ms[PERF_STAGE_PACE]);
}

static std::string json_escape(const char *s)
{
    if(!s) return "";
    std::string out;
    out.reserve(std::strlen(s) + 8);
    for(const unsigned char *p = reinterpret_cast<const unsigned char *>(s); *p; ++p)
    {
        switch(*p)
        {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if(*p >= 0x20) out.push_back(char(*p));
                break;
        }
    }
    return out;
}

static bool ends_with_ci(const char *str, const char *suffix)
{
    if(!str || !suffix) return false;
    size_t sl = std::strlen(str), xl = std::strlen(suffix);
    if(sl < xl) return false;
    for(size_t i = 0; i < xl; i++)
    {
        if(std::tolower(static_cast<unsigned char>(str[sl - xl + i])) !=
           std::tolower(static_cast<unsigned char>(suffix[i])))
            return false;
    }
    return true;
}

bool perf_export_report(const char *filepath, const char *tag, const char *mapname, int screenw, int screenh, uint64_t window_frames)
{
    if(!filepath || !filepath[0]) return false;

    std::error_code ec;
    std::filesystem::path fpath(filepath);
    if(fpath.has_parent_path())
        std::filesystem::create_directories(fpath.parent_path(), ec);

    FILE *fp = std::fopen(filepath, "wb");
    if(!fp)
    {
        clientlogf("[PERF] failed to open export file: %s", filepath);
        return false;
    }

    const PerfStats s = perf_compute_stats(window_frames);
    const char *safe_tag = (tag && tag[0]) ? tag : "report";
    const char *safe_map = (mapname && mapname[0]) ? mapname : "unknown";

    if(ends_with_ci(filepath, ".csv"))
    {
        std::fprintf(fp, "tag,map,width,height,frames,avg_fps,low1_fps,avg_ms,p99_ms,max_ms,"
                         "input_ms,world_ms,audio_ms,render_ms,readdepth_ms,r_setup_ms,r_world_ms,"
                         "r_models_ms,r_water_fx_ms,r_postfx_ms,r_hud_ms,swap_ms,pace_ms\n");
        std::fprintf(fp, "\"%s\",\"%s\",%d,%d,%llu,%.3f,%.3f,%.4f,%.4f,%.4f,"
                         "%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n",
            safe_tag, safe_map, screenw, screenh, (unsigned long long)s.sample_count,
            s.avg_fps, s.low1_fps, s.avg_ms, s.p99_ms, s.max_ms,
            s.stage_avg_ms[PERF_STAGE_INPUT],
            s.stage_avg_ms[PERF_STAGE_WORLD],
            s.stage_avg_ms[PERF_STAGE_AUDIO],
            s.stage_avg_ms[PERF_STAGE_RENDER],
            s.stage_avg_ms[PERF_STAGE_READDEPTH],
            s.stage_avg_ms[PERF_STAGE_R_SETUP],
            s.stage_avg_ms[PERF_STAGE_R_WORLD],
            s.stage_avg_ms[PERF_STAGE_R_MODELS],
            s.stage_avg_ms[PERF_STAGE_R_WATER_FX],
            s.stage_avg_ms[PERF_STAGE_R_POSTFX],
            s.stage_avg_ms[PERF_STAGE_R_HUD],
            s.stage_avg_ms[PERF_STAGE_SWAP],
            s.stage_avg_ms[PERF_STAGE_PACE]);
    }
    else
    {
        extern int preciseclock, fastreaddepth, usevbo, usepersistentvbo, cpumatrices, postfx, gltfviewmodels, vsync;
        extern bool strips_using_persistent_vbo();
        extern bool postfx_is_active();
        const char *gl_ren = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
        const char *gl_ver = reinterpret_cast<const char *>(glGetString(GL_VERSION));

        std::fprintf(fp, "{\n");
        std::fprintf(fp, "  \"tag\": \"%s\",\n", json_escape(safe_tag).c_str());
        std::fprintf(fp, "  \"map\": \"%s\",\n", json_escape(safe_map).c_str());
        std::fprintf(fp, "  \"width\": %d,\n", screenw);
        std::fprintf(fp, "  \"height\": %d,\n", screenh);
        std::fprintf(fp, "  \"gl_renderer\": \"%s\",\n", json_escape(gl_ren ? gl_ren : "unknown").c_str());
        std::fprintf(fp, "  \"gl_version\": \"%s\",\n", json_escape(gl_ver ? gl_ver : "unknown").c_str());
        std::fprintf(fp, "  \"settings\": {\n");
        std::fprintf(fp, "    \"preciseclock\": %d,\n", preciseclock);
        std::fprintf(fp, "    \"fastreaddepth\": %d,\n", fastreaddepth);
        std::fprintf(fp, "    \"usevbo\": %d,\n", usevbo);
        std::fprintf(fp, "    \"usepersistentvbo\": %d,\n", usepersistentvbo);
        std::fprintf(fp, "    \"persistent_vbo_active\": %s,\n", strips_using_persistent_vbo() ? "true" : "false");
        std::fprintf(fp, "    \"cpumatrices\": %d,\n", cpumatrices);
        std::fprintf(fp, "    \"postfx\": %d,\n", postfx);
        std::fprintf(fp, "    \"postfx_active\": %s,\n", postfx_is_active() ? "true" : "false");
        std::fprintf(fp, "    \"gltfviewmodels\": %d,\n", gltfviewmodels);
        std::fprintf(fp, "    \"vsync\": %d\n", vsync);
        std::fprintf(fp, "  },\n");
        std::fprintf(fp, "  \"summary\": {\n");
        std::fprintf(fp, "    \"frames\": %llu,\n", (unsigned long long)s.sample_count);
        std::fprintf(fp, "    \"avg_fps\": %.3f,\n", s.avg_fps);
        std::fprintf(fp, "    \"low1_fps\": %.3f,\n", s.low1_fps);
        std::fprintf(fp, "    \"avg_ms\": %.4f,\n", s.avg_ms);
        std::fprintf(fp, "    \"p99_ms\": %.4f,\n", s.p99_ms);
        std::fprintf(fp, "    \"max_ms\": %.4f\n", s.max_ms);
        std::fprintf(fp, "  },\n");
        std::fprintf(fp, "  \"stages_ms\": {\n");
        std::fprintf(fp, "    \"input\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_INPUT]);
        std::fprintf(fp, "    \"world\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_WORLD]);
        std::fprintf(fp, "    \"audio\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_AUDIO]);
        std::fprintf(fp, "    \"render\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_RENDER]);
        std::fprintf(fp, "    \"readdepth\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_READDEPTH]);
        std::fprintf(fp, "    \"r_setup\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_R_SETUP]);
        std::fprintf(fp, "    \"r_world\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_R_WORLD]);
        std::fprintf(fp, "    \"r_models\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_R_MODELS]);
        std::fprintf(fp, "    \"r_water_fx\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_R_WATER_FX]);
        std::fprintf(fp, "    \"r_postfx\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_R_POSTFX]);
        std::fprintf(fp, "    \"r_hud\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_R_HUD]);
        std::fprintf(fp, "    \"swap\": %.4f,\n", s.stage_avg_ms[PERF_STAGE_SWAP]);
        std::fprintf(fp, "    \"pace\": %.4f\n", s.stage_avg_ms[PERF_STAGE_PACE]);
        std::fprintf(fp, "  }\n");
        std::fprintf(fp, "}\n");
    }

    std::fclose(fp);
    clientlogf("[PERF] exported report to %s", filepath);
    return true;
}

static void cmd_perfexport(char *path)
{
    extern int screenw, screenh;
    const char *out = (path && path[0]) ? path : "logs/perf_export.json";
    if(perf_export_report(out, "manual", getclientmap(), screenw, screenh, 512))
        conoutf("perf exported to %s", out);
    else
        conoutf("\f3failed to export perf to %s", out);
}
COMMANDN(perfexport, cmd_perfexport, "s");

COMMANDF(perfdump, "", ()
{
    PerfStats s = perf_compute_stats(256);
    conoutf("perf (%llu frames): %.1f fps (1%% low %.1f) | avg %.3fms | p99 %.3fms | max %.3fms",
        (unsigned long long)s.sample_count, s.avg_fps, s.low1_fps, s.avg_ms, s.p99_ms, s.max_ms);
    conoutf("stages (ms): inp=%.3f world=%.3f aud=%.3f rnd=%.3f depth=%.3f swap=%.3f pace=%.3f",
        s.stage_avg_ms[PERF_STAGE_INPUT],
        s.stage_avg_ms[PERF_STAGE_WORLD],
        s.stage_avg_ms[PERF_STAGE_AUDIO],
        s.stage_avg_ms[PERF_STAGE_RENDER],
        s.stage_avg_ms[PERF_STAGE_READDEPTH],
        s.stage_avg_ms[PERF_STAGE_SWAP],
        s.stage_avg_ms[PERF_STAGE_PACE]);
    perf_log_report("console", 256);
});
