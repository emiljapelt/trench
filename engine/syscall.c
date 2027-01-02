#include "syscall.h"

#include "util.h"
#include "log.h"
#include "game_state.h"
#include "fields.h"
#include "resource_registry.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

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
        return 0;
    }
    
    c->stack[c->sp++] = 1;
    return 0;
}

int syscall_feed(exec_context* c) {
    int a = c->stack[--c->sp];

    char msg[100 + 1];

    switch (c->type) {
        case NO_CONTEXT:
            snprintf(msg, 100, "_: %i", a);
            break;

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

        case FIELD_PROPERTY_CONTEXT:
            snprintf(msg, 100, "FieldProp: %i", a);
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
        case NO_CONTEXT:
            break;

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
        case NO_CONTEXT:
            return -1;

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

int syscall_get_round(exec_context* c) {
    c->stack[c->sp++] = _gs->round;
    return 0;
}

int syscall_get_actions(exec_context* c) {
    c->stack[c->sp++] = c->actions;
    return 0;
}

#pragma endregion


int handle_syscall(exec_context* c, syscall_id syscall) {
    switch (syscall) {
        case SYSCALL_SET_COLOR: return syscall_set_color(c);
        case SYSCALL_SET_SYMBOL: return syscall_set_symbol(c);
        case SYSCALL_RENDER: return syscall_render(c);
        case SYSCALL_KILL_ENTITY: return syscall_kill_entity(c);
        case SYSCALL_SPEND_ACTIONS: return syscall_spend_actions(c);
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
        case SYSCALL_ROUND: return syscall_get_round(c);
        case SYSCALL_ACTIONS: return syscall_get_actions(c);
    }
}