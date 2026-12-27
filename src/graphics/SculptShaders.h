#pragma once

namespace orm::graphics {

constexpr char sculptShader[] = R"hlsl(
cbuffer Model : register(b0) {
    float4 rightAxis;
    float4 upAxis;
    float4 direction;
    float4 center;
    float4 wire;
    float4 tint;
    float4 flags;
    float4 brush;
    float4 opposite;
    float4 controls;
    float4 projection;
};
Texture2D diffuse : register(t0);
Texture2D tintMap : register(t1);
SamplerState imageSampler : register(s0);

struct Vertex {
    float3 point3 : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float mask : TEXCOORD1;
};
struct Varying {
    float4 projected : SV_POSITION;
    float3 pos : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float mask : TEXCOORD3;
    noperspective float3 bary : TEXCOORD4;
};

Varying vertexMain(Vertex v)
{
    Varying o;
    float3 p = v.point3-center.xyz;
    float depth = projection.x+dot(p,direction.xyz);
    float z = (depth-projection.z)*projection.w/(projection.w-projection.z);
    o.projected = float4((dot(p,rightAxis.xyz)+rightAxis.w)*center.w,
                         (dot(p,upAxis.xyz)+upAxis.w)*direction.w,
                         z*projection.y,depth*projection.y);
    o.normal = float3(dot(v.normal,rightAxis.xyz),dot(v.normal,upAxis.xyz),-dot(v.normal,direction.xyz));
    o.pos = v.point3;
    o.uv = v.uv;
    o.mask = v.mask;
    o.bary = 0;
    return o;
}

[maxvertexcount(3)]
void meshMain(triangle Varying tri[3], inout TriangleStream<Varying> outputStream)
{
    [unroll] for (uint i=0;i<3;++i) {
        Varying v = tri[i];
        v.bary = float3(i==0, i==1, i==2);
        outputStream.Append(v);
    }
    outputStream.RestartStrip();
}

float ring(float d,float r)
{
    float size = max(fwidth(d),0.00001);
    return 1-smoothstep(0.45,1.6,abs(d-r)/size);
}

float4 pixelMain(Varying v) : SV_TARGET
{
    float4 base = flags.x > 0.5 ? diffuse.Sample(imageSampler,v.uv) : float4(0.73,0.68,0.64,1);
    if (flags.z > 0) clip(base.a-flags.z);
    if (flags.y > 0.5) {
        float4 paint = tintMap.Sample(imageSampler,v.uv);
        base.rgb = lerp(base.rgb,base.rgb*paint.rgb*2,paint.a);
    }
    float3 n = v.normal * rsqrt(max(dot(v.normal,v.normal),1.e-6));
    if (n.z < 0) n = -n;
    float key = saturate(dot(n,float3(-0.43,0.62,0.66)));
    float fill = saturate(dot(n,float3(0.78,0.15,0.6)));
    float rim = pow(saturate(1-n.z),3);
    float3 color = base.rgb * tint.rgb * (0.40 + 0.58*key + 0.22*fill);
    color += float3(0.11,0.14,0.17)*rim;
    color = lerp(color,float3(0.1,0.48,0.76),saturate(v.mask)*0.72);
    if (flags.w > 0.5) {
        float3 distance = v.bary / max(fwidth(v.bary),0.00001);
        float wireMask = 1-smoothstep(0.15,1.05,min(distance.x,min(distance.y,distance.z)));
        color = lerp(color,wire.rgb,wire.a*wireMask);
    }
    if (brush.w > 0) {
        float d = length(v.pos-brush.xyz);
        float d2 = length(v.pos-opposite.xyz);
        float lineA = controls.w*ring(d,brush.w);
        float lineB = controls.x*controls.w*ring(d2,brush.w);
        float dotA = controls.z*(1-smoothstep(1.25,2.5,d/max(fwidth(d),0.00001)));
        float dotB = controls.x*controls.z*(1-smoothstep(1.25,2.5,d2/max(fwidth(d2),0.00001)));
        lineA=max(lineA,dotA);
        lineB=max(lineB,dotB);
        color = lerp(color,float3(0.99,0.73,0.23),lineA);
        color = lerp(color,float3(0.25,0.90,1.00),lineB*(1-lineA));
    }
    float alpha = tint.a*(controls.y > 0.5 ? base.a : 1);
    return float4(saturate(color),alpha);
}

struct Screen {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

Screen blitVertex(uint id : SV_VertexID)
{
    Screen o;
    o.uv = float2((id<<1)&2,id&2);
    o.pos = float4(o.uv*float2(2,-2)+float2(-1,1),0,1);
    return o;
}

float4 blitPixel(Screen input) : SV_TARGET
{
    return diffuse.SampleLevel(imageSampler,input.uv,0);
}
)hlsl";

}  // namespace orm::graphics
