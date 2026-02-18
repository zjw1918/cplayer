#ifndef CPLAYER_UI_H
#define CPLAYER_UI_H

#include "player/player.h"

typedef struct {
    int show_open_dialog;
    char open_path[1024];
} UIState;

int ui_init(void);
void ui_shutdown(void);
void ui_new_frame(void);
void ui_render(UIState* ui, Player* player);
void ui_process_event(void* event);

#endif
