//
// C++ Implementation: bot
//
// Description:
//
// Contains code of the base bot class
//
// Author:  Rick <rickhelmus@gmail.com>
//
//
//

#include "cube.h"
#include "bot.h"

extern int modernbots;

vector<botent *> bots;

extern int triggertime;
extern itemstat itemstats[];

const vec g_vecZero(0, 0, 0);

//Bot class begin

CBot::CBot() :
     m_pMyEnt(NULL), m_iLastBotUpdate(0),
     m_pPrevEnemy(NULL), m_iShootDelay(0), m_iChangeWeaponDelay(0),
     m_iCombatNavTime(0), m_iEnemySearchDelay(0), m_iSawEnemyTime(0),
     m_bCombatJump(false), m_iCombatJumpDelay(0.0f), m_bShootAtFeet(false),
     m_iHuntDelay(0), m_vHuntLocation(g_vecZero), m_vPrevHuntLocation(g_vecZero),
     m_pHuntTarget(NULL), m_fPrevHuntDist(0.0f),
     m_iHuntPauseTime(0), m_iHuntPlayerUpdateTime(0), m_iHuntLastTurnLessTime(0),
     m_iLookAroundDelay(0), m_iLookAroundTime(0), m_iLookAroundUpdateTime(0),
     m_fLookAroundYaw(0.0f), m_bLookLeft(false),
     m_iCheckEnvDelay(0), m_iLastJumpPad(0), m_vPrevOrigin(g_vecZero),
     m_iStuckCheckDelay(0), m_bStuck(false), m_iStuckTime(0),
     m_iStrafeTime(0), m_iStrafeCheckDelay(0), m_iMoveDir(DIR_NONE), m_iSPMoveTime(0),
     m_bCalculatingAStarPath(false), m_vWaterGoal(g_vecZero),
     m_vStuckAnchor(g_vecZero), m_iStuckAnchorTime(0),
     m_vMacroAnchor(g_vecZero), m_iMacroAnchorTime(0), m_iStuckLevel(0),
     m_iUnstickUntil(0), m_iUnstickDir(DIR_NONE), m_fUnstickYaw(0.0f),
     m_iTotalUnsticks(0), m_fTotalDistMoved(0.0f),
     m_iCombatCrouchUntil(0), m_iSteerDir(DIR_NONE), m_iSteerUntil(0),
     m_vLastSeenEnemyPos(g_vecZero), m_iLastSeenEnemyTime(0),
     m_vHeardPos(g_vecZero), m_iHeardTime(0), m_iInvestigateUntil(0),
     m_vCoverPos(g_vecZero), m_iCoverUntil(0), m_iLastNadeThrowTime(-10000),
     m_iBotVariant(0), m_fAimVelYaw(0.0f), m_fAimVelPitch(0.0f),
     m_szTacticalState("NAV"),
     m_iWaypointTime(0), m_pCurrentWaypoint(NULL), m_pCurrentGoalWaypoint(NULL),
     m_vGoal(g_vecZero), m_iFailedWPIdx(0), m_iRandomWaypointTime(0),
     m_fPrevWaypointDistance(0.0f), m_iLookForWaypointTime(0),
     m_iWaypointHeadLastTurnLessTime(0), m_iWaypointHeadPauseTime(0),
     m_bGoToDebugGoal(false), m_eCurrentBotState(STATE_NORMAL), m_pTargetEnt(NULL),
     m_iCheckTeleporterDelay(0), m_iCheckJumppadsDelay(0),
     m_iCheckEntsDelay(0), m_iCheckTriggersDelay(0), m_iAimDelay(0),
     m_fYawToTurn(0.0f), m_fPitchToTurn(0.0f),
     m_pBotSkill(NULL), m_sSkillNr(1), m_bSendC2SInit(false)
{
     loopi(5) m_pPrevWaypoints[i] = NULL;
     loopi(4) { m_FailedWPs[i] = NULL; m_FailedWPTime[i] = 0; }
}

CBot::~CBot()
{
     // Delete all waypoints
     loopi(MAX_MAP_GRIDS)
     {
          loopj(MAX_MAP_GRIDS)
          {
               while (m_WaypointList[i][j].Empty() == false)
                    delete m_WaypointList[i][j].Pop();
          }
     }
}

void CBot::Spawn()
{
    // Init all bot variabeles
    spawnplayer(m_pMyEnt);

     m_pMyEnt->targetyaw = m_pMyEnt->targetpitch = 0.0f;
     m_pMyEnt->enemy = NULL;
     m_pMyEnt->maxspeed = 16.0f;
     m_pMyEnt->pBot = this;

     m_eCurrentBotState = STATE_NORMAL;
     m_iShootDelay = m_iChangeWeaponDelay = 0;
     m_iCheckEnvDelay = 0;
     m_vPrevOrigin = g_vecZero;
     m_iStuckCheckDelay = lastmillis + 250;
     m_bStuck = false;
     m_iStuckTime = 0;
     m_iStrafeTime = m_iStrafeCheckDelay = 0;
     m_iMoveDir = DIR_NONE;

     m_pPrevEnemy = NULL;
     m_iCombatNavTime = 0;
     m_iSPMoveTime = 0;
     m_iEnemySearchDelay = 0;
     m_iSawEnemyTime = 0;
     m_bCombatJump = false;
     m_iCombatJumpDelay = 0;
     m_iHuntDelay = 0;
     m_vHuntLocation = m_vPrevHuntLocation = g_vecZero;
     m_pHuntTarget = NULL;
     m_fPrevHuntDist = 0.0f;
     m_iHuntLastTurnLessTime = m_iHuntPlayerUpdateTime = m_iHuntPauseTime = 0;
     m_iLookAroundDelay = m_iLookAroundTime = m_iLookAroundUpdateTime = 0;
     m_fLookAroundYaw = 0.0f;
     m_bLookLeft = false;

     m_iLastJumpPad = 0;
     m_pTargetEnt = NULL;
     while(!m_UnreachableEnts.Empty()) delete m_UnreachableEnts.Pop();
     m_iCheckTeleporterDelay = m_iCheckJumppadsDelay = 0;
     m_iCheckEntsDelay = 0;
     m_iCheckTriggersDelay = 0;
     m_iLookForWaypointTime = 0;

     m_iAimDelay = 0;
     m_fYawToTurn = m_fPitchToTurn = 0.0f;

     m_vGoal = m_vWaterGoal = g_vecZero;
     m_vStuckAnchor = m_pMyEnt->o;
     m_iStuckAnchorTime = lastmillis;
     m_vMacroAnchor = m_pMyEnt->o;
     m_iMacroAnchorTime = lastmillis;
     m_iStuckLevel = 0;
     m_iUnstickUntil = 0;
     m_iUnstickDir = DIR_NONE;
     m_fUnstickYaw = m_pMyEnt->yaw;
     m_iTotalUnsticks = 0;
     m_fTotalDistMoved = 0.0f;
     m_iCombatCrouchUntil = 0;
     m_iSteerDir = DIR_NONE;
     m_iSteerUntil = 0;
     m_vLastSeenEnemyPos = g_vecZero;
     m_iLastSeenEnemyTime = 0;
     m_vHeardPos = g_vecZero;
     m_iHeardTime = 0;
     m_iInvestigateUntil = 0;
     m_vCoverPos = g_vecZero;
     m_iCoverUntil = 0;
     m_iLastNadeThrowTime = lastmillis - 4000;
     m_iBotVariant = (rnd(2) != 0) ? 1 : 0;
     m_fAimVelYaw = 0.0f;
     m_fAimVelPitch = 0.0f;
     m_szTacticalState = "NAV";
     m_iFailedWPIdx = 0;
     loopi(4) { m_FailedWPs[i] = NULL; m_FailedWPTime[i] = 0; }

     ResetWaypointVars();
}

void CBot::Think()
{
    if (intermission) return;
    // Bot is dead?
    if (m_pMyEnt->state == CS_DEAD)
    {
        if(lastmillis-m_pMyEnt->lastdeath<1200)
        {
            m_pMyEnt->move = 0;
            moveplayer(m_pMyEnt, 1, true);
        }
        else if (!m_arena && lastmillis-m_pMyEnt->lastdeath>5000) Spawn();
        SendBotInfo();
        return;
    }
    CheckItemPickup();
    TLinkedList<unreachable_ent_s*>::node_s *p = m_UnreachableEnts.GetFirst(), *tmp;
    while(p)
    {
        if ((lastmillis - p->Entry->time) > 8000)
        {
            tmp = p;
            p = p->next;
            delete tmp->Entry;
            m_UnreachableEnts.DeleteNode(tmp);
            continue;
        }
        p = p->next;
    }
    vec before_pos = m_pMyEnt->o;
    if (!BotManager.IdleBots())
    {
        MainAI();
        UpdateStuckDetection();
        if (m_iUnstickUntil <= lastmillis)
            BotSteerAroundObstacles();
    }
    else { ResetMoveSpeed(); }
    // Aim to ideal yaw and pitch
    AimToIdeal();
    // Store current location, to see if the bot is stuck
    m_vPrevOrigin = m_pMyEnt->o;
    // Don't check for stuck if the bot doesn't want to move
    if (!m_pMyEnt->move && !m_pMyEnt->strafe) m_iStuckCheckDelay = max(m_iStuckCheckDelay, lastmillis + 100);
    // Move the bot
    moveplayer(m_pMyEnt, 1, true);
    float moved2d = ::Get2DDistance(before_pos, m_pMyEnt->o);
    if(moved2d < 10.0f) m_fTotalDistMoved += moved2d;
    // Update bot info on all clients
    SendBotInfo();
}

void CBot::AimToVec(const vec &o)
{
     m_pMyEnt->targetpitch = atan2(o.z-m_pMyEnt->o.z, GetDistance(o))*180/PI;
     m_pMyEnt->targetyaw = -(float)atan2(o.x - m_pMyEnt->o.x, o.y -
                                         m_pMyEnt->o.y)/PI*180+180;
}

void CBot::AimToIdeal()
{
     if (m_iAimDelay > lastmillis)
          return;

     float MaxXSpeed = RandomFloat(m_pBotSkill->flMinAimXSpeed,
                                   m_pBotSkill->flMaxAimXSpeed);
     float MaxYSpeed = RandomFloat(m_pBotSkill->flMinAimYSpeed,
                                   m_pBotSkill->flMaxAimYSpeed);
     float XOffset = RandomFloat(m_pBotSkill->flMinAimXOffset,
                                 m_pBotSkill->flMaxAimXOffset);
     float YOffset = RandomFloat(m_pBotSkill->flMinAimYOffset,
                                 m_pBotSkill->flMaxAimYOffset);
     float RealXOffset, RealYOffset;
     float AimXSpeed = MaxXSpeed, AimYSpeed = MaxYSpeed;
     float XDiff = fabsf(m_pMyEnt->targetpitch - m_pMyEnt->pitch);
     float YDiff = fabsf(ShortestAngleDiff(m_pMyEnt->targetyaw, m_pMyEnt->yaw));

     const bool navigating = (m_eCurrentBotState != STATE_ENEMY) || (m_iUnstickUntil > lastmillis);

     if (navigating)
     {
          // Clean, jitter-free turning while navigating walls/corridors
          RealXOffset = 0.0f;
          RealYOffset = 0.0f;
          m_fAimVelYaw = 0.0f;
          m_fAimVelPitch = 0.0f;
          AimYSpeed = max(AimYSpeed, 260.0f);
          AimXSpeed = max(AimXSpeed, 200.0f);
     }
     else if (modernbots)
     {
          // Smooth continuous skill-scaled sway (replaces robotic per-frame random snap)
          const float seed = float((int)(size_t)m_pMyEnt % 997) * 0.137f;
          const float x_amp = min(XOffset * 0.065f, 3.8f);
          const float y_amp = min(YOffset * 0.075f, 4.5f);
          RealXOffset = sinf(float(lastmillis) * 0.0042f + seed) * x_amp;
          RealYOffset = cosf(float(lastmillis) * 0.0033f + seed * 1.3f) * y_amp;

          const float dt = max(0.001f, float(BotManager.m_iFrameTime) / 1000.0f);
          const float err_yaw = ShortestAngleDiff(m_pMyEnt->targetyaw + RealYOffset, m_pMyEnt->yaw);
          const float err_pitch = WrapXAngle(m_pMyEnt->targetpitch + RealXOffset) - m_pMyEnt->pitch;
          const float desired_vy = clamp(err_yaw * 9.5f, -MaxYSpeed, MaxYSpeed);
          const float desired_vx = clamp(err_pitch * 9.0f, -MaxXSpeed, MaxXSpeed);
          const float accel = min(1.0f, dt * (11.0f - float(m_sSkillNr) * 1.2f));
          m_fAimVelYaw   += (desired_vy - m_fAimVelYaw) * accel;
          m_fAimVelPitch += (desired_vx - m_fAimVelPitch) * accel;

          float next_yaw = WrapYZAngle(m_pMyEnt->yaw + m_fAimVelYaw * dt);
          float next_pitch = WrapXAngle(m_pMyEnt->pitch + m_fAimVelPitch * dt);
          m_fPitchToTurn = fabsf(err_pitch);
          m_fYawToTurn   = fabsf(err_yaw);
          m_pMyEnt->pitch = next_pitch;
          m_pMyEnt->yaw   = next_yaw;
          return;
     }
     else
     {
          // Skill-based combat aim offset (wrapped cleanly across 0/360)
          if (XOffset)
          {
               float mag = min(XDiff * (XOffset / 100.0f), 12.0f);
               RealXOffset = RandomLong(0, 1) ? mag : -mag;
          }
          else
               RealXOffset = 0.0f;

          if (YOffset)
          {
               float mag = min(YDiff * (YOffset / 100.0f), 14.0f);
               RealYOffset = RandomLong(0, 1) ? mag : -mag;
          }
          else
               RealYOffset = 0.0f;
     }

     if (XDiff >= 1.0f)
          AimXSpeed = (AimXSpeed * (XDiff / 80.0f)) + (AimXSpeed * 0.25f);
     else
          AimXSpeed *= 0.01f;

     if (YDiff >= 1.0f)
          AimYSpeed = (AimYSpeed * (YDiff / 70.0f)) + (AimYSpeed * 0.25f);
     else
          AimYSpeed *= 0.015f;

     float idealPitch = WrapXAngle(m_pMyEnt->targetpitch + RealXOffset);
     float idealYaw = WrapYZAngle(m_pMyEnt->targetyaw + RealYOffset);

     m_fPitchToTurn = fabsf(idealPitch - m_pMyEnt->pitch);
     m_fYawToTurn = fabsf(ShortestAngleDiff(idealYaw, m_pMyEnt->yaw));

     float flIdealPitch = ChangeAngle(AimXSpeed, idealPitch, m_pMyEnt->pitch);
     float flIdealYaw = ChangeAngle(AimYSpeed, idealYaw, m_pMyEnt->yaw);

     m_pMyEnt->pitch = WrapXAngle(flIdealPitch);
     m_pMyEnt->yaw = WrapYZAngle(flIdealYaw);
}

// Function code by Botman
float CBot::ChangeAngle(float speed, float ideal, float current)
{
     float current_180;  // current +/- 180 degrees
     float diff;

     // find the difference in the current and ideal angle
     diff = fabs(current - ideal);

     // speed that we can turn during this frame...
     speed = speed * (float(BotManager.m_iFrameTime)/1000.0f);

     // check if difference is less than the max degrees per turn
     if (diff < speed)
          speed = diff;  // just need to turn a little bit (less than max)

     // check if the bot is already facing the idealpitch direction...
     if (diff <= 0.5f)
          return ideal;

     if ((current >= 180) && (ideal >= 180))
     {
          if (current > ideal)
               current -= speed;
          else
               current += speed;
     }
     else if ((current >= 180) && (ideal < 180))
     {
          current_180 = current - 180;

          if (current_180 > ideal)
               current += speed;
          else
               current -= speed;
     }
     else if ((current < 180) && (ideal >= 180))
     {
          current_180 = current + 180;

          if (current_180 > ideal)
               current += speed;
          else
               current -= speed;
     }
     else  // (current < 180) && (ideal < 180)
     {
          if (current > ideal)
               current -= speed;
          else
               current += speed;
     }


     return current;
}

void CBot::SendBotInfo()
{
     if(lastmillis-m_iLastBotUpdate<40) return;    // don't update faster than 25fps
     m_iLastBotUpdate = lastmillis;
}

float CBot::GetDistance(const vec &o)
{
     return o.dist(m_pMyEnt->o);
}

float CBot::GetDistance(const vec &v1, const vec &v2)
{
     return v2.dist(v1);
}

float CBot::GetDistance(entity *e)
{
     vec v(e->x, e->y, e->z);
     return v.dist(m_pMyEnt->o);
}

bool CBot::SelectGun(int Gun)
{
    if(!m_pMyEnt->weapons[Gun]->selectable()) return false;
    if(m_pMyEnt->weaponsel->reloading || m_pMyEnt->weaponchanging) return false;
    m_pMyEnt->gunselect = Gun;
    if(m_pMyEnt->weaponsel->type != Gun)
    {
        m_pMyEnt->weaponswitch(m_pMyEnt->weapons[Gun]);
        m_iChangeWeaponDelay = lastmillis + 1000;
    }
    return true;
}

bool CBot::IsVisible(entity *e, bool CheckPlayers)
{
     vec v(e->x, e->y, e->z);
     return ::IsVisible(m_pMyEnt->o, v, (CheckPlayers) ? m_pMyEnt : NULL);
}

bool CBot::IsVisible(vec o, int Dir, float flDist, bool CheckPlayers, float *pEndDist, bool CheckClips)
{
     vec angles, end, forward, right, up;
     traceresult_s tr;

     end = o;
     angles = GetViewAngles();
     angles.x = 0;

     if (Dir & UP)
          angles.x = WrapXAngle(angles.x + 45.0f);
     else if (Dir & DOWN)
          angles.x = WrapXAngle(angles.x - 45.0f);

     if ((Dir & FORWARD) || (Dir & BACKWARD))
     {
          if (Dir & BACKWARD)
               angles.y = WrapYZAngle(angles.y + 180.0f);

          if (Dir & LEFT)
          {
               if (Dir & FORWARD)
                    angles.y = WrapYZAngle(angles.y - 45.0f);
               else
                    angles.y = WrapYZAngle(angles.y + 45.0f);
          }
          else if (Dir & RIGHT)
          {
               if (Dir & FORWARD)
                    angles.y = WrapYZAngle(angles.y + 45.0f);
               else
                    angles.y = WrapYZAngle(angles.y - 45.0f);
          }
     }
     else if (Dir & LEFT)
          angles.y = WrapYZAngle(angles.y - 90.0f);
     else if (Dir & RIGHT)
          angles.y = WrapYZAngle(angles.y + 90.0f);
     else if (Dir & UP)
          angles.x = WrapXAngle(angles.x + 90.0f);
     else if (Dir & DOWN)
          angles.x = WrapXAngle(angles.x - 90.0f);

     AnglesToVectors(angles, forward, right, up);

     forward.mul(flDist);
     end.add(forward);

     TraceLine(o, end, m_pMyEnt, CheckPlayers, &tr, false, CheckClips);

     if (pEndDist)
          *pEndDist = GetDistance(o, tr.end);

     return !tr.collided;
}

void CBot::SetMoveDir(int iMoveDir, bool add)
{
     if (iMoveDir & FORWARD)
          m_pMyEnt->move = 1;
     else if (iMoveDir & BACKWARD)
          m_pMyEnt->move = -1;
     else if (!add)
          m_pMyEnt->move = 0;

     if (iMoveDir & LEFT)
          m_pMyEnt->strafe = 1;
     else if (iMoveDir & RIGHT)
          m_pMyEnt->strafe = -1;
     else if (!add)
          m_pMyEnt->strafe = 0;

     if (iMoveDir & UP)
          m_pMyEnt->jumpnext = true;
}

// Used when switching to another task/state
void CBot::ResetCurrentTask()
{
     switch (m_eCurrentBotState)
     {
     case STATE_ENEMY:
          m_pMyEnt->enemy = NULL;
          m_pTargetEnt = NULL;
          m_iCombatNavTime = m_iMoveDir = 0;
          m_bCombatJump = false;
          m_vGoal = g_vecZero;
          break;
     case STATE_ENT:
          m_pTargetEnt = NULL;
          m_vGoal = g_vecZero;
          break;
     case STATE_SP:
          m_iSPMoveTime = m_iMoveDir = 0;
          m_pTargetEnt = NULL;
          m_vGoal = g_vecZero;
          break;
     case STATE_NORMAL:
          m_iStrafeTime = m_iMoveDir = 0;
          break;
     default:
          break;
     }
}

// Bot class end
