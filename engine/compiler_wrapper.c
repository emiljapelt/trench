#include <string.h>
#include <time.h>
#include <stdlib.h>
#include <stdio.h>

#include <caml/mlvalues.h>
#include <caml/callback.h>
#include <caml/alloc.h>

#include "compiler_wrapper.h"

#include "util.h"
#include "game_state.h"
#include "visual.h"
#include "resource_registry.h"
#include "fields.h"
#include "log.h"

void create_map(game_state* gs, char* map_data, const int x, const int y) {
    int size = sizeof(field_state)*x*y;
    field_state* map = malloc(size);

    for (int _x = 0; _x < x; _x++) 
    for (int _y = 0; _y < y; _y++) {
        map[(_y * x) + _x] = (field_state) {
            .overlays = 0,
            .tiles = array_list.create(5),
            .player_data = 0,
            .entities = array_list.create(10),
            .enter_events = array_list.create(5),
            .exit_events = array_list.create(5),
            .resources = malloc(sizeof(resource) * gs->resource_count),
        };

        for(int r = 0; r < gs->resource_count; r++)
            set_resource_entry(map[(_y * x) + _x].resources, r, 0, -1);

        if (map_data) {
            char c = map_data[(_y * x) + _x];
            int i = 0;
            while (i < gs->tile_template_count) {
                if (gs->tile_templates[i].trm == map_data[(_y * x) + _x]) {
                    push_tile(map[(_y * x) + _x].tiles, create_tile(gs->tile_templates + i));
                    break;
                }
                i++;
            }
        }
    }

    gs->map = map;
    gs->map_width = x;
    gs->map_height = y;
}

directive_info load_directive_to_struct(value comp, int stack_size) {

    int dir_len = Int_val(Field(comp, 0));
    //int dir_len = Int_val(Field(comp, 0));
    int* stack = malloc(sizeof(int) * stack_size);
    int* dir = malloc(sizeof(int) * dir_len);

    for(int i = 0; i < dir_len; i++) {

        dir[i] = Int_val(Field(comp, i+1));;
        //fprintf(stderr, "%i ", dir[i]);
    }

    return (directive_info) {
        .stack = stack,
        .directive = dir,
        .dir_len = dir_len
    };
}

int compile_player(const player_state* player, const char* path, int stack_size, directive_info* result) {
    static const value* compile_player_closure = NULL;
    if(compile_player_closure == NULL) compile_player_closure = caml_named_value("compile_player_file");
    value callback_result = caml_callback2(*compile_player_closure, caml_copy_string(path), caml_copy_string(player->team->team_name));
    
    switch (Tag_val(callback_result)) {
        case 0: { // Ok
            value comp = Field(callback_result, 0);
            *result = load_directive_to_struct(comp, stack_size);
            return 1; 
        }
        case 1: { // Error
            printf("%s", String_val(Field(callback_result, 0)));
            return 0;
        }
    }
}

int streq(const char* a, const char* b) {
    return strcmp(a,b) == 0;
}

void ignore(int value, char* setting) {
    _log(WARN, "'%i' does not make sense for setting '%s', ignoring it", value, setting);
}

void load_settings_struct(game_rules* gr, int settings_count, value settings) {
    
    // defaults
    gr->program_size_limit = 0;
    gr->stack_size = 1000;
    gr->settings = (game_settings) {
        .fireball = { .range = 5, .cost = 10, },
        .shoot  = { .range = 6, .cost = 1 },
        .bomb = { .range = 4 },
        .meditate = { .amount = 20 },
        .dispel = { .cost = 5 },
        .mana_drain = { .cost = 20 },
        .wall = { .cost = 10 },
        .plant_tree = { .delay = 3 },
        .bridge = { .cost = 20 },
        .chop = { .sapling_chance = 30, .wood_gain = 10, },
        .fortify = { .cost = 5, .range = 1, },
        .projection = { .cost = 50, .upkeep = 10 },
        .freeze = { .cost = 25, .duration = 2, .range = 5, .refreeze = 0, },
        .look = { .range = -1, },
        .scan = { .range = -1, },
        .boat = { .cost = 30, .capacity = 4, .wood_cap = 50, .clay_cap = 50, .ammo_cap = 100, .sapling_cap = 20, .beartrap_cap = 20, .explosive_cap = 10, .metal_cap = 10 },
        .throw_clay = { .range = 3, .cost = 1, },
        .clay_pit = { .spread_limit = 1, .contain_limit = 100, .collect_max = 5, },
        .clay_golem = { .cost = 5, },
        .mine_shaft = { .cost = 10, },
        .craft = { .ammo_per_metal = 3, .beartraps_per_metal = 1, },
        .trench = { .cost = 0, .range = 1, },
        .collect = { .range = 1, },
        .obliviate = { .cost = 20, .range = 2, },
        .blink = { .cost = 10, .duration = 2, },
        .mine = { .cost = 1, },
    };

    for(int i = 0; i < settings_count; i++) {
        //value setting = Field(settings, i);
        const char* key = String_val(Field(Field(settings, i), 0));
        int val = Int_val(Field(Field(settings, i), 1));

        if (streq(key, "fireball.range")) gr->settings.fireball.range = val;
        else if (streq(key, "fireball.cost")) gr->settings.fireball.cost = val;
        else if (streq(key, "shoot.range")) gr->settings.shoot.range = val;
        else if (streq(key, "shoot.cost")) gr->settings.shoot.cost = val;
        else if (streq(key, "bomb.range")) gr->settings.bomb.range = val;
        else if (streq(key, "bomb.cost")) gr->settings.bomb.cost = val;
        else if (streq(key, "meditate.amount")) gr->settings.meditate.amount = val;
        else if (streq(key, "dispel.cost")) gr->settings.dispel.cost = val;
        else if (streq(key, "mana_drain.cost")) gr->settings.mana_drain.cost = val;
        else if (streq(key, "wall.cost")) gr->settings.wall.cost = val;
        else if (streq(key, "plant_tree.delay")) gr->settings.plant_tree.delay = val;
        else if (streq(key, "bridge.cost")) gr->settings.bridge.cost = val;
        else if (streq(key, "chop.sapling_chance")) gr->settings.chop.sapling_chance = val;
        else if (streq(key, "chop.wood_gain")) gr->settings.chop.wood_gain = val;
        else if (streq(key, "fortify.cost")) gr->settings.fortify.cost = val;
        else if (streq(key, "fortify.range")) gr->settings.fortify.range = val;
        else if (streq(key, "projection.cost")) gr->settings.projection.cost = val;
        else if (streq(key, "projection.upkeep")) gr->settings.projection.upkeep = val;
        else if (streq(key, "freeze.cost")) gr->settings.freeze.cost = val;
        else if (streq(key, "freeze.duration")) gr->settings.freeze.duration = val;
        else if (streq(key, "freeze.range")) gr->settings.freeze.range = val;
        else if (streq(key, "freeze.refreeze")) gr->settings.freeze.refreeze = val;
        else if (streq(key, "look.range")) gr->settings.look.range = val;
        else if (streq(key, "scan.range")) gr->settings.scan.range = val;
        else if (streq(key, "boat.cost")) gr->settings.boat.cost = val;
        else if (streq(key, "boat.capacity")) gr->settings.boat.capacity = val;
        else if (streq(key, "boat.wood_cap")) gr->settings.boat.wood_cap = val;
        else if (streq(key, "boat.clay_cap")) gr->settings.boat.clay_cap = val;
        else if (streq(key, "boat.ammo_cap")) gr->settings.boat.ammo_cap = val;
        else if (streq(key, "boat.sapling_cap")) gr->settings.boat.sapling_cap = val;
        else if (streq(key, "boat.beartrap_cap")) gr->settings.boat.beartrap_cap = val;
        else if (streq(key, "boat.explosive_cap")) gr->settings.boat.explosive_cap = val;
        else if (streq(key, "boat.metal_cap")) gr->settings.boat.metal_cap = val;
        else if (streq(key, "program.stack_size")) {
            if (val > 0) ignore(val, "program.stack_size");
            else gr->stack_size = val;
        }
        else if (streq(key, "program.size_limit")) gr->program_size_limit = val;
        else if (streq(key, "throw_clay.range")) gr->settings.throw_clay.range = val;
        else if (streq(key, "throw_clay.cost")) gr->settings.throw_clay.cost = val;
        else if (streq(key, "clay.spread_limit")) gr->settings.clay_pit.spread_limit = val;
        else if (streq(key, "clay.contain_limit")) gr->settings.clay_pit.contain_limit = val;
        else if (streq(key, "clay.collect_max")) gr->settings.clay_pit.collect_max = val;
        else if (streq(key, "clay_golem.cost")) gr->settings.clay_golem.cost = val;
        else if (streq(key, "mine_shaft.cost")) gr->settings.mine_shaft.cost = val;
        else if (streq(key, "craft.ammo_per_metal")) gr->settings.craft.ammo_per_metal = val;
        else if (streq(key, "craft.beartraps_per_metal")) gr->settings.craft.beartraps_per_metal = val;
        else if (streq(key, "trench.range")) gr->settings.trench.range = val;
        else if (streq(key, "trench.cost")) gr->settings.trench.cost = val;
        else if (streq(key, "collect.range")) gr->settings.collect.range = val;
        else if (streq(key, "obliviate.cost")) gr->settings.obliviate.cost = val;
        else if (streq(key, "obliviate.range")) gr->settings.obliviate.range = val;
        else if (streq(key, "blink.cost")) gr->settings.blink.cost = val;
        else if (streq(key, "blink.duration")) gr->settings.blink.duration = val;
        else if (streq(key, "mine.cost")) gr->settings.mine.cost = val;

        else _log(WARN, "Unknown setting: %s", key);
    }
}

void setup_default_resource_registry(int resource_count) {
    default_resource_registry = malloc(resource_count * sizeof(resource));
    for(int r = 0; r < resource_count; r++) {
        default_resource_registry[r].amount = 0;
        default_resource_registry[r].max = -1;
    }
}

int compile_game(const char* path, game_rules* gr, game_state* gs) {
    static const value* compile_game_closure = NULL;
    if(compile_game_closure == NULL) compile_game_closure = caml_named_value("compile_game_file");
    value callback_result = caml_callback(*compile_game_closure, caml_copy_string(path));

    switch (Tag_val(callback_result)) {
        case 0: { // Ok

            value unwrapped_result = Field(callback_result, 0);
            
            int seed;
            if (Is_some(Field(unwrapped_result, 11)) ) {
                seed = Int_val(Some_val(Field(unwrapped_result, 11)));
                srand(seed);
            }
            else {
                srand((unsigned) time(NULL));
                seed = rand();
                srand(seed);
            }

            _log(INFO, "seed: %i", seed);            

            *gr = (game_rules) {
                .actions = Int_val(Field(unwrapped_result, 0)),
                .steps = Int_val(Field(unwrapped_result, 1)),
                .mode = Int_val(Field(unwrapped_result, 2)),
                .nuke = Int_val(Field(unwrapped_result, 3)),
                .exec_mode = Int_val(Field(unwrapped_result, 9)),
                .seed = seed,
                .time_scale = (float)Double_val(Field(unwrapped_result, 12)),
                .stack_size = 1000,
                .debug = Bool_val(Field(unwrapped_result, 15)),
                .viewport = {
                    .x = 0,
                    .y = 0,
                    .width = Int_val(Field(Field(unwrapped_result, 16), 0)),
                    .height = Int_val(Field(Field(unwrapped_result, 16), 1)),
                    .automatic = 0,
                },
                .started = Bool_val(Field(unwrapped_result, 17)),
                .feed_width = Int_val(Field(unwrapped_result, 18)),
                .feed = Bool_val(Field(unwrapped_result, 19)),
            };
            if (gr->feed_width > gr->viewport.width)
                gr->feed_width = gr->viewport.width;

            load_settings_struct(gr, Int_val(Field(unwrapped_result, 13)), Field(unwrapped_result, 14));

            

            int player_count = Int_val(Field(unwrapped_result, 5));
            int team_count = Int_val(Field(unwrapped_result, 7));

            const unsigned int feed_size = gr->feed_width * gr->viewport.height;

            const unsigned int event_template_count = Int_val(Field(unwrapped_result, 20));
            value _event_templates = Field(unwrapped_result, 21);
            const unsigned int computed_field_property_count = Int_val(Field(unwrapped_result, 22));
            value _computed_field_properties = Field(unwrapped_result, 23);
            const unsigned int tile_template_count = Int_val(Field(unwrapped_result, 24));
            value _tile_templates = Field(unwrapped_result, 25);

            *gs = (game_state) {
                .round = 1,
                .latest_print = 1,
                .map_width = -1, // Loaded further down
                .map_height = -1, // Loaded further down
                .id_counter = 0,
                .entities = array_list.create(player_count + 1),
                .map = NULL, // Loaded further down
                .feed = malloc(feed_size),
                .team_count = team_count,
                .team_states = malloc(sizeof(team_state) * team_count),
                .start_turn_events = NULL, // Loaded later
                .end_turn_events = NULL, // Loaded later
                .event_template_count = event_template_count,
                .event_templates = malloc(sizeof(event_template) * event_template_count),
                .tile_template_count = tile_template_count,
                .tile_templates = malloc(sizeof(tile_template) * tile_template_count),
                .computed_field_property_count = computed_field_property_count,
                .computed_field_properties = malloc(sizeof(computed_field_property) * computed_field_property_count),
                .resource_count = Int_val(Field(unwrapped_result, 10)),
            };

            for(int i = 0; i < event_template_count; i++) {
                value template = Field(_event_templates, i);
                value program = Field(template, 1);
                int program_len = Int_val(Field(program, 0));
                gs->event_templates[i].name = strdup(String_val(Field(template, 0)));
                gs->event_templates[i].program = malloc(sizeof(int) * program_len);
                gs->event_templates[i].program_len = program_len;
                gs->event_templates[i].kind = Int_val(Field(template, 2));
                gs->event_templates[i].type = Int_val(Field(template, 3));
                gs->event_templates[i].args_size = Int_val(Field(template, 4));
                
                for(int j = 0; j < program_len; j++)
                    gs->event_templates[i].program[j] = Int_val(Field(program, j+1));
            }

            for(int i = 0; i < tile_template_count; i++) {
                tile_template* tile = &gs->tile_templates[i];
                value template = Field(_tile_templates, i);

                tile->trm = Int_val(Field(template, 0)) & 255;

                // Foregorund color
                if (Is_none(Field(template, 1))) 
                    tile->transparent_fg = 1;
                else {
                    value fg = Some_val(Field(template, 1));
                    tile->transparent_fg = 0;
                    tile->fg.r = Int_val(Field(fg, 0)) & 255;
                    tile->fg.g = Int_val(Field(fg, 1)) & 255;
                    tile->fg.b = Int_val(Field(fg, 2)) & 255;
                }

                // Background color
                if (Is_none(Field(template, 2))) 
                    tile->transparent_bg = 1;
                else {
                    value bg = Some_val(Field(template, 2));
                    tile->transparent_bg = 0;
                    tile->bg.r = Int_val(Field(bg, 0)) & 255;
                    tile->bg.g = Int_val(Field(bg, 1)) & 255;
                    tile->bg.b = Int_val(Field(bg, 2)) & 255;
                }

                // Properties
                if (Is_none(Field(template, 3))) 
                    tile->transparent_properties = 1;
                else {
                    tile->transparent_properties = 0;
                    tile->properties = Int_val(Some_val(Field(template, 3)));
                }

                // Symbol modifier
                tile->mod = Int_val(Field(template, 4));

                // Symbol
                {
                    value symbol = Field(template, 5);
                    switch (Tag_val(symbol)) {
                        case 0:
                            tile->symbol.symbol = Int_val(Field(symbol, 0));
                            tile->symbol.type = tile->symbol.symbol == 0 ? NO_SYMBOL : SYMBOL;
                            break;

                        case 1:
                            tile->symbol.connector = Int_val(Field(symbol, 0));
                            tile->symbol.type = CONNECTOR;
                            break;
                    }
                }

                // Events
                int j = Int_val(Field(Field(template, 6), 1));
                tile->enter_event_count = j;
                tile->enter_events = malloc(sizeof(int) * j);
                while(j--)
                    tile->enter_events[j] = Int_val(Field(Field(Field(template, 6), 0), j));

                j = Int_val(Field(Field(template, 7), 1));
                tile->exit_event_count = j;
                tile->exit_events = malloc(sizeof(int) * j);
                while(j--)
                    tile->exit_events[j] = Int_val(Field(Field(Field(template, 7), 0), j));
            }

            for(int i = 0; i < computed_field_property_count; i++) {
                value prop = Field(_computed_field_properties, i);
                gs->computed_field_properties[i].value = Int_val(Field(prop, 0));
                gs->computed_field_properties[i].program = load_directive_to_struct(Field(prop, 1), 100); /* Control size with an option? */
            }

            {
                value _player_events = Field(unwrapped_result, 26);
                int i = Int_val(Field(Field(_player_events, 0), 1));
                _log(DEBUG, "<>< %i", i);
                gs->start_turn_events = array_list.create(i);
                while(i--) 
                    add_event(gs->start_turn_events, create_event(&gs->event_templates[Int_val(Field(Field(Field(_player_events, 0), 0), i))], NULL));

                i = Int_val(Field(Field(_player_events, 1), 1));
                gs->end_turn_events = array_list.create(i);
                while(i--) 
                    add_event(gs->end_turn_events, create_event(&gs->event_templates[Int_val(Field(Field(Field(_player_events, 1), 0), i))], NULL));

                // TODO: Load player start/end turn events
                //i = Int_val(Field(Field(_player_events, 2), 1));
                //gs.
            }

            // Cannot create map before tiles are loaded!
            value _map = Field(unwrapped_result, 4);
            int map_width;
            int map_height; 
            switch (Tag_val(_map)) {
                case 0: { // EmptyMap
                    map_width = Int_val(Field(_map, 0));
                    map_height = Int_val(Field(_map, 1));
                    create_map(gs, NULL, map_width, map_height);
                    break;
                }
                case 1: { // FileMap
                    char* map_data = strdup(String_val(Field(_map, 0)));
                    map_width = Int_val(Field(Field(_map, 1), 0));
                    map_height = Int_val(Field(Field(_map, 1), 1));
                    create_map(gs, map_data, map_width, map_height);
                    free(map_data);
                    break;
                }
            }

            memset(gs->feed, ' ', feed_size);

            // Center board in viewport;
            const int width = _gr->viewport.width - (_gr->feed ? _gr->feed_width : 0);
            const int height = _gr->viewport.height;
            gr->viewport.x = -(width / 2) + (map_width / 2);
            gr->viewport.y = -(height / 2) + (map_height / 2);

            for(int i = 0; i < team_count; i++) {
                value team_info = Field(Field(unwrapped_result, 8),i);
                gs->team_states[i].team_name = strdup(String_val(Field(team_info, 0)));
                gs->team_states[i].color = malloc(sizeof(color));
                *gs->team_states[i].color = (color) { 
                    .r = (Int_val(Field(Field(team_info, 1), 0))),
                    .g = (Int_val(Field(Field(team_info, 1), 1))),
                    .b = (Int_val(Field(Field(team_info, 1), 2))),
                };
                gs->team_states[i].members_alive = Int_val(Field(team_info, 2));
            }

            stateless_stack = malloc(sizeof(int) * gr->stack_size);
            field_properties_stack = malloc(sizeof(int) * gr->stack_size);

            setup_default_resource_registry(gs->resource_count);

            for(int i = 0; i < player_count; i++) {
                value player_info = Field(Field(unwrapped_result, 6),i);
                
                player_state* player = malloc(sizeof(player_state));
                int player_x = Int_val(Field(Field(player_info, 2), 0));
                int player_y = Int_val(Field(Field(player_info, 2), 1));
                player->is_original_player = 1;
                player->team = &gs->team_states[Int_val(Field(player_info, 0))];
                player->name = strdup(String_val(Field(player_info, 1)));
                player->path = strdup(String_val(Field(player_info, 3)));
                player->exec = malloc(sizeof(exec_context));
                player->pager_channel = 0;
                player->pager_msgs = array_list.create(4);
                player->pre_death_events = array_list.create(4);
                player->post_death_events = array_list.create(4);
                player->start_turn_events = array_list.create(4);
                player->end_turn_events = array_list.create(4);
                player->resources = malloc(sizeof(resource) * gs->resource_count);
                copy_resource_registry(default_resource_registry, player->resources);
                player->extra_files = array_list.create(Int_val(Field(player_info, 4)));
                for(int f = 0; f < player->extra_files->size; f++) {
                    array_list.add(player->extra_files, strdup(String_val(Field((Field(player_info, 5)), f))));
                }
                entity_t* e = entity_of_player(player);
                add_entity(gs->entities, e);
                move_entity_to_location(e, field_location_from_coords(player_x, player_y));
            }

            // Load player directives after loading all information from the compiled game file.
            // This seems to prevent the OCaml GC from wrecking the data
            for(int i = 0; i < gs->entities->count; i++) {
                directive_info di;
                entity_t* entity = get_entity(gs->entities, i);
                if (entity->type == ENTITY_PLAYER) {
                    int success = compile_player(entity->player, entity->player->path, gr->stack_size, &di);
                    if (!success) exit(1);
                    entity->player->exec->stack = di.stack;
                    entity->player->exec->program = di.directive;
                    entity->player->exec->program_len = di.dir_len;
                    entity->player->exec->bp = 0;
                    entity->player->exec->sp = 0;
                    entity->player->exec->dp = 0;
                    entity->player->exec->steps = _gr->steps;
                    entity->player->exec->actions = _gr->actions;
                    entity->player->exec->type = ENTITY_CONTEXT;
                    entity->player->exec->entity = entity;
                }
            }

            return 1;
        }
        case 1: { // Error
            printf("%s", String_val(Field(callback_result, 0)));
            return 0;
        }
    }
}