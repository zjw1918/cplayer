#include "ui.h"
#include <stdio.h>

int ui_init(void) {
    printf("ui_init\n");
    return 0;
}

void ui_shutdown(void) {
}

void ui_new_frame(void) {
}

void ui_render(UIState* ui, Player* player) {
    (void)ui; (void)player;
}

void ui_process_event(void* event) {
    (void)event;
}
