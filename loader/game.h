#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <cstdio>
#include <vector>
#include <cstring>
namespace athena {
namespace fs=std::filesystem;
inline bool supported(const fs::path& exe){
    if(_wcsicmp(exe.filename().c_str(),L"v2game.exe")!=0) return false;
    FILE* f=nullptr;
    if(_wfopen_s(&f,exe.c_str(),L"rb")) return false;
    std::vector<unsigned char> bytes(12302848);
    bool ok=fread(bytes.data(),1,bytes.size(),f)==bytes.size() && fgetc(f)==EOF;
    fclose(f);
    if(!ok) return false;
    BCRYPT_ALG_HANDLE alg{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
    unsigned char digest[32];
    auto status=BCryptHash(alg,nullptr,0,bytes.data(),(ULONG)bytes.size(),digest,sizeof digest);
    BCryptCloseAlgorithmProvider(alg,0);
    constexpr unsigned char expected[]={
      0x27,0x11,0x6a,0xc6,0xf1,0xc9,0xfd,0x3b,0x8d,0x77,0xee,0xe7,0xb1,0x6a,0x80,0xe4,
      0xb0,0xbc,0x08,0x44,0x68,0x19,0x69,0xad,0x6c,0x67,0x4b,0x8c,0x8f,0xf6,0x94,0xb9};
    return status>=0 && memcmp(expected,digest,32)==0;
}

}
