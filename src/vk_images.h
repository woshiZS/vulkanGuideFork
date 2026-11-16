
#pragma once 

#include <vulkan/vulkan.h>

namespace vkutil {

	void transitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to);
	void copyImageToImage(VkCommandBuffer cmd, VkImage source, VkImage destination, VkExtent2D srcSize, VkExtent2D dstSize);
};