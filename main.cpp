#include <glm/matrix.hpp>
#define STB_IMAGE_IMPLEMENTATION
#define GLFW_INCLUDE_VULKAN
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_RADIANS
#include <GLFW/glfw3.h>
#include <iostream>
#include <vector>
#include <array>
#include <cstring>
#include "headers/loadshader.hpp" 
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include "stb_image.h"
constexpr int MAX_FRAMES_IN_FLIGHT = 2;
constexpr uint32_t MAX_OBJECTS = 10;
float jumpStrength = 10.0f;
float velocityY = 0.0f;
bool isGrounded = true;
#define FOV 45.0f
glm::vec3 groundSize(15.0f, 0.2f, 15.0f);
float gravity = 7.0f;
glm::vec3 globalLightDirection = glm::vec3(-0.2f,-1.0f, -0.3f);
struct UBO{
	glm::mat4 mvp;
	glm::mat4 worldModel;
	glm::vec4 colorTint;
  alignas(16) glm::vec3 lightDir;
  alignas(16) glm::vec3 viewPos;
};
uint32_t findMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties){
  VkPhysicalDeviceMemoryProperties memProperties;
  vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);
  for(uint32_t i =0;i<memProperties.memoryTypeCount;i++){
    if((typeFilter & (1 << i)) && (memProperties.memoryTypes[i].propertyFlags & properties) == properties){
      return i;
    }
  }
  std::cout << "Could not find memory type needed for VBO memory allocation\n";
  return 0;
}
bool framebufferResized = false;
void framebuffer_size_callback(GLFWwindow* window, int width, int height){
  framebufferResized = true;
}
void createBuffer(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkDeviceSize size,
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags properties,
    VkBuffer& buffer,
    VkDeviceMemory& bufferMemory 
    ){
  VkBufferCreateInfo bufferCreateInfo{
    .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
    .size = size,
    .usage = usage,
    .sharingMode = VK_SHARING_MODE_EXCLUSIVE
  };
  vkCreateBuffer(device, &bufferCreateInfo, nullptr, &buffer);
  VkMemoryRequirements memoryRequirements;
  vkGetBufferMemoryRequirements(device, buffer, &memoryRequirements);
  VkMemoryAllocateInfo allocateInfo{
    .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = memoryRequirements.size,
      .memoryTypeIndex = findMemoryType(physicalDevice, memoryRequirements.memoryTypeBits, 
          properties)
  };
  vkAllocateMemory(device, &allocateInfo, nullptr, &bufferMemory);
  vkBindBufferMemory(device, buffer, bufferMemory, 0);
}
void copyBuffer(
    VkDevice device,
    VkCommandPool pool,
    VkQueue queue,
    VkBuffer srcBuffer,
    VkBuffer dstBuffer,
    VkDeviceSize size
    ){
  VkCommandBufferAllocateInfo allocInfo{
    .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
    .commandPool = pool,
    .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
    .commandBufferCount = 1
  };
  VkCommandBuffer copyCmd;
  vkAllocateCommandBuffers(device, &allocInfo, &copyCmd);
  VkCommandBufferBeginInfo beginInfo{
    .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
    .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
  };
  vkBeginCommandBuffer(copyCmd, &beginInfo);
  VkBufferCopy copyRegion{
    .srcOffset = 0,
      .dstOffset = 0,
      .size = size
  };
  vkCmdCopyBuffer(copyCmd, srcBuffer, dstBuffer, 1, &copyRegion);
  vkEndCommandBuffer(copyCmd);
  VkCommandBufferSubmitInfo cmdSubmit{
    .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
      .commandBuffer = copyCmd,
  };
  VkSubmitInfo2 submitInfo{
    .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
      .commandBufferInfoCount = 1,
      .pCommandBufferInfos = &cmdSubmit
  };
  vkQueueSubmit2(queue, 1, &submitInfo, VK_NULL_HANDLE);
  vkQueueWaitIdle(queue);
  vkFreeCommandBuffers(device, pool, 1, &copyCmd);
}
VkShaderModule createShaderModule(VkDevice device, const std::vector<char>& code){
  std::vector<char> paddedCode = code;
  while(paddedCode.size() % 4 != 0)
    paddedCode.push_back(0);
  VkShaderModuleCreateInfo createInfo{
    .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize = paddedCode.size(),
      .pCode = reinterpret_cast<const uint32_t*>(paddedCode.data())
  };
  VkShaderModule shaderModule;
  if(vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule) != VK_SUCCESS)
    std::cout << "Could not load Shader!\n";
  else
   std::cout << "Loaded SPV Shader!\n";
  return shaderModule;
}
float yaw = -90.0f;
float pitch = 0.0f;
float lastX = 400.0f;
float lastY = 300.0f;
bool firstMouse = true;
glm::vec3 cameraForward(2.0f, 0.0f, 2.5f);
glm::vec3 cameraRight(-2.5f, 0.0f, 2.0f);

void mouse_callback(GLFWwindow* window, double xposIn, double yposIn){
	float xpos = static_cast<float>(xposIn);
	float ypos = static_cast<float>(yposIn);
	if(firstMouse){
		lastX = xpos;
		lastY = ypos;
		firstMouse = false;
	}
	float xOffset = xpos - lastX;
	float yOffset = lastY - ypos;
	lastX = xpos;
	lastY = ypos;
	const float sensitivity = 0.1f;
	xOffset *= sensitivity;
	yOffset *= sensitivity;
	yaw += xOffset;
	pitch += yOffset;
	//pitch = glm::clamp(pitch, -89.0f, 89.0f);
	glm::vec3 front;
	front.x = cos(glm::radians(yaw)) * cos(glm::radians(pitch));
	front.y = sin(glm::radians(pitch));
	front.z = sin(glm::radians(yaw)) * cos(glm::radians(pitch));
	cameraForward = glm::normalize(front);
}
int main(){
  glfwInit();
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
 GLFWwindow* window = glfwCreateWindow(1600, 900, "Vulkan", nullptr, nullptr);
 glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
 glfwSetCursorPosCallback(window, mouse_callback);
 glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
  VkApplicationInfo appInfo{
    .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
    .pNext = nullptr,
    .pApplicationName = "Vulkan",
    .applicationVersion = VK_MAKE_VERSION(1,0,0),
    .pEngineName = "No Engine",
    .engineVersion = VK_MAKE_VERSION(1,0,0),
    .apiVersion = VK_API_VERSION_1_3
  };
  uint32_t glfwExtensionCount = 0;
  const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
  const std::vector<const char*> validationLayers = {
    "VK_LAYER_KHRONOS_validation"
  };
	// SEPARATION
	int texWidth, texHeight, texChannels;
	uint8_t* textureData = stbi_load("monkey.png", &texWidth, &texHeight, &texChannels, STBI_rgb_alpha);
	if(textureData == NULL)
		std::cout << "Could not load texture\n";
	else
		std::cout << "Loaded Texture: " << texHeight << "x"<<texWidth<<"\n";
  VkInstanceCreateInfo instanceCreateInfo{
    .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
    .pNext = nullptr,
    .pApplicationInfo = &appInfo,
    .enabledLayerCount = static_cast<uint32_t>(validationLayers.size()),
    .ppEnabledLayerNames = validationLayers.data(),
    .enabledExtensionCount = glfwExtensionCount,
    .ppEnabledExtensionNames = glfwExtensions
  };
  VkInstance instance;
  if(vkCreateInstance(&instanceCreateInfo, nullptr, &instance) != VK_SUCCESS)
    std::cerr << "Could not create Vulkan Instance\n";
  else
   std::cout << "Created Vulkan Instance\n";

  VkSurfaceKHR surface;
  if(glfwCreateWindowSurface(instance, window,nullptr, &surface) != VK_SUCCESS)
    std::cerr << "Could not create VkSurfaceKHR!\n";
  else
   std::cout << "Created Vulkan Surface!\n";
  uint32_t physicalDeviceCount = 0;
  VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
  vkEnumeratePhysicalDevices(instance, &physicalDeviceCount, nullptr);
  std::vector<VkPhysicalDevice> physicalDevices(physicalDeviceCount);
  vkEnumeratePhysicalDevices(instance, &physicalDeviceCount, physicalDevices.data());
  uint32_t physicalDeviceIndex = 0;
  physicalDevice = physicalDevices[physicalDeviceIndex];
  VkPhysicalDeviceProperties physicalDeviceProperties;
  vkGetPhysicalDeviceProperties(physicalDevice, &physicalDeviceProperties);
  std::cout << "Using GPU " << physicalDeviceIndex << ": " << physicalDeviceProperties.deviceName << "\n";
  uint32_t queueFamilyCount = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, nullptr);
  std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
  vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &queueFamilyCount, queueFamilies.data());
  int queueFamilyIndex = -1;
  for(int i=0;i<queueFamilyCount;i++){
    if(queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT){
      VkBool32 presentSupport = VK_FALSE;
      vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, i, surface, &presentSupport);
      if(presentSupport){
        queueFamilyIndex = i;
        break;
      }
    }
  }
  if(queueFamilyIndex == -1)
    std::cerr << "Could not find an appropriate queue family!\n";
  else
   std::cout << "Found Queue Family: " << queueFamilyIndex << "\n";
  // Logical Device
  float queuePriority = 1.0f;
  VkDeviceQueueCreateInfo queueCreateInfo{
    .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .queueFamilyIndex = static_cast<uint32_t>(queueFamilyIndex),
      .queueCount = 1,
      .pQueuePriorities = &queuePriority

  };
  VkPhysicalDeviceVulkan13Features features13{
    .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
      .pNext = nullptr,
      .dynamicRendering = VK_TRUE
  };
  const std::vector<const char*> deviceExtensions = {
    "VK_KHR_swapchain",
  };
  VkPhysicalDeviceDynamicRenderingFeatures dynamicRenderingFeatures {
    .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
      .pNext = nullptr,
      .dynamicRendering = VK_TRUE
  };
  VkPhysicalDeviceSynchronization2Features sync2Features {
    .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES,
      .pNext = &dynamicRenderingFeatures,
      .synchronization2 = VK_TRUE
  };
  VkDeviceCreateInfo deviceCreateInfo{
    .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .pNext = &sync2Features,
      .flags = 0,
      .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &queueCreateInfo,
      .enabledLayerCount = 0,
      .ppEnabledLayerNames = nullptr,
      .enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size()),
      .ppEnabledExtensionNames = deviceExtensions.data(),
      .pEnabledFeatures = nullptr
  };
  VkDevice device;
  if(vkCreateDevice(physicalDevice, &deviceCreateInfo, nullptr, &device) != VK_SUCCESS)
    std::cerr << "Could not create logical device!\n";
  else
   std::cout << "Created Logical Device!\n";
  VkQueue graphicsQueue;
  vkGetDeviceQueue(device, queueFamilyIndex, 0, &graphicsQueue);
	VkSwapchainKHR swapchain;

	int width, height;
	glfwGetFramebufferSize(window, &width, &height);
VkSurfaceCapabilitiesKHR surfaceCapabilities;
  vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice, surface, &surfaceCapabilities);
  VkSwapchainCreateInfoKHR swapchainCreateInfo{
    .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
    .pNext = nullptr,
    .surface = surface,
    .minImageCount = surfaceCapabilities.minImageCount +1,
    .imageFormat = VK_FORMAT_B8G8R8A8_SRGB,
    .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
    .imageExtent =  surfaceCapabilities.currentExtent,
    .imageArrayLayers = 1,
    .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
    .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
    .queueFamilyIndexCount = 0,
    .pQueueFamilyIndices = nullptr,
    .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
    .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
    .presentMode = VK_PRESENT_MODE_FIFO_KHR,
    .clipped = VK_TRUE,
    .oldSwapchain = VK_NULL_HANDLE
  };
	std::cout << "Swapchain present mode: " << swapchainCreateInfo.presentMode << "\n";
  if(vkCreateSwapchainKHR(device, &swapchainCreateInfo, nullptr, &swapchain) == VK_SUCCESS)
		std::cout << "Swapchain Created\n";
		else
			std::cout << "Could not create Swapchain!\n";
uint32_t imageCount;
  vkGetSwapchainImagesKHR(device, swapchain, &imageCount, nullptr);
  std::vector<VkImage> swapchainImages(imageCount);
  vkGetSwapchainImagesKHR(device, swapchain, &imageCount, swapchainImages.data());
  std::vector<VkImageView> swapchainImageViews(swapchainImages.size());
  for(size_t i =0;i<swapchainImages.size();i++){
    VkImageViewCreateInfo createInfo{
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = swapchainImages[i],
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = VK_FORMAT_B8G8R8A8_SRGB,
      .components = {
        .r = VK_COMPONENT_SWIZZLE_IDENTITY,
        .g = VK_COMPONENT_SWIZZLE_IDENTITY,
        .b = VK_COMPONENT_SWIZZLE_IDENTITY,
        .a = VK_COMPONENT_SWIZZLE_IDENTITY,
      },
      .subresourceRange = {
        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1
      },
    };
    if(vkCreateImageView(device, &createInfo, nullptr, &swapchainImageViews[i]) != VK_SUCCESS){
      std::cerr << "Could not create Image Views!"; break;
    }
    else
     std::cout << "Created Image Views for Image Buffer: " + std::to_string(i)+ "\n";
  }
  VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
	VkImageView depthImageView;
  VkImageCreateInfo depthImageInfo {
    .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
    .imageType = VK_IMAGE_TYPE_2D,
    .format = depthFormat,
    .extent = { surfaceCapabilities.currentExtent.width, surfaceCapabilities.currentExtent.height, 1},
    .mipLevels = 1,
    .arrayLayers = 1,
    .samples = VK_SAMPLE_COUNT_1_BIT,
    .tiling = VK_IMAGE_TILING_OPTIMAL,
    .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
    .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
  };
  VkImage depthImage;
  vkCreateImage(device, &depthImageInfo, nullptr, &depthImage);
  VkMemoryRequirements depthMemReqs;
  vkGetImageMemoryRequirements(device, depthImage, &depthMemReqs);
  VkMemoryAllocateInfo depthAllocInfo{
    .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = depthMemReqs.size,
      .memoryTypeIndex = findMemoryType(physicalDevice, depthMemReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
  };
  VkDeviceMemory depthImageMemory;
  vkAllocateMemory(device, &depthAllocInfo, nullptr, &depthImageMemory);
  vkBindImageMemory(device, depthImage, depthImageMemory, 0);
  VkImageViewCreateInfo depthViewCreateInfo{
    .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = depthImage,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = depthFormat,
      .subresourceRange = {
        .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1
      }
  };
  vkCreateImageView(device, &depthViewCreateInfo, nullptr, &depthImageView);



  VkShaderModule vertex = createShaderModule(device, readShader("/home/paaji/project/vulkan/vertex.spv"));
  VkShaderModule fragment = createShaderModule(device, readShader("/home/paaji/project/vulkan/fragment.spv"));
	VkDescriptorSetLayoutBinding uboLayoutBinding{
		.binding = 0,
		.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
		.descriptorCount = 1,
		.stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
		.pImmutableSamplers = nullptr
	};
	VkDescriptorSetLayoutCreateInfo UBOLayoutCreateInfo{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = 1,
		.pBindings = &uboLayoutBinding
	};
	VkDescriptorSetLayout descriptorSetLayout;
	if(vkCreateDescriptorSetLayout(device, &UBOLayoutCreateInfo, nullptr, &descriptorSetLayout) == VK_SUCCESS)
		std::cout << "Created Descriptor Set Layout\n";
	else
		std::cout << "Could not create Descriptor set layout\n";
	std::vector<VkDescriptorSetLayout> layouts(MAX_FRAMES_IN_FLIGHT, descriptorSetLayout);
	std::vector<VkDescriptorSet> descriptorSets(MAX_FRAMES_IN_FLIGHT);
	VkImageCreateInfo textureCreateInfo{
		.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
		.pNext = nullptr,
		.imageType = VK_IMAGE_TYPE_2D,
		.format = VK_FORMAT_B8G8R8A8_SRGB,
		.extent = {
			.width = static_cast<uint32_t>(texWidth),
			.height = static_cast<uint32_t>(texHeight),
			.depth = 1
		},
		.mipLevels = 1,
		.arrayLayers = 1,
		.samples = VK_SAMPLE_COUNT_1_BIT,
		.tiling = VK_IMAGE_TILING_OPTIMAL,
		.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE,
		.queueFamilyIndexCount = 0,
		.pQueueFamilyIndices = nullptr,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
	};
	VkImage textureImage;
	if(vkCreateImage(device, &textureCreateInfo, nullptr, &textureImage) == VK_SUCCESS)
		std::cout << "Created Texture Image\n";
	else
		std::cout << "Could not create texture image\n";
	VkMemoryRequirements textureMemRequirements;
	vkGetImageMemoryRequirements(device, textureImage, &textureMemRequirements);
	VkMemoryAllocateInfo textureMemAllocInfo{
		.sType =VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
		.allocationSize = textureMemRequirements.size,
		.memoryTypeIndex = findMemoryType(physicalDevice, textureMemRequirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
	};
	VkDeviceMemory textureMemory;
	if(vkAllocateMemory(device, &textureMemAllocInfo, nullptr, &textureMemory) == VK_SUCCESS)
		std::cout << "Allocated Texture Memory: " << textureMemRequirements.size << " bytes\n";
		else
			std::cout << "Could not allocate texture memory\n";
	vkBindImageMemory(device, textureImage, textureMemory, 0);
	VkImageView textureImageView;
	VkImageViewCreateInfo textureImageViewCreateInfo{
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.pNext = nullptr,
		.image = textureImage,
		.viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = VK_FORMAT_B8G8R8A8_SRGB,
		.components =  VK_COMPONENT_SWIZZLE_IDENTITY,
		.subresourceRange = {
			.aspectMask= VK_IMAGE_ASPECT_COLOR_BIT,
			.baseMipLevel = 0,
			.levelCount = 1,
			.baseArrayLayer = 0,
			.layerCount = 1
		}
	};
	if(vkCreateImageView(device, &textureImageViewCreateInfo, nullptr, &textureImageView) == VK_SUCCESS)
		std::cout << "Created Texture Image View\n";
		else
			std::cout << "Could not create texture image view\n";
	VkSampler textureSampler;
	VkSamplerCreateInfo textureSamplerCreateInfo{
		.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
		.pNext = nullptr,
		.magFilter = VK_FILTER_LINEAR,
		.minFilter = VK_FILTER_LINEAR,
		.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
		.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
		.mipLodBias = 0.0f,
		.anisotropyEnable = VK_FALSE,
		.maxAnisotropy = 0.0f,
		.compareEnable = VK_FALSE,
		.compareOp = VK_COMPARE_OP_NEVER,
		.minLod = 0.0f,
		.maxLod = 0.0f,
		.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
		.unnormalizedCoordinates = VK_FALSE
	};
	if(vkCreateSampler(device, &textureSamplerCreateInfo, nullptr, &textureSampler) == VK_SUCCESS)
		std::cout << "Created Texture Sampler\n";
	else
		std::cout << "Could not create texture sampler\n";
  VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo{
    .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .setLayoutCount = 1,
      .pSetLayouts = &descriptorSetLayout,
      .pushConstantRangeCount = 0,
      .pPushConstantRanges = nullptr
  };

  VkPipelineLayout pipelineLayout; // this is the shader side
  if(vkCreatePipelineLayout(device, &pipelineLayoutCreateInfo, nullptr, &pipelineLayout)!=VK_SUCCESS)
    std::cerr << "Could not create pipeline layout\n";
  else
   std::cout << "Created Pipeline Layout\n";
  VkVertexInputBindingDescription inputDescription{
    .binding = 0,
    .stride = sizeof(float) * 9,
    .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
  };
  std::array<VkVertexInputAttributeDescription, 3> inputAttributeDescriptions;
  inputAttributeDescriptions[0].binding = 0;
  inputAttributeDescriptions[0].location = 0;
  inputAttributeDescriptions[0].format= VK_FORMAT_R32G32B32_SFLOAT;
  inputAttributeDescriptions[0].offset = 0;

 inputAttributeDescriptions[1].binding = 0;
  inputAttributeDescriptions[1].location = 1;
  inputAttributeDescriptions[1].format= VK_FORMAT_R32G32B32_SFLOAT;
  inputAttributeDescriptions[1].offset = 3 * sizeof(float);

 inputAttributeDescriptions[2].binding = 0;
  inputAttributeDescriptions[2].location = 2;
  inputAttributeDescriptions[2].format= VK_FORMAT_R32G32B32_SFLOAT;
  inputAttributeDescriptions[2].offset = 6 * sizeof(float);

  VkPipelineVertexInputStateCreateInfo vertexInputInfo{
    .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .vertexBindingDescriptionCount = 1, // stride, per vertex vs per instance
      .pVertexBindingDescriptions = &inputDescription,
      .vertexAttributeDescriptionCount = static_cast<uint32_t>(inputAttributeDescriptions.size()), // glVertexAttribPointer. first vec3 position, then vec3 normal, etc.
      .pVertexAttributeDescriptions = inputAttributeDescriptions.data()

  }; // how to interpret the VBO -> glVertexAttribPointer
  VkPipelineInputAssemblyStateCreateInfo inputAssembly{
    .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,  
      .primitiveRestartEnable = VK_FALSE
  }; // topology connector -> glDrawArrays first parameter
  VkPipelineShaderStageCreateInfo shaderStages[2] = {
    {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .stage = VK_SHADER_STAGE_VERTEX_BIT,
      .module = vertex,
      .pName = "main"
    },
    {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
      .module = fragment,
      .pName = "main"
    }
  };
  VkViewport viewport{
    .x = 0.0f,
      .y = 0.0f,
      .width = 1600.0f,
      .height = 900.0f,
      .minDepth = 0.0f,
      .maxDepth = 1.0f
  };
  VkRect2D scissor{
    .offset = {0,0},
      .extent = {1600, 900}
  };
  VkPipelineViewportStateCreateInfo viewportState{
    .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .viewportCount = 1,
      .pViewports = &viewport,
      .scissorCount = 1,
      .pScissors = &scissor
  };
  VkPipelineRasterizationStateCreateInfo rasterizationState {
    .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .depthClampEnable = VK_FALSE,
      .rasterizerDiscardEnable = VK_FALSE,
      .polygonMode = VK_POLYGON_MODE_FILL,
      .cullMode = VK_CULL_MODE_NONE,
      .frontFace = VK_FRONT_FACE_CLOCKWISE,
      .depthBiasEnable = VK_FALSE,
      .lineWidth = 1.0f
  };
  VkPipelineMultisampleStateCreateInfo multisampling {
    .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
      .sampleShadingEnable  = VK_FALSE
  };
  VkPipelineColorBlendAttachmentState blendAttachment {
    .blendEnable = VK_FALSE,
      .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
  };
  VkPipelineColorBlendStateCreateInfo colorBlend{
    .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .pNext = nullptr,
      .flags = 0,
      .logicOpEnable = VK_FALSE,
      .attachmentCount = 1,
      .pAttachments = &blendAttachment
  };
  VkPipelineDepthStencilStateCreateInfo depthStencilState{
    .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
      .depthTestEnable = VK_TRUE,
      .depthWriteEnable = VK_TRUE,
      .depthCompareOp = VK_COMPARE_OP_LESS,
      .depthBoundsTestEnable = VK_FALSE,
      .stencilTestEnable = VK_FALSE
  };
  VkFormat colorAttachmentFormat = VK_FORMAT_B8G8R8A8_SRGB;
  VkPipelineRenderingCreateInfo renderingCreateInfo{
    .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
      .pNext = nullptr,
      .colorAttachmentCount = 1,
      .pColorAttachmentFormats = &colorAttachmentFormat,
        .depthAttachmentFormat = VK_FORMAT_D32_SFLOAT
  };
  VkGraphicsPipelineCreateInfo pipelineCreateInfo {
    .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .pNext = &renderingCreateInfo,
      .flags = 0,
      .stageCount = 2,
      .pStages = shaderStages,
      .pVertexInputState = &vertexInputInfo,
      .pInputAssemblyState = &inputAssembly,
      .pViewportState = &viewportState,
      .pRasterizationState = &rasterizationState,
      .pMultisampleState = &multisampling,
      .pDepthStencilState = &depthStencilState,
      .pColorBlendState = &colorBlend,
      .pDynamicState = nullptr,
      .layout = pipelineLayout,
      .renderPass = VK_NULL_HANDLE,
      .subpass = 0,
      .basePipelineHandle = VK_NULL_HANDLE,
      .basePipelineIndex = -1
  };
  VkPipeline pipeline;
  if(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineCreateInfo, nullptr, &pipeline) != VK_SUCCESS)
    std::cerr << "Could not create graphics pipeline\n";
  else
   std::cout << "Created Graphics Pipeline\n";
  //created pipeline
  VkCommandPool pool;
  VkCommandPoolCreateInfo poolCreateInfo{
    .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
      .queueFamilyIndex = static_cast<uint32_t>(queueFamilyIndex)
  };
  if(vkCreateCommandPool(device, &poolCreateInfo, nullptr, &pool) != VK_SUCCESS)
    std::cerr << "could not create command pool\n";
  else 
    std::cout << "Created Command Pool\n";
// Stride = 9 floats (Position: 3, Normal: 3, Color: 3)
std::vector<float> vertices = {
    // Positions          // Normals            // Colors
    // Front face (+Z)
    -0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,  0.95f, 0.35f, 0.25f, // 0
     0.5f, -0.5f,  0.5f,   0.0f,  0.0f,  1.0f,  0.98f, 0.55f, 0.20f, // 1
     0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,  0.95f, 0.75f, 0.30f, // 2
    -0.5f,  0.5f,  0.5f,   0.0f,  0.0f,  1.0f,  0.90f, 0.40f, 0.45f, // 3

    // Back face (-Z)
     0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,  0.15f, 0.65f, 0.75f, // 4
    -0.5f, -0.5f, -0.5f,   0.0f,  0.0f, -1.0f,  0.10f, 0.35f, 0.65f, // 5
    -0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,  0.20f, 0.45f, 0.85f, // 6
     0.5f,  0.5f, -0.5f,   0.0f,  0.0f, -1.0f,  0.25f, 0.85f, 0.80f, // 7

    // Left face (-X)
    -0.5f, -0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,  0.10f, 0.35f, 0.65f, // 8
    -0.5f, -0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,  0.95f, 0.35f, 0.25f, // 9
    -0.5f,  0.5f,  0.5f,  -1.0f,  0.0f,  0.0f,  0.90f, 0.40f, 0.45f, // 10
    -0.5f,  0.5f, -0.5f,  -1.0f,  0.0f,  0.0f,  0.20f, 0.45f, 0.85f, // 11

    // Right face (+X)
     0.5f, -0.5f,  0.5f,   1.0f,  0.0f,  0.0f,  0.98f, 0.55f, 0.20f, // 12
     0.5f, -0.5f, -0.5f,   1.0f,  0.0f,  0.0f,  0.15f, 0.65f, 0.75f, // 13
     0.5f,  0.5f, -0.5f,   1.0f,  0.0f,  0.0f,  0.25f, 0.85f, 0.80f, // 14
     0.5f,  0.5f,  0.5f,   1.0f,  0.0f,  0.0f,  0.95f, 0.75f, 0.30f, // 15

    // Top face (+Y)
    -0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,  0.90f, 0.40f, 0.45f, // 16
     0.5f,  0.5f,  0.5f,   0.0f,  1.0f,  0.0f,  0.95f, 0.75f, 0.30f, // 17
     0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,  0.25f, 0.85f, 0.80f, // 18
    -0.5f,  0.5f, -0.5f,   0.0f,  1.0f,  0.0f,  0.20f, 0.45f, 0.85f, // 19

    // Bottom face (-Y)
    -0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,  0.10f, 0.35f, 0.65f, // 20
     0.5f, -0.5f, -0.5f,   0.0f, -1.0f,  0.0f,  0.15f, 0.65f, 0.75f, // 21
     0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,  0.98f, 0.55f, 0.20f, // 22
    -0.5f, -0.5f,  0.5f,   0.0f, -1.0f,  0.0f,  0.95f, 0.35f, 0.25f  // 23
};

std::vector<uint32_t> indices = {
     0,  1,  2,   2,  3,  0, // Front
     4,  5,  6,   6,  7,  4, // Back
     8,  9, 10,  10, 11,  8, // Left
    12, 13, 14,  14, 15, 12, // Right
    16, 17, 18,  18, 19, 16, // Top
    20, 21, 22,  22, 23, 20  // Bottom
};
  VkDeviceSize vertexBufferSize = sizeof(float) * vertices.size();
  VkDeviceSize indexBufferSize = sizeof(uint32_t) * indices.size(); 
  VkDeviceSize totalBufferSize = vertexBufferSize + indexBufferSize;
  VkBuffer stagingBuffer;
  VkDeviceMemory stagingMemory;
  createBuffer(device, physicalDevice, totalBufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stagingBuffer, stagingMemory);
  void* data;
  vkMapMemory(device, stagingMemory,0,totalBufferSize, 0, &data);
  memcpy(data, vertices.data(), (size_t)vertexBufferSize);
  memcpy(static_cast<char*>(data) + vertexBufferSize, indices.data(), (size_t)indexBufferSize);
  vkUnmapMemory(device, stagingMemory); // staging buffer, living on DRAM
  // now creating the fast vram buffer
  VkBuffer buffer;
  VkDeviceMemory bufferMemory;
  createBuffer(
      device, physicalDevice, totalBufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
      | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, buffer, bufferMemory
      );

  copyBuffer(device, pool, graphicsQueue, stagingBuffer,  buffer, totalBufferSize);
  vkDestroyBuffer(device, stagingBuffer, nullptr);
  vkFreeMemory(device, stagingMemory, nullptr);
  float currentTime, lastTime= glfwGetTime(), deltaTime;
  float time = 0.0f;
  std::vector<VkCommandBuffer> commandBuffers(MAX_FRAMES_IN_FLIGHT);
  VkCommandBufferAllocateInfo cmdAllocInfo{
    .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = MAX_FRAMES_IN_FLIGHT
  };
  vkAllocateCommandBuffers(device, &cmdAllocInfo, commandBuffers.data());
  std::vector<VkSemaphore> imageAvailableSemaphores(MAX_FRAMES_IN_FLIGHT);
  std::vector<VkSemaphore> renderFinishedSemaphores(swapchainImages.size());
  std::vector<VkFence> inFlightFences(MAX_FRAMES_IN_FLIGHT);

  VkSemaphoreCreateInfo semaphoreInfo{
    .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO
  };
  VkFenceCreateInfo fenceInfo{
    .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
      .flags = VK_FENCE_CREATE_SIGNALED_BIT
  };
  for(int i=0;i<MAX_FRAMES_IN_FLIGHT;i++){
    vkCreateSemaphore(device, &semaphoreInfo, nullptr, &imageAvailableSemaphores[i]);
    vkCreateFence(device, &fenceInfo, nullptr, &inFlightFences[i]);
  }
	for(size_t i=0;i<swapchainImages.size();i++){
		vkCreateSemaphore(device, &semaphoreInfo, nullptr, &renderFinishedSemaphores[i]);
	}
  uint32_t currentFrame = 0;
	glm::vec3 cameraPosition(2.0f, 0.0f, 2.5f);
	float speed = 0.05f;
	float currentAngle = 0.0f;
	VkDeviceSize minAlignment = physicalDeviceProperties.limits.minUniformBufferOffsetAlignment;

	VkDeviceSize dynamicAlignment = (sizeof(UBO) + minAlignment - 1) & ~(minAlignment - 1);
	VkDeviceSize uniformBufferSize = dynamicAlignment * MAX_OBJECTS;
	std::vector<VkBuffer> uniformBuffers(MAX_FRAMES_IN_FLIGHT);
	std::vector<VkDeviceMemory> uniformBuffersMemory(MAX_FRAMES_IN_FLIGHT);
	std::vector<void*> uniformBuffersMapped(MAX_FRAMES_IN_FLIGHT);
	for(size_t i=0;i<MAX_FRAMES_IN_FLIGHT;i++){
		createBuffer(device, physicalDevice, uniformBufferSize,
		VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
		uniformBuffers[i], uniformBuffersMemory[i]);
		vkMapMemory(device, uniformBuffersMemory[i], 0, uniformBufferSize, 0, &uniformBuffersMapped[i]);

	}
	VkDescriptorPoolSize poolSize{
		.type =  VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
		.descriptorCount = static_cast<uint32_t> (MAX_FRAMES_IN_FLIGHT)
	};
	VkDescriptorPoolCreateInfo descriptorPoolCreateInfo{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = MAX_FRAMES_IN_FLIGHT,
		.poolSizeCount = 1,
		.pPoolSizes = &poolSize
	};
	VkDescriptorPool descriptorPool;
	if(vkCreateDescriptorPool(device, &descriptorPoolCreateInfo, nullptr, &descriptorPool) == VK_SUCCESS)
		std::cout << "Created Descriptor Pool\n";
	else
		std::cout << "Failed to create descriptor pool\n";
	VkDescriptorSetAllocateInfo setAllocInfo{
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
		.descriptorPool = descriptorPool,
		.descriptorSetCount = static_cast<uint32_t>(MAX_FRAMES_IN_FLIGHT),
		.pSetLayouts =layouts.data() 
	};
	if(vkAllocateDescriptorSets(device, &setAllocInfo, descriptorSets.data()) == VK_SUCCESS)
		std::cout << "Created Descriptor Set\n";
	else
		std::cout << "Could not create descriptor set\n";
	for(size_t i=0;i<MAX_FRAMES_IN_FLIGHT;i++){
		VkDescriptorBufferInfo descriptorBufferInfo = {
			.buffer = uniformBuffers[i],
			.offset = 0,
			.range = sizeof(UBO)
		};
	
	VkWriteDescriptorSet writeDescriptor{
		.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
		.pNext = nullptr,
		.dstSet = descriptorSets[i],
		.dstBinding = 0,
		.dstArrayElement = 0,
		.descriptorCount = (uint32_t)1,
		.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
		.pBufferInfo = &descriptorBufferInfo
	};
	vkUpdateDescriptorSets(device, 1, &writeDescriptor, 0, nullptr);
	}
  while(!glfwWindowShouldClose(window)){
    glfwPollEvents();
    currentTime = glfwGetTime();
    deltaTime = std::min(currentTime - lastTime, 0.00694f);
    lastTime = currentTime;
    if(time < 1.0f)
      time += deltaTime;
    else{
      time = 0.0f;
      std::cout << "FPS: " << (1.0f/deltaTime) << "\n";
    }
		float rotationSpeed = 0.01f;
		if(glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)  
			cameraPosition += cameraForward * speed;
		if(glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
			cameraPosition -= cameraForward * speed;
		if(glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
			cameraPosition -= cameraRight * speed;
		if(glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
			cameraPosition += cameraRight * speed;
		if(glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS && isGrounded){
			velocityY = jumpStrength;
			isGrounded = false;
		}
		velocityY -= gravity * deltaTime;
		cameraPosition.y += velocityY * deltaTime;
  if(cameraPosition.y < -1.0f){
	  cameraPosition.y = -1.0f;
	  isGrounded = true;
	}
	
		cameraRight = glm::normalize(glm::cross(cameraForward, glm::vec3(0.0f, 1.0f, 0.0f)));
    /*
     * Waiting for GPU to stop reading command buffer. Fences pause the CPU.
     * */
    vkWaitForFences(device, 1, &inFlightFences[currentFrame], VK_TRUE, UINT64_MAX);
    //Resetting fence to unsignaled, for the next frame.
    vkResetFences(device, 1, &inFlightFences[currentFrame]); 
    //Getting image buffer to write to.
    uint32_t imageIndex;	
    //Display engine sets parameter 'Image Available Semaphore' to true once image is acquired from swapchain.
    vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, imageAvailableSemaphores[currentFrame], VK_NULL_HANDLE, &imageIndex);

    VkCommandBuffer cmd = commandBuffers[currentFrame];
    // Clear command buffer to prepare it for new frame.
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo beginInfo{
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO
    };
    vkBeginCommandBuffer(cmd, &beginInfo);
    VkImageMemoryBarrier2 barriers[2] = {
      {
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_NONE,
        .srcAccessMask = 0,
        .dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .image = swapchainImages[imageIndex],
        .subresourceRange = {
          .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
          .baseMipLevel = 0,
          .levelCount = 1,
          .baseArrayLayer = 0,
          .layerCount = 1
        }
			}, 
      {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_NONE,
        .srcAccessMask = 0,
        .dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
        .dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .image = depthImage,
        .subresourceRange = {
          .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
          .baseMipLevel = 0,
          .levelCount = 1,
          .baseArrayLayer = 0,
          .layerCount = 1
        }
      }
    };
    VkDependencyInfo depToRender{
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 2,
        .pImageMemoryBarriers = &barriers[0]
    };
    vkCmdPipelineBarrier2(cmd, &depToRender);
    VkRenderingAttachmentInfo attachment{
      .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = swapchainImageViews[imageIndex],
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue= {.color = {0.0f, 0.0f, 0.0f, 1.0f}}
    };
    VkRenderingAttachmentInfo depthAttachment{
      .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = depthImageView,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .clearValue = {.depthStencil = {1.0f, 0}}
    };
    VkRenderingInfo renderingInfo{
      .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = {{0,0}, surfaceCapabilities.currentExtent},
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &attachment,
        .pDepthAttachment = &depthAttachment
    };
    vkCmdBeginRendering(cmd, &renderingInfo);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    glm::mat4 model = glm::rotate(glm::mat4(1.0f), (float)glfwGetTime() *glm::radians(60.0f), glm::vec3(0.5f, 1.0f, 1.0f));
    glm::mat4 view = glm::lookAt(cameraPosition, cameraPosition + cameraForward, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::perspective(glm::radians(FOV), 1600.0f/900.0f, 0.1f, 100000.0f);
    proj[1][1] *= -1;
    glm::mat4 vp = proj * view ;
		currentAngle += rotationSpeed;
std::vector<UBO> objects = {
    // 1. Big flat floor
    { glm::scale(glm::translate(glm::mat4(1.0f), {0.0f, -1.5f, 0.0f}), groundSize), {}, {0.8f, 0.8f, 0.9f, 1.0f}, globalLightDirection },
    // 2, 3, 4. Spinning cubes
    { glm::rotate(glm::translate(glm::mat4(1.0f), { 0.0f, 0.0f,  0.0f}), currentAngle, {0, 1, 0}), {}, {1.0f, 0.3f, 0.3f, 1.0f}, globalLightDirection },
    { glm::rotate(glm::translate(glm::mat4(1.0f), { 3.0f, 0.0f, -2.0f}), currentAngle, {1, 0, 0}), {}, {0.3f, 1.0f, 0.3f, 1.0f}, globalLightDirection },
    { glm::rotate(glm::translate(glm::mat4(1.0f), {-3.0f, 0.5f, -4.0f}), currentAngle, {0, 0, 1}), {}, {0.3f, 0.6f, 1.0f, 1.0f}, globalLightDirection },
    // 5. Your 5th cube
    { glm::rotate(glm::translate(glm::mat4(1.0f), { 0.0f, 1.5f, -3.0f}), currentAngle * glm::radians(60.0f), {0.5f, 1.0f, 1.0f}), {}, {1.0f, 0.8f, 0.2f, 1.0f}, globalLightDirection },
};
		for(size_t i=0;i<objects.size();i++){
      glm::mat4 model = objects[i].mvp;
			UBO ubo{};
			ubo.mvp = vp *model;
			ubo.worldModel = model;
			ubo.colorTint = objects[i].colorTint;
      glm::mat3 worldToLocal = glm::mat3(glm::transpose(model));
      glm::vec3 worldViewDir = glm::normalize(cameraPosition - glm::vec3(model[3]));

      ubo.lightDir = globalLightDirection;
      ubo.viewPos = cameraPosition;
			char* dst = static_cast<char*>(uniformBuffersMapped[currentFrame]) + (dynamicAlignment * i);
			memcpy(dst, &ubo, sizeof(UBO));
		}
    VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, offsets);
    vkCmdBindIndexBuffer(cmd, buffer, vertexBufferSize, VK_INDEX_TYPE_UINT32);
		for(uint32_t i=0;i<objects.size();i++){
			uint32_t dynamicOffset = i * static_cast<uint32_t>(dynamicAlignment);
			vkCmdBindDescriptorSets(
			cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
			pipelineLayout, 0, 1, &descriptorSets[currentFrame],
			1,
			&dynamicOffset);
   		vkCmdDrawIndexed(cmd, static_cast<uint32_t>(indices.size()), 1, 0, 0, 0);
		}
    vkCmdEndRendering(cmd);
    VkImageMemoryBarrier2 barrierToPresent{
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
      .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
      .srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
      .dstAccessMask = 0,
      .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      .newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
      .image = swapchainImages[imageIndex],
      .subresourceRange = {
        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
        .baseMipLevel = 0,
        .levelCount = 1,
        .baseArrayLayer = 0,
        .layerCount = 1
      }
    };
    VkDependencyInfo depToPresent{
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &barrierToPresent
    };
    vkCmdPipelineBarrier2(cmd, &depToPresent);
    vkEndCommandBuffer(cmd);
    VkSemaphoreSubmitInfo waitSemaphoreInfo{
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = imageAvailableSemaphores[currentFrame],
        .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT
    };
    VkSemaphoreSubmitInfo signalSemaphoreInfo {
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = renderFinishedSemaphores[imageIndex],
        .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
    };
    VkCommandBufferSubmitInfo submitInfo{
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer =cmd 
    };
    VkSubmitInfo2 submitInfo2{
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount = 1,
        .pWaitSemaphoreInfos = &waitSemaphoreInfo,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &submitInfo,
        .signalSemaphoreInfoCount = 1,
        .pSignalSemaphoreInfos = &signalSemaphoreInfo
    };

    /*
     * CPU tells GPU:
     * 1. Wait until 'Image Available Semaphore' is true, then set it to false afterwards.
     * 2. Render.
     * 3. When finished, set 'Rendered Semaphore' to true and 'Command Buffer Fence' to true.
     * Setting fence true for next frame's CPU - command buffer interaction.
     * */
    vkQueueSubmit2(graphicsQueue, 1, &submitInfo2,inFlightFences[currentFrame]);
    VkPresentInfoKHR presentInfo{
      .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &renderFinishedSemaphores[imageIndex],
        .swapchainCount = 1,
        .pSwapchains = &swapchain,
        .pImageIndices = &imageIndex
    };
    // Wait until 'Rendered Semaphore' is true, and set it to false afterwards.
    // Show the image on the monitor.
    vkQueuePresentKHR(graphicsQueue, &presentInfo);
    currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
  }
vkDeviceWaitIdle(device);
for(size_t i=0;i<MAX_FRAMES_IN_FLIGHT;i++){
	vkDestroyBuffer(device, uniformBuffers[i], nullptr);
	vkFreeMemory(device, uniformBuffersMemory[i], nullptr);
}
vkDestroyDescriptorPool(device, descriptorPool, nullptr);
vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
vkDestroyImageView(device, depthImageView, nullptr);
vkDestroyImage(device, depthImage, nullptr);
vkFreeMemory(device, depthImageMemory, nullptr);

vkFreeMemory(device, bufferMemory, nullptr);
vkDestroyBuffer(device, buffer, nullptr);
vkDestroyCommandPool(device, pool, nullptr);
  vkDestroyPipeline(device, pipeline, nullptr);
  vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
  vkDestroyShaderModule(device, vertex, nullptr);
  vkDestroyShaderModule(device, fragment, nullptr);
	vkDestroyImage(device, textureImage, nullptr);
	vkDestroyImageView(device, textureImageView, nullptr);
	vkFreeMemory(device, textureMemory, nullptr);
	vkDestroySampler(device, textureSampler, nullptr);
  for(size_t i = 0;i<imageCount;i++){
    vkDestroyImageView(device, swapchainImageViews[i], nullptr);
  }
  vkDestroySwapchainKHR(device, swapchain, nullptr);
  for(int i=0;i<MAX_FRAMES_IN_FLIGHT;i++){
    vkDestroyFence(device, inFlightFences[i], nullptr);
    vkDestroySemaphore(device, imageAvailableSemaphores[i], nullptr);
  }
	for(int i=0;i<swapchainImages.size();i++){
    vkDestroySemaphore(device, renderFinishedSemaphores[i], nullptr);
	}
  vkDestroyDevice(device, nullptr);
  vkDestroySurfaceKHR(instance, surface, nullptr);
  vkDestroyInstance(instance, nullptr);
  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}
