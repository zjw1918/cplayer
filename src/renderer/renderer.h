#ifndef CPLAYER_RENDERER_H
#define CPLAYER_RENDERER_H

#include <vulkan/vulkan.h>
#include <stdint.h>
#include "app/app.h"

typedef struct {
    App* app;
    VkImage video_image;
    VkImageView video_image_view;
    VkDeviceMemory video_memory;
    VkSampler sampler;
    VkDescriptorSetLayout descriptor_layout;
    VkDescriptorPool descriptor_pool;
    VkDescriptorSet descriptor_set;
    VkPipelineLayout pipeline_layout;
    VkPipeline pipeline;
    int video_width;
    int video_height;
    int has_video;
} Renderer;

int renderer_init(Renderer* ren, App* app);
void renderer_destroy(Renderer* ren);
int renderer_upload_video(Renderer* ren, uint8_t* data, int width, int height, int linesize);
void renderer_render(Renderer* ren);

#endif
