/* SwNPC class-based API. Include <swnpc>. */

enum { TEAM_TR = 0, TEAM_CT, TEAM_OTHER };
enum { AS_IDLE = 0, AS_MOVE, AS_ATTACK, AS_ATTACK_GUN, AS_DAMAGE, AS_DEAD, AS_JUMP, AS_ALL };
enum { ASS_UP = 0, ASS_DUCK, ASS_ALL };
enum { NS_ATTACK = 0, NS_DAMAGE, NS_DEAD, NS_FOOTSTEP, NS_ALL };

/* Class definitions: register during swnpc_init(), called from plugin_init().
 * Models must be precached in plugin_precache(). Returns class handle or -1. */
native swnpc_register(const name[], const classname[], const model[], Float:maxHealth, Float:maxSpeed, team);
native swnpc_spawn(classId, Float:origin[3]);
native swnpc_class_set_attack_damage(classId, Float:damage);
native swnpc_class_set_attack_count(classId, count);
native swnpc_class_set_attack_distance(classId, Float:distance);
native swnpc_class_set_attack_delay(classId, Float:delay);
native swnpc_class_set_dead_remove_time(classId, Float:seconds);

/* Instance selection. Each select call replaces the current selection. */
native swnpc_select_all();
native swnpc_select_class(classId);
native swnpc_select_team(team);
native swnpc_selection_clear();
native swnpc_selection_count();
native swnpc_selection_get(index); // zero-based; entity index, or -1
native swnpc_selection_set_health(Float:health);
native swnpc_selection_set_speed(Float:speed);
native swnpc_selection_set_attack_damage(Float:damage);
native swnpc_selection_set_team(team);

/* Instance handles are GoldSrc entity indexes returned by swnpc_spawn(). */
native get_swnpc_maxnum();
native get_swnpc_num();
native is_entity_swnpc(npcId);
native swnpc_npc_remove(npcId);
native swnpc_npc_get_team(npcId);
native swnpc_npc_set_health(npcId, Float:health);
native swnpc_npc_set_max_health(npcId, Float:maxHealth);
native swnpc_npc_set_speed(npcId, Float:speed);
native swnpc_npc_set_team(npcId, team);
native swnpc_npc_set_size(npcId, Float:minSize[3], Float:maxSize[3]);
native swnpc_npc_use_base_sequence(npcId);
native swnpc_npc_set_sequence_name(npcId, asClass, assClass, const asName[]);
native swnpc_npc_set_sequence_id(npcId, asClass, assClass, sequenceId);
native swnpc_npc_set_need_footstep(npcId, footstep);
native swnpc_npc_set_blood_color(npcId, bloodColor);
native swnpc_npc_set_find_enemy_mode(npcId, feMode);
native swnpc_npc_set_add_frags(npcId, addFrags);
native swnpc_npc_set_add_money(npcId, addMoney);
native swnpc_npc_set_dead_remove_time(npcId, Float:seconds);
native swnpc_npc_set_has_weapon(npcId, const pmodelName[]);
native swnpc_npc_set_damage_multiples(npcId, Float:damageMultiples);
native swnpc_npc_set_damage_miss_armor(npcId, missArmor);
native swnpc_npc_set_attack_damage(npcId, Float:damage);
native swnpc_npc_set_attack_count(npcId, attackCount);
native swnpc_npc_set_attack_distance(npcId, Float:distance);
native swnpc_npc_set_attack_delay_time(npcId, Float:delayTime);
native swnpc_npc_fake_takedamage(victim, attack, damage);
native swnpc_npc_fake_kill(victim, attack);
native swnpc_npc_get_this_point(npcId);
native swnpc_npc_get_this_nav_num(npcId);
native swnpc_npc_get_this_nav_pointId(npcId, navNum);
native swnpc_npc_get_goal_waypoint(npcId);
native swnpc_npc_set_goal_waypoint(npcId, goalWaypointId);
native swnpc_npc_get_movetarget(npcId);
native swnpc_npc_get_enemy(npcId);
native swnpc_npc_set_enemy(npcId, enemyId);
native swnpc_npc_get_follow_entity(npcId);
native swnpc_npc_set_follow_entity(npcId, entityId);
native SetDamageValue(damage);

forward SwNPC_Add(npcId);
forward SwNPC_Remove(npcId);
forward SwNPC_Think_Pre(npcId);
forward SwNPC_Think_Post(npcId);
forward SwNPC_Kill_Pre(victim, killer);
forward SwNPC_Kill_Post(victim, killer);
forward SwNPC_TakeDamage_Pre(victim, attack, damage);
forward SwNPC_TakeDamage_Post(victim, attack, damage);
forward SwNPC_PlaySound(npcId, soundClass, soundChannel);

stock swnpc_emit_sound(npcId, soundChannel, const soundFile[])
{
 emit_sound(npcId, soundChannel, soundFile, 1.0, ATTN_NORM, 0, PITCH_NORM);
}
