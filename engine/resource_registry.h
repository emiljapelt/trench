#ifndef H_RESOURCE_REGISTRY
#define H_RESOURCE_REGISTRY

typedef struct resource_info {
    int initial;
    int maximum;
    unsigned char dropable : 1;
} resource_info;

typedef struct resource {
    int amount;
    int max;
} resource;

void copy_resource_registry(const resource const * old_registry, resource* new_registry);
void copy_empty_resource_registry(const resource const * old_registry, resource* new_registry);
void set_resource_entry(resource* registry, int resource, int amount, int max);
void zero_out_registry(resource* registry);

char spend_resource(resource* registry, int r, int amount);
int peek_resource(resource* registry, int r);
void add_resource(resource* registry, int r, int amount);
char remaining_resource_space(resource* registry, int r);

resource* new_resource_registry();

#endif