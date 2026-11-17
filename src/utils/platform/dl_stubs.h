//
// Created by Riley J. Theriault (she/her) on 11/16/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_DL_STUBS_H
#define ORANGERPCD_DL_STUBS_H

#include <dlfcn.h>
#include <stddef.h>

// ReSharper disable once CppNonInlineFunctionDefinitionInHeaderFile
void * dlopen(const char * filename, const int flag) {
    (void)(filename); (void)(flag);
    return NULL;
}

// ReSharper disable once CppNonInlineFunctionDefinitionInHeaderFile
char * dlerror() {
    return "Dynamic loading not supported in static binary";
}

// ReSharper disable once CppNonInlineFunctionDefinitionInHeaderFile
void * dlsym(void * handle, const char * symbol) {
    (void)(handle); (void)(symbol);
    return NULL;
}

// ReSharper disable once CppNonInlineFunctionDefinitionInHeaderFile
int dlclose(void * handle) {
    (void)(handle);
    return -1;
}

// ReSharper disable once CppNonInlineFunctionDefinitionInHeaderFile
int dladdr(const void * addr, Dl_info * info) {
    (void)(addr); (void)(info);
    return 0;
}

#endif //ORANGERPCD_DL_STUBS_H
