// vk_linux.c — x86-64 Linux Vulkan clear+present sample (VK_KHR_xlib_surface).
// Under lysis the guest imports from libvulkan.so.1 are thunked to MoltenVK; the instance
// rewrite and vkCreateXlibSurfaceKHR are intercepted in src/ffi/dyn_glue.c and redirected to
// VK_EXT_metal_surface via the NSWindow/CAMetalLayer shim (src/ffi/gfx_metal.m).
// -DNATIVE_MACOS builds the same loop natively against Metal + libMoltenVK (fps baseline).
#include <vulkan/vulkan_core.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef NATIVE_MACOS
extern uint64_t lysis_gfx_metal_layer_create(int32_t w, int32_t h);
extern void lysis_gfx_metal_pump(void);
extern VkResult vkCreateMetalSurfaceEXT(VkInstance, const void *, const VkAllocationCallbacks *, VkSurfaceKHR *);
static long lysis_dyn_rss_kib(void) { return 0; }
static long lysis_dyn_peak_rss_kib(void) { return 0; }
#else
extern long lysis_dyn_rss_kib(void);
extern long lysis_dyn_peak_rss_kib(void);
typedef struct {
    uint32_t sType;
    const void *pNext;
    VkFlags flags;
    void *dpy;
    unsigned long window;
} VkXlibSurfaceCreateInfoKHR_;
extern VkResult vkCreateXlibSurfaceKHR(VkInstance, const VkXlibSurfaceCreateInfoKHR_ *,
                                       const VkAllocationCallbacks *, VkSurfaceKHR *);
#define VK_ST_XLIB_SURFACE 1000004000u
#endif

#define VK_ST_METAL_SURFACE 1000217000u
#define WIN_W 960
#define WIN_H 540
#ifndef FRAMES_DEFAULT
#define FRAMES_DEFAULT 240
#endif

typedef struct {
    VkStructureType sType;
    const void *pNext;
    VkFlags flags;
    const void *pLayer;
} VkMetalSurfaceCreateInfoEXT_;

static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000ull;
}

static void img_barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout from, VkImageLayout to,
                        VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage,
                        VkAccessFlags src_acc, VkAccessFlags dst_acc) {
    static VkImageMemoryBarrier b;
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.pNext = 0;
    b.srcAccessMask = src_acc;
    b.dstAccessMask = dst_acc;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.baseMipLevel = 0;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.baseArrayLayer = 0;
    b.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(cmd, src_stage, dst_stage, 0, 0, 0, 0, 0, 1, &b);
}

static int pick_mem_type(const VkPhysicalDeviceMemoryProperties *mp, uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < mp->memoryTypeCount; i++)
        if ((bits & (1u << i)) && (mp->memoryTypes[i].propertyFlags & want) == want) return (int)i;
    return -1;
}

int main(int argc, char **argv) {
    int frames = FRAMES_DEFAULT;
    int novsync = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "--novsync")) novsync = 1;
    }
    long rss0 = lysis_dyn_rss_kib();

    static VkApplicationInfo app;
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "lysis-vk-linux";
    app.applicationVersion = 1;
    app.pEngineName = "lysis";
    app.engineVersion = 1;
    app.apiVersion = VK_API_VERSION_1_1;

    const char *exts[4];
    uint32_t nexts = 0;
    exts[nexts++] = "VK_KHR_surface";
#ifdef NATIVE_MACOS
    exts[nexts++] = "VK_EXT_metal_surface";
#else
    exts[nexts++] = "VK_KHR_xlib_surface";
#endif
    static VkInstanceCreateInfo ici;
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = nexts;
    ici.ppEnabledExtensionNames = exts;
    VkInstance inst = 0;
    VkResult r = vkCreateInstance(&ici, 0, &inst);
    printf("INSTANCE rc=%d inst=%p\n", (int)r, (void *)inst);
    if (r != VK_SUCCESS || !inst) return 1;

    uint32_t pdc = 0;
    vkEnumeratePhysicalDevices(inst, &pdc, 0);
    if (pdc == 0) { printf("NO_DEVICE\n"); return 2; }
    if (pdc > 4) pdc = 4;
    VkPhysicalDevice pds[4];
    vkEnumeratePhysicalDevices(inst, &pdc, pds);
    VkPhysicalDevice pd = pds[0];
    static VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(pd, &props);
    printf("DEVICE %s api=%u\n", props.deviceName, (unsigned)props.apiVersion);

    VkSurfaceKHR surface = 0;
#ifdef NATIVE_MACOS
    uint64_t layer = lysis_gfx_metal_layer_create(WIN_W, WIN_H);
    static VkMetalSurfaceCreateInfoEXT_ mci;
    mci.sType = VK_ST_METAL_SURFACE;
    mci.pLayer = (const void *)layer;
    r = vkCreateMetalSurfaceEXT(inst, &mci, 0, &surface);
#else
    static VkXlibSurfaceCreateInfoKHR_ xci;
    xci.sType = VK_ST_XLIB_SURFACE;
    xci.pNext = 0;
    xci.flags = 0;
    xci.dpy = 0;
    xci.window = 0x1;
    r = vkCreateXlibSurfaceKHR(inst, &xci, 0, &surface);
#endif
    printf("SURFACE rc=%d surface=%p\n", (int)r, (void *)surface);
    if (r != VK_SUCCESS || !surface) return 3;

    uint32_t qfc = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qfc, 0);
    VkQueueFamilyProperties qfps[16];
    if (qfc > 16) qfc = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qfc, qfps);
    uint32_t qfi = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < qfc; i++) {
        VkBool32 sup = 0;
        vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, surface, &sup);
        if ((qfps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && sup) { qfi = i; break; }
    }
    if (qfi == 0xFFFFFFFFu) { printf("NO_QUEUE\n"); return 4; }
    printf("QUEUE family=%u count=%u\n", (unsigned)qfi, (unsigned)qfc);

    float prio = 1.0f;
    static VkDeviceQueueCreateInfo qci;
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = qfi;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    const char *dexts[2];
    uint32_t ndext = 0;
    dexts[ndext++] = "VK_KHR_swapchain";
    dexts[ndext++] = "VK_KHR_portability_subset";
    static VkDeviceCreateInfo dci;
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = ndext;
    dci.ppEnabledExtensionNames = dexts;
    VkDevice dev = 0;
    r = vkCreateDevice(pd, &dci, 0, &dev);
    printf("DEVICE_CREATE rc=%d dev=%p\n", (int)r, (void *)dev);
    if (r != VK_SUCCESS || !dev) return 5;
    VkQueue queue = 0;
    vkGetDeviceQueue(dev, qfi, 0, &queue);

    static VkSurfaceCapabilitiesKHR caps;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, surface, &caps);
    uint32_t fc = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surface, &fc, 0);
    VkSurfaceFormatKHR fmts[16];
    if (fc > 16) fc = 16;
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surface, &fc, fmts);
    VkSurfaceFormatKHR sf = fmts[0];
    for (uint32_t i = 0; i < fc; i++)
        if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM || fmts[i].format == VK_FORMAT_R8G8B8A8_UNORM) { sf = fmts[i]; break; }
    uint32_t pc = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, surface, &pc, 0);
    VkPresentModeKHR pms[16];
    if (pc > 16) pc = 16;
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, surface, &pc, pms);
    VkPresentModeKHR pm = VK_PRESENT_MODE_FIFO_KHR;
    if (novsync) {
        for (uint32_t i = 0; i < pc; i++)
            if (pms[i] == VK_PRESENT_MODE_IMMEDIATE_KHR) { pm = pms[i]; break; }
        if (pm == VK_PRESENT_MODE_FIFO_KHR)
            for (uint32_t i = 0; i < pc; i++)
                if (pms[i] == VK_PRESENT_MODE_MAILBOX_KHR) { pm = pms[i]; break; }
    }
    VkExtent2D ext = caps.currentExtent;
    if (ext.width == 0xFFFFFFFFu || ext.width == 0) { ext.width = WIN_W; ext.height = WIN_H; }
    uint32_t img_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && img_count > caps.maxImageCount) img_count = caps.maxImageCount;
    static VkSwapchainCreateInfoKHR sci;
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = surface;
    sci.minImageCount = img_count;
    sci.imageFormat = sf.format;
    sci.imageColorSpace = sf.colorSpace;
    sci.imageExtent = ext;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = pm;
    sci.clipped = VK_TRUE;
    VkSwapchainKHR sc = 0;
    r = vkCreateSwapchainKHR(dev, &sci, 0, &sc);
    printf("SWAPCHAIN rc=%d sc=%p count=%u fmt=%u ext=%ux%u pm=%u\n", (int)r, (void *)sc,
           (unsigned)img_count, (unsigned)sf.format, (unsigned)ext.width, (unsigned)ext.height, (unsigned)pm);
    if (r != VK_SUCCESS || !sc) return 6;
    uint32_t nimg = 0;
    vkGetSwapchainImagesKHR(dev, sc, &nimg, 0);
    VkImage imgs[8];
    if (nimg > 8) nimg = 8;
    vkGetSwapchainImagesKHR(dev, sc, &nimg, imgs);

    static VkCommandPoolCreateInfo cpci;
    cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpci.queueFamilyIndex = qfi;
    VkCommandPool pool = 0;
    vkCreateCommandPool(dev, &cpci, 0, &pool);
    static VkCommandBufferAllocateInfo cbai;
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = pool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    VkCommandBuffer cmd = 0;
    vkAllocateCommandBuffers(dev, &cbai, &cmd);

    static VkSemaphoreCreateInfo semci;
    semci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore acq_sem = 0;
    vkCreateSemaphore(dev, &semci, 0, &acq_sem);
    VkSemaphore render_sems[8];
    for (uint32_t i = 0; i < nimg; i++) { render_sems[i] = 0; vkCreateSemaphore(dev, &semci, 0, &render_sems[i]); }
    static VkFenceCreateInfo fci;
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkFence fence = 0;
    vkCreateFence(dev, &fci, 0, &fence);

    static VkBufferCreateInfo bci;
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = (VkDeviceSize)ext.width * (VkDeviceSize)ext.height * 4;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkBuffer sbuf = 0;
    vkCreateBuffer(dev, &bci, 0, &sbuf);
    static VkMemoryRequirements mreq;
    vkGetBufferMemoryRequirements(dev, sbuf, &mreq);
    static VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    int mt = pick_mem_type(&mp, mreq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    static VkMemoryAllocateInfo mai;
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mreq.size;
    mai.memoryTypeIndex = (uint32_t)mt;
    VkDeviceMemory smem = 0;
    vkAllocateMemory(dev, &mai, 0, &smem);
    vkBindBufferMemory(dev, sbuf, smem, 0);

    long rss1 = lysis_dyn_rss_kib();
    uint64_t t0 = now_us();
    int shown = 0;
    for (int f = 0; f < frames; f++) {
        vkWaitForFences(dev, 1, &fence, VK_TRUE, ~0ull);
        vkResetFences(dev, 1, &fence);
        uint32_t idx = 0;
        r = vkAcquireNextImageKHR(dev, sc, ~0ull, acq_sem, 0, &idx);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { printf("ACQUIRE rc=%d frame=%d\n", (int)r, f); break; }
        vkResetCommandPool(dev, pool, 0);
        static VkCommandBufferBeginInfo bi;
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &bi);
        img_barrier(cmd, imgs[idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
        static VkClearColorValue col;
        float phase = (float)(f % 256) / 256.0f;
        col.float32[0] = 0.15f + 0.6f * phase;
        col.float32[1] = 0.25f;
        col.float32[2] = 0.55f - 0.4f * phase;
        col.float32[3] = 1.0f;
        static VkImageSubresourceRange range;
        range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        range.levelCount = 1;
        range.layerCount = 1;
        vkCmdClearColorImage(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &range);
        if (f == 0) {
            img_barrier(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
            static VkBufferImageCopy reg;
            reg.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            reg.imageSubresource.layerCount = 1;
            reg.imageExtent.width = ext.width;
            reg.imageExtent.height = ext.height;
            reg.imageExtent.depth = 1;
            vkCmdCopyImageToBuffer(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sbuf, 1, &reg);
            img_barrier(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0);
        } else {
            img_barrier(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 0);
        }
        vkEndCommandBuffer(cmd);
        VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        static VkSubmitInfo si;
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.waitSemaphoreCount = 1;
        si.pWaitSemaphores = &acq_sem;
        si.pWaitDstStageMask = &wait_stage;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        si.signalSemaphoreCount = 1;
        si.pSignalSemaphores = &render_sems[idx];
        r = vkQueueSubmit(queue, 1, &si, fence);
        if (r != VK_SUCCESS) { printf("SUBMIT rc=%d\n", (int)r); break; }
        static VkPresentInfoKHR pi;
        pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &render_sems[idx];
        pi.swapchainCount = 1;
        pi.pSwapchains = &sc;
        pi.pImageIndices = &idx;
        r = vkQueuePresentKHR(queue, &pi);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { printf("PRESENT rc=%d\n", (int)r); break; }
        shown++;
        if (f == 0) {
            vkWaitForFences(dev, 1, &fence, VK_TRUE, ~0ull);
            void *mapped = 0;
            vkMapMemory(dev, smem, 0, (VkDeviceSize)ext.width * ext.height * 4, 0, &mapped);
            if (mapped) {
                unsigned char *src = (unsigned char *)mapped;
                uint32_t px = *(uint32_t *)mapped;
                printf("PIXEL %x\n", (unsigned)px);
                uint32_t npix = ext.width * ext.height;
                static unsigned char ppm[WIN_W * WIN_H * 3];
                if (npix > WIN_W * WIN_H) npix = WIN_W * WIN_H;
                for (uint32_t i = 0; i < npix; i++) {
                    ppm[i * 3 + 0] = src[i * 4 + 2];
                    ppm[i * 3 + 1] = src[i * 4 + 1];
                    ppm[i * 3 + 2] = src[i * 4 + 0];
                }
                FILE *fh = fopen("vk_linux_frame.ppm", "wb");
                if (fh) {
                    fprintf(fh, "P6\n%u %u\n255\n", (unsigned)ext.width, (unsigned)ext.height);
                    fwrite(ppm, 1, (size_t)npix * 3, fh);
                    fclose(fh);
                    printf("FRAME_DUMP %u %u\n", (unsigned)ext.width, (unsigned)ext.height);
                }
                vkUnmapMemory(dev, smem);
            }
        }
    }
    vkDeviceWaitIdle(dev);
    uint64_t t1 = now_us();
    uint64_t dt = t1 > t0 ? t1 - t0 : 1;
    uint64_t fps100 = ((uint64_t)shown * 1000000ull * 100ull) / dt;
    long rss2 = lysis_dyn_rss_kib();
    printf("RESULT frames=%d us=%llu fps_x100=%llu mode=%u\n", shown, (unsigned long long)dt,
           (unsigned long long)fps100, (unsigned)pm);
    printf("RSS_KIB start=%ld ctx=%ld end=%ld peak=%ld\n", rss0, rss1, rss2, lysis_dyn_peak_rss_kib());
    vkDestroyDevice(dev, 0);
    vkDestroySurfaceKHR(inst, surface, 0);
    vkDestroyInstance(inst, 0);
    return 0;
}
