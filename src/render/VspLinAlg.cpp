#include "VspLinAlg.h"
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <bcrypt.h>
#include <string>
#include <vector>
#include <cstdio>
#include <source_location>
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"d3d12.lib")

namespace vsr::linalg {
using Microsoft::WRL::ComPtr;
#include "VspWeights.h"

void Filter::identify(const char* bytes,size_t length,unsigned count) {
    for(auto& p:packages){
        if(length!=p.bytes || count!=52)continue;
        BCRYPT_ALG_HANDLE alg{};
        if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0))return;
        unsigned char digest[32];
        auto status=BCryptHash(alg,nullptr,0,(PUCHAR)bytes,p.bytes,digest,sizeof(digest));
        BCryptCloseAlgorithmProvider(alg,0);
        if(status)continue;
        std::string key;
        for(auto b:digest){char hex[3];sprintf_s(hex,"%02x",b);key+=hex;}
        if(key==p.hash){model=p.model;return;}
    }
}

static void check(HRESULT hr, std::source_location here=std::source_location::current()){
    if(FAILED(hr)){
        fprintf(stderr,"[LinAlg] D3D11 fallback line=%u hr=%08lx\n",here.line(),hr);
        throw hr;
    }
}

struct Network {
    ComPtr<ID3D12DeviceFactory> factory;
    ComPtr<ID3D12Device> dev;
    ComPtr<ID3D11DeviceContext4> ctx;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D11Fence> shared;
    ComPtr<ID3D11Texture2D> in11,out11;
    ComPtr<ID3D12Resource> in,out,features,params,readback;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12DescriptorHeap> heap;
    ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12QueryHeap> clock;
    std::vector<ComPtr<ID3D12PipelineState>> pipelines;
    UINT64 value=0,freq=0;
    unsigned stamps=0;

    ComPtr<ID3D12Resource> buffer(UINT size,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
        D3D12_HEAP_PROPERTIES props{type};
        D3D12_RESOURCE_DESC d{};
        d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=size;d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(type==D3D12_HEAP_TYPE_DEFAULT)d.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        ComPtr<ID3D12Resource> res;
        check(dev->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&res)));
        return res;
    }
    void init(ID3D11DeviceContext* c,unsigned model){
        check(c->QueryInterface(IID_PPV_ARGS(&ctx)));
        ComPtr<ID3D11Device> d11;c->GetDevice(&d11);
        ComPtr<ID3D11Device5> device;check(d11.As(&device));
        ComPtr<IDXGIDevice> dx;check(d11.As(&dx));
        ComPtr<IDXGIAdapter> adapter;check(dx->GetAdapter(&adapter));
        DXGI_ADAPTER_DESC desc{};check(adapter->GetDesc(&desc));
        check(desc.VendorId!=0x1414?S_OK:E_NOTIMPL);
        ComPtr<ID3D12SDKConfiguration1> sdk;
        auto getInterface=reinterpret_cast<decltype(&D3D12GetInterface)>(
            GetProcAddress(GetModuleHandleW(L"d3d12.dll"),"D3D12GetInterface"));
        check(getInterface?getInterface(CLSID_D3D12SDKConfiguration,IID_PPV_ARGS(&sdk)):E_NOTIMPL);
        check(sdk->CreateDeviceFactory(621,".\\D3D12\\",IID_PPV_ARGS(&factory)));
        check(factory->CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_12_0,IID_PPV_ARGS(&dev)));
        D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_10};
        check(dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL,&sm,sizeof(sm)));
        D3D12_FEATURE_DATA_LINEAR_ALGEBRA_SUPPORT tier{};
        check(dev->CheckFeatureSupport(D3D12_FEATURE_LINEAR_ALGEBRA_SUPPORT,&tier,sizeof(tier)));
        D3D12_FEATURE_DATA_LINEAR_ALGEBRA_MATRIX_OPERATION_SUPPORT op{};
        op.OperationType=D3D12_LINEAR_ALGEBRA_OPERATION_TYPE_WAVE_MATRIX_MULTIPLY;
        op.WaveMatrixMultiply.Inputs={32,D3D12_LINEAR_ALGEBRA_DATATYPE_FLOAT16,D3D12_LINEAR_ALGEBRA_DATATYPE_FLOAT16,D3D12_LINEAR_ALGEBRA_DATATYPE_FLOAT32};
        op.WaveMatrixMultiply.Shape={16,16,16};
        check(dev->CheckFeatureSupport(D3D12_FEATURE_LINEAR_ALGEBRA_MATRIX_OPERATION_SUPPORT,&op,sizeof(op)));
        auto flags=op.WaveMatrixMultiply.SupportFlags;
        fprintf(stderr,"[LinAlg] GPU=%ls LUID=%08lx:%08lx SM=%x tier=%x wave32 FP16xFP16->FP32 16x16x16 flags=%x model=%u\n",
                desc.Description,desc.AdapterLuid.HighPart,desc.AdapterLuid.LowPart,sm.HighestShaderModel,tier.LinearAlgebraTier,flags,model);
        check(sm.HighestShaderModel>=D3D_SHADER_MODEL_6_10 && tier.LinearAlgebraTier && (flags&7)==1?S_OK:E_NOTIMPL);
        D3D12_COMMAND_QUEUE_DESC q{};check(dev->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
        check(dev->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(&fence)));
        HANDLE handle{};
        check(dev->CreateSharedHandle(fence.Get(),nullptr,GENERIC_ALL,nullptr,&handle));
        HRESULT opened=device->OpenSharedFence(handle,IID_PPV_ARGS(&shared));CloseHandle(handle);check(opened);
        auto texture=[&](unsigned scale,ComPtr<ID3D12Resource>& res,ComPtr<ID3D11Texture2D>& tex){
            D3D11_TEXTURE2D_DESC d{};
            d.Width=1920*scale;d.Height=1080*scale;d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
            d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET|D3D11_BIND_UNORDERED_ACCESS;
            d.MiscFlags=D3D11_RESOURCE_MISC_SHARED|D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
            check(device->CreateTexture2D(&d,nullptr,&tex));
            ComPtr<IDXGIResource1> resource;check(tex.As(&resource));
            check(resource->CreateSharedHandle(nullptr,DXGI_SHARED_RESOURCE_READ|DXGI_SHARED_RESOURCE_WRITE,nullptr,&handle));
            auto hr=dev->OpenSharedHandle(handle,IID_PPV_ARGS(&res));CloseHandle(handle);check(hr);
        };
        texture(1,in,in11);texture(2,out,out11);
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,2,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE};
        check(dev->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap)));
        auto cpu=heap->GetCPUDescriptorHandleForHeapStart();
        dev->CreateShaderResourceView(in.Get(),nullptr,cpu);
        cpu.ptr+=dev->GetDescriptorHandleIncrementSize(hd.Type);
        dev->CreateUnorderedAccessView(out.Get(),nullptr,nullptr,cpu);
        D3D12_DESCRIPTOR_RANGE ranges[]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,1,0,0,1}};
        D3D12_ROOT_PARAMETER p[5]{};
        p[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;p[0].DescriptorTable={2,ranges};
        p[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;p[1].Descriptor={1,0};
        for(UINT j=2;j<4;j++){p[j].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;p[j].Descriptor={j-1,0};}
        p[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;p[4].Constants={0,0,1};
        D3D12_ROOT_SIGNATURE_DESC rd{5,p};
        ComPtr<ID3DBlob> blob;check(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr));
        check(dev->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)));
        check(dev->CreateCommandAllocator(q.Type,IID_PPV_ARGS(&alloc)));
        check(dev->CreateCommandList(0,q.Type,alloc.Get(),nullptr,IID_PPV_ARGS(&list)));
        params=buffer(sizeof(weights),D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
        void* ptr;check(params->Map(0,nullptr,&ptr));memcpy(ptr,weights,sizeof(weights));params->Unmap(0,nullptr);
        constexpr UINT plane=1922*1082*32;
        features=buffer(plane*4,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        D3D12_QUERY_HEAP_DESC query{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,32};
        check(dev->CreateQueryHeap(&query,IID_PPV_ARGS(&clock)));
        check(queue->GetTimestampFrequency(&freq));
        readback=buffer(256,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        list->SetComputeRootSignature(root.Get());
        list->SetDescriptorHeaps(1,heap.GetAddressOf());
        list->SetComputeRootDescriptorTable(0,heap->GetGPUDescriptorHandleForHeapStart());
        list->SetComputeRootShaderResourceView(1,params->GetGPUVirtualAddress());
        auto kernel=[&](auto& code){
            D3D12_COMPUTE_PIPELINE_STATE_DESC ps{};ps.pRootSignature=root.Get();ps.CS={code,sizeof(code)};
            ComPtr<ID3D12PipelineState> pipeline;
            check(dev->CreateComputePipelineState(&ps,IID_PPV_ARGS(&pipeline)));
            pipelines.push_back(pipeline);return pipeline.Get();
        };
        auto stamp=[&]{list->EndQuery(clock.Get(),D3D12_QUERY_TYPE_TIMESTAMP,stamps++);};
        auto dispatch=[&](ID3D12PipelineState* ps,UINT offset,UINT a,UINT b,UINT x,UINT y,UINT z=1){
            list->SetComputeRootUnorderedAccessView(2,features->GetGPUVirtualAddress()+a*plane);
            list->SetComputeRootUnorderedAccessView(3,features->GetGPUVirtualAddress()+b*plane);
            list->SetComputeRoot32BitConstant(4,offset,0);list->SetPipelineState(ps);list->Dispatch(x,y,z);
            D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
            list->ResourceBarrier(1,&barrier);stamp();
        };
        stamp();
        dispatch(kernel(cs_head),moe0,2,0,960,135);
        auto conv=kernel(cs_body);
        UINT k=0;
        for(UINT offset:{moe1,moe2,moe3,moe4,moe5}){
            dispatch(conv,offset,k,2-k,120,270);k=2-k;
        }
        dispatch(kernel(cs_last),moe6,2,0,120,270);
        dispatch(kernel(cs_shuffle),0,0,2,120,135);
        list->ResolveQueryData(clock.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,stamps,readback.Get(),0);
        check(list->Close());
    }
    void wait(){
        if(!fence || !value)return;
        if(fence->GetCompletedValue()<value)check(fence->SetEventOnCompletion(value,nullptr));
        if(fence->GetCompletedValue()==UINT64_MAX)check(dev->GetDeviceRemovedReason());
    }
    ~Network(){try{wait();}catch(HRESULT){}}
    void process(ID3D11Texture2D* input,ID3D11Texture2D* output){
        wait();
        if(value && (value==2 || value%96==0)){
            UINT64* ticks=nullptr;check(readback->Map(0,nullptr,(void**)&ticks));
            fprintf(stderr,"[LinAlg] completed=%llu fence=%llu GPU_ms=%.4f stages_ms=",value/2,fence->GetCompletedValue(),(ticks[stamps-1]-ticks[0])*1000./freq);
            for(UINT i=1;i<stamps;i++)fprintf(stderr," %.3f",(ticks[i]-ticks[i-1])*1000./freq);
            fprintf(stderr,"\n");readback->Unmap(0,nullptr);
        }
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(in11.Get(),input);
        check(ctx->Signal(shared.Get(),value+1));ctx->Flush();
        check(queue->Wait(fence.Get(),value+1));
        ID3D12CommandList* work[]={list.Get()};queue->ExecuteCommandLists(1,work);
        check(queue->Signal(fence.Get(),value+2));value+=2;
        check(ctx->Wait(shared.Get(),value));
        ctx->CopyResource(output,out11.Get());
    }
};

bool Filter::run(ID3D11DeviceContext* c,ID3D11Texture2D* input,ID3D11Texture2D* output){
    if(!model || failed)return false;
    try{
        if(!net){
            net=std::make_shared<Network>();net->init(c,model);
        }
        net->process(input,output);return true;
    }catch(...){net.reset();failed=true;return false;}
}
}
