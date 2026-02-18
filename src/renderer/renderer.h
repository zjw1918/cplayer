#ifndef CPLAYER_RENDERER_H
#define CPLAYER_RENDERER_H

#include <vulkan/vulkan.h>
#include "app/app.h"

typedef struct {
    VkImage image;
    VkImageView image_view;
    VkDeviceMemory memory;
    VkSampler sampler;
    int width;
    int height;
} VideoTexture;

typedef struct {
    VkDescriptorSetLayout descriptor_set_layout;
    VkDescriptorPool descriptor_pool;
    VkDescriptorSet descriptor_set;
    VkPipelineLayout pipeline_layout;
    VkPipeline pipeline;
    VkVertexInputBindingDescription vertex_binding;
    VkVertexInputAttributeDescription* vertex_attributes;
    uint32_t vertex_attribute_count;
} VideoPipeline;

typedef struct {
    App* app;
    VideoTexture texture;
    VideoPipeline pipeline;
    int initialized;
} VideoRenderer;

int video_renderer_init(VideoRenderer* ren, App* app);
void video_renderer_destroy(VideoRenderer* ren);
int video_renderer_upload_texture(VideoRenderer* ren, uint8_t* data, int width, int height, int linesize);
void video_renderer_render(VideoRenderer* ren);

#endif
