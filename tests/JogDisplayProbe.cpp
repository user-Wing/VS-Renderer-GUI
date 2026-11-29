// Capture only the video test's supplied desktop region. CSV timestamps refer to
// composed desktop images. VSR_JOG_DISPLAY_ACK optionally publishes pixel changes.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>

using Microsoft::WRL::ComPtr;

int main(int argc,char** argv) {
    if (argc!=5) {
        std::cerr<<"usage: vsr_jog_display_probe output.csv seconds center.txt stop-file\n";
        return 2;
    }
    SetProcessDPIAware();
    int x=0,y=0;
    if (!(std::ifstream(argv[3])>>x>>y)) return 2;
    std::ofstream csv(argv[1]);
    if (!csv) return 2;
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return 3;
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<IDXGIOutput> output;
    DXGI_OUTPUT_DESC desc{};
    bool found=false;
    for (UINT a=0; !found && factory->EnumAdapters1(a,adapter.ReleaseAndGetAddressOf())==S_OK; ++a) {
        for (UINT i=0; adapter->EnumOutputs(i,output.ReleaseAndGetAddressOf())==S_OK; ++i) {
            if (SUCCEEDED(output->GetDesc(&desc)) && desc.AttachedToDesktop && PtInRect(&desc.DesktopCoordinates,{x,y})) {
                found=true;
                break;
            }
        }
    }
    if (!found) return 3;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,
            D3D11_SDK_VERSION,&device,nullptr,&context))) return 4;
    ComPtr<IDXGIOutput1> output1;
    ComPtr<IDXGIOutputDuplication> duplication;
    if (FAILED(output.As(&output1)) || FAILED(output1->DuplicateOutput(device.Get(),&duplication))) return 4;
    DXGI_OUTDUPL_DESC display{};
    duplication->GetDesc(&display);
    if (display.ModeDesc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM) return 4;
    constexpr UINT width=192,height=108;
    x-=desc.DesktopCoordinates.left; y-=desc.DesktopCoordinates.top;
    if (x<int(width/2) || y<int(height/2) || x+width/2>display.ModeDesc.Width ||
        y+height/2>display.ModeDesc.Height) return 2;
    const D3D11_BOX box{UINT(x-width/2),UINT(y-height/2),0,UINT(x+width/2),UINT(y+height/2),1};
    D3D11_TEXTURE2D_DESC region{};
    region.Width=width; region.Height=height; region.MipLevels=region.ArraySize=region.SampleDesc.Count=1;
    region.Format=display.ModeDesc.Format; region.Usage=D3D11_USAGE_STAGING; region.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(device->CreateTexture2D(&region,nullptr,&staging))) return 5;
    wchar_t name[256]{};
    const auto length=GetEnvironmentVariableW(L"VSR_JOG_DISPLAY_ACK",name,256);
    HANDLE mapping=nullptr;
    LONG* changed=nullptr;
    if (length) {
        if (length>=256) return 2;
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(LONG),name);
        if (!mapping || GetLastError()==ERROR_ALREADY_EXISTS) return 5;
        changed=static_cast<LONG*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(LONG)));
        if (!changed) return 5;
    }
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST);
    const auto end=GetTickCount64()+1000ull*std::atoi(argv[2]);
    ULONGLONG nextStopCheck=0;
    std::uint64_t previous=0;
    csv<<"qpc,frames,hash\n";
    while (GetTickCount64()<end) {
        if (GetTickCount64()>=nextStopCheck) {
            if (GetFileAttributesA(argv[4])!=INVALID_FILE_ATTRIBUTES) break;
            nextStopCheck=GetTickCount64()+100;
        }
        DXGI_OUTDUPL_FRAME_INFO info{};
        ComPtr<IDXGIResource> resource;
        const auto hr=duplication->AcquireNextFrame(16,&info,&resource);
        if (hr==DXGI_ERROR_WAIT_TIMEOUT) continue;
        if (FAILED(hr)) return 6;
        if (info.LastPresentTime.QuadPart) {
            ComPtr<ID3D11Texture2D> source;
            if (FAILED(resource.As(&source))) return 6;
            context->CopySubresourceRegion(staging.Get(),0,0,0,0,source.Get(),0,&box);
        }
        duplication->ReleaseFrame();
        if (!info.LastPresentTime.QuadPart) continue;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped))) return 6;
        std::uint64_t hash=14695981039346656037ull;
        for (UINT row=0;row<height;row+=4) {
            auto* pixels=reinterpret_cast<const std::uint32_t*>(static_cast<const char*>(mapped.pData)+row*mapped.RowPitch);
            for (UINT col=0;col<width;col+=4) hash=(hash^(pixels[col]&0xffffff))*1099511628211ull;
        }
        context->Unmap(staging.Get(),0);
        if (changed && hash!=previous) InterlockedIncrement(changed);
        previous=hash;
        csv<<info.LastPresentTime.QuadPart<<','<<info.AccumulatedFrames<<','<<hash<<'\n';
    }
    if (changed) UnmapViewOfFile(changed);
    if (mapping) CloseHandle(mapping);
    return csv.good()?0:7;
}
