#ifndef EXEC_CONTEXT_H
#define EXEC_CONTEXT_H


typedef enum {
    NO_CONTEXT,
    ENTITY_CONTEXT,
    EVENT_CONTEXT,
    FIELD_PROPERTY_CONTEXT,
} context_type;

//typedef struct player_state;

// Should the context maybe contain the remaining steps/actions, and -1 mean unlimited?
typedef struct exec_context {
    context_type type : 8;
    int program_len;
    int* program;
    int* stack;
    int dp;
    int sp;
    int bp;
    int steps;
    int actions;
    union { // restructure a bit?
        struct entity_t* entity;
        struct event* event;
        struct {
            int x;
            int y;
            struct entity_t* entity;
        } field_prop_related;
    };
    //int entity_id; // Related entity? pointer? union pointers to event/entity?
    //player_state* player;
} exec_context;

#endif