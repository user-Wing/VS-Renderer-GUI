#define NOMINMAX
#define VK_USE_PLATFORM_WIN32_KHR
#define VULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL 0
#define VK_NO_PROTOTYPES
#include "VspMoe.h"
#include <vulkan/vulkan_raii.hpp>
#include <dxgi1_2.h>
#include <bcrypt.h>
#include <cstdio>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include "VspMoe11.h"
#pragma comment(lib,"bcrypt.lib")

namespace vsr::moe {
using Microsoft::WRL::ComPtr;
namespace ra=vk::raii;
#include "VspMoeSpv.h"

static bool matches(const void* bytes,size_t length,const char* hash) {
    BCRYPT_ALG_HANDLE alg{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0))return false;
    unsigned char digest[32];
    auto status=BCryptHash(alg,nullptr,0,(PUCHAR)bytes,ULONG(length),digest,sizeof(digest));
    BCryptCloseAlgorithmProvider(alg,0);
    if(status)return false;
    char key[65];
    for(unsigned i=0;i<32;++i)sprintf_s(key+2*i,3,"%02x",digest[i]);
    return std::strcmp(key,hash)==0;
}

void Filter::identify(const char* bytes,size_t length,unsigned count) {
    matched=count==52 && length==packages[0].bytes && matches(bytes,length,packages[0].hash);
}

static void check(HRESULT hr){
    if(hr!=S_OK)throw std::runtime_error("D3D11 texture sharing failed");
}
struct Runtime {
    HMODULE dll=LoadLibraryExW(L"vulkan-1.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    ~Runtime(){if(dll)FreeLibrary(dll);}
    PFN_vkGetInstanceProcAddr loader(){
        auto fn=dll?reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(dll,"vkGetInstanceProcAddr")):nullptr;
        if(!fn)throw std::runtime_error("Vulkan loader missing");
        return fn;
    }
};
struct Plane {
    ra::DeviceMemory memory{nullptr};
    ra::Buffer buffer{nullptr};
};
struct Surface {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<IDXGIKeyedMutex> mutex;
    ra::DeviceMemory memory{nullptr};
    ra::Image image{nullptr};
    ra::ImageView view{nullptr};
};

struct Matrix {
    Runtime runtime;
    ra::Context context{runtime.loader()};
    ra::Instance instance{nullptr};
    ra::Device dev{nullptr};
    ra::Queue queue{nullptr};
    uint32_t family=0;
    vk::PhysicalDeviceMemoryProperties memory;
    Surface src,dst;
    Plane features[2],coefficients,bias;
    ra::DescriptorSetLayout layout{nullptr};
    ra::DescriptorPool descriptors{nullptr};
    ra::PipelineLayout pipelineLayout{nullptr};
    std::vector<ra::DescriptorSet> sets;
    std::vector<ra::Pipeline> pipes;
    ra::CommandPool pool{nullptr};
    ra::CommandBuffer cmd{nullptr};
    ra::Fence done{nullptr};

    uint32_t type(uint32_t mask,vk::MemoryPropertyFlags flags){
        for(uint32_t i=0;i<memory.memoryTypeCount;i++)
            if((mask&(1u<<i)) && (memory.memoryTypes[i].propertyFlags&flags)==flags)return i;
        throw std::runtime_error("Incompatible Vulkan memory");
    }
    void initDevice(ID3D11Device* d,bool graphics=false){
        ComPtr<IDXGIDevice> dx;check(d->QueryInterface(IID_PPV_ARGS(&dx)));
        ComPtr<IDXGIAdapter> adapter;check(dx->GetAdapter(&adapter));
        DXGI_ADAPTER_DESC desc{};check(adapter->GetDesc(&desc));
        vk::ApplicationInfo app("VS Player",1,nullptr,0,VK_API_VERSION_1_3);
        instance=ra::Instance(context,vk::InstanceCreateInfo({},&app));
        for(auto& ph:instance.enumeratePhysicalDevices()){
            auto ids=ph.getProperties2<vk::PhysicalDeviceProperties2,vk::PhysicalDeviceIDProperties,
                                       vk::PhysicalDeviceSubgroupSizeControlProperties>();
            auto& id=ids.get<vk::PhysicalDeviceIDProperties>();
            if(!id.deviceLUIDValid || memcmp(id.deviceLUID.data(),&desc.AdapterLuid,8))continue;
            auto& sg=ids.get<vk::PhysicalDeviceSubgroupSizeControlProperties>();
            if(ids.get<vk::PhysicalDeviceProperties2>().properties.apiVersion<VK_API_VERSION_1_3 ||
               (!graphics && (sg.minSubgroupSize>32 || sg.maxSubgroupSize<32 ||
               !(sg.requiredSubgroupSizeStages&vk::ShaderStageFlagBits::eCompute))))break;
            std::vector<const char*> extensions{VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME,VK_KHR_WIN32_KEYED_MUTEX_EXTENSION_NAME};
            if(!graphics)extensions.push_back(VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME);
            auto offered=ph.enumerateDeviceExtensionProperties();
            for(auto name:extensions)if(std::none_of(offered.begin(),offered.end(),[&](auto& e){
                return !strcmp(e.extensionName.data(),name);}))throw std::runtime_error(name);
            unsigned shapes=0;
            using T=vk::ComponentTypeKHR;
            if(!graphics)for(auto& m:ph.getCooperativeMatrixPropertiesKHR()){
                if(m.scope==vk::ScopeKHR::eSubgroup && m.MSize==16 && m.NSize==16 && m.KSize==16 &&
                   m.AType==T::eFloat16 && m.BType==T::eFloat16 && m.CType==m.ResultType && !m.saturatingAccumulation){
                    if(m.CType==T::eFloat16)shapes|=1;
                    if(m.CType==T::eFloat32)shapes|=2;
                }
            }
            if(!graphics && shapes!=3)break;
            auto queues=ph.getQueueFamilyProperties();
            for(;family<queues.size();++family)if(queues[family].queueFlags&(graphics?vk::QueueFlagBits::eGraphics:vk::QueueFlagBits::eCompute))break;
            if(family==queues.size())break;
            memory=ph.getMemoryProperties();
            float priority=1;
            vk::DeviceQueueCreateInfo qc({},family,1,&priority);
            vk::PhysicalDeviceCooperativeMatrixFeaturesKHR cm(true);
            vk::PhysicalDeviceVulkan13Features f13;
            f13.setSubgroupSizeControl(true).setComputeFullSubgroups(true).setMaintenance4(true).setPNext(&cm);
            vk::PhysicalDeviceVulkan12Features f12;
            f12.setShaderFloat16(true).setPNext(&f13);
            vk::PhysicalDeviceVulkan11Features f11;
            f11.setStorageBuffer16BitAccess(true).setPNext(&f12);
            vk::DeviceCreateInfo ci;
            ci.setQueueCreateInfos(qc).setPEnabledExtensionNames(extensions).setPNext(&f11);
            if(graphics){
                f13=vk::PhysicalDeviceVulkan13Features{};
                f13.setDynamicRendering(true);
                ci.setPNext(&f13);
            }
            dev=ra::Device(ph,ci);
            queue=dev.getQueue(family,0);
            return;
        }
        throw std::runtime_error(graphics?"No matching Vulkan 1.3 graphics device":"No matching Vulkan 1.3 device with 16x16x16 wave32");
    }
    void share(ID3D11Device* d,Surface& s,unsigned width,unsigned height,vk::ImageUsageFlags usage=vk::ImageUsageFlagBits::eStorage){
        D3D11_TEXTURE2D_DESC td{};
        td.Width=width;td.Height=height;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
        td.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        td.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_RENDER_TARGET;
        td.MiscFlags=D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX|D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
        check(d->CreateTexture2D(&td,nullptr,&s.texture));
        check(s.texture.As(&s.mutex));
        ComPtr<IDXGIResource1> r;check(s.texture.As(&r));
        struct Handle {HANDLE h{};~Handle(){if(h)CloseHandle(h);}} handle;
        check(r->CreateSharedHandle(nullptr,DXGI_SHARED_RESOURCE_READ|DXGI_SHARED_RESOURCE_WRITE,nullptr,&handle.h));
        constexpr auto kind=vk::ExternalMemoryHandleTypeFlagBits::eD3D11Texture;
        constexpr auto format=vk::Format::eR16G16B16A16Sfloat;
        vk::ExternalMemoryImageCreateInfo shareInfo(kind);
        vk::ImageCreateInfo img({},vk::ImageType::e2D,format,{td.Width,td.Height,1},1,1,
            vk::SampleCountFlagBits::e1,vk::ImageTiling::eOptimal,usage);
        s.image=dev.createImage(img.setPNext(&shareInfo));
        auto req=s.image.getMemoryRequirements();
        auto mask=dev.getMemoryWin32HandlePropertiesKHR(kind,handle.h).memoryTypeBits;
        vk::MemoryDedicatedAllocateInfo dedicated(*s.image);
        vk::ImportMemoryWin32HandleInfoKHR importInfo(kind,handle.h);
        importInfo.setPNext(&dedicated);
        vk::MemoryAllocateInfo alloc(req.size,type(req.memoryTypeBits&mask,vk::MemoryPropertyFlagBits::eDeviceLocal));
        s.memory=dev.allocateMemory(alloc.setPNext(&importInfo));
        s.image.bindMemory(*s.memory,0);
        s.view=dev.createImageView(vk::ImageViewCreateInfo({},*s.image,vk::ImageViewType::e2D,format,{},
                {vk::ImageAspectFlagBits::eColor,0,1,0,1}));
    }
    void buffer(Plane& p,size_t bytes,const void* data=nullptr){
        using M=vk::MemoryPropertyFlagBits;
        p.buffer=dev.createBuffer({{},bytes,vk::BufferUsageFlagBits::eStorageBuffer|vk::BufferUsageFlagBits::eTransferDst});
        auto req=p.buffer.getMemoryRequirements();
        p.memory=dev.allocateMemory({req.size,type(req.memoryTypeBits,data?M::eHostVisible|M::eHostCoherent:M::eDeviceLocal)});
        p.buffer.bindMemory(*p.memory,0);
        if(data){
            memcpy(p.memory.mapMemory(0,bytes),data,bytes);
            p.memory.unmapMemory();
        }
    }
    void init(ID3D11Device* d){
        initDevice(d);
        share(d,src,1920,1080);share(d,dst,3840,2160);
        for(auto& p:features)buffer(p,1922*1082*32*2);
        buffer(coefficients,sizeof(weights),weights);
        constexpr unsigned offsets[]={moe1,moe2,moe3,moe4,moe5,moe6};
        std::vector<float> params(6*32*32);
        for(unsigned i=0;i<6;++i){
            unsigned n=i==5?16:32;
            const auto* b=weights+offsets[i]+9*32*n*2;
            for(unsigned r=0;r<32;++r)
                memcpy(&params[i*32*32+r*32],b+(r/16)*n*4,n*4);
        }
        buffer(bias,params.size()*4,params.data());
        using DT=vk::DescriptorType;
        constexpr auto compute=vk::ShaderStageFlagBits::eCompute;
        vk::DescriptorSetLayoutBinding bindings[6];
        for(unsigned j=0;j<6;++j)bindings[j]={j,j<2?DT::eStorageImage:DT::eStorageBuffer,1,compute};
        layout=dev.createDescriptorSetLayout({{},bindings});
        vk::DescriptorPoolSize sizes[]={{DT::eStorageImage,4},{DT::eStorageBuffer,8}};
        descriptors=dev.createDescriptorPool({vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,2,sizes});
        vk::DescriptorSetLayout layouts[]={*layout,*layout};
        sets=dev.allocateDescriptorSets({*descriptors,layouts});
        for(unsigned i=0;i<2;++i){
            vk::DescriptorImageInfo img[]={{nullptr,*src.view,vk::ImageLayout::eGeneral},{nullptr,*dst.view,vk::ImageLayout::eGeneral}};
            vk::DescriptorBufferInfo bufs[]={{*features[i].buffer,0,VK_WHOLE_SIZE},{*features[1-i].buffer,0,VK_WHOLE_SIZE},
               {*coefficients.buffer,0,VK_WHOLE_SIZE},{*bias.buffer,0,VK_WHOLE_SIZE}};
            vk::WriteDescriptorSet writes[]={{*sets[i],0,0,2,DT::eStorageImage,img},{*sets[i],2,0,4,DT::eStorageBuffer,nullptr,bufs}};
            dev.updateDescriptorSets(writes,{});
        }
        vk::PushConstantRange push(compute,0,8);
        pipelineLayout=dev.createPipelineLayout({{},*layout,push});
        auto kernel=[&](auto& code,bool matrix){
            auto module=dev.createShaderModule({{},sizeof(code),code});
            vk::PipelineShaderStageCreateInfo stage({},compute,*module,"main");
            vk::PipelineShaderStageRequiredSubgroupSizeCreateInfo wave(32);
            if(matrix)stage.setPNext(&wave).setFlags(vk::PipelineShaderStageCreateFlagBits::eRequireFullSubgroups);
            pipes.emplace_back(dev,nullptr,vk::ComputePipelineCreateInfo({},stage,*pipelineLayout));
        };
        kernel(spv_head,false);kernel(spv_body,true);kernel(spv_last,true);kernel(spv_tail,false);
        pool=dev.createCommandPool({{},family});
        cmd=std::move(dev.allocateCommandBuffers({*pool,vk::CommandBufferLevel::ePrimary,1})[0]);
        done=dev.createFence({});
        cmd.begin({});
        for(auto& p:features)cmd.fillBuffer(*p.buffer,0,VK_WHOLE_SIZE,0);
        cmd.end();
        queue.submit(vk::SubmitInfo({}, {}, *cmd),nullptr);
        queue.waitIdle();
        pool.reset({});
        cmd.begin({});
        using S=vk::PipelineStageFlagBits;
        using A=vk::AccessFlagBits;
        auto ownership=[&](bool acquire){
            vk::ImageMemoryBarrier barriers[2];
            for(unsigned i=0;i<2;++i){
                auto access=i?A::eShaderWrite:A::eShaderRead;
                barriers[i].setImage(i?*dst.image:*src.image)
                  .setSubresourceRange({vk::ImageAspectFlagBits::eColor,0,1,0,1})
                  .setOldLayout(vk::ImageLayout::eGeneral).setNewLayout(vk::ImageLayout::eGeneral)
                  .setSrcQueueFamilyIndex(acquire?VK_QUEUE_FAMILY_EXTERNAL:family)
                  .setDstQueueFamilyIndex(acquire?family:VK_QUEUE_FAMILY_EXTERNAL);
                if(acquire)barriers[i].dstAccessMask=access;else barriers[i].srcAccessMask=access;
            }
            cmd.pipelineBarrier(acquire?S::eTopOfPipe:S::eComputeShader,acquire?S::eComputeShader:S::eBottomOfPipe,{},{},{},barriers);
        };
        ownership(true);
        cmd.pipelineBarrier(S::eTransfer|S::eComputeShader,S::eComputeShader,{},
            vk::MemoryBarrier(A::eTransferWrite|A::eShaderWrite,A::eShaderRead|A::eShaderWrite),{},{});
        for(unsigned i=0;i<8;++i){
            cmd.bindPipeline(vk::PipelineBindPoint::eCompute,*pipes[i==0?0:i<6?1:i-4]);
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute,*pipelineLayout,0,*sets[i%2],{});
            if(i>0 && i<7){
                uint32_t pc[]={offsets[i-1]/2,(i-1)*1024};
                cmd.pushConstants<uint32_t>(*pipelineLayout,compute,0,pc);
            }
            cmd.dispatch(120,i==0?1080:i==7?135:270,1);
            if(i!=7)cmd.pipelineBarrier(S::eComputeShader,S::eComputeShader,{},
                vk::MemoryBarrier(A::eShaderWrite,A::eShaderRead),{},{});
        }
        ownership(false);
        cmd.end();
    }
    // D3D11 hands the input to Vulkan with key 1. Vulkan hands the result back
    // with key 1. Key 0 always permits the next writer to recycle that texture.
    void process(ID3D11DeviceContext* c,ID3D11Texture2D* input,ID3D11Texture2D* output){
        check(src.mutex->AcquireSync(0,2000));
        c->CopyResource(src.texture.Get(),input);
        check(src.mutex->ReleaseSync(1));
        c->Flush();
        vk::DeviceMemory shared[]={*src.memory,*dst.memory};
        uint64_t acquire[]={1,0},release[]={0,1};
        uint32_t timeouts[]={2000,2000};
        vk::Win32KeyedMutexAcquireReleaseInfoKHR sync(2,shared,acquire,timeouts,2,shared,release);
        vk::SubmitInfo work;
        work.setPNext(&sync).setCommandBuffers(*cmd);
        queue.submit(work,*done);
        if(dev.waitForFences(*done,true,3000000000ull)!=vk::Result::eSuccess)throw std::runtime_error("Vulkan fence timeout");
        dev.resetFences(*done);
        check(dst.mutex->AcquireSync(1,2000));
        c->CopyResource(output,dst.texture.Get());
        check(dst.mutex->ReleaseSync(0));
    }
    ~Matrix(){if(*dev)try{dev.waitIdle();}catch(...){}}
};
#include "VspGraphics.inc"

struct Network {
    std::unique_ptr<Matrix> matrix;
    moe11::Filter mrt;
    ComPtr<ID3D11DeviceContext> owner;
    bool useMrt=false,nvidia=false;
    unsigned mode;
    Network(ID3D11DeviceContext* c,unsigned mode):owner(c),mode(mode){
        char value[20]{};
        if(!mode)GetEnvironmentVariableA("VSP_MOESR",value,sizeof(value));
        if(!strcmp(value,"original"))return;
        ComPtr<ID3D11Device> d;c->GetDevice(&d);
        ComPtr<IDXGIDevice> dx;check(d.As(&dx));
        ComPtr<IDXGIAdapter> adapter;check(dx->GetAdapter(&adapter));
        DXGI_ADAPTER_DESC desc{};check(adapter->GetDesc(&desc));
        nvidia=desc.VendorId==0x10de;
        useMrt=true;
        if(mode>=2 || !strcmp(value,"d3d11"))return;
        try{
            matrix=std::make_unique<Matrix>();
            matrix->init(d.Get());
        }catch(const std::exception& e){
            fprintf(stderr,"[MoeSR] Vulkan unavailable: %s\n",e.what());
            matrix.reset();
        }
    }
};
bool Filter::run(ID3D11DeviceContext* c,ID3D11Texture2D* input,ID3D11Texture2D* output,unsigned mode){
    if(net && net->mode!=mode){net.reset();failed=false;}
    if(failed || !matched)return false;
    try{
        bool first=!net;
        if(first){
            // The player preflights a new pipeline before releasing the old one.
            // Reuse only this immediate context's immutable model and scratch space.
            static std::mutex lock;
            static std::weak_ptr<Network> recent;
            std::lock_guard guard(lock);
            net=recent.lock();
            if(!net || net->owner.Get()!=c || net->mode!=mode){
                net=std::make_shared<Network>(c,mode);
                recent=net;
            }else first=false;
        }
        c->OMSetRenderTargets(0,nullptr,nullptr);
        if(net->matrix){
            try{
                net->matrix->process(c,input,output);
                if(first)fprintf(stderr,"[MoeSR] Vulkan KHR matrix 1920x1080 2x FP16/32\n");
                return true;
            }catch(const std::exception& e){
                fprintf(stderr,"[MoeSR] Vulkan failed: %s\n",e.what());
                net->matrix.reset();first=true;
            }
        }
        if(net->useMrt && net->mrt.run(c,input,output,net->nvidia)){
            if(first)fprintf(stderr,"[MoeSR] D3D11 MRT 1920x1080 2x body=%u\n",net->nvidia?2u:8u);
            return true;
        }
    }catch(...){}
    fprintf(stderr,"[MoeSR] original D3D11\n");net.reset();failed=true;return false;
}
}
