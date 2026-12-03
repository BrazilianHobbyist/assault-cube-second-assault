// short living sound occurrence, dies once the sound stops

#include "cube.h"

#define DEBUGCOND (audiodebug==1)

VARP(gainscale, 1, 90, 100);
int warn_about_unregistered_sound = 0;
location::location(int sound, const worldobjreference &r, int priority) : cfg(NULL), src(NULL), ref(NULL), stale(false), playmillis(0), occlusion(0.0f), last_occl_ms(0), last_vol_mult(1.0f)
{
    vector<soundconfig> &sounds = (r.type==worldobjreference::WR_ENTITY ? mapsounds : gamesounds);
    if(!sounds.inrange(sound))
    {
        if (lastmillis - warn_about_unregistered_sound > 30 * 1000) // delay message to every 30 secs so console is not spammed.
        {
            // occurs when a map contains an ambient sound entity, but sound entity is not found in map cfg file.
            conoutf("\f3ERROR: this map contains at least one unregistered ambient sound (sound slot# %d)", sound);
            warn_about_unregistered_sound = lastmillis;
        }
        stale = true;
        return;
    }

    // get sound config
    cfg = &sounds[sound];
    cfg->onattach();
    const float dist = camera1->o.dist(r.currentposition());
    if((r.type==worldobjreference::WR_ENTITY && cfg->maxuses >= 0 && cfg->uses >= cfg->maxuses) || cfg->muted || (cfg->audibleradius && dist>cfg->audibleradius)) // check max-use limits and audible radius
    {
        stale = true;
        return;
    }

    // assign buffer
    sbuffer *buf = cfg->buf;
    if(!buf || !buf->id)
    {
        stale = true;
        return;
    }

    // obtain source
    src = sourcescheduler::instance().newsource(priority, r.currentposition());
    // apply configuration
    if(!src || !src->valid || !src->buffer(cfg->buf->id) || !src->looping(cfg->loop) || !setvolume(1.0f))
    {
        stale = true;
        return;
    }
    src->init(this);

    // set position
    attachworldobjreference(r);
}

location::~location()
{
    if(src) sourcescheduler::instance().releasesource(src);
    if(cfg) cfg->ondetach();
    if(ref)
    {
        ref->detach();
        DELETEP(ref);
    }
}

// attach a reference to a world object to get the 3D position from

void location::attachworldobjreference(const worldobjreference &r)
{
    ASSERT(src && src->valid); // was: ASSERT(!stale && src && src->valid);
    if(stale) return;
    if(ref)
    {
        ref->detach();
        DELETEP(ref);
    }
    ref = r.clone();
    evaluateworldobjref();
    ref->attach();
}

// enable/disable distance calculations
void location::evaluateworldobjref()
{
    src->sourcerelative(ref->nodistance());
}

// marks itself for deletion if source got lost
void location::onsourcereassign(source *s)
{
    if(s==src)
    {
        stale = true;
        src = NULL;
    }
}

extern int modernaudio, audio_occlusion, audio_ducking;

void location::updatepos()
{
    ASSERT(ref); // was: ASSERT(!stale && ref);
    if(stale) return;

    const vec &pos = ref->currentposition();
    const float cam_dist = camera1->o.dist(pos);

    // forced fadeout radius
    bool volumeadjust = (cfg->model==soundconfig::DM_LINEAR);
    float forcedvol = 1.0f;
    if(volumeadjust)
    {
        if(cfg->audibleradius <= 0) forcedvol = 1.0f;
        else if(cam_dist > cfg->audibleradius) forcedvol = 0.0f;
        else if(cam_dist < 0.0f) forcedvol = 1.0f;
        else forcedvol = 1.0f - (cam_dist / cfg->audibleradius);
    }

    auto compute_occlusion = [&]() -> float {
        if(!modernaudio || !audio_occlusion || ref->nodistance() || cam_dist <= 2.5f || cam_dist >= 96.0f)
        {
            occlusion = 0.0f;
            return 0.0f;
        }
        if(last_occl_ms == 0 || totalmillis - last_occl_ms >= 60)
        {
            const bool first_probe = (last_occl_ms == 0);
            last_occl_ms = totalmillis;
            vec from = camera1->o;
            vec target = pos;
            target.z += 0.5f;
            vec probe = target;
            intersectgeometry(from, probe);
            const float target_occ = (probe.dist(target) > 0.35f) ? 1.0f : 0.0f;
            occlusion += (target_occ - occlusion) * (first_probe ? 1.0f : 0.45f);
        }
        return occlusion;
    };

    const int flags = audiomgr_sound_flags(cfg);

    // reference determines the used model
    switch(ref->type)
    {
        case worldobjreference::WR_CAMERA:
        {
            occlusion = 0.0f;
            const bool is_ui_or_hit = audiomgr_is_ui_or_hit(cfg, ref->nodistance());
            audiomgr_apply_efx_source(src->id, flags, is_ui_or_hit, 0.0f, 0.0f);
            break;
        }
        case worldobjreference::WR_PHYSENT:
        {
            if(!ref->nodistance()) src->position(pos);
            const float occ = compute_occlusion();
            const float occ_gain = 1.0f - 0.36f * occ;
            const float target_vol = forcedvol * occ_gain;
            if(volumeadjust || occ > 0.01f || fabsf(last_vol_mult - target_vol) > 0.005f) setvolume(target_vol);
            audiomgr_apply_efx_source(src->id, flags, false, ref->nodistance() ? 0.0f : cam_dist, occ);
            break;
        }
        case worldobjreference::WR_ENTITY:
        {
            entityreference &eref = *(entityreference *)ref;
            const float duck = (modernaudio && audio_ducking) ? audiomgr_ducking_gain() : 1.0f;
            const float vol = max(0.0f, (eref.ent->attr4 <= 0.0f ? 1.0f : eref.ent->attr4 / 255.0f) * duck);
            float dist = cam_dist;

            if(ref->nodistance())
            {
                // own distance model for entities/mapsounds: linear & clamping

                const float innerradius = float(eref.ent->attr3); // full gain area / size property
                const float outerradius = float(eref.ent->attr2); // fading gain area / radius property

                if(outerradius <= 0.0f || dist <= innerradius) src->gain(1.0f * vol); // inside full gain area (or infinite radius)
                else if(outerradius <= innerradius) src->gain(0.0f); // degenerate radius range
                else if(dist <= outerradius) // inside fading gain area
                {
                    const float fadeoutdistance = outerradius - innerradius;
                    const float fadeout = dist - innerradius;
                    src->gain((1.0f - fadeout / fadeoutdistance) * vol);
                }
                else src->gain(0.0f); // outside entity
            }
            else
            {
                // use openal distance model to make the sound appear from a certain direction (non-ambient)
                src->position(pos);
                src->gain(vol);
            }
            break;
        }
        case worldobjreference::WR_STATICPOS:
        {
            if(!ref->nodistance()) src->position(pos);
            const float occ = compute_occlusion();
            const float occ_gain = 1.0f - 0.36f * occ;
            const float target_vol = forcedvol * occ_gain;
            if(volumeadjust || occ > 0.01f || fabsf(last_vol_mult - target_vol) > 0.005f) setvolume(target_vol);
            audiomgr_apply_efx_source(src->id, flags, false, cam_dist, occ);
            break;
        }
    }
}

void location::update()
{
    if(stale || !src) return;

    switch(src->state())
    {
        case AL_PLAYING:
            updatepos();
            break;
        case AL_STOPPED:
        case AL_PAUSED:
        case AL_INITIAL:
            stale = true;
            DEBUG("location is stale");
            break;
    }
}

void location::play(bool loop)
{
    if(stale) return;

    updatepos();
    if(loop) src->looping(loop);
    if(src->play()) playmillis = totalmillis;
}

void location::pitch(float p)
{
    if(stale) return;
    src->pitch(p);
}

bool location::setvolume(float v)
{
    if(stale || !src) return false;
    last_vol_mult = max(0.0f, v);
    return src->gain(cfg->vol/100.0f*((float)gainscale)/100.0f*last_vol_mult);
}

void location::offset(float secs)
{
    // ASSERT(!stale);
    if(stale) return;
    src->secoffset(secs);
}

float location::offset()
{
    // ASSERT(!stale);
    if(stale) return 0.0f;
    return src->secoffset();
}

void location::drop()
{
    if(src) src->stop();
    stale = true; // drop from collection on next update cycle
}


// location collection

location *locvector::find(int sound, worldobjreference *ref, const vector<soundconfig> &soundcollection /* = gamesounds*/)
{
    if(sound<0 || sound>=soundcollection.length()) return NULL;
    loopi(ulen) if(buf[i] && !buf[i]->stale)
    {
        if(buf[i]->cfg != &soundcollection[sound]) continue; // check if its the same sound
        if(ref && *buf[i]->ref!=*ref) continue; // optionally check if its the same reference
        return buf[i]; // found
    }
    return NULL;
}

void locvector::delete_(int i)
{
    delete remove(i);
}

void locvector::replaceworldobjreference(const worldobjreference &oldr, const worldobjreference &newr)
{
    loopv(*this)
    {
        location *l = buf[i];
        if(!l || !l->ref || l->stale) continue;
        if(*l->ref==oldr) l->attachworldobjreference(newr);
    }
}

// update stuff, remove stale data
void locvector::updatelocations()
{
    // check if camera carrier changed
    bool camchanged = false;
    static physent *lastcamera = NULL;
    if(lastcamera!=camera1)
    {
        if(lastcamera!=NULL) camchanged = true;
        lastcamera = camera1;
    }

    // update all locations
    loopv(*this)
    {
        location *l = buf[i];
        if(!l) continue;

        l->update();
        if(l->stale) delete_(i--);
        else if(camchanged) l->evaluateworldobjref(); // cam changed, evaluate world reference again
    }
}

// force pitch across all locations
void locvector::forcepitch(float pitch)
{
    loopv(*this)
    {
        location *l = buf[i];
        if(!l) continue;
        if(l->src && l->src->locked) l->src->pitch(pitch);
    }
}

// delete all sounds except world-neutral sounds like GUI/notification
void locvector::deleteworldobjsounds()
{
    if(!gamesounds.inrange(S_VOTEFAIL)) { deletecontents(); return; }
    loopv(*this)
    {
        location *l = buf[i];
        if(!l) continue;
        // world-neutral sounds
        if(l->cfg == &gamesounds[S_MENUENTER] ||
            l->cfg == &gamesounds[S_MENUSELECT] ||
            l->cfg == &gamesounds[S_CALLVOTE] ||
            l->cfg == &gamesounds[S_VOTEPASS] ||
            l->cfg == &gamesounds[S_VOTEFAIL]) continue;

        delete_(i--);
    }
};

