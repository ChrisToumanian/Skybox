#pragma once
#include <windows.h>
#include <compressapi.h>
#include <stdexcept>
#include <string>

namespace skybox {
// Platform resources built by tools/pack_art.cpp. The unpacked bytes
// live only in memory and follow the engine's LOD or atlas layout.
inline std::string packedArt(unsigned id) {
    HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
    void* src=res ? LockResource(LoadResource(nullptr,res)) : nullptr;
    if (!src) throw std::runtime_error("Missing compiled artwork");
    const DWORD bytes=SizeofResource(nullptr,res);
    DECOMPRESSOR_HANDLE codec=nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&codec))
        throw std::runtime_error("Cannot initialize artwork loader");
    SIZE_T size=0;
    Decompress(codec,src,bytes,nullptr,0,&size);
    const bool valid=size>0 && size<=16*1024*1024;
    std::string decoded(valid ? size : 0,0);
    const bool ok=valid && Decompress(codec,src,bytes,decoded.data(),decoded.size(),&size);
    CloseDecompressor(codec);
    if (!ok || size!=decoded.size()) throw std::runtime_error("Invalid compiled artwork");
    auto data=reinterpret_cast<BYTE*>(decoded.data());
    for (size_t i=4;i<size;++i) data[i]=BYTE(data[i]+data[i-4]);
    return decoded;
}
} // namespace skybox
