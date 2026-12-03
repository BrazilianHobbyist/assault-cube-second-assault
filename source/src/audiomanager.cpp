// audio interface of the engine

#include "cube.h"
#include "gunplay.h"
#include "bot/bot.h"
#include <cctype>
#include <AL/alext.h>
#include <AL/efx.h>

extern int soundchannels;

VARP(modernaudio, 0, 1, 1);
VARFP(audio_reverb, 0, 1, 1, audiomgr_update_efx_mix());
FVARFP(audio_reverb_mix, 0.0f, 0.22f, 0.75f, audiomgr_update_efx_mix());
VARP(audio_muffle, 0, 1, 1);
VARP(audio_surface, 0, 1, 1);
VARP(audio_occlusion, 0, 1, 1);
VARFP(audio_dynreverb, 0, 1, 1, audiomgr_update_efx_mix());
VARP(audio_ducking, 0, 1, 1);

static bool str_contains_ci(const char *hay, const char *needle)
{
    if(!hay || !needle || !*needle) return false;
    for(const char *p = hay; *p; p++)
    {
        const char *a = p, *b = needle;
        while(*a && *b && std::tolower((unsigned char)*a) == std::tolower((unsigned char)*b)) { a++; b++; }
        if(!*b) return true;
    }
    return false;
}

namespace
{
    bool g_efx_ready = false;
    ALuint g_reverb_effect = 0;
    ALuint g_reverb_slot = 0;
    ALuint g_lp_filters[5] = {}; // quantized HF gains: 0.16, 0.30, 0.48, 0.72, 1.00
    int g_global_muffle_level = 4; // 4 = completely open (1.0 HF), 0 = heavily muffled (low HP / stun / underwater)

    int g_snd_modern_hit = -1;
    int g_snd_modern_headshot = -1;
    int g_snd_modern_slide = -1;
    int g_snd_modern_armor_break = -1;
    int g_snd_modern_dryfire = -1;
    int g_snd_modern_reload_click = -1;

    float g_room_indoor = 0.35f;
    float g_room_size = 0.50f;
    float g_last_applied_indoor = -1.0f;
    int   g_last_reverb_probe_ms = 0;
    int   g_occluded_count = 0;
    int   g_duck_until_ms = 0;

    LPALGENEFFECTS p_alGenEffects = nullptr;
    LPALDELETEEFFECTS p_alDeleteEffects = nullptr;
    LPALEFFECTI p_alEffecti = nullptr;
    LPALEFFECTF p_alEffectf = nullptr;
    LPALGENAUXILIARYEFFECTSLOTS p_alGenAuxiliaryEffectSlots = nullptr;
    LPALDELETEAUXILIARYEFFECTSLOTS p_alDeleteAuxiliaryEffectSlots = nullptr;
    LPALAUXILIARYEFFECTSLOTI p_alAuxiliaryEffectSloti = nullptr;
    LPALAUXILIARYEFFECTSLOTF p_alAuxiliaryEffectSlotf = nullptr;
    LPALGENFILTERS p_alGenFilters = nullptr;
    LPALDELETEFILTERS p_alDeleteFilters = nullptr;
    LPALFILTERI p_alFilteri = nullptr;
    LPALFILTERF p_alFilterf = nullptr;

    void init_efx(ALCdevice *dev)
    {
        g_efx_ready = false;
        if(!dev || !alcIsExtensionPresent(dev, "ALC_EXT_EFX")) return;

        p_alGenEffects                 = (LPALGENEFFECTS)alGetProcAddress("alGenEffects");
        p_alDeleteEffects              = (LPALDELETEEFFECTS)alGetProcAddress("alDeleteEffects");
        p_alEffecti                    = (LPALEFFECTI)alGetProcAddress("alEffecti");
        p_alEffectf                    = (LPALEFFECTF)alGetProcAddress("alEffectf");
        p_alGenAuxiliaryEffectSlots    = (LPALGENAUXILIARYEFFECTSLOTS)alGetProcAddress("alGenAuxiliaryEffectSlots");
        p_alDeleteAuxiliaryEffectSlots = (LPALDELETEAUXILIARYEFFECTSLOTS)alGetProcAddress("alDeleteAuxiliaryEffectSlots");
        p_alAuxiliaryEffectSloti       = (LPALAUXILIARYEFFECTSLOTI)alGetProcAddress("alAuxiliaryEffectSloti");
        p_alAuxiliaryEffectSlotf       = (LPALAUXILIARYEFFECTSLOTF)alGetProcAddress("alAuxiliaryEffectSlotf");
        p_alGenFilters                 = (LPALGENFILTERS)alGetProcAddress("alGenFilters");
        p_alDeleteFilters              = (LPALDELETEFILTERS)alGetProcAddress("alDeleteFilters");
        p_alFilteri                    = (LPALFILTERI)alGetProcAddress("alFilteri");
        p_alFilterf                    = (LPALFILTERF)alGetProcAddress("alFilterf");

        if(!p_alGenEffects || !p_alDeleteEffects || !p_alEffecti || !p_alEffectf ||
           !p_alGenAuxiliaryEffectSlots || !p_alDeleteAuxiliaryEffectSlots ||
           !p_alAuxiliaryEffectSloti || !p_alAuxiliaryEffectSlotf ||
           !p_alGenFilters || !p_alDeleteFilters || !p_alFilteri || !p_alFilterf)
            return;

        alclearerr();
        p_alGenAuxiliaryEffectSlots(1, &g_reverb_slot);
        p_alGenEffects(1, &g_reverb_effect);
        if(alGetError() != AL_NO_ERROR || !g_reverb_slot || !g_reverb_effect) return;

        // Subtle urban concrete / indoor tactical tail (never washes out footsteps)
        p_alEffecti(g_reverb_effect, AL_EFFECT_TYPE, AL_EFFECT_EAXREVERB);
        if(alGetError() != AL_NO_ERROR)
        {
            p_alEffecti(g_reverb_effect, AL_EFFECT_TYPE, AL_EFFECT_REVERB);
        }
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_DENSITY, 0.85f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_DIFFUSION, 0.82f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_GAIN, 0.28f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_GAINHF, 0.72f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_DECAY_TIME, 0.72f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_DECAY_HFRATIO, 0.68f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_REFLECTIONS_GAIN, 0.34f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_REFLECTIONS_DELAY, 0.014f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_LATE_REVERB_GAIN, 0.42f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_LATE_REVERB_DELAY, 0.028f);
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_AIR_ABSORPTION_GAINHF, 0.992f);

        p_alAuxiliaryEffectSloti(g_reverb_slot, AL_EFFECTSLOT_EFFECT, ALint(g_reverb_effect));
        p_alAuxiliaryEffectSlotf(g_reverb_slot, AL_EFFECTSLOT_GAIN, audio_reverb ? audio_reverb_mix : 0.0f);

        static const float kGainHF[5] = { 0.16f, 0.30f, 0.48f, 0.72f, 1.00f };
        static const float kGain[5]   = { 0.76f, 0.88f, 0.96f, 1.00f, 1.00f };
        p_alGenFilters(5, g_lp_filters);
        for(int i = 0; i < 5; i++)
        {
            p_alFilteri(g_lp_filters[i], AL_FILTER_TYPE, AL_FILTER_LOWPASS);
            p_alFilterf(g_lp_filters[i], AL_LOWPASS_GAIN, kGain[i]);
            p_alFilterf(g_lp_filters[i], AL_LOWPASS_GAINHF, kGainHF[i]);
        }

        alclearerr();
        g_efx_ready = true;
        clientlogf("Audio EFX: enabled (EAXReverb + 5-stage LowPass)");
    }

    void shutdown_efx()
    {
        if(!g_efx_ready) return;
        if(p_alDeleteFilters) p_alDeleteFilters(5, g_lp_filters);
        if(p_alDeleteEffects && g_reverb_effect) p_alDeleteEffects(1, &g_reverb_effect);
        if(p_alDeleteAuxiliaryEffectSlots && g_reverb_slot) p_alDeleteAuxiliaryEffectSlots(1, &g_reverb_slot);
        memset(g_lp_filters, 0, sizeof(g_lp_filters));
        g_reverb_effect = 0;
        g_reverb_slot = 0;
        g_efx_ready = false;
    }

    float modern_pitch_jitter(int snd_id)
    {
        if(!modernaudio) return 1.0f;
        switch(snd_id)
        {
            case S_KNIFE: case S_PISTOL: case S_CARBINE: case S_SHOTGUN:
            case S_SUBGUN: case S_SNIPER: case S_ASSAULT:
                return 0.972f + float(rnd(56)) * 0.001f; // +/- 2.8% humanization
            case S_BULLETAIR1: case S_BULLETAIR2: case S_BULLETHIT:
            case S_FOOTSTEPS: case S_FOOTSTEPSCROUCH: case S_WATERFOOTSTEPS: case S_WATERFOOTSTEPSCROUCH:
            case S_PAIN1: case S_PAIN2: case S_PAIN3: case S_PAIN4: case S_PAIN5:
            case S_GRENADEBOUNCE1: case S_GRENADEBOUNCE2:
                return 0.945f + float(rnd(110)) * 0.001f; // +/- 5.5%
            default:
                return 1.0f;
        }
    }
}

void audiomgr_update_efx_mix()
{
    if(!g_efx_ready || !p_alAuxiliaryEffectSlotf || !g_reverb_slot) return;
    const float env_scale = (audio_dynreverb ? (0.45f + 0.65f * g_room_indoor) : 1.0f);
    p_alAuxiliaryEffectSlotf(g_reverb_slot, AL_EFFECTSLOT_GAIN, (modernaudio && audio_reverb) ? (audio_reverb_mix * env_scale) : 0.0f);
}

bool audiomgr_efx_active()
{
    return g_efx_ready;
}

float audiomgr_room_indoor() { return g_room_indoor; }
int   audiomgr_occluded_count() { return g_occluded_count; }
float audiomgr_ducking_gain()
{
    if(!modernaudio || !audio_ducking || g_duck_until_ms <= totalmillis) return 1.0f;
    const float remain = clamp(float(g_duck_until_ms - totalmillis) / 420.0f, 0.0f, 1.0f);
    return 1.0f - 0.45f * remain;
}

static void update_dynamic_reverb()
{
    if(!g_efx_ready || !p_alEffectf || !p_alAuxiliaryEffectSloti || !g_reverb_effect || !g_reverb_slot) return;
    if(!modernaudio || !audio_reverb || !audio_dynreverb || !camera1) return;
    if(g_last_reverb_probe_ms != 0 && totalmillis - g_last_reverb_probe_ms < 100) return;
    g_last_reverb_probe_ms = totalmillis;

    const int ix = int(camera1->o.x);
    const int iy = int(camera1->o.y);
    bool open_sky = true;
    float ceil_h = 28.0f;
    if(!OUTBORD(ix, iy))
    {
        sqr *s = S(ix, iy);
        open_sky = (s->ctex == DEFAULT_SKY);
        if(!open_sky) ceil_h = clamp(float(s->ceil) - camera1->o.z, 1.0f, 28.0f);
    }

    static const vec kDirs[4] = {
        vec(1.0f, 0.0f, 0.0f), vec(-1.0f, 0.0f, 0.0f),
        vec(0.0f, 1.0f, 0.0f), vec(0.0f, -1.0f, 0.0f)
    };
    const vec from = camera1->o;
    float sum_wall = 0.0f;
    for(int i = 0; i < 4; i++)
    {
        vec probe = from;
        probe.add(vec(kDirs[i]).mul(32.0f));
        intersectgeometry(from, probe);
        sum_wall += from.dist(probe);
    }
    const float avg_wall = sum_wall * 0.25f;

    const float horiz_closed = clamp(1.0f - (avg_wall - 4.0f) / 22.0f, 0.0f, 1.0f);
    const float ceil_closed  = open_sky ? 0.0f : clamp(1.0f - (ceil_h - 3.0f) / 18.0f, 0.25f, 1.0f);
    const float indoor_target = clamp(ceil_closed * 0.60f + horiz_closed * 0.40f, 0.0f, 1.0f);
    const float size_target   = clamp((avg_wall / 26.0f) * 0.60f + (ceil_h / 24.0f) * 0.40f, 0.0f, 1.0f);

    g_room_indoor += (indoor_target - g_room_indoor) * 0.25f;
    g_room_size   += (size_target - g_room_size) * 0.25f;

    if(g_last_applied_indoor < 0.0f || fabsf(g_room_indoor - g_last_applied_indoor) > 0.025f)
    {
        g_last_applied_indoor = g_room_indoor;
        const float decay_time = 0.42f + g_room_indoor * (0.45f + 0.50f * g_room_size);
        const float refl_gain  = 0.16f + g_room_indoor * 0.30f;
        const float late_gain  = 0.18f + g_room_indoor * 0.40f;
        const float gain_hf    = 0.56f + g_room_indoor * 0.24f;
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_DECAY_TIME, clamp(decay_time, 0.35f, 1.50f));
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_REFLECTIONS_GAIN, clamp(refl_gain, 0.05f, 0.65f));
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_LATE_REVERB_GAIN, clamp(late_gain, 0.05f, 0.75f));
        p_alEffectf(g_reverb_effect, AL_EAXREVERB_GAINHF, clamp(gain_hf, 0.35f, 0.90f));
        p_alAuxiliaryEffectSloti(g_reverb_slot, AL_EFFECTSLOT_EFFECT, ALint(g_reverb_effect));
        audiomgr_update_efx_mix();
    }
}

void audiomgr_clear_efx_source(ALuint src_id)
{
    if(!g_efx_ready || !src_id) return;
    alSourcei(src_id, AL_DIRECT_FILTER, AL_FILTER_NULL);
    alSource3i(src_id, AL_AUXILIARY_SEND_FILTER, AL_EFFECTSLOT_NULL, 0, AL_FILTER_NULL);
}

void audiomgr_apply_efx_source(ALuint src_id, int sound_flags, bool is_ui_or_hit, float dist, float occlusion)
{
    if(!g_efx_ready || !src_id) return;

    int lp_lvl = 4;
    if(modernaudio && audio_muffle && !is_ui_or_hit)
    {
        lp_lvl = g_global_muffle_level;
        // Distance atmospheric air-absorption for distant gunfire/explosions
        if(dist > 45.0f) lp_lvl = min(lp_lvl, 1);
        else if(dist > 26.0f) lp_lvl = min(lp_lvl, 2);
        else if(dist > 14.0f) lp_lvl = min(lp_lvl, 3);
    }

    if(modernaudio && audio_occlusion && !is_ui_or_hit && occlusion > 0.05f)
    {
        const int occ_drop = int(occlusion * 3.0f + 0.5f);
        lp_lvl = max(0, lp_lvl - occ_drop);
    }

    alSourcei(src_id, AL_DIRECT_FILTER, g_lp_filters[clamp(lp_lvl, 0, 4)]);

    const bool want_rev = modernaudio && audio_reverb && !is_ui_or_hit &&
                          (sound_flags & ((1 << SC_WEAPON) | (1 << SC_BULLET) | (1 << SC_MOVEMENT) | (1 << SC_PAIN) | (1 << SC_VOICECOM))) != 0;
    alSource3i(src_id, AL_AUXILIARY_SEND_FILTER, want_rev ? ALint(g_reverb_slot) : AL_EFFECTSLOT_NULL, 0, AL_FILTER_NULL);
}

int audiomgr_sound_flags(const soundconfig *cfg)
{
    if(!cfg || gamesounds.empty()) return (1 << SC_WEAPON);
    const ptrdiff_t idx = cfg - gamesounds.getbuf();
    if(idx >= 0 && idx < min(int(S_NULL), gamesounds.length()))
        return soundcfg[idx].flags;
    if(idx == g_snd_modern_hit || idx == g_snd_modern_headshot || idx == g_snd_modern_armor_break)
        return (1 << SC_OTHER);
    if(idx == g_snd_modern_slide)
        return (1 << SC_MOVEMENT);
    return (1 << SC_WEAPON);
}

bool audiomgr_is_ui_or_hit(const soundconfig *cfg, bool nodistance)
{
    if(!cfg || !nodistance || gamesounds.empty()) return false;
    const ptrdiff_t idx = cfg - gamesounds.getbuf();
    if(idx == S_UNDERWATER || idx == S_TINNITUS || idx == S_HEARTBEAT) return false;
    if(idx == g_snd_modern_hit || idx == g_snd_modern_headshot || idx == g_snd_modern_armor_break) return true;
    const int flags = audiomgr_sound_flags(cfg);
    return (flags & ((1 << SC_OTHER) | (1 << SC_BULLET))) != 0;
}

#define DEBUGCOND (audiodebug==1)

VARF(audio, 0, 1, 1, initwarning("sound configuration", INIT_RESET, CHANGE_SOUND));
VARP(audiodebug, 0, 0, 1);
char *musicdonecmd = NULL;

VARFP(musicvol, 0, 128, 255, audiomgr.setmusicvol(musicvol));

// audio manager

audiomanager::audiomanager()
{
    nosound = true;
    currentpitch = 1.0f;
    device = NULL;
    context = NULL;
}

VARFP(hrtf, 0, 1, 1, audiomgr.applyhrtf());

static bool g_hrtf_enabled = false;
static string g_hrtf_specifier = "n/a";

static void query_hrtf_state(ALCdevice *dev)
{
    g_hrtf_enabled = false;
    copystring(g_hrtf_specifier, "unsupported");
    if(!dev || !alcIsExtensionPresent(dev, "ALC_SOFT_HRTF")) return;
    ALCint state = 0;
    alcGetIntegerv(dev, ALC_HRTF_STATUS_SOFT, 1, &state);
    g_hrtf_enabled = (state == ALC_HRTF_ENABLED_SOFT || state == ALC_HRTF_HEADPHONES_DETECTED_SOFT);
    const ALCchar *spec = alcGetString(dev, ALC_HRTF_SPECIFIER_SOFT);
    copystring(g_hrtf_specifier, spec && spec[0] ? spec : (g_hrtf_enabled ? "enabled" : "disabled"));
}

void audiomanager::applyhrtf()
{
    if(nosound || !device || !alcIsExtensionPresent(device, "ALC_SOFT_HRTF")) return;
    LPALCRESETDEVICESOFT resetDevice = (LPALCRESETDEVICESOFT)alcGetProcAddress(device, "alcResetDeviceSOFT");
    if(!resetDevice) return;
    ALCint attrs[] = { ALC_HRTF_SOFT, hrtf ? ALC_TRUE : ALC_FALSE, 0 };
    resetDevice(device, attrs);
    query_hrtf_state(device);
    conoutf("Audio HRTF: %s (%s)", g_hrtf_enabled ? "enabled" : "disabled", g_hrtf_specifier);
}

bool audiomanager::hrtfactive() const { return g_hrtf_enabled; }
const char *audiomanager::hrtfspecifier() const { return g_hrtf_specifier; }

void audiomanager::initsound()
{
    if(!audio)
    {
        conoutf("audio is disabled");
        return;
    }

    nosound = true;
    device = NULL;
    context = NULL;

    // list available devices
    if(alcIsExtensionPresent(NULL, "ALC_ENUMERATION_EXT"))
    {
        const ALCchar *devices = alcGetString(NULL, ALC_DEVICE_SPECIFIER);
        if(devices)
        {
            string d;
            copystring(d, "Audio devices: ");

            // null separated device string
            for(const ALchar *c = devices; *c; c += strlen(c)+1)
            {
                if(c!=devices) concatstring(d, ", ");
                concatstring(d, c);
            }
            conoutf("%s", d);
        }
    }

    // open device
    const char *devicename = getalias("openaldevice");
    device = alcOpenDevice(devicename && devicename[0] ? devicename : NULL);

    if(device)
    {
        const bool has_hrtf = alcIsExtensionPresent(device, "ALC_SOFT_HRTF") != ALC_FALSE;
        ALCint attrs[] = { ALC_HRTF_SOFT, hrtf ? ALC_TRUE : ALC_FALSE, 0 };
        context = alcCreateContext(device, has_hrtf ? attrs : NULL);
        if(context)
        {
            alcMakeContextCurrent(context);

            alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);

            // backend infos
            conoutf("Sound: %s / %s (%s)", alcGetString(device, ALC_DEVICE_SPECIFIER), alGetString(AL_RENDERER), alGetString(AL_VENDOR));
            conoutf("Driver: %s", alGetString(AL_VERSION));
            query_hrtf_state(device);
            conoutf("Audio HRTF: %s (%s)", g_hrtf_enabled ? "enabled" : "disabled", g_hrtf_specifier);

            // allocate OpenAL resources (expanded pool prevents voice starvation in firefights)
            sourcescheduler::instance().init(max(64, soundchannels));
            init_efx(device);

            // let the stream get the first source from the scheduler
            gamemusic = new oggstream();
            if(!gamemusic->valid) DELETEP(gamemusic);
            setmusicvol(musicvol);

            nosound = false;
        }
    }

    if(nosound)
    {
        ALERR;
        if(context) { alcDestroyContext(context); context = NULL; }
        if(device) { alcCloseDevice(device); device = NULL; }
        conoutf("sound initialization failed!");
    }
}

void audiomanager::music(char *name, int millis, char *cmd)
{
    if(nosound) return;
    stopsound();
    if(musicvol && *name)
    {
        if(cmd[0]) musicdonecmd = newstring(cmd);

        if(gamemusic->open(name))
        {
            // fade
            if(millis > 0)
            {
                const int fadetime = 1000;
                gamemusic->fadein(lastmillis, fadetime);
                gamemusic->fadeout(lastmillis+millis, fadetime);
            }

            // play
            bool loop = cmd && cmd[0];
            if(!gamemusic->playback(loop))
            {
                conoutf("could not play music: %s", name);
                return;
            }
            setmusicvol(musicvol);
        }
        else conoutf("could not open music: %s", name);
    }
}

void audiomanager::musicpreload(int id)
{
    if(nosound) return;
    stopsound();
    if(musicvol && (id>=M_FLAGGRAB && id<=M_LASTMINUTE2) && musics.inrange(id))
    {
        char *name = musics[id];
        conoutf("preloading music #%d : %s", id, name);
        if(gamemusic->open(name))
        {
            /*defformatstring(whendone)("musicvol %d", musicvol);
            musicdonecmd = newstring(whendone);
            conoutf("when done: %s", musicdonecmd);*/
            const int preloadfadetime = 3;
            gamemusic->fadein(lastmillis, preloadfadetime);
            gamemusic->fadeout(lastmillis+2*preloadfadetime, preloadfadetime);
            if(!gamemusic->playback(false))
            {
                conoutf("could not play music: %s", name);
                return;
            }
            setmusicvol(1); // not 0 !
        }
        else conoutf("could not open music: %s", name);
    }
    else setmusicvol(musicvol); // call "musicpreload -1" to ensure musicdonecmd runs - but it should w/o that
}

void audiomanager::musicsuggest(int id, int millis, bool rndofs) // play bg music if nothing else is playing
{
    if(nosound || !gamemusic) return;
    if(gamemusic->playing()) return;
    if(!musicvol) return;
    if(!musics.inrange(id))
    {
        conoutf("\f3music %d not registered", id);
        return;
    }
    char *name = musics[id];
    if(gamemusic->open(name))
    {
        gamemusic->fadein(lastmillis, 1000);
        gamemusic->fadeout(millis ? lastmillis+millis : 0, 1000);
        if(rndofs) gamemusic->seek(millis ? (double)rnd(millis)/2.0f : (double)lastmillis);
        if(!gamemusic->playback(rndofs)) conoutf("could not play music: %s", name);
    }
    else conoutf("could not open music: %s", name);
}

void audiomanager::musicfadeout(int id)
{
    if(nosound || !gamemusic) return;
    if(!gamemusic->playing() || !musics.inrange(id)) return;
    if(!strcmp(musics[id], gamemusic->name)) gamemusic->fadeout(lastmillis+1000, 1000);
}

void audiomanager::setmusicvol(int musicvol)
{
    if(gamemusic) gamemusic->setvolume(musicvol > 0 ? musicvol/255.0f : 0);
}

void reloadmapsoundconfig();

void audiomanager::setlistenervol(int vol)
{
    static int oldvol = 0;
    if(!nosound)
    {
        alListenerf(AL_GAIN, vol/255.0f);
        if(vol && !oldvol && !mapsounds.length()) reloadmapsoundconfig();
    }
    oldvol = vol;
}

void audiomanager::registermusic(char *name)
{
    if(nosound||!musicvol) return;
    if(!name || !name[0]) return;
    musics.add(newstring(name));
}

int audiomanager::findsound(const char *name, int vol, vector<soundconfig> &sounds)
{
    loopv(sounds)
    {
        if(!strcmp(sounds[i].buf->name, name) && (!vol || sounds[i].vol==vol)) return i;
    }
    return -1;
}

int audiomanager::addsound(const char *name, int vol, int maxuses, bool loop, vector<soundconfig> &sounds, bool load, int audibleradius)
{
    if(nosound) return -1;

    // check if the sound was already registered
    int index = findsound(name, vol, sounds);
    if(index > -1) return index;

    sbuffer *b = bufferpool.find(name);
    if(!b)
    {
        conoutf("\f3failed to allocate sample %s", name);
        return -1;
    }

    if(load && !b->load()) conoutf("\f3failed to load sample %s", name);

    soundconfig s(b, vol, maxuses, loop, audibleradius);
    sounds.add(s);
    return sounds.length()-1;
}

bool audiomanager::preloadmapsound(entity &e, bool trydl)
{
    if(e.type!=SOUND || !mapsounds.inrange(e.attr1)) return false;
    sbuffer *buf = mapsounds[e.attr1].buf;
    if(!buf->load(trydl) && !trydl) { conoutf("\f3failed to load sample %s", buf->name); return false; }
    return true;
}

bool audiomanager::preloadmapsounds(bool trydl)
{
    int missing = 0;
    loopv(ents)
    {
        entity &e = ents[i];
        if(e.type == SOUND && !preloadmapsound(e, trydl)) missing++;
    }
    return !missing;
}

void audiomanager::applymapsoundchanges() // during map editing, drop all mapsounds so they can be re-added
{
    loopv(locations)
    {
        location *l = locations[i];
        if(l && l->ref && l->ref->type==worldobjreference::WR_ENTITY) l->drop();
    }
}

void audiomanager::setchannels(int num)
{
    if(!nosound) sourcescheduler::instance().init(num);
};



// called at game exit
void audiomanager::soundcleanup()
{
    if(nosound) return;

    // destroy consuming code
    stopsound();
    DELETEP(gamemusic);
    mapsounds.shrink(0);
    locations.deletecontents();
    gamesounds.shrink(0);

    // kill scheduler
    sourcescheduler::instance().reset();
    shutdown_efx();

    bufferpool.clear();
    musics.deletearrays();

    // shutdown openal
    alcMakeContextCurrent(NULL);
    if(context) { alcDestroyContext(context); context = NULL; }
    if(device) { alcCloseDevice(device); device = NULL; }
    nosound = true;
}

// clear world-related sounds, called on mapchange
void audiomanager::clearworldsounds(bool fullclean)
{
    stopsound();
    if(fullclean) mapsounds.shrink(0);
    locations.deleteworldobjsounds();
}

void audiomanager::mapsoundreset()
{
    mapsounds.shrink(0);
    locations.deleteworldobjsounds();
}

VARP(footsteps, 0, 1, 1);
VARP(localfootsteps, 0, 1, 1);

void audiomanager::updateplayerfootsteps(playerent *p)
{
    if(!p || ispaused) return;

    const int footstepradius = 20;

    // find existing footstep sounds
    physentreference ref(p);
    location *locs[] =
    {
        locations.find(S_FOOTSTEPS, &ref, gamesounds),
        locations.find(S_FOOTSTEPSCROUCH, &ref, gamesounds),
        locations.find(S_WATERFOOTSTEPS, &ref, gamesounds),
        locations.find(S_WATERFOOTSTEPSCROUCH, &ref, gamesounds)
    };

    if(intermission)
    {
        loopi(sizeof(locs)/sizeof(locs[0]))
        {
            location *l = locs[i];
            if(!l) continue;
            l->drop();
        }
        return;
    }

    bool local = (p == camera1);
    bool inrange = footsteps && (local || (camera1->o.dist(p->o) < footstepradius));

    if(!footsteps || (local && !localfootsteps) || !inrange || p->state != CS_ALIVE || lastmillis-p->lastpain < 300 || (!p->onfloor && p->timeinair>50) || (!p->move && !p->strafe) || p->inwater)
    {
        const int minplaytime = 200;
        loopi(sizeof(locs)/sizeof(locs[0]))
        {
            location *l = locs[i];
            if(!l) continue;
            if(l->playmillis+minplaytime>totalmillis) continue; // tolerate short interruptions by enforcing a minimal playtime
            l->drop();
        }
    }
    else
    {
        // play footsteps

        float grounddist = 0;
        if(!((int(p->o.x) | int(p->o.y)) & ~(ssize - 1))) grounddist = waterlevel - S((int)p->o.x, (int)p->o.y)->floor;
        bool water = p->o.z - p->eyeheight+0.25f < waterlevel;
        if(water && grounddist > p->eyeheight) return; // don't play step sound when jumping into water

        int stepsound;
        if(p->crouching) stepsound = water ? S_WATERFOOTSTEPSCROUCH : S_FOOTSTEPSCROUCH; // crouch
        else stepsound = water ? S_WATERFOOTSTEPS : S_FOOTSTEPS; // normal

        // proc existing sounds
        location *active_loc = NULL;
        bool isplaying = false;
        loopi(sizeof(locs)/sizeof(locs[0]))
        {
            location *l = locs[i];
            if(!l) continue;
            if(i+S_FOOTSTEPS==stepsound) { isplaying = true; active_loc = l; } // already playing
            else l->drop(); // different footstep sound, drop it
        }

        float surf_pitch = 1.0f;
        if(modernaudio && audio_surface && !water && !OUTBORD((int)p->o.x, (int)p->o.y))
        {
            extern const char *gettextureslot(int i);
            const char *texslot = gettextureslot(S((int)p->o.x, (int)p->o.y)->ftex);
            if(texslot)
            {
                if(str_contains_ci(texslot, "metal") || str_contains_ci(texslot, "steel") ||
                   str_contains_ci(texslot, "grate") || str_contains_ci(texslot, "iron") ||
                   str_contains_ci(texslot, "pipe"))
                    surf_pitch = 1.18f;
                else if(str_contains_ci(texslot, "wood") || str_contains_ci(texslot, "plank") ||
                        str_contains_ci(texslot, "crate") || str_contains_ci(texslot, "door"))
                    surf_pitch = 0.88f;
                else if(str_contains_ci(texslot, "sand") || str_contains_ci(texslot, "dirt") ||
                        str_contains_ci(texslot, "grass") || str_contains_ci(texslot, "mud") ||
                        str_contains_ci(texslot, "snow") || str_contains_ci(texslot, "gravel"))
                    surf_pitch = 0.80f;
            }
        }
        if(modernaudio && p == player1 && gunplay_is_sprinting() && !p->crouching)
            surf_pitch *= 1.12f;

        static float last_local_pitch = 1.0f;
        if(!isplaying)
        {
            // play
            float rndoffset = float(rnd(500))/500.0f;
            active_loc = _playsound(stepsound, ref, local ? SP_HIGH : SP_LOW, rndoffset);
            if(active_loc && !active_loc->stale && surf_pitch != 1.0f)
                active_loc->pitch(currentpitch * surf_pitch);
            if(local) last_local_pitch = surf_pitch;
        }
        else if(local && active_loc && !active_loc->stale && modernaudio)
        {
            if(fabsf(last_local_pitch - surf_pitch) > 0.02f)
            {
                active_loc->pitch(currentpitch * surf_pitch);
                last_local_pitch = surf_pitch;
            }
        }
    }
}

// manage looping sounds
location *audiomanager::updateloopsound(int sound, bool active, float vol)
{
    location *l = locations.find(sound, NULL, gamesounds);
    if(!l && active) l = _playsound(sound, camerareference(), SP_HIGH, 0.0f, true);
    else if(l && !active) l->drop();
    if(l && !l->stale && vol != 1.0f) l->setvolume(vol);
    return l;
}

VARP(mapsoundrefresh, 0, 10, 1000);

void audiomanager::mutesound(int n, int off)
{
    bool mute = (off == 0);
    if(!gamesounds.inrange(n))
    {
        conoutf("\f3could not %s sound #%d", mute ? "silence" : "unmute", n);
        return;
    }
    gamesounds[n].muted = mute;
}

void audiomanager::unmuteallsounds()
{
    loopv(gamesounds) gamesounds[i].muted = false;
}

int audiomanager::soundmuted(int n)
{
    return gamesounds.inrange(n) && !gamesounds[n].muted ? 0 : 1;
}

void audiomanager::writesoundconfig(stream *f)
{
    bool wrotesound = false;
    loopv(gamesounds)
    {
        if(gamesounds[i].muted)
        {
            if(!wrotesound)
            {
                f->printf("// sound settings\n\n");
                wrotesound = true;
            }
            f->printf("mutesound %d\n", i);
        }
    }
}

void voicecom(char *sound, char *text)
{
    if(!sound || !sound[0]) return;
    if(!text || !text[0]) return;
    static int last = 0;
    if(!last || lastmillis-last > 2000)
    {
        defformatstring(soundpath)("voicecom/%s", sound);
        int s = audiomgr.findsound(soundpath, 0, gamesounds);
        if(!gamesound_isvoicecom(s)) return;
        bool playvc = true;
        if(gamesound_ispublicvoicecom(s)||(!m_teammode&&gamesound_ispublicwhenffa(s))) // public 
        {
            addmsg(SV_VOICECOM, "ri", s);
            toserver(text);
        }
        else // team
        {
            if(gamesound_isflagvoicecom(s)?m_flags_:true)
            {
                addmsg(SV_VOICECOMTEAM, "ri", s);
                defformatstring(teamtext)("%c%s", '%', text);
                toserver(teamtext);
            }
            else
            {
                playvc = false;
            }
        }
        if(voicecomsounds > 0 && playvc) audiomgr.playsound(s, SP_HIGH);
        last = lastmillis;
    }
}

COMMAND(voicecom, "ss");

void soundtest()
{
    loopi(S_NULL) audiomgr.playsound(i, rnd(SP_HIGH+1));
}

COMMAND(soundtest, "");

// sound configuration

soundconfig::soundconfig(sbuffer *b, int vol, int maxuses, bool loop, int audibleradius)
{
    buf = b;
    this->vol = vol > 0 ? vol : 100;
    this->maxuses = maxuses;
    this->loop = loop;
    this->audibleradius = audibleradius;
    this->model = audibleradius > 0 ? DM_LINEAR : DM_DEFAULT; // use linear model when radius is configured
    uses = 0;
    muted = false;
}

void soundconfig::onattach()
{
    uses++;
}

void soundconfig::ondetach()
{
    uses--;
}

vector<soundconfig> gamesounds, mapsounds;

void audiomanager::detachsounds(playerent *owner)
{
    if(nosound) return;
    // make all dependent locations static
    locations.replaceworldobjreference(physentreference(owner), staticreference(owner->o));
}


VARP(maxsoundsatonce, 0, 32, 100);

location *audiomanager::_playsound(int n, const worldobjreference &r, int priority, float offset, bool loop)
{
    if(nosound || !soundvol) return NULL;
    if(soundmuted(n)) return NULL;
    DEBUGVAR(n);
    DEBUGVAR(priority);

    if(r.type!=worldobjreference::WR_ENTITY)
    {
        // avoid bursts of sounds with heavy packetloss and in sp
        static int soundsatonce = 0, lastsoundmillis = 0;
        if(totalmillis==lastsoundmillis) soundsatonce++; else soundsatonce = 1;
        lastsoundmillis = totalmillis;
        if(maxsoundsatonce && soundsatonce>maxsoundsatonce)
        {
            DEBUGVAR(soundsatonce);
            return NULL;
        }
    }

    if(n == S_FEXPLODE && camera1 && camera1->o.dist(r.currentposition()) < 36.0f)
    {
        g_duck_until_ms = totalmillis + 420;
    }

    int actual_snd = n;
    if(modernaudio)
    {
        if(n == S_HITSOUND && g_snd_modern_hit >= 0) actual_snd = g_snd_modern_hit;
        else if(n == S_HEADSHOT && g_snd_modern_headshot >= 0) actual_snd = g_snd_modern_headshot;
    }

    location *loc = new location(actual_snd, r, priority);
    locations.add(loc);
    if(!loc->stale)
    {
        if(offset>0) loc->offset(offset);
        float p = currentpitch;
        if(p == 1.0f) p *= modern_pitch_jitter(n);
        if(p != 1.0f) loc->pitch(p);
        loc->play(loop);
    }

    extern int modernbots;
    if(modernbots && bots.length() > 0 && r.type != worldobjreference::WR_CAMERA)
    {
        const bool is_gunfire = (n >= S_KNIFE && n <= S_ASSAULT);
        const bool is_expl    = (n == S_FEXPLODE || n == S_GRENADEBOUNCE1 || n == S_GRENADEBOUNCE2);
        const bool is_step    = (n == S_FOOTSTEPS || n == S_WATERFOOTSTEPS);
        static int last_step_alert_ms = 0;
        if(is_gunfire || is_expl || (is_step && totalmillis - last_step_alert_ms >= 140))
        {
            if(is_step) last_step_alert_ms = totalmillis;
            vec spos = r.currentposition();
            BotManager.LetBotsHear(n, &spos);
        }
    }

    return loc;
}

void audiomanager::playsound(int n, int priority) { _playsound(n, camerareference(), priority); }
void audiomanager::playsound(int n, physent *p, int priority) { if(p) _playsound(n, physentreference(p), priority); }
void audiomanager::playsound(int n, entity *e, int priority) { if(e) _playsound(n, entityreference(e), priority); }
void audiomanager::playsound(int n, const vec *v, int priority) { if(v) _playsound(n, staticreference(*v), priority); }

void audiomanager::playsoundname(char *s, const vec *loc, int vol)
{
    if(nosound || !s || !s[0]) return;

    if(vol <= 0) vol = 100;
    int id = findsound(s, vol, gamesounds);
    if(id < 0) id = addsound(s, vol, 0, false, gamesounds, true, 0);
    if(id < 0) return;
    if(loc) playsound(id, loc, SP_NORMAL);
    else playsound(id, SP_NORMAL);
}

void audiomanager::playsoundc(int n, physent *p, int priority)
{
    if(p && p!=player1) playsound(n, p, priority);
    else
    {
        addmsg(SV_SOUND, "i", n);
        playsound(n, priority);
    }
}

void audiomanager::stopsound()
{
    if(nosound) return;
    DELETEA(musicdonecmd);
    if(gamemusic) gamemusic->reset();
}

VARP(heartbeat, 0, 38, 99);

// main audio update routine

void audiomanager::updateaudio()
{
    if(nosound) return;

    alcSuspendContext(context); // don't process sounds while we mess around

    bool alive = player1->state==CS_ALIVE;
    bool firstperson = camera1==player1 || (player1->isspectating() && player1->spectatemode==SM_DEATHCAM);

    // footsteps
    updateplayerfootsteps(player1);
    loopv(players)
    {
        playerent *p = players[i];
        if(!p) continue;
        updateplayerfootsteps(p);
    }

    // water
    bool underwater = /*alive &&*/ firstperson && waterlevel > player1->o.z + player1->aboveeye;
    updateloopsound(S_UNDERWATER, underwater);

    // tinnitus
    bool tinnitus = alive && firstperson && player1->eardamagemillis>0 && lastmillis<=player1->eardamagemillis;
    location *tinnitusloc = updateloopsound(S_TINNITUS, tinnitus);

    // heartbeat & dynamic EFX suppression muffle
    bool heartbeatsound = heartbeat && alive && firstperson && !m_osok && player1->health <= heartbeat;
    updateloopsound(S_HEARTBEAT, heartbeatsound);

    if(underwater || tinnitus) g_global_muffle_level = 0;
    else if(alive && firstperson && !m_osok && player1->health <= 28) g_global_muffle_level = 1;
    else if(alive && firstperson && !m_osok && player1->health <= 48) g_global_muffle_level = 2;
    else if(alive && firstperson && lastmillis - player1->lastpain < 180) g_global_muffle_level = 3;
    else g_global_muffle_level = 4;

    // pitch fx
    const float lowpitch = 0.65f;
    bool pitchfx = underwater || tinnitus;
    if(pitchfx && currentpitch!=lowpitch)
    {
        currentpitch = lowpitch;
        locations.forcepitch(currentpitch);
    }
    else if(!pitchfx && currentpitch==lowpitch)
    {
        currentpitch = 1.0f;
        locations.forcepitch(currentpitch);
    }
    if(tinnitus && tinnitusloc && !tinnitusloc->stale)
        tinnitusloc->pitch(1.9f); // super high pitched tinnitus

    // update map sounds
    static int lastmapsound = 0;
    if(!lastmapsound || totalmillis-lastmapsound>mapsoundrefresh || !mapsoundrefresh)
    {
        loopv(ents)
        {
            entity &e = ents[i];
            vec o(e.x, e.y, e.z);
            if(e.type!=SOUND) continue;

            int sound = e.attr1;
            int radius = e.attr2;
            bool hearable = (radius==0 || camera1->o.dist(o)<radius);
            entityreference entref(&e);

            // search existing sound loc
            location *loc = locations.find(sound, &entref, mapsounds);

            if(hearable && !loc) // play
            {
                _playsound(sound, entref, SP_LOW, 0.0f, true);
            }
            else if(!hearable && loc) // stop
            {
                loc->drop();
            }
        }
        lastmapsound = totalmillis;
    }

    // update dynamic indoor/outdoor EFX reverb
    update_dynamic_reverb();

    // update all sound locations & count occluded active sources
    locations.updatelocations();
    int occl_cnt = 0;
    loopv(locations)
    {
        if(locations[i] && !locations[i]->stale && locations[i]->occlusion > 0.25f) occl_cnt++;
    }
    g_occluded_count = occl_cnt;

    // update background music
    if(gamemusic)
    {
        if(!gamemusic->update())
        {
            // music ended, exec command
            if(musicdonecmd)
            {
                char *cmd = musicdonecmd;
                musicdonecmd = NULL;
                setcontext("hook", "musicdonecmd");
                execute(cmd);
                resetcontext();
                delete[] cmd;
            }
        }
    }

    // 3D listener with orthonormal right-handed OpenAL basis (world Y negated to preserve both L/R and Up/Down HRTF)
    const float cy = cosf(RAD * (camera1->yaw - 90.0f));
    const float sy = sinf(RAD * (camera1->yaw - 90.0f));
    const float cp = cosf(RAD * camera1->pitch);
    const float sp = sinf(RAD * camera1->pitch);
    ALfloat orient[6] = {
         cy * cp, -sy * cp, sp,
        -cy * sp,  sy * sp, cp
    };
    alListenerfv(AL_ORIENTATION, orient);
    alListener3f(AL_POSITION, camera1->o.x, -camera1->o.y, camera1->o.z);
    alListener3f(AL_VELOCITY,
                 clamp(camera1->vel.x, -40.0f, 40.0f),
                 -clamp(camera1->vel.y, -40.0f, 40.0f),
                 clamp(camera1->vel.z, -40.0f, 40.0f));

    alcProcessContext(context);
}

// binding of sounds to the 3D world

// camera

camerareference::camerareference() : worldobjreference(WR_CAMERA) {}

worldobjreference *camerareference::clone() const
{
    return new camerareference(*this);
}

const vec &camerareference::currentposition() const
{
    return camera1->o;
}

bool camerareference::nodistance()
{
    return true;
}

bool camerareference::operator==(const worldobjreference &other)
{
    return type==other.type;
}

// physent

physentreference::physentreference(physent *ref) : worldobjreference(WR_PHYSENT)
{
    ASSERT(ref);
    phys = ref;
}

worldobjreference *physentreference::clone() const
{
    return new physentreference(*this);
}

const vec &physentreference::currentposition() const
{
    return phys->o;
}

bool physentreference::nodistance()
{
    return phys==camera1;
}

bool physentreference::operator==(const worldobjreference &other)
{
    return type==other.type && phys==((physentreference &)other).phys;
}

// entity

entityreference::entityreference(entity *ref) : worldobjreference(WR_ENTITY)
{
    ASSERT(ref);
    ent = ref;
}

worldobjreference *entityreference::clone() const
{
    return new entityreference(*this);
}
const vec &entityreference::currentposition() const
{
    static vec tmp;
    tmp = vec(ent->x, ent->y, ent->z);
    return tmp;
}
bool entityreference::nodistance() { return ent->attr3>0; }
bool entityreference::operator==(const worldobjreference &other) { return type==other.type && ent==((entityreference &)other).ent; }

// static

staticreference::staticreference(const vec &ref) : worldobjreference(WR_STATICPOS)
{
    pos = ref;
}

worldobjreference *staticreference::clone() const
{
    return new staticreference(*this);
}

const vec &staticreference::currentposition() const
{
    return pos;
}

bool staticreference::nodistance()
{
    return false;
}

bool staticreference::operator==(const worldobjreference &other)
{
    return type==other.type && pos==((staticreference &)other).pos;
}

// instance

audiomanager audiomgr;

const char *soundprioritynames[] = {"LOW", "NORMAL", "HIGH", "HIGHEST", ""}; // keep in sync with enum { SP_LOW = 0, SP_NORMAL, SP_HIGH, SP_HIGHEST }

COMMANDF(sound, "is", (int *n, char *priorityname)
{
    int priority = getlistindex(priorityname, soundprioritynames, true, SP_NORMAL);
    audiomgr.playsound(*n, priority);
});

COMMANDF(applymapsoundchanges, "", (){
    if(m_coop || !multiplayer("applymapsoundchanges")) audiomgr.applymapsoundchanges();
});

COMMANDF(unmuteallsounds, "", () {
    audiomgr.unmuteallsounds();
});

COMMANDF(mutesound, "ii", (int *n, int *off)
{
    audiomgr.mutesound(*n, *off);
});

COMMANDF(soundmuted, "i", (int *n)
{
    intret(audiomgr.soundmuted(*n));
});

VAR(mapsoundchanged, 0, 0, 1);

COMMANDF(mapsoundreset, "", ()
{
    audiomgr.mapsoundreset();
    mapconfigdata.mapsoundlines.shrink(0);
    mapsoundchanged = 1;
    flagmapconfigchange();
});

VARF(soundchannels, 4, 128, 1024, audiomgr.setchannels(soundchannels));

VARFP(soundvol, 0, 128, 255, audiomgr.setlistenervol(soundvol));

COMMANDF(registersound, "siii", (char *name, int *vol, int *loop, int *audibleradius)
{
    intret(audiomgr.addsound(name, *vol, -1, *loop != 0, gamesounds, true, *audibleradius));
});

void registerdefaultsounds()
{
    loopi(S_NULL)
    {
        ASSERT(soundcfg[i].key == i);
        audiomgr.addsound(soundcfg[i].name, soundcfg[i].vol, -1, soundcfg[i].loop != 0, gamesounds, true, soundcfg[i].audibleradius);
    }
    // Non-protocol modern tactical audio cues
    g_snd_modern_hit          = audiomgr.addsound("modern/hitmarker", 92, -1, false, gamesounds, true, 0);
    g_snd_modern_headshot     = audiomgr.addsound("modern/headshot", 100, -1, false, gamesounds, true, 0);
    g_snd_modern_slide        = audiomgr.addsound("modern/slide", 68, -1, false, gamesounds, true, 16);
    g_snd_modern_armor_break  = audiomgr.addsound("modern/armor_break", 86, -1, false, gamesounds, true, 0);
    g_snd_modern_dryfire      = audiomgr.addsound("modern/dryfire", 78, -1, false, gamesounds, true, 0);
    g_snd_modern_reload_click = audiomgr.addsound("modern/reload_click", 70, -1, false, gamesounds, true, 0);
}

void audiomgr_play_modern_hit(bool headshot, bool kill)
{
    if(modernaudio && g_snd_modern_hit >= 0)
    {
        location *loc = audiomgr._playsound(g_snd_modern_hit, camerareference(), SP_HIGHEST);
        if(loc && !loc->stale)
        {
            if(kill) loc->pitch(1.12f);
            else if(headshot) loc->pitch(1.06f);
        }
        if(headshot && g_snd_modern_headshot >= 0)
            audiomgr._playsound(g_snd_modern_headshot, camerareference(), SP_HIGHEST);
    }
    else
    {
        audiomgr.playsound(S_HITSOUND, SP_HIGHEST);
        if(headshot) audiomgr.playsound(S_HEADSHOT, SP_HIGH);
    }
}

void audiomgr_play_modern_slide()
{
    if(modernaudio && g_snd_modern_slide >= 0)
        audiomgr._playsound(g_snd_modern_slide, camerareference(), SP_HIGH);
    else
        audiomgr.playsound(S_CROUCH, SP_NORMAL);
}

void audiomgr_play_modern_armor_break()
{
    if(modernaudio && g_snd_modern_armor_break >= 0)
        audiomgr._playsound(g_snd_modern_armor_break, camerareference(), SP_HIGHEST);
}

void audiomgr_play_modern_dryfire()
{
    if(modernaudio && g_snd_modern_dryfire >= 0)
        audiomgr._playsound(g_snd_modern_dryfire, camerareference(), SP_HIGH);
    else
        audiomgr.playsound(S_NOAMMO, player1, SP_HIGH);
}

void audiomgr_play_modern_reload_click()
{
    if(modernaudio && g_snd_modern_reload_click >= 0)
        audiomgr._playsound(g_snd_modern_reload_click, camerareference(), SP_HIGH);
}

const char *soundcategories[SC_NUM + 1] = { "PAIN", "OWNPAIN", "WEAPON", "PICKUP", "MOVEMENT", "BULLET", "OTHER", "VOICECOM", "TEAM", "PUBLIC", "FFA", "FLAGONLY", "" };

void enumsounds(char *what)
{
    vector<char *> w;
    explodelist(what, w);
    int flags = 0, nflags = 0;
    loopv(w)
    {
        if(w[i][0] == '!') nflags |= 1 << getlistindex(w[i] + 1, soundcategories, false, SC_NUM);
        else flags |= 1 << getlistindex(w[i], soundcategories, false, SC_NUM);
        delstring(w[i]);
    }
    vector<char> res;
    loopi(S_NULL) if((soundcfg[i].flags & flags) && !(soundcfg[i].flags & nflags)) cvecprintf(res, "%d %s\n", i, escapestring(soundcfg[i].desc));
    resultcharvector(res, -1);
}
COMMAND(enumsounds, "s");

const char *mapsoundbasepath = "packages/audio/", *mapsoundfinalpath = "ambience/";
const int mapsoundbasepath_n = strlen(mapsoundbasepath), mapsoundfinalpath_n = strlen(mapsoundfinalpath);

COMMANDF(mapsound, "si", (char *name, int *maxuses)
{
    filtertext(name, name, FTXT__MEDIAFILEPATH);
    defformatstring(stripped)("%s%s", mapsoundbasepath, name[0] == '.' && name[1] == '/' ? name + 2 : name);
    unixpath(path(stripped));
    if(mapconfigdata.mapsoundlines.length() > 254)
    {
        conoutf("\f3error: too many mapsounds");
        flagmapconfigerror(LWW_CONFIGERR);
        scripterr();
    }
    else if(!strncmp(stripped, mapsoundbasepath, mapsoundbasepath_n))
    {
        name = stripped + mapsoundbasepath_n;
        audiomgr.addsound(name, 255, *maxuses, true, mapsounds, false, 0);
        intret(mapconfigdata.mapsoundlines.length());
        if(!strncmp(name, mapsoundfinalpath, mapsoundfinalpath_n)) name += mapsoundfinalpath_n; // base path for mapsoundlines is "packages/audio/ambience"
        copystring(mapconfigdata.mapsoundlines.add().name, name);
        mapconfigdata.mapsoundlines.last().maxuses = *maxuses;
        mapsoundchanged = 1;
        flagmapconfigchange();
    }
    else
    {
        conoutf("\f3error: mapsound \"%s\" outside packages/audio/", stripped);
        flagmapconfigerror(LWW_CONFIGERR);
        scripterr();
    }
});

COMMANDF(registermusic, "s", (char *name)
{
    audiomgr.registermusic(name);
});

COMMANDF(musicpreload, "i", (int *id)
{
    audiomgr.musicpreload(*id);
});

COMMANDF(music, "sis", (char *name, int *millis, char *cmd)
{
    audiomgr.music(name, *millis, cmd);
});

void mapsoundslotusage(int *n) // returns all entity indices that use a mapsound of slot n
{
    string res = "";
    loopv(ents) if(ents[i].type == SOUND && ents[i].attr1 == *n) concatformatstring(res, "%s%d", i ? " " : "", i);
    result(res);
}
COMMAND(mapsoundslotusage, "i");

void reloadmapsoundconfig()
{
    vector<char> sc;
    getcurrentmapconfig(sc, true); // only soundconfig
    execute(sc.getbuf()); // cheap and easy way ;)
}

void deletemapsoundslot(int *n, char *opt) // delete mapsound slot - only if unused or "purge" is specified
{
    EDITMP("deletemapsoundslot");
    if(!mapconfigdata.mapsoundlines.inrange(*n)) return;
    bool purgeall = !strcmp(opt, "purge"), slotused = false;
    loopv(ents) if(ents[i].type == SOUND && ents[i].attr1 == *n) slotused = true;
    if(!purgeall && slotused) { conoutf("mapsound slot #%d is in use: can't delete", *n); return; }
    audiomgr.mapsoundreset();
    int deld = 0;
    loopv(ents) if(ents[i].type == SOUND)
    {
        entity &e = ents[i];
        if(e.attr1 == *n)
        { // delete entity
            deleted_ents.add(e);
            deletesoundentity(e);
            memset((void *)&e, 0, sizeof(persistent_entity));
            e.type = NOTUSED;
            deld++;
        }
        else if(e.attr1 > *n) e.attr1--; // adjust models in higher slots
    }
    mapconfigdata.mapsoundlines.remove(*n);
    reloadmapsoundconfig();
    defformatstring(s)(" (%d mapsounds purged)", deld);
    conoutf("mapsound slot #%d deleted%s", *n, deld ? s : "");
    mapsoundchanged = 1;
    unsavededits++;
    hdr.flags |= MHF_AUTOMAPCONFIG; // requires automapcfg
}
COMMAND(deletemapsoundslot, "is");

void editmapsoundslot(int *n, char *name, char *maxuses) // edit slot parameters != ""
{
    string res = "";
    if(mapconfigdata.mapsoundlines.inrange(*n))
    {
        mapsoundline &msl = mapconfigdata.mapsoundlines[*n];
        if((*name || *maxuses) && !noteditmode("editmapsoundslot") && !multiplayer("editmapsoundslot"))
        { // change attributes
            if(*maxuses) msl.maxuses = strtol(maxuses, NULL, 0);
            if(*name) copystring(msl.name, strncmp(name, mapsoundfinalpath, mapsoundfinalpath_n) ? name : name + mapsoundfinalpath_n);
            reloadmapsoundconfig();
            mapsoundchanged = 1;
            unsavededits++;
            hdr.flags |= MHF_AUTOMAPCONFIG; // requires automapcfg
        }
        formatstring(res)("\"%s\" %d", msl.name, msl.maxuses); // give back all current attributes
    }
    result(res);
}
COMMAND(editmapsoundslot, "iss");

void getmapsoundorigin(char *fname)
{
    if(!*fname) return;
    defformatstring(s)("packages/audio/ambience/%s", fname);
    findfile(path(s), "r");
    const char *res = s;
    switch(findfilelocation)
    {
        case FFL_ZIP:     res = "zip";                                                break;
        case FFL_WORKDIR: res = fileexists(s, "r") ? "official" : "<file not found>"; break;
        case FFL_HOME:    res = "custom";                                             break;
        default:          formatstring(s)("package dir #%d", findfilelocation);       break;
    }
    result(res);
}
COMMAND(getmapsoundorigin, "s");

void mapsoundslotbyname(char *name) // returns the slot(s) that a certain mapsound file is used in
{
    string res = "";
    loopv(mapconfigdata.mapsoundlines) if(!strcmp(name, mapconfigdata.mapsoundlines[i].name)) concatformatstring(res, "%s%d", *res ? " " : "", i);
    result(res);
}
COMMAND(mapsoundslotbyname, "s");

void getmapsoundlist() // create a list of mapsound filenames
{
    vector<char *> files;
    listfilesrecursive("packages/audio/ambience", files);
    files.sort(stringsort);
    loopvrev(files) if(files.inrange(i + 1) && !strcmp(files[i], files[i + 1])) delstring(files.remove(i + 1)); // remove doubles
    int pn = strlen("packages/audio/ambience/");
    vector<char> res;
    loopv(files)
    {
        if(!strncmp(files[i], "packages/audio/ambience/", pn))
        {
            const char *s = files[i] + pn;
            int sn = strlen(s);
            if(sn > 4)
            {
                const char *e = s + sn - 4;
                if(!strcmp(e, ".ogg") || !strcmp(e, ".wav")) cvecprintf(res, "\"%s\"\n", s);
            }
        }
    }
    files.deletearrays();
    resultcharvector(res, -1);
}
COMMAND(getmapsoundlist, "");

struct tempmsslot { mapsoundline m; vector<int> oldslot; bool used; };

int tempmscmp(tempmsslot *a, tempmsslot *b)
{
    int n = strcmp(a->m.name, b->m.name);
    if(n) return n;
    return a->m.maxuses - b->m.maxuses;
}

int tempmssort(tempmsslot *a, tempmsslot *b)
{
    int n = tempmscmp(a, b);
    return n ? n : a->oldslot[0] - b->oldslot[0];
}

int tempmsunsort(tempmsslot *a, tempmsslot *b)
{
    return a->oldslot[0] - b->oldslot[0];
}

void sortmapsoundslots(char **args, int numargs)
{
    bool nomerge = false, mergeused = false, nosort = false, unknownarg = false;
    loopi(numargs) if(args[i][0])
    {
        if(!strcasecmp(args[i], "nomerge")) nomerge = true;
        else if(!strcasecmp(args[i], "nosort")) nosort = true;
        else if(!strcasecmp(args[i], "mergeused")) mergeused = true;
        else { conoutf("sortmapsoundslots: unknown argument \"%s\"", args[i]); unknownarg = true; }
    }

    EDITMP("sortmapsoundslots");
    if(unknownarg || mapconfigdata.mapsoundlines.length() < 3) return;

    vector<tempmsslot> tempslots;
    loopv(mapconfigdata.mapsoundlines)
    {
        tempslots.add().m = mapconfigdata.mapsoundlines[i];
        tempslots.last().oldslot.add(i);
        tempslots.last().used = false;
    }
    loopv(ents) if(ents[i].type == SOUND && tempslots.inrange(ents[i].attr1)) tempslots[ents[i].attr1].used = true;
    tempslots.sort(tempmssort);

    // remove double entries
    if(!nomerge) loopvrev(tempslots) if(i > 0)
    {
        tempmsslot &s1 = tempslots[i], &s0 = tempslots[i - 1];
        if(!tempmscmp(&s0, &s1) && (mergeused || !s0.used || !s1.used))
        {
            if(s1.used) s0.used = true;
            loopvj(s1.oldslot) s0.oldslot.add(s1.oldslot[j]);
            tempslots.remove(i);
        }
    }
    if(nosort) tempslots.sort(tempmsunsort);

    // create translation table
    uchar newslot[256];
    loopk(256) newslot[k] = k;
    loopv(tempslots)
    {
        tempmsslot &t = tempslots[i];
        loopvj(t.oldslot)
        {
            if(t.oldslot[j] < 256) newslot[t.oldslot[j]] = i;
        }
    }

    // translate all mapsound entities
    loopv(ents) if(ents[i].type == SOUND) ents[i].attr1 = newslot[ents[i].attr1 & 255];

    conoutf("%d mapsound slots%s, %d %sslots merged", tempslots.length(), nosort ? "" : " sorted", mapconfigdata.mapsoundlines.length() - tempslots.length(), mergeused ? "" : "unused ");

    // rewrite mapmodel slot list
    mapconfigdata.mapsoundlines.shrink(tempslots.length());
    loopv(tempslots)
    {
        mapconfigdata.mapsoundlines[i] = tempslots[i].m;
    }
    reloadmapsoundconfig();
    unsavededits++;
    mapsoundchanged = 1;
    hdr.flags |= MHF_AUTOMAPCONFIG; // requires automapcfg
}
COMMAND(sortmapsoundslots, "v");


