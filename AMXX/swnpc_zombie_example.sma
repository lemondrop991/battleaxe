#include <amxmodx>
#include <swnpc>

#define PLUGIN  "SwNPC Zombie Example"
#define VERSION "2.0"
#define AUTHOR  "SwNPC"

new const ZOMBIE_MODEL[] = "models/player/zombie_source/zombie_source.mdl";
new g_zombieClass = -1;

public plugin_precache()
{
    precache_model(ZOMBIE_MODEL);
}

public plugin_init()
{
    register_plugin(PLUGIN, VERSION, AUTHOR);
    swnpc_init();

    register_clcmd("say /zombie", "cmd_spawn_zombie");
    register_clcmd("say_team /zombie", "cmd_spawn_zombie");
}

// Register NPC types once when this plugin initializes.
public swnpc_init()
{
    g_zombieClass = swnpc_register(
        "zombie",
        "swnpc_zombie",
        ZOMBIE_MODEL,
        200.0,
        220.0,
        TEAM_TR
    );

    if (g_zombieClass < 0)
    {
        log_amx("[SwNPC] Failed to register zombie class (result: %d).", g_zombieClass);
        return;
    }

    swnpc_class_set_attack_damage(g_zombieClass, 20.0);
    swnpc_class_set_attack_distance(g_zombieClass, 64.0);
    swnpc_class_set_attack_delay(g_zombieClass, 1.5);
    swnpc_class_set_dead_remove_time(g_zombieClass, 5.0);
}

public cmd_spawn_zombie(id)
{
    if (!is_user_alive(id))
        return PLUGIN_HANDLED;

    new aim[3];
    new Float:origin[3];

    get_user_origin(id, aim, 3);
    origin[0] = float(aim[0]);
    origin[1] = float(aim[1]);
    origin[2] = float(aim[2]);

    new npc = swnpc_spawn(g_zombieClass, origin);
    if (npc <= 0)
    {
        log_amx("[SwNPC] Failed to spawn zombie (class: %d, result: %d).", g_zombieClass, npc);
        client_print(id, print_chat, "[SwNPC] Spawn failed (class %d, result %d). Check swnpc.log.", g_zombieClass, npc);
        return PLUGIN_HANDLED;
    }

    client_print(id, print_chat, "[SwNPC] Zombie spawned (entity %d).", npc);
    return PLUGIN_HANDLED;
}
