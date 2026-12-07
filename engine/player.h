#ifndef PLAYER_H
#define PLAYER_H

#include "resource_registry.h"
#include "array_list.h"
#include "location.h"
#include "entity.h"
#include "exec_context.h"

typedef array_list_t event_list_t;
typedef struct team_state team_state;

typedef struct player_init {
    int* directive;
    int x;
    int y;
} player_init;

typedef struct player_state {
    entity_t* entity;
    unsigned char is_original_player: 1;
    team_state* team;
    char* name;
    char* path;
    exec_context* exec;
    int pager_channel;
    array_list_t* pager_msgs;
    event_list_t* pre_death_events;
    event_list_t* post_death_events;
    event_list_t* start_turn_events;
    event_list_t* end_turn_events;
    resource_registry resources;
    array_list_t* extra_files;
} player_state;

player_state* copy_player_state(const player_state*);

void free_player(player_state*);

#endif