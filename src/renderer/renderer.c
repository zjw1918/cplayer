#include "renderer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static VkShaderModule create_shader_module_from_file(VkDevice device, const char* filepath) {
    FILE* f = fopen(filepath, "rb");
    if (!f) {
        fprintf(stderr, "Failed to open shader: %s\n", filepath);
        return VK_NULL_HANDLE;
    }
    
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    char* data = malloc(size);
    fread(data, 1, size, f);
    fclose(f);
    
    VkShaderModuleCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = size,
        .pCode = (uint32_t*)data,
    };
    
    VkShaderModule module;
    VkResult result = vkCreateShaderModule(device, &info, NULL, &module);
    free(data);
    
    if (result != VK_SUCCESS) {
        fprintf(stderr, "Failed to create shader module: %d\n", result);
        return VK_NULL_HANDLE;
    }
    return module;
}

static uint32_t find_memory_type(App* app, uint32_t type_filter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties mem_props;
    vkGetPhysicalDeviceMemoryProperties(app->gpu, &mem_props);
    for (uint32_t i = 0; i < mem_props.memoryTypeCount; i++) {
        if ((type_filter & (1 << i)) && (mem_props.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return 0;
}

int renderer_init(Renderer* ren, App* app) {
    memset(ren, 0, sizeof(Renderer));
    ren->app = app;
    ren->has_video = 0;

    ren->vert_module = create_shader_module_from_file(app->device, "src/shaders/video.vert.spv");
    if (!ren->vert_module) return -1;
    
    ren->frag_module = create_shader_module_from_file(app->device, "src/shaders/video.frag.spv");
    if (!ren->frag_module) return -1;

    float vertices[] = {
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
    };

    VkBufferCreateInfo buffer_info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = sizeof(vertices),
        .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
    };
    vkCreateBuffer(app->device, &buffer_info, NULL, &ren->vertex_buffer);

    VkMemoryRequirements mem_reqs;
    vkGetBufferMemoryRequirements(app->device, ren->vertex_buffer, &mem_reqs);

    VkMemoryAllocateInfo mem_info = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mem_reqs.size,
        .memoryTypeIndex = find_memory_type(app, mem_reqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT),
    };
    vkAllocateMemory(app->device, &mem_info, NULL, &ren->vertex_memory);

    void* data;
    vkMapMemory(app->device, ren->vertex_memory, 0, sizeof(vertices), 0, &data);
    memcpy(data, vertices, sizeof(vertices));
    vkUnmapMemory(app->device, ren->vertex_memory);
    vkBindBufferMemory(app->device, ren->vertex_buffer, ren->vertex_memory, 0);

    VkDescriptorSetLayoutBinding binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
    };
    VkDescriptorSetLayoutCreateInfo layout_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &binding,
    };
    vkCreateDescriptorSetLayout(app->device, &layout_info, NULL, &ren->descriptor_layout);

    VkDescriptorPoolSize pool_size = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &pool_size,
    };
    vkCreateDescriptorPool(app->device, &pool_info, NULL, &ren->descriptor_pool);

    VkDescriptorSetAllocateInfo set_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = ren->descriptor_pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &ren->descriptor_layout,
    };
    vkAllocateDescriptorSets(app->device, &set_info, &ren->descriptor_set);

    VkPipelineLayoutCreateInfo pipeline_layout_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &ren->descriptor_layout,
    };
    vkCreatePipelineLayout(app->device, &pipeline_layout_info, NULL, &ren->pipeline_layout);

    VkPipelineShaderStageCreateInfo stages[] = {
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = ren->vert_module, .pName = "main"},
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = ren->frag_module, .pName = "main"},
    };

    VkVertexInputBindingDescription binding_desc = {.binding = 0, .stride = 4 * sizeof(float), .inputRate = VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attr_descs[] = {
        {.location = 0, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = 0},
        {.location = 1, .binding = 0, .format = VK_FORMAT_R32G32_SFLOAT, .offset = 2 * sizeof(float)},
    };

    VkPipelineVertexInputStateCreateInfo vertex_input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &binding_desc,
        .vertexAttributeDescriptionCount = 2,
        .pVertexAttributeDescriptions = attr_descs,
    };

    VkPipelineInputAssemblyStateCreateInfo assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,
    };

    VkViewport viewport = {.x = 0, .y = 0, .width = app->swapchain_extent.width, .height = app->swapchain_extent.height, .minDepth = 0, .maxDepth = 1};
    VkRect2D scissor = {.offset = {0, 0}, .extent = app->swapchain_extent};
    VkPipelineViewportStateCreateInfo viewport_state = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1, .pViewports = &viewport,
        .scissorCount = 1, .pScissors = &scissor,
    };

    VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .lineWidth = 1.0f,
    };

    VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };

    VkPipelineColorBlendAttachmentState blend_attachment = {.blendEnable = 0};
    VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &blend_attachment,
    };

    VkGraphicsPipelineCreateInfo pipeline_info = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2,
        .pStages = stages,
        .pVertexInputState = &vertex_input,
        .pInputAssemblyState = &assembly,
        .pViewportState = &viewport_state,
        .pRasterizationState = &raster,
        .pMultisampleState = &multisample,
        .pColorBlendState = &blend,
        .layout = ren->pipeline_layout,
        .renderPass = app->render_pass,
    };
    vkCreateGraphicsPipelines(app->device, VK_NULL_HANDLE, 1, &pipeline_info, NULL, &ren->pipeline);

    printf("Renderer initialized with Vulkan pipeline\n");
    return 0;
}

void renderer_destroy(Renderer* ren) {
    App* app = ren->app;
    if (ren->pipeline) vkDestroyPipeline(app->device, ren->pipeline, NULL);
    if (ren->pipeline_layout) vkDestroyPipelineLayout(app->device, ren->pipeline_layout, NULL);
    if (ren->descriptor_pool) vkDestroyDescriptorPool(app->device, ren->descriptor_pool, NULL);
    if (ren->descriptor_layout) vkDestroyDescriptorSetLayout(app->device, ren->descriptor_layout, NULL);
    if (ren->vert_module) vkDestroyShaderModule(app->device, ren->vert_module, NULL);
    if (ren->frag_module) vkDestroyShaderModule(app->device, ren->frag_module, NULL);
    if (ren->vertex_buffer) vkDestroyBuffer(app->device, ren->vertex_buffer, NULL);
    if (ren->vertex_memory) vkFreeMemory(app->device, ren->vertex_memory, NULL);
    if (ren->video_image_view) vkDestroyImageView(app->device, ren->video_image_view, NULL);
    if (ren->video_image) vkDestroyImage(app->device, ren->video_image, NULL);
    if (ren->video_memory) vkFreeMemory(app->device, ren->video_memory, NULL);
    if (ren->sampler) vkDestroySampler(app->device, ren->sampler, NULL);
}

int renderer_upload_video(Renderer* ren, uint8_t* data, int width, int height, int linesize) {
    App* app = ren->app;

    if (ren->video_image) {
        vkDestroyImageView(app->device, ren->video_image_view, NULL);
        vkDestroyImage(app->device, ren->video_image, NULL);
        vkFreeMemory(app->device, ren->video_memory, NULL);
    }

    ren->video_width = width;
    ren->video_height = height;

    VkImageCreateInfo image_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_B8G8R8A8_UNORM,
        .extent = {width, height, 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .tiling = VK_IMAGE_TILING_LINEAR,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .samples = VK_SAMPLE_COUNT_1_BIT,
    };
    vkCreateImage(app->device, &image_info, NULL, &ren->video_image);

    VkMemoryRequirements mem_reqs;
    vkGetImageMemoryRequirements(app->device, ren->video_image, &mem_reqs);

    VkMemoryAllocateInfo mem_info = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = mem_reqs.size,
        .memoryTypeIndex = find_memory_type(app, mem_reqs.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT),
    };
    vkAllocateMemory(app->device, &mem_info, NULL, &ren->video_memory);
    vkBindImageMemory(app->device, ren->video_image, ren->video_memory, 0);

    void* mapped;
    vkMapMemory(app->device, ren->video_memory, 0, mem_reqs.size, 0, &mapped);
    for (int y = 0; y < height; y++) {
        memcpy((uint8_t*)mapped + y * linesize, data + y * linesize, linesize);
    }
    vkUnmapMemory(app->device, ren->video_memory);

    VkCommandBufferAllocateInfo alloc_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = app->command_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VkCommandBuffer cmd;
    vkAllocateCommandBuffers(app->device, &alloc_info, &cmd);

    VkCommandBufferBeginInfo begin_info = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmd, &begin_info);

    VkImageMemoryBarrier barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = ren->video_image,
        .subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1},
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);

    vkEndCommandBuffer(cmd);

    VkSubmitInfo submit_info = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmd,
    };
    vkQueueSubmit(app->graphics_queue, 1, &submit_info, VK_NULL_HANDLE);
    vkQueueWaitIdle(app->graphics_queue);

    vkFreeCommandBuffers(app->device, app->command_pool, 1, &cmd);

    VkImageViewCreateInfo view_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = ren->video_image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = VK_FORMAT_B8G8R8A8_UNORM,
        .subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1},
    };
    vkCreateImageView(app->device, &view_info, NULL, &ren->video_image_view);

    VkSamplerCreateInfo sampler_info = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
    };
    vkCreateSampler(app->device, &sampler_info, NULL, &ren->sampler);

    VkDescriptorImageInfo image_info_desc = {
        .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        .imageView = ren->video_image_view,
        .sampler = ren->sampler,
    };
    VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = ren->descriptor_set,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo = &image_info_desc,
    };
    vkUpdateDescriptorSets(app->device, 1, &write, 0, NULL);

    ren->has_video = 1;
    return 0;
}

void renderer_render(Renderer* ren) {
    if (!ren->has_video) return;
    App* app = ren->app;
    VkCommandBuffer cmd = app->command_buffers[app->current_frame];

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ren->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ren->pipeline_layout, 0, 1, &ren->descriptor_set, 0, NULL);
    VkBuffer buffers[] = {ren->vertex_buffer};
    vkCmdBindVertexBuffers(cmd, 0, 1, buffers, (VkDeviceSize[]){0});
    vkCmdDraw(cmd, 4, 1, 0, 0);
}
