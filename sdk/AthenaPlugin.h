#pragma once
#include <stdint.h>
#include <stddef.h>

// Athena ABI v1, MSVC Win32. All buffers remain owned by the module that created them.
// Plugin setup runs on the game's initialization thread, outside DllMain.
#if !defined(_M_IX86)
#error This Victoria II build requires an x86 DLL.
#endif
#define ATHENA_ABI_V1 1u
#define ATHENA_VICTORIA2_CN_304 0x03040001u
#define ATHENA_CALL __stdcall
#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push,4)
typedef struct AthenaHostV1 {
    uint32_t size;
    uint32_t abi;
    uint32_t gameBuild;
    const wchar_t* gameDir;
    const wchar_t* pluginsDir;
    const wchar_t* iniPath;
    void (ATHENA_CALL *logUtf8)(const char* text);
} AthenaHostV1;

typedef struct AthenaPluginV1 {
    uint32_t size;
    uint32_t abi;
    const char* id;       // Stable, unique, 1..80 ASCII letters, digits, dots, underscores or hyphens.
    const char* version;
    int (ATHENA_CALL *start)(const AthenaHostV1* host); // 1 = active, 0 = declined.
} AthenaPluginV1;
#pragma pack(pop)

typedef const AthenaPluginV1* (ATHENA_CALL *AthenaQueryFn)(void);
const AthenaPluginV1* ATHENA_CALL AthenaPluginQuery(void);
#ifdef __cplusplus
}
#endif
#ifdef ATHENA_BUILD_PLUGIN
#pragma comment(linker,"/EXPORT:AthenaPluginQuery=_AthenaPluginQuery@0")
#endif
