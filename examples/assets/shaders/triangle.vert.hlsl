// Simple fullscreen/triangle vertex shader used by the shader example.
struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VSOut main(uint vertex_id : SV_VertexID) {
    static const float2 positions[3] = {
        float2(0.0, 0.5), float2(0.5, -0.5), float2(-0.5, -0.5)
    };
    VSOut out;
    out.position = float4(positions[vertex_id], 0.0, 1.0);
    out.uv = positions[vertex_id] * 0.5 + 0.5;
    return out;
}
