
#include "core.h"

static cell AMX_NATIVE_CALL amxx_checkSwNPCMaxNum(AMX *amx, cell *params) // 1.42
{
	return MAX_NPC;
}

static cell AMX_NATIVE_CALL amxx_checkSwNPCNum(AMX *amx, cell *params) // 1.42
{
	return g_npcManager->g_SwNPCNum;
}

static cell AMX_NATIVE_CALL amxx_checkIsSwNPC(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	if (!g_npcManager->IsSwNPC(npcId))
		return -1;

	return ENTINDEX(g_npcManager->IsSwNPC(npcId)->m_iEntity);
}

static cell AMX_NATIVE_CALL amxx_addNPC(AMX *amx, cell *params) // 1.42
{
	const char *className = MF_GetAmxString(amx, params[1], apiBuffer++, null);
	const char *modelName = MF_GetAmxString(amx, params[2], apiBuffer++, null);
	const float maxHealth = amx_ctof(params[3]);
	const float maxSpeed = amx_ctof(params[4]);
	const int team = params[5];
	const cell *cpVec1 = g_fn_GetAmxAddr(amx, params[6]);
	const Vector origin = Vector(amx_ctof((float)cpVec1[0]), amx_ctof((float)cpVec1[1]), amx_ctof((float)cpVec1[2]));

	const int npcId = g_npcManager->AddNPC(className, modelName, maxHealth, maxSpeed, team, origin);
	return npcId;
}

static cell AMX_NATIVE_CALL amxx_registerClass(AMX *amx, cell *params)
{
 const char *name=MF_GetAmxString(amx,params[1],apiBuffer++,null);
 const char *classname=MF_GetAmxString(amx,params[2],apiBuffer++,null);
 const char *model=MF_GetAmxString(amx,params[3],apiBuffer++,null);
 return g_npcManager->RegisterClass(name,classname,model,amx_ctof(params[4]),amx_ctof(params[5]),params[6]);
}
static cell AMX_NATIVE_CALL amxx_spawnClass(AMX *amx, cell *params)
{
 const cell *v=g_fn_GetAmxAddr(amx,params[2]);
 return g_npcManager->SpawnClass(params[1],Vector(amx_ctof((float)v[0]),amx_ctof((float)v[1]),amx_ctof((float)v[2])));
}
static cell AMX_NATIVE_CALL amxx_classAttackDamage(AMX *amx, cell *params) { return g_npcManager->SetClassAttackDamage(params[1],amx_ctof(params[2])); }
static cell AMX_NATIVE_CALL amxx_classAttackCount(AMX *amx, cell *params) { return g_npcManager->SetClassAttackCount(params[1],params[2]); }
static cell AMX_NATIVE_CALL amxx_classAttackDistance(AMX *amx, cell *params) { return g_npcManager->SetClassAttackDistance(params[1],amx_ctof(params[2])); }
static cell AMX_NATIVE_CALL amxx_classAttackDelay(AMX *amx, cell *params) { return g_npcManager->SetClassAttackDelayTime(params[1],amx_ctof(params[2])); }
static cell AMX_NATIVE_CALL amxx_classDeadRemove(AMX *amx, cell *params) { return g_npcManager->SetClassDeadRemoveTime(params[1],amx_ctof(params[2])); }
static cell AMX_NATIVE_CALL amxx_selectAll(AMX *amx, cell *params) { return g_npcManager->SelectAll(); }
static cell AMX_NATIVE_CALL amxx_selectClass(AMX *amx, cell *params) { return g_npcManager->SelectClass(params[1]); }
static cell AMX_NATIVE_CALL amxx_selectTeam(AMX *amx, cell *params) { return g_npcManager->SelectTeam(params[1]); }
static cell AMX_NATIVE_CALL amxx_clearSelection(AMX *amx, cell *params) { g_npcManager->ClearSelection(); return 1; }
static cell AMX_NATIVE_CALL amxx_selectionCount(AMX *amx, cell *params) { return g_npcManager->GetSelectionCount(); }
static cell AMX_NATIVE_CALL amxx_selectionGet(AMX *amx, cell *params) { return g_npcManager->GetSelectionAt(params[1]); }

static cell AMX_NATIVE_CALL amxx_npcSetHealth(AMX *amx, cell *params) { return g_npcManager->SetHealth(params[1],amx_ctof(params[2])); }
static cell AMX_NATIVE_CALL amxx_npcSetMaxHealth(AMX *amx, cell *params) { return g_npcManager->SetMaxHealth(params[1],amx_ctof(params[2])); }
static cell AMX_NATIVE_CALL amxx_npcSetSpeed(AMX *amx, cell *params) { return g_npcManager->SetSpeed(params[1],amx_ctof(params[2])); }
static cell AMX_NATIVE_CALL amxx_selectionSetHealth(AMX *amx, cell *params) { return g_npcManager->SetSelectedHealth(amx_ctof(params[1])); }
static cell AMX_NATIVE_CALL amxx_selectionSetSpeed(AMX *amx, cell *params) { return g_npcManager->SetSelectedSpeed(amx_ctof(params[1])); }
static cell AMX_NATIVE_CALL amxx_selectionSetAttackDamage(AMX *amx, cell *params) { return g_npcManager->SetSelectedAttackDamage(amx_ctof(params[1])); }
static cell AMX_NATIVE_CALL amxx_selectionSetTeam(AMX *amx, cell *params) { return g_npcManager->SetSelectedTeam(params[1]); }

static cell AMX_NATIVE_CALL amxx_removeNPC(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	return g_npcManager->RemoveNPCAPI(npcId);
}

static cell AMX_NATIVE_CALL amxx_getTeam(AMX* amx, cell* params) //1.42
{
	const int npcId = params[1];
	NPC* const SwNPC = g_npcManager->IsSwNPC(npcId);
	if (SwNPC == null)
		return -1;

	return SwNPC->m_npcTeam;
}

static cell AMX_NATIVE_CALL amxx_setTeam(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const int team = params[2];
	return g_npcManager->SetTeam(npcId, team);
}

static cell AMX_NATIVE_CALL amxx_setSize(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];

	const cell *cpVec1 = g_fn_GetAmxAddr(amx, params[2]);
	const Vector minSize = Vector(amx_ctof((float)cpVec1[0]), amx_ctof((float)cpVec1[1]), amx_ctof((float)cpVec1[2]));

	const cell *cpVec2 = g_fn_GetAmxAddr(amx, params[3]);
	const Vector maxSize = Vector(amx_ctof((float)cpVec2[0]), amx_ctof((float)cpVec2[1]), amx_ctof((float)cpVec2[2]));

	return g_npcManager->SetSize(npcId, minSize, maxSize);
}

static cell AMX_NATIVE_CALL amxx_baseSequence(AMX* amx, cell* params) // 1.50
{
	const int npcId = params[1];

	return g_npcManager->BaseSequence(npcId);
}

static cell AMX_NATIVE_CALL amxx_setSequenceName(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const int ASClass = params[2];
	const int ASSClass = params[3];
	const char *ASName = MF_GetAmxString(amx, params[4], apiBuffer++, null);

	return g_npcManager->SetSequence(npcId, ASClass, ASSClass, ASName);
}

static cell AMX_NATIVE_CALL amxx_setSequenceId(AMX* amx, cell* params)
{
	const int npcId = params[1];
	const int ASClass = params[2];
	const int ASSClass = params[3];
	const int ASModelId = params[4];

	return g_npcManager->SetSequence(npcId, ASClass, ASSClass, "setfor_id", ASModelId);
}

static cell AMX_NATIVE_CALL amxx_setFootStepSound(AMX* amx, cell* params)
{
	const int npcId = params[1];
	const int footStepSound = params[2];

	return g_npcManager->SetFootStep(npcId, footStepSound);
}

static cell AMX_NATIVE_CALL amxx_setBloodColor(AMX* amx, cell* params) // 1.42
{
	const int npcId = params[1];
	const int bloodColor = params[2];

	return g_npcManager->SetBloodColor(npcId, bloodColor);
}

static cell AMX_NATIVE_CALL amxx_findEnemyMode(AMX* amx, cell* params) // 1.42
{
	const int npcId = params[1];
	const int feMode = params[2];

	return g_npcManager->SetFEMode(npcId, feMode);
}

static cell AMX_NATIVE_CALL amxx_setAddFrags(AMX *amx, cell *params) // 1.48
{
	const int npcId = params[1];
	const int addFrags = params[2];

	return g_npcManager->SetAddFrags(npcId, addFrags);
}

static cell AMX_NATIVE_CALL amx_setAddMoney(AMX* amx, cell* params)
{
	const int npcId = params[1];
	const int addMoney = params[2];

	return g_npcManager->SetAddMoney(npcId, addMoney);
}

static cell AMX_NATIVE_CALL amxx_setDeadRemoveTime(AMX *amx, cell *params) // 1.48
{
	const int npcId = params[1];
	const float deadRemoveTime = amx_ctof(params[2]);

	return g_npcManager->SetDeadRemoveTime(npcId, deadRemoveTime);
}

static cell AMX_NATIVE_CALL amxx_setHasWeapon(AMX* amx, cell* params)
{
	const int npcId = params[1];
	const char* pmodelName = MF_GetAmxString(amx, params[2], apiBuffer++, null);

	return g_npcManager->SetHasWeapon(npcId, pmodelName);
}

static cell AMX_NATIVE_CALL amxx_setDamageMultiples(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const float damageMu = amx_ctof(params[2]);

	return g_npcManager->SetDamageMultiples(npcId, damageMu);
}

static cell AMX_NATIVE_CALL amxx_setDamageMissArmor(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const bool missArmor = (params[2] == 0) ? false : true;

	return g_npcManager->SetDamageMissArmor(npcId, missArmor);
}

static cell AMX_NATIVE_CALL amxx_setAttackDamage(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const float damage = amx_ctof(params[2]);

	return g_npcManager->SetAttackDamage(npcId, damage);
}

static cell AMX_NATIVE_CALL amx_setAttackCount(AMX* amx, cell* params)
{
	const int npcId = params[1];
	const float attackCount = params[2];

	return g_npcManager->SetAttackCount(npcId, attackCount);
}

static cell AMX_NATIVE_CALL amxx_setAttackDistance(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const float distance = amx_ctof(params[2]);

	return g_npcManager->SetAttackDistance(npcId, distance);
}

static cell AMX_NATIVE_CALL amxx_setAttackDelayTime(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const float delayTime = amx_ctof(params[2]);

	return g_npcManager->SetAttackDelayTime(npcId, delayTime);
}

static cell AMX_NATIVE_CALL amxx_FakeTakeDamage(AMX* amx, cell* params) // 1.42
{
	const int victimId = params[1];
	const int attackId = params[2];
	const int damage = params[3];

	edict_t* const victim = INDEXENT(victimId);
	edict_t* const attack = INDEXENT(attackId);

	if (FNullEnt(victim))
		return -1;

	if (g_npcManager->IsSwNPC(attack) == null && g_npcManager->IsSwNPC(victim) == null)
		return -2;

	TakeDamage(victim, attack, damage, 0);
	return 1;
}

static cell AMX_NATIVE_CALL amxx_FakeKill(AMX* amx, cell* params)
{
	const int victimId = params[1];
	edict_t* const victim = INDEXENT(victimId);
	if (FNullEnt(victim) || g_npcManager->IsSwNPC(victim) == null)
		return -2;

	const int attackId = params[2];
	edict_t* const attack = INDEXENT(attackId);

	KillAction(victim, attack, false);
	return 1;
}

static cell AMX_NATIVE_CALL amxx_getNpcWpIndex(AMX* amx, cell* params) // 1.42
{
	const int npcId = params[1];

	return g_npcManager->GetWpData(npcId, -2);
}

static cell AMX_NATIVE_CALL amxx_getNpcNavNums(AMX* amx, cell* params) // 1.42
{
	const int npcId = params[1];

	return g_npcManager->GetWpData(npcId, -1);
}

static cell AMX_NATIVE_CALL amxx_getNpcNavPointId(AMX* amx, cell* params) // 1.42
{
	const int npcId = params[1];
	const int navNum = params[2];

	return g_npcManager->GetWpData(npcId, navNum);
}

static cell AMX_NATIVE_CALL amxx_getGoalWaypoint(AMX* amx, cell* params) // 1.42
{
	const int npcId = params[1];

	return g_npcManager->GetGoalWaypoint(npcId);
}

static cell AMX_NATIVE_CALL amxx_setGoalWaypoint(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const int goalWaypoint = params[2];

	return g_npcManager->SetGoalWaypoint(npcId, goalWaypoint);
}

static cell AMX_NATIVE_CALL amxx_getMoveTarget(AMX* amx, cell* params) // 1.42
{
	const int npcId = params[1];

	NPC* const SwNPC = g_npcManager->IsSwNPC(npcId);
	if (SwNPC == null)
		return -2;

	if (FNullEnt(SwNPC->m_moveTargetEntity))
		return -1;

	return ENTINDEX(SwNPC->m_moveTargetEntity);
}

static cell AMX_NATIVE_CALL amxx_getEnemy(AMX* amx, cell* params) // 1.42
{
	const int npcId = params[1];

	NPC* const SwNPC = g_npcManager->IsSwNPC(npcId);
	if (SwNPC == null)
		return -2;

	if (FNullEnt(SwNPC->m_enemy))
		return -1;

	return ENTINDEX(SwNPC->m_enemy);
}

static cell AMX_NATIVE_CALL amxx_setEnemy(AMX *amx, cell *params) // 1.42
{
	const int npcId = params[1];
	const int enemyId = params[2];

	return g_npcManager->SetEnemy(npcId, enemyId);
}

static cell AMX_NATIVE_CALL amxx_getFollowEntity(AMX* amx, cell* params) // 1.48
{
	const int npcId = params[1];

	NPC* const SwNPC = g_npcManager->IsSwNPC(npcId);
	if (SwNPC == null)
		return -2;

	if (FNullEnt(SwNPC->m_followEntity))
		return -1;

	return ENTINDEX(SwNPC->m_followEntity);
}

static cell AMX_NATIVE_CALL amxx_setFollowEntity(AMX *amx, cell *params) // 1.48
{
	const int npcId = params[1];
	const int entityId = params[2];

	NPC* const npc = g_npcManager->IsSwNPC(npcId);
	if (npc == null)
		return -2;

	edict_t *entity = INDEXENT(entityId);
	if (entityId == -1 || FNullEnt(entity) || !IsAlive(entity) || 
		(!IsValidPlayer (entity) && !g_npcManager->IsSwNPC(entityId)))
		npc->m_followEntity = null;
	else
		npc->m_followEntity = entity;

	return 1;
}

static cell AMX_NATIVE_CALL amxx_TDP_SetDamageValue(AMX *amx, cell *params)
{
	if (!g_TDP_cvOn)
		return -1;

	g_TDP_damageValue = params[1];
	return 1;
}

AMX_NATIVE_INFO swnpc_natives[] =
{
	{ "swnpc_register", amxx_registerClass },
	{ "swnpc_spawn", amxx_spawnClass },
	{ "swnpc_class_set_attack_damage", amxx_classAttackDamage },
	{ "swnpc_class_set_attack_count", amxx_classAttackCount },
	{ "swnpc_class_set_attack_distance", amxx_classAttackDistance },
	{ "swnpc_class_set_attack_delay", amxx_classAttackDelay },
	{ "swnpc_class_set_dead_remove_time", amxx_classDeadRemove },
	{ "swnpc_select_all", amxx_selectAll },
	{ "swnpc_select_class", amxx_selectClass },
	{ "swnpc_select_team", amxx_selectTeam },
	{ "swnpc_selection_clear", amxx_clearSelection },
	{ "swnpc_selection_count", amxx_selectionCount },
	{ "swnpc_selection_get", amxx_selectionGet },
	{ "swnpc_npc_set_health", amxx_npcSetHealth },
	{ "swnpc_npc_set_max_health", amxx_npcSetMaxHealth },
	{ "swnpc_npc_set_speed", amxx_npcSetSpeed },
	{ "swnpc_selection_set_health", amxx_selectionSetHealth },
	{ "swnpc_selection_set_speed", amxx_selectionSetSpeed },
	{ "swnpc_selection_set_attack_damage", amxx_selectionSetAttackDamage },
	{ "swnpc_selection_set_team", amxx_selectionSetTeam },

	// Base SwNPC
	{ "get_swnpc_maxnum", amxx_checkSwNPCMaxNum },
	{ "get_swnpc_num", amxx_checkSwNPCNum }, 
	{ "is_entity_swnpc", amxx_checkIsSwNPC }, 

	// Add / Remove SwNPC
	{ "swnpc_npc_remove", amxx_removeNPC }, 

	// SwNPC Base
	{ "swnpc_npc_get_team", amxx_getTeam },
	{ "swnpc_npc_set_team", amxx_setTeam },

	{ "swnpc_npc_set_size", amxx_setSize }, 

	{ "swnpc_npc_use_base_sequence", amxx_baseSequence },
	{ "swnpc_npc_set_sequence_name", amxx_setSequenceName },
	{ "swnpc_npc_set_sequence_id", amxx_setSequenceId }, 

	{ "swnpc_npc_set_need_footstep", amxx_setFootStepSound },
	{ "swnpc_npc_set_blood_color", amxx_setBloodColor },

	{ "swnpc_npc_set_find_enemy_mode", amxx_findEnemyMode }, 

	{ "swnpc_npc_set_add_frags", amxx_setAddFrags }, 
	{ "swnpc_npc_set_add_money", amx_setAddMoney  },

	{ "swnpc_npc_set_dead_remove_time", amxx_setDeadRemoveTime }, 
	{ "swnpc_npc_set_has_weapon", amxx_setHasWeapon }, 
	
	// Attack and Damage
	{ "swnpc_npc_set_damage_multiples", amxx_setDamageMultiples },
	{ "swnpc_npc_set_damage_miss_armor", amxx_setDamageMissArmor },

	{ "swnpc_npc_set_attack_damage", amxx_setAttackDamage }, 
	{ "swnpc_npc_set_attack_count", amx_setAttackCount },
	{ "swnpc_npc_set_attack_distance", amxx_setAttackDistance }, 
	{ "swnpc_npc_set_attack_delay_time", amxx_setAttackDelayTime }, 

	// Fake Damage and Kill
	{ "swnpc_npc_fake_takedamage", amxx_FakeTakeDamage },
	{ "swnpc_npc_fake_kill", amxx_FakeKill},

	// Waypoint
	{ "swnpc_npc_get_this_point", amxx_getNpcWpIndex },
	{ "swnpc_npc_get_this_nav_num", amxx_getNpcNavNums },
	{ "swnpc_npc_get_this_nav_pointId", amxx_getNpcNavPointId },
	{ "swnpc_npc_get_goal_waypoint", amxx_getGoalWaypoint },
	{ "swnpc_npc_set_goal_waypoint", amxx_setGoalWaypoint }, 

	// About Enemy / other entity
	{ "swnpc_npc_get_movetarget", amxx_getMoveTarget},
	{ "swnpc_npc_get_enemy", amxx_getEnemy},
	{ "swnpc_npc_set_enemy", amxx_setEnemy }, 
	{ "swnpc_npc_get_follow_entity", amxx_getFollowEntity },
	{ "swnpc_npc_set_follow_entity", amxx_setFollowEntity }, 

	// Only For TakeDamage_Pre
	{ "SetDamageValue", amxx_TDP_SetDamageValue  }, 
	{NULL, NULL}, 
};