// d3d11_bench.hlsl — shaders for the heavier D3D11 sample (instanced lit cubes,
// textured quads with per-draw constant buffers, offscreen scene target + fullscreen
// post pass). Compiled to DXBC with vkd3d-compiler:
//   vkd3d-compiler -x hlsl -b dxbc-tpf -p vs_5_0 -e vs_scene d3d11_bench.hlsl -o vs_scene.dxbc
// INSTANCE0/INSTANCE1 compile to semantic name "INSTANCE" with indices 0 and 1, so the
// D3D11 input layout in d3d11_bench.c uses SemanticName "INSTANCE", SemanticIndex 0/1.

cbuffer Frame : register(b0) {
    float4x4 viewProj;
    float4 lightDir;   // xyz = direction to light, w = time
    float4 params;     // x = vignette strength
};

struct SceneVSIn {
    float3 pos : POSITION;
    float3 nrm : NORMAL;
    float2 uv : TEXCOORD0;
    float4 instPosScale : INSTANCE0;   // xyz = offset, w = scale
    float4 instColor : INSTANCE1;      // rgb = tint
};

struct SceneVSOut {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 nrm : TEXCOORD1;
    float3 col : COLOR0;
};

SceneVSOut vs_scene(SceneVSIn i) {
    SceneVSOut o;
    float3 wp = i.pos * i.instPosScale.w + i.instPosScale.xyz;
    o.pos = mul(float4(wp, 1.0), viewProj);
    o.uv = i.uv;
    o.nrm = i.nrm;
    o.col = i.instColor.rgb;
    return o;
}

Texture2D sceneTex : register(t0);
SamplerState sceneSamp : register(s0);

float4 ps_scene(SceneVSOut i) : SV_TARGET {
    float4 t = sceneTex.Sample(sceneSamp, i.uv);
    float ndl = saturate(dot(normalize(i.nrm), normalize(lightDir.xyz)));
    float3 c = t.rgb * i.col * (0.25 + 0.75 * ndl);
    return float4(c, 1.0);
}

cbuffer Draw : register(b1) {
    float4x4 model;
    float4 tint;
};

struct QuadVSIn {
    float3 pos : POSITION;
    float2 uv : TEXCOORD0;
};

struct QuadVSOut {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 col : COLOR0;
};

QuadVSOut vs_quad(QuadVSIn i) {
    QuadVSOut o;
    o.pos = mul(mul(float4(i.pos, 1.0), model), viewProj);
    o.uv = i.uv;
    o.col = tint.rgb;
    return o;
}

float4 ps_quad(QuadVSOut i) : SV_TARGET {
    float4 t = sceneTex.Sample(sceneSamp, i.uv);
    return float4(t.rgb * i.col, 1.0);
}

struct PostVSIn {
    float3 pos : POSITION;
    float2 uv : TEXCOORD0;
};

struct PostVSOut {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

PostVSOut vs_post(PostVSIn i) {
    PostVSOut o;
    o.pos = float4(i.pos, 1.0);
    o.uv = i.uv;
    return o;
}

float4 ps_post(PostVSOut i) : SV_TARGET {
    float4 c = sceneTex.Sample(sceneSamp, i.uv);
    float2 d = i.uv - 0.5;
    float v = saturate(1.0 - dot(d, d) * params.x);
    return float4(c.rgb * v, 1.0);
}
