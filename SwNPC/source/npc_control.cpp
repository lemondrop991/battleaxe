
#include <new>
#include "core.h"

NPCControl::NPCControl(void)
{
	g_SwNPCNum = 0;
	memset(m_npcs, 0, sizeof(m_npcs));
	memset(m_definitions, 0, sizeof(m_definitions));
	memset(m_selection, 0, sizeof(m_selection));
	m_selectionCount = 0;

	TEXTURETYPE_Init();
}

void NPCControl::Think(void)
{
	static char debugName[] = "npc_debug";
	static char debugValue[] = "0";
	static cvar_t debugCvar = { debugName, debugValue };
	if (CVAR_GET_POINTER(debugName) == null)
		CVAR_REGISTER(&debugCvar);

	if (g_SwNPCNum <= 0)
		return;

	if (!g_swnpcRun)
	{
		RemoveAll();
		return;
	}

	g_gameMode = int(CVAR_GET_FLOAT("sypb_gamemod"));
	g_debugNPC = null;

	if (CVAR_GET_FLOAT("npc_debug") >= 1.0f && IsValidPlayer(g_hostEntity))
		DebugModeMsg();

	for (int i = 0; i < MAX_NPC; i++)
	{
		if (m_npcs[i] == null)
			continue;

		if (m_npcs[i]->m_needRemove)
			RemoveNPC(m_npcs[i]);
		else
			m_npcs[i]->MoveIgnoringWorld();
	}
}

void NPCControl::DebugModeMsg(void)
{
	const Vector hostOrigin = GetEntityOrigin(g_hostEntity);
	float minDistance = 9999.9f, distance;
	NPC *debugNPC = null;

	for (int i = 0; i < MAX_NPC; i++)
	{
		if (m_npcs[i] == null)
			continue;
		
		if (!IsAlive(m_npcs[i]->m_iEntity))
			continue;

		distance = GetDistance(hostOrigin, m_npcs[i]->pev->origin);
		if (distance > minDistance)
			continue;

		minDistance = distance;
		debugNPC = m_npcs[i];
	}

	if (debugNPC != null)
		g_debugNPC = debugNPC;
}

void NPCControl::UpdateNPCNum(void)
{
	int npcNum = 0;

	for (int i = 0; i < MAX_NPC; i++)
	{
		if (m_npcs[i] == null)
			continue;

		npcNum++;
	}

	g_SwNPCNum = npcNum;
}

int NPCControl::AddNPC(const char *className, const char *modelName, float maxHealth, float maxSpeed, int team, Vector origin)
{
	if (!g_swnpcRun)
	{
		LogToFile("Cannot Add Entity - SwNPC is not Running");
		return -2;
	}


	int newNPCId = -1;
	for (int i = 0; i < MAX_NPC; i++)
	{
		if (m_npcs[i] == null)
		{
			newNPCId = i;
			break;
		}
	}

	if (newNPCId == -1)
		return -1;

	NPC *npc = new (std::nothrow) NPC(className, modelName, maxHealth, maxSpeed, team);
	if (npc == null)
	{
		LogToFile("Cannot Add Entity - NPC allocation failed");
		return -1;
	}

	m_npcs[newNPCId] = npc;
	if (FNullEnt(npc->m_iEntity) || FNullEnt(npc->pev))
	{
		LogToFile("Cannot Add Entity - NPC entity creation failed (model '%s')", modelName);
		// This object has not been hooked or fully registered. Do not route it
		// through RemoveNPC(), which assumes it owns a valid engine edict.
		if (!FNullEnt(npc->m_iEntity))
			REMOVE_ENTITY(npc->m_iEntity);
		delete npc;
		m_npcs[newNPCId] = null;
		UpdateNPCNum();
		return -1;
	}

	MakeHookFunction(npc);

	UpdateNPCNum();
	npc->Spawn(origin);

	return ENTINDEX(npc->m_iEntity);
}

int NPCControl::RegisterClass(const char *name, const char *className, const char *model, float maxHealth, float maxSpeed, int team)
{
 if (!name || !name[0] || !className || !className[0] || !model || !model[0] || maxHealth <= 0.0f || maxSpeed < 0.0f) return -1;
 for (int i=0;i<MAX_NPC_CLASSES;i++) if (m_definitions[i].used && stricmp(m_definitions[i].name,name)==0) {
  // AMXX plugins can register classes again after a map change. Preserve the
  // stable class ID and refresh its spawn definition instead of returning -2.
  NPCDefinition &d=m_definitions[i];
  strncpy(d.className,className,sizeof(d.className)-1); d.className[sizeof(d.className)-1]=0;
  strncpy(d.model,model,sizeof(d.model)-1); d.model[sizeof(d.model)-1]=0;
  d.maxHealth=maxHealth; d.maxSpeed=maxSpeed; d.team=team;
  return i;
 }
 for (int i=0;i<MAX_NPC_CLASSES;i++) if (!m_definitions[i].used) {
  NPCDefinition &d=m_definitions[i]; memset(&d,0,sizeof(d));
  strncpy(d.name,name,sizeof(d.name)-1); strncpy(d.className,className,sizeof(d.className)-1); strncpy(d.model,model,sizeof(d.model)-1);
  d.maxHealth=maxHealth; d.maxSpeed=maxSpeed; d.team=team; d.attackDamage=20.0f; d.attackCount=1; d.attackDistance=64.0f; d.attackDelayTime=3.1f; d.deadRemoveTime=5.0f; d.used=true; return i;
 }
 return -1;
}
int NPCControl::SpawnClass(int id, Vector origin)
{
 if (id < 0 || id >= MAX_NPC_CLASSES || !m_definitions[id].used)
 {
  LogToFile("Cannot spawn SwNPC class: invalid class id %d", id);
  return -1;
 }

 const NPCDefinition &d = m_definitions[id];
 const int entityId = AddNPC(d.className, d.model, d.maxHealth, d.maxSpeed, d.team, origin);
 if (entityId <= 0)
 {
  LogToFile("Cannot spawn SwNPC class '%s': AddNPC returned %d (running=%d, navmesh=%d)", d.name, entityId, g_swnpcRun ? 1 : 0, g_navMesh.IsLoaded() ? 1 : 0);
  return entityId;
 }

 NPC *npc = IsSwNPC(entityId);
 if (npc == null)
  return entityId;

 npc->m_npcClass = id;
 npc->m_jumpMaxSpeed = d.maxSpeed;
 SetAttackDamage(entityId, d.attackDamage);
 SetAttackCount(entityId, d.attackCount);
 SetAttackDistance(entityId, d.attackDistance);
 SetAttackDelayTime(entityId, d.attackDelayTime);
 SetDeadRemoveTime(entityId, d.deadRemoveTime);
 npc->BaseSequence();
 return entityId;
}
int NPCControl::SetClassAttackDamage(int id,float v) { if(id<0||id>=MAX_NPC_CLASSES||!m_definitions[id].used||v<0.0f)return -1; m_definitions[id].attackDamage=v; return 1; }
int NPCControl::SetClassAttackCount(int id,int v) { if(id<0||id>=MAX_NPC_CLASSES||!m_definitions[id].used)return -1; m_definitions[id].attackCount=min(max(v,1),5); return 1; }
int NPCControl::SetClassAttackDistance(int id,float v) { if(id<0||id>=MAX_NPC_CLASSES||!m_definitions[id].used||v<=0.0f)return -1; m_definitions[id].attackDistance=min(v,8192.0f); return 1; }
int NPCControl::SetClassAttackDelayTime(int id,float v) { if(id<0||id>=MAX_NPC_CLASSES||!m_definitions[id].used||v<1.0f)return -1; m_definitions[id].attackDelayTime=v; return 1; }
int NPCControl::SetClassDeadRemoveTime(int id,float v) { if(id<0||id>=MAX_NPC_CLASSES||!m_definitions[id].used||v<0.0f)return -1; m_definitions[id].deadRemoveTime=v; return 1; }
void NPCControl::ClearSelection(void) { m_selectionCount=0; }
int NPCControl::SelectAll(void) { ClearSelection(); for(int i=0;i<MAX_NPC;i++) if(m_npcs[i]) m_selection[m_selectionCount++]=ENTINDEX(m_npcs[i]->m_iEntity); return m_selectionCount; }
int NPCControl::SelectClass(int id) { ClearSelection(); for(int i=0;i<MAX_NPC;i++) if(m_npcs[i]&&m_npcs[i]->m_npcClass==id) m_selection[m_selectionCount++]=ENTINDEX(m_npcs[i]->m_iEntity); return m_selectionCount; }
int NPCControl::SelectTeam(int team) { ClearSelection(); for(int i=0;i<MAX_NPC;i++) if(m_npcs[i]&&m_npcs[i]->m_npcTeam==team) m_selection[m_selectionCount++]=ENTINDEX(m_npcs[i]->m_iEntity); return m_selectionCount; }
int NPCControl::GetSelectionCount(void) { return m_selectionCount; }
int NPCControl::GetSelectionAt(int i) { if(i<0||i>=m_selectionCount)return -1; int id=m_selection[i]; if(id<=0)return -1; return IsSwNPC(id)?id:-1; }

int NPCControl::RemoveNPCAPI(int id)
{
	NPC *npc = IsSwNPC(id);
	for (int i = 0; i < MAX_NPC; i++)
	{
		if (m_npcs[i] == null)
			continue;

		if (m_npcs[i] == npc)
		{
			npc->m_needRemove = true;
			return 1;
		}
	}

	return 0;
}

int NPCControl::RemoveNPC(NPC *npc)
{
	for (int i = 0; i < MAX_NPC; i++)
	{
		if (m_npcs[i] == null)
			continue;

		if (m_npcs[i] == npc)
		{
			int removedId = ENTINDEX(npc->m_iEntity);
			for (int j=0;j<m_selectionCount;j++) if (m_selection[j] == removedId) m_selection[j] = -1;
			if (g_debugNPC == npc)
				g_debugNPC = null;

			MF_ExecuteForward(g_callRemoveNPC, (cell)ENTINDEX(npc->m_iEntity));

			npc->Remove();

			delete m_npcs[i];
			m_npcs[i] = null;

			UpdateNPCNum();
			return 1;
		}
	}

	UpdateNPCNum();

	return 0;
}

void NPCControl::RemoveAll(void)
{
	for (int i = 0; i < MAX_NPC; i++)
	{
		if (m_npcs[i] == null)
			continue;

		m_npcs[i]->Remove();

		delete m_npcs[i];
		m_npcs[i] = null;
	}

	UpdateNPCNum();
	ClearSelection();
}

int NPCControl::SetTeam(int npcId, int team)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->m_npcTeam = team;
	return 1;
}

int NPCControl::SetHealth(int id,float value) { NPC *npc=IsSwNPC(id); if(!npc||value<0.0f)return -1; npc->pev->health=value; return 1; }
int NPCControl::SetMaxHealth(int id,float value) { NPC *npc=IsSwNPC(id); if(!npc||value<=0.0f)return -1; npc->pev->max_health=value; if(npc->pev->health>value)npc->pev->health=value; return 1; }
int NPCControl::SetSpeed(int id,float value) { NPC *npc=IsSwNPC(id); if(!npc||value<0.0f)return -1; npc->pev->maxspeed=value; npc->m_jumpMaxSpeed=value; return 1; }
int NPCControl::SetSelectedHealth(float value) { int changed=0; for(int i=0;i<m_selectionCount;i++) if(m_selection[i]>0 && SetHealth(m_selection[i],value)>0)changed++; return changed; }
int NPCControl::SetSelectedSpeed(float value) { int changed=0; for(int i=0;i<m_selectionCount;i++) if(m_selection[i]>0 && SetSpeed(m_selection[i],value)>0)changed++; return changed; }
int NPCControl::SetSelectedAttackDamage(float value) { int changed=0; for(int i=0;i<m_selectionCount;i++) if(m_selection[i]>0 && SetAttackDamage(m_selection[i],value)>0)changed++; return changed; }
int NPCControl::SetSelectedTeam(int team) { int changed=0; for(int i=0;i<m_selectionCount;i++) if(m_selection[i]>0 && SetTeam(m_selection[i],team)>0)changed++; return changed; }

int NPCControl::SetSize(int npcId, Vector minSize, Vector maxSize)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->m_npcSize[0] = minSize;
	npc->m_npcSize[1] = maxSize;

	npc->SetNPCSize();

	return 1;
}

int NPCControl::SetFEMode(int npcId, int feMode)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->m_findEnemyMode = feMode;
	return 1;
}

int NPCControl::BaseSequence(int npcId)
{
	NPC* npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->BaseSequence();
	return 1;
}

int NPCControl::SetSequence(int npcId, int ASClass, int ASSClass, const char *ASName, int asModelId)
{
	if (ASClass < 0 || ASClass >= AS_ALL || (ASSClass != ASS_UP && ASSClass != ASS_DUCK))
		return -1;

	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->SetSequence(ASClass, ASSClass, ASName, asModelId);

	return 1;
}

int NPCControl::SetDamageMissArmor(int npcId, bool missArmor)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->m_missArmor = missArmor;
	return 1;
}

int NPCControl::SetAddFrags(int npcId, int addFrags)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->m_addFrags = addFrags;

	return 1;
}

int NPCControl::SetAddMoney(int npcId, int addMoney)
{
	NPC* npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->m_addMoney = addMoney;

	return 1;
}

int NPCControl::SetDeadRemoveTime(int npcId, float deadRemoveTime)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	if (deadRemoveTime < 0.0f)
		deadRemoveTime = 5.0f;

	npc->m_deadRemoveTime = deadRemoveTime;

	return 1;
}

int NPCControl::SetHasWeapon(int npcId, const char* pmodelName)
{
	NPC* npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->SetUpNPCWeapon(pmodelName);

	return 1;
}

int NPCControl::SetFootStep(int npcId, int footstep)
{
	NPC* npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->m_needFootStep = (footstep != 0);
	
	return 1;
}

int NPCControl::SetBloodColor(int npcId, int bloodColor)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	npc->m_bloodColor = bloodColor;
	return 1;
}

int NPCControl::SetDamageMultiples(int npcId, float damageMu)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	if (damageMu < 0.0f)
		return -1;

	npc->m_damageMultiples = damageMu;
	return 1;
}

int NPCControl::SetAttackDamage(int npcId, float damage)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	if (damage < 0)
		damage = 0;

	npc->m_attackDamage = damage;
	return 1;
}

int NPCControl::SetAttackCount(int npcId, int attackCount)
{
	NPC* npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	if (attackCount < 1)
		attackCount = 1;
	if (attackCount > 5)
		attackCount = 5;

	npc->m_attackCount = attackCount;
	return 1;
}

int NPCControl::SetAttackDistance(int npcId, float distance)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	if (distance <= 0.0f)
		return -1;

	if (distance > 8192.0f)
		distance = 8192.0f;

	npc->m_attackDistance = distance;
	return 1;
}

int NPCControl::SetAttackDelayTime(int npcId, float delayTime)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	if (delayTime < 1.0f)
		return -1;

	npc->m_attackDelayTime = delayTime;
	return 1;
}



int NPCControl::SetEnemy(int npcId, int enemyId)
{
	NPC *npc = IsSwNPC(npcId);
	if (npc == null)
		return -2;

	edict_t *targetEnt = INDEXENT(enemyId);
	if (enemyId == -1 || FNullEnt(targetEnt) || !IsAlive(targetEnt))
		npc->m_enemyAPI = null;
	else
		npc->m_enemyAPI = targetEnt;

	return 1;
}





NPC *NPCControl::IsSwNPC(edict_t *ent)
{
	if (FNullEnt(ent))// || IsValidPlayer (ent))
		return null;

	for (int i = 0; i < MAX_NPC; i++)
	{
		if (m_npcs[i] == null)
			continue;

		if (ent == m_npcs[i]->m_iEntity)
			return m_npcs[i];
	}

	return null;
}

NPC *NPCControl::IsSwNPC(int index)
{
	if (index <= 0)
		return null;

	return IsSwNPC(INDEXENT(index));
}

NPC *NPCControl::IsSwNPCForNum(int index)
{
	if (index < 0 || index >= MAX_NPC)
		return null;

	return m_npcs[index];
}
