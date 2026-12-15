/* ============================================================================
 * base/lib/opengl/gl_vk.h — Zero-Header, Zero-libvulkan, Zero-WSI Vulkan 1.0 GPU Backend
 *
 * Strict ISO C99, ZERO #include <vulkan/vulkan.h>, ZERO -lvulkan, ZERO glslc!
 * Loads libvulkan.so.1 (Linux) / vulkan-1.dll (Windows) / libvulkan.1.dylib or
 * libMoltenVK.dylib (macOS) at runtime via dlopen / LoadLibraryA.
 *
 * Renders OpenGL 1.1 clip-space batches directly on real hardware GPUs
 * (Intel Arc, AMD RADV, NVIDIA, Apple MoltenVK, or Mesa Lavapipe) into an
 * offscreen RGBA8 + D32_SFLOAT VkFramebuffer, copies to a permanently mapped
 * staging buffer, and hands crisp true-color RGB24 pixels to shimu gfx.
 * If no Vulkan ICD exists on the machine, gl_vk_init() returns 0 cleanly and
 * gl_sw.c seamlessly falls back to its C99 software rasterizer!
 * ============================================================================ */

#ifndef SHIMU_SGI_GL_VK_H
#define SHIMU_SGI_GL_VK_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #if !defined(_WIN64)
    #define GL_VK_CALL __stdcall
  #else
    #define GL_VK_CALL
  #endif
#else
  #include <dlfcn.h>
  #define GL_VK_CALL
#endif

/* ---- Minimal Vulkan 1.0 C ABI Types & Constants (Zero SDK Headers!) ---- */
typedef int32_t  VkResult;
typedef uint32_t VkBool32;
typedef uint32_t VkFlags;
typedef uint64_t VkDeviceSize;

/* Dispatchable handles (pointer-sized on all ABIs) */
typedef void *VkInstance;
typedef void *VkPhysicalDevice;
typedef void *VkDevice;
typedef void *VkQueue;
typedef void *VkCommandBuffer;

/* Non-dispatchable handles (always 64-bit on all ABIs) */
typedef uint64_t VkDeviceMemory;
typedef uint64_t VkBuffer;
typedef uint64_t VkImage;
typedef uint64_t VkImageView;
typedef uint64_t VkSampler;
typedef uint64_t VkShaderModule;
typedef uint64_t VkRenderPass;
typedef uint64_t VkFramebuffer;
typedef uint64_t VkDescriptorSetLayout;
typedef uint64_t VkDescriptorPool;
typedef uint64_t VkDescriptorSet;
typedef uint64_t VkPipelineLayout;
typedef uint64_t VkPipeline;
typedef uint64_t VkCommandPool;
typedef uint64_t VkFence;
typedef uint64_t VkPipelineCache;
typedef uint64_t VkSemaphore;

#define VK_NULL_H ((uint64_t)0)
#define VK_SUCCESS 0
#define VK_TRUE  1u
#define VK_FALSE 0u
#define VK_WHOLE_SIZE (~(uint64_t)0)
#define VK_QUEUE_FAMILY_IGNORED (~(uint32_t)0)

/* Formats */
#define VK_FORMAT_R8G8B8A8_UNORM      37
#define VK_FORMAT_R32G32B32A32_SFLOAT 109
#define VK_FORMAT_D16_UNORM           124
#define VK_FORMAT_X8_D24_UNORM_PACK32 125
#define VK_FORMAT_D32_SFLOAT          126
#define VK_FORMAT_D24_UNORM_S8_UINT   129
#define VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT 0x00000200u

/* Image Layouts */
#define VK_IMAGE_LAYOUT_UNDEFINED                0
#define VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL 2
#define VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL 3
#define VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL 5
#define VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL     6
#define VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL     7

/* Usage / Memory / Aspect / Pipeline Bits */
#define VK_BUFFER_USAGE_TRANSFER_SRC_BIT 0x00000001u
#define VK_BUFFER_USAGE_TRANSFER_DST_BIT 0x00000002u
#define VK_BUFFER_USAGE_VERTEX_BUFFER_BIT 0x00000080u

#define VK_IMAGE_USAGE_TRANSFER_SRC_BIT             0x00000001u
#define VK_IMAGE_USAGE_TRANSFER_DST_BIT             0x00000002u
#define VK_IMAGE_USAGE_SAMPLED_BIT                  0x00000004u
#define VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT         0x00000010u
#define VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT 0x00000020u

#define VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT  0x00000001u
#define VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT  0x00000002u
#define VK_MEMORY_PROPERTY_HOST_COHERENT_BIT 0x00000004u
#define VK_MEMORY_PROPERTY_HOST_CACHED_BIT   0x00000008u

#define VK_IMAGE_ASPECT_COLOR_BIT   0x00000001u
#define VK_IMAGE_ASPECT_DEPTH_BIT   0x00000002u
#define VK_IMAGE_ASPECT_STENCIL_BIT 0x00000004u

#define VK_SHADER_STAGE_VERTEX_BIT   0x00000001u
#define VK_SHADER_STAGE_FRAGMENT_BIT 0x00000010u

#define VK_ACCESS_SHADER_READ_BIT                   0x00000020u
#define VK_ACCESS_COLOR_ATTACHMENT_READ_BIT         0x00000080u
#define VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT        0x00000100u
#define VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT 0x00000200u
#define VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT 0x00000400u
#define VK_ACCESS_TRANSFER_READ_BIT                 0x00000800u
#define VK_ACCESS_TRANSFER_WRITE_BIT                0x00001000u
#define VK_ACCESS_HOST_READ_BIT                     0x00002000u

#define VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT            0x00000001u
#define VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT        0x00000080u
#define VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT   0x00000100u
#define VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT    0x00000200u
#define VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT 0x00000400u
#define VK_PIPELINE_STAGE_TRANSFER_BIT               0x00001000u
#define VK_PIPELINE_STAGE_HOST_BIT                   0x00004000u

#define VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR 0x00000001u

typedef struct {
  char     extensionName[256];
  uint32_t specVersion;
} VkExtensionProperties;

typedef struct {
  uint32_t       sType;
  const void    *pNext;
  VkFlags        srcAccessMask;
  VkFlags        dstAccessMask;
  uint32_t       srcQueueFamilyIndex;
  uint32_t       dstQueueFamilyIndex;
  VkBuffer       buffer;
  VkDeviceSize   offset;
  VkDeviceSize   size;
} VkBufferMemoryBarrier;

#define VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER 1

typedef struct {
  uint32_t sType; const void *pNext;
  const char *pApplicationName; uint32_t applicationVersion;
  const char *pEngineName; uint32_t engineVersion;
  uint32_t apiVersion;
} VkApplicationInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  const VkApplicationInfo *pApplicationInfo;
  uint32_t enabledLayerCount; const char *const *ppEnabledLayerNames;
  uint32_t enabledExtensionCount; const char *const *ppEnabledExtensionNames;
} VkInstanceCreateInfo;

typedef struct {
  uint32_t apiVersion;
  uint32_t driverVersion;
  uint32_t vendorID;
  uint32_t deviceID;
  uint32_t deviceType; /* 1=INTEGRATED, 2=DISCRETE, 3=VIRTUAL, 4=CPU */
  char     deviceName[256];
  uint8_t  pipelineCacheUUID[16];
  uint8_t  _rest[1024]; /* generous padding for limits + sparseProperties */
} VkPhysicalDeviceProperties;

typedef struct {
  VkFlags  queueFlags;
  uint32_t queueCount;
  uint32_t timestampValidBits;
  uint32_t minImageTransferGranularity[3];
} VkQueueFamilyProperties;

typedef struct {
  uint32_t propertyFlags;
  uint32_t heapIndex;
} VkMemoryType;

typedef struct {
  VkDeviceSize size;
  VkFlags      flags;
  uint32_t     _pad;
} VkMemoryHeap;

typedef struct {
  uint32_t     memoryTypeCount;
  VkMemoryType memoryTypes[32];
  uint32_t     memoryHeapCount;
  VkMemoryHeap memoryHeaps[16];
} VkPhysicalDeviceMemoryProperties;

typedef struct {
  VkDeviceSize size;
  VkDeviceSize alignment;
  uint32_t     memoryTypeBits;
} VkMemoryRequirements;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t queueFamilyIndex; uint32_t queueCount;
  const float *pQueuePriorities;
} VkDeviceQueueCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t queueCreateInfoCount; const VkDeviceQueueCreateInfo *pQueueCreateInfos;
  uint32_t enabledLayerCount; const char *const *ppEnabledLayerNames;
  uint32_t enabledExtensionCount; const char *const *ppEnabledExtensionNames;
  const void *pEnabledFeatures;
} VkDeviceCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  VkDeviceSize size; VkFlags usage; uint32_t sharingMode;
  uint32_t queueFamilyIndexCount; const uint32_t *pQueueFamilyIndices;
} VkBufferCreateInfo;

typedef struct {
  uint32_t width, height, depth;
} VkExtent3D;

typedef struct {
  int32_t x, y, z;
} VkOffset3D;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t imageType; uint32_t format; VkExtent3D extent;
  uint32_t mipLevels; uint32_t arrayLayers; uint32_t samples;
  uint32_t tiling; VkFlags usage; uint32_t sharingMode;
  uint32_t queueFamilyIndexCount; const uint32_t *pQueueFamilyIndices;
  uint32_t initialLayout;
} VkImageCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext;
  VkDeviceSize allocationSize; uint32_t memoryTypeIndex;
} VkMemoryAllocateInfo;

typedef struct {
  uint32_t r, g, b, a;
} VkComponentMapping;

typedef struct {
  uint32_t sType; const void *pNext;
  VkDeviceMemory memory; VkDeviceSize offset; VkDeviceSize size;
} VkMappedMemoryRange;

typedef struct {
  VkFlags aspectMask;
  uint32_t baseMipLevel, levelCount;
  uint32_t baseArrayLayer, layerCount;
} VkImageSubresourceRange;

typedef struct {
  VkFlags aspectMask;
  uint32_t mipLevel;
  uint32_t baseArrayLayer, layerCount;
} VkImageSubresourceLayers;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  VkImage image; uint32_t viewType; uint32_t format;
  VkComponentMapping components; VkImageSubresourceRange subresourceRange;
} VkImageViewCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t magFilter, minFilter, mipmapMode;
  uint32_t addressModeU, addressModeV, addressModeW;
  float mipLodBias; VkBool32 anisotropyEnable; float maxAnisotropy;
  VkBool32 compareEnable; uint32_t compareOp;
  float minLod, maxLod; uint32_t borderColor; VkBool32 unnormalizedCoordinates;
} VkSamplerCreateInfo;

typedef struct {
  VkFlags flags; uint32_t format; uint32_t samples;
  uint32_t loadOp, storeOp, stencilLoadOp, stencilStoreOp;
  uint32_t initialLayout, finalLayout;
} VkAttachmentDescription;

typedef struct {
  uint32_t attachment; uint32_t layout;
} VkAttachmentReference;

typedef struct {
  VkFlags flags; uint32_t pipelineBindPoint;
  uint32_t inputAttachmentCount; const VkAttachmentReference *pInputAttachments;
  uint32_t colorAttachmentCount; const VkAttachmentReference *pColorAttachments;
  const VkAttachmentReference *pResolveAttachments;
  const VkAttachmentReference *pDepthStencilAttachment;
  uint32_t preserveAttachmentCount; const uint32_t *pPreserveAttachments;
} VkSubpassDescription;

typedef struct {
  uint32_t srcSubpass, dstSubpass;
  VkFlags srcStageMask, dstStageMask;
  VkFlags srcAccessMask, dstAccessMask;
  VkFlags dependencyFlags;
} VkSubpassDependency;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t attachmentCount; const VkAttachmentDescription *pAttachments;
  uint32_t subpassCount; const VkSubpassDescription *pSubpasses;
  uint32_t dependencyCount; const VkSubpassDependency *pDependencies;
} VkRenderPassCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  VkRenderPass renderPass;
  uint32_t attachmentCount; const VkImageView *pAttachments;
  uint32_t width, height, layers;
} VkFramebufferCreateInfo;

typedef struct {
  uint32_t binding; uint32_t descriptorType; uint32_t descriptorCount;
  VkFlags stageFlags; const VkSampler *pImmutableSamplers;
} VkDescriptorSetLayoutBinding;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t bindingCount; const VkDescriptorSetLayoutBinding *pBindings;
} VkDescriptorSetLayoutCreateInfo;

typedef struct {
  uint32_t type; uint32_t descriptorCount;
} VkDescriptorPoolSize;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t maxSets; uint32_t poolSizeCount; const VkDescriptorPoolSize *pPoolSizes;
} VkDescriptorPoolCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext;
  VkDescriptorPool descriptorPool;
  uint32_t descriptorSetCount; const VkDescriptorSetLayout *pSetLayouts;
} VkDescriptorSetAllocateInfo;

typedef struct {
  VkSampler sampler; VkImageView imageView; uint32_t imageLayout;
} VkDescriptorImageInfo;

typedef struct {
  uint32_t sType; const void *pNext;
  VkDescriptorSet dstSet; uint32_t dstBinding; uint32_t dstArrayElement;
  uint32_t descriptorCount; uint32_t descriptorType;
  const VkDescriptorImageInfo *pImageInfo;
  const void *pBufferInfo; const void *pTexelBufferView;
} VkWriteDescriptorSet;

typedef struct {
  VkFlags stageFlags; uint32_t offset; uint32_t size;
} VkPushConstantRange;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t setLayoutCount; const VkDescriptorSetLayout *pSetLayouts;
  uint32_t pushConstantRangeCount; const VkPushConstantRange *pPushConstantRanges;
} VkPipelineLayoutCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  size_t codeSize; const uint32_t *pCode;
} VkShaderModuleCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  VkFlags stage; VkShaderModule module; const char *pName; const void *pSpecializationInfo;
} VkPipelineShaderStageCreateInfo;

typedef struct {
  uint32_t binding; uint32_t stride; uint32_t inputRate;
} VkVertexInputBindingDescription;

typedef struct {
  uint32_t location; uint32_t binding; uint32_t format; uint32_t offset;
} VkVertexInputAttributeDescription;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t vertexBindingDescriptionCount; const VkVertexInputBindingDescription *pVertexBindingDescriptions;
  uint32_t vertexAttributeDescriptionCount; const VkVertexInputAttributeDescription *pVertexAttributeDescriptions;
} VkPipelineVertexInputStateCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t topology; VkBool32 primitiveRestartEnable;
} VkPipelineInputAssemblyStateCreateInfo;

typedef struct {
  float x, y, width, height, minDepth, maxDepth;
} VkViewport;

typedef struct {
  int32_t x, y; uint32_t width, height;
} VkRect2D;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t viewportCount; const VkViewport *pViewports;
  uint32_t scissorCount; const VkRect2D *pScissors;
} VkPipelineViewportStateCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  VkBool32 depthClampEnable; VkBool32 rasterizerDiscardEnable;
  uint32_t polygonMode; VkFlags cullMode; uint32_t frontFace;
  VkBool32 depthBiasEnable; float depthBiasConstantFactor; float depthBiasClamp; float depthBiasSlopeFactor;
  float lineWidth;
} VkPipelineRasterizationStateCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t rasterizationSamples; VkBool32 sampleShadingEnable; float minSampleShading;
  const uint32_t *pSampleMask; VkBool32 alphaToCoverageEnable; VkBool32 alphaToOneEnable;
} VkPipelineMultisampleStateCreateInfo;

typedef struct {
  uint32_t failOp, passOp, depthFailOp, compareOp;
  uint32_t compareMask, writeMask, reference;
} VkStencilOpState;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  VkBool32 depthTestEnable; VkBool32 depthWriteEnable; uint32_t depthCompareOp;
  VkBool32 depthBoundsTestEnable; VkBool32 stencilTestEnable;
  VkStencilOpState front, back; float minDepthBounds, maxDepthBounds;
} VkPipelineDepthStencilStateCreateInfo;

typedef struct {
  VkBool32 blendEnable;
  uint32_t srcColorBlendFactor, dstColorBlendFactor, colorBlendOp;
  uint32_t srcAlphaBlendFactor, dstAlphaBlendFactor, alphaBlendOp;
  VkFlags colorWriteMask;
} VkPipelineColorBlendAttachmentState;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  VkBool32 logicOpEnable; uint32_t logicOp;
  uint32_t attachmentCount; const VkPipelineColorBlendAttachmentState *pAttachments;
  float blendConstants[4];
} VkPipelineColorBlendStateCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
  uint32_t stageCount; const VkPipelineShaderStageCreateInfo *pStages;
  const VkPipelineVertexInputStateCreateInfo *pVertexInputState;
  const VkPipelineInputAssemblyStateCreateInfo *pInputAssemblyState;
  const void *pTessellationState;
  const VkPipelineViewportStateCreateInfo *pViewportState;
  const VkPipelineRasterizationStateCreateInfo *pRasterizationState;
  const VkPipelineMultisampleStateCreateInfo *pMultisampleState;
  const VkPipelineDepthStencilStateCreateInfo *pDepthStencilState;
  const VkPipelineColorBlendStateCreateInfo *pColorBlendState;
  const void *pDynamicState;
  VkPipelineLayout layout; VkRenderPass renderPass; uint32_t subpass;
  VkPipeline basePipelineHandle; int32_t basePipelineIndex;
} VkGraphicsPipelineCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags; uint32_t queueFamilyIndex;
} VkCommandPoolCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext;
  VkCommandPool commandPool; uint32_t level; uint32_t commandBufferCount;
} VkCommandBufferAllocateInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags; const void *pInheritanceInfo;
} VkCommandBufferBeginInfo;

typedef union {
  float float32[4];
  struct { float depth; uint32_t stencil; } depthStencil;
} VkClearValue;

typedef struct {
  VkFlags aspectMask;
  uint32_t colorAttachment;
  VkClearValue clearValue;
} VkClearAttachment;

typedef struct {
  VkRect2D rect;
  uint32_t baseArrayLayer;
  uint32_t layerCount;
} VkClearRect;

typedef struct {
  VkFlags linearTilingFeatures;
  VkFlags optimalTilingFeatures;
  VkFlags bufferFeatures;
} VkFormatProperties;

typedef struct {
  uint32_t sType; const void *pNext;
  VkRenderPass renderPass; VkFramebuffer framebuffer; VkRect2D renderArea;
  uint32_t clearValueCount; const VkClearValue *pClearValues;
} VkRenderPassBeginInfo;

typedef struct {
  uint32_t sType; const void *pNext; VkFlags flags;
} VkFenceCreateInfo;

typedef struct {
  uint32_t sType; const void *pNext;
  uint32_t waitSemaphoreCount; const VkSemaphore *pWaitSemaphores; const VkFlags *pWaitDstStageMask;
  uint32_t commandBufferCount; const VkCommandBuffer *pCommandBuffers;
  uint32_t signalSemaphoreCount; const VkSemaphore *pSignalSemaphores;
} VkSubmitInfo;

typedef struct {
  VkDeviceSize bufferOffset;
  uint32_t bufferRowLength, bufferImageHeight;
  VkImageSubresourceLayers imageSubresource;
  VkOffset3D imageOffset;
  VkExtent3D imageExtent;
} VkBufferImageCopy;

typedef struct {
  uint32_t sType; const void *pNext;
  VkFlags srcAccessMask, dstAccessMask;
  uint32_t oldLayout, newLayout;
  uint32_t srcQueueFamilyIndex, dstQueueFamilyIndex;
  VkImage image;
  VkImageSubresourceRange subresourceRange;
} VkImageMemoryBarrier;

/* ---- Embedded Pure SPIR-V 1.0 Shaders (OpenGL 1.1 Fixed-Function Pipeline) ---- */
static const uint32_t GL_VK_VERT_SPV[188] = {
  0x07230203u, 0x00010000u, 0x00000000u, 0x00000020u, 0x00000000u, 0x00020011u, 0x00000001u, 0x0003000Eu,
  0x00000000u, 0x00000001u, 0x000B000Fu, 0x00000000u, 0x00000012u, 0x6E69616Du, 0x00000000u, 0x0000000Cu,
  0x0000000Du, 0x0000000Eu, 0x0000000Fu, 0x00000010u, 0x00000011u, 0x00050048u, 0x00000008u, 0x00000000u,
  0x0000000Bu, 0x00000000u, 0x00030047u, 0x00000008u, 0x00000002u, 0x00040047u, 0x0000000Du, 0x0000001Eu,
  0x00000000u, 0x00040047u, 0x0000000Eu, 0x0000001Eu, 0x00000001u, 0x00040047u, 0x0000000Fu, 0x0000001Eu,
  0x00000002u, 0x00040047u, 0x00000010u, 0x0000001Eu, 0x00000000u, 0x00040047u, 0x00000011u, 0x0000001Eu,
  0x00000001u, 0x00020013u, 0x00000001u, 0x00030021u, 0x00000002u, 0x00000001u, 0x00030016u, 0x00000003u,
  0x00000020u, 0x00040017u, 0x00000004u, 0x00000003u, 0x00000004u, 0x00040015u, 0x00000005u, 0x00000020u,
  0x00000001u, 0x0004002Bu, 0x00000005u, 0x00000006u, 0x00000000u, 0x0004002Bu, 0x00000003u, 0x00000007u,
  0x3F000000u, 0x0003001Eu, 0x00000008u, 0x00000004u, 0x00040020u, 0x00000009u, 0x00000003u, 0x00000008u,
  0x00040020u, 0x0000000Au, 0x00000003u, 0x00000004u, 0x00040020u, 0x0000000Bu, 0x00000001u, 0x00000004u,
  0x0004003Bu, 0x00000009u, 0x0000000Cu, 0x00000003u, 0x0004003Bu, 0x0000000Bu, 0x0000000Du, 0x00000001u,
  0x0004003Bu, 0x0000000Bu, 0x0000000Eu, 0x00000001u, 0x0004003Bu, 0x0000000Bu, 0x0000000Fu, 0x00000001u,
  0x0004003Bu, 0x0000000Au, 0x00000010u, 0x00000003u, 0x0004003Bu, 0x0000000Au, 0x00000011u, 0x00000003u,
  0x00050036u, 0x00000001u, 0x00000012u, 0x00000000u, 0x00000002u, 0x000200F8u, 0x00000013u, 0x0004003Du,
  0x00000004u, 0x00000014u, 0x0000000Du, 0x00050051u, 0x00000003u, 0x00000015u, 0x00000014u, 0x00000000u,
  0x00050051u, 0x00000003u, 0x00000016u, 0x00000014u, 0x00000001u, 0x00050051u, 0x00000003u, 0x00000017u,
  0x00000014u, 0x00000002u, 0x00050051u, 0x00000003u, 0x00000018u, 0x00000014u, 0x00000003u, 0x0004007Fu,
  0x00000003u, 0x00000019u, 0x00000016u, 0x00050081u, 0x00000003u, 0x0000001Au, 0x00000017u, 0x00000018u,
  0x00050085u, 0x00000003u, 0x0000001Bu, 0x0000001Au, 0x00000007u, 0x00070050u, 0x00000004u, 0x0000001Cu,
  0x00000015u, 0x00000019u, 0x0000001Bu, 0x00000018u, 0x00050041u, 0x0000000Au, 0x0000001Du, 0x0000000Cu,
  0x00000006u, 0x0003003Eu, 0x0000001Du, 0x0000001Cu, 0x0004003Du, 0x00000004u, 0x0000001Eu, 0x0000000Eu,
  0x0003003Eu, 0x00000010u, 0x0000001Eu, 0x0004003Du, 0x00000004u, 0x0000001Fu, 0x0000000Fu, 0x0003003Eu,
  0x00000011u, 0x0000001Fu, 0x000100FDu, 0x00010038u
};

static const uint32_t GL_VK_FRAG_SPV[355] = {
  0x07230203u, 0x00010000u, 0x00000000u, 0x00000040u, 0x00000000u, 0x00020011u, 0x00000001u, 0x0006000Bu,
  0x00000001u, 0x4C534C47u, 0x6474732Eu, 0x3035342Eu, 0x00000000u, 0x0003000Eu, 0x00000000u, 0x00000001u,
  0x0008000Fu, 0x00000004u, 0x0000001Cu, 0x6E69616Du, 0x00000000u, 0x00000017u, 0x00000018u, 0x00000019u,
  0x00030010u, 0x0000001Cu, 0x00000007u, 0x00040047u, 0x00000017u, 0x0000001Eu, 0x00000000u, 0x00040047u,
  0x00000018u, 0x0000001Eu, 0x00000001u, 0x00040047u, 0x00000019u, 0x0000001Eu, 0x00000000u, 0x00040047u,
  0x0000001Au, 0x00000022u, 0x00000000u, 0x00040047u, 0x0000001Au, 0x00000021u, 0x00000000u, 0x00030047u,
  0x00000012u, 0x00000002u, 0x00050048u, 0x00000012u, 0x00000000u, 0x00000023u, 0x00000000u, 0x00050048u,
  0x00000012u, 0x00000001u, 0x00000023u, 0x00000010u, 0x00020013u, 0x00000002u, 0x00030021u, 0x00000003u,
  0x00000002u, 0x00020014u, 0x00000004u, 0x00040015u, 0x00000005u, 0x00000020u, 0x00000001u, 0x00030016u,
  0x00000006u, 0x00000020u, 0x00040017u, 0x00000007u, 0x00000006u, 0x00000002u, 0x00040017u, 0x00000008u,
  0x00000006u, 0x00000003u, 0x00040017u, 0x00000009u, 0x00000006u, 0x00000004u, 0x0004002Bu, 0x00000005u,
  0x0000000Au, 0x00000000u, 0x0004002Bu, 0x00000005u, 0x0000000Bu, 0x00000001u, 0x0004002Bu, 0x00000006u,
  0x0000000Cu, 0x00000000u, 0x0004002Bu, 0x00000006u, 0x0000000Du, 0x3F000000u, 0x0004002Bu, 0x00000006u,
  0x0000000Eu, 0x3F800000u, 0x00090019u, 0x0000000Fu, 0x00000006u, 0x00000001u, 0x00000000u, 0x00000000u,
  0x00000000u, 0x00000001u, 0x00000000u, 0x0003001Bu, 0x00000010u, 0x0000000Fu, 0x00040020u, 0x00000011u,
  0x00000000u, 0x00000010u, 0x0004001Eu, 0x00000012u, 0x00000009u, 0x00000009u, 0x00040020u, 0x00000013u,
  0x00000009u, 0x00000012u, 0x00040020u, 0x00000014u, 0x00000009u, 0x00000009u, 0x00040020u, 0x00000015u,
  0x00000001u, 0x00000009u, 0x00040020u, 0x00000016u, 0x00000003u, 0x00000009u, 0x0004003Bu, 0x00000015u,
  0x00000017u, 0x00000001u, 0x0004003Bu, 0x00000015u, 0x00000018u, 0x00000001u, 0x0004003Bu, 0x00000016u,
  0x00000019u, 0x00000003u, 0x0004003Bu, 0x00000011u, 0x0000001Au, 0x00000000u, 0x0004003Bu, 0x00000013u,
  0x0000001Bu, 0x00000009u, 0x00050036u, 0x00000002u, 0x0000001Cu, 0x00000000u, 0x00000003u, 0x000200F8u,
  0x0000001Du, 0x0004003Du, 0x00000009u, 0x00000020u, 0x00000018u, 0x0007004Fu, 0x00000007u, 0x00000021u,
  0x00000020u, 0x00000020u, 0x00000000u, 0x00000001u, 0x0004003Du, 0x00000010u, 0x00000022u, 0x0000001Au,
  0x00050057u, 0x00000009u, 0x00000023u, 0x00000022u, 0x00000021u, 0x00050051u, 0x00000006u, 0x00000024u,
  0x00000023u, 0x00000003u, 0x000500B8u, 0x00000004u, 0x00000025u, 0x00000024u, 0x0000000Du, 0x000300F7u,
  0x0000001Fu, 0x00000000u, 0x000400FAu, 0x00000025u, 0x0000001Eu, 0x0000001Fu, 0x000200F8u, 0x0000001Eu,
  0x000100FCu, 0x000200F8u, 0x0000001Fu, 0x0004003Du, 0x00000009u, 0x00000026u, 0x00000017u, 0x00050085u,
  0x00000009u, 0x00000027u, 0x00000026u, 0x00000023u, 0x0008004Fu, 0x00000008u, 0x00000028u, 0x00000027u,
  0x00000027u, 0x00000000u, 0x00000001u, 0x00000002u, 0x00050051u, 0x00000006u, 0x00000029u, 0x00000027u,
  0x00000003u, 0x00050041u, 0x00000014u, 0x0000002Au, 0x0000001Bu, 0x0000000Au, 0x0004003Du, 0x00000009u,
  0x0000002Bu, 0x0000002Au, 0x00050041u, 0x00000014u, 0x0000002Cu, 0x0000001Bu, 0x0000000Bu, 0x0004003Du,
  0x00000009u, 0x0000002Du, 0x0000002Cu, 0x0008004Fu, 0x00000008u, 0x0000002Eu, 0x0000002Bu, 0x0000002Bu,
  0x00000000u, 0x00000001u, 0x00000002u, 0x00050051u, 0x00000006u, 0x0000002Fu, 0x0000002Bu, 0x00000003u,
  0x00050051u, 0x00000006u, 0x00000030u, 0x0000002Du, 0x00000000u, 0x00050051u, 0x00000006u, 0x00000031u,
  0x0000002Du, 0x00000001u, 0x00050051u, 0x00000006u, 0x00000032u, 0x00000020u, 0x00000002u, 0x0006000Cu,
  0x00000006u, 0x00000033u, 0x00000001u, 0x00000004u, 0x00000032u, 0x00050083u, 0x00000006u, 0x00000034u,
  0x00000033u, 0x00000030u, 0x00050085u, 0x00000006u, 0x00000035u, 0x00000034u, 0x00000031u, 0x0008000Cu,
  0x00000006u, 0x00000036u, 0x00000001u, 0x0000002Bu, 0x00000035u, 0x0000000Cu, 0x0000000Eu, 0x00050085u,
  0x00000006u, 0x00000037u, 0x00000036u, 0x0000002Fu, 0x00050083u, 0x00000006u, 0x00000038u, 0x0000000Eu,
  0x00000037u, 0x0005008Eu, 0x00000008u, 0x00000039u, 0x00000028u, 0x00000038u, 0x0005008Eu, 0x00000008u,
  0x0000003Au, 0x0000002Eu, 0x00000037u, 0x00050081u, 0x00000008u, 0x0000003Bu, 0x00000039u, 0x0000003Au,
  0x00050051u, 0x00000006u, 0x0000003Cu, 0x0000003Bu, 0x00000000u, 0x00050051u, 0x00000006u, 0x0000003Du,
  0x0000003Bu, 0x00000001u, 0x00050051u, 0x00000006u, 0x0000003Eu, 0x0000003Bu, 0x00000002u, 0x00070050u,
  0x00000009u, 0x0000003Fu, 0x0000003Cu, 0x0000003Du, 0x0000003Eu, 0x00000029u, 0x0003003Eu, 0x00000019u,
  0x0000003Fu, 0x000100FDu, 0x00010038u
};

/* ---- Vulkan Function Pointer Types ---- */
typedef void (GL_VK_CALL *PFN_vkVoid)(void);
typedef PFN_vkVoid (GL_VK_CALL *PFN_vkGetInstanceProcAddr)(VkInstance, const char *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateInstance)(const VkInstanceCreateInfo *, const void *, VkInstance *);
typedef void (GL_VK_CALL *PFN_vkDestroyInstance)(VkInstance, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkEnumeratePhysicalDevices)(VkInstance, uint32_t *, VkPhysicalDevice *);
typedef void (GL_VK_CALL *PFN_vkGetPhysicalDeviceProperties)(VkPhysicalDevice, VkPhysicalDeviceProperties *);
typedef void (GL_VK_CALL *PFN_vkGetPhysicalDeviceQueueFamilyProperties)(VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *);
typedef void (GL_VK_CALL *PFN_vkGetPhysicalDeviceMemoryProperties)(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties *);
typedef void (GL_VK_CALL *PFN_vkGetPhysicalDeviceFormatProperties)(VkPhysicalDevice, uint32_t, VkFormatProperties *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateDevice)(VkPhysicalDevice, const VkDeviceCreateInfo *, const void *, VkDevice *);
typedef void (GL_VK_CALL *PFN_vkDestroyDevice)(VkDevice, const void *);
typedef void (GL_VK_CALL *PFN_vkGetDeviceQueue)(VkDevice, uint32_t, uint32_t, VkQueue *);
typedef VkResult (GL_VK_CALL *PFN_vkDeviceWaitIdle)(VkDevice);
typedef VkResult (GL_VK_CALL *PFN_vkCreateBuffer)(VkDevice, const VkBufferCreateInfo *, const void *, VkBuffer *);
typedef void (GL_VK_CALL *PFN_vkDestroyBuffer)(VkDevice, VkBuffer, const void *);
typedef void (GL_VK_CALL *PFN_vkGetBufferMemoryRequirements)(VkDevice, VkBuffer, VkMemoryRequirements *);
typedef VkResult (GL_VK_CALL *PFN_vkBindBufferMemory)(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
typedef VkResult (GL_VK_CALL *PFN_vkCreateImage)(VkDevice, const VkImageCreateInfo *, const void *, VkImage *);
typedef void (GL_VK_CALL *PFN_vkDestroyImage)(VkDevice, VkImage, const void *);
typedef void (GL_VK_CALL *PFN_vkGetImageMemoryRequirements)(VkDevice, VkImage, VkMemoryRequirements *);
typedef VkResult (GL_VK_CALL *PFN_vkBindImageMemory)(VkDevice, VkImage, VkDeviceMemory, VkDeviceSize);
typedef VkResult (GL_VK_CALL *PFN_vkAllocateMemory)(VkDevice, const VkMemoryAllocateInfo *, const void *, VkDeviceMemory *);
typedef void (GL_VK_CALL *PFN_vkFreeMemory)(VkDevice, VkDeviceMemory, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkMapMemory)(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void **);
typedef void (GL_VK_CALL *PFN_vkUnmapMemory)(VkDevice, VkDeviceMemory);
typedef VkResult (GL_VK_CALL *PFN_vkInvalidateMappedMemoryRanges)(VkDevice, uint32_t, const VkMappedMemoryRange *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateImageView)(VkDevice, const VkImageViewCreateInfo *, const void *, VkImageView *);
typedef void (GL_VK_CALL *PFN_vkDestroyImageView)(VkDevice, VkImageView, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateSampler)(VkDevice, const VkSamplerCreateInfo *, const void *, VkSampler *);
typedef void (GL_VK_CALL *PFN_vkDestroySampler)(VkDevice, VkSampler, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateRenderPass)(VkDevice, const VkRenderPassCreateInfo *, const void *, VkRenderPass *);
typedef void (GL_VK_CALL *PFN_vkDestroyRenderPass)(VkDevice, VkRenderPass, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateFramebuffer)(VkDevice, const VkFramebufferCreateInfo *, const void *, VkFramebuffer *);
typedef void (GL_VK_CALL *PFN_vkDestroyFramebuffer)(VkDevice, VkFramebuffer, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateDescriptorSetLayout)(VkDevice, const VkDescriptorSetLayoutCreateInfo *, const void *, VkDescriptorSetLayout *);
typedef void (GL_VK_CALL *PFN_vkDestroyDescriptorSetLayout)(VkDevice, VkDescriptorSetLayout, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateDescriptorPool)(VkDevice, const VkDescriptorPoolCreateInfo *, const void *, VkDescriptorPool *);
typedef void (GL_VK_CALL *PFN_vkDestroyDescriptorPool)(VkDevice, VkDescriptorPool, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkAllocateDescriptorSets)(VkDevice, const VkDescriptorSetAllocateInfo *, VkDescriptorSet *);
typedef void (GL_VK_CALL *PFN_vkUpdateDescriptorSets)(VkDevice, uint32_t, const VkWriteDescriptorSet *, uint32_t, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreatePipelineLayout)(VkDevice, const VkPipelineLayoutCreateInfo *, const void *, VkPipelineLayout *);
typedef void (GL_VK_CALL *PFN_vkDestroyPipelineLayout)(VkDevice, VkPipelineLayout, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateShaderModule)(VkDevice, const VkShaderModuleCreateInfo *, const void *, VkShaderModule *);
typedef void (GL_VK_CALL *PFN_vkDestroyShaderModule)(VkDevice, VkShaderModule, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateGraphicsPipelines)(VkDevice, VkPipelineCache, uint32_t, const VkGraphicsPipelineCreateInfo *, const void *, VkPipeline *);
typedef void (GL_VK_CALL *PFN_vkDestroyPipeline)(VkDevice, VkPipeline, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkCreateCommandPool)(VkDevice, const VkCommandPoolCreateInfo *, const void *, VkCommandPool *);
typedef void (GL_VK_CALL *PFN_vkDestroyCommandPool)(VkDevice, VkCommandPool, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkAllocateCommandBuffers)(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
typedef VkResult (GL_VK_CALL *PFN_vkResetCommandBuffer)(VkCommandBuffer, VkFlags);
typedef VkResult (GL_VK_CALL *PFN_vkBeginCommandBuffer)(VkCommandBuffer, const VkCommandBufferBeginInfo *);
typedef VkResult (GL_VK_CALL *PFN_vkEndCommandBuffer)(VkCommandBuffer);
typedef VkResult (GL_VK_CALL *PFN_vkCreateFence)(VkDevice, const VkFenceCreateInfo *, const void *, VkFence *);
typedef void (GL_VK_CALL *PFN_vkDestroyFence)(VkDevice, VkFence, const void *);
typedef VkResult (GL_VK_CALL *PFN_vkResetFences)(VkDevice, uint32_t, const VkFence *);
typedef VkResult (GL_VK_CALL *PFN_vkWaitForFences)(VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t);
typedef VkResult (GL_VK_CALL *PFN_vkQueueSubmit)(VkQueue, uint32_t, const VkSubmitInfo *, VkFence);
typedef void (GL_VK_CALL *PFN_vkCmdBeginRenderPass)(VkCommandBuffer, const VkRenderPassBeginInfo *, uint32_t);
typedef void (GL_VK_CALL *PFN_vkCmdEndRenderPass)(VkCommandBuffer);
typedef void (GL_VK_CALL *PFN_vkCmdBindPipeline)(VkCommandBuffer, uint32_t, VkPipeline);
typedef void (GL_VK_CALL *PFN_vkCmdBindVertexBuffers)(VkCommandBuffer, uint32_t, uint32_t, const VkBuffer *, const VkDeviceSize *);
typedef void (GL_VK_CALL *PFN_vkCmdBindDescriptorSets)(VkCommandBuffer, uint32_t, VkPipelineLayout, uint32_t, uint32_t, const VkDescriptorSet *, uint32_t, const uint32_t *);
typedef void (GL_VK_CALL *PFN_vkCmdPushConstants)(VkCommandBuffer, VkPipelineLayout, VkFlags, uint32_t, uint32_t, const void *);
typedef void (GL_VK_CALL *PFN_vkCmdDraw)(VkCommandBuffer, uint32_t, uint32_t, uint32_t, uint32_t);
typedef void (GL_VK_CALL *PFN_vkCmdCopyBufferToImage)(VkCommandBuffer, VkBuffer, VkImage, uint32_t, uint32_t, const VkBufferImageCopy *);
typedef void (GL_VK_CALL *PFN_vkCmdCopyImageToBuffer)(VkCommandBuffer, VkImage, uint32_t, VkBuffer, uint32_t, const VkBufferImageCopy *);
typedef VkResult (GL_VK_CALL *PFN_vkEnumerateDeviceExtensionProperties)(VkPhysicalDevice, const char *, uint32_t *, VkExtensionProperties *);
typedef void (GL_VK_CALL *PFN_vkCmdPipelineBarrier)(VkCommandBuffer, VkFlags, VkFlags, VkFlags, uint32_t, const void *, uint32_t, const VkBufferMemoryBarrier *, uint32_t, const VkImageMemoryBarrier *);
typedef void (GL_VK_CALL *PFN_vkCmdClearAttachments)(VkCommandBuffer, uint32_t, const VkClearAttachment *, uint32_t, const VkClearRect *);

/* ---- Vertex & Batch Definitions ---- */
#define VK_GL_MAX_VTX     262144
#define VK_GL_MAX_BATCHES 16384
#define VK_GL_MAX_TEX     33 /* 0..31 user textures, 32 = 1x1 white fallback */

typedef struct {
  float x, y, z, w;
  float r, g, b, a;
  float u, v, eye_z, pad;
} VkGlVtx;

typedef struct {
  float fog_r, fog_g, fog_b, en_fog;
  float fog_start, fog_inv, pad0, pad1;
} VkGlPush;

#define VK_GL_NUM_PIPES   12 /* 0..7 tri (depth<<2|blend<<1|cull), 8..11 line (depth<<1|blend) */

typedef struct {
  int pipe_idx; /* -1=clear attachment op, 0..11=graphics pipeline */
  int tex_slot; /* 0..32 (or clear mask 1=color, 2=depth, 3=both when pipe_idx==-1) */
  uint32_t first_vtx;
  uint32_t vtx_count;
  VkGlPush pc;  /* clear color stored in fog_r/g/b when pipe_idx==-1 */
} VkGlBatch;

typedef struct {
  VkImage img;
  VkDeviceMemory mem;
  VkImageView view;
  VkDescriptorSet dset;
  int valid;
} VkGlTex;

static struct {
  int ready;
  int w, h;
  char dev_name[256];
  uint32_t dev_type;
  uint32_t vendor_id;

#if defined(_WIN32)
  HMODULE lib;
#else
  void *lib;
#endif
  PFN_vkGetInstanceProcAddr pGetInstanceProcAddr;
  PFN_vkCreateInstance pCreateInstance;
  PFN_vkDestroyInstance pDestroyInstance;
  PFN_vkEnumeratePhysicalDevices pEnumeratePhysicalDevices;
  PFN_vkGetPhysicalDeviceProperties pGetPhysicalDeviceProperties;
  PFN_vkGetPhysicalDeviceQueueFamilyProperties pGetPhysicalDeviceQueueFamilyProperties;
  PFN_vkGetPhysicalDeviceMemoryProperties pGetPhysicalDeviceMemoryProperties;
  PFN_vkGetPhysicalDeviceFormatProperties pGetPhysicalDeviceFormatProperties;
  PFN_vkEnumerateDeviceExtensionProperties pEnumerateDeviceExtensionProperties;
  PFN_vkCreateDevice pCreateDevice;
  PFN_vkDestroyDevice pDestroyDevice;
  PFN_vkGetDeviceQueue pGetDeviceQueue;
  PFN_vkDeviceWaitIdle pDeviceWaitIdle;
  PFN_vkCreateBuffer pCreateBuffer;
  PFN_vkDestroyBuffer pDestroyBuffer;
  PFN_vkGetBufferMemoryRequirements pGetBufferMemoryRequirements;
  PFN_vkBindBufferMemory pBindBufferMemory;
  PFN_vkCreateImage pCreateImage;
  PFN_vkDestroyImage pDestroyImage;
  PFN_vkGetImageMemoryRequirements pGetImageMemoryRequirements;
  PFN_vkBindImageMemory pBindImageMemory;
  PFN_vkAllocateMemory pAllocateMemory;
  PFN_vkFreeMemory pFreeMemory;
  PFN_vkMapMemory pMapMemory;
  PFN_vkUnmapMemory pUnmapMemory;
  PFN_vkInvalidateMappedMemoryRanges pInvalidateMappedMemoryRanges;
  PFN_vkCreateImageView pCreateImageView;
  PFN_vkDestroyImageView pDestroyImageView;
  PFN_vkCreateSampler pCreateSampler;
  PFN_vkDestroySampler pDestroySampler;
  PFN_vkCreateRenderPass pCreateRenderPass;
  PFN_vkDestroyRenderPass pDestroyRenderPass;
  PFN_vkCreateFramebuffer pCreateFramebuffer;
  PFN_vkDestroyFramebuffer pDestroyFramebuffer;
  PFN_vkCreateDescriptorSetLayout pCreateDescriptorSetLayout;
  PFN_vkDestroyDescriptorSetLayout pDestroyDescriptorSetLayout;
  PFN_vkCreateDescriptorPool pCreateDescriptorPool;
  PFN_vkDestroyDescriptorPool pDestroyDescriptorPool;
  PFN_vkAllocateDescriptorSets pAllocateDescriptorSets;
  PFN_vkUpdateDescriptorSets pUpdateDescriptorSets;
  PFN_vkCreatePipelineLayout pCreatePipelineLayout;
  PFN_vkDestroyPipelineLayout pDestroyPipelineLayout;
  PFN_vkCreateShaderModule pCreateShaderModule;
  PFN_vkDestroyShaderModule pDestroyShaderModule;
  PFN_vkCreateGraphicsPipelines pCreateGraphicsPipelines;
  PFN_vkDestroyPipeline pDestroyPipeline;
  PFN_vkCreateCommandPool pCreateCommandPool;
  PFN_vkDestroyCommandPool pDestroyCommandPool;
  PFN_vkAllocateCommandBuffers pAllocateCommandBuffers;
  PFN_vkResetCommandBuffer pResetCommandBuffer;
  PFN_vkBeginCommandBuffer pBeginCommandBuffer;
  PFN_vkEndCommandBuffer pEndCommandBuffer;
  PFN_vkCreateFence pCreateFence;
  PFN_vkDestroyFence pDestroyFence;
  PFN_vkResetFences pResetFences;
  PFN_vkWaitForFences pWaitForFences;
  PFN_vkQueueSubmit pQueueSubmit;
  PFN_vkCmdBeginRenderPass pCmdBeginRenderPass;
  PFN_vkCmdEndRenderPass pCmdEndRenderPass;
  PFN_vkCmdBindPipeline pCmdBindPipeline;
  PFN_vkCmdBindVertexBuffers pCmdBindVertexBuffers;
  PFN_vkCmdBindDescriptorSets pCmdBindDescriptorSets;
  PFN_vkCmdPushConstants pCmdPushConstants;
  PFN_vkCmdDraw pCmdDraw;
  PFN_vkCmdCopyBufferToImage pCmdCopyBufferToImage;
  PFN_vkCmdCopyImageToBuffer pCmdCopyImageToBuffer;
  PFN_vkCmdPipelineBarrier pCmdPipelineBarrier;
  PFN_vkCmdClearAttachments pCmdClearAttachments;

  VkInstance inst;
  VkPhysicalDevice pdev;
  VkPhysicalDeviceMemoryProperties mem_props;
  uint32_t qfam;
  VkDevice dev;
  VkQueue queue;
  VkCommandPool cmd_pool;
  VkCommandBuffer cmd_buf;
  VkCommandBuffer up_cmd;
  VkFence fence;

  VkImage col_img, dep_img;
  VkDeviceMemory col_mem, dep_mem;
  VkImageView col_view, dep_view;
  uint32_t dep_fmt;
  VkRenderPass rpass;
  VkFramebuffer fbuf;

  VkBuffer read_buf;
  VkDeviceMemory read_mem;
  int read_coherent;
  uint8_t *read_ptr;

  VkBuffer vtx_buf;
  VkDeviceMemory vtx_mem;
  VkGlVtx *vtx_ptr;

  VkSampler sampler;
  VkDescriptorSetLayout dsl;
  VkDescriptorPool dpool;
  VkPipelineLayout playout;
  VkShaderModule vs_mod, fs_mod;
  VkPipeline pipes[VK_GL_NUM_PIPES];

  VkGlTex tex[VK_GL_MAX_TEX];

  /* Frame state */
  float clear_r, clear_g, clear_b;
  uint32_t vtx_cnt;
  VkGlBatch batches[VK_GL_MAX_BATCHES];
  int batch_cnt;
} VK;

static int gl_vk_load_fn(void *dst, VkInstance inst, const char *name) {
  PFN_vkVoid p = VK.pGetInstanceProcAddr(inst, name);
  if (!p) return 0;
  memcpy(dst, &p, sizeof(p));
  return 1;
}

static int gl_vk_find_mem(uint32_t type_bits, VkFlags req) {
  for (uint32_t i = 0; i < VK.mem_props.memoryTypeCount; i++) {
    if ((type_bits & (1u << i)) && ((VK.mem_props.memoryTypes[i].propertyFlags & req) == req))
      return (int)i;
  }
  return -1;
}

static int gl_vk_stristr(const char *hay, const char *ndl) {
  if (!hay || !ndl || !ndl[0]) return 0;
  size_t nl = strlen(ndl);
  for (size_t i = 0; hay[i]; i++) {
    size_t j = 0;
    while (j < nl && hay[i + j]) {
      char a = hay[i + j], b = ndl[j];
      if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
      if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
      if (a != b) break;
      j++;
    }
    if (j == nl) return 1;
  }
  return 0;
}

static int gl_vk_create_buf(VkDeviceSize sz, VkFlags usage, VkFlags mem_flags, VkBuffer *buf, VkDeviceMemory *mem, int *out_coh) {
  VkBufferCreateInfo bi; memset(&bi, 0, sizeof(bi));
  bi.sType = 12; bi.size = sz; bi.usage = usage; bi.sharingMode = 0;
  if (VK.pCreateBuffer(VK.dev, &bi, NULL, buf) != VK_SUCCESS) return 0;
  VkMemoryRequirements mr;
  VK.pGetBufferMemoryRequirements(VK.dev, *buf, &mr);
  int mt = gl_vk_find_mem(mr.memoryTypeBits, mem_flags);
  if (mt < 0 && (mem_flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT))
    mt = gl_vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
  if (mt < 0 && (mem_flags & VK_MEMORY_PROPERTY_HOST_CACHED_BIT))
    mt = gl_vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  if (mt < 0) return 0;
  if (out_coh) *out_coh = (VK.mem_props.memoryTypes[mt].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) ? 1 : 0;
  VkMemoryAllocateInfo ai; memset(&ai, 0, sizeof(ai));
  ai.sType = 5; ai.allocationSize = mr.size; ai.memoryTypeIndex = (uint32_t)mt;
  if (VK.pAllocateMemory(VK.dev, &ai, NULL, mem) != VK_SUCCESS) return 0;
  if (VK.pBindBufferMemory(VK.dev, *buf, *mem, 0) != VK_SUCCESS) return 0;
  return 1;
}

static int gl_vk_create_img(uint32_t w, uint32_t h, uint32_t fmt, VkFlags usage, VkFlags aspect,
                            VkImage *img, VkDeviceMemory *mem, VkImageView *view) {
  VkImageCreateInfo ii; memset(&ii, 0, sizeof(ii));
  ii.sType = 14; ii.imageType = 1; ii.format = fmt;
  ii.extent.width = w; ii.extent.height = h; ii.extent.depth = 1;
  ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = 1;
  ii.tiling = 0; ii.usage = usage; ii.sharingMode = 0; ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (VK.pCreateImage(VK.dev, &ii, NULL, img) != VK_SUCCESS) return 0;
  VkMemoryRequirements mr;
  VK.pGetImageMemoryRequirements(VK.dev, *img, &mr);
  int mt = gl_vk_find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  if (mt < 0) mt = gl_vk_find_mem(mr.memoryTypeBits, 0);
  if (mt < 0) return 0;
  VkMemoryAllocateInfo ai; memset(&ai, 0, sizeof(ai));
  ai.sType = 5; ai.allocationSize = mr.size; ai.memoryTypeIndex = (uint32_t)mt;
  if (VK.pAllocateMemory(VK.dev, &ai, NULL, mem) != VK_SUCCESS) return 0;
  if (VK.pBindImageMemory(VK.dev, *img, *mem, 0) != VK_SUCCESS) return 0;
  VkImageViewCreateInfo vi; memset(&vi, 0, sizeof(vi));
  vi.sType = 15; vi.image = *img; vi.viewType = 1; vi.format = fmt;
  vi.subresourceRange.aspectMask = aspect;
  vi.subresourceRange.levelCount = 1; vi.subresourceRange.layerCount = 1;
  if (VK.pCreateImageView(VK.dev, &vi, NULL, view) != VK_SUCCESS) return 0;
  return 1;
}

static int gl_vk_upload_tex_raw(int slot, int tw, int th, const uint8_t *rgba) {
  if (!VK.ready || slot < 0 || slot >= VK_GL_MAX_TEX || tw < 1 || th < 1 || tw > 8192 || th > 8192 || !rgba) return 0;
  VK.pDeviceWaitIdle(VK.dev);
  VkGlTex *t = &VK.tex[slot];
  VkImage new_img = VK_NULL_H; VkDeviceMemory new_mem = VK_NULL_H; VkImageView new_view = VK_NULL_H;

  if (!gl_vk_create_img((uint32_t)tw, (uint32_t)th, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, &new_img, &new_mem, &new_view)) {
    if (new_view) VK.pDestroyImageView(VK.dev, new_view, NULL);
    if (new_img)  VK.pDestroyImage(VK.dev, new_img, NULL);
    if (new_mem)  VK.pFreeMemory(VK.dev, new_mem, NULL);
    return 0;
  }

  VkDeviceSize bytes = (VkDeviceSize)tw * (VkDeviceSize)th * 4u;
  VkBuffer sbuf = VK_NULL_H; VkDeviceMemory smem = VK_NULL_H;
  if (!gl_vk_create_buf(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        &sbuf, &smem, NULL)) {
    if (sbuf) VK.pDestroyBuffer(VK.dev, sbuf, NULL);
    if (smem) VK.pFreeMemory(VK.dev, smem, NULL);
    VK.pDestroyImageView(VK.dev, new_view, NULL);
    VK.pDestroyImage(VK.dev, new_img, NULL);
    VK.pFreeMemory(VK.dev, new_mem, NULL);
    return 0;
  }
  void *mp = NULL;
  if (VK.pMapMemory(VK.dev, smem, 0, bytes, 0, &mp) != VK_SUCCESS || !mp) {
    VK.pDestroyBuffer(VK.dev, sbuf, NULL);
    VK.pFreeMemory(VK.dev, smem, NULL);
    VK.pDestroyImageView(VK.dev, new_view, NULL);
    VK.pDestroyImage(VK.dev, new_img, NULL);
    VK.pFreeMemory(VK.dev, new_mem, NULL);
    return 0;
  }
  memcpy(mp, rgba, (size_t)bytes);
  VK.pUnmapMemory(VK.dev, smem);

  VK.pResetCommandBuffer(VK.up_cmd, 0);
  VkCommandBufferBeginInfo bi; memset(&bi, 0, sizeof(bi));
  bi.sType = 42; bi.flags = 1u; /* ONE_TIME_SUBMIT */
  if (VK.pBeginCommandBuffer(VK.up_cmd, &bi) != VK_SUCCESS) {
    VK.pDestroyBuffer(VK.dev, sbuf, NULL); VK.pFreeMemory(VK.dev, smem, NULL);
    VK.pDestroyImageView(VK.dev, new_view, NULL); VK.pDestroyImage(VK.dev, new_img, NULL); VK.pFreeMemory(VK.dev, new_mem, NULL);
    return 0;
  }

  VkImageMemoryBarrier b1; memset(&b1, 0, sizeof(b1));
  b1.sType = 45; b1.srcAccessMask = 0; b1.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  b1.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b1.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b1.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b1.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b1.image = new_img; b1.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  b1.subresourceRange.levelCount = 1; b1.subresourceRange.layerCount = 1;
  VK.pCmdPipelineBarrier(VK.up_cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, NULL, 0, NULL, 1, &b1);

  VkBufferImageCopy reg; memset(&reg, 0, sizeof(reg));
  reg.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  reg.imageSubresource.layerCount = 1;
  reg.imageExtent.width = (uint32_t)tw; reg.imageExtent.height = (uint32_t)th; reg.imageExtent.depth = 1;
  VK.pCmdCopyBufferToImage(VK.up_cmd, sbuf, new_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);

  VkImageMemoryBarrier b2 = b1;
  b2.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; b2.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  b2.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b2.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  VK.pCmdPipelineBarrier(VK.up_cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, NULL, 0, NULL, 1, &b2);

  VkResult sres = VK.pEndCommandBuffer(VK.up_cmd);
  int submitted = 0;
  if (sres == VK_SUCCESS) {
    VK.pResetFences(VK.dev, 1, &VK.fence);
    VkSubmitInfo si; memset(&si, 0, sizeof(si));
    si.sType = 4; si.commandBufferCount = 1; si.pCommandBuffers = &VK.up_cmd;
    sres = VK.pQueueSubmit(VK.queue, 1, &si, VK.fence);
    if (sres == VK_SUCCESS) {
      submitted = 1;
      sres = VK.pWaitForFences(VK.dev, 1, &VK.fence, VK_TRUE, ~(uint64_t)0);
    }
  }

  /* Never destroy submitted GPU resources while execution completion is uncertain */
  int safe_to_free = (!submitted || sres == VK_SUCCESS);
  if (!safe_to_free && VK.pDeviceWaitIdle && VK.pDeviceWaitIdle(VK.dev) == VK_SUCCESS) {
    safe_to_free = 1;
  }
  if (safe_to_free) {
    VK.pDestroyBuffer(VK.dev, sbuf, NULL);
    VK.pFreeMemory(VK.dev, smem, NULL);
  }
  if (sres != VK_SUCCESS) {
    if (safe_to_free) {
      VK.pDestroyImageView(VK.dev, new_view, NULL);
      VK.pDestroyImage(VK.dev, new_img, NULL);
      VK.pFreeMemory(VK.dev, new_mem, NULL);
    }
    VK.ready = 0;
    return 0;
  }

  /* Atomically swap in new image only AFTER upload succeeded (preserves old valid view on failure!) */
  VkImageView old_view = t->view; VkImage old_img = t->img; VkDeviceMemory old_mem = t->mem;
  t->img = new_img; t->mem = new_mem; t->view = new_view;
  VkDescriptorImageInfo dii; memset(&dii, 0, sizeof(dii));
  dii.sampler = VK.sampler; dii.imageView = t->view; dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  VkWriteDescriptorSet wds; memset(&wds, 0, sizeof(wds));
  wds.sType = 35; wds.dstSet = t->dset; wds.dstBinding = 0;
  wds.descriptorCount = 1; wds.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  wds.pImageInfo = &dii;
  VK.pUpdateDescriptorSets(VK.dev, 1, &wds, 0, NULL);
  if (old_view) VK.pDestroyImageView(VK.dev, old_view, NULL);
  if (old_img)  VK.pDestroyImage(VK.dev, old_img, NULL);
  if (old_mem)  VK.pFreeMemory(VK.dev, old_mem, NULL);
  t->valid = 1;
  return 1;
}

static int gl_vk_flush(uint8_t *out_rgb);

static int gl_vk_upload_tex(int slot, int tw, int th, const uint8_t *rgba) {
  if (slot < 0 || slot >= 32) return 0; /* slot 32 is reserved white fallback */
  /* Flush pending draws referencing the previous texture contents before redefining the slot */
  if (VK.batch_cnt > 0 && !gl_vk_flush(NULL)) return 0;
  return gl_vk_upload_tex_raw(slot, tw, th, rgba);
}

static void gl_vk_shutdown(void) {
  if (VK.dev) {
    if (VK.pDeviceWaitIdle) VK.pDeviceWaitIdle(VK.dev);
    for (int i = 0; i < VK_GL_MAX_TEX; i++) {
      if (VK.tex[i].view) VK.pDestroyImageView(VK.dev, VK.tex[i].view, NULL);
      if (VK.tex[i].img)  VK.pDestroyImage(VK.dev, VK.tex[i].img, NULL);
      if (VK.tex[i].mem)  VK.pFreeMemory(VK.dev, VK.tex[i].mem, NULL);
    }
    for (int i = 0; i < VK_GL_NUM_PIPES; i++) if (VK.pipes[i]) VK.pDestroyPipeline(VK.dev, VK.pipes[i], NULL);
    if (VK.vs_mod)   VK.pDestroyShaderModule(VK.dev, VK.vs_mod, NULL);
    if (VK.fs_mod)   VK.pDestroyShaderModule(VK.dev, VK.fs_mod, NULL);
    if (VK.playout)  VK.pDestroyPipelineLayout(VK.dev, VK.playout, NULL);
    if (VK.dpool)    VK.pDestroyDescriptorPool(VK.dev, VK.dpool, NULL);
    if (VK.dsl)      VK.pDestroyDescriptorSetLayout(VK.dev, VK.dsl, NULL);
    if (VK.sampler)  VK.pDestroySampler(VK.dev, VK.sampler, NULL);
    if (VK.vtx_buf)  VK.pDestroyBuffer(VK.dev, VK.vtx_buf, NULL);
    if (VK.vtx_mem)  VK.pFreeMemory(VK.dev, VK.vtx_mem, NULL);
    if (VK.read_buf) VK.pDestroyBuffer(VK.dev, VK.read_buf, NULL);
    if (VK.read_mem) VK.pFreeMemory(VK.dev, VK.read_mem, NULL);
    if (VK.fbuf)     VK.pDestroyFramebuffer(VK.dev, VK.fbuf, NULL);
    if (VK.rpass)    VK.pDestroyRenderPass(VK.dev, VK.rpass, NULL);
    if (VK.col_view) VK.pDestroyImageView(VK.dev, VK.col_view, NULL);
    if (VK.col_img)  VK.pDestroyImage(VK.dev, VK.col_img, NULL);
    if (VK.col_mem)  VK.pFreeMemory(VK.dev, VK.col_mem, NULL);
    if (VK.dep_view) VK.pDestroyImageView(VK.dev, VK.dep_view, NULL);
    if (VK.dep_img)  VK.pDestroyImage(VK.dev, VK.dep_img, NULL);
    if (VK.dep_mem)  VK.pFreeMemory(VK.dev, VK.dep_mem, NULL);
    if (VK.fence)    VK.pDestroyFence(VK.dev, VK.fence, NULL);
    if (VK.cmd_pool) VK.pDestroyCommandPool(VK.dev, VK.cmd_pool, NULL);
    VK.pDestroyDevice(VK.dev, NULL);
  }
  if (VK.inst && VK.pDestroyInstance) VK.pDestroyInstance(VK.inst, NULL);
#if defined(_WIN32)
  if (VK.lib) FreeLibrary(VK.lib);
#else
  if (VK.lib) dlclose(VK.lib);
#endif
  memset(&VK, 0, sizeof(VK));
}

static int gl_vk_init(int w, int h, const char *prefer_gpu) {
  if (VK.inst || VK.dev || VK.lib) gl_vk_shutdown();
  if (w < 1 || h < 1 || w > 16384 || h > 16384) return 0;
  memset(&VK, 0, sizeof(VK));
  VK.w = w; VK.h = h;

#if defined(_WIN32)
#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800u
#endif
  VK.lib = LoadLibraryExA("vulkan-1.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!VK.lib) return 0;
  {
    FARPROC sym = GetProcAddress(VK.lib, "vkGetInstanceProcAddr");
    if (!sym) { gl_vk_shutdown(); return 0; }
    memcpy(&VK.pGetInstanceProcAddr, &sym, sizeof(VK.pGetInstanceProcAddr));
  }
#elif defined(__APPLE__)
  VK.lib = dlopen("libvulkan.1.dylib", RTLD_LAZY | RTLD_LOCAL);
  if (!VK.lib) VK.lib = dlopen("/opt/homebrew/lib/libvulkan.1.dylib", RTLD_LAZY | RTLD_LOCAL);
  if (!VK.lib) VK.lib = dlopen("/usr/local/lib/libvulkan.1.dylib", RTLD_LAZY | RTLD_LOCAL);
  if (!VK.lib) VK.lib = dlopen("libMoltenVK.dylib", RTLD_LAZY | RTLD_LOCAL);
  if (!VK.lib) VK.lib = dlopen("/opt/homebrew/lib/libMoltenVK.dylib", RTLD_LAZY | RTLD_LOCAL);
  if (!VK.lib) VK.lib = dlopen("/usr/local/lib/libMoltenVK.dylib", RTLD_LAZY | RTLD_LOCAL);
  if (!VK.lib) return 0;
  {
    void *sym = dlsym(VK.lib, "vkGetInstanceProcAddr");
    if (!sym) { gl_vk_shutdown(); return 0; }
    memcpy(&VK.pGetInstanceProcAddr, &sym, sizeof(VK.pGetInstanceProcAddr));
  }
#else
  VK.lib = dlopen("libvulkan.so.1", RTLD_LAZY | RTLD_LOCAL);
  if (!VK.lib) VK.lib = dlopen("libvulkan.so", RTLD_LAZY | RTLD_LOCAL);
  if (!VK.lib) return 0;
  {
    void *sym = dlsym(VK.lib, "vkGetInstanceProcAddr");
    if (!sym) { gl_vk_shutdown(); return 0; }
    memcpy(&VK.pGetInstanceProcAddr, &sym, sizeof(VK.pGetInstanceProcAddr));
  }
#endif

  if (!gl_vk_load_fn(&VK.pCreateInstance, NULL, "vkCreateInstance")) { gl_vk_shutdown(); return 0; }

  VkApplicationInfo app; memset(&app, 0, sizeof(app));
  app.sType = 0; app.pApplicationName = "shimu-sgi-gl11"; app.applicationVersion = 1;
  app.pEngineName = "shimu"; app.engineVersion = 1; app.apiVersion = (1u << 22); /* VK_API_VERSION_1_0 */
  VkInstanceCreateInfo ici; memset(&ici, 0, sizeof(ici));
  ici.sType = 1; ici.pApplicationInfo = &app;
#if defined(__APPLE__)
  /* macOS Vulkan loader >= 1.3.216 requires VK_KHR_portability_enumeration (+ get_physical_device_properties2 for portability_subset) */
  {
    static const char *const port_exts2[] = { "VK_KHR_portability_enumeration", "VK_KHR_get_physical_device_properties2" };
    static const char *const port_exts1[] = { "VK_KHR_portability_enumeration" };
    ici.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = port_exts2;
    if (VK.pCreateInstance(&ici, NULL, &VK.inst) != VK_SUCCESS) {
      ici.enabledExtensionCount = 1;
      ici.ppEnabledExtensionNames = port_exts1;
      if (VK.pCreateInstance(&ici, NULL, &VK.inst) != VK_SUCCESS) {
        ici.flags = 0;
        ici.enabledExtensionCount = 0;
        ici.ppEnabledExtensionNames = NULL;
        if (VK.pCreateInstance(&ici, NULL, &VK.inst) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
      }
    }
  }
#else
  if (VK.pCreateInstance(&ici, NULL, &VK.inst) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
#endif

  int ok = 1;
  ok &= gl_vk_load_fn(&VK.pDestroyInstance, VK.inst, "vkDestroyInstance");
  ok &= gl_vk_load_fn(&VK.pEnumeratePhysicalDevices, VK.inst, "vkEnumeratePhysicalDevices");
  ok &= gl_vk_load_fn(&VK.pGetPhysicalDeviceProperties, VK.inst, "vkGetPhysicalDeviceProperties");
  ok &= gl_vk_load_fn(&VK.pGetPhysicalDeviceQueueFamilyProperties, VK.inst, "vkGetPhysicalDeviceQueueFamilyProperties");
  ok &= gl_vk_load_fn(&VK.pGetPhysicalDeviceMemoryProperties, VK.inst, "vkGetPhysicalDeviceMemoryProperties");
  (void)gl_vk_load_fn(&VK.pEnumerateDeviceExtensionProperties, VK.inst, "vkEnumerateDeviceExtensionProperties");
  ok &= gl_vk_load_fn(&VK.pCreateDevice, VK.inst, "vkCreateDevice");
  ok &= gl_vk_load_fn(&VK.pDestroyDevice, VK.inst, "vkDestroyDevice");
  ok &= gl_vk_load_fn(&VK.pGetDeviceQueue, VK.inst, "vkGetDeviceQueue");
  ok &= gl_vk_load_fn(&VK.pDeviceWaitIdle, VK.inst, "vkDeviceWaitIdle");
  ok &= gl_vk_load_fn(&VK.pCreateBuffer, VK.inst, "vkCreateBuffer");
  ok &= gl_vk_load_fn(&VK.pDestroyBuffer, VK.inst, "vkDestroyBuffer");
  ok &= gl_vk_load_fn(&VK.pGetBufferMemoryRequirements, VK.inst, "vkGetBufferMemoryRequirements");
  ok &= gl_vk_load_fn(&VK.pBindBufferMemory, VK.inst, "vkBindBufferMemory");
  ok &= gl_vk_load_fn(&VK.pCreateImage, VK.inst, "vkCreateImage");
  ok &= gl_vk_load_fn(&VK.pDestroyImage, VK.inst, "vkDestroyImage");
  ok &= gl_vk_load_fn(&VK.pGetImageMemoryRequirements, VK.inst, "vkGetImageMemoryRequirements");
  ok &= gl_vk_load_fn(&VK.pBindImageMemory, VK.inst, "vkBindImageMemory");
  ok &= gl_vk_load_fn(&VK.pAllocateMemory, VK.inst, "vkAllocateMemory");
  ok &= gl_vk_load_fn(&VK.pFreeMemory, VK.inst, "vkFreeMemory");
  ok &= gl_vk_load_fn(&VK.pMapMemory, VK.inst, "vkMapMemory");
  ok &= gl_vk_load_fn(&VK.pUnmapMemory, VK.inst, "vkUnmapMemory");
  ok &= gl_vk_load_fn(&VK.pInvalidateMappedMemoryRanges, VK.inst, "vkInvalidateMappedMemoryRanges");
  ok &= gl_vk_load_fn(&VK.pCreateImageView, VK.inst, "vkCreateImageView");
  ok &= gl_vk_load_fn(&VK.pDestroyImageView, VK.inst, "vkDestroyImageView");
  ok &= gl_vk_load_fn(&VK.pCreateSampler, VK.inst, "vkCreateSampler");
  ok &= gl_vk_load_fn(&VK.pDestroySampler, VK.inst, "vkDestroySampler");
  ok &= gl_vk_load_fn(&VK.pCreateRenderPass, VK.inst, "vkCreateRenderPass");
  ok &= gl_vk_load_fn(&VK.pDestroyRenderPass, VK.inst, "vkDestroyRenderPass");
  ok &= gl_vk_load_fn(&VK.pCreateFramebuffer, VK.inst, "vkCreateFramebuffer");
  ok &= gl_vk_load_fn(&VK.pDestroyFramebuffer, VK.inst, "vkDestroyFramebuffer");
  ok &= gl_vk_load_fn(&VK.pCreateDescriptorSetLayout, VK.inst, "vkCreateDescriptorSetLayout");
  ok &= gl_vk_load_fn(&VK.pDestroyDescriptorSetLayout, VK.inst, "vkDestroyDescriptorSetLayout");
  ok &= gl_vk_load_fn(&VK.pCreateDescriptorPool, VK.inst, "vkCreateDescriptorPool");
  ok &= gl_vk_load_fn(&VK.pDestroyDescriptorPool, VK.inst, "vkDestroyDescriptorPool");
  ok &= gl_vk_load_fn(&VK.pAllocateDescriptorSets, VK.inst, "vkAllocateDescriptorSets");
  ok &= gl_vk_load_fn(&VK.pUpdateDescriptorSets, VK.inst, "vkUpdateDescriptorSets");
  ok &= gl_vk_load_fn(&VK.pCreatePipelineLayout, VK.inst, "vkCreatePipelineLayout");
  ok &= gl_vk_load_fn(&VK.pDestroyPipelineLayout, VK.inst, "vkDestroyPipelineLayout");
  ok &= gl_vk_load_fn(&VK.pCreateShaderModule, VK.inst, "vkCreateShaderModule");
  ok &= gl_vk_load_fn(&VK.pDestroyShaderModule, VK.inst, "vkDestroyShaderModule");
  ok &= gl_vk_load_fn(&VK.pCreateGraphicsPipelines, VK.inst, "vkCreateGraphicsPipelines");
  ok &= gl_vk_load_fn(&VK.pDestroyPipeline, VK.inst, "vkDestroyPipeline");
  ok &= gl_vk_load_fn(&VK.pCreateCommandPool, VK.inst, "vkCreateCommandPool");
  ok &= gl_vk_load_fn(&VK.pDestroyCommandPool, VK.inst, "vkDestroyCommandPool");
  ok &= gl_vk_load_fn(&VK.pAllocateCommandBuffers, VK.inst, "vkAllocateCommandBuffers");
  ok &= gl_vk_load_fn(&VK.pResetCommandBuffer, VK.inst, "vkResetCommandBuffer");
  ok &= gl_vk_load_fn(&VK.pBeginCommandBuffer, VK.inst, "vkBeginCommandBuffer");
  ok &= gl_vk_load_fn(&VK.pEndCommandBuffer, VK.inst, "vkEndCommandBuffer");
  ok &= gl_vk_load_fn(&VK.pCreateFence, VK.inst, "vkCreateFence");
  ok &= gl_vk_load_fn(&VK.pDestroyFence, VK.inst, "vkDestroyFence");
  ok &= gl_vk_load_fn(&VK.pResetFences, VK.inst, "vkResetFences");
  ok &= gl_vk_load_fn(&VK.pWaitForFences, VK.inst, "vkWaitForFences");
  ok &= gl_vk_load_fn(&VK.pQueueSubmit, VK.inst, "vkQueueSubmit");
  ok &= gl_vk_load_fn(&VK.pCmdBeginRenderPass, VK.inst, "vkCmdBeginRenderPass");
  ok &= gl_vk_load_fn(&VK.pCmdEndRenderPass, VK.inst, "vkCmdEndRenderPass");
  ok &= gl_vk_load_fn(&VK.pCmdBindPipeline, VK.inst, "vkCmdBindPipeline");
  ok &= gl_vk_load_fn(&VK.pCmdBindVertexBuffers, VK.inst, "vkCmdBindVertexBuffers");
  ok &= gl_vk_load_fn(&VK.pCmdBindDescriptorSets, VK.inst, "vkCmdBindDescriptorSets");
  ok &= gl_vk_load_fn(&VK.pCmdPushConstants, VK.inst, "vkCmdPushConstants");
  ok &= gl_vk_load_fn(&VK.pCmdDraw, VK.inst, "vkCmdDraw");
  ok &= gl_vk_load_fn(&VK.pCmdCopyBufferToImage, VK.inst, "vkCmdCopyBufferToImage");
  ok &= gl_vk_load_fn(&VK.pCmdCopyImageToBuffer, VK.inst, "vkCmdCopyImageToBuffer");
  ok &= gl_vk_load_fn(&VK.pCmdPipelineBarrier, VK.inst, "vkCmdPipelineBarrier");
  ok &= gl_vk_load_fn(&VK.pCmdClearAttachments, VK.inst, "vkCmdClearAttachments");
  gl_vk_load_fn(&VK.pGetPhysicalDeviceFormatProperties, VK.inst, "vkGetPhysicalDeviceFormatProperties");
  if (!ok) { gl_vk_shutdown(); return 0; }

  uint32_t dcnt = 0;
  if (VK.pEnumeratePhysicalDevices(VK.inst, &dcnt, NULL) != VK_SUCCESS || dcnt == 0) {
    gl_vk_shutdown(); return 0;
  }
  if (dcnt > 16) dcnt = 16;
  VkPhysicalDevice pdevs[16];
  {
    VkResult eres = VK.pEnumeratePhysicalDevices(VK.inst, &dcnt, pdevs);
    if ((eres != VK_SUCCESS && eres != 5 /* VK_INCOMPLETE */) || dcnt == 0) { gl_vk_shutdown(); return 0; }
  }

  int best_score = -1;
  uint32_t best_qfam = 0;
  VkPhysicalDevice best_pd = NULL;
  VkPhysicalDeviceProperties best_props;
  memset(&best_props, 0, sizeof(best_props));

  for (uint32_t i = 0; i < dcnt; i++) {
    VkPhysicalDeviceProperties pr; memset(&pr, 0, sizeof(pr));
    VK.pGetPhysicalDeviceProperties(pdevs[i], &pr);
    uint32_t qcnt = 0;
    VK.pGetPhysicalDeviceQueueFamilyProperties(pdevs[i], &qcnt, NULL);
    if (qcnt == 0) continue;
    if (qcnt > 16) qcnt = 16;
    VkQueueFamilyProperties qps[16];
    VK.pGetPhysicalDeviceQueueFamilyProperties(pdevs[i], &qcnt, qps);
    int qidx = -1;
    for (uint32_t q = 0; q < qcnt; q++) {
      if (qps[q].queueFlags & 1u) { qidx = (int)q; break; } /* VK_QUEUE_GRAPHICS_BIT */
    }
    if (qidx < 0) continue;

    /* Prefer Discrete > Integrated > Virtual > CPU (overridable via --gpu / SHIMU_GL_GPU) */
    int sc = 10;
    if (pr.deviceType == 2u) sc = 100;      /* DISCRETE_GPU */
    else if (pr.deviceType == 1u) sc = 95;  /* INTEGRATED_GPU */
    else if (pr.deviceType == 3u) sc = 40;  /* VIRTUAL_GPU */
    else if (pr.deviceType == 4u) sc = 20;  /* CPU (Lavapipe) */
    if (prefer_gpu && prefer_gpu[0] && gl_vk_stristr(pr.deviceName, prefer_gpu)) sc += 500;
    if (sc > best_score) {
      best_score = sc; best_pd = pdevs[i]; best_qfam = (uint32_t)qidx; best_props = pr;
    }
  }
  if (!best_pd) { gl_vk_shutdown(); return 0; }

  VK.pdev = best_pd;
  VK.qfam = best_qfam;
  VK.dev_type = best_props.deviceType;
  VK.vendor_id = best_props.vendorID;
  memcpy(VK.dev_name, best_props.deviceName, sizeof(VK.dev_name) - 1);
  VK.dev_name[sizeof(VK.dev_name) - 1] = '\0';
  VK.pGetPhysicalDeviceMemoryProperties(VK.pdev, &VK.mem_props);

  float qprio = 1.0f;
  VkDeviceQueueCreateInfo qci; memset(&qci, 0, sizeof(qci));
  qci.sType = 2; qci.queueFamilyIndex = VK.qfam; qci.queueCount = 1; qci.pQueuePriorities = &qprio;
  VkDeviceCreateInfo dci; memset(&dci, 0, sizeof(dci));
  dci.sType = 3; dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
  /* Enable VK_KHR_portability_subset when offered (required by spec on MoltenVK!) */
  static const char *const dev_port_exts[] = { "VK_KHR_portability_subset" };
  if (VK.pEnumerateDeviceExtensionProperties) {
    uint32_t ecnt = 0;
    if (VK.pEnumerateDeviceExtensionProperties(VK.pdev, NULL, &ecnt, NULL) == VK_SUCCESS && ecnt > 0) {
      VkExtensionProperties *eprops = (VkExtensionProperties *)calloc(ecnt, sizeof(VkExtensionProperties));
      if (eprops) {
        if (VK.pEnumerateDeviceExtensionProperties(VK.pdev, NULL, &ecnt, eprops) == VK_SUCCESS) {
          for (uint32_t ei = 0; ei < ecnt; ei++) {
            if (strcmp(eprops[ei].extensionName, "VK_KHR_portability_subset") == 0) {
              dci.enabledExtensionCount = 1;
              dci.ppEnabledExtensionNames = dev_port_exts;
              break;
            }
          }
        }
        free(eprops);
      }
    }
  }
  if (VK.pCreateDevice(VK.pdev, &dci, NULL, &VK.dev) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
  VK.pGetDeviceQueue(VK.dev, VK.qfam, 0, &VK.queue);

  VkCommandPoolCreateInfo cpci; memset(&cpci, 0, sizeof(cpci));
  cpci.sType = 39; cpci.flags = 2u; /* RESET_COMMAND_BUFFER_BIT */ cpci.queueFamilyIndex = VK.qfam;
  if (VK.pCreateCommandPool(VK.dev, &cpci, NULL, &VK.cmd_pool) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
  VkCommandBufferAllocateInfo cbai; memset(&cbai, 0, sizeof(cbai));
  cbai.sType = 40; cbai.commandPool = VK.cmd_pool; cbai.level = 0; cbai.commandBufferCount = 2;
  VkCommandBuffer cbs[2];
  if (VK.pAllocateCommandBuffers(VK.dev, &cbai, cbs) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
  VK.cmd_buf = cbs[0]; VK.up_cmd = cbs[1];

  VkFenceCreateInfo fci; memset(&fci, 0, sizeof(fci));
  fci.sType = 8;
  if (VK.pCreateFence(VK.dev, &fci, NULL, &VK.fence) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }

  /* Offscreen color (RGBA8) + best supported depth format (D32_SFLOAT / X8_D24 / D16_UNORM / D24_S8) */
  if (!gl_vk_create_img((uint32_t)w, (uint32_t)h, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, &VK.col_img, &VK.col_mem, &VK.col_view)) {
    gl_vk_shutdown(); return 0;
  }
  VK.dep_fmt = VK_FORMAT_D16_UNORM; /* mandatory in Vulkan 1.0 */
  {
    static const uint32_t cand_fmts[] = {
      VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D16_UNORM, VK_FORMAT_D24_UNORM_S8_UINT
    };
    if (VK.pGetPhysicalDeviceFormatProperties) {
      for (int fi = 0; fi < 4; fi++) {
        VkFormatProperties fp; memset(&fp, 0, sizeof(fp));
        VK.pGetPhysicalDeviceFormatProperties(VK.pdev, cand_fmts[fi], &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
          VK.dep_fmt = cand_fmts[fi];
          break;
        }
      }
    } else {
      VK.dep_fmt = VK_FORMAT_D32_SFLOAT;
    }
  }
  if (!gl_vk_create_img((uint32_t)w, (uint32_t)h, VK.dep_fmt,
                        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                        VK_IMAGE_ASPECT_DEPTH_BIT, &VK.dep_img, &VK.dep_mem, &VK.dep_view)) {
    gl_vk_shutdown(); return 0;
  }

  /* RenderPass: LOAD/STORE color & depth so color-only clears, depth-only clears, and mid-frame flushes work identically to OpenGL */
  VkAttachmentDescription atts[2]; memset(atts, 0, sizeof(atts));
  atts[0].format = VK_FORMAT_R8G8B8A8_UNORM; atts[0].samples = 1;
  atts[0].loadOp = 0; /* LOAD */ atts[0].storeOp = 0; /* STORE */
  atts[0].stencilLoadOp = 2; atts[0].stencilStoreOp = 1;
  atts[0].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  atts[0].finalLayout   = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

  atts[1].format = VK.dep_fmt; atts[1].samples = 1;
  atts[1].loadOp = 0; /* LOAD */ atts[1].storeOp = 0; /* STORE */
  atts[1].stencilLoadOp = 2; atts[1].stencilStoreOp = 1;
  atts[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  atts[1].finalLayout   = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

  VkAttachmentReference cref; cref.attachment = 0; cref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  VkAttachmentReference dref; dref.attachment = 1; dref.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  VkSubpassDescription sp; memset(&sp, 0, sizeof(sp));
  sp.pipelineBindPoint = 0; sp.colorAttachmentCount = 1; sp.pColorAttachments = &cref;
  sp.pDepthStencilAttachment = &dref;

  VkSubpassDependency dep; memset(&dep, 0, sizeof(dep));
  dep.srcSubpass = 0; dep.dstSubpass = ~(uint32_t)0; /* VK_SUBPASS_EXTERNAL */
  dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  dep.dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
  dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  dep.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

  VkRenderPassCreateInfo rpci; memset(&rpci, 0, sizeof(rpci));
  rpci.sType = 38; rpci.attachmentCount = 2; rpci.pAttachments = atts;
  rpci.subpassCount = 1; rpci.pSubpasses = &sp;
  rpci.dependencyCount = 1; rpci.pDependencies = &dep;
  if (VK.pCreateRenderPass(VK.dev, &rpci, NULL, &VK.rpass) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }

  VkImageView fb_views[2]; fb_views[0] = VK.col_view; fb_views[1] = VK.dep_view;
  VkFramebufferCreateInfo fbci; memset(&fbci, 0, sizeof(fbci));
  fbci.sType = 37; fbci.renderPass = VK.rpass; fbci.attachmentCount = 2; fbci.pAttachments = fb_views;
  fbci.width = (uint32_t)w; fbci.height = (uint32_t)h; fbci.layers = 1;
  if (VK.pCreateFramebuffer(VK.dev, &fbci, NULL, &VK.fbuf) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }

  /* Readback staging buffer (prefer HOST_CACHED for fast CPU readback on Intel Arc!) */
  VkDeviceSize rbsz = (VkDeviceSize)w * (VkDeviceSize)h * 4u;
  if (!gl_vk_create_buf(rbsz, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
                        &VK.read_buf, &VK.read_mem, &VK.read_coherent)) { gl_vk_shutdown(); return 0; }
  void *rmap = NULL;
  /* Map VK_WHOLE_SIZE so vkInvalidateMappedMemoryRanges(VK_WHOLE_SIZE) always obeys nonCoherentAtomSize! */
  if (VK.pMapMemory(VK.dev, VK.read_mem, 0, VK_WHOLE_SIZE, 0, &rmap) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
  VK.read_ptr = (uint8_t *)rmap;

  VkDeviceSize vbsz = (VkDeviceSize)VK_GL_MAX_VTX * (VkDeviceSize)sizeof(VkGlVtx);
  if (!gl_vk_create_buf(vbsz, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        &VK.vtx_buf, &VK.vtx_mem, NULL)) { gl_vk_shutdown(); return 0; }
  void *vmap = NULL;
  if (VK.pMapMemory(VK.dev, VK.vtx_mem, 0, vbsz, 0, &vmap) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
  VK.vtx_ptr = (VkGlVtx *)vmap;

  /* Sampler (NEAREST keeps crisp retro pixel-art & checkerboard edges!) + Descriptors */
  VkSamplerCreateInfo sci; memset(&sci, 0, sizeof(sci));
  sci.sType = 31; sci.magFilter = 0; sci.minFilter = 0; sci.mipmapMode = 0;
  sci.addressModeU = 0; sci.addressModeV = 0; sci.addressModeW = 0; sci.maxLod = 1.0f;
  if (VK.pCreateSampler(VK.dev, &sci, NULL, &VK.sampler) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }

  VkDescriptorSetLayoutBinding dlb; memset(&dlb, 0, sizeof(dlb));
  dlb.binding = 0; dlb.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  dlb.descriptorCount = 1; dlb.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
  VkDescriptorSetLayoutCreateInfo dslci; memset(&dslci, 0, sizeof(dslci));
  dslci.sType = 32; dslci.bindingCount = 1; dslci.pBindings = &dlb;
  if (VK.pCreateDescriptorSetLayout(VK.dev, &dslci, NULL, &VK.dsl) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }

  VkDescriptorPoolSize dps; dps.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; dps.descriptorCount = VK_GL_MAX_TEX;
  VkDescriptorPoolCreateInfo dpci; memset(&dpci, 0, sizeof(dpci));
  dpci.sType = 33; dpci.maxSets = VK_GL_MAX_TEX; dpci.poolSizeCount = 1; dpci.pPoolSizes = &dps;
  if (VK.pCreateDescriptorPool(VK.dev, &dpci, NULL, &VK.dpool) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }

  VkDescriptorSetLayout dsls[VK_GL_MAX_TEX];
  VkDescriptorSet dsets[VK_GL_MAX_TEX];
  for (int i = 0; i < VK_GL_MAX_TEX; i++) dsls[i] = VK.dsl;
  VkDescriptorSetAllocateInfo dsai; memset(&dsai, 0, sizeof(dsai));
  dsai.sType = 34; dsai.descriptorPool = VK.dpool; dsai.descriptorSetCount = VK_GL_MAX_TEX; dsai.pSetLayouts = dsls;
  if (VK.pAllocateDescriptorSets(VK.dev, &dsai, dsets) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
  for (int i = 0; i < VK_GL_MAX_TEX; i++) VK.tex[i].dset = dsets[i];

  VkPushConstantRange pcr; pcr.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT; pcr.offset = 0; pcr.size = sizeof(VkGlPush);
  VkPipelineLayoutCreateInfo plci; memset(&plci, 0, sizeof(plci));
  plci.sType = 30; plci.setLayoutCount = 1; plci.pSetLayouts = &VK.dsl;
  plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
  if (VK.pCreatePipelineLayout(VK.dev, &plci, NULL, &VK.playout) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }

  /* Shader Modules from Embedded Pure SPIR-V 1.0 */
  VkShaderModuleCreateInfo vsci; memset(&vsci, 0, sizeof(vsci));
  vsci.sType = 16; vsci.codeSize = sizeof(GL_VK_VERT_SPV); vsci.pCode = GL_VK_VERT_SPV;
  if (VK.pCreateShaderModule(VK.dev, &vsci, NULL, &VK.vs_mod) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
  VkShaderModuleCreateInfo fsci; memset(&fsci, 0, sizeof(fsci));
  fsci.sType = 16; fsci.codeSize = sizeof(GL_VK_FRAG_SPV); fsci.pCode = GL_VK_FRAG_SPV;
  if (VK.pCreateShaderModule(VK.dev, &fsci, NULL, &VK.fs_mod) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }

  /* Build 4 Graphics Pipelines (solid+cull, solid+nocull, 2d+blend, lines+depth) */
  VkPipelineShaderStageCreateInfo stages[2]; memset(stages, 0, sizeof(stages));
  stages[0].sType = 18; stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;   stages[0].module = VK.vs_mod; stages[0].pName = "main";
  stages[1].sType = 18; stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = VK.fs_mod; stages[1].pName = "main";

  VkVertexInputBindingDescription vbd; vbd.binding = 0; vbd.stride = sizeof(VkGlVtx); vbd.inputRate = 0;
  VkVertexInputAttributeDescription vas[3];
  vas[0].location = 0; vas[0].binding = 0; vas[0].format = VK_FORMAT_R32G32B32A32_SFLOAT; vas[0].offset = 0;
  vas[1].location = 1; vas[1].binding = 0; vas[1].format = VK_FORMAT_R32G32B32A32_SFLOAT; vas[1].offset = 16;
  vas[2].location = 2; vas[2].binding = 0; vas[2].format = VK_FORMAT_R32G32B32A32_SFLOAT; vas[2].offset = 32;
  VkPipelineVertexInputStateCreateInfo vi; memset(&vi, 0, sizeof(vi));
  vi.sType = 19; vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &vbd;
  vi.vertexAttributeDescriptionCount = 3; vi.pVertexAttributeDescriptions = vas;

  VkViewport vp; vp.x = 0.0f; vp.y = 0.0f; vp.width = (float)w; vp.height = (float)h; vp.minDepth = 0.0f; vp.maxDepth = 1.0f;
  VkRect2D sc; sc.x = 0; sc.y = 0; sc.width = (uint32_t)w; sc.height = (uint32_t)h;
  VkPipelineViewportStateCreateInfo vps; memset(&vps, 0, sizeof(vps));
  vps.sType = 22; vps.viewportCount = 1; vps.pViewports = &vp; vps.scissorCount = 1; vps.pScissors = &sc;

  VkPipelineMultisampleStateCreateInfo ms; memset(&ms, 0, sizeof(ms));
  ms.sType = 24; ms.rasterizationSamples = 1;

  for (int p = 0; p < VK_GL_NUM_PIPES; p++) {
    int is_line  = (p >= 8);
    int en_depth = is_line ? (((p - 8) >> 1) & 1) : ((p >> 2) & 1);
    int en_blend = is_line ? ((p - 8) & 1) : ((p >> 1) & 1);
    int en_cull  = is_line ? 0 : (p & 1);

    VkPipelineInputAssemblyStateCreateInfo ia; memset(&ia, 0, sizeof(ia));
    ia.sType = 20;
    ia.topology = is_line ? 1u /* LINE_LIST */ : 3u /* TRIANGLE_LIST */;

    VkPipelineRasterizationStateCreateInfo rs; memset(&rs, 0, sizeof(rs));
    rs.sType = 23; rs.polygonMode = 0; /* FILL */
    /* Vertex shader flips y_vk = -y_gl to match Vulkan Y-down, preserving CCW front faces! */
    rs.cullMode = en_cull ? 2u /* BACK_BIT */ : 0u /* NONE */;
    rs.frontFace = 0u; /* VK_FRONT_FACE_COUNTER_CLOCKWISE */
    rs.lineWidth = 1.0f;

    VkPipelineDepthStencilStateCreateInfo ds; memset(&ds, 0, sizeof(ds));
    ds.sType = 25;
    ds.depthTestEnable  = en_depth ? VK_TRUE : VK_FALSE;
    ds.depthWriteEnable = en_depth ? VK_TRUE : VK_FALSE;
    ds.depthCompareOp   = 3u; /* VK_COMPARE_OP_LESS_OR_EQUAL */

    VkPipelineColorBlendAttachmentState cba; memset(&cba, 0, sizeof(cba));
    cba.colorWriteMask = 0xFu;
    if (en_blend) {
      cba.blendEnable = VK_TRUE;
      cba.srcColorBlendFactor = 6u; /* SRC_ALPHA */
      cba.dstColorBlendFactor = 7u; /* ONE_MINUS_SRC_ALPHA */
      cba.colorBlendOp = 0u; /* ADD */
      cba.srcAlphaBlendFactor = 1u; /* ONE */
      cba.dstAlphaBlendFactor = 0u; /* ZERO */
      cba.alphaBlendOp = 0u;
    }
    VkPipelineColorBlendStateCreateInfo cb; memset(&cb, 0, sizeof(cb));
    cb.sType = 26; cb.attachmentCount = 1; cb.pAttachments = &cba;

    VkGraphicsPipelineCreateInfo gpci; memset(&gpci, 0, sizeof(gpci));
    gpci.sType = 28; gpci.stageCount = 2; gpci.pStages = stages;
    gpci.pVertexInputState = &vi; gpci.pInputAssemblyState = &ia;
    gpci.pViewportState = &vps; gpci.pRasterizationState = &rs;
    gpci.pMultisampleState = &ms; gpci.pDepthStencilState = &ds;
    gpci.pColorBlendState = &cb; gpci.layout = VK.playout; gpci.renderPass = VK.rpass;
    if (VK.pCreateGraphicsPipelines(VK.dev, VK_NULL_H, 1, &gpci, NULL, &VK.pipes[p]) != VK_SUCCESS) {
      gl_vk_shutdown(); return 0;
    }
  }

  /* Transition offscreen color & depth images from UNDEFINED into attachment-optimal layouts once */
  {
    VK.pResetCommandBuffer(VK.up_cmd, 0);
    VkCommandBufferBeginInfo bi; memset(&bi, 0, sizeof(bi));
    bi.sType = 42; bi.flags = 1u;
    if (VK.pBeginCommandBuffer(VK.up_cmd, &bi) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
    VkImageMemoryBarrier bs[2]; memset(bs, 0, sizeof(bs));
    bs[0].sType = 45; bs[0].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; bs[0].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    bs[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; bs[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bs[0].image = VK.col_img; bs[0].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    bs[0].subresourceRange.levelCount = 1; bs[0].subresourceRange.layerCount = 1;
    bs[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
    bs[1].sType = 45; bs[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; bs[1].newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    bs[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; bs[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bs[1].image = VK.dep_img;
    bs[1].subresourceRange.aspectMask = (VK.dep_fmt == VK_FORMAT_D24_UNORM_S8_UINT)
      ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT) : VK_IMAGE_ASPECT_DEPTH_BIT;
    bs[1].subresourceRange.levelCount = 1; bs[1].subresourceRange.layerCount = 1;
    bs[1].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    VK.pCmdPipelineBarrier(VK.up_cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                           VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                           0, 0, NULL, 0, NULL, 2, bs);
    if (VK.pEndCommandBuffer(VK.up_cmd) != VK_SUCCESS) { gl_vk_shutdown(); return 0; }
    VK.pResetFences(VK.dev, 1, &VK.fence);
    VkSubmitInfo si; memset(&si, 0, sizeof(si));
    si.sType = 4; si.commandBufferCount = 1; si.pCommandBuffers = &VK.up_cmd;
    if (VK.pQueueSubmit(VK.queue, 1, &si, VK.fence) != VK_SUCCESS ||
        VK.pWaitForFences(VK.dev, 1, &VK.fence, VK_TRUE, ~(uint64_t)0) != VK_SUCCESS) {
      gl_vk_shutdown(); return 0;
    }
  }

  VK.ready = 1;
  /* Upload 1x1 pure-white fallback texture in slot 32 (used when GL_TEXTURE_2D is disabled!) */
  {
    static const uint8_t white4[4] = { 255, 255, 255, 255 };
    if (!gl_vk_upload_tex_raw(32, 1, 1, white4)) { gl_vk_shutdown(); return 0; }
  }
  /* Initial clean color (black) + depth (1.0) state */
  {
    VkGlBatch *b = &VK.batches[VK.batch_cnt++];
    memset(b, 0, sizeof(*b));
    b->pipe_idx = -1; b->tex_slot = 3;
    if (!gl_vk_flush(NULL)) { gl_vk_shutdown(); return 0; }
  }
  return 1;
}

static void gl_vk_clear(int mask, float cr, float cg, float cb) {
  if (!VK.ready || (mask & 3) == 0) return;
  if ((mask & 3) == 3) {
    /* Clearing both color and depth discards any pending unrendered batches from this pass */
    VK.vtx_cnt = 0;
    VK.batch_cnt = 0;
  } else if (VK.batch_cnt >= VK_GL_MAX_BATCHES) {
    if (!gl_vk_flush(NULL)) return;
  }
  VkGlBatch *b = &VK.batches[VK.batch_cnt++];
  memset(b, 0, sizeof(*b));
  b->pipe_idx = -1;
  b->tex_slot = mask & 3;
  b->pc.fog_r = cr; b->pc.fog_g = cg; b->pc.fog_b = cb;
}

static void gl_vk_push_verts(const VkGlVtx *vs, uint32_t n, int pipe_idx, int tex_slot, const VkGlPush *pc) {
  if (!VK.ready || !vs || !pc || pipe_idx < 0 || pipe_idx >= VK_GL_NUM_PIPES || n == 0 || n > VK_GL_MAX_VTX) return;
  if (n > VK_GL_MAX_VTX - VK.vtx_cnt || VK.batch_cnt >= VK_GL_MAX_BATCHES) {
    if (!gl_vk_flush(NULL)) return;
  }
  if (tex_slot < 0 || tex_slot >= 32 || !VK.tex[tex_slot].valid) tex_slot = 32;
  uint32_t first = VK.vtx_cnt;

  if (VK.batch_cnt > 0) {
    VkGlBatch *last = &VK.batches[VK.batch_cnt - 1];
    if (last->pipe_idx == pipe_idx && last->tex_slot == tex_slot &&
        memcmp(&last->pc, pc, sizeof(VkGlPush)) == 0 &&
        last->first_vtx + last->vtx_count == first) {
      memcpy(&VK.vtx_ptr[first], vs, (size_t)n * sizeof(VkGlVtx));
      VK.vtx_cnt += n;
      last->vtx_count += n;
      return;
    }
  }
  if (VK.batch_cnt < VK_GL_MAX_BATCHES) {
    memcpy(&VK.vtx_ptr[first], vs, (size_t)n * sizeof(VkGlVtx));
    VK.vtx_cnt += n;
    VkGlBatch *b = &VK.batches[VK.batch_cnt++];
    b->pipe_idx = pipe_idx; b->tex_slot = tex_slot;
    b->first_vtx = first; b->vtx_count = n; b->pc = *pc;
  }
}

static int gl_vk_flush(uint8_t *out_rgb) {
  if (!VK.ready) return 0;
  if (VK.batch_cnt == 0 && !out_rgb) return 1;
  if (VK.pResetCommandBuffer(VK.cmd_buf, 0) != VK_SUCCESS) { VK.ready = 0; return 0; }
  VkCommandBufferBeginInfo bi; memset(&bi, 0, sizeof(bi));
  bi.sType = 42; bi.flags = 1u;
  if (VK.pBeginCommandBuffer(VK.cmd_buf, &bi) != VK_SUCCESS) { VK.ready = 0; return 0; }

  if (VK.batch_cnt > 0) {
    VkRenderPassBeginInfo rpbi; memset(&rpbi, 0, sizeof(rpbi));
    rpbi.sType = 43; rpbi.renderPass = VK.rpass; rpbi.framebuffer = VK.fbuf;
    rpbi.renderArea.width = (uint32_t)VK.w; rpbi.renderArea.height = (uint32_t)VK.h;
    VK.pCmdBeginRenderPass(VK.cmd_buf, &rpbi, 0);

    VkDeviceSize zero_off = 0;
    VK.pCmdBindVertexBuffers(VK.cmd_buf, 0, 1, &VK.vtx_buf, &zero_off);

    int cur_pipe = -1, cur_tex = -1;
    for (int i = 0; i < VK.batch_cnt; i++) {
      VkGlBatch *b = &VK.batches[i];
      if (b->pipe_idx == -1) {
        VkClearAttachment cas[2];
        uint32_t nca = 0;
        if (b->tex_slot & 1) {
          memset(&cas[nca], 0, sizeof(cas[nca]));
          cas[nca].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
          cas[nca].colorAttachment = 0;
          cas[nca].clearValue.float32[0] = b->pc.fog_r;
          cas[nca].clearValue.float32[1] = b->pc.fog_g;
          cas[nca].clearValue.float32[2] = b->pc.fog_b;
          cas[nca].clearValue.float32[3] = 1.0f;
          nca++;
        }
        if (b->tex_slot & 2) {
          memset(&cas[nca], 0, sizeof(cas[nca]));
          cas[nca].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
          cas[nca].clearValue.depthStencil.depth = 1.0f;
          cas[nca].clearValue.depthStencil.stencil = 0;
          nca++;
        }
        if (nca > 0) {
          VkClearRect cr; memset(&cr, 0, sizeof(cr));
          cr.rect.width = (uint32_t)VK.w; cr.rect.height = (uint32_t)VK.h; cr.layerCount = 1;
          VK.pCmdClearAttachments(VK.cmd_buf, nca, cas, 1, &cr);
        }
        continue;
      }
      int p = (b->pipe_idx >= 0 && b->pipe_idx < VK_GL_NUM_PIPES) ? b->pipe_idx : 0;
      int ts = (b->tex_slot >= 0 && b->tex_slot < 32 && VK.tex[b->tex_slot].valid) ? b->tex_slot : 32;
      if (p != cur_pipe) {
        VK.pCmdBindPipeline(VK.cmd_buf, 0, VK.pipes[p]);
        cur_pipe = p;
      }
      if (ts != cur_tex) {
        VK.pCmdBindDescriptorSets(VK.cmd_buf, 0, VK.playout, 0, 1, &VK.tex[ts].dset, 0, NULL);
        cur_tex = ts;
      }
      VK.pCmdPushConstants(VK.cmd_buf, VK.playout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(VkGlPush), &b->pc);
      VK.pCmdDraw(VK.cmd_buf, b->vtx_count, 1, b->first_vtx, 0);
    }

    VK.pCmdEndRenderPass(VK.cmd_buf);
  }

  if (out_rgb) {
    VkImageMemoryBarrier to_src; memset(&to_src, 0, sizeof(to_src));
    to_src.sType = 45;
    to_src.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    to_src.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    to_src.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    to_src.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    to_src.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_src.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    to_src.image = VK.col_img;
    to_src.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    to_src.subresourceRange.levelCount = 1; to_src.subresourceRange.layerCount = 1;
    VK.pCmdPipelineBarrier(VK.cmd_buf, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           0, 0, NULL, 0, NULL, 1, &to_src);

    VkBufferImageCopy reg; memset(&reg, 0, sizeof(reg));
    reg.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    reg.imageSubresource.layerCount = 1;
    reg.imageExtent.width = (uint32_t)VK.w; reg.imageExtent.height = (uint32_t)VK.h; reg.imageExtent.depth = 1;
    VK.pCmdCopyImageToBuffer(VK.cmd_buf, VK.col_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK.read_buf, 1, &reg);

    VkImageMemoryBarrier to_att = to_src;
    to_att.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    to_att.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT;
    to_att.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    to_att.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    /* Spec-required TRANSFER_WRITE -> HOST_READ barrier before CPU reads readback buffer */
    VkBufferMemoryBarrier hb; memset(&hb, 0, sizeof(hb));
    hb.sType = 44; hb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; hb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    hb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; hb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hb.buffer = VK.read_buf; hb.offset = 0; hb.size = VK_WHOLE_SIZE;
    VK.pCmdPipelineBarrier(VK.cmd_buf, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_HOST_BIT,
                           0, 0, NULL, 1, &hb, 1, &to_att);
  }

  if (VK.pEndCommandBuffer(VK.cmd_buf) != VK_SUCCESS) { VK.ready = 0; return 0; }

  VK.pResetFences(VK.dev, 1, &VK.fence);
  VkSubmitInfo si; memset(&si, 0, sizeof(si));
  si.sType = 4; si.commandBufferCount = 1; si.pCommandBuffers = &VK.cmd_buf;
  VkResult sres = VK.pQueueSubmit(VK.queue, 1, &si, VK.fence);
  if (sres != VK_SUCCESS) {
    VK.ready = 0;
    return 0;
  }
  VkResult wres = VK.pWaitForFences(VK.dev, 1, &VK.fence, VK_TRUE, ~(uint64_t)0);
  if (wres != VK_SUCCESS) {
    VK.ready = 0;
    return 0;
  }

  VK.vtx_cnt = 0;
  VK.batch_cnt = 0;

  if (out_rgb) {
    if (!VK.read_coherent) {
      VkMappedMemoryRange mmr; memset(&mmr, 0, sizeof(mmr));
      mmr.sType = 6; mmr.memory = VK.read_mem; mmr.offset = 0; mmr.size = VK_WHOLE_SIZE;
      VK.pInvalidateMappedMemoryRanges(VK.dev, 1, &mmr);
    }
    /* Pack RGBA8 readback directly into true-color RGB24 output! */
    const uint8_t *src = VK.read_ptr;
    uint8_t *dst = out_rgb;
    int npix = VK.w * VK.h;
    for (int i = 0; i < npix; i++) {
      dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2];
      src += 4; dst += 3;
    }
  }
  return 1;
}

static int gl_vk_finish_frame(uint8_t *out_rgb) {
  return gl_vk_flush(out_rgb);
}

#endif /* SHIMU_SGI_GL_VK_H */
