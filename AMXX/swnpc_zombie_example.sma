#include <amxmodx>
#include <swnpc>

#define PLUGIN  "SwNPC Zombie Example"
#define VERSION "1.0"
#define AUTHOR  "SwNPC"

new const ZOMBIE_MODEL[] = "models/player/zombie_source/zombie_source.mdl";

public plugin_precache()
{
    precache_model(ZOMBIE_MODEL);
}

public plugin_init()
{
    register_plugin(PLUGIN, VERSION, AUTHOR);
    register_clcmd("say /zombie", "cmd_spawn_zombie");
    register_clcmd("say_team /zombie", "cmd_spawn_zombie");
}

public cmd_spawn_zombie(id)
{
    if (!is_user_alive(id))
        return PLUGIN_HANDLED;

    // Spawn at the point the player is aiming at.
    new aim[3];
    new Float:origin[3];

    get_user_origin(id, aim, 3);

    origin[0] = float(aim[0]);
    origin[1] = float(aim[1]);
    origin[2] = float(aim[2]);

    // TEAM_TR makes this NPC hostile to the CT team.
    new npc = swnpc_add_npc("swnpc_zombie", ZOMBIE_MODEL, 200.0, 220.0, TEAM_TR, origin);

    if (npc <= 0)
    {
        client_print(id, print_chat, "[SwNPC] Failed to spawn zombie.");
        return PLUGIN_HANDLED;
    }

    swnpc_set_use_base_sequence(npc);
    swnpc_set_attack_damage(npc, 20.0);
    swnpc_set_attack_distance(npc, 64.0);
    swnpc_set_attack_delay_time(npc, 1.5);
    swnpc_set_dead_remove_time(npc, 5.0);

    client_print(id, print_chat, "[SwNPC] Zombie spawned.");
    return PLUGIN_HANDLED;
}
