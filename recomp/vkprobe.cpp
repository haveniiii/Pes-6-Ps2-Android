// vkprobe: checks that Vulkan (MoltenVK on macOS) and the GLSL -> SPIR-V build chain work for the
// Vulkan GS renderer (docs/superpowers/specs/2026-12-06-renderizador-vulkan-design.md).
//   vkprobe        prints the device and runs the checks; exit code 0 = all OK
#include <vulkan/vulkan.h>

#include <cstdio>
#include <vector>

#include "probe_frag.h"
#include "runtime/gs/gs_vk_device.h"

namespace {

int fail(const char *what, VkResult r) {
    std::fprintf(stderr, "vkprobe: %s failed (%d)\n", what, (int)r);
    return 1;
}

}  // namespace

int main() {
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "vkprobe";
    app.apiVersion = VK_API_VERSION_1_1;
    const char *instExt[] = {VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME};
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 1;
    ici.ppEnabledExtensionNames = instExt;
    VkInstance inst;
    if (VkResult r = vkCreateInstance(&ici, nullptr, &inst); r != VK_SUCCESS)
        return fail("vkCreateInstance", r);

    uint32_t n = 0;
    vkEnumeratePhysicalDevices(inst, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(inst, &n, devs.data());
    VkPhysicalDevice pd = VK_NULL_HANDLE;
    uint32_t family = 0;
    for (VkPhysicalDevice d : devs) {
        uint32_t qn = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
        std::vector<VkQueueFamilyProperties> q(qn);
        vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, q.data());
        for (uint32_t i = 0; i < qn && pd == VK_NULL_HANDLE; ++i)
            if (q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { pd = d; family = i; }
    }
    if (pd == VK_NULL_HANDLE)
        return fail("graphics device", VK_ERROR_INITIALIZATION_FAILED);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(pd, &props);
    std::printf("device %s apiVersion %u.%u\n", props.deviceName, VK_API_VERSION_MAJOR(props.apiVersion),
                VK_API_VERSION_MINOR(props.apiVersion));

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    const char *devExt[] = {"VK_KHR_portability_subset"};
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = devExt;
    VkDevice dev;
    if (VkResult r = vkCreateDevice(pd, &dci, nullptr, &dev); r != VK_SUCCESS)
        return fail("vkCreateDevice", r);

    VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    smci.codeSize = sizeof(kProbeFragSpv);
    smci.pCode = kProbeFragSpv;
    VkShaderModule sm;
    if (VkResult r = vkCreateShaderModule(dev, &smci, nullptr, &sm); r != VK_SUCCESS)
        return fail("vkCreateShaderModule", r);
    std::printf("shader_module OK\n");

    vkDestroyShaderModule(dev, sm, nullptr);
    vkDestroyDevice(dev, nullptr);
    vkDestroyInstance(inst, nullptr);

    // clear_readback: VkDeviceContext clears a 64x64 RGBA8 image to red and reads it back.
    auto ctx = VkDeviceContext::Create(false);
    if (!ctx)
        return fail("VkDeviceContext::Create", VK_ERROR_INITIALIZATION_FAILED);
    VkImageRes img = ctx->CreateImage(64, 64, VK_FORMAT_R8G8B8A8_UNORM,
                                      VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    VkCommandBuffer cb = ctx->BeginOneShot();
    ctx->TransitionImage(cb, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue red{{1.0f, 0.0f, 0.0f, 1.0f}};
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cb, img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &red, 1, &range);
    ctx->SubmitAndWait(cb);
    std::vector<uint8_t> px;
    ctx->ReadImage(img, px);
    size_t bad = 0;
    for (size_t i = 0; i + 3 < px.size(); i += 4)
        bad += !(px[i] == 0xFF && px[i + 1] == 0 && px[i + 2] == 0 && px[i + 3] == 0xFF);
    ctx->Destroy(img);
    if (px.size() != 64u * 64u * 4u || bad) {
        std::fprintf(stderr, "clear_readback FAIL (%zu bytes, %zu wrong pixels)\n", px.size(), bad);
        return 1;
    }
    std::printf("clear_readback OK\n");
    return 0;
}
