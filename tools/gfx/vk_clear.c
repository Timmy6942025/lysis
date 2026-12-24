// vk_clear.c — real Vulkan clear + present sample.
//
// PE build: x86-64 Windows PE32+ importing vulkan-1.dll through the lysis thunk layer
// (guest Win32 window + vkCreateWin32SurfaceKHR -> host NSWindow/CAMetalLayer -> MoltenVK).
// Native build (-DNATIVE_MACOS): direct arm64 executable linked against libMoltenVK, used as
// the fps baseline.
#if defined(NATIVE_MACOS)
#include <vulkan/vulkan_core.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#else
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#define VKIMP __declspec(dllimport)
extern VKIMP int printf(const char *, ...);
extern VKIMP void ExitProcess(uint32_t);
extern VKIMP int QueryPerformanceCounter(long long *);
extern VKIMP int QueryPerformanceFrequency(long long *);
extern VKIMP void *CreateWindowExA(uint32_t, const char *, const char *, uint32_t, int, int, int, int, void *, void *, void *, void *);
extern VKIMP int ShowWindow(void *, int);
extern VKIMP char *GetCommandLineA(void);
extern VKIMP void *CreateFileA(const char *, uint32_t, uint32_t, void *, uint32_t, uint32_t, void *);
extern VKIMP int WriteFile(void *, const void *, uint32_t, uint32_t *, void *);
extern VKIMP int CloseHandle(void *);

extern VKIMP VkResult vkCreateInstance(const VkInstanceCreateInfo *, const VkAllocationCallbacks *, VkInstance *);
extern VKIMP void vkDestroyInstance(VkInstance, const VkAllocationCallbacks *);
extern VKIMP VkResult vkEnumeratePhysicalDevices(VkInstance, uint32_t *, VkPhysicalDevice *);
extern VKIMP void vkGetPhysicalDeviceProperties(VkPhysicalDevice, VkPhysicalDeviceProperties *);
extern VKIMP void vkGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *);
extern VKIMP void vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties *);
extern VKIMP VkResult vkGetPhysicalDeviceSurfaceSupportKHR(VkPhysicalDevice, uint32_t, VkSurfaceKHR, VkBool32 *);
extern VKIMP VkResult vkGetPhysicalDeviceSurfaceCapabilitiesKHR(VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR *);
extern VKIMP VkResult vkGetPhysicalDeviceSurfaceFormatsKHR(VkPhysicalDevice, VkSurfaceKHR, uint32_t *, VkSurfaceFormatKHR *);
extern VKIMP VkResult vkGetPhysicalDeviceSurfacePresentModesKHR(VkPhysicalDevice, VkSurfaceKHR, uint32_t *, VkPresentModeKHR *);
extern VKIMP VkResult vkCreateWin32SurfaceKHR(VkInstance, const void *, const VkAllocationCallbacks *, VkSurfaceKHR *);
extern VKIMP void vkDestroySurfaceKHR(VkInstance, VkSurfaceKHR, const VkAllocationCallbacks *);
extern VKIMP VkResult vkCreateDevice(VkPhysicalDevice, const VkDeviceCreateInfo *, const VkAllocationCallbacks *, VkDevice *);
extern VKIMP void vkDestroyDevice(VkDevice, const VkAllocationCallbacks *);
extern VKIMP void vkGetDeviceQueue(VkDevice, uint32_t, uint32_t, VkQueue *);
extern VKIMP VkResult vkCreateSwapchainKHR(VkDevice, const VkSwapchainCreateInfoKHR *, const VkAllocationCallbacks *, VkSwapchainKHR *);
extern VKIMP void vkDestroySwapchainKHR(VkDevice, VkSwapchainKHR, const VkAllocationCallbacks *);
extern VKIMP VkResult vkGetSwapchainImagesKHR(VkDevice, VkSwapchainKHR, uint32_t *, VkImage *);
extern VKIMP VkResult vkAcquireNextImageKHR(VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t *);
extern VKIMP VkResult vkQueuePresentKHR(VkQueue, const VkPresentInfoKHR *);
extern VKIMP VkResult vkQueueSubmit(VkQueue, uint32_t, const VkSubmitInfo *, VkFence);
extern VKIMP VkResult vkDeviceWaitIdle(VkDevice);
extern VKIMP VkResult vkCreateSemaphore(VkDevice, const VkSemaphoreCreateInfo *, const VkAllocationCallbacks *, VkSemaphore *);
extern VKIMP void vkDestroySemaphore(VkDevice, VkSemaphore, const VkAllocationCallbacks *);
extern VKIMP VkResult vkCreateFence(VkDevice, const VkFenceCreateInfo *, const VkAllocationCallbacks *, VkFence *);
extern VKIMP void vkDestroyFence(VkDevice, VkFence, const VkAllocationCallbacks *);
extern VKIMP VkResult vkWaitForFences(VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t);
extern VKIMP VkResult vkResetFences(VkDevice, uint32_t, const VkFence *);
extern VKIMP VkResult vkCreateCommandPool(VkDevice, const VkCommandPoolCreateInfo *, const VkAllocationCallbacks *, VkCommandPool *);
extern VKIMP void vkDestroyCommandPool(VkDevice, VkCommandPool, const VkAllocationCallbacks *);
extern VKIMP VkResult vkResetCommandPool(VkDevice, VkCommandPool, VkCommandPoolResetFlags);
extern VKIMP VkResult vkAllocateCommandBuffers(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
extern VKIMP VkResult vkBeginCommandBuffer(VkCommandBuffer, const VkCommandBufferBeginInfo *);
extern VKIMP VkResult vkEndCommandBuffer(VkCommandBuffer);
extern VKIMP void vkCmdPipelineBarrier(VkCommandBuffer, VkPipelineStageFlags, VkPipelineStageFlags, VkDependencyFlags, uint32_t, const VkMemoryBarrier *, uint32_t, const VkBufferMemoryBarrier *, uint32_t, const VkImageMemoryBarrier *);
extern VKIMP void vkCmdClearColorImage(VkCommandBuffer, VkImage, VkImageLayout, const VkClearColorValue *, uint32_t, const VkImageSubresourceRange *);
extern VKIMP void vkCmdCopyImageToBuffer(VkCommandBuffer, VkImage, VkImageLayout, VkBuffer, uint32_t, const VkBufferImageCopy *);
extern VKIMP VkResult vkCreateBuffer(VkDevice, const VkBufferCreateInfo *, const VkAllocationCallbacks *, VkBuffer *);
extern VKIMP void vkDestroyBuffer(VkDevice, VkBuffer, const VkAllocationCallbacks *);
extern VKIMP void vkGetBufferMemoryRequirements(VkDevice, VkBuffer, VkMemoryRequirements *);
extern VKIMP VkResult vkAllocateMemory(VkDevice, const VkMemoryAllocateInfo *, const VkAllocationCallbacks *, VkDeviceMemory *);
extern VKIMP void vkFreeMemory(VkDevice, VkDeviceMemory, const VkAllocationCallbacks *);
extern VKIMP VkResult vkBindBufferMemory(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
extern VKIMP VkResult vkMapMemory(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkMemoryMapFlags, void **);
extern VKIMP void vkUnmapMemory(VkDevice, VkDeviceMemory);
#endif

#if defined(NATIVE_MACOS)
extern uint64_t lysis_gfx_metal_layer_create(int32_t w, int32_t h);
extern void lysis_gfx_metal_pump(void);
#endif

typedef struct VkWin32SurfaceCreateInfoKHR_ {
    VkStructureType sType;
    const void *pNext;
    VkFlags flags;
    void *hinstance;
    void *hwnd;
} VkWin32SurfaceCreateInfoKHR_;

typedef struct VkMetalSurfaceCreateInfoEXT_ {
    VkStructureType sType;
    const void *pNext;
    VkFlags flags;
    const void *pLayer;
} VkMetalSurfaceCreateInfoEXT_;

#if defined(NATIVE_MACOS)
extern VkResult vkCreateMetalSurfaceEXT(VkInstance, const VkMetalSurfaceCreateInfoEXT_ *, const VkAllocationCallbacks *, VkSurfaceKHR *);
#endif

#define VK_ST_WIN32_SURFACE 1000009000u
#define VK_ST_METAL_SURFACE 1000217000u

static uint64_t now_ticks(void) {
#if defined(NATIVE_MACOS)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#else
    long long t = 0;
    QueryPerformanceCounter(&t);
    return (uint64_t)t;
#endif
}

static uint64_t tick_freq(void) {
#if defined(NATIVE_MACOS)
    return 1000000000ull;
#else
    long long f = 0;
    QueryPerformanceFrequency(&f);
    return (uint64_t)f;
#endif
}

#ifndef FRAMES_DEFAULT
#define FRAMES_DEFAULT 240
#endif
#ifndef NOVSYNC
#define NOVSYNC 0
#endif

static uint32_t parse_frames(int argc, char **argv) {
    uint32_t n = FRAMES_DEFAULT;
#if defined(NATIVE_MACOS)
    if (argc > 1) n = (uint32_t)atoi(argv[1]);
    (void)argv;
#else
    (void)argc; (void)argv;
    char *cl = GetCommandLineA();
    if (cl) {
        for (char *p = cl; *p; p++) {
            if (p[0] == '-' && p[1] == '-' && p[2] == 'f' && p[3] == 'r') {
                uint32_t v = 0;
                char *q = p;
                while (*q && (*q < '0' || *q > '9')) q++;
                while (*q >= '0' && *q <= '9') { v = v * 10 + (uint32_t)(*q - '0'); q++; }
                if (v > 0 && v < 100000) n = v;
                break;
            }
        }
    }
#endif
    return n;
}

static int is_novsync(int argc, char **argv) {
    (void)argc; (void)argv;
#if defined(NATIVE_MACOS)
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] == '-' && argv[i][2] == 'n') return 1;
    }
#endif
    if (NOVSYNC) return 1;
#if !defined(NATIVE_MACOS)
    char *cl = GetCommandLineA();
    if (cl) {
        for (char *p = cl; *p; p++) {
            if (p[0] == '-' && p[1] == '-' && p[2] == 'n' && p[3] == 'o') return 1;
        }
    }
#endif
    return 0;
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
    for (uint32_t i = 0; i < mp->memoryTypeCount; i++) {
        if ((bits & (1u << i)) && (mp->memoryTypes[i].propertyFlags & want) == want) return (int)i;
    }
    return -1;
}

int main(int argc, char **argv) {
    uint32_t frames = parse_frames(argc, argv);
    int novsync = is_novsync(argc, argv);

    void *hwnd = 0;
#if !defined(NATIVE_MACOS)
    hwnd = CreateWindowExA(0, "lysis", "lysis vk_clear", 0x00CF0000u, 20, 20, 960, 540, 0, 0, 0, 0);
    ShowWindow(hwnd, 5);
#endif

    static VkApplicationInfo app;
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pNext = 0;
    app.pApplicationName = "lysis-vk-clear";
    app.applicationVersion = 1;
    app.pEngineName = "lysis";
    app.engineVersion = 1;
    app.apiVersion = VK_API_VERSION_1_1;

    static const char *exts[4];
    uint32_t nexts = 0;
#if defined(NATIVE_MACOS)
    exts[nexts++] = "VK_KHR_surface";
    exts[nexts++] = "VK_EXT_metal_surface";
#else
    exts[nexts++] = "VK_KHR_surface";
    exts[nexts++] = "VK_KHR_win32_surface";
#endif

    static VkInstanceCreateInfo ici;
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pNext = 0;
    ici.flags = 0;
    ici.pApplicationInfo = &app;
    ici.enabledLayerCount = 0;
    ici.ppEnabledLayerNames = 0;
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
#if defined(NATIVE_MACOS)
    uint64_t layer = lysis_gfx_metal_layer_create(960, 540);
    static VkMetalSurfaceCreateInfoEXT_ mci;
    mci.sType = VK_ST_METAL_SURFACE;
    mci.pNext = 0;
    mci.flags = 0;
    mci.pLayer = (const void *)layer;
    r = vkCreateMetalSurfaceEXT(inst, &mci, 0, &surface);
#else
    static VkWin32SurfaceCreateInfoKHR_ wci;
    wci.sType = VK_ST_WIN32_SURFACE;
    wci.pNext = 0;
    wci.flags = 0;
    wci.hinstance = 0;
    wci.hwnd = hwnd;
    r = vkCreateWin32SurfaceKHR(inst, &wci, 0, &surface);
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
    qci.pNext = 0;
    qci.flags = 0;
    qci.queueFamilyIndex = qfi;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    const char *dexts[2];
    uint32_t ndext = 0;
    dexts[ndext++] = "VK_KHR_swapchain";
    dexts[ndext++] = "VK_KHR_portability_subset";
    static VkDeviceCreateInfo dci;
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.pNext = 0;
    dci.flags = 0;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledLayerCount = 0;
    dci.ppEnabledLayerNames = 0;
    dci.enabledExtensionCount = ndext;
    dci.ppEnabledExtensionNames = dexts;
    dci.pEnabledFeatures = 0;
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
    for (uint32_t i = 0; i < fc; i++) {
        if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM || fmts[i].format == VK_FORMAT_R8G8B8A8_UNORM) { sf = fmts[i]; break; }
    }
    uint32_t pc = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, surface, &pc, 0);
    VkPresentModeKHR pms[16];
    if (pc > 16) pc = 16;
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, surface, &pc, pms);
    VkPresentModeKHR pm = VK_PRESENT_MODE_FIFO_KHR;
    if (novsync) {
        for (uint32_t i = 0; i < pc; i++) {
            if (pms[i] == VK_PRESENT_MODE_IMMEDIATE_KHR) { pm = pms[i]; break; }
        }
        if (pm == VK_PRESENT_MODE_FIFO_KHR) {
            for (uint32_t i = 0; i < pc; i++) {
                if (pms[i] == VK_PRESENT_MODE_MAILBOX_KHR) { pm = pms[i]; break; }
            }
        }
    }
    VkExtent2D ext = caps.currentExtent;
    if (ext.width == 0xFFFFFFFFu || ext.width == 0) { ext.width = 960; ext.height = 540; }
    uint32_t img_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && img_count > caps.maxImageCount) img_count = caps.maxImageCount;
    static VkSwapchainCreateInfoKHR sci;
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.pNext = 0;
    sci.flags = 0;
    sci.surface = surface;
    sci.minImageCount = img_count;
    sci.imageFormat = sf.format;
    sci.imageColorSpace = sf.colorSpace;
    sci.imageExtent = ext;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.queueFamilyIndexCount = 0;
    sci.pQueueFamilyIndices = 0;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = pm;
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = 0;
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
    cpci.pNext = 0;
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpci.queueFamilyIndex = qfi;
    VkCommandPool pool = 0;
    vkCreateCommandPool(dev, &cpci, 0, &pool);
    static VkCommandBufferAllocateInfo cbai;
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.pNext = 0;
    cbai.commandPool = pool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    VkCommandBuffer cmd = 0;
    vkAllocateCommandBuffers(dev, &cbai, &cmd);

    static VkSemaphoreCreateInfo sci2;
    sci2.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    sci2.pNext = 0;
    sci2.flags = 0;
    VkSemaphore acq_sem = 0;
    vkCreateSemaphore(dev, &sci2, 0, &acq_sem);
    VkSemaphore render_sems[8];
    for (uint32_t i = 0; i < nimg; i++) { render_sems[i] = 0; vkCreateSemaphore(dev, &sci2, 0, &render_sems[i]); }
    static VkFenceCreateInfo fci;
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.pNext = 0;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VkFence fence = 0;
    vkCreateFence(dev, &fci, 0, &fence);

    static VkBufferCreateInfo bci;
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.pNext = 0;
    bci.flags = 0;
    bci.size = (VkDeviceSize)ext.width * (VkDeviceSize)ext.height * 4;
    bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    bci.queueFamilyIndexCount = 0;
    bci.pQueueFamilyIndices = 0;
    VkBuffer sbuf = 0;
    vkCreateBuffer(dev, &bci, 0, &sbuf);
    static VkMemoryRequirements mreq;
    vkGetBufferMemoryRequirements(dev, sbuf, &mreq);
    static VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    int mt = pick_mem_type(&mp, mreq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    static VkMemoryAllocateInfo mai;
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.pNext = 0;
    mai.allocationSize = mreq.size;
    mai.memoryTypeIndex = (uint32_t)mt;
    VkDeviceMemory smem = 0;
    vkAllocateMemory(dev, &mai, 0, &smem);
    vkBindBufferMemory(dev, sbuf, smem, 0);

    uint64_t t0 = now_ticks();
    for (uint32_t f = 0; f < frames; f++) {
        vkWaitForFences(dev, 1, &fence, VK_TRUE, ~0ull);
        vkResetFences(dev, 1, &fence);
        uint32_t idx = 0;
        r = vkAcquireNextImageKHR(dev, sc, ~0ull, acq_sem, 0, &idx);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) { printf("ACQUIRE rc=%d frame=%u\n", (int)r, (unsigned)f); break; }
        vkResetCommandPool(dev, pool, 0);
        static VkCommandBufferBeginInfo bi;
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.pNext = 0;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        bi.pInheritanceInfo = 0;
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
        range.baseMipLevel = 0;
        range.levelCount = 1;
        range.baseArrayLayer = 0;
        range.layerCount = 1;
        vkCmdClearColorImage(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &range);
        if (f == 0) {
            img_barrier(cmd, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
            static VkBufferImageCopy reg;
            reg.bufferOffset = 0;
            reg.bufferRowLength = 0;
            reg.bufferImageHeight = 0;
            reg.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            reg.imageSubresource.mipLevel = 0;
            reg.imageSubresource.baseArrayLayer = 0;
            reg.imageSubresource.layerCount = 1;
            reg.imageOffset.x = 0; reg.imageOffset.y = 0; reg.imageOffset.z = 0;
            reg.imageExtent.width = ext.width; reg.imageExtent.height = ext.height; reg.imageExtent.depth = 1;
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
        si.pNext = 0;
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
        pi.pNext = 0;
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &render_sems[idx];
        pi.swapchainCount = 1;
        pi.pSwapchains = &sc;
        pi.pImageIndices = &idx;
        pi.pResults = 0;
        r = vkQueuePresentKHR(queue, &pi);
        if (f == 0) {
            vkWaitForFences(dev, 1, &fence, VK_TRUE, ~0ull);
            void *mapped = 0;
            vkMapMemory(dev, smem, 0, (VkDeviceSize)ext.width * ext.height * 4, 0, &mapped);
            if (mapped) {
                unsigned char *src = (unsigned char *)mapped;
                uint32_t px = *(uint32_t *)mapped;
                printf("PIXEL %x\n", (unsigned)px);
#if !defined(NATIVE_MACOS)
                static unsigned char ppm[960 * 540 * 3];
                static char hdr[64];
                uint32_t npix = ext.width * ext.height;
                if (npix > 960 * 540) npix = 960 * 540;
                int hn = 0;
                const char *h = "P6\n";
                while (h[hn]) { hdr[hn] = h[hn]; hn++; }
                char num[16]; int nl = 0;
                uint32_t vv = ext.width; int k = 0;
                if (vv == 0) num[k++] = '0';
                while (vv) { num[k++] = (char)('0' + vv % 10); vv /= 10; }
                for (int j = k - 1; j >= 0; j--) hdr[hn++] = num[j];
                hdr[hn++] = ' ';
                vv = ext.height; k = 0;
                if (vv == 0) num[k++] = '0';
                while (vv) { num[k++] = (char)('0' + vv % 10); vv /= 10; }
                for (int j = k - 1; j >= 0; j--) hdr[hn++] = num[j];
                hdr[hn++] = ' '; hdr[hn++] = '2'; hdr[hn++] = '5'; hdr[hn++] = '5'; hdr[hn++] = '\n';
                for (uint32_t i = 0; i < npix; i++) {
                    ppm[i * 3 + 0] = src[i * 4 + 2];
                    ppm[i * 3 + 1] = src[i * 4 + 1];
                    ppm[i * 3 + 2] = src[i * 4 + 0];
                }
                void *fh = CreateFileA("vk_clear_frame.ppm", 0x40000000u, 0, 0, 2, 0x80u, 0);
                if (fh && fh != (void *)(long long)-1) {
                    uint32_t wr = 0;
                    WriteFile(fh, hdr, (uint32_t)hn, &wr, 0);
                    WriteFile(fh, ppm, npix * 3, &wr, 0);
                    CloseHandle(fh);
                    printf("FRAME_DUMP %u %u\n", (unsigned)ext.width, (unsigned)ext.height);
                }
#endif
                vkUnmapMemory(dev, smem);
            }
        }
    }
    vkDeviceWaitIdle(dev);
    uint64_t t1 = now_ticks();
    uint64_t freq = tick_freq();
    uint64_t dt = t1 - t0;
    if (dt == 0) dt = 1;
    uint64_t fps100 = ((uint64_t)frames * freq * 100ull) / dt;
    uint64_t us = (dt * 1000000ull) / freq;
    printf("RESULT frames=%u us=%u fps_x100=%u mode=%u\n", (unsigned)frames, (unsigned)us, (unsigned)fps100, (unsigned)pm);

#if !defined(NATIVE_MACOS)
    ExitProcess(0);
#else
    return 0;
#endif
}

#if !defined(NATIVE_MACOS)
int _fltused = 1;
void mainCRTStartup(void) {
    int rc = main(0, 0);
    ExitProcess((uint32_t)rc);
}
#endif
