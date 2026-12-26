// The package's zero border comes from Texture2D.Load outside the image.
float4 vs(uint i : SV_VertexID) : SV_Position {
    return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1);
}

Texture2D<float4> src[8] : register(t0);
float4 shuffle(float4 pos : SV_Position) : SV_Target {
    int2 xy = int2(pos.xy);
    int3 p = int3(xy >> 1, 0);
    uint i = 2 * (xy.y & 1) + (xy.x & 1);
    float3 r = float3(src[0].Load(p)[i], src[1].Load(p)[i], src[2].Load(p)[i]);
    return float4(src[3].Load(p).rgb + r, 1);
}

#ifdef CIN
cbuffer Parameters : register(b0) {
    float4 weights[9*CIN*GROUPS];
    float4 bias[GROUPS];
    float4 slope[GROUPS];
};
struct Output { float4 v[TARGETS] : SV_Target0; };
Output conv(float4 position : SV_Position) {
    Output dst;
    [unroll] for (int a=0; a<TARGETS; a++) dst.v[a] = bias[a];
#ifdef STATIC_TAPS
    [unroll]
#else
    [loop]
#endif
    for (int k=0; k<9; k++) {
        int2 xy = int2(position.xy) + int2(k%3-1, k/3-1);
        [unroll] for (int t=0; t<(CIN+3)/4; t++) {
            float4 pixel = src[t].Load(int3(xy, 0));
            [unroll] for (int c=0; c<(CIN==3 ? 3 : 4); c++)
                [unroll] for (int j=0; j<TARGETS; j++) {
                    int z = (k*CIN+4*t+c)*GROUPS+j;
                    dst.v[j] = mad(pixel[c], weights[z], dst.v[j]);
                }
        }
    }
#if TARGETS != 3
    [unroll] for (int j=0; j<TARGETS; j++)
        dst.v[j] = max(dst.v[j], 0) + min(dst.v[j], 0) * slope[j];
#endif
    return dst;
}
#endif
