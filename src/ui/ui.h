#ifndef CPLAYER_UI_H
#define CPLAYER_UI_H

#include <stddef.h>
#include <vulkan/vulkan.h>
#include "app/app.h"
#include "player/player.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int seek_changed;
    float seek_value;
} UIState;

int ui_init(App* app);
void ui_set_player(Player* player);
void ui_shutdown(void);
void ui_new_frame(void);
void ui_render(UIState* ui, Player* player);
void ui_draw(VkCommandBuffer cmd);
void ui_process_event(void* event);
int ui_take_selected_file(char* path, size_t path_size);

#ifdef __cplusplus
}
#endif

#endif
