#pragma once
#include <d3d11.h>
#include <memory>
#include <string>

namespace vsr::moe {
struct Graphics;
struct ShaderFilter {
    std::shared_ptr<Graphics> graph;
    unsigned model=0,passes=0;
    bool failed=false;
    std::wstring directory;
    void identify(const char* bytes,size_t length,unsigned count,const char* path);
    bool prepare(ID3D11DeviceContext*,unsigned mode,unsigned width,unsigned height,
                 unsigned targetWidth,unsigned targetHeight,unsigned& outWidth,unsigned& outHeight);
    bool run(ID3D11DeviceContext*,ID3D11Texture2D*,ID3D11Texture2D*);
};
struct Network;
struct Filter {
    std::shared_ptr<Network> net;
    bool matched=false,failed=false;
    void identify(const char* bytes, size_t length, unsigned count);
    bool run(ID3D11DeviceContext*, ID3D11Texture2D* input, ID3D11Texture2D* output, unsigned mode);
};
}
