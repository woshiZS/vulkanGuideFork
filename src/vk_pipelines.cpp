#include <vk_pipelines.h>
#include <fstream>
#include <iostream>
#include <vk_initializers.h>

namespace vkutil
{
	bool loadShaderModule(const char* filePath, VkDevice device, VkShaderModule* outShaderModule)
	{
		std::ifstream file(filePath, std::ios::ate | std::ios::binary);

		if (file.is_open() == false)
		{
			std::cerr << "Failed to load shader " << filePath << std::endl;
			return false;
		}

		// cause cursor is at the end of the file. The position is the file size.
		size_t fileSize = static_cast<size_t>(file.tellg());

		std::vector<uint32_t> buffer(fileSize / sizeof(uint32_t));

		file.seekg(0);
		file.read(reinterpret_cast<char*>(buffer.data()), fileSize);
		file.close();

		VkShaderModuleCreateInfo createInfo{};
		createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
		createInfo.pNext = nullptr;
		createInfo.codeSize = buffer.size() * sizeof(uint32_t);
		createInfo.pCode = buffer.data();

		VkShaderModule shaderModule;
		if (vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule) != VK_SUCCESS)
		{
			std::cerr << "Failed to create shader " << filePath << std::endl;
			return false;
		}
		*outShaderModule = shaderModule;
		return true;
	}
}