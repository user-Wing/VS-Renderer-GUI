#pragma once
#include <d3d11.h>
#include <memory>

namespace vsr::linalg {
struct Network;
struct Filter {
    std::shared_ptr<Network> net;
    bool failed=false;
    unsigned model=0;
    void identify(const char* bytes, size_t length, unsigned count);
    bool run(ID3D11DeviceContext*, ID3D11Texture2D* input, ID3D11Texture2D* output);
};
}
