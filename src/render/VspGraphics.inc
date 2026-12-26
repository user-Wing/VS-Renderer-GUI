// Included in VspMoe.cpp to share its same-adapter D3D11/Vulkan interop.
struct Draw {
    unsigned offset,words,slot,sourceSize,count,inputs[16];
};
struct Graph {
    unsigned model,variant;
    const char* name;
    unsigned dimensions[32];
    const Draw* draws;
    unsigned count,slots;
};
struct Signature {
    unsigned model,count,bytes;
    const char* hash;
};
#include "VspGraphics.h"

void ShaderFilter::identify(const char* bytes,size_t length,unsigned count,const char* path){
    for(const auto& sig:signatures){
        // An enhanced preset appends its luma passes after the original network.
        if(count<sig.count || length<sig.bytes || !matches(bytes,sig.bytes,sig.hash))continue;
        model=sig.model;passes=sig.count;
        if(model==4)directory=std::filesystem::path(std::u8string(path,path+std::strlen(path))).parent_path().wstring();
        break;
    }
}

struct Graphics : Matrix {
    bool started=false;
    ID3D11DeviceContext* owner=nullptr;
    const Graph* plan=nullptr;
    unsigned width=0,height=0,targetW=0,targetH=0;
    std::vector<Surface> scratch;
    ra::Sampler sampler{nullptr};
    vk::Extent2D extent(unsigned code)const{
        auto axis=[](unsigned scale,unsigned n,unsigned t){return scale==0?t:scale==5?(t+1)/2:n*scale;};
        return {axis(code/10,width,targetW),axis(code%10,height,targetH)};
    }
    vk::Extent2D size(unsigned slot)const{return extent(plan->dimensions[slot]);}
    unsigned last()const{return plan->draws[plan->count-1].slot;}
    Surface& image(unsigned slot){return slot==0?src:slot==last()?dst:scratch.at(slot);}
    ~Graphics(){if(*dev)try{dev.waitIdle();}catch(...){}}

    void build(const std::wstring& directory){
        using S=vk::PipelineStageFlagBits;
        using A=vk::AccessFlagBits;
        using DT=vk::DescriptorType;
        constexpr auto format=vk::Format::eR16G16B16A16Sfloat;
        constexpr auto usage=vk::ImageUsageFlagBits::eSampled|vk::ImageUsageFlagBits::eColorAttachment;
        constexpr auto sampled=vk::ImageLayout::eShaderReadOnlyOptimal;
        constexpr auto rt=vk::ImageLayout::eColorAttachmentOptimal;
        constexpr auto active=vk::ShaderStageFlagBits::eFragment;
        const vk::ImageSubresourceRange color(vk::ImageAspectFlagBits::eColor,0,1,0,1);
        std::vector<uint32_t> external;
        auto* code=graphicsCode;
        if(plan->model==4){
            // OpenNGU is optional. Keep the local model out of the player DLL.
            std::ifstream file(std::filesystem::path(directory)/L"OpenNGU-AA-Medium-BestMatch-2x-SDR.vsrvk",std::ios::binary);
            external.resize(privateBytes/4);
            if(!file.read(reinterpret_cast<char*>(external.data()),privateBytes) ||
               !matches(external.data(),privateBytes,privateHash))throw std::runtime_error("OpenNGU Vulkan package unavailable");
            code=external.data();
        }
        ComPtr<ID3D11Device> d;owner->GetDevice(&d);
        initDevice(d.Get(),true);
        share(d.Get(),src,width,height,usage);
        share(d.Get(),dst,size(last()).width,size(last()).height,usage);
        for(unsigned i=0;i<plan->slots;++i){
            scratch.emplace_back();
            if(!i || i==last())continue;
            auto& s=scratch.back();
            auto e=size(i);
            s.image=dev.createImage({{},vk::ImageType::e2D,format,{e.width,e.height,1},1,1,
                vk::SampleCountFlagBits::e1,vk::ImageTiling::eOptimal,usage});
            auto req=s.image.getMemoryRequirements();
            s.memory=dev.allocateMemory({req.size,type(req.memoryTypeBits,vk::MemoryPropertyFlagBits::eDeviceLocal)});
            s.image.bindMemory(*s.memory,0);
            s.view=dev.createImageView({{},*s.image,vk::ImageViewType::e2D,format,{},color});
        }
        vk::SamplerCreateInfo sampling;
        const auto clamp=vk::SamplerAddressMode::eClampToEdge;
        sampling.setAddressModeU(clamp).setAddressModeV(clamp).setAddressModeW(clamp).setMinFilter(vk::Filter::eLinear).setMagFilter(vk::Filter::eLinear);
        sampler=dev.createSampler(sampling);
        vk::DescriptorSetLayoutBinding bindings[17];
        for(unsigned i=0;i<17;i++)bindings[i]={i,i<16?DT::eSampledImage:DT::eSampler,1,active};
        layout=dev.createDescriptorSetLayout({{},bindings});
        vk::PushConstantRange sizes(active,0,32);
        pipelineLayout=dev.createPipelineLayout({{},*layout,sizes});
        const auto count=plan->count;
        vk::DescriptorPoolSize capacity[]={{DT::eSampledImage,16*count},{DT::eSampler,count}};
        descriptors=dev.createDescriptorPool({vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,count,capacity});
        std::vector<vk::DescriptorSetLayout> layouts(count,*layout);
        sets=dev.allocateDescriptorSets({*descriptors,layouts});
        auto vertex=dev.createShaderModule({{},vertexWords*4,graphicsCode+vertexStart});
        pool=dev.createCommandPool({{},family});
        cmd=std::move(dev.allocateCommandBuffers({*pool,vk::CommandBufferLevel::ePrimary,1})[0]);
        done=dev.createFence({});
        cmd.begin({});
        auto ownership=[&](bool acquire){
            vk::ImageMemoryBarrier barriers[2];
            for(unsigned j=0;j<2;++j){
                auto access=j?A::eColorAttachmentWrite:A::eShaderRead;
                barriers[j].setImage(j?*dst.image:*src.image).setSubresourceRange(color)
                    .setOldLayout(acquire?vk::ImageLayout::eGeneral:sampled)
                    .setNewLayout(acquire?sampled:vk::ImageLayout::eGeneral)
                    .setSrcQueueFamilyIndex(acquire?VK_QUEUE_FAMILY_EXTERNAL:family)
                    .setDstQueueFamilyIndex(acquire?family:VK_QUEUE_FAMILY_EXTERNAL);
                if(acquire)barriers[j].dstAccessMask=access;else barriers[j].srcAccessMask=access;
            }
            cmd.pipelineBarrier(acquire?S::eTopOfPipe:S::eAllGraphics,acquire?S::eAllGraphics:S::eBottomOfPipe,{},{},{},barriers);
        };
        ownership(true);
        for(unsigned i=0;i<count;++i){
            const auto& pass=plan->draws[i];
            auto& output=image(pass.slot);
            vk::DescriptorImageInfo inputs[16];
            for(unsigned j=0;j<16;++j)inputs[j]={nullptr,*image(pass.inputs[j]).view,sampled};
            vk::DescriptorImageInfo samp{*sampler};
            vk::WriteDescriptorSet writes[]={{*sets[i],0,0,16,DT::eSampledImage,inputs},{*sets[i],16,0,1,DT::eSampler,&samp}};
            dev.updateDescriptorSets(writes,{});
            auto shader=dev.createShaderModule({{},pass.words*4,code+pass.offset});
            vk::ImageMemoryBarrier barrier(A::eShaderRead,A::eColorAttachmentWrite,vk::ImageLayout::eUndefined,rt,
                VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,*output.image,color);
            cmd.pipelineBarrier(S::eFragmentShader,S::eColorAttachmentOutput,{},{},{},barrier);
            const auto e=size(pass.slot),input=extent(pass.sourceSize);
            const auto w=e.width,h=e.height;
            vk::PipelineShaderStageCreateInfo stages[]={
                {{},vk::ShaderStageFlagBits::eVertex,*vertex,"main"},{{},active,*shader,"main"}};
            vk::PipelineVertexInputStateCreateInfo empty;
            vk::PipelineInputAssemblyStateCreateInfo ia({},vk::PrimitiveTopology::eTriangleList);
            vk::Viewport viewport(0,0,float(w),float(h),0,1);
            vk::Rect2D area({0,0},{w,h});
            vk::PipelineViewportStateCreateInfo vp({},viewport,area);
            vk::PipelineRasterizationStateCreateInfo raster;
            raster.setLineWidth(1.f);
            vk::PipelineMultisampleStateCreateInfo samples;
            vk::PipelineColorBlendAttachmentState colorState;
            colorState.setColorWriteMask(vk::ColorComponentFlags(15));
            vk::PipelineColorBlendStateCreateInfo blend;
            blend.setAttachments(colorState);
            vk::PipelineRenderingCreateInfo render;
            render.setColorAttachmentFormats(format);
            vk::GraphicsPipelineCreateInfo ci;
            ci.setPNext(&render).setStages(stages).setPVertexInputState(&empty).setPInputAssemblyState(&ia)
              .setPViewportState(&vp).setPRasterizationState(&raster).setPMultisampleState(&samples)
              .setPColorBlendState(&blend).setLayout(*pipelineLayout);
            pipes.emplace_back(dev,nullptr,ci);
            vk::RenderingAttachmentInfo attachment(*output.view,rt);
            attachment.setLoadOp(vk::AttachmentLoadOp::eDontCare).setStoreOp(vk::AttachmentStoreOp::eStore);
            vk::RenderingInfo info;
            info.setColorAttachments(attachment).setRenderArea(area).setLayerCount(1);
            cmd.beginRendering(info);
            cmd.bindPipeline(vk::PipelineBindPoint::eGraphics,*pipes.back());
            cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,*pipelineLayout,0,*sets[i],{});
            const float constants[]={float(input.width),float(input.height),1.f/input.width,1.f/input.height,float(w),float(h),1.f/w,1.f/h};
            cmd.pushConstants<float>(*pipelineLayout,active,0,constants);
            cmd.draw(3,1,0,0);
            cmd.endRendering();
            barrier.setOldLayout(rt).setNewLayout(sampled).setSrcAccessMask(A::eColorAttachmentWrite).setDstAccessMask(A::eShaderRead);
            cmd.pipelineBarrier(S::eColorAttachmentOutput,S::eFragmentShader,{},{},{},barrier);
        }
        ownership(false);
        cmd.end();
    }
};

bool ShaderFilter::prepare(ID3D11DeviceContext* c,unsigned mode,unsigned w,unsigned h,
                           unsigned tw,unsigned th,unsigned& ow,unsigned& oh){
    if(!model || mode>=2 || !tw || !th){graph.reset();return false;}
    if(failed)return false;
    const float x=float(tw)/w,y=float(th)/h;
    unsigned variant=0;
    if(model==4){
        if(tw<=w && th<=h)return false;
        variant=tw==2*w && th==2*h?2:1;
    }else if(model!=2 && x>1.2f && y>1.2f){
        variant=x>2.4f && y>2.4f?(x<4 && y<4?3:4):(x<2 && y<2?1:2);
    }
    const Graph* selected=nullptr;
    for(const auto& g:graphs)if(g.model==model && g.variant==variant){selected=&g;break;}
    if(!selected)return false;
    // Only variants with viewport-sized passes depend on the window dimensions.
    if(variant!=1 && variant!=3)tw=th=0;
    auto same=[&](const auto& p){
        return p && p->owner==c && p->plan==selected && p->width==w && p->height==h &&
            p->targetW==tw && p->targetH==th;
    };
    if(!same(graph))try{
        graph.reset();
        static std::mutex lock;
        static std::weak_ptr<Graphics> recent;
        std::lock_guard guard(lock);
        graph=recent.lock();
        if(!same(graph)){
            graph=std::make_shared<Graphics>();
            graph->owner=c;graph->plan=selected;graph->width=w;graph->height=h;graph->targetW=tw;graph->targetH=th;
            graph->build(directory);
            recent=graph;
        }
    }catch(const std::exception& e){
        fprintf(stderr,"[VS] %s Vulkan unavailable: %s; using D3D11\n",selected->name,e.what());
        graph.reset();failed=true;return false;
    }
    auto result=graph->size(graph->last());
    ow=result.width;oh=result.height;return true;
}
bool ShaderFilter::run(ID3D11DeviceContext* c,ID3D11Texture2D* input,ID3D11Texture2D* output){
    try{
        c->OMSetRenderTargets(0,nullptr,nullptr);
        graph->process(c,input,output);
        if(!graph->started){
            auto size=graph->size(graph->last());
            fprintf(stderr,"[VS] Vulkan %s %ux%u -> %ux%u (%u passes)\n",graph->plan->name,graph->width,graph->height,size.width,size.height,graph->plan->count);
            graph->started=true;
        }
        return true;
    }catch(const std::exception& e){
        fprintf(stderr,"[VS] Vulkan failure: %s; using D3D11\n",e.what());
        graph.reset();failed=true;return false;
    }
}
