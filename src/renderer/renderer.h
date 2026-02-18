#ifndef CPLAYER_RENDERER_H
#define CPLAYER_RENDERER_H

#include <vulkan/vulkan.h>
#include <stdint.h>
#include "app/app.h"

typedef struct {
    App* app;
    VkShaderModule vert_module;
    VkShaderModule frag_module;
    VkDescriptorSetLayout descriptor_layout;
    VkDescriptorPool descriptor_pool;
    VkDescriptorSet descriptor_set;
    VkPipelineLayout pipeline_layout;
    VkPipeline pipeline;
    VkBuffer vertex_buffer;
    VkDeviceMemory vertex_memory;
    VkImage video_image;
    VkDeviceMemory video_memory;
    VkImageView video_image_view;
    VkSampler sampler;
    int video_width;
    int video_height;
    int has_video;
} Renderer;

int renderer_init(Renderer* ren, App* app);
void renderer_destroy(Renderer* ren);
int renderer_upload_video(Renderer* ren, uint8_t* data, int width, int height, int linesize);
void renderer_render(Renderer* ren);

#endif
