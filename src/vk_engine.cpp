//> includes
#include "vk_engine.h"
#include "VkBootstrap.h"
#include <iostream>

#include <SDL.h>
#include <SDL_vulkan.h>

#include <vk_initializers.h>
#include <vk_types.h>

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

    // everything went fine
    _isInitialized = true;
}

void VulkanEngine::cleanup()
{
    if (_isInitialized) {

        SDL_DestroyWindow(_window);
    }

    // clear engine pointer
    loadedEngine = nullptr;
}

void VulkanEngine::draw()
{
    // nothing yet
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
}