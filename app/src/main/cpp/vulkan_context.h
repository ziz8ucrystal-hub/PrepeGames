#pragma once
#include <vulkan/vulkan.h>
#include <android/native_window.h>
#include <android/asset_manager.h>
#include <vector>
#include <string>

struct VulkanBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
};

struct VulkanImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t mipLevels = 1;
    uint32_t layers = 1;
    VkFormat format = VK_FORMAT_UNDEFINED;
};

class VulkanContext {
public:
    bool init(ANativeWindow* window, AAssetManager* assetMgr);
    void recreateSwapchain(ANativeWindow* window, uint32_t w, uint32_t h);
    void cleanup();

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags props) const;
    VulkanBuffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props) const;
    void destroyBuffer(VulkanBuffer& buf) const;
    void copyBuffer(VkBuffer src, VkBuffer dst, VkDeviceSize size) const;

    VulkanImage createImage(uint32_t w, uint32_t h, uint32_t mips, uint32_t layers,
                            VkFormat fmt, VkImageUsageFlags usage, VkImageCreateFlags flags = 0) const;
    VkImageView createImageView(VkImage img, VkFormat fmt, VkImageAspectFlags aspect,
                                uint32_t mips = 1, uint32_t layers = 1,
                                VkImageViewType viewType = VK_IMAGE_VIEW_TYPE_2D) const;
    VkSampler createSampler(VkFilter magFilter, VkFilter minFilter, VkSamplerAddressMode addr,
                            float maxAniso = 1.0f, uint32_t mips = 1) const;
    void destroyImage(VulkanImage& img) const;

    VkCommandBuffer beginSingleTimeCommands() const;
    void endSingleTimeCommands(VkCommandBuffer cmd) const;

    void transitionImageLayout(VkCommandBuffer cmd, VkImage img, VkImageLayout oldLayout,
                               VkImageLayout newLayout, uint32_t mips = 1, uint32_t layers = 1,
                               VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT) const;
    void generateMipmaps(VkCommandBuffer cmd, VkImage img, VkFormat fmt,
                         uint32_t w, uint32_t h, uint32_t mipLevels, uint32_t layers = 1) const;

    VkShaderModule loadShaderModule(const std::string& assetPath) const;

    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily = 0;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swapchainFormat = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D swapchainExtent{0, 0};
    std::vector<VkImage> swapchainImages;
    std::vector<VkImageView> swapchainViews;
    VkRenderPass swapchainRenderPass = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> swapchainFramebuffers;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    AAssetManager* assets = nullptr;
    float maxAnisotropy = 1.0f;

private:
    bool createSwapchainObjects(uint32_t w, uint32_t h);
    void destroySwapchainObjects();
};
