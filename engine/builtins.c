#include "builtins.h"

#include "util.h"
#include "log.h"
#include "game_state.h"
#include "fields.h"
#include "resource_registry.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#pragma region BUILTIN_FUNCTIONS

/*int builtin_shoot(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_Ammo, _gr->settings.shoot.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }
    
    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }
    
    int limit = _gr->settings.shoot.range;
    while (limit--) { 
        move_coord(&x, &y, d, 1);
        if (!in_bounds(x,y)) break;

        field_state* field = fields.get(x,y);
        unsigned int props = fields.properties_of_field(field, ps);

        set_overlay(field, BULLET);
        set_color_overlay(field, FORE, YELLOW);
        print_board(); wait(0.02);

        if (props & PROP_OBSTRUCTION) {
            fields.damage_field(field, KINETIC_DMG | PROJECTILE_DMG, ps, "Got shot");
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }
        else if ((props & PROP_PLAYER) && !((props & PROP_COVER) || (props & PROP_SHELTER))) {
            for(int i = 0; i < field->entities->count; i++) {
                entity_t* e = get_entity(field->entities, i);
                if (e->type == ENTITY_PLAYER) {
                    kill_player(e->player, "Got shot");
                    break;
                }
            }
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }
    }
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_look(player_state* ps) {
    int looking_for = ps->stack[--ps->sp];
    direction d = (direction)ps->stack[--ps->sp];

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    int i = 0;
    incr:
    i++;
    if (_gr->settings.look.range >= 0 && i > _gr->settings.look.range) { ps->stack[ps->sp++] = INSTR_OUT_OF_RANGE; return 0; }
    move_coord(&x, &y, d, 1);
    if (!in_bounds(x,y)) { ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS; return 0; }
    unsigned int props = fields.properties(x,y,ps);
    // basically using field 'is' operator 
    if ((props & looking_for) == looking_for) { ps->stack[ps->sp++] = i; return 0; }
    if (props & PROP_OBSTRUCTION) { ps->stack[ps->sp++] = INSTR_OBSTRUCTED; return 0; }
    goto incr;
}

// Returns the empty result on failure
int builtin_scan(player_state* ps) {
    int p = ps->stack[--ps->sp];
    direction d = (direction)ps->stack[--ps->sp];

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    int result = 0;

    if (_gr->settings.scan.range >= 0 && p > _gr->settings.scan.range) { ps->stack[ps->sp++] = 0; return 0; }
    move_coord(&x, &y, d, p);
    if (in_bounds(x, y)) {   
        result = fields.properties(x,y,ps);
    }

    ps->stack[ps->sp++] = result;
    return 0;
}

int builtin_mine(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_Explosive, _gr->settings.mine.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);
    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }
    char kill = 0;

    field_state* field = fields.get(x,y);
    for(int i = 0; i < field->entities->count; i++) {
        entity_t* e = get_entity(field->entities, i);
        if (e->type == ENTITY_PLAYER) {
            kill_player(e->player, "Hit by a thrown mine"); 
            kill = 1; 
        }
    }

    if (!kill) {
        set_overlay(field, MINE);
        set_color_overlay(field, FORE, WHITE);
        
        field_args* args = malloc(sizeof(field_args));
        args->x = x;
        args->y = y;
        add_event(
            field->exit_events,
            PHYSICAL_EVENT,
            events.mine, 
            args
        );
    }
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_move(player_state* ps) { 
    direction d = (direction)ps->stack[--ps->sp];

    if (ps->entity->location.type == VEHICLE_LOCATION) {
        int result = get_vehicle_move_func(ps->entity->location.vehicle->type)(ps->entity->location.vehicle, ps, d);
        ps->stack[ps->sp++] = result;
        return result > 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    if (fields.properties(x,y,ps) & PROP_OBSTRUCTION) {
        ps->stack[ps->sp++] = INSTR_OBSTRUCTED;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if(!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0; 
    }

    if(fields.properties(x,y,ps) & PROP_OBSTRUCTION) {
        ps->stack[ps->sp++] = INSTR_OBSTRUCTED;
        return 0; 
    }

    move_entity_to_location(ps->entity, field_location_from_coords(x,y));

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_chop(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OBSTRUCTED;
        return 0; 
    }

    field_state* field = fields.get(x,y);
    unsigned int props = fields.properties_of_field(field, ps);

    // What if frozen???
    if (props & PROP_IS_TREE) {
        tile* t = pop_tile(field->tiles);
        free(t); // Helper for this! Including clean up of events and such
        add_resource(&ps->resources, R_Wood, _gr->settings.chop.wood_gain);
        int got_sapling = rand() % 100 < _gr->settings.chop.sapling_chance;
        if (got_sapling) add_resource(&ps->resources, R_Sapling, 1);
    }
    else {
        for(int i = 0; i < field->entities->count; i++) {
            entity_t* e = get_entity(field->entities, i);
            if (e->type == ENTITY_PLAYER) {
                kill_player(e->player, "Chopped to pieces");
                break;
            }
        }
    }

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_trench(player_state* ps) {
    int p = ps->stack[--ps->sp];
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_Wood, _gr->settings.trench.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }
    p = clamp(p, _gr->settings.trench.range, 0);

    move_coord(&x, &y, d, p);

    if (!in_bounds(x, y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);
    if (field->tiles->count == 0) {
        push_tile(field->tiles, create_tile(tile_template_lookup + 0));
        ps->stack[ps->sp++] = INSTR_SUCCESS;
        return 1;
    }

    ps->stack[ps->sp++] = INSTR_INVALID_TARGET;
    return 0;
}

int builtin_fortify(player_state* ps) {
    int p = ps->stack[--ps->sp];
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_Wood, _gr->settings.fortify.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    } 

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }
    p = clamp(p, _gr->settings.fortify.range, 0);

    move_coord(&x, &y, d, p);

    if (!in_bounds(x, y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);
    unsigned int props = fields.properties_of_field(field,ps);

    int success = (props & PROP_IS_TRENCH) || (props & PROP_IS_WALL) || (props & PROP_IS_MINE_SHAFT);

    _log(DEBUG, ">> %i", success);

    if (success)
        push_tile(field->tiles, create_tile(tile_template_lookup + 2));

    ps->stack[ps->sp++] = success ? INSTR_SUCCESS : INSTR_INVALID_TARGET;
    return success;
}

int builtin_bomb(player_state* ps) {
    int p = ps->stack[--ps->sp];
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_Explosive, _gr->settings.bomb.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }
    p = clamp(p, _gr->settings.bomb.range, 0);

    move_coord(&x, &y, d, p);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);

    bomb_event_args* args = malloc(sizeof(bomb_event_args));
    args->x = x;
    args->y = y;
    args->player_id = ps->entity->id;
    add_event(_gs->events, PHYSICAL_EVENT, events.bomb, args);
    set_color_overlay(field, FORE, RED);
    set_overlay(field, TARGET);

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_write(player_state* ps) {
    field_state* field = location_field(ps->entity->location);
    if (field == NULL) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    field->player_data = ps->stack[--ps->sp];

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 0;
}

int builtin_read(player_state* ps) {
    if (ps->sp + 1 >= _gr->stack_size) {
        kill_player(ps, stack_overflow_msg);
        return 0;
    }

    field_state* field = location_field(ps->entity->location);
    if (field == NULL) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    ps->stack[ps->sp++] = field->player_data;
    return 0;
}

int builtin_projection(player_state* ps) {
    if (!spend_resource(&ps->resources, R_Mana, _gr->settings.projection.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }  
 
    if (
        !ps->is_original_player
        || ps->entity->location.type == VEHICLE_LOCATION && !(get_vehicle_capacity(ps->entity->location.vehicle->type) > ps->entity->location.vehicle->entities->count)
    ) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }  

    player_state* projection = copy_player_state(ps);
    copy_resource_registry(&ps->resources, &projection->resources);

    add_entity(_gs->entities, entity_of_player(projection));
    if (projection->team)
        projection->team->members_alive++;

    move_entity_to_location(projection->entity, ps->entity->location);

    player_event_args* args = malloc(sizeof(player_event_args));
    args->player_id = projection->entity->id;
    add_event(_gs->events, MAGICAL_EVENT, events.projection_upkeep, args);

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    projection->stack[projection->sp++] = INSTR_ERROR;
    return 0;
}

int builtin_freeze(player_state* ps) {
    int p = ps->stack[--ps->sp];
    direction d = (direction)ps->stack[--ps->sp];

    /*if(!spend_resource(&ps->resources, R_Mana, _gr->settings.freeze.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }
    p = clamp(p, _gr->settings.freeze.range, 0);

    move_coord(&x, &y, d, p);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);

    if(field->type == ICE_BLOCK) {
        field->data->ice_block.melt_event_args->remaining += _gr->settings.freeze.refreeze;
        ps->stack[ps->sp++] = INSTR_SUCCESS;
        return 0;
    }

    ice_block_melt_event_args* args = malloc(sizeof(ice_block_melt_event_args));
    args->x = x;
    args->y = y;
    args->player_id = ps->entity->id;
    args->remaining = _gr->settings.freeze.duration;
    add_event(_gs->events, NONE_EVENT, events.ice_block_melt, args);

    set_color_overlay(field, FORE, ICE_BLUE);
    set_color_overlay(field, BACK, BLACK);
    set_overlay(field, SNOWFLAKE);
    print_board(); wait(1);

    field_data* new_data = malloc(sizeof(field_data));
    new_data->ice_block.inner = field->data;
    new_data->ice_block.inner_type = field->type;
    new_data->ice_block.melt_event_args = args;
    field->type = ICE_BLOCK;
    field->data = new_data;

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_fireball(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];
    if(!spend_resource(&ps->resources, R_Mana, _gr->settings.fireball.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    int limit = _gr->settings.fireball.range;
    while(limit--) {
        move_coord(&x, &y, d, 1);
        if (!in_bounds(x,y)) break;

        field_state* field = fields.get(x,y);
        unsigned int props = fields.properties_of_field(field, ps);

        if (props & PROP_OBSTRUCTION) {
            fields.damage_field(field, FIRE_DMG | PROJECTILE_DMG, ps, "Hit by a fireball");
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }
        else if ((props & PROP_PLAYER) && !((props & PROP_COVER) || (props & PROP_SHELTER))) {
            for(int i = 0; i < field->entities->count; i++) {
                entity_t* e = get_entity(field->entities, i);
                if (e->type == ENTITY_PLAYER) {
                    kill_player(e->player, "Hit by a fireball");
                    break;
                }
            }
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }

        set_color_overlay(field, FORE, RED);
        set_overlay(field, FILLED_CIRCLE);
        print_board(); wait(0.05);
    }

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 0;
}

int builtin_meditate(player_state* ps) {
    add_resource(&ps->resources, R_Mana, _gr->settings.meditate.amount);
    field_state* field = location_field(ps->entity->location);

    if (field != NULL) {
        field->background_color = MAGIC_PURPLE;
        field->overlays |= BACKGROUND_COLOR_OVERLAY;
    }

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_dispel(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];
    if(!spend_resource(&ps->resources, R_Mana, _gr->settings.dispel.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    } 

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);
    remove_events_of_kind(field->enter_events, MAGICAL_EVENT);
    remove_events_of_kind(field->exit_events, MAGICAL_EVENT);

    set_overlay(field, LARGE_X);
    set_color_overlay(field, FORE, MAGIC_PURPLE);
    print_board(); wait(0.5);
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_disarm(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);
    remove_events_of_kind(field->enter_events, PHYSICAL_EVENT);
    remove_events_of_kind(field->exit_events, PHYSICAL_EVENT);

    set_overlay(field, LARGE_X);
    print_board(); wait(0.5);
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_mana_drain(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_Mana, _gr->settings.mana_drain.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);

    set_overlay(field, EMPTY_DIAMOND);
    set_color_overlay(field, FORE, MAGIC_PURPLE);
    add_event(
        field->enter_events,
        MAGICAL_EVENT,
        events.mana_drain, NULL
    );
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_pager_set(player_state* ps) {
    int new_channel = ps->stack[--ps->sp];
    int change = new_channel == ps->pager_channel;
    ps->pager_channel = new_channel;
    ps->stack[ps->sp++] = change;
    return 0;
}

// Saving an int as a void pointer is a bit hacky
int builtin_pager_read(player_state* ps) {
    if (ps->sp + 1 >= _gr->stack_size) {
        kill_player(ps, stack_overflow_msg);
        return 0;
    }

    if (ps->pager_msgs->count <= 0) 
        ps->stack[ps->sp++] = INSTR_ERROR;
    else {
        int msg = (int)array_list.get(ps->pager_msgs, 0);
        ps->stack[ps->sp++] = msg;
        array_list.remove(ps->pager_msgs, 0, 0);
    }
    return 0;
}

// Saving an int as a void pointer is a bit hacky
int builtin_pager_write(player_state* ps) {
    int msg = ps->stack[--ps->sp];
    int channel = ps->pager_channel;
    int hits = 0;
    for(int i = 0; i < _gs->entities->count; i++) {
        entity_t* other = get_entity(_gs->entities, i);
        if (other->type != ENTITY_PLAYER) continue;

        if (other->id != ps->entity->id && other->player->pager_channel == channel) {
            hits++;
            array_list.add(other->player->pager_msgs, (void*)msg);
        }
        
    }
    ps->stack[ps->sp++] = hits > 0 ? INSTR_SUCCESS : INSTR_ERROR;
    return 0;
}

int builtin_wall(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    /*int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!spend_resource(&ps->resources, R_Wood, _gr->settings.wall.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    if (!in_bounds(x, y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);
    switch (field->type) {
        case EMPTY: {
            fields.build.wall(field);
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }
    }

    ps->stack[ps->sp++] = INSTR_INVALID_TARGET;
    return 0;
}

int builtin_plant_tree(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];
    
    if (!spend_resource(&ps->resources, R_Sapling, 1)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    } 
    
    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x, y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_countdown_args* args = malloc(sizeof(field_countdown_args));
    args->x = x;
    args->y = y;
    args->player_id = ps->entity->id;
    args->remaining = _gr->settings.plant_tree.delay;

    add_event(_gs->events, PHYSICAL_EVENT, events.tree_grow, args);
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 0;
}

int builtin_bridge(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];
    
    /*if (!spend_resource(&ps->resources, R_Wood, _gr->settings.bridge.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x, y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);
    if (field->type != OCEAN) {
        ps->stack[ps->sp++] = INSTR_INVALID_TARGET;
        return 0;
    }

    // Better way of building / replacing fields
    remove_events_of_kind(field->enter_events, FIELD_EVENT);
    remove_events_of_kind(field->exit_events, FIELD_EVENT);

    field->type = BRIDGE;
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_collect(player_state* ps) {
    int p = ps->stack[--ps->sp];
    direction d = (direction)ps->stack[--ps->sp];

    /*int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }
    p = clamp(p, _gr->settings.collect.range, 0);

    move_coord(&x, &y, d, p);

    if (!in_bounds(x, y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);

    int success = 0;
    int change = 0;
    switch (field->type) {
        case TREE:
            add_resource(&ps->resources, R_Sapling, 1);
            success = 1;
            break;
        case MINE_SHAFT:
            add_resource(&ps->resources, R_Metal, 1);
            success = 1;
            break;
        case CLAY:
            switch (field->data->clay_pit.amount) {
                case 0: {
                    fields.remove_field(field);
                    add_resource(&ps->resources, R_Clay, 1);
                    success = 1;
                    change = 1;
                    break;
                }
                default: {
                    int collected = field->data->clay_pit.amount > _gr->settings.clay_pit.collect_max ? _gr->settings.clay_pit.collect_max : field->data->clay_pit.amount;
                    field->data->clay_pit.amount -= collected;
                    add_resource(&ps->resources, R_Clay, collected);
                    success = 1;
                    change = 1;
                    break;
                }
            }
            break;
    }

    ps->stack[ps->sp++] = success;
    return change;
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 0;
}

int builtin_say(player_state* ps) {
    int v = ps->stack[--ps->sp];
    char msg[100 + 1];
    snprintf(msg, 100, "%s#%i: %i", ps->name, ps->entity->id, v);
    print_to_feed(msg);
    _log(INFO, msg);
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 0;
}

int builtin_mount(player_state* ps) {
    int d = ps->stack[--ps->sp];

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    } 

    field_state* field = fields.get(x,y);
    
    vehicle_state* vehicle = NULL;
    for(int i = 0; i < field->entities->count; i++) {
        entity_t* e = get_entity(field->entities, i);
        if (e->type == ENTITY_VEHICLE) 
        vehicle = e->vehicle;
    }
    if (vehicle == NULL)  {
        ps->stack[ps->sp++] = INSTR_INVALID_TARGET;
        return 0;
    }

    if (!(vehicle->entities->count < get_vehicle_capacity(vehicle->type))) {
        ps->stack[ps->sp++] = INSTR_INVALID_TARGET;
        return 0;
    } 

    move_entity_to_location(ps->entity, vehicle_location(vehicle));

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_dismount(player_state* ps) {
    int d = ps->stack[--ps->sp];

    if (!ps->entity->location.type == VEHICLE_LOCATION) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    if (ps->entity->location.type != VEHICLE_LOCATION) {
        ps->stack[ps->sp++] = INSTR_INVALID_TARGET;
        return 1;
    }

    field_state* field = fields.get(x,y);
    move_entity_to_location(ps->entity, field_location_from_field(field));

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_boat(player_state* ps) {
    int d = ps->stack[--ps->sp];
    
    /*if (!spend_resource(&ps->resources, R_Wood, _gr->settings.boat.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }
    
    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);

    if (field->type != OCEAN) {
        ps->stack[ps->sp++] = INSTR_INVALID_TARGET;
        return 0;
    }
    
    vehicle_state* boat = malloc(sizeof(vehicle_state));
    boat->entities = array_list.create(get_vehicle_capacity(VEHICLE_BOAT));
    boat->type = VEHICLE_BOAT;

    zero_out_registry(&boat->resources);
    set_resource_entry(&boat->resources, R_Wood, 0, _gr->settings.boat.wood_cap);
    set_resource_entry(&boat->resources, R_Clay, 0, _gr->settings.boat.clay_cap);
    set_resource_entry(&boat->resources, R_Ammo, 0, _gr->settings.boat.ammo_cap);
    set_resource_entry(&boat->resources, R_Sapling, 0, _gr->settings.boat.sapling_cap);
    set_resource_entry(&boat->resources, R_BearTrap, 0, _gr->settings.boat.beartrap_cap);
    set_resource_entry(&boat->resources, R_Explosive, 0, _gr->settings.boat.explosive_cap);
    set_resource_entry(&boat->resources, R_Metal, 0, _gr->settings.boat.metal_cap);

    entity_t* e = entity_of_vehicle(boat);
    add_entity(field->entities, e);
    move_entity_to_location(e, field_location_from_coords(x, y));
    
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_bear_trap(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_BearTrap, 1)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x,y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    field_state* field = fields.get(x,y);
    field->symbol = BEAR_TRAP;
    field->foreground_color = WHITE;
    add_event(
        field->enter_events,
        PHYSICAL_EVENT,
        events.bear_trap_trigger, NULL
    );

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_throw_clay(player_state* ps) {
    int p = ps->stack[--ps->sp];
    direction d = (direction)ps->stack[--ps->sp];

    /*if(!spend_resource(&ps->resources, R_Clay, _gr->settings.throw_clay.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }
    p = clamp(p, _gr->settings.throw_clay.range, 0);
    
    while (p--) { 
        move_coord(&x, &y, d, 1);
        if (!in_bounds(x,y)) {
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }

        field_state* field = fields.get(x,y);
        unsigned int props = fields.properties_of_field(field, ps);

        set_overlay(field, FILLED_CIRCLE);
        set_color_overlay(field, FORE, CLAY_BROWN);
        print_board(); wait(0.02);
        
        if (props & PROP_OBSTRUCTION) {
            fields.damage_field(field, KINETIC_DMG | PROJECTILE_DMG, ps, "Got shot");
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }
        else if ((props & PROP_PLAYER) && !((props & PROP_COVER) || (props & PROP_SHELTER))) {
            for(int i = 0; i < field->entities->count; i++) {
                entity_t* e = get_entity(field->entities, i);
                if (e->type == ENTITY_PLAYER) {
                    kill_player(e->player, "Got shot");
                    break;
                }
            }
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }    
    }

    // clayify field
    field_state* field = fields.get(x,y);
    switch (field->type) {
        case EMPTY:
            fields.build.clay_pit(field);
            break;
        case CLAY:
            if (field->data->clay_pit.amount < _gr->settings.clay_pit.contain_limit)
                field->data->clay_pit.amount++;
            break;
    }

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_clay_golem(player_state* ps) {

    if (!spend_resource(&ps->resources, R_Clay, _gr->settings.clay_golem.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }  

    if (
        !ps->is_original_player
        || ps->entity->location.type == VEHICLE_LOCATION && !(get_vehicle_capacity(ps->entity->location.vehicle->type) > ps->entity->location.vehicle->entities->count)
    ) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }  

    player_state* golem = copy_player_state(ps);
    golem->team = NULL;
    copy_empty_resource_registry(&default_resource_registry, &golem->resources);

    entity_t* e = entity_of_player(golem);
    add_entity(_gs->entities, e);

    move_entity_to_location(e, ps->entity->location);

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    golem->stack[golem->sp++] = INSTR_ERROR;
    return 0;
}

int builtin_drop(player_state* ps) {
    int resource = ps->stack[--ps->sp];
    int drop_amount = ps->stack[--ps->sp];

    int held_amount = peek_resource(&ps->resources, resource);
    if (held_amount == 0) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    if (drop_amount > held_amount)
        drop_amount = held_amount;

    spend_resource(&ps->resources, resource, drop_amount);

    int success = 0;
    location loc = ps->entity->location;

    switch (loc.type) {
        case FIELD_LOCATION:
            add_resource(&loc.field->resources, resource, drop_amount);
            success = 1;
            break;
        case VEHICLE_LOCATION:
            int remaining_space = remaining_resource_space(&loc.vehicle->resources, resource);
            if (remaining_space >= drop_amount) {
                add_resource(&loc.vehicle->resources, resource, drop_amount);
            }
            else {
                add_resource(&loc.vehicle->resources, resource, remaining_space);
                field_state* field  = location_field(loc);
                if (field != NULL)
                    add_resource(&field->resources, resource, drop_amount - remaining_space);
            }
            success = 1;
            break;
    }

    ps->stack[ps->sp++] = success;
    return 0;
}

int builtin_take(player_state* ps) {
    int resource = ps->stack[--ps->sp];
    int take_amount = ps->stack[--ps->sp];

    int success = 0;
    location loc = ps->entity->location;

    int remaining_space = remaining_resource_space(&ps->resources, resource);

    if (remaining_space == 0) {
        ps->stack[ps->sp++] = INSTR_MISSING_SPACE;
        return 0;
    }

    if (remaining_space != -1 && take_amount > remaining_space)
        take_amount = remaining_space;

    switch (loc.type) {
        case FIELD_LOCATION: {
            int available_resource = peek_resource(&loc.field->resources, resource);
            if (available_resource != 0) {
                if (take_amount > available_resource)
                    take_amount = available_resource;
                spend_resource(&loc.field->resources, resource, take_amount);
                add_resource(&ps->resources, resource, take_amount);
                success = 1;
            }
            break;
        }
        case VEHICLE_LOCATION: {
            int available_resource = peek_resource(&loc.vehicle->resources, resource);
            if (available_resource != 0) {
                if (take_amount > available_resource)
                    take_amount = available_resource;
                spend_resource(&loc.vehicle->resources, resource, take_amount);
                add_resource(&ps->resources, resource, take_amount);
                success = 1;
            }
            break;
        }
    }

    ps->stack[ps->sp++] = success;
    return 0;
}

int builtin_mine_shaft(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    /*if(!spend_resource(&ps->resources, R_Wood, _gr->settings.mine_shaft.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    move_coord(&x, &y, d, 1);

    if (!in_bounds(x, y)) {
        ps->stack[ps->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    if (!connections(x,y, MOUNTAIN)) {
        ps->stack[ps->sp++] = INSTR_INVALID_TARGET;
        return 0;
    }

    field_state* field = fields.get(x,y);
    switch (field->type) {
        case EMPTY: {
            fields.build.mine_shaft(field);
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }
    }

    ps->stack[ps->sp++] = INSTR_ERROR;
    return 0;
}

int builtin_craft(player_state* ps) {
    int resource = ps->stack[--ps->sp];
    int success = 0;

    switch (resource) {
        case R_Ammo:
            if (spend_resource(&ps->resources, R_Metal, 1)) {
                success = 1;
                add_resource(&ps->resources, R_Ammo, _gr->settings.craft.ammo_per_metal);
            }
            break;
        case R_BearTrap:
            if (spend_resource(&ps->resources, R_Metal, 1)) {
                success = 1;
                add_resource(&ps->resources, R_BearTrap, _gr->settings.craft.beartraps_per_metal);
            }
            break;
    }

    ps->stack[ps->sp++] = success;
    return 0;
}

int builtin_count(player_state* ps) {
    int resource = ps->stack[--ps->sp];
    ps->stack[ps->sp++] = peek_resource(&ps->resources, resource);
    return 0;
}

int builtin_pass(player_state* ps) {
    ps->remaining_actions = 0;
    ps->remaining_steps = 0;
    ps->stack[ps->sp++] = 1;
    return 0;
}

int builtin_wait(player_state* ps) {
    ps->stack[ps->sp++] = 1;
    return 0;
}

int builtin_obliviate(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_Mana, _gr->settings.obliviate.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }
    
    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }
    
    int limit = _gr->settings.obliviate.range;
    while (limit--) { 
        move_coord(&x, &y, d, 1);
        if (!in_bounds(x,y)) break;

        field_state* field = fields.get(x,y);
        unsigned int props = fields.properties_of_field(field, ps);

        set_overlay(field, BULLET);
        set_color_overlay(field, FORE, MAGIC_PURPLE);
        print_board(); wait(0.02);

        if (props & PROP_OBSTRUCTION) {
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }
        else if ((props & PROP_PLAYER) && !((props & PROP_COVER) || (props & PROP_SHELTER))) {
            for(int i = 0; i < field->entities->count; i++) {
                entity_t* e = get_entity(field->entities, i);
                if (e->type == ENTITY_PLAYER) {
                    e->player->bp = 0;
                    e->player->sp = 0;
                    e->player->dp = 0;
                    break;
                }
            }
            ps->stack[ps->sp++] = INSTR_SUCCESS;
            return 1;
        }
    }
    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_blink(player_state* ps) {
    direction d = (direction)ps->stack[--ps->sp];

    if(!spend_resource(&ps->resources, R_Mana, _gr->settings.blink.cost)) {
        ps->stack[ps->sp++] = INSTR_MISSING_RESOURCE;
        return 0;
    }

    int x, y;
    if(!location_coords(ps->entity->location, &x, &y)) {
        ps->stack[ps->sp++] = INSTR_ERROR;
        return 0;
    }

    field_state* field = fields.get(x,y);
    field->symbol = PERSON;
    field->foreground_color = MAGIC_PURPLE;
    print_board(); wait(0.5); // why no work?

    // more generic name?
    ice_block_melt_event_args* args = malloc(sizeof(ice_block_melt_event_args));
    args->player_id = ps->entity->id;
    args->remaining = _gr->settings.blink.duration;
    args->x = x;
    args->y = y;

    add_event(
        _gs->events,
        MAGICAL_EVENT,
        events.blink_return, 
        args
    );

    move_entity_to_location(ps->entity, VOID);

    ps->stack[ps->sp++] = INSTR_SUCCESS;
    return 1;
}

int builtin_search(player_state* ps) {
    int resource = ps->stack[--ps->sp];

    location loc = ps->entity->location;
    int resource_count = 0;

    switch (loc.type) {
        case FIELD_LOCATION: {
            resource_count = peek_resource(&loc.field->resources, resource);
            break;
        }
        case VEHICLE_LOCATION: {
            resource_count = peek_resource(&loc.vehicle->resources, resource);
            break;
        }
    }

    ps->stack[ps->sp++] = resource_count;
    return 0;
}

#pragma endregion*/

#pragma region SYSCALLS

// int:(x,y,i,fg)
// TODO: switch to rgb
int syscall_set_color(exec_context* c) {
    int fg = c->stack[--c->sp]; 
    int i = c->stack[--c->sp];
    int y = c->stack[--c->sp];
    int x = c->stack[--c->sp];

    if (!in_bounds(x,y)) {
        c->stack[c->sp++] = 0;
        return 0;
    }

    location loc = field_location_from_coords(x,y);
    
    if (fg) {
        loc.field->foreground_color = i & 255;
        loc.field->overlays |= FOREGROUND_COLOR_OVERLAY;
    }
    else {
        loc.field->background_color = i & 255;
        loc.field->overlays |= BACKGROUND_COLOR_OVERLAY;
    }

    c->stack[c->sp++] = 1;
    return 0;
}

// int:(x,y,i)
// TODO: switch to UTF-8 (just setting an int directly on a field)
int syscall_set_symbol(exec_context* c) { 
    int i = c->stack[--c->sp];
    int y = c->stack[--c->sp];
    int x = c->stack[--c->sp];

    if (!in_bounds(x,y)) {
        c->stack[c->sp++] = 0;
        return 0;
    }

    location loc = field_location_from_coords(x,y);
    
    loc.field->symbol = i & 255;
    loc.field->overlays |= SYMBOL_OVERLAY;

    c->stack[c->sp++] = 1;
    return 0;
}

int syscall_render(exec_context* c) { 
    int ms = c->stack[--c->sp];

    print_board();
    wait(ms / 1000.0f);

    c->stack[c->sp++] = 1;
    return 0;
}

int syscall_kill_entity(exec_context* c) {
    int id = c->stack[--c->sp];

    entity_t* target = get_entity_from_id(_gs->entities, id);
    
    if (target == NULL) {
        c->stack[c->sp++] = 0;
        return 0;
    }

    target->active = 0;

    if (target->type == ENTITY_PLAYER)
        update_events(target, target->player->pre_death_events);

    if (target->active) {// Saved by pre_death event
        c->stack[c->sp++] = 1;
        return 0;
    }

    if (target->type == ENTITY_PLAYER)
        update_events(target, target->player->post_death_events);

    resource* target_resources = NULL;

    if (target->type == ENTITY_PLAYER) 
        target_resources = target->player->resources;
    else if (target->type == ENTITY_VEHICLE)
        target_resources = target->vehicle->resources;

    if (target_resources != NULL) {
        field_state* field = location_field(target->location);
        if (field != NULL) {
            field->symbol = COFFIN;
            field->foreground_color = WHITE;
            
            // drop resources (maybe on location instead?)
            // TODO: resource dropable tag?
            for(int r = 0; r < _gs->resource_count; r++)
                add_resource(field->resources, r, target_resources[r].amount);
        }
        
        zero_out_registry(target_resources);
    }

    move_entity_to_location(target, VOID);

    if (target->type == ENTITY_PLAYER) {
        char msg[100];
        // Reason could be an int from the stack, which is the index in a message array
        // Until strings become available...
        sprintf(msg, "%s (#%i) died: %s", target->player->name, target->id, "Unknown reason");
        print_to_feed(msg);
        _log(INFO, msg);
        if (target->player->team)
            target->player->team->members_alive--;
    }
}

int syscall_spend_actions(exec_context* c) {
    int a = c->stack[--c->sp];

    if (!use_resource(a, &c->actions)) {
        c->dp--;
        c->steps = 0;
        c->stack[c->sp++] = SYSCALL_SPEND_ACTIONS;
        c->stack[c->sp++] = 1;
        c->stack[c->sp++] = a;
    }
    
    c->stack[c->sp++] = 1;
    return 0;
}

int syscall_feed(exec_context* c) {
    int a = c->stack[--c->sp];

    char msg[100 + 1];

    switch (c->type) {
        case ENTITY_CONTEXT:
            switch (c->entity->type) {
                case ENTITY_PLAYER:
                    snprintf(msg, 100, "%s#%i: %i", c->entity->player->name, c->entity->id, a);
                    break;
                
                case ENTITY_VEHICLE:
                    break;
            }
            break;

        case EVENT_CONTEXT:
            snprintf(msg, 100, "Event: %i", a);
            break;
    }

    print_to_feed(msg);
    _log(INFO, msg);
    c->stack[c->sp++] = INSTR_SUCCESS;
    return 0;
}

// TODO: Consider if it is better to give the args_size as a syscall argument. That way the stack might be less likely to break??
int syscall_create_event(exec_context* c) {
    int template_index = c->stack[--c->sp];

    if (template_index < 0 || template_index >= _gs->event_template_count) {
        _log(WARN, "Event was not created, template index out of bounds, arguments mig be polluting the stack");
        c->stack[c->sp++] = -1;
        return 0;
    }

    event_template* template = &_gs->event_templates[template_index];

    int* args = malloc(sizeof(int) * template->args_size);
    memcpy(args, &c->stack[c->sp - (template->args_size)], sizeof(int) * template->args_size);

    if (template_index >= 0 && template_index < _gs->event_template_count) {
        c->stack[c->sp++] = create_indirect_event(template, args);
        return 0;
    }

    _log(WARN, "Event was not created, template index out of bounds");
    c->stack[c->sp++] = -1;
    return 0;
}

//int:(int player_id, int event_slot)
int syscall_register_player_event(exec_context* c) {
    int event_slot = c->stack[--c->sp];
    int player_id = c->stack[--c->sp];

    entity_t* entity = get_entity_from_id(_gs->entities, player_id);
    if (entity == NULL || entity->type != ENTITY_PLAYER) {
        c->stack[c->sp++] = INSTR_ERROR;
        return 0;
    }

    event* e = created_events[event_slot]; // Check if valid...
    created_events[event_slot] = NULL;

    e->context.type = ENTITY_EVENT_CONTEXT;
    e->context.entity = entity->id;

    // Players should have event lists related to their turns
    add_event(_gs->start_turn_events, e);

    c->stack[c->sp++] = 1;
    return 0;
};

int syscall_cancel_this_event(exec_context* c) {
    switch (c->type){
        case EVENT_CONTEXT:
            c->event->cancelled = 1;
            c->stack[c->sp++] = INSTR_SUCCESS;
            return 0;
    
        default:
            c->stack[c->sp++] = INSTR_ERROR;
            return 0;
    }
};

//int:(int entity, int x, int y)
int syscall_move_entity(exec_context* c) {
    int y = c->stack[--c->sp];
    int x = c->stack[--c->sp];
    int entity_id = c->stack[--c->sp];

    /*if (ps->entity->location.type == VEHICLE_LOCATION) {
        int result = get_vehicle_move_func(ps->entity->location.vehicle->type)(ps->entity->location.vehicle, ps, d);
        ps->stack[ps->sp++] = result;
        return result > 0;
    }*/

    entity_t* entity = get_entity_from_id(_gs->entities, entity_id);
    if (entity == NULL) {
        c->stack[c->sp++] = INSTR_ERROR;
        return 0;
    }

    int current_x, current_y;
    if(!location_coords(c->entity->location, &current_x, &current_y)) {
        c->stack[c->sp++] = INSTR_ERROR;
        return 0;
    }

    if(!in_bounds(x,y)) {
        c->stack[c->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0; 
    }

    move_entity_to_location(entity, field_location_from_coords(x,y));

    c->stack[c->sp++] = INSTR_SUCCESS;
    return 1;
}

int syscall_load_arguments(exec_context* c) {
    
    switch (c->type) {
        case EVENT_CONTEXT:
            if (c->event->args == NULL)
                memset(c->stack + c->sp, 0, sizeof(int) * c->event->template->args_size);
            else
                memcpy(c->stack + c->sp, c->event->args, sizeof(int) * c->event->template->args_size); // TODO: Stack overflow check, different stack sizes between players and events...
            c->sp += c->event->template->args_size;
            break;
    
        default:
            break;
    }

    return 0;
}

// Maybe move to another file
// Just return the actual location struct?
void get_location_from_context(exec_context* c, int* x, int* y) {
    *x = -1;
    *y = -1;
    switch (c->type) {
        case EVENT_CONTEXT:
            switch (c->event->context.type) {
                case ENTITY_EVENT_CONTEXT:
                    entity_t* entity = get_entity_from_id(_gs->entities, c->event->context.entity);
                    if (entity == NULL) break;
                    location_coords(entity->location, x, y);
                    break;
            
                case FIELD_EVENT_CONTEXT:
                    *x = c->event->context.field.x;
                    *y = c->event->context.field.y;
                    break;
            }
            break;

        case ENTITY_CONTEXT:
            location_coords(c->entity->location, x, y);
            break;

        case FIELD_PROPERTY_CONTEXT:
            *x = c->field_prop_related.x;
            *y = c->field_prop_related.y;
            break;
    }    
}

int get_entity_id_from_context(exec_context* c) {
    switch (c->type) {
        case EVENT_CONTEXT:
            switch (c->event->context.type) {
                case ENTITY_EVENT_CONTEXT:
                    entity_t* entity = get_entity_from_id(_gs->entities, c->event->context.entity);
                    if (entity == NULL) return -1;
                    return entity->id;
            
                case FIELD_EVENT_CONTEXT:
                    return -1;
            }
            return -1;

        case ENTITY_CONTEXT:
            return c->entity->id;

        case FIELD_PROPERTY_CONTEXT:
            return c->field_prop_related.entity->id;
    }    
}

int syscall_get_x(exec_context* c) {
    int x,y;
    get_location_from_context(c, &x, &y);
    c->stack[c->sp++] = x;
    return 0;
}

int syscall_get_y(exec_context* c) {
    int x,y;
    get_location_from_context(c, &x, &y);
    c->stack[c->sp++] = y;
    return 0;
}

int syscall_get_id(exec_context* c) {
    c->stack[c->sp++] = get_entity_id_from_context(c);
    return 0;
}

int syscall_field_get_first_vehicle(exec_context* c) {
    int y = c->stack[--c->sp];
    int x = c->stack[--c->sp];

    field_state* field = fields.get(x,y);
    if (field == NULL) {
        c->stack[c->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    for(int i = 0; i < field->entities->count; i++) {
        entity_t* entity = array_list.get(field->entities,i);
        if (entity->type == ENTITY_VEHICLE) {
            c->stack[c->sp++] = entity->id;
            return 0;
        }
    }

    c->stack[c->sp++] = INSTR_ERROR;
    return 0;
}


int syscall_field_has_enemy(exec_context* c) {
    int y = c->stack[--c->sp];
    int x = c->stack[--c->sp];
    int id = c->stack[--c->sp];

    field_state* field = fields.get(x,y);
    if (field == NULL) {
        c->stack[c->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    entity_t* entity = get_entity_from_id(_gs->entities, id);

    if (entity != NULL)
    for(int i = 0; i < field->entities->count; i++) {
        entity_t* ent = array_list.get(field->entities,i);
        if (entity->type == ENTITY_PLAYER && ent->type == ENTITY_PLAYER && ent->player->team != NULL && ent->player->team != entity->player->team) {
            c->stack[c->sp++] = INSTR_SUCCESS;
            return 0;
        }
    }

    c->stack[c->sp++] = INSTR_ERROR;
    return 0;
}

int syscall_field_has_ally(exec_context* c) {
    int y = c->stack[--c->sp];
    int x = c->stack[--c->sp];
    int id = c->stack[--c->sp];

    field_state* field = fields.get(x,y);
    if (field == NULL) {
        c->stack[c->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    entity_t* entity = get_entity_from_id(_gs->entities, id);

    if (entity != NULL)
    for(int i = 0; i < field->entities->count; i++) {
        entity_t* ent = array_list.get(field->entities,i);
        if (entity->type == ENTITY_PLAYER && ent->type == ENTITY_PLAYER && ent->player->team != NULL && ent->player->team == entity->player->team) {
            c->stack[c->sp++] = INSTR_SUCCESS;
            return 0;
        }
    }

    c->stack[c->sp++] = INSTR_ERROR;
    return 0;
}

int syscall_field_properties(exec_context* c) {
    int y = c->stack[--c->sp];
    int x = c->stack[--c->sp];
    int id = c->stack[--c->sp];

    // Might be to large an assumption, that this get a player...
    entity_t* player = get_entity_from_id(_gs->entities, id);
    if (player == NULL) {
        c->stack[c->sp++] = 0;
        return 0;
    }

    field_state* field = fields.get(x,y);
    if (field == NULL) {
        c->stack[c->sp++] = 0;
        return 0;
    }

    c->stack[c->sp++] = fields.properties_of_field(field, player->player);
    _log(DEBUG, ">>> %i", c->stack[c->sp-1]);
    return 0;
}

int syscall_place_tile(exec_context* c) {
    int y = c->stack[--c->sp];
    int x = c->stack[--c->sp];
    int id = c->stack[--c->sp];

    field_state* field = fields.get(x,y);
    if (field == NULL) {
        c->stack[c->sp++] = INSTR_OUT_OF_BOUNDS;
        return 0;
    }

    if (id < 0 || id >= _gs->tile_template_count) {
        c->stack[c->sp++] = INSTR_ERROR;
        return 0;
    }

    push_tile(field->tiles, create_tile(&_gs->tile_templates[id]));
    c->stack[c->sp++] = INSTR_SUCCESS;
    return 1;
}

#pragma endregion


int handle_builtin_function(exec_context* c, builtin_func func_addr) {
    switch (func_addr) {
        /*case BUILTIN_SHOOT: return builtin_shoot(ps);
        case BUILTIN_LOOK: return builtin_look(ps);
        case BUILTIN_SCAN: return builtin_scan(ps);
        case BUILTIN_MINE: return builtin_mine(ps);
        case BUILTIN_MOVE: return builtin_move(ps);
        case BUILTIN_CHOP: return builtin_chop(ps);
        case BUILTIN_TRENCH: return builtin_trench(ps);
        case BUILTIN_FORTIFY: return builtin_fortify(ps);
        case BUILTIN_BOMB: return builtin_bomb(ps);
        case BUILTIN_WRITE: return builtin_write(ps);
        case BUILTIN_READ: return builtin_read(ps);
        case BUILTIN_PROJECTION: return builtin_projection(ps);
        case BUILTIN_FREEZE: return builtin_freeze(ps);
        case BUILTIN_FIREBALL: return builtin_fireball(ps);
        case BUILTIN_MEDITATE: return builtin_meditate(ps);
        case BUILTIN_DISPEL: return builtin_dispel(ps);
        case BUILTIN_DISARM: return builtin_disarm(ps);
        case BUILTIN_MANA_DRAIN: return builtin_mana_drain(ps);
        case BUILTIN_PAGER_SET: return builtin_pager_set(ps);
        case BUILTIN_PAGER_READ: return builtin_pager_read(ps);
        case BUILTIN_PAGER_WRITE: return builtin_pager_write(ps);
        case BUILTIN_WALL: return builtin_wall(ps);
        case BUILTIN_PLANT_TREE: return builtin_plant_tree(ps);
        case BUILTIN_BRIDGE: return builtin_bridge(ps);
        case BUILTIN_COLLECT: return builtin_collect(ps);
        case BUILTIN_SAY: return builtin_say(ps);
        case BUILTIN_MOUNT: return builtin_mount(ps);
        case BUILTIN_DISMOUNT: return builtin_dismount(ps);
        case BUILTIN_BOAT: return builtin_boat(ps);
        case BUILTIN_BEAR_TRAP: return builtin_bear_trap(ps);
        case BUILTIN_THROW_CLAY: return builtin_throw_clay(ps);
        case BUILTIN_CLAY_GOLEM: return builtin_clay_golem(ps);
        case BUILTIN_DROP: return builtin_drop(ps);
        case BUILTIN_TAKE: return builtin_take(ps);
        case BUILTIN_MINE_SHAFT: return builtin_mine_shaft(ps);
        case BUILTIN_CRAFT: return builtin_craft(ps);
        case BUILTIN_COUNT: return builtin_count(ps);
        case BUILTIN_PASS: return builtin_pass(ps);
        case BUILTIN_WAIT: return builtin_wait(ps);
        case BUILTIN_OBLIVIATE: return builtin_obliviate(ps);
        case BUILTIN_BLINK: return builtin_blink(ps);
        case BUILTIN_SEARCH: return builtin_search(ps);*/

        case SYSCALL_SET_COLOR: return syscall_set_color(c);
        case SYSCALL_SET_SYMBOL: return syscall_set_symbol(c);
        case SYSCALL_RENDER: return syscall_render(c);
        case SYSCALL_KILL_ENTITY: return syscall_kill_entity(c);
        case SYSCALL_FEED: return syscall_feed(c);
        case SYSCALL_REGISTER_PLAYER_EVENT: return syscall_register_player_event(c);
        case SYSCALL_CANCEL_THIS_EVENT: return syscall_cancel_this_event(c);
        case SYSCALL_MOVE_ENTITY: return syscall_move_entity(c);
        case SYSCALL_LOAD_ARGUMENTS: return syscall_load_arguments(c);
        case SYSCALL_CREATE_EVENT: return syscall_create_event(c);
        case SYSCALL_GET_X: return syscall_get_x(c);
        case SYSCALL_GET_Y: return syscall_get_y(c);
        case SYSCALL_FIELD_GET_FIRST_VEHICLE: return syscall_field_get_first_vehicle(c);
        case SYSCALL_FIELD_HAS_ALLY: return syscall_field_has_ally(c);
        case SYSCALL_FIELD_HAS_ENEMY: return syscall_field_has_enemy(c);
        case SYSCALL_FIELD_PROPERTIES: return syscall_field_properties(c);
        case SYSCALL_GET_ID: return syscall_get_id(c);
        case SYSCALL_PLACE_TILE: return syscall_place_tile(c);
    }
}

int is_action(builtin_func func_addr) {
    switch (func_addr) {
        case BUILTIN_SHOOT:
        case BUILTIN_MINE:
        case BUILTIN_MOVE:
        case BUILTIN_CHOP:
        case BUILTIN_TRENCH:
        case BUILTIN_FORTIFY:
        case BUILTIN_BOMB:
        case BUILTIN_PROJECTION:
        case BUILTIN_FREEZE:
        case BUILTIN_FIREBALL:
        case BUILTIN_MEDITATE:
        case BUILTIN_DISPEL:
        case BUILTIN_DISARM:
        case BUILTIN_MANA_DRAIN:
        case BUILTIN_WALL:
        case BUILTIN_PLANT_TREE:
        case BUILTIN_BRIDGE:
        case BUILTIN_COLLECT:
        case BUILTIN_MOUNT:
        case BUILTIN_DISMOUNT:
        case BUILTIN_BOAT:
        case BUILTIN_BEAR_TRAP:
        case BUILTIN_THROW_CLAY:
        case BUILTIN_CLAY_GOLEM:
        case BUILTIN_MINE_SHAFT:
        case BUILTIN_CRAFT:
        case BUILTIN_WAIT:
        case BUILTIN_OBLIVIATE:
        case BUILTIN_BLINK:
            return 1;
        default: 
            return 0;
    }
}