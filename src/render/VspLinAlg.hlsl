// Fixed 1920x1080 tiles. Committed buffer halos start at zero (MoeSR Load).
#include <dx/linalg.h>
using namespace dx::linalg;
Texture2D<float4> rgb : register(t0);
RWTexture2D<float4> result : register(u0);
ByteAddressBuffer weights : register(t1);
RWByteAddressBuffer src : register(u1);
RWByteAddressBuffer dst : register(u2);
cbuffer Layer : register(b0) { uint base; }
static const uint pitch=1922;
float4 coeff(uint i){return asfloat(weights.Load4(base+4*i));}
uint pos(uint2 p){return (p.y+1)*pitch+p.x+1;}
[numthreads(16,8,1)]
void head(uint3 t:SV_DispatchThreadID){
    const uint c=CHANNELS;
    uint ch=(t.x%(c/4))*4;
    t.x/=c/4;
    float4 v=coeff(27*c+ch);
    [unroll]for(int k=0;k<9;k++){
        int2 uv=int2(t.xy)+int2(k%3-1,k/3-1);
        float3 a=rgb[uv].rgb;
        [unroll]for(uint z=0;z<3;z++)v=mad(a[z],coeff((3*k+z)*c+ch),v);
    }
    v=max(v,0)+min(v,0)*coeff(28*c+ch);
    dst.Store<half4>(2*(pos(t.xy)*32+ch),half4(v));
}

using A=Matrix<ComponentType::F16,16,16,MatrixUse::A,MatrixScope::Wave>;
using B=Matrix<ComponentType::F16,16,16,MatrixUse::B,MatrixScope::Wave>;
using D=Matrix<ComponentType::F32,16,16,MatrixUse::Accumulator,MatrixScope::Wave>;
[WaveSize(32)]
[numthreads(32,1,1)]
void conv(uint3 g:SV_GroupID){
    const uint cin=32, cout=CHANNELS==32?32:16;
    const uint rows=4;
    uint p=pos(uint2(g.x*16,g.y*rows));
    D sums[rows][cout/16];
    [unroll]for(uint i=0;i<rows;i++)[unroll]for(uint j=0;j<cout/16;j++)sums[i][j]=D::Splat(0.0);
    [unroll]for(int k=0;k<9;k++)[unroll]for(uint h=0;h<cin;h+=16){
        B w[cout/16];
        [unroll]for(uint j=0;j<cout/16;j++)
            w[j]=B::Load(weights,base+2*((k*cin+h)*cout+j*16),2*cout,MatrixLayout::RowMajor);
        [unroll]for(uint i=0;i<rows;i++){
            uint at=p+(i+k/3-1)*pitch+(k%3-1);
            A a=A::Load(src,2*(at*cin+h),2*cin,MatrixLayout::RowMajor);
            [unroll]for(uint j=0;j<cout/16;j++)sums[i][j].MultiplyAccumulate(a,w[j]);
        }
    }
    [unroll]for(uint i=0;i<rows;i++)[unroll]for(uint j=0;j<cout/16;j++){
        D d=sums[i][j];
        [unroll]for(uint n=0;n<8;n++){
            uint c=j*16+d.GetCoordinate(n).y;
            uint b=base+18*cin*cout+c*4;
            float v=d.Get(n)+asfloat(weights.Load(b));
            if(CHANNELS==32)v=max(v,0)+min(v,0)*asfloat(weights.Load(b+128));
            d.Set(n,v);
        }
        // The last layer reuses the head's buffer. Preserve its zero halo across frames.
        d.Cast<ComponentType::F16>().Store(dst,2*((p+i*pitch)*cin+j*16),2*cin,MatrixLayout::RowMajor);
    }
}

[numthreads(16,8,1)]
void shuffle(uint3 t:SV_DispatchThreadID){
    uint at=pos(t.xy)*64;
    float4 r=src.Load<half4>(at),g=src.Load<half4>(at+8),b=src.Load<half4>(at+16);
    float3 a=rgb[t.xy].rgb;
    [unroll]for(uint k=0;k<4;k++)result[t.xy*2+uint2(k%2,k/2)]=float4(a+float3(r[k],g[k],b[k]),1);
}
