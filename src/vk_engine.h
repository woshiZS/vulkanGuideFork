// vulkan_guide.h : Include file for standard system include files,
// or project specific include files.

#pragma once

#include <vk_types.h>

struct FrameData
{
	VkCommandPool mCommandPool;
	VkCommandBuffer mCommandBuffer;
	VkSemaphore mSwapChainSemaphore;
	VkFence mRenderFence;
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
private:

	void initVulkan();
	void initSwapChain();
	void initCommands();
	void initSyncStructures();
	
	void createSwapChain(uint32_t width, uint32_t height);
	void destroySwapChain();

	FrameData& getCurrentFrame();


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
};
