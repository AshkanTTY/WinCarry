#include "VulkanHost.h"
#include <TargetConditionals.h>
#include <cstdio>
#include <cstring>
#if !TARGET_OS_SIMULATOR
#include <vulkan/vulkan.h>
#include <vector>
#include <string>
#include <sstream>
#include <stdexcept>
#include <algorithm>
namespace {
void check(VkResult result,const char *operation) {
    if(result!=VK_SUCCESS)throw std::runtime_error(std::string(operation)+" returned "+std::to_string(result));
}
std::string quote(const char *value) {
    std::string result="\"";
    for(const unsigned char *p=reinterpret_cast<const unsigned char *>(value);*p;++p) {
        if(*p=='"'||*p=='\\'){result+='\\';result+=char(*p);}
        else if(*p<32){char escaped[7];std::snprintf(escaped,sizeof(escaped),"\\u%04x",*p);result+=escaped;}
        else result+=char(*p);
    }
    return result+'"';
}
struct GPU {
    VkInstance instance=VK_NULL_HANDLE;
    VkDevice device=VK_NULL_HANDLE;
    VkImage image=VK_NULL_HANDLE;
    VkBuffer buffer=VK_NULL_HANDLE;
    VkDeviceMemory imageMemory=VK_NULL_HANDLE,bufferMemory=VK_NULL_HANDLE;
    VkCommandPool pool=VK_NULL_HANDLE;
    VkFence fence=VK_NULL_HANDLE;
    void *mapped=nullptr;
    ~GPU() {
        if(device) {
            vkDeviceWaitIdle(device);
            if(mapped)vkUnmapMemory(device,bufferMemory);
            if(fence)vkDestroyFence(device,fence,nullptr);
            if(pool)vkDestroyCommandPool(device,pool,nullptr);
            if(buffer)vkDestroyBuffer(device,buffer,nullptr);
            if(image)vkDestroyImage(device,image,nullptr);
            if(bufferMemory)vkFreeMemory(device,bufferMemory,nullptr);
            if(imageMemory)vkFreeMemory(device,imageMemory,nullptr);
            vkDestroyDevice(device,nullptr);
        }
        if(instance)vkDestroyInstance(instance,nullptr);
    }
};
uint32_t memoryType(VkPhysicalDevice physical,uint32_t bits,VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties properties{};vkGetPhysicalDeviceMemoryProperties(physical,&properties);
    for(uint32_t i=0;i<properties.memoryTypeCount;++i)
        if((bits&(1u<<i))&&(properties.memoryTypes[i].propertyFlags&flags)==flags)return i;
    throw std::runtime_error("Required Vulkan memory type unavailable");
}
std::string run(uint8_t *pixels,size_t capacity) {
    constexpr uint32_t width=64,height=64;constexpr size_t bytes=width*height*4;
    if(!pixels||capacity<bytes)throw std::runtime_error("Vulkan output buffer too small");
    GPU gpu;
    uint32_t loaderVersion=VK_API_VERSION_1_0;
    check(vkEnumerateInstanceVersion(&loaderVersion),"vkEnumerateInstanceVersion");
    if(loaderVersion<VK_API_VERSION_1_2)throw std::runtime_error("Vulkan 1.2 capability queries unavailable");
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName="WinCarry original GPU diagnostic";
    // MoltenVK scopes advertised device features to the requested API version.
    // Do not mistake our own low instance request for a driver limitation.
    app.apiVersion=std::min(loaderVersion,uint32_t(VK_API_VERSION_1_4));
    uint32_t count=0;check(vkEnumerateInstanceExtensionProperties(nullptr,&count,nullptr),"Instance extension count");
    std::vector<VkExtensionProperties> extensions(count);
    check(vkEnumerateInstanceExtensionProperties(nullptr,&count,extensions.data()),"Instance extensions");
    bool portability=std::any_of(extensions.begin(),extensions.end(),[](auto &v){return !std::strcmp(v.extensionName,VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);});
    const char *instanceExtensions[]={VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME};
    VkInstanceCreateInfo instance{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};instance.pApplicationInfo=&app;
    if(portability){instance.flags=VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;instance.enabledExtensionCount=1;instance.ppEnabledExtensionNames=instanceExtensions;}
    check(vkCreateInstance(&instance,nullptr,&gpu.instance),"vkCreateInstance");
    check(vkEnumeratePhysicalDevices(gpu.instance,&count,nullptr),"Physical device count");
    if(!count||count>16)throw std::runtime_error("No bounded Vulkan adapter list");
    std::vector<VkPhysicalDevice> devices(count);
    check(vkEnumeratePhysicalDevices(gpu.instance,&count,devices.data()),"Physical devices");
    VkPhysicalDevice physical=devices[0];
    VkPhysicalDeviceProperties properties{};vkGetPhysicalDeviceProperties(physical,&properties);
    VkPhysicalDeviceVulkan12Features features12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};features.pNext=&features12;
    vkGetPhysicalDeviceFeatures2(physical,&features);
    check(vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,nullptr),"Device extension count");
    extensions.resize(count);
    check(vkEnumerateDeviceExtensionProperties(physical,nullptr,&count,extensions.data()),"Device extensions");
    auto has=[&](const char *name){return std::any_of(extensions.begin(),extensions.end(),[&](auto &v){return !std::strcmp(v.extensionName,name);});};
    std::vector<std::string> missing;
    const char *required[]={"VK_EXT_depth_clip_enable","VK_KHR_maintenance5","VK_KHR_maintenance6",
                            "VK_KHR_load_store_op_none","VK_EXT_robustness2","VK_EXT_transform_feedback"};
    for(auto name:required)if(!has(name))missing.emplace_back(name);
    if(properties.apiVersion<VK_API_VERSION_1_4)missing.emplace_back("Vulkan 1.4");
    if(properties.limits.maxPushConstantsSize<256)missing.emplace_back("256-byte push constants");
    if(!features.features.shaderInt16)missing.emplace_back("shaderInt16");
    if(!features.features.shaderInt64)missing.emplace_back("shaderInt64");
    if(!features12.shaderInt8)missing.emplace_back("shaderInt8");
    if(!features12.descriptorIndexing)missing.emplace_back("descriptorIndexing");
    if(!features12.scalarBlockLayout)missing.emplace_back("scalarBlockLayout");
    vkGetPhysicalDeviceQueueFamilyProperties(physical,&count,nullptr);
    std::vector<VkQueueFamilyProperties> families(count);vkGetPhysicalDeviceQueueFamilyProperties(physical,&count,families.data());
    uint32_t family=0;while(family<count&&!(families[family].queueFlags&VK_QUEUE_GRAPHICS_BIT))++family;
    if(family==count)throw std::runtime_error("No Vulkan graphics queue");
    float priority=1;VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queueInfo.queueFamilyIndex=family;queueInfo.queueCount=1;queueInfo.pQueuePriorities=&priority;
    const char *deviceExtensions[]={"VK_KHR_portability_subset"};
    VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};deviceInfo.queueCreateInfoCount=1;deviceInfo.pQueueCreateInfos=&queueInfo;
    if(has(deviceExtensions[0])){deviceInfo.enabledExtensionCount=1;deviceInfo.ppEnabledExtensionNames=deviceExtensions;}
    check(vkCreateDevice(physical,&deviceInfo,nullptr,&gpu.device),"vkCreateDevice");
    VkQueue queue;vkGetDeviceQueue(gpu.device,family,0,&queue);
    VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};image.imageType=VK_IMAGE_TYPE_2D;
    image.format=VK_FORMAT_R8G8B8A8_UNORM;image.extent={width,height,1};image.mipLevels=image.arrayLayers=1;
    image.samples=VK_SAMPLE_COUNT_1_BIT;image.tiling=VK_IMAGE_TILING_OPTIMAL;
    image.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    check(vkCreateImage(gpu.device,&image,nullptr,&gpu.image),"vkCreateImage");
    VkMemoryRequirements requirements{};vkGetImageMemoryRequirements(gpu.device,gpu.image,&requirements);
    VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};allocation.allocationSize=requirements.size;
    allocation.memoryTypeIndex=memoryType(physical,requirements.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check(vkAllocateMemory(gpu.device,&allocation,nullptr,&gpu.imageMemory),"Image allocation");
    check(vkBindImageMemory(gpu.device,gpu.image,gpu.imageMemory,0),"vkBindImageMemory");
    VkBufferCreateInfo buffer{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};buffer.size=bytes;buffer.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    check(vkCreateBuffer(gpu.device,&buffer,nullptr,&gpu.buffer),"vkCreateBuffer");
    vkGetBufferMemoryRequirements(gpu.device,gpu.buffer,&requirements);allocation.allocationSize=requirements.size;
    allocation.memoryTypeIndex=memoryType(physical,requirements.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    check(vkAllocateMemory(gpu.device,&allocation,nullptr,&gpu.bufferMemory),"Buffer allocation");
    check(vkBindBufferMemory(gpu.device,gpu.buffer,gpu.bufferMemory,0),"vkBindBufferMemory");
    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pool.queueFamilyIndex=family;
    check(vkCreateCommandPool(gpu.device,&pool,nullptr,&gpu.pool),"vkCreateCommandPool");
    VkCommandBufferAllocateInfo commands{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};commands.commandPool=gpu.pool;
    commands.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;commands.commandBufferCount=1;VkCommandBuffer command;
    check(vkAllocateCommandBuffers(gpu.device,&commands,&command),"vkAllocateCommandBuffers");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(command,&begin),"vkBeginCommandBuffer");
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};barrier.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;barrier.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.image=gpu.image;
    barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
    VkClearColorValue color{{1,0,1,1}};
    vkCmdClearColorImage(command,gpu.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&color,1,&barrier.subresourceRange);
    barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
    VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={width,height,1};
    vkCmdCopyImageToBuffer(command,gpu.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,gpu.buffer,1,&copy);
    VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    host.buffer=gpu.buffer;host.size=bytes;
    vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,0,nullptr);
    check(vkEndCommandBuffer(command),"vkEndCommandBuffer");
    VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};check(vkCreateFence(gpu.device,&fence,nullptr,&gpu.fence),"vkCreateFence");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&command;
    check(vkQueueSubmit(queue,1,&submit,gpu.fence),"vkQueueSubmit");
    check(vkWaitForFences(gpu.device,1,&gpu.fence,VK_TRUE,5000000000ull),"vkWaitForFences");
    check(vkMapMemory(gpu.device,gpu.bufferMemory,0,bytes,0,&gpu.mapped),"vkMapMemory");
    for(size_t i=0;i<bytes;i+=4) {
        const auto *pixel=static_cast<const uint8_t *>(gpu.mapped)+i;
        if(pixel[0]!=255||pixel[1]!=0||pixel[2]!=255||pixel[3]!=255)throw std::runtime_error("Vulkan GPU pixel mismatch");
    }
    std::memcpy(pixels,gpu.mapped,bytes);
    std::ostringstream report;
    report<<"{\"linked\":true,\"gpuClearVerified\":true,\"verifiedPixels\":4096,\"completedSubmissions\":1,\"device\":"<<quote(properties.deviceName)
          <<",\"apiVersion\":"<<properties.apiVersion<<",\"instanceVersion\":"<<app.apiVersion<<",\"loaderVersion\":"<<loaderVersion<<",\"maxPushConstantsSize\":"<<properties.limits.maxPushConstantsSize
          <<",\"shaderInt64\":"<<(features.features.shaderInt64?"true":"false")
          <<",\"dxvk3DocumentedRequirementsMet\":"<<(missing.empty()?"true":"false")<<",\"missingDXVK3Requirements\":[";
    for(size_t i=0;i<missing.size();++i){if(i)report<<',';report<<quote(missing[i].c_str());}
    report<<"],\"windowsVulkanBridgeAvailable\":false,\"direct3DAvailable\":false}";
    return report.str();
}
}
#endif
int wc_vulkan_probe(uint8_t *pixels,size_t capacity,char *report,size_t reportCapacity,char *message,size_t messageCapacity) {
    if(report&&reportCapacity)std::snprintf(report,reportCapacity,"{\"linked\":false,\"gpuClearVerified\":false,\"direct3DAvailable\":false}");
#if TARGET_OS_SIMULATOR
    if(message&&messageCapacity)std::snprintf(message,messageCapacity,"Vulkan diagnostic requires the physical device build");return -2;
#else
    if(report&&reportCapacity)std::snprintf(report,reportCapacity,"{\"linked\":true,\"gpuClearVerified\":false,\"direct3DAvailable\":false}");
    try {
        // Require enough report space before submitting work, never truncate proof.
        if(!report||reportCapacity<4096)throw std::runtime_error("Vulkan report buffer too small");
        std::string result=run(pixels,capacity);
        if(result.size()>=reportCapacity)throw std::runtime_error("Vulkan report exceeded output capacity");
        std::memcpy(report,result.c_str(),result.size()+1);
        if(message&&messageCapacity)std::snprintf(message,messageCapacity,"Vulkan GPU clear/readback passed; Direct3D remains unavailable");
        return 42;
    }catch(const std::exception &error){if(message&&messageCapacity)std::snprintf(message,messageCapacity,"%s",error.what());return -1;}
#endif
}
