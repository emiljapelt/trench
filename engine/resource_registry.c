#include "resource_registry.h"

#include "game_state.h"

#include "stdlib.h"
#include "string.h"

void set_resource_entry(resource* registry, int resource, int amount, int max) {
    registry[resource].amount = amount;
    registry[resource].max = max;
}

void copy_resource_registry(const resource const* old_registry, resource* new_registry) {
    for(int r = 0; r < _gs->resource_count; r++)
        set_resource_entry(new_registry, r, old_registry[r].amount, old_registry[r].max);
}

void copy_empty_resource_registry(const resource const * old_registry, resource* new_registry) {
    for(int r = 0; r < _gs->resource_count; r++)
        set_resource_entry(new_registry, r, 0, old_registry[r].max);
}

void zero_out_registry(resource* registry) {
    memset(registry, 0, sizeof(resource) * _gs->resource_count);
}


char spend_resource(resource* registry, int r, int amount) {
    if (r < 0 || r >= _gs->resource_count) return 0;

    if (registry[r].amount < amount) 
        return 0;

    registry[r].amount -= amount;
    return 1;
}

int peek_resource(resource* registry, int r) {
    if (r < 0 || r >= _gs->resource_count) return 0;
    
    return registry[r].amount;
}

void add_resource(resource* registry, int r, int amount) {
    if (r < 0 || r >= _gs->resource_count) return;

    if (registry[r].max == -1 || registry[r].amount + amount <= registry[r].max) 
        registry[r].amount += amount;
    else
        registry[r].amount = registry[r].max;
}

char remaining_resource_space(resource* registry, int r) {
    int max = registry[r].max;
    if (max == -1) return -1;
    int amount = registry[r].amount;
    return max - amount;
}


resource* new_resource_registry() {
    resource* new = malloc(sizeof(resource) * _gs->resource_count);
    for(int i = 0; i < _gs->resource_count; i++) {
        new->amount = _gs->resource_info[i].initial;
        new->max = _gs->resource_info[i].maximum;
    }
}