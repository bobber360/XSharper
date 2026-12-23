// XSharper - full-screen rectangle with texture coordinates, no vertex buffer (Xbox 360 HLSL)
// Rect list, 3 vertices from the vertex index: 0 = top-left, 1 = top-right,
// 2 = bottom-left; the GPU derives the 4th corner.

struct VS_OUT
{
    float4 pos : POSITION;
    float2 uv  : TEXCOORD0;
};

VS_OUT main(int index : INDEX)
{
    VS_OUT o;
    float right  = (index == 1) ? 1.0 : 0.0;
    float bottom = (index == 2) ? 1.0 : 0.0;
    o.pos = float4(right * 2.0 - 1.0, 1.0 - bottom * 2.0, 0.0, 1.0);
    o.uv  = float2(right, bottom);
    return o;
}
