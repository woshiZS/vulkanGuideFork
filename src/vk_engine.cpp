//> includes
#include "vk_engine.h"
#include "VkBootstrap.h"
#define VMA_IMPLEMENTATION
#include "vk_mem_alloc.h"
#include <iostream>

#include <SDL.h>
#include <SDL_vulkan.h>

#include <vk_initializers.h>
#include <vk_images.h>
#include <vk_types.h>
#include <vk_pipelines.h>

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_vulkan.h"

#include <chrono>
#include <thread>

VulkanEngine* loadedEngine = nullptr;

VulkanEngine& VulkanEngine::Get() { return *loadedEngine; }
void VulkanEngine::init()
{
    // only one engine initialization is allowed with the application.
    assert(loadedEngine == nullptr);
    loadedEngine = this;

    // We initialize SDL and create a window with it.
    SDL_Init(SDL_INIT_VIDEO);

    SDL_WindowFlags window_flags = (SDL_WindowFlags)(SDL_WINDOW_VULKAN);

    _window = SDL_CreateWindow(
        "Vulkan Engine",
        SDL_WINDOWPOS_UNDEFINED,
        SDL_WINDOWPOS_UNDEFINED,
        _windowExtent.width,
        _windowExtent.height,
        window_flags);

    initVulkan();
    initSwapChain();
    initCommands();
    initSyncStructures();
    initDescriptors();
    initPipelines();
    initImgui();

    // everything went fine
    _isInitialized = true;
}

FrameData& VulkanEngine::getCurrentFrame()
{
    return mFrames[_frameNumber % FRAME_OVERLAP];
}

void VulkanEngine::cleanup()
{
    if (_isInitialized) {
        vkDeviceWaitIdle(mLogicalDevice);

        for (size_t i = 0; i < FRAME_OVERLAP; ++i)
        {
            vkDestroyCommandPool(mLogicalDevice, mFrames[i].mCommandPool, nullptr);
            vkDestroySemaphore(mLogicalDevice, mFrames[i].mSwapChainSemaphore, nullptr);
            vkDestroyFence(mLogicalDevice, mFrames[i].mRenderFence, nullptr);
        }

        for (size_t i = 0; i < mRenderFinishedSemaphores.size(); ++i)
        {
            vkDestroySemaphore(mLogicalDevice, mRenderFinishedSemaphores[i], nullptr);
        }

        mMainDeletionQueue.flush();

        destroySwapChain();

        vkDestroySurfaceKHR(mInstance, mSurface, nullptr);
        vkDestroyDevice(mLogicalDevice, nullptr);

        vkb::destroy_debug_utils_messenger(mInstance, mDebugMessenger);
        vkDestroyInstance(mInstance, nullptr);
        SDL_DestroyWindow(_window);
    }

    // clear engine pointer
    loadedEngine = nullptr;
}

void VulkanEngine::draw()
{
    VK_CHECK(vkWaitForFences(mLogicalDevice, 1, &getCurrentFrame().mRenderFence, true, -1));
    VK_CHECK(vkResetFences(mLogicalDevice, 1, &getCurrentFrame().mRenderFence));
    getCurrentFrame().mDeletionQueue.flush();
    uint32_t swapchainImageIndex;
    VK_CHECK(vkAcquireNextImageKHR(mLogicalDevice, mSwapChain, -1, getCurrentFrame().mSwapChainSemaphore, VK_NULL_HANDLE, &swapchainImageIndex));
    VkCommandBuffer cmd = getCurrentFrame().mCommandBuffer;
    VK_CHECK(vkResetCommandBuffer(cmd, 0));

    mDrawExtent.width = mDrawImage.mImageExtent.width;
    mDrawExtent.height = mDrawImage.mImageExtent.height;

    VkCommandBufferBeginInfo beginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    VK_CHECK(vkBeginCommandBuffer(cmd, &beginInfo));
    // start recording from now on.
    vkutil::transitionImage(cmd, mDrawImage.mImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    
    drawBackground(cmd);

    // transite the image to transfer source layout
    vkutil::transitionImage(cmd, mDrawImage.mImage, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    
    vkutil::transitionImage(cmd, mSwapChainImages[swapchainImageIndex], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    vkutil::copyImageToImage(cmd, mDrawImage.mImage, mSwapChainImages[swapchainImageIndex], mDrawExtent, mSwapChainExtent);

    vkutil::transitionImage(cmd, mSwapChainImages[swapchainImageIndex], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    VK_CHECK(vkEndCommandBuffer(cmd));

    // construct submit info2
    VkCommandBufferSubmitInfo cmdInfo = vkinit::command_buffer_submit_info(cmd);
    VkSemaphoreSubmitInfo waitInfo = vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT_KHR, getCurrentFrame().mSwapChainSemaphore);
    VkSemaphoreSubmitInfo signalInfo = vkinit::semaphore_submit_info(VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, mRenderFinishedSemaphores[swapchainImageIndex]);
    
    VkSubmitInfo2 submitInfo = vkinit::submit_info(&cmdInfo, &signalInfo, &waitInfo);

    VK_CHECK(vkQueueSubmit2(mGraphicQueue, 1, &submitInfo, getCurrentFrame().mRenderFence));

    // present the image
    VkPresentInfoKHR presentInfo{ .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    presentInfo.pNext = nullptr;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &mSwapChain;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &mRenderFinishedSemaphores[swapchainImageIndex];
    presentInfo.pImageIndices = &swapchainImageIndex;

    VK_CHECK(vkQueuePresentKHR(mGraphicQueue, &presentInfo));

    ++_frameNumber;
}

void VulkanEngine::run()
{
    SDL_Event e;
    bool bQuit = false;

    // main loop
    while (!bQuit) {
        // Handle events on queue
        while (SDL_PollEvent(&e) != 0) {
            // close the window when user alt-f4s or clicks the X button
            fmt::println("Recieved input event type {}", e.type);
            if (e.type == SDL_QUIT)
                bQuit = true;

            if (e.type == SDL_WINDOWEVENT) {
                if (e.window.event == SDL_WINDOWEVENT_MINIMIZED) {
                    stop_rendering = true;
                }
                if (e.window.event == SDL_WINDOWEVENT_RESTORED) {
                    stop_rendering = false;
                }
            }
        }

        // do not draw if we are minimized
        if (stop_rendering) {
            // throttle the speed to avoid the endless spinning
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        draw();
    }
}

void VulkanEngine::initVulkan()
{
    // may add instance layer extension later.
    vkb::InstanceBuilder instanceBuilder;
    instanceBuilder
        .set_app_name("Vulkan PlayGround")
        .set_engine_name("Jason Engine")
        .require_api_version(1, 4, 0);
#if defined(_DEBUG)
    instanceBuilder.enable_validation_layers().use_default_debug_messenger();
#endif // defined(_DEBUG)
    auto instanceRet = instanceBuilder.build();

    if (!instanceRet)
    {
        std::cerr << "Failed to create vulkan Instance!";
        return;
    }

    vkb::Instance vkbInstance = instanceRet.value();

    mInstance = vkbInstance.instance;
    mDebugMessenger = vkbInstance.debug_messenger;

    // create surface and pick physical device
    SDL_Vulkan_CreateSurface(_window, mInstance, &mSurface);

    vkb::PhysicalDeviceSelector physicalDeviceSelector{ vkbInstance };

    // add features
    VkPhysicalDeviceVulkan13Features features13{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    features13.dynamicRendering = true;
    features13.synchronization2 = true;

    VkPhysicalDeviceVulkan12Features features12{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    features12.bufferDeviceAddress = true;
    features12.descriptorIndexing = true;

    vkb::PhysicalDevice vkbPhyDevice = physicalDeviceSelector.set_minimum_version(1, 3).set_required_features_13(features13)
        .set_required_features_12(features12).set_surface(mSurface).select().value();

    mPhysicalDevice = vkbPhyDevice.physical_device;

    // create logical device
    vkb::DeviceBuilder deviceBuilder{ vkbPhyDevice };
    vkb::Device vkbDevice = deviceBuilder.build().value();
    mLogicalDevice = vkbDevice.device;

    mGraphicQueue = vkbDevice.get_queue(vkb::QueueType::graphics).value();
    mGraphicQueueFamily = vkbDevice.get_queue_index(vkb::QueueType::graphics).value();

    // init the memory allocator
    VmaAllocatorCreateInfo allocInfo{};
    allocInfo.physicalDevice = mPhysicalDevice;
    allocInfo.device = mLogicalDevice;
    allocInfo.instance = mInstance;
    allocInfo.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    vmaCreateAllocator(&allocInfo, &mAllocator);

    mMainDeletionQueue.push_functions([&]()
        {
            vmaDestroyAllocator(mAllocator);
        }
    );
}

void VulkanEngine::initSwapChain()
{
    createSwapChain(_windowExtent.width, _windowExtent.height);

    VkExtent3D drawImageExtent = { _windowExtent.width, _windowExtent.height, 1 };
    mDrawImage.mImageFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    mDrawImage.mImageExtent = drawImageExtent;

    VkImageUsageFlags drawImageUsages{};
    drawImageUsages |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    drawImageUsages |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    drawImageUsages |= VK_IMAGE_USAGE_STORAGE_BIT;
    drawImageUsages |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    VkImageCreateInfo imageInfo = vkinit::image_create_info(mDrawImage.mImageFormat, drawImageUsages, drawImageExtent);
    
    // allocate image using vma
    VmaAllocationCreateInfo vmaInfo{};
    vmaInfo.usage = VMA_MEMORY_USAGE_GPU_ONLY; // gpu read/write fastest.
    vmaInfo.requiredFlags = VkMemoryPropertyFlags(VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    vmaCreateImage(mAllocator, &imageInfo, &vmaInfo, &mDrawImage.mImage, &mDrawImage.mAllocation, nullptr);

    VkImageViewCreateInfo imageViewInfo = vkinit::imageview_create_info(mDrawImage.mImageFormat, mDrawImage.mImage, VK_IMAGE_ASPECT_COLOR_BIT);

    VK_CHECK(vkCreateImageView(mLogicalDevice, &imageViewInfo, nullptr, &mDrawImage.mImageView));

    mMainDeletionQueue.push_functions([&]()
        {
            vkDestroyImageView(mLogicalDevice, mDrawImage.mImageView, nullptr);
            vmaDestroyImage(mAllocator, mDrawImage.mImage, mDrawImage.mAllocation);
        }
    );


}

void VulkanEngine::initCommands() 
{
    VkCommandPoolCreateInfo commandPoolInfo = vkinit::command_pool_create_info(mGraphicQueueFamily, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT);

    for (size_t i = 0; i < FRAME_OVERLAP; ++i)
    {
        VK_CHECK(vkCreateCommandPool(mLogicalDevice, &commandPoolInfo, nullptr, &mFrames[i].mCommandPool));

        VkCommandBufferAllocateInfo cmdAllocInfo = vkinit::command_buffer_allocate_info(mFrames[i].mCommandPool, 1);

        VK_CHECK(vkAllocateCommandBuffers(mLogicalDevice, &cmdAllocInfo, &mFrames[i].mCommandBuffer));
    }

    VK_CHECK(vkCreateCommandPool(mLogicalDevice, &commandPoolInfo, nullptr, &mImCommandPool));

    VkCommandBufferAllocateInfo cmdAllocInfo = vkinit::command_buffer_allocate_info(mImCommandPool, 1);

    VK_CHECK(vkAllocateCommandBuffers(mLogicalDevice, &cmdAllocInfo, &mImCommandBuffer));

    mMainDeletionQueue.push_functions([&]()
        {
            vkDestroyCommandPool(mLogicalDevice, mImCommandPool, nullptr);
        }
    );
}

void VulkanEngine::initSyncStructures() 
{
    VkFenceCreateInfo fenceInfo = vkinit::fence_create_info(VK_FENCE_CREATE_SIGNALED_BIT);
    VkSemaphoreCreateInfo semaphoreInfo = vkinit::semaphore_create_info();

    for (size_t i = 0; i < FRAME_OVERLAP; ++i)
    {
        VK_CHECK(vkCreateFence(mLogicalDevice, &fenceInfo, nullptr, &mFrames[i].mRenderFence));
        VK_CHECK(vkCreateSemaphore(mLogicalDevice, &semaphoreInfo, nullptr, &mFrames[i].mSwapChainSemaphore));
    }
    // create swapchain wait semaphores.
    mRenderFinishedSemaphores.resize(mSwapChainImages.size());
    for (size_t i = 0; i < mRenderFinishedSemaphores.size(); ++i)
    {
        VK_CHECK(vkCreateSemaphore(mLogicalDevice, &semaphoreInfo, nullptr, &mRenderFinishedSemaphores[i]));
    }

    VK_CHECK(vkCreateFence(mLogicalDevice, &fenceInfo, nullptr, &mImFence));

    mMainDeletionQueue.push_functions([&]() { vkDestroyFence(mLogicalDevice, mImFence, nullptr); });
}

void VulkanEngine::initDescriptors()
{
    std::vector<DescriptorAllocator::PollSizeRatio> sizes
    {
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1.f}
    };

    mGlobalDescriptorAllocator.initPool(mLogicalDevice, 10, sizes);

    {
        DescriptorLayoutBuilder builder;
        builder.addBinding(0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
        mDrawImageDescriptorLayout = builder.build(mLogicalDevice, VK_SHADER_STAGE_COMPUTE_BIT, nullptr, 0);
    }

    mDrawImageDescriptor = mGlobalDescriptorAllocator.allocate(mLogicalDevice, mDrawImageDescriptorLayout);

    VkDescriptorImageInfo imageInfo{};
    imageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    imageInfo.imageView = mDrawImage.mImageView;

    VkWriteDescriptorSet drawImageWrite{};
    drawImageWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    drawImageWrite.pNext = nullptr;

    drawImageWrite.dstBinding = 1;
    drawImageWrite.dstSet = mDrawImageDescriptor;
    drawImageWrite.descriptorCount = 1;
    drawImageWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    drawImageWrite.pImageInfo = &imageInfo;

    vkUpdateDescriptorSets(mLogicalDevice, 1, &drawImageWrite, 0, nullptr);

    mMainDeletionQueue.push_functions(
[&]()
{
    mGlobalDescriptorAllocator.destroyPool(mLogicalDevice);
    vkDestroyDescriptorSetLayout(mLogicalDevice, mDrawImageDescriptorLayout, nullptr);
}
);
}

void VulkanEngine::initPipelines()
{
    initBackgroundPipelines();
}

void VulkanEngine::initBackgroundPipelines()
{
    VkPipelineLayoutCreateInfo computeLayout{};
    computeLayout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    computeLayout.pNext = nullptr;
    computeLayout.setLayoutCount = 1;
    computeLayout.pSetLayouts = &mDrawImageDescriptorLayout;
    VK_CHECK(vkCreatePipelineLayout(mLogicalDevice, &computeLayout, nullptr, &mGradientPipelineLayout));

    VkShaderModule computeShader;
    if (!vkutil::loadShaderModule("shaders/gradient.comp.spv", mLogicalDevice, &computeShader))
    {
        fmt::print("Error when building the compute shader.\n");
    }

    VkPipelineShaderStageCreateInfo stageInfo{};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.pNext = nullptr;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = computeShader;
    stageInfo.pName = "main";

    VkComputePipelineCreateInfo computePipelineCreateInfo{};
    computePipelineCreateInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    computePipelineCreateInfo.pNext = nullptr;
    computePipelineCreateInfo.layout = mGradientPipelineLayout;
    computePipelineCreateInfo.stage = stageInfo;

    VK_CHECK(vkCreateComputePipelines(mLogicalDevice, VK_NULL_HANDLE, 1, &computePipelineCreateInfo, nullptr, &mGradientPipeline));

    vkDestroyShaderModule(mLogicalDevice, computeShader, nullptr);

    mMainDeletionQueue.push_functions([&]()
        {
            vkDestroyPipelineLayout(mLogicalDevice, mGradientPipelineLayout, nullptr);
            vkDestroyPipeline(mLogicalDevice, mGradientPipeline, NULL);
        }
    );
}

void VulkanEngine::createSwapChain(uint32_t width, uint32_t height)
{
    vkb::SwapchainBuilder swapChainBuilder{ mPhysicalDevice, mLogicalDevice, mSurface };

    mSwapChainFormat = VK_FORMAT_R8G8B8A8_UNORM;

    vkb::Swapchain vkbSwapChain = swapChainBuilder
        .set_desired_format(VkSurfaceFormatKHR{ .format = mSwapChainFormat, .colorSpace = VK_COLORSPACE_SRGB_NONLINEAR_KHR })
        .set_desired_present_mode(VK_PRESENT_MODE_FIFO_RELAXED_KHR)
        .set_desired_extent(width, height)
        .add_image_usage_flags(VK_IMAGE_USAGE_TRANSFER_DST_BIT)
        .build()
        .value();

    mSwapChainExtent = vkbSwapChain.extent;
    mSwapChain = vkbSwapChain.swapchain;
    mSwapChainImages = vkbSwapChain.get_images().value();
    mSwapChainImageViews = vkbSwapChain.get_image_views().value();
}

void VulkanEngine::destroySwapChain()
{
    for (size_t i = 0; i < mSwapChainImageViews.size(); ++i)
    {
        vkDestroyImageView(mLogicalDevice, mSwapChainImageViews[i], nullptr);
    }

    vkDestroySwapchainKHR(mLogicalDevice, mSwapChain, nullptr);
}

void VulkanEngine::drawBackground(VkCommandBuffer cmd)
{
    VkClearColorValue clearValue;
    float flash = std::abs(std::sin(_frameNumber / 120.f));
    clearValue = { {0.f, 0.f, flash, 1.f} };

    VkImageSubresourceRange clearRange = vkinit::image_subresource_range(VK_IMAGE_ASPECT_COLOR_BIT);

    // clear image
    // vkCmdClearColorImage(cmd, mDrawImage.mImage, VK_IMAGE_LAYOUT_GENERAL, &clearValue, 1, &clearRange);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mGradientPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mGradientPipelineLayout, 0, 1, &mDrawImageDescriptor, 0, nullptr);
    vkCmdDispatch(cmd, std::ceil(mDrawExtent.width / 16.0), std::ceil(mDrawExtent.height / 16.0), 1);
}

void VulkanEngine::immediateSubmit(std::function<void(VkCommandBuffer cmd)> && function)
{
    VK_CHECK(vkResetFences(mLogicalDevice, 1, &mImFence));
    VK_CHECK(vkResetCommandBuffer(mImCommandBuffer, 0));

    VkCommandBuffer cmd = mImCommandBuffer;
    VkCommandBufferBeginInfo beginInfo = vkinit::command_buffer_begin_info(VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);

    VK_CHECK(vkBeginCommandBuffer(cmd, &beginInfo));

    function(cmd);

    VK_CHECK(vkEndCommandBuffer(cmd));

    VkCommandBufferSubmitInfo cmdInfo = vkinit::command_buffer_submit_info(cmd);
    VkSubmitInfo2 submit = vkinit::submit_info(&cmdInfo, nullptr, nullptr);

    // todo: execute this on another queue.
    VK_CHECK(vkQueueSubmit2(mGraphicQueue, 1, &submit, mImFence));

    VK_CHECK(vkWaitForFences(mLogicalDevice, 1, &mImFence, true, 9999999999));
}

void VulkanEngine::initImgui()
{
    VkDescriptorPoolSize poolSizes[] = {
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000},
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
        { VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
    };
    VkDescriptorPoolCreateInfo poolInfo;
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.pNext = nullptr;
    poolInfo.poolSizeCount = static_cast<uint32_t>(std::size(poolSizes));
    poolInfo.pPoolSizes = poolSizes;
    poolInfo.maxSets = 1000;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;

    VkDescriptorPool imguiPool;
    VK_CHECK(vkCreateDescriptorPool(mLogicalDevice, &poolInfo, nullptr, &imguiPool));
}