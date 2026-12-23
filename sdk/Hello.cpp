// Build with Visual Studio x86 Native Tools using build-example.cmd.
#define ATHENA_BUILD_PLUGIN
#include "AthenaPlugin.h"

static int ATHENA_CALL start(const AthenaHostV1* host){
    if(!host || host->size<sizeof(AthenaHostV1) || host->abi!=ATHENA_ABI_V1 ||
       host->gameBuild!=ATHENA_VICTORIA2_CN_304) return 0;
    host->logUtf8("Hello from the Athena example plugin.");
    return 1;
}
extern "C" const AthenaPluginV1* ATHENA_CALL AthenaPluginQuery(){
    static const AthenaPluginV1 plugin{
        sizeof(AthenaPluginV1),ATHENA_ABI_V1,"Example.Hello","1.0.0",start
    };
    return &plugin;
}
