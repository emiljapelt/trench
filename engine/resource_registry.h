#ifndef H_RESOURCE_REGISTRY
#define H_RESOURCE_REGISTRY

/*typedef enum {
    R_Explosive = 0,
    R_Ammo = 1,
    R_Mana = 2,
    R_Sapling = 3,
    R_Clay = 4,
    R_Wood = 5,
    R_BearTrap = 6,
    R_Metal = 7,
} resource_type;*/

typedef struct resource {
    int amount;
    int max;
} resource;

/*typedef struct resource_registry {
    resource* resource;
} resource_registry;*/

extern resource* default_resource_registry;

void copy_resource_registry(const resource const * old_registry, resource* new_registry);
void copy_empty_resource_registry(const resource const * old_registry, resource* new_registry);
void set_resource_entry(resource* registry, int resource, int amount, int max);
void zero_out_registry(resource* registry);

char spend_resource(resource* registry, int r, int amount);
int peek_resource(resource* registry, int r);
void add_resource(resource* registry, int r, int amount);
char remaining_resource_space(resource* registry, int r);

#endif