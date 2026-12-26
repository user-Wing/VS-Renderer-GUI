#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <DirectXPackedVector.h>
#include <cstring>
#include <vector>
#include "VspMoeWeights.h"
#include "VspMoe11Dxbc.h"

namespace vsr::moe11 {
using Microsoft::WRL::ComPtr;

// Eight FP16 render targets hold 32 channels. Reuse the two banks across layers.
class Filter {
    struct Bank {
        ComPtr<ID3D11RenderTargetView> rtv[8];
        ComPtr<ID3D11ShaderResourceView> srv[8];
    } bank_[2];
    ComPtr<ID3D11VertexShader> vertex_;
    ComPtr<ID3D11PixelShader> head_,body_,tail_,shuffle_;
    ComPtr<ID3D11Buffer> parameters_[7][4];
    ComPtr<ID3D11Device> device_;
    bool ready_=false;

    // NVIDIA's static tap shader writes eight body channels per draw.
    static unsigned parts(unsigned layer,bool nvidia) {
        return nvidia && layer>0 && layer<6 ? 4 : 1;
    }
    bool init(ID3D11Device* dev,bool nvidia) {
        const auto pixel=[&](auto& shader,const auto& normal,const auto& nv) {
            return dev->CreatePixelShader(nvidia?nv:normal,nvidia?sizeof nv:sizeof normal,nullptr,&shader);
        };
        if(FAILED(dev->CreateVertexShader(dxbc_vs,sizeof dxbc_vs,nullptr,&vertex_)) ||
           FAILED(pixel(head_,dxbc_head,dxbc_nv_head)) ||
           FAILED(pixel(body_,dxbc_body,dxbc_nv_body)) ||
           FAILED(pixel(tail_,dxbc_tail,dxbc_nv_tail)) ||
           FAILED(dev->CreatePixelShader(dxbc_shuffle,sizeof dxbc_shuffle,nullptr,&shuffle_)))return false;
        const unsigned offset[]={moe::moe0,moe::moe1,moe::moe2,moe::moe3,moe::moe4,moe::moe5,moe::moe6};
        for(unsigned i=0;i<7;++i) {
            const unsigned channels=i==6?16:32, n=9*(i?32:3)*channels;
            std::vector<float> data(n+channels*2);
            const auto* src=moe::weights+offset[i];
            if(i) {
                using namespace DirectX::PackedVector;
                XMConvertHalfToFloatStream(data.data(),4,reinterpret_cast<const HALF*>(src),2,n);
                std::memcpy(data.data()+n,src+2*n,channels*8);
            } else std::memcpy(data.data(),src,data.size()*4);
            const unsigned count=parts(i,nvidia), width=channels/count;
            D3D11_BUFFER_DESC b{};
            b.ByteWidth=UINT(data.size()*4/count);b.Usage=D3D11_USAGE_IMMUTABLE;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            std::vector<float> split(count>1?data.size()/count:0);
            for(unsigned part=0;part<count;++part) {
                // Partition each coefficient, bias and slope row along the output axis.
                for(size_t k=0;k<split.size();k+=width)
                    std::memcpy(split.data()+k,data.data()+k*count+part*width,width*sizeof(float));
                D3D11_SUBRESOURCE_DATA initial{count>1?split.data():data.data()};
                if(FAILED(dev->CreateBuffer(&b,&initial,&parameters_[i][part])))return false;
            }
        }
        D3D11_TEXTURE2D_DESC d{};
        d.Width=1920;d.Height=1080;d.ArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        for(auto& bank:bank_)for(unsigned j=0;j<8;++j) {
            ComPtr<ID3D11Texture2D> tex;
            if(FAILED(dev->CreateTexture2D(&d,nullptr,&tex)) ||
               FAILED(dev->CreateShaderResourceView(tex.Get(),nullptr,&bank.srv[j])) ||
               FAILED(dev->CreateRenderTargetView(tex.Get(),nullptr,&bank.rtv[j])))return false;
        }
        return true;
    }
public:
    bool run(ID3D11DeviceContext* ctx,ID3D11Texture2D* input,ID3D11Texture2D* output,bool nvidia=false) {
        ComPtr<ID3D11Device> dev;ctx->GetDevice(&dev);
        if(dev.Get()!=device_.Get()) {
            *this={};
            if(!init(dev.Get(),nvidia))*this={};
            else ready_=true;
            device_=dev;
        }
        if(!ready_)return false;
        ComPtr<ID3D11ShaderResourceView> in;
        ComPtr<ID3D11RenderTargetView> out;
        if(FAILED(dev->CreateShaderResourceView(input,nullptr,&in)) ||
           FAILED(dev->CreateRenderTargetView(output,nullptr,&out)))return false;

        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->OMSetBlendState(nullptr,nullptr,0xffffffff);
        ctx->VSSetShader(vertex_.Get(),nullptr,0);
        const D3D11_VIEWPORT base{0,0,1920,1080,0,1},large{0,0,3840,2160,0,1};
        ctx->RSSetViewports(1,&base);
        ID3D11ShaderResourceView* empty[8]{};
        for(unsigned i=0;i<7;++i) {
            auto& src=bank_[1-(i&1)];auto& dst=bank_[i&1];
            ID3D11ShaderResourceView* srvs[8];
            ID3D11RenderTargetView* rtvs[8];
            for(unsigned j=0;j<8;++j){srvs[j]=src.srv[j].Get();rtvs[j]=dst.rtv[j].Get();}
            const unsigned count=parts(i,nvidia), targets=i==6?3:8/count;
            if(!i)srvs[0]=in.Get();
            ctx->PSSetShader(i==0?head_.Get():i==6?tail_.Get():body_.Get(),nullptr,0);
            for(unsigned part=0;part<count;++part) {
                ctx->OMSetRenderTargets(targets,rtvs+part*targets,nullptr);
                if(!part)ctx->PSSetShaderResources(0,i?8:1,srvs);
                ctx->PSSetConstantBuffers(0,1,parameters_[i][part].GetAddressOf());
                ctx->Draw(3,0);
            }
            ctx->PSSetShaderResources(0,8,empty);
        }
        ctx->RSSetViewports(1,&large);
        ctx->OMSetRenderTargets(1,out.GetAddressOf(),nullptr);
        auto& v=bank_[0].srv;
        ID3D11ShaderResourceView* inputs[]{v[0].Get(),v[1].Get(),v[2].Get(),in.Get()};
        ctx->PSSetShaderResources(0,4,inputs);
        ctx->PSSetShader(shuffle_.Get(),nullptr,0);
        ctx->Draw(3,0);
        ctx->PSSetShaderResources(0,4,empty);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        return true;
    }
};
}
