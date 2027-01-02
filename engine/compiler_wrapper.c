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
                .stack_size = Int_val(Field(unwrapped_result, 13)),
                .program_size_limit = Int_val(Field(unwrapped_result, 14)),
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
            };

            // Resource info
            {
                int resource_count = Int_val(Field(Field(unwrapped_result, 10),0));
                value resource_infos = Field(Field(unwrapped_result, 10),1);

                gs->resource_count = resource_count;
                gs->resource_info = malloc(sizeof(resource_info) * resource_count);
                for(int i = 0; i < resource_count; i++) {
                    gs->resource_info[i].initial = Int_val(Field(Field(resource_infos,i),0));
                    gs->resource_info[i].maximum = Int_val(Field(Field(resource_infos,i),1));
                    gs->resource_info[i].dropable = Bool_val(Field(Field(resource_infos,i),2));
                }
            }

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
                tile->properties = Int_val(Field(template, 3));
                tile->transparent_properties = Bool_val(Field(template, 4));

                // Symbol modifier
                tile->mod = Int_val(Field(template, 5));

                // Symbol
                {
                    value symbol = Field(template, 6);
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
                int j = Int_val(Field(Field(template, 7), 1));
                tile->enter_event_count = j;
                tile->enter_events = malloc(sizeof(int) * j);
                while(j--)
                    tile->enter_events[j] = Int_val(Field(Field(Field(template, 7), 0), j));

                j = Int_val(Field(Field(template, 8), 1));
                tile->exit_event_count = j;
                tile->exit_events = malloc(sizeof(int) * j);
                while(j--)
                    tile->exit_events[j] = Int_val(Field(Field(Field(template, 8), 0), j));
            }

            for(int i = 0; i < computed_field_property_count; i++) {
                value prop = Field(_computed_field_properties, i);
                gs->computed_field_properties[i].value = Int_val(Field(prop, 0));
                gs->computed_field_properties[i].program = load_directive_to_struct(Field(prop, 1), 100); /* Control size with an option? */
            }

            {
                value _player_events = Field(unwrapped_result, 26);
                int i = Int_val(Field(Field(_player_events, 0), 1));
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
                player->resources = new_resource_registry();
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