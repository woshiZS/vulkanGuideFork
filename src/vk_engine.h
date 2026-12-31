// vulkan_guide.h : Include file for standard system include files,
// or project specific include files.

#pragma once

#include <vk_types.h>
#include <vk_descriptors.h>

struct DeletionQueue
{
	std::deque<std::function<void()>> deletors;

	void push_functions(std::function<void()>&& function)
	{
		deletors.push_back(function);
	}

	void flush()
	{
		for (auto it = deletors.rbegin(); it != deletors.rend(); ++it)
		{
			(*it)();
		}

		deletors.clear();
	}
};

struct FrameData
{
	VkCommandPool mCommandPool;
	VkCommandBuffer mCommandBuffer;
	VkSemaphore mSwapChainSemaphore;
	VkFence mRenderFence;
	DeletionQueue mDeletionQueue;
};

constexpr unsigned int FRAME_OVERLAP = 2;

class VulkanEngine {
public:

	bool _isInitialized{ false };
	int _frameNumber {0};
	bool stop_rendering{ false };
	VkExtent2D _windowExtent{ 1700 , 900 };

	struct SDL_Window* _window{ nullptr };

	static VulkanEngine& Get();

	//initializes everything in the engine
	void init();

	//shuts down the engine
	void cleanup();

	//draw loop
	void draw();

	//run main loop
	void run();

public:
	DescriptorAllocator mGlobalDescriptorAllocator;

	VkDescriptorSet mDrawImageDescriptor;
	VkDescriptorSetLayout mDrawImageDescriptorLayout;

	VkPipeline mGradientPipeline;
	VkPipelineLayout mGradientPipelineLayout;

	// immediate submit structures
	VkFence mImFence;
	VkCommandBuffer mImCommandBuffer;
	VkCommandPool mImCommandPool;

	void immediateSubmit(std::function<void(VkCommandBuffer cmd)>&& function);
private:

	void initVulkan();
	void initSwapChain();
	void initCommands();
	void initSyncStructures();
	void initDescriptors();
	void initPipelines();
	void initBackgroundPipelines();
	void initImgui();
	
	void createSwapChain(uint32_t width, uint32_t height);
	void destroySwapChain();

	FrameData& getCurrentFrame();
	
	void drawBackground(VkCommandBuffer cmd);

	// data region
	VkInstance mInstance;
	VkPhysicalDevice mPhysicalDevice;
	VkDevice mLogicalDevice;
	VkDebugUtilsMessengerEXT mDebugMessenger;
	VkSurfaceKHR mSurface;
	VkSwapchainKHR mSwapChain;
	VkFormat mSwapChainFormat;

	std::vector<VkImage> mSwapChainImages;
	std::vector<VkImageView> mSwapChainImageViews;
	VkExtent2D mSwapChainExtent;

	FrameData mFrames[FRAME_OVERLAP];
	std::vector<VkSemaphore> mRenderFinishedSemaphores;
	VkQueue mGraphicQueue;
	uint32_t mGraphicQueueFamily;
	DeletionQueue mMainDeletionQueue;
	VmaAllocator mAllocator;
	AllocatedImage mDrawImage;
	VkExtent2D mDrawExtent;
};
