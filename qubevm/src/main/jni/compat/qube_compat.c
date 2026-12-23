
#include <dlfcn.h>
#include <jni.h>
#include <malloc.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "qube_logutils.h"
#include "qube_compat.h"

JavaVM *jvm = NULL;
jobject jobj = NULL;
jclass jcls = NULL;
pthread_mutex_t fd_lock;
const char * storage_base_dir;
const char * qube_base_dir;

void set_jni(JNIEnv* env, jobject obj1, jclass jclass1,
    const char * storage_dir, const char * base_dir) {
	if (pthread_mutex_init(&fd_lock, NULL) != 0) {
		LOGE("JNI Mutex init failed");
		return;
	}
	jint rs = (*env)->GetJavaVM(env, &jvm);
	jobj = (*env)->NewGlobalRef(env, obj1);
	jcls = (jclass) (*env)->NewGlobalRef(env, jclass1);
	qube_base_dir = base_dir;
	storage_base_dir = storage_dir;
}

void *
valloc (size_t size)
{
  return memalign (getpagesize (), size);
}

// Minimal Android HAL structs to open Vulkan driver modules via HMI
typedef struct qube_hw_device qube_hw_device;

typedef struct {
    int (*open)(const void *module, const char *id, qube_hw_device **device);
} qube_hw_methods;

typedef struct {
    uint32_t tag;
    uint16_t module_api_version;
    uint16_t hal_api_version;
    const char *id;
    const char *name;
    const char *author;
    qube_hw_methods *methods;
    void *dso;
    uint64_t reserved[25];
} qube_hw_module;

// Vulkan HAL device layout (arm64); entry points follow close()
struct qube_hw_device {
    uint32_t tag;
    uint32_t version;
    qube_hw_module *module;
    uint64_t reserved[12];
    int (*close)(qube_hw_device *device);
    void *enumerate_instance_extension_properties;
    void *create_instance;
    void *get_instance_proc_addr;
};

// Cache the loaded driver so QEMU's probe and DXVK share one dlopen handle
static pthread_mutex_t vk_driver_lock = PTHREAD_MUTEX_INITIALIZER;
static void *vk_driver_handle = NULL;
static void *vk_driver_get_proc = NULL;
static char *vk_driver_path = NULL;

// Load a custom Vulkan HAL driver directly via HMI and return vkGetInstanceProcAddr
void *
qube_open_driver (const char *path)
{
    if (!path || path[0] == '\0') {
        return NULL;
    }

    pthread_mutex_lock(&vk_driver_lock);

    if (vk_driver_get_proc && vk_driver_path && strcmp(vk_driver_path, path) == 0) {
        void *cached = vk_driver_get_proc;
        pthread_mutex_unlock(&vk_driver_lock);
        return cached;
    }

    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        LOGE("qube_open_driver: dlopen(%s) failed: %s", path, dlerror());
        pthread_mutex_unlock(&vk_driver_lock);
        return NULL;
    }

    // Android Vulkan drivers export their HAL module info as HMI
    qube_hw_module *module = (qube_hw_module *)dlsym(lib, "HMI");
    if (!module || !module->methods || !module->methods->open) {
        LOGE("qube_open_driver: HMI symbol missing or invalid in %s", path);
        dlclose(lib);
        pthread_mutex_unlock(&vk_driver_lock);
        return NULL;
    }

    // Open the "vk0" device to obtain get_instance_proc_addr directly from the driver
    qube_hw_device *device = NULL;
    int rc = module->methods->open(module, "vk0", &device);
    if (rc != 0 || !device || !device->get_instance_proc_addr) {
        LOGE("qube_open_driver: HMI open(vk0) failed for %s (rc=%d)", path, rc);
        dlclose(lib);
        pthread_mutex_unlock(&vk_driver_lock);
        return NULL;
    }

    vk_driver_handle = lib;
    vk_driver_get_proc = device->get_instance_proc_addr;
    free(vk_driver_path);
    vk_driver_path = strdup(path);
    LOGI("qube_open_driver: loaded custom Vulkan driver %s (get_proc=%p)", path, vk_driver_get_proc);

    void *result = vk_driver_get_proc;
    pthread_mutex_unlock(&vk_driver_lock);
    return result;
}
