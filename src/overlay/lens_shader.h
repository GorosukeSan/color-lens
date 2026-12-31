#pragma once

// Draws the captured window through a Filter (color/filter.h), whose fields arrive as the constants below.
inline constexpr char kLensShader[] = R"(
cbuffer Constants : register(b0) {
    float4 plane1[3];         // rows
    float4 plane2[3];
    float4 redistribution[3];
    float3 normal;
    float correct;            // 1 = correct, 0 = simulate
    float split;              // left part that stays original, as a fraction of the width
    float pixel;              // width of one pixel in the same unit
};
Texture2D window : register(t0);
SamplerState linearClamp : register(s0);

struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

// One triangle that covers the whole target.
Vertex VertexMain(uint id : SV_VertexID) {
    Vertex v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}

float3 Decode(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
float3 Encode(float3 c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055; }
float3 Multiply(float4 rows[3], float3 v) { return float3(dot(rows[0].xyz, v), dot(rows[1].xyz, v), dot(rows[2].xyz, v)); }

float4 PixelMain(Vertex v) : SV_Target {
    float3 color = window.Sample(linearClamp, v.uv).rgb;
    if (v.uv.x < split) return float4(split - v.uv.x < 2 * pixel ? float3(1, 1, 1) : color, 1);
    float3 rgb = Decode(color);
    float3 result = dot(rgb, normal) >= 0 ? Multiply(plane1, rgb) : Multiply(plane2, rgb);
    if (correct > 0) result = rgb + Multiply(redistribution, rgb - result);
    return float4(Encode(saturate(result)), 1);
}
)";
