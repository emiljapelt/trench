#ifndef VISUAL_H
#define VISUAL_H

#include "color.h"
#include "entity.h"

// Measured to 43b
#define MAX_SYMBOL_SIZE 43

typedef struct field_visual {
    color foreground_color;
    color background_color;
    unsigned int symbol;
    print_mod mod;
} field_visual;

void auto_viewport_player(entity_t* e);
color rgb_color(int r, int g, int b);
void print_board();

#endif