// Offline compiler for optional, locally supplied Skybox artwork.
#include <windows.h>
#include <objidl.h>
#include <compressapi.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
using std::max;
using std::min;
#include <gdiplus.h>

namespace fs=std::filesystem;

// Bake the final 768px GPU layer rather than storing a source image.
static std::string rabbitCoat(const fs::path& path) {
    constexpr int side=768;
    std::string layer(side*side*4,0);
    Gdiplus::Bitmap source(path.c_str());
    Gdiplus::Bitmap target(side,side,side*4,PixelFormat32bppARGB,
                           reinterpret_cast<BYTE*>(layer.data()));
    Gdiplus::Graphics draw(&target);
    draw.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    if (source.GetLastStatus()!=Gdiplus::Ok || draw.DrawImage(&source,0,0,side,side)!=Gdiplus::Ok)
        throw std::runtime_error("Cannot bake rabbit coat");
    return layer;
}

int wmain(int argc,wchar_t** argv) try {
    if (argc<4) throw std::runtime_error("Usage: SkyboxArt output.rc id inputs...");
    fs::path rc=argv[1],bin=rc;
    bin.replace_extension(".bin");
    fs::create_directories(rc.parent_path());
    std::string bytes;
    for (int i=3;i<argc;++i) {
        fs::path path=argv[i];
        if (path.extension()==".png") {
            Gdiplus::GdiplusStartupInput startup;
            ULONG_PTR token=0;
            if (Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok)
                throw std::runtime_error("Cannot initialize image decoder");
            bytes+=rabbitCoat(path);
            Gdiplus::GdiplusShutdown(token);
        } else {
            std::ifstream input(path,std::ios::binary);
            if (!input) throw std::runtime_error("Missing artwork");
            bytes.append(std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>());
        }
    }
    // Delta-code adjacent 32-bit pixels / vertex components by byte lane.
    if (bytes.empty() || bytes.size()>16*1024*1024) throw std::runtime_error("Invalid artwork size");
    auto data=reinterpret_cast<BYTE*>(bytes.data());
    for (size_t i=bytes.size();i-->4;) data[i]=BYTE(data[i]-data[i-4]);
    COMPRESSOR_HANDLE codec=nullptr;
    SIZE_T size=0;
    if (!CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF,nullptr,&codec))
        throw std::runtime_error("Cannot initialize art compressor");
    Compress(codec,data,bytes.size(),nullptr,0,&size);
    std::string packed(size,0);
    const bool ok=Compress(codec,data,bytes.size(),packed.data(),packed.size(),&size)!=FALSE;
    CloseCompressor(codec);
    if (!ok) throw std::runtime_error("Cannot compress artwork");
    std::ofstream payload(bin,std::ios::binary);
    payload.write(packed.data(),std::streamsize(size));
    payload.close();
    if (!payload) throw std::runtime_error("Cannot write artwork");
    std::ofstream script(rc);
    script<<"#pragma code_page(65001)\n"<<std::stoi(argv[2])<<" RCDATA \""<<bin.generic_u8string()<<"\"\n";
    script.close();
    if (!script) throw std::runtime_error("Cannot write art resource script");
    return 0;
} catch (const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';
    return 1;
}
