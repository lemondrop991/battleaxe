
#include "core.h"

NPC::NPC(const char *className, const char *modelName, float maxHealth, float maxSpeed, int team)
{
	NewNPCSetting();

	m_iEntity = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));

	if (FNullEnt(m_iEntity))
		return;

	pev = VARS(m_iEntity);
	pev->classname = ALLOC_STRING(className);
	pev->model = MAKE_STRING(modelName);

	pev->flags |= FL_MONSTER;

	pev->movetype = MOVETYPE_NOCLIP;
	pev->solid = SOLID_SLIDEBOX;
	pev->takedamage = DAMAGE_NO;
	pev->deadflag = DEAD_DEAD;
	pev->max_health = maxHealth;
	pev->gravity = 1.0f;
	pev->maxspeed = maxSpeed;

	SET_MODEL(m_iEntity, (char *)STRING(pev->model));
	pev->modelindex = PRECACHE_MODEL((char*)STRING(pev->model));
	pev->framerate = 1.0;
	pev->frame = 0;

	m_npcSize[0] = Vector(-16.0f, -16.0f, -36.0f);
	m_npcSize[1] = Vector(16.0f, 16.0f, 36.0f);

	m_npcTeam = team;

	MF_ExecuteForward(g_callAddNPC, (cell)ENTINDEX(m_iEntity));
}

void NPC::Remove()
{
	m_workNPC = false;

	SetUpNPCWeapon("null");

	ReleaseHookFunction(this);

	if (pev != null && !FNullEnt(m_iEntity) && pvData == m_iEntity->pvPrivateData)
	{
		SetEntityAction(ENTINDEX(m_iEntity), -1, -1);
		REMOVE_ENTITY(m_iEntity);
	}
}

void NPC::NewNPCSetting(void)
{
	pev = null;
	m_iEntity = null;
	pvData = null;
	vtable = null;
	vFcTraceAttack = null;
	vFcTakeDamage = null;

	m_needRemove = false;
	m_workNPC = false;
	m_nextThinkTime = gpGlobals->time + 999.9f;
	m_pmodel = null;
	m_weaponModel = null;


	BaseSequence();
#ifdef NON_WORK_ON_NONPLAYER_ENTITY
	m_gaitSequence[AS_IDLE] = -1;
	m_gaitSequence[AS_MOVE] = -1;
#endif

	m_needFootStep = true;

	m_findEnemyMode = 1;
	m_bloodColor = BLOOD_COLOR_RED;
	m_damageMultiples = 1.0f;
	m_missArmor = false;

	m_addFrags = 0;
	m_addMoney = 0;
	m_deadRemoveTime = 5.0f;

	m_attackDamage = 20.0f;
	m_attackCount = 1;
	m_attackDistance = 64.0f;
	m_attackDelayTime = 3.1f;

	m_npcTeam = -1;
	m_npcClass = -1;
	ResetNPC();
}

void NPC::ResetNPC(void)
{
	m_enemy = null;
	m_enemyUpdateTime = -1.0f;
	m_lastEnemyOrigin = nullvec;
	m_lastEnemySeenTime = -1.0f;
	m_moveTargetEntity = null;
	m_followEntity = null;

	m_lookAt = nullvec;
	m_destOrigin = nullvec;
	m_moveSpeed = 0.0f;
	m_worldClipVerticalVelocity = 0.0f;
	m_jumpAction = false;

	m_deadActionTime = -1.0f;
	m_changeActionTime = -1.0f;
	m_setFootStepSoundTime = -1.0f;

	m_directBlockedUntil = -1.0f;
	m_directMove = false;
	m_directClear = false;
	m_directCheckTime = -1.0f;
	m_navMeshMove = false;
	m_navPathCount = 0;
	m_navPathIndex = 0;
	m_navPathTime = -1.0f;
	m_idleTarget = nullvec;
	m_idleNextTime = -1.0f;
	m_waitLadderTime = -1.0f;

	m_asTime = 0.0f;

	m_attackCountCheck = 0;
	m_attackTime = 0.0f;
	m_attackCountTime = 0.0f;

	m_checkStuckTime = -1.0f;
	m_prevOrigin = nullvec;

	m_npcAS = ASC_IDLE;
	m_task = TASK_BASE;

	m_iDamage = false;

	m_enemyAPI = null;

	DeleteSearchNodes();
}

void NPC::Think(void)
{
	if (!g_swnpcRun || !g_navMesh.IsLoaded())
		return;

	if (!m_workNPC)
		return;

	if (MF_ExecuteForward(g_callThink_Pre, (cell)ENTINDEX(m_iEntity)))
		return;

	float nextThinkTime = 1.0f / 10.0f;
	nextThinkTime *= (IS_DEDICATED_SERVER() ? 1.5f : 1);
	nextThinkTime *= ((g_npcManager->g_SwNPCNum > 32 ? 1.5f : 1));

	m_frameInterval = gpGlobals->time - m_lastThinkTime;
	m_lastThinkTime = gpGlobals->time;
	m_nextThinkTime = gpGlobals->time + nextThinkTime;

	if (!IsAlive(m_iEntity))
	{
		if (m_deadActionTime == -1.0f)
		{
			m_deadActionTime = gpGlobals->time + m_deadRemoveTime;
			m_changeActionTime = -1.0f;
			m_setFootStepSoundTime = gpGlobals->time + m_deadRemoveTime;

			pev->velocity = nullvec;
			m_worldClipVerticalVelocity = 0.0f;
			pev->takedamage = DAMAGE_NO;
			pev->solid = SOLID_NOT;

			m_npcAS |= ASC_DEAD;
			PlayNPCSound(NS_DEAD);
		}
		else if (m_changeActionTime <= gpGlobals->time)
				pev->deadflag = DEAD_DEAD;

		if (m_deadActionTime <= gpGlobals->time)
			m_needRemove = true;
	}
	else
	{
		NPCAi();

		if (CVAR_GET_FLOAT("npc_debug") >= 1.0f && IsValidPlayer(g_hostEntity) && g_npcManager->g_debugNPC == this)
			DebugModeMsg();
	}
	NPCAction();

	pev->nextthink = m_nextThinkTime;
	MF_ExecuteForward(g_callThink_Post, (cell)ENTINDEX(m_iEntity));
}

void NPC::Spawn(Vector origin)
{
	pev->solid = SOLID_SLIDEBOX;
	// Keep normal floor collision during spawn placement. Switch to noclip
	// only after DROP_TO_FLOOR and navmesh/world-floor snapping are complete.
	pev->movetype = MOVETYPE_PUSHSTEP;
	m_worldClipVerticalVelocity = 0.0f;
	pev->takedamage = DAMAGE_AIM;
	pev->deadflag = DEAD_NO;
	pev->health = pev->max_health;
	pev->fixangle = true;

	m_crouchAction = false;
	m_crouchDelayTime = gpGlobals->time;
	SetNPCSize();
	SET_ORIGIN(m_iEntity, origin);
	m_pmodel = null;

	DROP_TO_FLOOR(m_iEntity);

	const swnav::Point spawnFoot = { pev->origin.x, pev->origin.y, pev->origin.z + pev->mins.z };
	swnav::Point spawnFloor;
	if (g_navMesh.ProjectPoint(spawnFoot, spawnFloor, 16.0f, 48.0f))
	{
		pev->origin.z = spawnFloor.z - pev->mins.z;
		SET_ORIGIN(m_iEntity, pev->origin);
		pev->flags |= FL_ONGROUND;
		pev->groundentity = INDEXENT(0);
	}
	else
	{
		// A spawn can be valid even when its floor was filtered out of the
		// navmesh. Use a vertical hull trace as a spawn-only floor fallback.
		TraceResult floorTrace;
		TraceHull(pev->origin, pev->origin - Vector(0.0f, 0.0f, 4096.0f),
			ignore_monsters, human_hull, m_iEntity, &floorTrace);
		if (!floorTrace.fStartSolid && !floorTrace.fAllSolid && floorTrace.flFraction < 1.0f)
		{
			SET_ORIGIN(m_iEntity, floorTrace.vecEndPos);
			pev->flags |= FL_ONGROUND;
			pev->groundentity = FNullEnt(floorTrace.pHit) ? INDEXENT(0) : floorTrace.pHit;
		}
	}

	pev->movetype = MOVETYPE_NOCLIP;
	pev->velocity = nullvec;

	CheckEntityStuck(pev->origin, true);

	pev->animtime = gpGlobals->time;
	pev->nextthink = m_nextThinkTime = gpGlobals->time + 0.05f;
	m_frameInterval = gpGlobals->time;

	m_iDamage = false;
	SetEntityAction(ENTINDEX(m_iEntity), m_npcTeam, 1);

	m_workNPC = true;
}

void NPC::NPCAi(void)
{
	m_npcAS = ASC_IDLE;
	m_moveSpeed = 0.0f;
	m_deadActionTime = -1.0f;
	m_destOrigin = nullvec;

	FindEnemy();
	NPCTask();

	if (m_iDamage)
	{
		m_changeActionTime = -1.0f;
		m_setFootStepSoundTime = gpGlobals->time + 2.0f;
		m_npcAS |= ASC_DAMAGE;
		m_iDamage = false;
	}
}

void NPC::NPCAction(void)
{
	FacePosition();
	MoveAction();

	ChangeAnim();
}

void NPC::NPCTask(void)
{
	if (m_task & TASK_ENEMY)
		TaskEnemy();
	else if (m_task & TASK_MOVETOTARGET)
		TaskMoveTarget();
	else
		TaskBase();
}

void NPC::TaskBase(void)
{
	if (!FNullEnt(m_followEntity))
	{
		TaskB_FollowEntity();
		return;
	}

	if (!g_navMesh.IsLoaded())
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
		return;
	}

	if (m_idleNextTime <= gpGlobals->time || m_idleTarget == nullvec)
	{
		const Vector foot = GetBottomOrigin(m_iEntity);
		const swnav::Point centre = { foot.x, foot.y, foot.z };
		swnav::Point randomPoint;
		if (g_navMesh.RandomPointAround(centre, 512.0f, randomPoint))
		{
			m_idleTarget = Vector(randomPoint.x, randomPoint.y, randomPoint.z + 36.0f);
			m_navPathTime = -1.0f;
			m_navPathCount = 0;
			m_navPathIndex = 1;
			m_idleNextTime = gpGlobals->time + RANDOM_FLOAT(5.0f, 10.0f);
		}
		else
			m_idleNextTime = gpGlobals->time + 2.0f;
	}

	if (m_idleTarget != nullvec && NavigateByMesh(m_idleTarget))
		return;

	m_destOrigin = pev->origin;
	m_moveSpeed = 0.0f;
}

void NPC::TaskEnemy(void)
{
	if (FNullEnt(m_enemy) || !IsAlive(m_enemy))
	{
		SetEnemy(null);
		return;
	}

	// Enemies are tracked continuously, even through walls and outside the NPC's
	// field of view. Navigation always uses the target's current live position.
	m_lastEnemyOrigin = GetEntityOrigin(m_enemy);
	m_lastEnemySeenTime = gpGlobals->time;
	NavigateToEntity(m_enemy, (m_attackDistance > 8.0f) ? (m_attackDistance - 8.0f) : 0.0f);
	if (IsEnemyViewable(m_enemy))
		AttackAction();
}

void NPC::TaskMoveTarget(void)
{
	if (FNullEnt(m_moveTargetEntity) || !IsAlive(m_moveTargetEntity))
		return;

	const float stopDistance = (m_attackDistance > 8.0f) ? (m_attackDistance - 8.0f) : 0.0f;
	NavigateToEntity(m_moveTargetEntity, stopDistance);

	if (GetDistance(pev->origin, GetEntityOrigin(m_moveTargetEntity)) <= m_attackDistance &&
		IsEnemyViewable(m_moveTargetEntity))
		SetEnemy(m_moveTargetEntity);
}

void NPC::TaskB_FollowEntity(void)
{
	if (FNullEnt(m_followEntity) || !IsAlive(m_followEntity))
	{
		m_followEntity = null;
		m_directMove = false;
		return;
	}

	NavigateToEntity(m_followEntity, 72.0f);
}

void NPC::FindEnemy(void)
{
	if (!FNullEnt(m_enemyAPI) && IsAlive(m_enemyAPI))
	{
		SetEnemy(m_enemyAPI);
		return;
	}

	if (m_enemyUpdateTime > gpGlobals->time)
		return;

	m_enemyUpdateTime = gpGlobals->time + 0.3f;
	ResetCheckEnemy();

	for (int i = 0; i < m_checkEnemyNum; i++)
	{
		edict_t *candidate = m_checkEnemy[i];
		if (FNullEnt(candidate) || !IsAlive(candidate))
			continue;
		// Target selection is not visibility-gated: the NPC always knows the
		// position of every valid opposing player/NPC it can acquire.
		SetEnemy(candidate);
		return;
	}

	// Keep a valid target indefinitely. TaskEnemy refreshes its live origin
	// every think, so line-of-sight loss never discards enemy information.
	if (!FNullEnt(m_enemy) && IsAlive(m_enemy))
		return;

	if (!FNullEnt(m_enemy))
		SetEnemy(null);
}

void NPC::ResetCheckEnemy(void)
{
	int i, y, z;
	edict_t* entity = null;
	m_checkEnemyNum = 0;
	for (i = 0; i < checkEnemyNum; i++)
	{
		m_allEnemy[i] = null;
		m_allEnemyDistance[i] = 9999.9f;

		m_checkEnemy[i] = null;
		m_checkEnemyDistance[i] = 9999.9f;
	}

	for (i = 0; i < gpGlobals->maxClients; i++)
	{
		entity = INDEXENT(i + 1);
		if (!IsAlive(entity) || GetTeam(entity) == m_npcTeam || m_iEntity == entity)
			continue;

		m_allEnemy[m_checkEnemyNum] = entity;
		m_allEnemyDistance[m_checkEnemyNum] = GetEntityDistance(entity);
		m_checkEnemyNum++;
	}

	for (i = 0; i < MAX_NPC; i++)
	{
		NPC* npc = g_npcManager->IsSwNPCForNum(i);
		if (npc == null)
			continue;

		entity = npc->m_iEntity;
		if (FNullEnt(entity) || !IsAlive(entity) || GetTeam(entity) == m_npcTeam)
			continue;

		if (entity->v.effects & EF_NODRAW || entity->v.takedamage == DAMAGE_NO)
			continue;

		m_allEnemy[m_checkEnemyNum] = entity;
		m_allEnemyDistance[m_checkEnemyNum] = GetEntityDistance(entity);
		m_checkEnemyNum++;
	}

	for (i = 0; i < m_checkEnemyNum; i++)
	{
		for (y = 0; y < m_checkEnemyNum; y++)
		{
			if (m_allEnemyDistance[i] > m_checkEnemyDistance[y])
				continue;

			if (m_allEnemyDistance[i] == m_checkEnemyDistance[y])
			{
				if (GetDistance(pev->origin, GetEntityOrigin(m_allEnemy[i])) >
					GetDistance(pev->origin, GetEntityOrigin(m_checkEnemy[y])))
					continue;
			}

			for (z = m_checkEnemyNum - 1; z >= y; z--)
			{
				if (z == m_checkEnemyNum - 1)
					continue;

				if (m_checkEnemy[z] != null && (z + 1) < checkEnemyNum)
				{
					m_checkEnemy[z + 1] = m_checkEnemy[z];
					m_checkEnemyDistance[z + 1] = m_checkEnemyDistance[z];
				}
			}

			m_checkEnemy[y] = m_allEnemy[i];
			m_checkEnemyDistance[y] = m_allEnemyDistance[i];

			break;
		}
	}
}

void NPC::SetEnemy(edict_t *entity)
{
	if (FNullEnt(entity) || !IsAlive(entity))
	{
		m_enemy = null;
		m_task &= ~TASK_ENEMY;
		m_enemyUpdateTime = -1.0f;
		return;
	}
	SetMoveTarget(null);
	m_enemy = entity;
	m_lastEnemyOrigin = GetEntityOrigin(entity);
	m_lastEnemySeenTime = gpGlobals->time;
	m_task |= TASK_ENEMY;
	m_enemyUpdateTime = gpGlobals->time + 1.5f;
}

void NPC::SetMoveTarget(edict_t *entity)
{
	if (FNullEnt(entity) || !IsAlive(entity))
	{
		m_moveTargetEntity = null;
		m_task &= ~TASK_MOVETOTARGET;
		m_enemyUpdateTime = -1.0f;
		return;
	}
	SetEnemy(null);
	m_moveTargetEntity = entity;
	m_task |= TASK_MOVETOTARGET;
	m_enemyUpdateTime = gpGlobals->time + 0.3f;
}

float NPC::GetEntityDistance(edict_t *entity)
{
	return FNullEnt(entity) ? 9999.9f : GetDistance(pev->origin, GetEntityOrigin(entity));
}

Vector NPC::GetBaseSizeOrigin(void)
{
	return GetBottomOrigin(m_iEntity) + Vector (0, 0, 36);
}

void NPC::AttackAction(void)
{
	if (FNullEnt(m_enemy) || !IsAlive(m_enemy))
		return;

	if (GetDistance(pev->origin, GetEntityOrigin(m_enemy)) > m_attackDistance)
		return;

	m_moveSpeed = 0.0f;

	TraceResult tr;

	if ((m_attackTime + m_attackDelayTime) <= gpGlobals->time)
	{
		TraceLine(pev->origin, GetEntityOrigin (m_enemy), dont_ignore_monsters, ignore_glass, m_iEntity, &tr);
		if (FNullEnt (tr.pHit))
			return;

		m_attackTime = gpGlobals->time;
		m_attackCountCheck = m_attackCount;
	}

	if (m_attackCountCheck > 0 && m_attackCountTime <= gpGlobals->time)
	{
		m_attackCountTime = gpGlobals->time + (1.0f / m_attackCount);

		m_npcAS |= ASC_ATTACK;
		m_changeActionTime = -1.0f;
		m_setFootStepSoundTime = gpGlobals->time + 2.0f;
		PlayNPCSound(NS_ATTACK);

		const Vector vecDir = gpGlobals->v_forward + RANDOM_FLOAT(-1, 1) * 0.15 * gpGlobals->v_right + RANDOM_FLOAT(-1, 1) * 0.15 * gpGlobals->v_up;

		Vector vecAng;
		VEC_TO_ANGLES(GetEntityOrigin(m_enemy) - pev->origin, vecAng);
		vecAng.x *= -1.0f;
		MakeVectors(vecAng);
		const Vector aimDest = pev->origin + gpGlobals->v_forward * (m_attackDistance + 1);

		TraceLine(pev->origin, aimDest, dont_ignore_monsters, dont_ignore_glass, m_iEntity, &tr);
		TraceAttack(tr.pHit, m_iEntity, m_attackDamage, vecDir, &tr, 0);

		m_attackCountCheck--;
		if (m_attackCountCheck == 0)
			m_attackTime = gpGlobals->time;
	}

	return;
}

bool NPC::IsEnemyViewable(edict_t *entity)
{
	if (FNullEnt(entity) || !IsAlive(entity))
		return false;

	if (entity->v.takedamage == DAMAGE_NO)
		return false;

	TraceResult tr;
	TraceLine(pev->origin, GetEntityOrigin (entity), ignore_monsters, ignore_glass, m_iEntity, &tr);
	if (tr.pHit == ENT(entity) || tr.flFraction >= 1.0f)
		return true;

	return false;
}

void NPC::FacePosition(void)
{
	Vector direction = m_lookAt;
	VEC_TO_ANGLES((m_lookAt - pev->origin), direction);
	direction.x *= -1.0f;

	direction.x = 360.0f / 65536.0f * (static_cast <int> ((direction.x + 180.0f) * (65536.0f / 360.0f)) & 65535) - 180.0f;
	direction.y = 360.0f / 65536.0f * (static_cast <int> ((direction.y + 180.0f) * (65536.0f / 360.0f)) & 65535) - 180.0f;
	direction.z = 0.0f;

	pev->angles = direction;
	pev->angles.x = 0.0f;
}

void NPC::MoveAction(void)
{
	if (m_waitLadderTime > gpGlobals->time)
		return;

	if (pev->movetype != MOVETYPE_NOCLIP)
	{
		pev->movetype = MOVETYPE_NOCLIP;
		m_setFootStepSoundTime = gpGlobals->time;
	}

	const float oldSpeed = pev->speed;
	pev->velocity.x = 0.0f;
	pev->velocity.y = 0.0f;
	if (m_moveSpeed == 0.0f || !IsAlive(m_iEntity))
	{
		pev->speed = 0.0f;
		return;
	}

	Vector crouchSize = m_npcSize[1];
	if (!m_crouchAction && (pev->flags & FL_DUCKING) && m_crouchDelayTime < gpGlobals->time)
	{
		pev->flags &= ~FL_DUCKING;
		SetNPCSize();
		if (CheckEntityStuck(pev->origin))
			m_crouchAction = true;
	}
	if (m_crouchAction && !(pev->flags & FL_DUCKING))
	{
		crouchSize.z = 0.0f;
		SetNPCSize(m_npcSize[0], crouchSize);
		pev->flags |= FL_DUCKING;
		m_crouchDelayTime = gpGlobals->time + 0.5f;
	}

	if (m_jumpAction)
	{
		m_npcAS |= ASC_JUMP;
		m_worldClipVerticalVelocity = 270.0f + ((pev->flags & FL_DUCKING) ? 36.0f : 32.0f);
		m_crouchAction = true;
		m_jumpAction = false;
	}

	const bool onFloor = IsOnFloor(m_iEntity);
	const float trueSpeed = m_moveSpeed;
	CheckStuck(oldSpeed);
	pev->speed = m_moveSpeed;
	if (onFloor && trueSpeed > 10.0f)
	{
		m_npcAS |= ASC_MOVE;
		if (trueSpeed >= pev->maxspeed / 2)
			m_setFootStepSoundTime = gpGlobals->time;
	}
}


// The NPC keeps a normal solid entity box, but its own movement does not trace
// against the world BSP. Other solid entities are still checked explicitly.
namespace
{
	void TraceNPCStepHull(edict_t *self, const Vector &from, const Vector &to, int traceFlags, TraceResult &tr);

	bool NPCOverlapsSolidEntity(edict_t *self, const Vector &origin)
	{
		const Vector mins = origin + self->v.mins;
		const Vector maxs = origin + self->v.maxs;

		for (int i = 1; i < gpGlobals->maxEntities; i++)
		{
			edict_t *other = INDEXENT(i);
			// BSP brushes are checked with their real collision hull in the
			// movement resolver. Their world-space AABBs are too coarse here:
			// treating a brush's entire bounds as solid traps NPCs on its edge.
			if (FNullEnt(other) || other == self || other->v.solid < SOLID_BBOX ||
				other->v.solid == SOLID_BSP)
				continue;

			// SwNPCs use their own movement solver and are updated on separate
			// think ticks. Making them hard blockers for one another creates a
			// reciprocal deadlock: one NPC can only leave a ledge when another
			// pushes into it, then the second NPC inherits the same blockage.
			// Keep collision against players and non-SwNPC entities, but allow
			// registered SwNPCs to pass through one another.
			if (g_npcManager != null && g_npcManager->IsSwNPC(other) != null)
				continue;

			if (maxs.x <= other->v.absmin.x || mins.x >= other->v.absmax.x ||
				maxs.y <= other->v.absmin.y || mins.y >= other->v.absmax.y ||
				maxs.z <= other->v.absmin.z || mins.z >= other->v.absmax.z)
				continue;

			return true;
		}

		return false;
	}

	bool IsWalkableStepSurface(const TraceResult &tr);

	// A downward monster-hull trace follows world and BSP entity surfaces.
	// Starting one step height above the candidate lets the NPC climb a curb
	// and remain supported while walking across func_button / func_wall tops.
	// Sample the actual foot footprint instead of a single center hull.
	// Bridge planks can have small air seams that are narrower than the NPC;
	// one ray may fall through a seam even though the remaining footprint is
	// still supported. As with target support, use center plus four inner corners.
	bool FindWalkableSupport(edict_t *self, const Vector &candidate, const Vector &previous,
		Vector &supported)
	{
		const float stepHeight = 17.0f;
		const float maxDrop = 32.0f;

		// First sweep the complete standing hull down onto the highest surface
		// that can physically support it. Point rays can all land in narrow
		// plank seams even when the NPC's full footprint overlaps the planks or
		// a support beam. The hull trace naturally keeps the NPC on a thin
		// brush until its entire footprint has cleared that brush.
		TraceResult hullSupport;
		TraceNPCStepHull(self, candidate + Vector(0.0f, 0.0f, stepHeight),
			candidate - Vector(0.0f, 0.0f, maxDrop), ignore_monsters, hullSupport);
		if (!hullSupport.fStartSolid && !hullSupport.fAllSolid &&
			hullSupport.flFraction < 1.0f && IsWalkableStepSurface(hullSupport))
		{
			const float rise = hullSupport.vecEndPos.z - previous.z;
			if (rise <= stepHeight + 0.5f && rise >= -maxDrop)
				{
				supported = hullSupport.vecEndPos;
				return true;
			}
		}

		const float minX = candidate.x + self->v.mins.x + 2.0f;
		const float maxX = candidate.x + self->v.maxs.x - 2.0f;
		const float minY = candidate.y + self->v.mins.y + 2.0f;
		const float maxY = candidate.y + self->v.maxs.y - 2.0f;
		const float sampleX[5] = {
			candidate.x, minX, maxX, minX, maxX
		};
		const float sampleY[5] = {
			candidate.y, minY, minY, maxY, maxY
		};

		const float startZ = candidate.z + self->v.maxs.z + 2.0f;
		const float endZ = candidate.z + self->v.mins.z - maxDrop;
		float floorHeights[5];
		int supportCount = 0;

		for (int sample = 0; sample < 5; sample++)
		{
			TraceResult tr;
			const Vector rayStart(sampleX[sample], sampleY[sample], startZ);
			const Vector rayEnd(sampleX[sample], sampleY[sample], endZ);
			TraceLine(rayStart, rayEnd, ignore_monsters, ignore_glass, self, &tr);

			if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f ||
				!IsWalkableStepSurface(tr))
				continue;

			const float floorOriginZ = tr.vecEndPos.z - self->v.mins.z;
			const float rise = floorOriginZ - previous.z;
			if (rise > stepHeight + 0.5f || rise < -maxDrop)
				continue;

			int insert = supportCount;
			while (insert > 0 && floorHeights[insert - 1] > floorOriginZ)
			{
				floorHeights[insert] = floorHeights[insert - 1];
				insert--;
			}
			floorHeights[insert] = floorOriginZ;
			supportCount++;
		}

		if (supportCount <= 0)
			return false;

		// Use the lower median. When the footprint is transitioning off a
		// raised brush, one trailing corner can still see its top while most
		// of the NPC is already supported by the lower plank/ramp.
		supported = candidate;
		supported.z = floorHeights[(supportCount - 1) / 2];
		return true;
	}

	// Fallback for very small synthetic bridge seams. Brush tops are handled by
	// FindWalkableSupport/TryStepOntoBrushEntity, not by this nearest-poly snap.
	bool FindNavMeshSupport(edict_t *self, const Vector &candidate, Vector &supported,
		float verticalRange = 12.0f, float maxRise = 17.5f, float maxDrop = 32.0f)
	{
		const float minX = candidate.x + self->v.mins.x + 2.0f;
		const float maxX = candidate.x + self->v.maxs.x - 2.0f;
		const float minY = candidate.y + self->v.mins.y + 2.0f;
		const float maxY = candidate.y + self->v.maxs.y - 2.0f;
		const float sampleX[5] = {
			candidate.x, minX, maxX, minX, maxX
		};
		const float sampleY[5] = {
			candidate.y, minY, minY, maxY, maxY
		};

		const float candidateFootZ = candidate.z + self->v.mins.z;
		float floorHeights[5];
		int floorCount = 0;
		for (int sample = 0; sample < 5; sample++)
		{
			const swnav::Point foot = { sampleX[sample], sampleY[sample], candidateFootZ };
			swnav::Point floor;
			if (!g_navMesh.ProjectPoint(foot, floor, 8.0f, verticalRange))
				continue;

			const float rise = floor.z - candidateFootZ;
			if (rise > maxRise || rise < -maxDrop)
				continue;

			int insert = floorCount;
			while (insert > 0 && floorHeights[insert - 1] > floor.z)
			{
				floorHeights[insert] = floorHeights[insert - 1];
				insert--;
			}
			floorHeights[insert] = floor.z;
			floorCount++;
		}

		if (floorCount <= 0)
			return false;

		// Match physical support selection so a single sample on a raised
		// brush cannot keep the entire NPC suspended above the lower surface.
		supported = candidate;
		supported.z = floorHeights[(floorCount - 1) / 2] - self->v.mins.z;
		return true;
	}

	// Trace the actual NPC hull so both world curbs and SOLID_BSP entities
	// can trigger a step. Ordinary movement remains world-noclip; this probe is
	// only used to recognize a low riser and move onto its top.
	void TraceNPCStepHull(edict_t *self, const Vector &from, const Vector &to, int traceFlags, TraceResult &tr)
	{
		const float start[3] = { from.x, from.y, from.z };
		const float end[3] = { to.x, to.y, to.z };
		tr.pHit = null;
		g_engfuncs.pfnTraceMonsterHull(self, start, end, traceFlags, self, &tr);
	}

	bool IsWorldOrBrushStepSurface(edict_t *entity)
	{
		return FNullEnt(entity) || entity == INDEXENT(0) || entity->v.solid == SOLID_BSP;
	}

	bool IsWalkableStepSurface(const TraceResult &tr)
	{
		return tr.vecPlaneNormal.z > 0.5f &&
			(FNullEnt(tr.pHit) || tr.pHit == INDEXENT(0) || tr.pHit->v.solid == SOLID_BSP);
	}

	// Tests whether any part of the NPC's horizontal hull still overlaps a
	// brush's world-space bounds. Use the full footprint rather than the
	// origin: a 32-unit NPC can still overlap a thin button after its center
	// has crossed the button's edge.
	bool NPCOverlapsBrushFootprint(edict_t *self, edict_t *brush, const Vector &origin)
	{
		const Vector mins = origin + self->v.mins;
		const Vector maxs = origin + self->v.maxs;
		return maxs.x > brush->v.absmin.x && mins.x < brush->v.absmax.x &&
			maxs.y > brush->v.absmin.y && mins.y < brush->v.absmax.y;
	}

	// Determine whether the NPC is standing on any walkable floor at its
	// current height. The floor need not be the same BSP entity that a
	// horizontal sweep happens to hit (bridge planks, beams and func_buttons
	// can overlap or sit immediately beside one another).
	bool HasWalkableSupportAt(edict_t *self, const Vector &origin)
	{
		TraceResult support;
		TraceNPCStepHull(self, origin + Vector(0.0f, 0.0f, 2.0f),
			origin - Vector(0.0f, 0.0f, 4.0f), ignore_monsters, support);
		if (!support.fStartSolid && !support.fAllSolid && support.flFraction < 1.0f &&
			IsWalkableStepSurface(support) && fabsf(support.vecEndPos.z - origin.z) <= 3.0f)
			return true;

		// Bridge gap filling can create walkable navmesh support where a
		// physical point/hull trace briefly finds only an air seam.
		Vector navSupport;
		return FindNavMeshSupport(self, origin, navSupport, 4.0f, 3.0f, 3.0f) &&
			fabsf(navSupport.z - origin.z) <= 3.0f;
	}

	// Classic up/forward/down step. This is deliberately separate from the
	// normal noclip movement so walls are still passed as before; only a
	// low world/brush face with a walkable top can cause a vertical step.
	bool TryStepUpWorldOrBrush(edict_t *self, const Vector &from, const Vector &offset,
		const TraceResult &obstacle, Vector &stepped)
	{
		const float stepHeight = 17.0f;
		if (!IsWorldOrBrushStepSurface(obstacle.pHit) || obstacle.vecPlaneNormal.z >= 0.7f)
			return false;

		TraceResult up;
		TraceNPCStepHull(self, from, from + Vector(0.0f, 0.0f, stepHeight), ignore_monsters, up);
		if (up.fStartSolid || up.fAllSolid || up.flFraction < 1.0f)
			return false;

		const Vector raised = up.vecEndPos;
		const Vector forwardEnd = raised + offset;
		TraceResult forward;
		TraceNPCStepHull(self, raised, forwardEnd, ignore_monsters, forward);
		if (forward.fStartSolid || forward.fAllSolid || forward.flFraction < 1.0f)
			return false;

		TraceResult down;
		TraceNPCStepHull(self, forwardEnd + Vector(0.0f, 0.0f, 1.0f),
			forwardEnd - Vector(0.0f, 0.0f, stepHeight), ignore_monsters, down);
		if (down.fStartSolid || down.fAllSolid || down.flFraction >= 1.0f ||
			!IsWalkableStepSurface(down))
			return false;

		const float rise = down.vecEndPos.z - from.z;
		if (rise <= 0.1f || rise > stepHeight + 0.5f)
			return false;

		stepped = down.vecEndPos;
		return !NPCOverlapsSolidEntity(self, stepped);
	}

	// Low solid BSP entities (notably thin func_button lips) are valid steps.
	// Resolve their top face explicitly if the downward trace starts inside
	// their side due to the hull touching the riser.
	bool TryStepOntoBrushEntity(edict_t *self, const Vector &previous,
		const Vector &candidate, Vector &stepped)
	{
		const float maxStep = 17.0f;
		const float previousFoot = previous.z + self->v.mins.z;
		const Vector candidateMins = candidate + self->v.mins;
		const Vector candidateMaxs = candidate + self->v.maxs;

		for (int i = 1; i < gpGlobals->maxEntities; i++)
		{
			edict_t *other = INDEXENT(i);
			if (FNullEnt(other) || other == self || other->v.solid != SOLID_BSP)
				continue;

			if (candidateMaxs.x <= other->v.absmin.x || candidateMins.x >= other->v.absmax.x ||
				candidateMaxs.y <= other->v.absmin.y || candidateMins.y >= other->v.absmax.y)
				continue;

			const float brushTop = other->v.absmax.z;
			const float rise = brushTop - previousFoot;
			// This helper is for stepping UP from below only. Once the NPC is
			// on a brush, floor support samples determine when it can descend.
			if (rise <= 0.1f || rise > maxStep)
				continue;

			Vector tryOrigin = candidate;
			tryOrigin.z = brushTop - self->v.mins.z + 0.5f;

			const float width = other->v.absmax.x - other->v.absmin.x;
			const float depth = other->v.absmax.y - other->v.absmin.y;
			const float marginX = width > 4.0f ? 2.0f : 0.0f;
			const float marginY = depth > 4.0f ? 2.0f : 0.0f;
			const float minX = other->v.absmin.x + marginX;
			const float maxX = other->v.absmax.x - marginX;
			const float minY = other->v.absmin.y + marginY;
			const float maxY = other->v.absmax.y - marginY;
			if (tryOrigin.x < minX) tryOrigin.x = minX;
			if (tryOrigin.x > maxX) tryOrigin.x = maxX;
			if (tryOrigin.y < minY) tryOrigin.y = minY;
			if (tryOrigin.y > maxY) tryOrigin.y = maxY;
			if (GetDistance2D(candidate, tryOrigin) > 24.0f)
				continue;

			// Keep the original bounds-based placement fallback. Some GoldSrc
			// brush models do not report their own top through TraceMonsterHull;
			// physical support is preferred above, so this runs only as fallback.
			if (!NPCOverlapsSolidEntity(self, tryOrigin))
			{
				stepped = tryOrigin;
				return true;
			}
		}

		return false;
	}

	bool IsLeavingBrushTop(edict_t *self, edict_t *brush,
		const Vector &from, const Vector &candidate, const Vector &supported)
	{
		if (FNullEnt(brush) || brush->v.solid != SOLID_BSP)
			return false;

		// Validate the actual floor under the NPC, not necessarily the brush
		// whose side was hit by the horizontal trace.
		if (!HasWalkableSupportAt(self, from))
			return false;

		// Do not step down just because the NPC's origin crossed the edge.
		// Keep the upper surface until the complete footprint is clear.
		if (!NPCOverlapsBrushFootprint(self, brush, candidate))
			return true;

		// The brush AABB can extend well beyond its actual collision shape.
		// If the foot samples found a lower plank/ramp under this move, allow
		// the NPC to descend before its center exits that broad bounding box.
		if (supported.z < from.z - 1.0f)
		{
			TraceResult clearance;
			TraceNPCStepHull(self, supported, supported, ignore_monsters, clearance);
			if (!clearance.fStartSolid && !clearance.fAllSolid)
				return true;
		}

		return false;
	}

	// A horizontal trace can hit a BSP side unrelated to the floor carrying
	// the NPC. Validate support independently, then verify a short raised
	// sweep past the obstruction. Keep the current height for this microstep;
	// the next support sample will lower the NPC when the lower floor fits.
	bool CanTraverseBrushTop(edict_t *self, edict_t *brush,
		const Vector &from, const Vector &candidate)
	{
		if (FNullEnt(brush) || brush->v.solid != SOLID_BSP)
			return false;

		// Do not require the supporting floor and the blocking brush to be
		// the same entity. The trace can hit a nearby bridge beam while the
		// NPC is supported by a func_button or plank immediately beside it.
		if (!HasWalkableSupportAt(self, from))
			return false;

		// Raise only the collision probe by four units. The NPC's actual origin
		// remains on its current floor for this microstep.
		const Vector lift(0.0f, 0.0f, 4.0f);
		TraceResult clearance;
		TraceNPCStepHull(self, from + lift, candidate + lift, ignore_monsters, clearance);
		return !clearance.fStartSolid && !clearance.fAllSolid &&
			clearance.flFraction >= 1.0f;
	}

	bool ResolveNPCMove(edict_t *self, const Vector &from, const Vector &offset,
		bool wasGrounded, Vector &result, bool &isGrounded)
	{
		const Vector candidate = from + offset;
		result = candidate;
		isGrounded = false;

		if (wasGrounded)
		{
			// Follow the actual floor first. A worldspawn ramp adjoining a
			// brush floor must be allowed to raise the NPC independently of
			// the brush entity's broad AABB height.
			const bool hasPhysicalSupport = FindWalkableSupport(self, candidate, from, result);
			isGrounded = hasPhysicalSupport;
			if (!isGrounded && FindNavMeshSupport(self, candidate, result))
				isGrounded = true;

			// Try all SOLID_BSP tops before treating a brush side as blocking.
			// This also runs when the navmesh supplied the only available floor.
			Vector brushStep;
			if (TryStepOntoBrushEntity(self, from, candidate, brushStep) &&
				(!isGrounded || brushStep.z > result.z + 0.5f))
			{
				result = brushStep;
				isGrounded = true;
			}

			// Check static BSP geometry along the horizontal path. Actors are
			// handled separately by NPCOverlapsSolidEntity.
			TraceResult obstacle;
			TraceNPCStepHull(self, from, candidate, ignore_monsters, obstacle);
			if (!obstacle.fStartSolid && !obstacle.fAllSolid && obstacle.flFraction < 1.0f)
			{
				const bool hitBrush = !FNullEnt(obstacle.pHit) &&
					obstacle.pHit != INDEXENT(0) && obstacle.pHit->v.solid == SOLID_BSP;
				Vector stepped;
				if (TryStepUpWorldOrBrush(self, from, offset, obstacle, stepped))
				{
					// The actual down trace follows a ramp or brush top; only
					// replace support when it finds a genuinely higher surface.
					if (!isGrounded || stepped.z > result.z + 0.5f)
					{
						result = stepped;
						isGrounded = true;
					}
				}
				else if (hitBrush && !isGrounded)
				{
					// A point-sample seam can briefly report no floor even while the
					// NPC is still standing on this brush. Confirm current brush-top
					// support and sweep above the top before allowing that transition.
					if (!CanTraverseBrushTop(self, obstacle.pHit, from, candidate))
						return false;

					result.z = from.z;
					isGrounded = true;
				}
				else if (hitBrush && isGrounded &&
					obstacle.vecPlaneNormal.z < 0.5f && result.z <= from.z + 1.0f &&
					!IsLeavingBrushTop(self, obstacle.pHit, from, candidate, result))
				{
					// Keep moving across the top instead of deadlocking while the
					// lower-position hull still overlaps the brush side.
					if (!CanTraverseBrushTop(self, obstacle.pHit, from, candidate))
						return false;

					result.z = from.z;
					isGrounded = true;
				}
			}
		}

		// BSP geometry was checked by hull traces; this AABB test is reserved
		// for players, monsters and other non-BSP solid entities.
		if (NPCOverlapsSolidEntity(self, result))
			return false;

		return true;
	}
	}



// Move horizontally through world BSP while staying on navmesh floors. Solid
// players, NPCs and brush entities remain obstacles to the moving NPC.
void NPC::MoveIgnoringWorld(void)
{
	if (!m_workNPC || FNullEnt(m_iEntity) || !IsAlive(m_iEntity))
		return;

	pev->movetype = MOVETYPE_NOCLIP;
	pev->velocity.x = 0.0f;
	pev->velocity.y = 0.0f;

	float frameTime = gpGlobals->frametime;
	if (frameTime < 0.0f)
		frameTime = 0.0f;
	if (frameTime > 0.1f)
		frameTime = 0.1f;

	Vector position = pev->origin;
	bool grounded = (pev->flags & FL_ONGROUND) != 0 && m_worldClipVerticalVelocity <= 0.1f;

	if (frameTime > 0.0f && m_moveSpeed > 0.0f && m_waitLadderTime <= gpGlobals->time)
	{
		Vector direction = m_destOrigin - position;
		direction.z = 0.0f;
		const float distance = GetDistance2D(direction);
		if (distance > 0.5f)
		{
			const float desiredTravel = m_moveSpeed * frameTime;
			const float travel = desiredTravel < distance ? desiredTravel : distance;
			const float dx = direction.x / distance * travel;
			const float dy = direction.y / distance * travel;
			int steps = static_cast<int>(ceilf((fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy)) / 4.0f));
			if (steps < 1)
				steps = 1;

			const Vector step(dx / steps, dy / steps, 0.0f);
			for (int i = 0; i < steps; i++)
			{
				Vector candidate;
				bool candidateGrounded = false;
				bool moved = ResolveNPCMove(m_iEntity, position, step, grounded, candidate, candidateGrounded);

				if (!moved)
				{
					const Vector xStep(step.x, 0.0f, 0.0f);
					const Vector yStep(0.0f, step.y, 0.0f);
					Vector xCandidate, yCandidate;
					bool xGrounded = false, yGrounded = false;
					const bool xClear = fabsf(step.x) > 0.001f &&
						ResolveNPCMove(m_iEntity, position, xStep, grounded, xCandidate, xGrounded);
					const bool yClear = fabsf(step.y) > 0.001f &&
						ResolveNPCMove(m_iEntity, position, yStep, grounded, yCandidate, yGrounded);

					if (xClear && yClear)
					{
						if (fabsf(step.x) >= fabsf(step.y))
						{
							candidate = xCandidate;
							candidateGrounded = xGrounded;
						}
						else
						{
							candidate = yCandidate;
							candidateGrounded = yGrounded;
						}
					}
					else if (xClear)
					{
						candidate = xCandidate;
						candidateGrounded = xGrounded;
					}
					else if (yClear)
					{
						candidate = yCandidate;
						candidateGrounded = yGrounded;
					}
					else
						break;
				}

				position = candidate;
				grounded = candidateGrounded;
			}
		}
	}

	if (!grounded && frameTime > 0.0f)
	{
		const float gravity = CVAR_GET_FLOAT("sv_gravity") * pev->gravity;
		const float oldFoot = position.z + pev->mins.z;
		const float newVelocity = m_worldClipVerticalVelocity - gravity * frameTime;
		Vector falling = position;
		falling.z += (m_worldClipVerticalVelocity + newVelocity) * 0.5f * frameTime;
		const float newFoot = falling.z + pev->mins.z;

		if (newVelocity <= 0.0f)
		{
			// Sweep only the actual falling segment. This keeps the NPC attached
			// to ramp planes and thin brush tops instead of snapping to a nearby
			// navmesh polygon at the wrong height.
			TraceResult floorTrace;
			TraceHull(position + Vector(0.0f, 0.0f, 1.0f),
				falling - Vector(0.0f, 0.0f, 1.0f),
				ignore_monsters, human_hull, m_iEntity, &floorTrace);
			if (!floorTrace.fStartSolid && !floorTrace.fAllSolid &&
				floorTrace.flFraction < 1.0f && floorTrace.vecPlaneNormal.z > 0.5f)
			{
				falling = floorTrace.vecEndPos;
				m_worldClipVerticalVelocity = 0.0f;
				grounded = true;
			}
			else
			{
				// If the center happens to be over a plank seam, check the whole
				// foot footprint before allowing gravity to carry the NPC through.
				Vector supported;
				const float fallDistance = fabsf(newVelocity * frameTime) + 16.0f;
				const float verticalRange = fallDistance > 48.0f ? fallDistance : 48.0f;
				if (FindNavMeshSupport(m_iEntity, falling, supported,
					verticalRange, verticalRange, verticalRange) &&
					supported.z + pev->mins.z <= oldFoot + 0.5f &&
					supported.z + pev->mins.z >= newFoot - 0.5f)
				{
					falling.z = supported.z;
					m_worldClipVerticalVelocity = 0.0f;
					grounded = true;
				}
			}
		}

		if (!grounded && NPCOverlapsSolidEntity(m_iEntity, falling))
		{
			falling = position;
			m_worldClipVerticalVelocity = 0.0f;
			grounded = newVelocity < 0.0f;
		}
		else if (!grounded)
			m_worldClipVerticalVelocity = newVelocity;

		position = falling;
	}
	else if (grounded)
		m_worldClipVerticalVelocity = 0.0f;

	SET_ORIGIN(m_iEntity, position);
	pev->velocity.z = 0.0f;
	if (grounded)
	{
		pev->flags |= FL_ONGROUND;
		pev->groundentity = INDEXENT(0);
	}
	else
	{
		pev->flags &= ~FL_ONGROUND;
		pev->groundentity = null;
	}
}
// Walks the NPC's hull toward the destination in short steps, the way it would
// move: over slopes and stairs, but not through walls or off ledges.
bool NPC::IsDirectPathClear(Vector destination)
{
	if (FNullEnt(m_iEntity))
		return false;

	const float stepLength = 16.0f;
	const float stepHeight = 17.0f;
	const float maxDrop = 32.0f;

	Vector position = GetBaseSizeOrigin() + Vector(0.0f, 0.0f, 1.0f);
	const float distance = GetDistance2D(position, destination);
	if (distance > 4096.0f)
		return false;

	// Use the floor under the destination, so a jumping or crouching target
	// does not count as a change of height.
	TraceResult tr;
	TraceLine(destination, destination - Vector(0.0f, 0.0f, 256.0f),
		ignore_monsters, ignore_glass, m_iEntity, &tr);
	if (tr.flFraction >= 1.0f)
		return false;

	const float goalHeight = tr.vecEndPos.z + 36.0f;

	const int steps = static_cast<int>(distance / stepLength) + 1;
	Vector step = destination - position;
	step.x /= steps;
	step.y /= steps;
	step.z = 0.0f;

	for (int i = 0; i < steps; i++)
	{
		Vector next = position + step;
		TraceHull(position, next, ignore_monsters, human_hull, m_iEntity, &tr);

		if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f)
		{
			// Blocked at this height: try again from one step higher.
			const Vector raised = position + Vector(0.0f, 0.0f, stepHeight);
			next = raised + step;
			TraceHull(raised, next, ignore_monsters, human_hull, m_iEntity, &tr);
			if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 1.0f)
				return false;
		}

		// Settle onto the floor; nothing within reach means a ledge or a pit.
		const Vector below = Vector(next.x, next.y, position.z - maxDrop);
		TraceHull(next, below, ignore_monsters, human_hull, m_iEntity, &tr);
		if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f)
			return false;

		position = tr.vecEndPos;
	}

	return fabs(position.z - goalHeight) <= 45.0f;
}

bool NPC::NavigateToEntity(edict_t *entity, float stopDistance)
{
	if (FNullEnt(entity) || !IsAlive(entity) || !g_navMesh.IsLoaded())
	{
		m_destOrigin = pev->origin;
		m_moveSpeed = 0.0f;
		return false;
	}

	const Vector targetOrigin = GetEntityOrigin(entity);
	const float distance = GetDistance2D(pev->origin, targetOrigin);
	Vector approachOrigin = targetOrigin;
	if (distance > stopDistance && distance > 0.01f)
	{
		Vector away = pev->origin - targetOrigin;
		const float length = GetDistance2D(away);
		if (length > 0.01f)
		{
			away.x /= length;
			away.y /= length;
			approachOrigin = targetOrigin + away * stopDistance;
		}
	}

	const Vector destination = distance <= stopDistance ? targetOrigin : approachOrigin;
	if (gpGlobals->time >= m_directCheckTime)
	{
		m_directClear = IsDirectPathClear(destination);
		m_directCheckTime = gpGlobals->time + 0.3f;
	}

	if (gpGlobals->time >= m_directBlockedUntil && m_directClear)
	{
		m_navPathCount = 0;
		m_navMeshMove = false;
		m_directMove = true;
		m_lookAt = targetOrigin;
		m_destOrigin = distance <= stopDistance ? pev->origin : destination;
		m_moveSpeed = distance <= stopDistance ? 0.0f : pev->maxspeed;
		return true;
	}

	m_directMove = false;
	if (NavigateByMesh(targetOrigin))
		return true;

	m_navMeshMove = false;
	m_destOrigin = pev->origin;
	m_moveSpeed = 0.0f;
	return false;
}

// Follows a complete path over the SwNPC-owned navmesh. Off-mesh links are not implemented yet.
bool NPC::NavigateByMesh(const Vector &targetOrigin)
{
	if (NavMeshMode() <= 0 || !g_navMesh.IsLoaded() || IsOnLadder(m_iEntity))
		return false;

	const Vector foot = GetBottomOrigin(m_iEntity);

	if (m_navPathTime <= gpGlobals->time)
	{
		// Stagger NPCs so they do not all search on the same frame.
		m_navPathTime = gpGlobals->time + RANDOM_FLOAT(0.3f, 0.5f);
		m_navPathCount = 0;
		m_navPathIndex = 1;

		// Resolve support from the target's bbox footprint, not a single ray
		// through its origin. A player can be held by a ledge while the origin
		// itself is already horizontally over the drop.
		TraceResult tr;
		bool foundSupport = false;
		Vector support = targetOrigin;
		edict_t *targetEntity = !FNullEnt(m_enemy) ? m_enemy :
			(!FNullEnt(m_moveTargetEntity) ? m_moveTargetEntity : null);
		if (!FNullEnt(targetEntity))
		{
			const Vector mins = targetEntity->v.absmin;
			const Vector maxs = targetEntity->v.absmax;
			const float sampleX[5] = { (mins.x + maxs.x) * 0.5f, mins.x + 2.0f, maxs.x - 2.0f,
				mins.x + 2.0f, maxs.x - 2.0f };
			const float sampleY[5] = { (mins.y + maxs.y) * 0.5f, mins.y + 2.0f, mins.y + 2.0f,
				maxs.y - 2.0f, maxs.y - 2.0f };
			float bestZ = -1.0e30f;
			for (int sample = 0; sample < 5; sample++)
			{
				const Vector rayStart(sampleX[sample], sampleY[sample], maxs.z + 2.0f);
				const Vector rayEnd(sampleX[sample], sampleY[sample], mins.z - 256.0f);
				TraceLine(rayStart, rayEnd, ignore_monsters, ignore_glass, m_iEntity, &tr);
				if (tr.flFraction < 1.0f && tr.vecEndPos.z <= maxs.z + 2.0f &&
					tr.vecEndPos.z > bestZ)
				{
					bestZ = tr.vecEndPos.z;
					support = tr.vecEndPos;
					foundSupport = true;
				}
			}
		}
		if (!foundSupport)
		{
			TraceLine(targetOrigin + Vector(0.0f, 0.0f, 8.0f),
				targetOrigin - Vector(0.0f, 0.0f, 256.0f),
				ignore_monsters, ignore_glass, m_iEntity, &tr);
			foundSupport = tr.flFraction < 1.0f;
			support = tr.vecEndPos;
		}

		const swnav::Point start = { foot.x, foot.y, foot.z };
		const swnav::Point goal = { support.x, support.y, support.z };

		if (tr.flFraction < 1.0f)
		{
			bool partial = false;
			const int count = g_navMesh.FindPath(start, goal, m_navPath, 32, NavMeshCornerClearance(), &partial);
			// A partial corridor is still useful: follow it to the closest reachable
			// polygon instead of standing still when the goal is disconnected.
			if (count >= 2)
				m_navPathCount = count;
		}
	}

	if (m_navPathCount == 0)
		return false;

	while (m_navPathIndex < m_navPathCount - 1 &&
		GetDistance2D(foot, Vector(m_navPath[m_navPathIndex].pos.x, m_navPath[m_navPathIndex].pos.y, foot.z)) < 10.0f)
		m_navPathIndex++;

	const swnav::PathPoint &next = m_navPath[m_navPathIndex];
	const Vector destination(next.pos.x, next.pos.y, next.pos.z + 36.0f);

	if (!m_navMeshMove)
	{
		DeleteSearchNodes();
		m_navMeshMove = true;
		m_directMove = false;
	}

	m_jumpAction = false;
	m_crouchAction = next.crouch || m_navPath[m_navPathIndex - 1].crouch;

	const bool arrived = m_navPathIndex == m_navPathCount - 1 && GetDistance2D(pev->origin, destination) < 12.0f;
	m_destOrigin = arrived ? pev->origin : destination;
	m_lookAt = arrived ? targetOrigin : destination;
	m_moveSpeed = arrived ? 0.0f : pev->maxspeed;

	return true;
}

void NPC::CheckStuck(float oldSpeed)
{
	if (m_checkStuckTime > gpGlobals->time)
		return;
	m_checkStuckTime = gpGlobals->time + 0.2f;

	const float moveDistance = GetDistance(pev->origin, m_prevOrigin);
	m_prevOrigin = pev->origin;
	if (oldSpeed < 10.0f || pev->speed < 10.0f || moveDistance > 2.0f)
		return;

	// World walls are intentionally non-blocking for NPC movement. Do not
	// turn a wall hit into an automatic jump; entity obstacles trigger repathing.
	m_navPathTime = -1.0f;
	m_navPathCount = 0;
	m_navMeshMove = false;
	if (m_directMove)
	{
		m_directClear = false;
		m_directBlockedUntil = gpGlobals->time + 2.0f;
		m_directCheckTime = m_directBlockedUntil;
	}
	m_directMove = false;
}

bool NPC::CheckEntityStuck(Vector checkOrigin, bool tryUnstuck)
{
	if (!NPCOverlapsSolidEntity(m_iEntity, checkOrigin))
		return false;

	if (tryUnstuck)
	{
		Vector tryOrigin = nullvec;
		for (int x = -5; x <= 5; x++)
		{
			for (int y = -5; y <= 5; y++)
			{
				for (int z = -5; z <= 5; z++)
				{
					tryOrigin.x = pev->origin.x - pev->mins.x * x;
					tryOrigin.y = pev->origin.y - pev->mins.y * y;
					tryOrigin.z = pev->origin.z - pev->mins.z * z;
					if (!NPCOverlapsSolidEntity(m_iEntity, tryOrigin))
					{
						SET_ORIGIN(m_iEntity, tryOrigin);
						return false;
					}
				}
			}
		}
	}

	return true;
}

void NPC::ChangeAnim()
{
	SetUpPModel();
	if (m_pmodel == null)
		return;

#ifdef NON_WORK_ON_NONPLAYER_ENTITY
	int gaitSequence;
	if ((m_npcAS & ASC_DEAD))
		gaitSequence = m_gaitSequence[AS_IDLE];
	else
	{
		float speed = GetDistance2D(pev->velocity);
		if (speed > 10)
			gaitSequence = m_gaitSequence[AS_MOVE];
		else
			gaitSequence = m_gaitSequence[AS_IDLE];
	}

	if (gaitSequence != -1 && pev->gaitsequence != gaitSequence)
		pev->gaitsequence = gaitSequence;
#endif
		
	if (m_changeActionTime > gpGlobals->time)
		return;

	m_changeActionTime = gpGlobals->time + 0.02f;

	const int assAction = (pev->flags & FL_DUCKING) ? ASS_DUCK : ASS_UP;

	int animDesired = 0;
	if (m_npcAS & ASC_DEAD && m_actionSequence[AS_DEAD][assAction] != -1)
		animDesired = m_actionSequence[AS_DEAD][assAction];
	else if (m_npcAS & ASC_JUMP && m_actionSequence[AS_JUMP][assAction] != -1)
		animDesired = m_actionSequence[AS_JUMP][assAction];
	else if (m_npcAS & ASC_ATTACK && m_actionSequence[AS_ATTACK][assAction] != -1)
	{
		animDesired = m_actionSequence[AS_ATTACK][assAction];
		m_changeActionTime = gpGlobals->time + m_actionTime[AS_ATTACK][assAction];

		if (m_attackDistance >= 300.0f && m_actionSequence[AS_ATTACK_GUN][assAction] != -1)
		{
			animDesired = m_actionSequence[AS_ATTACK_GUN][assAction];
			m_changeActionTime = gpGlobals->time + m_actionTime[AS_ATTACK_GUN][assAction];
		}
	}
	else if (m_npcAS & ASC_DAMAGE && m_actionSequence[AS_DAMAGE][assAction] != -1)
	{
		animDesired = m_actionSequence[AS_DAMAGE][assAction];
		m_changeActionTime = gpGlobals->time + m_actionTime[AS_DAMAGE][assAction];
	}
	else if (m_npcAS & ASC_MOVE && m_actionSequence[AS_MOVE][assAction] != -1)
		animDesired = m_actionSequence[AS_MOVE][assAction];
	else if (m_actionSequence[AS_IDLE][assAction] != -1)
		animDesired = m_actionSequence[AS_IDLE][assAction];

	m_changeActionTime -= 0.01f;

	if (pev->sequence == animDesired)
		return;

	pev->frame = 0;
	pev->sequence = animDesired;
	pev->animtime = gpGlobals->time;
	pev->framerate = 1.0;
}

void NPC::SetUpPModel(void)
{
	void *pModel = null;
	if (!FNullEnt(m_iEntity))
		pModel = GET_MODEL_PTR(m_iEntity);

	if (pModel == null)
	{
		for (int i = 0; i < AS_ALL; i++)
		{
			m_actionSequence[i][ASS_UP] = -1;
			m_actionTime[i][ASS_UP] = -1.0f;

#ifdef NON_WORK_ON_NONPLAYER_ENTITY
			m_actionSequence[i][ASS_DUCK] = -1;
			m_actionTime[i][ASS_DUCK] = -1.0f;
#endif
		}

#ifdef NON_WORK_ON_NONPLAYER_ENTITY
		m_gaitSequence[AS_IDLE] = -1;
		m_gaitSequence[AS_MOVE] = -1;
#endif
	}
	else if (pModel != m_pmodel)
	{
#ifdef NON_WORK_ON_NONPLAYER_ENTITY
		MakeVectors(pev->angles);
		SetController(pModel, pev, 0, (*g_engfuncs.pfnVecToYaw)(gpGlobals->v_forward));
		SetController(pModel, pev, 1, 0);
		SetController(pModel, pev, 2, 0);
		SetController(pModel, pev, 3, 0);
		SetController(pModel, pev, 4, 0);
#endif

		for (int i = 0; i < AS_ALL; i++)
		{
			if (strcmp(m_ASName[i][ASS_UP], "null") == 0)
				m_actionSequence[i][ASS_UP] = -1;
			else if (strcmp(m_ASName[i][ASS_UP], "setfor_id") != 0)
				m_actionSequence[i][ASS_UP] = LookupSequence(pModel, m_ASName[i][ASS_UP]);

			m_actionTime[i][ASS_UP] = LookupActionTime(pModel, m_actionSequence[i][ASS_UP]);

			if (strcmp(m_ASName[i][ASS_DUCK], "null") == 0)
				m_actionSequence[i][ASS_DUCK] = -1;
			else if (strcmp(m_ASName[i][ASS_DUCK], "setfor_id") != 0)
				m_actionSequence[i][ASS_DUCK] = LookupSequence(pModel, m_ASName[i][ASS_DUCK]);

			m_actionTime[i][ASS_DUCK] = LookupActionTime(pModel, m_actionSequence[i][ASS_DUCK]);
		}

#ifdef NON_WORK_ON_NONPLAYER_ENTITY
		m_gaitSequence[AS_IDLE] = LookupActivity(pModel, pev, m_actionSequence[AS_IDLE][ASS_UP]);
		m_gaitSequence[AS_MOVE] = LookupActivity(pModel, pev, m_actionSequence[AS_MOVE][ASS_UP]);
#endif
	}

	m_pmodel = pModel;
}

void NPC::PlayNPCSound(int soundClass)
{
	if (soundClass == NS_FOOTSTEP && !m_needFootStep)
		return;

	int soundChannel = CHAN_VOICE;
	if (soundClass == NS_ATTACK)
		soundChannel = CHAN_WEAPON;
	else if (soundClass == NS_FOOTSTEP)
		soundChannel = CHAN_BODY;

	if (MF_ExecuteForward(g_callPlaySound_Pre, (cell)ENTINDEX(m_iEntity), (cell)soundClass, (cell)soundChannel))
		return;

	char playSound[80];
	if (soundClass == NS_ATTACK)
	{
		if (m_attackDistance < 300.0f)
			sprintf(playSound, "weapons/knife_slash1.wav");
		else
			sprintf(playSound, "weapons/mp5-1.wav");
	}
	else if (soundClass == NS_DAMAGE)
		sprintf(playSound, "player/bhit_flesh-1.wav");
	else if (soundClass == NS_DEAD)
		sprintf(playSound, "player/die3.wav");
	else if (soundClass == NS_FOOTSTEP && pev->movetype == MOVETYPE_FLY)
	{
		if (RANDOM_LONG(0, 1))
			sprintf(playSound, "player/pl_ladder1.wav");
		else
			sprintf(playSound, "player/pl_ladder2.wav");
	}
	else if(soundClass == NS_FOOTSTEP && pev->movetype != MOVETYPE_FLY)
	{
		const char *pTextureName;
		const Vector src = GetBottomOrigin(m_iEntity);
		const Vector dest = src - Vector (0, 0, 10.0f);
		pTextureName = (*g_engfuncs.pfnTraceTexture) (0, dest, src);
		char szBuffer[64];
		char chTextureType;
		chTextureType = '\0';

		if (pTextureName)
		{
			// strip leading '-0' or '+0~' or '{' or '!'
			if (*pTextureName == '-' || *pTextureName == '+')
				pTextureName += 2;

			if (*pTextureName == '{' || *pTextureName == '!' || *pTextureName == '~' || *pTextureName == ' ')
				pTextureName++;

			// '}}'
			strcpy(szBuffer, pTextureName);
			szBuffer[MAX_TEXTURENAME_LENGHT - 1] = '\0';

			// get texture type
			chTextureType = TEXTURETYPE_Find(szBuffer);
		}

		switch (chTextureType)
		{
		default:
		case CHAR_TEX_CONCRETE:
			sprintf(playSound, "player/pl_step1.wav");
			break;
		case CHAR_TEX_METAL:
			sprintf(playSound, "player/pl_metal1.wav");
			break;
		case CHAR_TEX_DIRT:
			sprintf(playSound, "player/pl_dirt1.wav");
			break;
		case CHAR_TEX_VENT:
			sprintf(playSound, "player/pl_duct1.wav");
			break;
		case CHAR_TEX_GRATE:
			sprintf(playSound, "player/pl_grate1.wav");
			break;
		case CHAR_TEX_TILE:
			sprintf(playSound, "player/pl_tile1.wav");
			break;
		case CHAR_TEX_SLOSH:
			sprintf(playSound, "player/pl_slosh1.wav");
			break;
		case CHAR_TEX_SNOW:
			sprintf(playSound, "player/pl_snow1.wav");
			break;
		}
	}
	EMIT_SOUND(m_iEntity, soundChannel, playSound, VOL_NORM, ATTN_NORM);
}

void NPC::SetUpNPCWeapon(const char* pmodelName)
{
	if (strcmp(pmodelName, "null") == 0)
	{
		if (!FNullEnt(m_weaponModel))
			REMOVE_ENTITY(m_weaponModel);

		m_weaponModel = null;
		return;
	}

	if (!FNullEnt(m_weaponModel))
	{
		VARS(m_weaponModel)->model = MAKE_STRING(pmodelName);
		SET_MODEL(m_weaponModel, (char*)STRING(VARS(m_weaponModel)->model));
		return;
	}

	m_weaponModel = CREATE_NAMED_ENTITY(MAKE_STRING("info_target"));
	if (FNullEnt(m_weaponModel))
	{
		m_weaponModel = null;
		return;
	}

	VARS(m_weaponModel)->classname = ALLOC_STRING("SwNPC_WeaponEntity");

	VARS(m_weaponModel)->model = MAKE_STRING(pmodelName);
	SET_MODEL(m_weaponModel, (char*)STRING(VARS(m_weaponModel)->model));

	VARS(m_weaponModel)->movetype = MOVETYPE_FOLLOW;
	VARS(m_weaponModel)->aiment = m_iEntity;
	VARS(m_weaponModel)->owner = m_iEntity;
}

void NPC::DeleteSearchNodes(void)
{
	// Navigation state is owned directly by the navmesh path buffer.
}

void NPC::BaseSequence()
{
	m_pmodel = null;
	m_ASName[AS_IDLE][ASS_UP] = "idle1";
	m_ASName[AS_MOVE][ASS_UP] = "run";
	m_ASName[AS_ATTACK][ASS_UP] = "ref_shoot_knife";
	m_ASName[AS_ATTACK_GUN][ASS_UP] = "ref_shoot_mp5";
	m_ASName[AS_DAMAGE][ASS_UP] = "gut_flinch";
	m_ASName[AS_DEAD][ASS_UP] = "death1";
	m_ASName[AS_JUMP][ASS_UP] = "jump";

	m_ASName[AS_IDLE][ASS_DUCK] = "crouch_idle";
	m_ASName[AS_MOVE][ASS_DUCK] = "crouchrun";
	m_ASName[AS_ATTACK][ASS_DUCK] = "crouch_shoot_knife";
	m_ASName[AS_ATTACK_GUN][ASS_DUCK] = "crouch_shoot_mp5";
	m_ASName[AS_DAMAGE][ASS_DUCK] = "null";
	m_ASName[AS_DEAD][ASS_DUCK] = "crouch_die";
	m_ASName[AS_JUMP][ASS_DUCK] = "jump";
}

void NPC::SetSequence(int ASClass, int ASSClass, const char *ASName, int asModelId)
{
	m_ASName[ASClass][ASSClass] = (char*)ASName;
	m_actionSequence[ASClass][ASSClass] = asModelId;
	m_pmodel = null;
}

void NPC::SetNPCSize(Vector mins, Vector maxs)
{
	if (mins == nullvec)
		mins = m_npcSize[0];
	if (maxs == nullvec)
		maxs = m_npcSize[1];

	SET_SIZE(m_iEntity, mins, maxs);
}

static void SendNPCDebugPanel(int channel, float y, const char *text)
{
	MESSAGE_BEGIN(MSG_ONE_UNRELIABLE, SVC_TEMPENTITY, null, g_hostEntity);
	WRITE_BYTE(TE_TEXTMESSAGE);
	WRITE_BYTE(channel);
	WRITE_SHORT(FixedSigned16(-1, 1 << 13));
	WRITE_SHORT(FixedSigned16(y, 1 << 13));
	WRITE_BYTE(0);
	WRITE_BYTE(255);
	WRITE_BYTE(100);
	WRITE_BYTE(255);
	WRITE_BYTE(0);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(255);
	WRITE_BYTE(0);
	WRITE_SHORT(FixedUnsigned16(0, 1 << 8));
	WRITE_SHORT(FixedUnsigned16(0, 1 << 8));
	WRITE_SHORT(FixedUnsigned16(1.0, 1 << 8));
	WRITE_STRING(text);
	MESSAGE_END();
}

void NPC::DebugModeMsg(void)
{
	if (!IsValidPlayer(g_hostEntity))
		return;

	const char *taskName = (m_task & TASK_ENEMY) ? "ENEMY" :
		((m_task & TASK_MOVETOTARGET) ? "MOVE TARGET" : "IDLE");
	const char *movement = m_directMove ? "DIRECT" : (m_navMeshMove ? "NAVMESH" : "STOPPED");
	const char *enemyName = !FNullEnt(m_enemy) ? GetEntityName(m_enemy) : "none";
	const Vector velocity(pev->velocity.x, pev->velocity.y, m_worldClipVerticalVelocity);
	const Vector mins = pev->mins;
	const Vector maxs = pev->maxs;
	const Vector nextPoint = (m_navPathCount > 0 && m_navPathIndex < m_navPathCount) ?
		Vector(m_navPath[m_navPathIndex].pos.x, m_navPath[m_navPathIndex].pos.y, m_navPath[m_navPathIndex].pos.z) : nullvec;
	const Vector enemyOrigin = !FNullEnt(m_enemy) ? GetEntityOrigin(m_enemy) : nullvec;
	const float targetDistance = !FNullEnt(m_enemy) ? GetDistance(pev->origin, enemyOrigin) : -1.0f;
	const float waypointDistance = (m_navPathCount > 0 && m_navPathIndex < m_navPathCount) ?
		GetDistance2D(GetBottomOrigin(m_iEntity), nextPoint) : -1.0f;

	char panel[4][256];
	_snprintf(panel[0], sizeof(panel[0]) - 1,
		"NPC DEBUG | %s #%d | %d/%d | %s\nTask: %s | Move: %s | Class: %d | Team: %d",
		GetEntityName(m_iEntity), ENTINDEX(m_iEntity), g_npcManager->g_SwNPCNum, MAX_NPC,
		IsAlive(m_iEntity) ? "ALIVE" : "DEAD", taskName, movement, m_npcClass, m_npcTeam);
	_snprintf(panel[1], sizeof(panel[1]) - 1,
		"HP: %.1f/%.1f | Speed cap: %.1f | Move: %.1f\nPos: %.0f %.0f %.0f | Vel: %.1f %.1f %.1f",
		pev->health, pev->max_health, pev->maxspeed, m_moveSpeed,
		pev->origin.x, pev->origin.y, pev->origin.z, velocity.x, velocity.y, velocity.z);
	_snprintf(panel[2], sizeof(panel[2]) - 1,
		"Bounds: min %.0f %.0f %.0f | max %.0f %.0f %.0f\nGround: %s | Duck: %s | Enemy: %s #%d | Dist: %.1f",
		mins.x, mins.y, mins.z, maxs.x, maxs.y, maxs.z,
		IsOnFloor(m_iEntity) ? "yes" : "no", (pev->flags & FL_DUCKING) ? "yes" : "no",
		enemyName, !FNullEnt(m_enemy) ? ENTINDEX(m_enemy) : 0, targetDistance);
	_snprintf(panel[3], sizeof(panel[3]) - 1,
		"Enemy vis: %s | Pos: %.0f %.0f %.0f | Memory: %.0f %.0f %.0f\nNav: %s mode %d polys %d | Path %d/%d | Next %.0f %.0f %.0f | Dist %.1f",
		!FNullEnt(m_enemy) && IsEnemyViewable(m_enemy) ? "yes" : "no",
		enemyOrigin.x, enemyOrigin.y, enemyOrigin.z,
		m_lastEnemyOrigin.x, m_lastEnemyOrigin.y, m_lastEnemyOrigin.z,
		g_navMesh.IsLoaded() ? "ready" : "missing", NavMeshMode(), g_navMesh.PolyCount(),
		m_navPathIndex, m_navPathCount, nextPoint.x, nextPoint.y, nextPoint.z, waypointDistance);

	for (int i = 0; i < 4; i++)
	{
		panel[i][sizeof(panel[i]) - 1] = 0;
		SendNPCDebugPanel(i, 0.02f + i * 0.105f, panel[i]);
	}

	if (!FNullEnt(m_enemy))
		DrawLine(g_hostEntity, pev->origin, enemyOrigin, Color(255, 0, 0, 200), 10, 0, 5, 1, LINE_SIMPLE);
	if (!FNullEnt(m_moveTargetEntity))
		DrawLine(g_hostEntity, pev->origin, GetEntityOrigin(m_moveTargetEntity), Color(0, 255, 0, 200), 10, 0, 5, 1, LINE_SIMPLE);
	if (m_navPathCount > 0 && m_navPathIndex < m_navPathCount)
		DrawLine(g_hostEntity, GetBottomOrigin(m_iEntity), nextPoint, Color(0, 180, 255, 220), 8, 0, 0, 1, LINE_SIMPLE);
}  