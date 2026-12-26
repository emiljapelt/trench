#include "fields.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "game_state.h"
#include "damage.h"
#include "tile.h"
#include "log.h"
#include "execute.h"


field_state* get_field(const int x, const int y) {
    return _gs->map + ((y * _gs->map_width) + x);
}

void set_field(const int x, const int y, field_state* f) {
    _gs->map[(y * _gs->map_width) + x] = *f;
}


/*void build_trench(field_state* field) {
    field_data* data = malloc(sizeof(field_data));
    data->trench.fortified = 0;

    field->type = TRENCH;
    field->data = data;
}

void build_wall(field_state* field) {
    field_data* data = malloc(sizeof(field_data));
    data->wall.fortified = 0;

    field->type = WALL;
    field->data = data;
}

void build_tree(field_state* field) {
    field->type = TREE;
}

void build_clay_pit(field_state* field) {
    field_data* data = malloc(sizeof(field_data));
    data->clay_pit.amount = 0;

    field->type = CLAY;
    field->data = data;

    add_event(field->exit_events, FIELD_EVENT, events.clay_spread, NULL);
}

void build_ocean(field_state* field) {
    field->type = OCEAN;

    add_event(field->enter_events, FIELD_EVENT, events.ocean_drowning, NULL);
}

void build_mine_shaft(field_state* field) {
    field_data* data = malloc(sizeof(field_data));
    data->mine_shaft.fortified = 0;

    field->type = MINE_SHAFT;
    field->data = data;
}*/


int has_player(field_state* field) {
    entity_list_t* list = field->entities;
    for(int i = 0; i < list->count; i++)
        if (get_entity(list, i)->type == ENTITY_PLAYER) 
            return 1;
    return 0;
}

int has_enemy(field_state* field, player_state* player) {
    entity_list_t* list = field->entities;
    for(int i = 0; i < list->count; i++) {
        entity_t* ent = get_entity(list,i);
        if (ent->type == ENTITY_PLAYER && ent->player->team != NULL && ent->player->team != player->team)
            return 1;
    }
    return 0;
}

int has_ally(field_state* field, player_state* player) {
    entity_list_t* list = field->entities;
    for(int i = 0; i < list->count; i++) {
        entity_t* ent = get_entity(list,i);
        if (ent->type == ENTITY_PLAYER && ent->player->team != NULL && ent->player->team == player->team)
            return 1;
    }
    return 0;
}

int has_vehicle(field_state* field) {
    entity_list_t* list = field->entities;
    for(int i = 0; i < list->count; i++)
        if (get_entity(list, i)->type == ENTITY_VEHICLE) return 1;
    return 0;
}

int has_trap(field_state* field) {
    return field->enter_events->count + field->exit_events->count;
}

/*unsigned int scan_field(field_type type, field_data* data) {
    unsigned int result = 0;
    switch (type) {
        case TRENCH:
            result = PROP_IS_TRENCH | PROP_COVER;
            break;
        case WALL:
            result = PROP_IS_WALL | PROP_OBSTRUCTION | PROP_FLAMMABLE;
            break;
        case TREE:
            result = PROP_IS_TREE | PROP_OBSTRUCTION | PROP_FLAMMABLE;
            break;
        case CLAY:
            result = PROP_IS_CLAY;
            break;
        case OCEAN:
            result = PROP_IS_OCEAN;
            break;
        case BRIDGE:
            result = PROP_IS_BRIDGE;
            break;
        case ICE_BLOCK: {
            result = PROP_IS_ICE_BLOCK | PROP_OBSTRUCTION | scan_field(data->ice_block.inner_type, data->ice_block.inner);
            break;
        }
        case MINE_SHAFT: 
            result = PROP_IS_MINE_SHAFT | PROP_COVER;
            break;
        case MOUNTAIN:
            result = PROP_IS_MOUNTAIN | PROP_OBSTRUCTION;
            break;
        case EMPTY:
        default:
            result = PROP_IS_EMPTY;
            break;
    }
    return result;
}*/

int* field_properties_stack;
exec_context field_properties_exec_context;

unsigned int properties_of_field(field_state* field, player_state* player) {
    int x, y;
    location_coords(field_location_from_field(field), &x, &y);

    unsigned int result = get_tile_properties(field->tiles);

    _log(DEBUG, ">> %i", result);

    for(int i = 0; i < _gs->computed_field_property_count; i++) {
        
        memset(field_properties_stack, 0, sizeof(int) * 100); // stack size control
        field_properties_exec_context = (exec_context) {
            .bp = 0,
            .dp = 0,
            .sp = 0,
            .stack = field_properties_stack,
            .actions = -1,
            .steps = -1,
            .field_prop_related = {
                .entity = player->entity,
                .x = x,
                .y = y,
            },
            .type = FIELD_PROPERTY_CONTEXT,
            .program = _gs->computed_field_properties[i].program.directive,
            .program_len = _gs->computed_field_properties[i].program.dir_len,
        };

        exec(&field_properties_exec_context);

        if (field_properties_stack[0] > 0)
            result |= _gs->computed_field_properties[i].value;
    }

    /*if (has_player(field)) result |= PROP_PLAYER;
    if (has_enemy(field, player)) result |= PROP_IS_ENEMY;
    if (has_ally(field, player)) result |= PROP_IS_ALLY;
    if (has_trap(field)) result |= PROP_TRAPPED;
    if (has_vehicle(field)) result |= PROP_IS_VEHICLE;*/
    return result;
}

void destroy_field(field_state* field, char* death_msg) {
    //remove_events_of_kind(field->enter_events, FIELD_EVENT);
    //remove_events_of_kind(field->exit_events, FIELD_EVENT);

    while(field->tiles->count > 0) {
        tile* t = pop_tile(field->tiles);
        // clear tile events!
        int stop = t->template->hardend; // TODO: Consider if these predefined properties are a good idea
        free(t);
        if (stop) break;
    }

    /*switch (field->type) {
        case OCEAN:
        case MOUNTAIN:
            break;
        case TREE: {
            field->type = EMPTY;
            break;
        }
        case BRIDGE: {
            build_ocean(field);
            break;
        }
        case WALL: {
            if (field->data->wall.fortified) {
                field->data->wall.fortified = 0;
                return;
            }
            field->type = EMPTY;
            free(field->data);
            break;
        }
        case TRENCH:{
            if (field->data->trench.fortified) {
                field->data->trench.fortified = 0;
                return;
            }
            field->type = EMPTY;
            free(field->data);
            break;
        }
        case MINE_SHAFT:{
            if (field->data->mine_shaft.fortified) {
                field->data->mine_shaft.fortified = 0;
                return;
            }
            field->type = EMPTY;
            free(field->data);
            break;
        }
        case CLAY:
        case ICE_BLOCK: {
            field->type = EMPTY;
            free(field->data);
            break;
        }
    }*/
    for(int i = 0; i < field->entities->count; i++) {
        entity_t* entity = get_entity(field->entities, i);
        // What about vehicles?
        if (entity->type == ENTITY_PLAYER)
            kill_player(entity->player, death_msg);
    }
}

/*void remove_field(field_state* field) {
    remove_events_of_kind(field->enter_events, FIELD_EVENT);
    remove_events_of_kind(field->exit_events, FIELD_EVENT);

    switch (field->type) {
        case OCEAN:
        case MOUNTAIN:
        case TREE: {
            field->type = EMPTY;
            break;
        }
        case BRIDGE: {
            build_ocean(field);
            break;
        }
        case CLAY:
        case WALL:
        case MINE_SHAFT:
        case TRENCH: {
            field->type = EMPTY;
            free(field->data);
            break;
        }
        case ICE_BLOCK: {
            field_data* old_data = field->data;
            field->data = old_data->ice_block.inner;
            field->type = old_data->ice_block.inner_type;
            free(old_data);
            break;
        }
    }
}*/

void damage_field(field_state* field, damage_t d_type, player_state* player, char* death_msg) {
    unsigned int props = properties_of_field(field, player);

    if (peek_tile(field->tiles)->template->weaknesses & d_type)
        destroy_field(field, death_msg);

    /*if ((props & PROP_FLAMMABLE) && IS_DAMAGE_TYPE(FIRE_DMG, d_type))
        destroy_field(field, death_msg);
    else if ((props & PROP_MELTABLE) && IS_DAMAGE_TYPE(FIRE_DMG, d_type))
        remove_field(field);*/
}

/*int fortify_field(field_state* field) {
    switch (field->type) {
        case TRENCH: {
            field->data->trench.fortified = 1;
            return 1;
        }
        case WALL: {
            field->data->wall.fortified = 1;
            return 1;
        }
        case MINE_SHAFT: {
            field->data->wall.fortified = 1;
            return 1;
        }
        default: return 0;
    }
}*/


// ** VISUALS

static inline char line_connects(int x, int y, int props) {
    return in_bounds(x,y) && (get_tile_properties(fields.get(x,y)->tiles) & props);
}

int connections(int x, int y, int props) {
    _log(DEBUG, "%i vs N:%i, S:%i, E:%i, W:%i", props, get_tile_properties(fields.get(x,y-1)->tiles), get_tile_properties(fields.get(x,y+1)->tiles), get_tile_properties(fields.get(x+1,y)->tiles), get_tile_properties(fields.get(x-1,y)->tiles));
    return 
        (line_connects(x,y-1,props) << 3) | // N
        (line_connects(x+1,y,props) << 2) | // E
        (line_connects(x,y+1,props) << 1) | // S
        line_connects(x-1,y,props);         // W 
}

/*field_visual get_field_data_visual(const int x, const int y, const field_type type, const field_data* data) {
    field_visual result = {
        .background_color = color_lookup[BLACK],
        .foreground_color = color_lookup[DARK_GREY],
        .mod = 0,
        .symbol = symbol_lookup[MIDDOT]
    };

    switch (type) {
        case TRENCH: {
            int char_idx = connections(x,y,TRENCH);
            result.symbol = (data->trench.fortified) 
                ? symbol_lookup[fortified_connector_lookup[char_idx]] 
                : symbol_lookup[connector_lookup[char_idx]];
            result.foreground_color = color_lookup[WHITE];
            break;
        }
        case ICE_BLOCK: {
            result.background_color = color_lookup[ICE_BLUE];
            result.foreground_color = color_lookup[WHITE];
            result.symbol = (data->ice_block.inner_type == EMPTY) 
                ? " " 
                : get_field_data_visual(x, y, data->ice_block.inner_type, data->ice_block.inner).symbol;
            break;
        }
        case TREE: {
            result.foreground_color = color_lookup[GREEN];
            result.symbol = symbol_lookup[TREE_VISUAL];
            result.mod = BOLD;
            break;
        }
        case WALL: {
            int char_idx = connections(x,y,WALL);
            result.foreground_color = color_lookup[WOOD_BROWN];
            result.symbol = (data->wall.fortified) 
                ? symbol_lookup[fortified_connector_lookup[char_idx]]
                : symbol_lookup[connector_lookup[char_idx]];
            break;
        }
        case BRIDGE: {
            int char_idx = ~connections(x,y,OCEAN);
            result.symbol = symbol_lookup[fortified_connector_lookup[char_idx]];
            result.foreground_color = color_lookup[WOOD_BROWN];
            result.background_color = color_lookup[BLUE];
            break;
        }
        case OCEAN: {
            result.foreground_color = color_lookup[ICE_BLUE];
            result.background_color = color_lookup[BLUE];
            result.symbol = "~";
            break;
        }
        case MINE_SHAFT: {
            result.foreground_color = color_lookup[LIGHT_GREY];
            result.background_color = color_lookup[BLACK];
            result.symbol = symbol_lookup[MINE_SHAFT_VISUAL];
            if (data->mine_shaft.fortified)
                result.mod = BOLD;
            break;
        }
        case MOUNTAIN: {
            result.foreground_color = color_lookup[LIGHT_GREY];
            result.background_color = color_lookup[BLACK];
            result.symbol = symbol_lookup[MOUNTAIN_VISUAL];
            result.mod = BOLD;
            break;
        }
        case CLAY: {
            result.background_color = color_lookup[CLAY_BROWN];
            result.foreground_color = color_lookup[WOOD_BROWN];
            result.mod = BOLD;
            switch (data->clay_pit.amount) {
                case 0:
                    result.symbol = " ";
                    break;
                case 1:
                    result.symbol = symbol_lookup[SINGLE_DOT];
                    break;
                case 2:
                    result.symbol = symbol_lookup[DOUBLE_DOT];
                    break;
                case 3:
                    result.symbol = symbol_lookup[TRIPLE_DOT];
                    break;
                case 4:
                    result.symbol = symbol_lookup[QUAD_DOT];
                    break;
                case 5:
                    result.symbol = symbol_lookup[PENTA_DOT];
                    break;
                default:
                    result.symbol = symbol_lookup[ASTERIX];
                    break;
            }
            break;
        }
        case EMPTY: {
            //field_state* field = fields.get(x,y);
            //if (field->entities->count > 0) {
            //    entity_t* e = peek_entity(field->entities);
            //    switch (e->type) {
            //        case ENTITY_PLAYER:
            //            result.symbol = PERSON;
            //            result.foreground_color = e->player->team ? e->player->team->color : color_predefs.white;
            //            break;
            //        case ENTITY_VEHICLE:
            //            switch (e->vehicle->type) {
            //                case VEHICLE_BOAT:
            //                    result.foreground_color = color_predefs.white;
            //                    result.symbol = BOAT_VISUAL;
            //                    break;
            //            }
            //            break;
            //    }
            //}
            break;
        }
    }

    field_state* field = fields.get(x,y);
    if (field->entities->count > 0) {
        entity_t* e = peek_entity(field->entities);
        switch (e->type) {
            case ENTITY_PLAYER:
                result.symbol = symbol_lookup[PERSON];
                result.foreground_color = e->player->team ? *e->player->team->color : color_lookup[WHITE];
                result.mod = 0;
                break;
            case ENTITY_VEHICLE:
                switch (e->vehicle->type) {
                    case VEHICLE_BOAT:
                        result.foreground_color = color_lookup[WHITE];
                        result.symbol = symbol_lookup[BOAT_VISUAL];
                        result.mod = 0;
                        break;
                }
                break;
        }
    }
    return result;
}*/

field_visual get_field_visual(const int x, const int y, field_state* field) {

    field_visual result = {
        .background_color = field->overlays & BACKGROUND_COLOR_OVERLAY 
            ? color_lookup[field->background_color]
            : get_tile_bg(field->tiles),
        .foreground_color = field->overlays & FOREGROUND_COLOR_OVERLAY
            ? color_lookup[field->foreground_color]
            : get_tile_fg(field->tiles),
        .mod = field->overlays & MOD_OVERLAY
            ? result.mod = field->mod
            : get_tile_mod(field->tiles),
        .symbol = symbol_lookup[MIDDOT] // TODO remove symbol_lookup
    };

    if (field->overlays & SYMBOL_OVERLAY) 
        result.symbol = symbol_lookup[field->symbol];
    else if (field->entities->count > 0) {
        entity_t* e = peek_entity(field->entities);
        switch (e->type) {
            case ENTITY_PLAYER:
                result.symbol = symbol_lookup[PERSON]; // TODO remove symbol_lookup
                result.foreground_color = e->player->team ? *e->player->team->color : color_lookup[WHITE];
                result.mod = 0;
                break;
            case ENTITY_VEHICLE:
                switch (e->vehicle->type) {
                    case VEHICLE_BOAT:
                        result.foreground_color = color_lookup[WHITE]; // TODO remove color_lookup
                        result.symbol = symbol_lookup[BOAT_VISUAL]; // TODO remove symbol_lookup
                        result.mod = 0;
                        break;
                }
                break;
        }
    }
    else if (field->tiles->count > 0) {
        symbol s = get_tile_symbol(field->tiles);
        switch (s.type) {
            case SYMBOL:
                result.symbol = s.symbol;
                break;
            
            case CONNECTOR:
                const int* connector = result.mod == BOLD
                    ? heavy_connector_lookup
                    : connector_lookup;
                result.symbol = symbol_lookup[connector[connections(x, y, s.connector)]]; // TODO replace symbol_lookup
                break;
        }
    }

    // clear overlays
    field->overlays = 0;

    return result; 
}

const fields_namespace fields = {
    .get = &get_field,
    .set = &set_field,
    .properties_of_field = &properties_of_field,
    .destroy_field = &destroy_field,
    .damage_field = &damage_field,
    //.remove_field = &remove_field,
    //.fortify_field = &fortify_field,
    /*.build = {
        .trench = &build_trench,
        .wall = &build_wall,
        .tree = &build_tree,
        .clay_pit = &build_clay_pit,
        .ocean = &build_ocean,
        .mine_shaft= &build_mine_shaft,
    },*/
};