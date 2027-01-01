#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
int main(void) {
    long page = sysconf(_SC_PAGESIZE);
    printf("Device page size %ld\n", page);
    if (page != 16384) return 1;
    void *handle = dlopen("./libthumbmesh_native.so", RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        puts(dlerror());
        return 2;
    }
    puts("Loaded release library");
    dlclose(handle);
    return 0;
}
