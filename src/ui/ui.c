#include "ui.h"
#include <stdio.h>

int ui_init(App* app) {
    (void)app;
    printf("ui_init\n");
    return 0;
}

void ui_shutdown(void) {
}

void ui_new_frame(void) {
}

void ui_render(UIState* ui, const PlaybackSnapshot* snapshot) {
    (void)ui;
    (void)snapshot;
}

void ui_process_event(void* event) {
    (void)event;
}

void ui_draw(VkCommandBuffer cmd) {
    (void)cmd;
}

int ui_take_selected_file(char* path, size_t path_size) {
    (void)path;
    (void)path_size;
    return 0;
}

int ui_take_action(UIAction* action) {
    (void)action;
    return 0;
}
