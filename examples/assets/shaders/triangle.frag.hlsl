// Uniform-color fragment shader paired with triangle.vert.hlsl.
float4 main(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
    return float4(uv.x, uv.y, 0.6, 1.0);
}
