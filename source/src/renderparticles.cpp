// renderparticles.cpp

#include "cube.h"
#include "gunplay.h"

static GLushort *hemiindices = NULL;
static vec *hemiverts = NULL;
static int heminumverts = 0, heminumindices = 0;

static void subdivide(int depth, int face);

static void genface(int depth, int i1, int i2, int i3)
{
    int face = heminumindices; heminumindices += 3;
    hemiindices[face]   = i1;
    hemiindices[face+1] = i2;
    hemiindices[face+2] = i3;
    subdivide(depth, face);
}

static void subdivide(int depth, int face)
{
    if(depth-- <= 0) return;
    int idx[6];
    loopi(3) idx[i] = hemiindices[face+i];
    loopi(3)
    {
        int vert = heminumverts++;
        hemiverts[vert] = vec(hemiverts[idx[i]]).add(hemiverts[idx[(i+1)%3]]).normalize(); //push on to unit sphere
        idx[3+i] = vert;
        hemiindices[face+i] = vert;
    }
    subdivide(depth, face);
    loopi(3) genface(depth, idx[i], idx[3+i], idx[3+(i+2)%3]);
}

//subdiv version wobble much more nicely than a lat/longitude version
static void inithemisphere(int hres, int depth)
{
    const int tris = hres << (2*depth);
    heminumverts = heminumindices = 0;
    DELETEA(hemiverts);
    DELETEA(hemiindices);
    hemiverts = new vec[tris+1];
    hemiindices = new GLushort[tris*3];
    hemiverts[heminumverts++] = vec(0.0f, 0.0f, 1.0f); //build initial 'hres' sided pyramid
    loopi(hres)
    {
        float a = PI2*float(i)/hres;
        hemiverts[heminumverts++] = vec(cosf(a), sinf(a), 0.0f);
    }
    loopi(hres) genface(depth, 0, i+1, 1+(i+1)%hres);
}

GLuint createexpmodtex(int size, float minval)
{
    uchar *data = new uchar[size*size], *dst = data;
    loop(y, size) loop(x, size)
    {
        float dx = 2*float(x)/(size-1) - 1, dy = 2*float(y)/(size-1) - 1;
        float z = max(0.0f, 1.0f - dx*dx - dy*dy);
        if(minval) z = sqrtf(z);
        else loopk(2) z *= z;
        *dst++ = uchar(max(z, minval)*255);
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    createtexture(tex, size, size, data, 3, true, false, GL_ALPHA);
    delete[] data;
    return tex;
}

static struct expvert
{
    vec pos;
    float u, v, s, t;
} *expverts = NULL;

static GLuint expmodtex[2] = {0, 0};
static GLuint lastexpmodtex = 0;

VARP(mtexplosion, 0, 1, 1);

void setupexplosion()
{
    if(!hemiindices) inithemisphere(5, 2);

    static int lastexpmillis = 0;
    if(lastexpmillis != lastmillis || !expverts)
    {
        vec center = vec(13.0f, 2.3f, 7.1f);
        lastexpmillis = lastmillis;
        if(!expverts) expverts = new expvert[heminumverts];
        loopi(heminumverts)
        {
            expvert &e = expverts[i];
            vec &v = hemiverts[i];
            e.u = v.x*0.5f + 0.001f*lastmillis;
            e.v = v.y*0.5f + 0.001f*lastmillis;
            e.s = v.x*0.5f + 0.5f;
            e.t = v.y*0.5f + 0.5f;
            float wobble = v.dot(center) + 0.002f*lastmillis;
            wobble -= floor(wobble);
            wobble = 1.0f + fabs(wobble - 0.5f)*0.5f;
            e.pos = vec(v).mul(wobble);
        }
    }

    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(expvert), &expverts->pos);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(2, GL_FLOAT, sizeof(expvert), &expverts->u);

    if(mtexplosion && maxtmus>=2)
    {
        setuptmu(0, "C * T", "= Ca");

        glActiveTexture_(GL_TEXTURE1_ARB);
        glClientActiveTexture_(GL_TEXTURE1_ARB);

        glEnable(GL_TEXTURE_2D);
        setuptmu(1, "P * Ta x 4", "Pa * Ta x 4");
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, sizeof(expvert), &expverts->s);

        glActiveTexture_(GL_TEXTURE0_ARB);
        glClientActiveTexture_(GL_TEXTURE0_ARB);

        if(!expmodtex[0]) expmodtex[0] = createexpmodtex(64, 0);
        if(!expmodtex[1]) expmodtex[1] = createexpmodtex(64, 0.25f);
        lastexpmodtex = 0;
    }
}

void drawexplosion(bool inside, float r, float g, float b, float a)
{
    if(mtexplosion && maxtmus>=2 && lastexpmodtex != expmodtex[inside ? 1 : 0])
    {
        glActiveTexture_(GL_TEXTURE1_ARB);
        lastexpmodtex = expmodtex[inside ? 1 :0];
        glBindTexture(GL_TEXTURE_2D, lastexpmodtex);
        glActiveTexture_(GL_TEXTURE0_ARB);
    }
    loopi(!reflecting && inside ? 2 : 1)
    {
        glColor4f(r, g, b, i ? a/2 : a);
        if(i)
        {
            glScalef(1, 1, -1);
            glDepthFunc(GL_GEQUAL);
        }
        if(inside)
        {
            if(!reflecting)
            {
                glCullFace(GL_BACK);
                glDrawElements(GL_TRIANGLES, heminumindices, GL_UNSIGNED_SHORT, hemiindices);
                glCullFace(GL_FRONT);
            }
            glScalef(1, 1, -1);
        }
        glDrawElements(GL_TRIANGLES, heminumindices, GL_UNSIGNED_SHORT, hemiindices);
        if(i) glDepthFunc(GL_LESS);
    }
}

void cleanupexplosion()
{
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);

    if(mtexplosion && maxtmus>=2)
    {
        resettmu(0);

        glActiveTexture_(GL_TEXTURE1_ARB);
        glClientActiveTexture_(GL_TEXTURE1_ARB);

        glDisable(GL_TEXTURE_2D);
        resettmu(1);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);

        glActiveTexture_(GL_TEXTURE0_ARB);
        glClientActiveTexture_(GL_TEXTURE0_ARB);
    }
}

struct particle { vec o, d; int fade, type; int millis; particle *next; };
particle *parlist[MAXPARTYPES], *parempty = NULL;
static int active_particles = 0;

VARP(modernfx, 0, 1, 1);
VARP(maxparticles, 256, 2048, 8192);

struct ShellCasing
{
    vec o, v;
    float yaw, vyaw;
    int millis, ttl;
    bool shotgun;
    bool active;
};
static ShellCasing g_shells[32] = {};
static int g_shell_cursor = 0;

static Texture *parttex[7];

struct partvert
{
    float x, y, z;
    float u, v;
    uchar r, g, b, a;
};

static vector<partvert> partverts;

void particleinit()
{
    loopi(MAXPARTYPES) parlist[i] = NULL;
    partverts.reserve(2048);

    parttex[0] = textureload("packages/misc/base.png");
    parttex[1] = textureload("packages/misc/smoke.png");
    parttex[2] = textureload("packages/misc/explosion.png");
    parttex[3] = textureload("<decal>packages/misc/bullethole.png");
    parttex[4] = textureload("packages/misc/blood.png");
    parttex[5] = textureload("packages/misc/scorch.png");
    parttex[6] = textureload("packages/misc/muzzleflash.jpg");
}

void cleanupparticles()
{
    loopi(2) if(expmodtex[i]) { glDeleteTextures(1, &expmodtex[i]); expmodtex[i] = 0; }
}

void particlereset()
{
    loopi(MAXPARTYPES)
    {
        while(parlist[i])
        {
            particle *p = parlist[i];
            parlist[i] = p->next;
            p->next = parempty;
            parempty = p;
        }
    }
    active_particles = 0;
    loopi(32) g_shells[i].active = false;
    g_shell_cursor = 0;
}

void newparticle(const vec &o, const vec &d, int fade, int type)
{
    if(OUTBORD((int)o.x, (int)o.y)) return;
    if(active_particles >= maxparticles && (type == PART_SPARK || type == PART_SMOKE || type == PART_BLOOD)) return;

    if(!parempty)
    {
        particle *ps = new particle[256];
        loopi(256)
        {
            ps[i].next = parempty;
            parempty = &ps[i];
        }
    }

    particle *p = parempty;
    parempty = p->next;
    p->o = o;
    p->d = d;
    p->fade = fade;
    p->type = type;
    p->millis = lastmillis;
    p->next = parlist[type];
    parlist[type] = p;
    active_particles++;
}

const char *particletypenames[MAXPARTYPES + 1] = { "SPARK", "SMOKE", "ECLOSEST", "BLOOD", "DEMOTRACK", "FIREBALL", "SHOTLINE", "BULLETHOLE", "BLOODSTAIN", "SCORCH",        // 0..9
                                                   "HUDMUZZLEFLASH", "MUZZLEFLASH", "ELIGHT", "ESPAWN", "EAMMO", "EPICKUP", "EMODEL", "ECARROT", "ELADDER", "EFLAG", "" };  // 10..19

static struct parttype { int type; float r, g, b; int gr, tex; float sz; } parttypes[MAXPARTYPES] =
{
    { PT_PART,       0.4f, 0.4f, 0.4f, 2,  0, 0.06f }, // yellow: sparks
    { PT_PART,       1.0f, 1.0f, 1.0f, 20, 1, 0.15f }, // grey:   small smoke
    { PT_PART,       0.0f, 0.0f, 1.0f, 20, 0, 0.08f }, // blue:   edit mode closest ent
    { PT_BLOOD,      0.5f, 0.0f, 0.0f, 1,  4, 0.3f  }, // red:    blood spats
    { PT_PART,       1.0f, 0.1f, 0.1f, 0,  1, 0.2f  }, // red:    demotrack
    { PT_FIREBALL,   1.0f, 0.5f, 0.5f, 0,  2, 7.0f  }, // explosion fireball
    { PT_SHOTLINE,   1.0f, 1.0f, 0.7f, 0, -1, 0.0f  }, // yellow: shotline
    { PT_BULLETHOLE, 1.0f, 1.0f, 1.0f, 0,  3, 0.3f  }, // hole decal

    { PT_STAIN,      0.5f, 0.0f, 0.0f, 0,  4, 0.6f  }, // red:    blood stain
    { PT_DECAL,      1.0f, 1.0f, 1.0f, 0,  5, 1.5f  }, // scorch decal
    { PT_HUDFLASH,   1.0f, 1.0f, 1.0f, 0,  6, 0.7f  }, // hudgun muzzle flash
    { PT_FLASH,      1.0f, 1.0f, 1.0f, 0,  6, 0.7f  }, // muzzle flash
    { PT_PART,       1.0f, 1.0f, 1.0f, 20, 0, 0.08f }, // edit mode ent type : light : white
    { PT_PART,       0.0f, 1.0f, 0.0f, 20, 0, 0.08f }, // edit mode ent type : spawn : green
    { PT_PART,       1.0f, 0.0f, 0.0f, 20, 0, 0.08f }, // edit mode ent type : ammo : red
    { PT_PART,       1.0f, 1.0f, 0.0f, 20, 0, 0.08f }, // edit mode ent type : pickup : yellow
    { PT_PART,       1.0f, 0.0f, 1.0f, 20, 0, 0.08f }, // edit mode ent type : model, sound : magenta
    { PT_PART,       1.0f, 0.5f, 0.2f, 20, 0, 0.08f }, // edit mode ent type : "carrot" : orange
    { PT_PART,       0.5f, 0.5f, 0.5f, 20, 0, 0.08f }, // edit mode ent type : ladder, (pl)clip : grey
    { PT_PART,       0.0f, 1.0f, 1.0f, 20, 0, 0.08f }, // edit mode ent type : CTF-flag : turquoise
};

VARP(particlesize, 20, 100, 500);

VARP(blood, 0, 1, 1);
VARP(bloodttl, 0, 10000, 30000);

static inline uchar to_part_byte(float v)
{
    return v <= 0.0f ? 0 : (v >= 1.0f ? 255 : (uchar)(v * 255.0f + 0.5f));
}

static inline void addpartquad(const vec &v0, float u0, float v_0,
                               const vec &v1, float u1, float v_1,
                               const vec &v2, float u2, float v_2,
                               const vec &v3, float u3, float v_3,
                               uchar r, uchar g, uchar b, uchar a)
{
    partvert pv[6] = {
        { v0.x, v0.y, v0.z, u0, v_0, r, g, b, a },
        { v1.x, v1.y, v1.z, u1, v_1, r, g, b, a },
        { v2.x, v2.y, v2.z, u2, v_2, r, g, b, a },
        { v0.x, v0.y, v0.z, u0, v_0, r, g, b, a },
        { v2.x, v2.y, v2.z, u2, v_2, r, g, b, a },
        { v3.x, v3.y, v3.z, u3, v_3, r, g, b, a }
    };
    loopi(6) partverts.add(pv[i]);
}

static inline void addpartquad_col(const vec &v0, float u0, float v_0, uchar r0, uchar g0, uchar b0, uchar a0,
                                   const vec &v1, float u1, float v_1, uchar r1, uchar g1, uchar b1, uchar a1,
                                   const vec &v2, float u2, float v_2, uchar r2, uchar g2, uchar b2, uchar a2,
                                   const vec &v3, float u3, float v_3, uchar r3, uchar g3, uchar b3, uchar a3)
{
    partvert pv[6] = {
        { v0.x, v0.y, v0.z, u0, v_0, r0, g0, b0, a0 },
        { v1.x, v1.y, v1.z, u1, v_1, r1, g1, b1, a1 },
        { v2.x, v2.y, v2.z, u2, v_2, r2, g2, b2, a2 },
        { v0.x, v0.y, v0.z, u0, v_0, r0, g0, b0, a0 },
        { v2.x, v2.y, v2.z, u2, v_2, r2, g2, b2, a2 },
        { v3.x, v3.y, v3.z, u3, v_3, r3, g3, b3, a3 }
    };
    loopi(6) partverts.add(pv[i]);
}

static void flushpartverts(GLenum mode, bool hastex)
{
    if(partverts.empty()) return;
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(partvert), &partverts[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(partvert), &partverts[0].r);
    if(hastex)
    {
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, sizeof(partvert), &partverts[0].u);
    }
    glDrawArrays(mode, 0, partverts.length());
    if(hastex) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    partverts.setsize(0);
}

// Returns +1.0f when the firing weapon sits on the right side of the view, -1.0f for the left.
// Matches weapon::renderhudmodel hand-index mapping: index 0 is primary-handed, index 1 is off-hand.
static float local_weapon_side_sign(int weapon_type)
{
    extern int righthanded;
    int hand_index = 0;
    if(weapon_type == GUN_AKIMBO && player1 && player1->weapons[GUN_AKIMBO])
        hand_index = ((akimbo *)player1->weapons[GUN_AKIMBO])->lastside;
    const bool on_right_side = ((righthanded != 0) == (hand_index == 0));
    return on_right_side ? 1.0f : -1.0f;
}

void addshellcasing(int weapon_type)
{
    if(!modernfx || !gunplay_is_enabled() || !player1) return;
    if(weapon_type == GUN_KNIFE || weapon_type == GUN_GRENADE) return;

    const float side_s = local_weapon_side_sign(weapon_type);
    const float ads = gunplay_ads_alpha();
    const bool is_akimbo = (weapon_type == GUN_AKIMBO);
    const float lat = is_akimbo ? (0.34f * (1.0f - 0.35f * ads)) : (0.34f - 0.14f * ads);
    const float voff = is_akimbo ? (-0.18f + 0.04f * ads) : (-0.18f + 0.06f * ads);
    vec pos = vec(camera1->o)
        .add(vec(camdir).mul(1.15f))
        .add(vec(camright).mul(side_s * lat))
        .add(vec(camup).mul(voff));

    const float spd_r = 2.6f + float(rnd(12)) * 0.12f;
    const float spd_u = 1.9f + float(rnd(10)) * 0.10f;
    const float spd_b = -0.55f + float(rnd(6)) * 0.10f;
    vec vel = vec(camright).mul(side_s * spd_r)
        .add(vec(camup).mul(spd_u))
        .add(vec(camdir).mul(spd_b))
        .add(vec(player1->vel).mul(0.25f));

    ShellCasing &sh = g_shells[g_shell_cursor];
    g_shell_cursor = (g_shell_cursor + 1) & 31;
    sh.o = pos;
    sh.v = vel;
    sh.yaw = float(rnd(360));
    sh.vyaw = 680.0f + float(rnd(520));
    sh.millis = lastmillis;
    sh.ttl = 760 + rnd(260);
    sh.shotgun = (weapon_type == GUN_SHOTGUN);
    sh.active = true;
}

static void render_shell_casings(int time, bool &rendered)
{
    if(!modernfx) return;
    partverts.setsize(0);
    const float dt = (time > 0) ? (float(time) * 0.001f) : 0.0f;

    loopi(32)
    {
        ShellCasing &sh = g_shells[i];
        if(!sh.active) continue;
        int age = lastmillis - sh.millis;
        if(age < 0 || age >= sh.ttl) { sh.active = false; continue; }

        if(dt > 0.0f)
        {
            sh.v.z -= 20.0f * dt;
            sh.o.add(vec(sh.v).mul(dt));
            sh.yaw += sh.vyaw * dt;
            if(!OUTBORD((int)sh.o.x, (int)sh.o.y))
            {
                sqr *s = S((int)sh.o.x, (int)sh.o.y);
                float fl = s->floor - (s->type == FHF ? float(s->vdelta) * 0.25f : 0.0f);
                if(s->type == SPACE && sh.o.z <= fl + 0.05f)
                {
                    sh.o.z = fl + 0.05f;
                    sh.v.z = fabsf(sh.v.z) * 0.36f;
                    sh.v.x *= 0.65f;
                    sh.v.y *= 0.65f;
                    sh.vyaw *= 0.65f;
                }
            }
        }

        vec rel(sh.o);
        rel.sub(camera1->o);
        if(rel.dot(camdir) < 0.1f) continue;

        float fade = (age > sh.ttl - 220) ? clamp(float(sh.ttl - age) / 220.0f, 0.0f, 1.0f) : 1.0f;
        float r_mul = 1.0f, g_mul = 1.0f, b_mul = 1.0f;
        if(!OUTBORD((int)sh.o.x, (int)sh.o.y))
        {
            sqr *s = S((int)sh.o.x, (int)sh.o.y);
            r_mul = clamp(float(s->r) / 140.0f + 0.35f, 0.45f, 1.15f);
            g_mul = clamp(float(s->g) / 140.0f + 0.35f, 0.45f, 1.15f);
            b_mul = clamp(float(s->b) / 140.0f + 0.35f, 0.45f, 1.15f);
        }
        uchar r = sh.shotgun ? to_part_byte(0.84f * r_mul) : to_part_byte(0.95f * r_mul);
        uchar g = sh.shotgun ? to_part_byte(0.20f * g_mul) : to_part_byte(0.76f * g_mul);
        uchar b = sh.shotgun ? to_part_byte(0.16f * b_mul) : to_part_byte(0.32f * b_mul);
        uchar a = to_part_byte(fade);

        const float ang = sh.yaw * RAD;
        const float c = cosf(ang), s_ang = sinf(ang);
        const float hl = sh.shotgun ? 0.044f : 0.036f;
        const float hw = sh.shotgun ? 0.017f : 0.012f;
        vec ax = vec(camright).mul(c * hl).add(vec(camup).mul(s_ang * hl));
        vec ay = vec(camright).mul(-s_ang * hw).add(vec(camup).mul(c * hw));
        vec v0 = vec(sh.o).sub(ax).add(ay);
        vec v1 = vec(sh.o).add(ax).add(ay);
        vec v2 = vec(sh.o).add(ax).sub(ay);
        vec v3 = vec(sh.o).sub(ax).sub(ay);
        addpartquad(v0, 0, 0, v1, 1, 0, v2, 1, 1, v3, 0, 1, r, g, b, a);
        xtraverts += 4;
    }

    if(!partverts.empty())
    {
        if(!rendered)
        {
            rendered = true;
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glDisable(GL_FOG);
        }
        glDisable(GL_TEXTURE_2D);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        flushpartverts(GL_TRIANGLES, false);
        glEnable(GL_TEXTURE_2D);
    }
}

void render_particles(int time, int typemask)
{
    bool rendered = false;
    for(int i = MAXPARTYPES-1; i>=0; i--) if(typemask&(1<<parttypes[i].type) && parlist[i])
    {
        if(!rendered)
        {
            rendered = true;
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            glDisable(GL_FOG);
        }

        parttype &pt = parttypes[i];
        float sz = pt.sz*particlesize/100.0f;

        if(pt.tex>=0) glBindTexture(GL_TEXTURE_2D, parttex[pt.tex]->id);
        else glDisable(GL_TEXTURE_2D);

        partverts.setsize(0);
        uchar cr = to_part_byte(pt.r), cg = to_part_byte(pt.g), cb = to_part_byte(pt.b), ca = 255;
        switch(pt.type)
        {
            case PT_HUDFLASH:
                sethudgunperspective(true);
                // fall through
            case PT_FLASH:
                glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
                break;

            case PT_PART:
                if(modernfx && i == PART_SMOKE) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                else glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                break;

            case PT_FIREBALL:
                setupexplosion();
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                break;

            case PT_SHOTLINE:
                if(modernfx)
                {
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                    ca = 240;
                }
                else
                {
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    ca = 128;
                }
                break;

            case PT_DECAL:
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                break;

            case PT_BULLETHOLE:
                glBlendFunc(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA);
                break;

            case PT_BLOOD:
                glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
                cr = to_part_byte(1-pt.r);
                cg = to_part_byte(1-pt.g);
                cb = to_part_byte(1-pt.b);
                break;

            case PT_STAIN:
                glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
                break;
        }

        for(particle *p, **pp = &parlist[i]; (p = *pp);)
        {
            switch(pt.type)
            {
                case PT_HUDFLASH:
                case PT_FLASH:
                {
                    vec corners[4] =
                    {
                        vec(-camright.x+camup.x, -camright.y+camup.y, -camright.z+camup.z),
                        vec( camright.x+camup.x,  camright.y+camup.y,  camright.z+camup.z),
                        vec( camright.x-camup.x,  camright.y-camup.y,  camright.z-camup.z),
                        vec(-camright.x-camup.x, -camright.y-camup.y, -camright.z-camup.z)
                    };
                    loopk(4) corners[k].rotate(p->d.x, p->d.y, camdir).mul(sz*p->d.z).add(p->o);
                    addpartquad(corners[0], 0.0f, 1.0f,
                                corners[1], 1.0f, 1.0f,
                                corners[2], 1.0f, 0.0f,
                                corners[3], 0.0f, 0.0f,
                                cr, cg, cb, ca);
                    xtraverts += 4;
                    break;
                }

                case PT_PART:
                {
                    vec rel(p->o);
                    rel.sub(camera1->o);
                    if(rel.dot(camdir) < -sz * 4.0f) break;

                    if(modernfx && (i == PART_SPARK || i == PART_SMOKE))
                    {
                        float life = (p->fade > 0) ? clamp(float(lastmillis - p->millis) / float(p->fade), 0.0f, 1.0f) : 0.0f;
                        if(i == PART_SPARK)
                        {
                            uchar sr = 255;
                            uchar sg = to_part_byte(0.92f - 0.52f * life);
                            uchar sb = to_part_byte(max(0.0f, 0.65f - 1.15f * life));
                            uchar sa = to_part_byte((1.0f - life * life) * 0.95f);

                            float spd2 = p->d.squaredlen();
                            if(spd2 > 140.0f)
                            {
                                vec dir(p->d); dir.normalize();
                                vec side; side.cross(dir, camdir);
                                float sm = side.magnitude();
                                if(sm > 1e-3f)
                                {
                                    side.div(sm);
                                    float hw = sz * 0.55f * (1.0f - 0.30f * life);
                                    float hl = sz * (1.45f + 1.85f * (1.0f - life));
                                    vec d_hl = vec(dir).mul(hl), s_hw = vec(side).mul(hw);
                                    vec v0 = vec(p->o).add(d_hl).sub(s_hw);
                                    vec v1 = vec(p->o).add(d_hl).add(s_hw);
                                    vec v2 = vec(p->o).sub(d_hl).add(s_hw);
                                    vec v3 = vec(p->o).sub(d_hl).sub(s_hw);
                                    addpartquad(v0, 0.0f, 1.0f, v1, 1.0f, 1.0f, v2, 1.0f, 0.0f, v3, 0.0f, 0.0f, sr, sg, sb, sa);
                                    xtraverts += 4;
                                    break;
                                }
                            }
                            float csz = sz * (1.1f - 0.35f * life);
                            vec v0(p->o.x+(-camright.x+camup.x)*csz, p->o.y+(-camright.y+camup.y)*csz, p->o.z+(-camright.z+camup.z)*csz);
                            vec v1(p->o.x+( camright.x+camup.x)*csz, p->o.y+( camright.y+camup.y)*csz, p->o.z+( camright.z+camup.z)*csz);
                            vec v2(p->o.x+( camright.x-camup.x)*csz, p->o.y+( camright.y-camup.y)*csz, p->o.z+( camright.z-camup.z)*csz);
                            vec v3(p->o.x+(-camright.x-camup.x)*csz, p->o.y+(-camright.y-camup.y)*csz, p->o.z+(-camright.z-camup.z)*csz);
                            addpartquad(v0, 0.0f, 1.0f, v1, 1.0f, 1.0f, v2, 1.0f, 0.0f, v3, 0.0f, 0.0f, sr, sg, sb, sa);
                            xtraverts += 4;
                        }
                        else // PART_SMOKE: sector-lit soft expanding dust plume
                        {
                            float csz = sz * (0.75f + 1.55f * life);
                            float fade_in = sinf(min(life * 5.0f, 1.0f) * (PI * 0.5f));
                            float fade_out = powf(1.0f - life, 1.35f);
                            uchar sa = to_part_byte(fade_in * fade_out * 0.52f);
                            uchar lr = 185, lg = 182, lb = 176;
                            if(!OUTBORD((int)p->o.x, (int)p->o.y))
                            {
                                sqr *s = S((int)p->o.x, (int)p->o.y);
                                lr = (uchar)clamp(int(s->r) + 55, 65, 225);
                                lg = (uchar)clamp(int(s->g) + 52, 65, 220);
                                lb = (uchar)clamp(int(s->b) + 48, 65, 215);
                            }
                            vec v0(p->o.x+(-camright.x+camup.x)*csz, p->o.y+(-camright.y+camup.y)*csz, p->o.z+(-camright.z+camup.z)*csz);
                            vec v1(p->o.x+( camright.x+camup.x)*csz, p->o.y+( camright.y+camup.y)*csz, p->o.z+( camright.z+camup.z)*csz);
                            vec v2(p->o.x+( camright.x-camup.x)*csz, p->o.y+( camright.y-camup.y)*csz, p->o.z+( camright.z-camup.z)*csz);
                            vec v3(p->o.x+(-camright.x-camup.x)*csz, p->o.y+(-camright.y-camup.y)*csz, p->o.z+(-camright.z-camup.z)*csz);
                            addpartquad(v0, 0.0f, 1.0f, v1, 1.0f, 1.0f, v2, 1.0f, 0.0f, v3, 0.0f, 0.0f, lr, lg, lb, sa);
                            xtraverts += 4;
                        }
                        break;
                    }

                    vec v0(p->o.x+(-camright.x+camup.x)*sz, p->o.y+(-camright.y+camup.y)*sz, p->o.z+(-camright.z+camup.z)*sz);
                    vec v1(p->o.x+( camright.x+camup.x)*sz, p->o.y+( camright.y+camup.y)*sz, p->o.z+( camright.z+camup.z)*sz);
                    vec v2(p->o.x+( camright.x-camup.x)*sz, p->o.y+( camright.y-camup.y)*sz, p->o.z+( camright.z-camup.z)*sz);
                    vec v3(p->o.x+(-camright.x-camup.x)*sz, p->o.y+(-camright.y-camup.y)*sz, p->o.z+(-camright.z-camup.z)*sz);
                    addpartquad(v0, 0.0f, 1.0f,
                                v1, 1.0f, 1.0f,
                                v2, 1.0f, 0.0f,
                                v3, 0.0f, 0.0f,
                                cr, cg, cb, ca);
                    xtraverts += 4;
                    break;
                }

                case PT_FIREBALL:
                {
                    sz = 1.0f + (pt.sz-1.0f)*min(p->fade, lastmillis-p->millis)/p->fade;
                    glPushMatrix();
                    glTranslatef(p->o.x, p->o.y, p->o.z);
                    bool inside = p->o.dist(camera1->o) <= sz*1.25f; //1.25 is max wobble scale
                    vec oc(p->o);
                    oc.sub(camera1->o);
                    if(reflecting && !refracting) oc.z = p->o.z - (waterlevel - 0.3f);
                    glRotatef(inside ? camera1->yaw - 180 : atan2(oc.y, oc.x)/RAD - 90, 0, 0, 1);
                    glRotatef((inside ? camera1->pitch : asin(oc.z/oc.magnitude())/RAD) - 90, 1, 0, 0);

                    glRotatef(lastmillis/7.0f, 0, 0, 1);
                    glScalef(-sz, sz, -sz);
                    drawexplosion(inside, pt.r, pt.g, pt.b, 1.0f-sz/pt.sz);
                    glPopMatrix();
                    xtraverts += heminumverts;
                    break;
                }

                case PT_SHOTLINE:
                    if(modernfx)
                    {
                        float age = (p->fade > 0) ? clamp(float(lastmillis - p->millis) / float(p->fade), 0.0f, 1.0f) : 0.4f;
                        vec seg(p->d);
                        seg.sub(p->o);
                        float len = seg.magnitude();
                        if(len < 0.5f) break;
                        vec dir(seg);
                        dir.div(len);

                        float head_frac = clamp(0.10f + age * 1.35f, 0.0f, 1.0f);
                        float streak_len = min(len * 0.52f, 16.0f);
                        float head_d = head_frac * len;
                        float tail_d = max(0.0f, head_d - streak_len * (1.0f - 0.30f * age));
                        if(head_d - tail_d < 0.25f) break;

                        vec p_head = vec(p->o).add(vec(dir).mul(head_d));
                        vec p_tail = vec(p->o).add(vec(dir).mul(tail_d));
                        vec mid = vec(p_head).add(p_tail).mul(0.5f);
                        vec to_cam(camera1->o);
                        to_cam.sub(mid);
                        float cam_dist = to_cam.magnitude();
                        vec side;
                        side.cross(dir, to_cam);
                        float sm = side.magnitude();
                        if(sm < 1e-4f) break;
                        side.div(sm);

                        float hw = clamp(0.022f + cam_dist * 0.0012f, 0.022f, 0.075f);
                        float hw_tail = hw * 0.32f;
                        float fade = clamp(1.0f - age * age, 0.0f, 1.0f);
                        uchar ha = to_part_byte(0.92f * fade);

                        vec sh = vec(side).mul(hw), st = vec(side).mul(hw_tail);
                        vec v0 = vec(p_head).add(sh);
                        vec v1 = vec(p_head).sub(sh);
                        vec v2 = vec(p_tail).sub(st);
                        vec v3 = vec(p_tail).add(st);
                        addpartquad_col(v0, 0, 0, 255, 245, 200, ha,
                                        v1, 0, 0, 255, 245, 200, ha,
                                        v2, 0, 0, 255, 150, 52,  0,
                                        v3, 0, 0, 255, 150, 52,  0);
                        xtraverts += 4;
                    }
                    else
                    {
                        partverts.add({ p->o.x, p->o.y, p->o.z, 0.0f, 0.0f, cr, cg, cb, ca });
                        partverts.add({ p->d.x, p->d.y, p->d.z, 0.0f, 0.0f, cr, cg, cb, ca });
                        xtraverts += 2;
                    }
                    break;

                case PT_DECAL:
                {
                    sqr *s = S((int)p->o.x, (int)p->o.y);
                    uchar dr = to_part_byte(s->r/127.5f), dg = to_part_byte(s->g/127.5f), db = to_part_byte(s->b/127.5f);
                    uchar da = to_part_byte(max(0.0f, min((p->millis+p->fade - lastmillis)/1000.0f, 0.7f)));
                    vec dx(0, 0, 0), dy(0, 0, 0);
                    loopk(3) if(p->d[k]) { dx[(k+1)%3] = -1; dy[(k+2)%3] = p->d[k]; break; }
                    int o = detrnd((size_t)p, 11);
                    static const float tc[4][2] = { {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f} };
                    vec v0(p->o.x+(-dx.x+dy.x)*pt.sz, p->o.y+(-dx.y+dy.y)*pt.sz, p->o.z+(-dx.z+dy.z)*pt.sz);
                    vec v1(p->o.x+( dx.x+dy.x)*pt.sz, p->o.y+( dx.y+dy.y)*pt.sz, p->o.z+( dx.z+dy.z)*pt.sz);
                    vec v2(p->o.x+( dx.x-dy.x)*pt.sz, p->o.y+( dx.y-dy.y)*pt.sz, p->o.z+( dx.z-dy.z)*pt.sz);
                    vec v3(p->o.x+(-dx.x-dy.x)*pt.sz, p->o.y+(-dx.y-dy.y)*pt.sz, p->o.z+(-dx.z-dy.z)*pt.sz);
                    addpartquad(v0, tc[o%4][0], tc[o%4][1],
                                v1, tc[(o+1)%4][0], tc[(o+1)%4][1],
                                v2, tc[(o+2)%4][0], tc[(o+2)%4][1],
                                v3, tc[(o+3)%4][0], tc[(o+3)%4][1],
                                dr, dg, db, da);
                    xtraverts += 4;
                    break;
                }

                case PT_BULLETHOLE:
                {
                    float blend = max(0.0f, min((p->millis+p->fade - lastmillis)/1000.0f, 1.0f));
                    uchar br = to_part_byte(pt.r*blend), bg = to_part_byte(pt.g*blend), bb = to_part_byte(pt.b*blend), ba = to_part_byte(blend);
                    vec dx(0, 0, 0), dy(0, 0, 0);
                    int tx = 0, ty = 1;
                    loopk(3) if(p->d[k])
                    {
                        dx[(k+1)%3] = -1; dy[(k+2)%3] = p->d[k];
                        if(k<2) { tx = k^1; ty = 2; }
                        break;
                    }
                    vec v0(p->o.x+(-dx.x+dy.x)*pt.sz, p->o.y+(-dx.y+dy.y)*pt.sz, p->o.z+(-dx.z+dy.z)*pt.sz);
                    vec v1(p->o.x+( dx.x+dy.x)*pt.sz, p->o.y+( dx.y+dy.y)*pt.sz, p->o.z+( dx.z+dy.z)*pt.sz);
                    vec v2(p->o.x+( dx.x-dy.x)*pt.sz, p->o.y+( dx.y-dy.y)*pt.sz, p->o.z+( dx.z-dy.z)*pt.sz);
                    vec v3(p->o.x+(-dx.x-dy.x)*pt.sz, p->o.y+(-dx.y-dy.y)*pt.sz, p->o.z+(-dx.z-dy.z)*pt.sz);
                    addpartquad(v0, 0.5f+0.5f*(-dx[tx]+dy[tx]), 0.5f+0.5f*(-dx[ty]+dy[ty]),
                                v1, 0.5f+0.5f*( dx[tx]+dy[tx]), 0.5f+0.5f*( dx[ty]+dy[ty]),
                                v2, 0.5f+0.5f*( dx[tx]-dy[tx]), 0.5f+0.5f*( dx[ty]-dy[ty]),
                                v3, 0.5f+0.5f*(-dx[tx]-dy[tx]), 0.5f+0.5f*(-dx[ty]-dy[ty]),
                                br, bg, bb, ba);
                    xtraverts += 4;
                    break;
                }

                case PT_BLOOD:
                {
                    vec rel(p->o);
                    rel.sub(camera1->o);
                    if(rel.dot(camdir) < -sz * 4.0f) break;

                    int n = detrnd((size_t)p, 4), o = detrnd((size_t)p, 11);
                    float tx = 0.5f*(n&1), ty = 0.5f*((n>>1)&1), tsz = 0.5f;
                    static const int tc[4][2] = { {0, 1}, {1, 1}, {1, 0}, {0, 0} };
                    float bsz = sz;
                    uchar bcr = cr, bcg = cg, bcb = cb;
                    if(modernfx && p->fade > 0)
                    {
                        float life = clamp(float(lastmillis - p->millis) / float(p->fade), 0.0f, 1.0f);
                        bsz = sz * (0.75f + 0.65f * life);
                        float bfade = (life > 0.55f) ? clamp(1.0f - (life - 0.55f) / 0.45f, 0.0f, 1.0f) : 1.0f;
                        bcr = to_part_byte(bfade * (1.0f - pt.r));
                        bcg = to_part_byte(bfade * (1.0f - pt.g));
                        bcb = to_part_byte(bfade * (1.0f - pt.b));
                    }
                    vec v0(p->o.x+(-camright.x+camup.x)*bsz, p->o.y+(-camright.y+camup.y)*bsz, p->o.z+(-camright.z+camup.z)*bsz);
                    vec v1(p->o.x+( camright.x+camup.x)*bsz, p->o.y+( camright.y+camup.y)*bsz, p->o.z+( camright.z+camup.z)*bsz);
                    vec v2(p->o.x+( camright.x-camup.x)*bsz, p->o.y+( camright.y-camup.y)*bsz, p->o.z+( camright.z-camup.z)*bsz);
                    vec v3(p->o.x+(-camright.x-camup.x)*bsz, p->o.y+(-camright.y-camup.y)*bsz, p->o.z+(-camright.z-camup.z)*bsz);
                    addpartquad(v0, tx+tsz*tc[o%4][0], ty+tsz*tc[o%4][1],
                                v1, tx+tsz*tc[(o+1)%4][0], ty+tsz*tc[(o+1)%4][1],
                                v2, tx+tsz*tc[(o+2)%4][0], ty+tsz*tc[(o+2)%4][1],
                                v3, tx+tsz*tc[(o+3)%4][0], ty+tsz*tc[(o+3)%4][1],
                                bcr, bcg, bcb, ca);
                    xtraverts += 4;
                    break;
                }

                case PT_STAIN:
                {
                    float blend = max(0.0f, min((p->millis+p->fade - lastmillis)/1000.0f, 1.0f));
                    uchar sr = to_part_byte(blend*(1-pt.r)), sg = to_part_byte(blend*(1-pt.g)), sb = to_part_byte(blend*(1-pt.b));
                    int n = detrnd((size_t)p, 4), o = detrnd((size_t)p, 11);
                    float tx = 0.5f*(n&1), ty = 0.5f*((n>>1)&1), tsz = 0.5f;
                    static const int tc[4][2] = { {0, 1}, {1, 1}, {1, 0}, {0, 0} };
                    vec dx(0, 0, 0), dy(0, 0, 0);
                    loopk(3) if(p->d[k]) { dx[(k+1)%3] = -1; dy[(k+2)%3] = p->d[k]; break; }
                    vec v0(p->o.x+(-dx.x+dy.x)*pt.sz, p->o.y+(-dx.y+dy.y)*pt.sz, p->o.z+(-dx.z+dy.z)*pt.sz);
                    vec v1(p->o.x+( dx.x+dy.x)*pt.sz, p->o.y+( dx.y+dy.y)*pt.sz, p->o.z+( dx.z+dy.z)*pt.sz);
                    vec v2(p->o.x+( dx.x-dy.x)*pt.sz, p->o.y+( dx.y-dy.y)*pt.sz, p->o.z+( dx.z-dy.z)*pt.sz);
                    vec v3(p->o.x+(-dx.x-dy.x)*pt.sz, p->o.y+(-dx.y-dy.y)*pt.sz, p->o.z+(-dx.z-dy.z)*pt.sz);
                    addpartquad(v0, tx+tsz*tc[o%4][0], ty+tsz*tc[o%4][1],
                                v1, tx+tsz*tc[(o+1)%4][0], ty+tsz*tc[(o+1)%4][1],
                                v2, tx+tsz*tc[(o+2)%4][0], ty+tsz*tc[(o+2)%4][1],
                                v3, tx+tsz*tc[(o+3)%4][0], ty+tsz*tc[(o+3)%4][1],
                                sr, sg, sb, 255);
                    xtraverts += 4;
                    break;
                }
            }

            if(time < 0) pp = &p->next;
            else if(!p->fade || lastmillis-p->millis>p->fade)
            {
                *pp = p->next;
                p->next = parempty;
                parempty = p;
                active_particles = max(0, active_particles - 1);
            }
            else
            {
                if(pt.gr) p->o.z -= ((lastmillis-p->millis)/3.0f)*time/(pt.gr*10000);
                if(pt.type==PT_PART || pt.type==PT_BLOOD)
                {
                    if(modernfx && time > 0)
                    {
                        if(i == PART_SPARK) p->d.mul(max(0.0f, 1.0f - float(time) * 0.0022f));
                        else if(i == PART_SMOKE)
                        {
                            p->d.mul(max(0.0f, 1.0f - float(time) * 0.0032f));
                            p->d.z += float(time) * 0.032f;
                        }
                    }
                    p->o.add(vec(p->d).mul(time/20000.0f));
                    if(OUTBORD((int)p->o.x, (int)p->o.y))
                    {
                        *pp = p->next;
                        p->next = parempty;
                        parempty = p;
                        active_particles = max(0, active_particles - 1);
                        continue;
                    }
                }
                if(pt.type==PT_BLOOD)
                {
                    sqr *s = S((int)p->o.x, (int)p->o.y);
                    if(s->type==SPACE && p->o.z<=s->floor)
                    {
                        *pp = p->next;
                        p->next = parempty;
                        parempty = p;
                        active_particles = max(0, active_particles - 1);
                        newparticle(vec(p->o.x, p->o.y, s->floor+0.005f), vec(0, 0, 1), bloodttl, 8);
                        continue;
                    }
                }
                pp = &p->next;
            }
        }

        switch(pt.type)
        {
            case PT_HUDFLASH:
                flushpartverts(GL_TRIANGLES, pt.tex>=0);
                sethudgunperspective(false);
                break;

            case PT_PART:
            case PT_DECAL:
            case PT_BULLETHOLE:
            case PT_BLOOD:
            case PT_STAIN:
            case PT_FLASH:
                flushpartverts(GL_TRIANGLES, pt.tex>=0);
                break;

            case PT_SHOTLINE:
                flushpartverts(modernfx ? GL_TRIANGLES : GL_LINES, false);
                break;

            case PT_FIREBALL:
                cleanupexplosion();
                break;
        }
        if(pt.tex<0) glEnable(GL_TEXTURE_2D);
    }

    if(typemask & (1 << PT_PART)) render_shell_casings(time, rendered);

    if(rendered)
    {
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glEnable(GL_FOG);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }
}

void particle_emit(int type, int *args, int basetime, int seed, const vec &p)
{
    if(type<0 || type>=MAXPARTYPES) return;
    parttype &pt = parttypes[type];
    if(pt.type==PT_FIREBALL) particle_fireball(type, p);
    else if(pt.type==PT_FLASH || pt.type==PT_HUDFLASH)
    {
        if(lastmillis - basetime < args[0])
            particle_flash(type, args[1]>0 ? args[1]/100.0f : 1.0f, seed%360, p);
    }
    else particle_splash(type, args[0], args[1], p);
}

void particle_flash(int type, float scale, float angle, const vec &p)
{
    angle *= RAD;
    newparticle(p, vec(cosf(angle), sinf(angle), scale), 0, type);
}

void particle_splash(int type, int num, int fade, const vec &p)
{
    if(parttypes[type].type==PT_BLOOD && !blood) return;
    if(fade == 0) fade = 1;
    loopi(num)
    {
        const int radius = 150;
        int x, y, z;
        do
        {
            x = rnd(radius*2)-radius;
            y = rnd(radius*2)-radius;
            z = rnd(radius*2)-radius;
        }
        while(x*x+y*y+z*z>radius*radius);
        vec d((float)x, (float)y, (float)z);
        newparticle(p, d, rnd(fade*3), type);
    }
}

void particle_cube(int type, int num, int fade, int x, int y)
{
    sqr *s = S(x, y);
    const int fc = s->ceil - s->floor + (s->vdelta + 3) / 4;
    const float floor = s->floor - (s->type == FHF ? float(s->vdelta) / 4 : 0);
    if(SOLID(s) || fc < 1) return;
    loopi(num * fc / 12)
    {
        vec p(float(rnd(100)) / 100.0 + x, float(rnd(100)) / 100.0 + y, float(rnd(100) * fc) / 100 + floor), d(0, 0, 0);
        newparticle(p, d, rnd(fade*3), type);
    }
}

VARP(maxtrail, 1, 500, 10000);

void particle_trail(int type, int fade, const vec &s, const vec &e)
{
    vec v;
    float d = e.dist(s, v);
    int steps = clamp(int(d*2), 1, maxtrail);
    v.div(steps);
    vec p = s;
    loopi(steps)
    {
        p.add(v);
        vec tmp((float)(rnd(11)-5), (float)(rnd(11)-5), (float)(rnd(11)-5));
        newparticle(p, tmp, rnd(fade)+fade, type);
    }
}

void particle_fireball(int type, const vec &o)
{
    newparticle(o, vec(0, 0, 0), (int)((parttypes[type].sz-1.0f)*100.0f), type);
}

VARP(bulletbouncesound, 0, 1, 1);
VARP(bullethole, 0, 1, 1);
VARP(bulletholettl, 0, 10000, 30000);
VARP(bulletbouncesoundrad, 0, 15, 1000);

bool addbullethole(dynent *d, const vec &from, const vec &to, float radius, bool noisy, vec *out_pos, vec *out_normal)
{
    if(!bulletholettl || !bullethole) return false;
    vec surface, ray(to);
    ray.sub(from);
    ray.normalize();
    float dist = raycube(from, ray, surface), mag = to.dist(from);
    if(surface.iszero() || (radius>0 && (dist < mag-radius || dist > mag+radius))) return false;
    vec o(from);
    o.add(ray.mul(dist));
    o.add(vec(surface).normalize().mul(0.01f));
    if(out_pos) *out_pos = o;
    if(out_normal) *out_normal = surface;
    newparticle(o, surface, bulletholettl, 7);
    if(noisy && bulletbouncesound && bulletbouncesoundrad && d!=player1 && o.dist(camera1->o) <= bulletbouncesoundrad)
    {
        audiomgr.playsound(o.z < waterlevel ? S_BULLETWATERHIT : S_BULLETHIT, &o, SP_LOW);
    }
    return true;
}

void particle_impact_fx(const vec &pos, const vec &normal, bool underwater)
{
    if(!modernfx)
    {
        particle_splash(PART_SPARK, 5, 200, pos);
        return;
    }

    vec n(normal);
    if(n.iszero()) n = vec(0.0f, 0.0f, 1.0f);
    else n.normalize();

    vec t1, t2;
    t1.orthogonal(n);
    t1.normalize();
    t2.cross(n, t1);
    t2.normalize();

    if(underwater)
    {
        loopi(6)
        {
            vec vel = vec(n).mul(45.0f + float(rnd(55)))
                .add(vec(t1).mul(float(rnd(61) - 30)))
                .add(vec(t2).mul(float(rnd(61) - 30)));
            newparticle(pos, vel, 240 + rnd(180), PART_SMOKE);
        }
        return;
    }

    // Directional sparks bouncing off surface normal
    loopi(7)
    {
        vec vel = vec(n).mul(95.0f + float(rnd(120)))
            .add(vec(t1).mul(float(rnd(161) - 80)))
            .add(vec(t2).mul(float(rnd(161) - 80)));
        newparticle(pos, vel, 140 + rnd(180), PART_SPARK);
    }

    // Soft dust puffs expanding off impact normal
    loopi(3)
    {
        vec vel = vec(n).mul(18.0f + float(rnd(32)))
            .add(vec(t1).mul(float(rnd(41) - 20)))
            .add(vec(t2).mul(float(rnd(41) - 20)));
        newparticle(pos, vel, 340 + rnd(260), PART_SMOKE);
    }
}


VARP(scorch, 0, 1, 1);
VARP(scorchttl, 0, 10000, 30000);

bool addscorchmark(vec &o, float radius)
{
    if(!scorchttl || !scorch) return false;
    if(OUTBORD((int)o.x, (int)o.y)) return false;
    sqr *s = S((int)o.x, (int)o.y);
    if(s->type!=SPACE || o.z-s->floor>radius) return false;
    newparticle(vec(o.x, o.y, s->floor+0.02f), vec(0, 0, 1), scorchttl, 9);
    return true;
}

VARP(shotline, 0, 1, 1);
VARP(shotlinettl, 0, 75, 10000);
VARP(bulletairsound, 0, 1, 1);
VARP(bulletairsoundrad, 0, 15, 1000);
VARP(bulletairsoundsourcerad, 0, 8, 1000);
VARP(bulletairsounddestrad, 0, 8, 1000);

void addshotline(dynent *pl, const vec &from, const vec &to)
{
    if(!shotlinettl || !shotline) return;
    if(pl == player1)
    {
        if(!gunplay_is_enabled()) return;
        // Crisp animated ballistic ribbon tracer from local muzzle
        static int local_tracer_idx = 0;
        local_tracer_idx++;
        int wt = player1->weaponsel ? player1->weaponsel->type : GUN_ASSAULT;
        bool auto_gun = (wt == GUN_ASSAULT || wt == GUN_SUBGUN);
        if(auto_gun && (local_tracer_idx & 1)) return; // every 2nd round on full-auto
        vec dir = vec(to).sub(from);
        float dist = dir.magnitude();
        if(dist < 4.0f) return;
        float ads = gunplay_ads_alpha();
        float side_s = local_weapon_side_sign(wt);
        // Akimbo tightens inward in ADS (~65% lateral) without collapsing to center like single-weapon ironsights
        float lat = (wt == GUN_AKIMBO) ? (0.22f * (1.0f - 0.35f * ads)) : (0.22f * (1.0f - 0.85f * ads));
        float voff = (wt == GUN_AKIMBO) ? (-0.13f * (1.0f - 0.30f * ads)) : (-0.13f * (1.0f - 0.65f * ads));
        vec muzzle = vec(from)
            .add(vec(camdir).mul(2.2f))
            .add(vec(camright).mul(side_s * lat))
            .add(vec(camup).mul(voff));
        vec trace_dir = vec(to).sub(muzzle);
        float trace_dist = trace_dir.magnitude();
        if(trace_dist < 0.5f) return;
        trace_dir.div(trace_dist);
        vec endpt = vec(muzzle).add(vec(trace_dir).mul(min(trace_dist, 64.0f)));
        newparticle(muzzle, endpt, clamp(shotlinettl, 55, 90), 6);
        return;
    }
    bool fx = shotlinettl > 0 && (player1->isspectating() || !multiplayer(NULL)); // allow fx only in spect mode and locally
    if(rnd(3) && !fx) return; // show all shotlines when fx enabled

    int start = (camera1->o.dist(to) <= 10.0f) ? 8 : 5;
    vec unitv;
    float dist = to.dist(from, unitv);
    if(dist < 1) return;
    unitv.div(dist);

    // shotline visuals
    vec o = unitv;
    o.mul(dist/10+start).add(from);
    vec d = unitv;
    d.mul(dist/10*-(10-start-2)).add(to);
    newparticle(o, d, fx ? shotlinettl : min(75, shotlinettl), 6);

    // shotline sound fx
    if(!bulletairsoundrad) return;
    vec fromuv, touv;
    float fd = camera1->o.dist(from, fromuv);
    float td = camera1->o.dist(to, touv);
    if(fd <= (float)bulletairsoundsourcerad || td <= (float)bulletairsounddestrad) return; // ignore nearly fired/detonated shots
    vec soundpos(unitv);
    soundpos.mul(fd/(fd+td)*dist);
    soundpos.add(from);
    if(!bulletairsound || soundpos.dist(camera1->o) > bulletairsoundrad) return; // outside player radius
    audiomgr.playsound(rnd(2) ? S_BULLETAIR1 : S_BULLETAIR2, &soundpos, SP_LOW);
}

