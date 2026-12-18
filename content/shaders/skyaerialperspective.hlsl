// Applies the camera aerial perspective volume to the lit scene (post process).
// scene = scene * transmittance + inscattered luminance
#include "sceneconstants.hlsli"

cbuffer PerBatchConstantBuffer : register(b0)
{
    uint SceneTextureDescriptorIndex;
    uint DepthTextureDescriptorIndex;
    uint AerialPerspectiveTextureDescriptorIndex;
    float AerialPerspectiveStartDepthKm;

    float AerialPerspectiveVolumeDepthKm;
    float AerialPerspectiveLutDepthResolution;
    float WorldUnitsToKm;
    uint _pad;
};

SamplerState g_SamplerPointClamp : register(s0);
SamplerState g_SamplerBilinearClamp : register(s1);

[numthreads(8, 8, 1)]
void MainCS(uint3 dispatchThreadID : SV_DispatchThreadID)
{
    RWTexture2D<float4> SceneTexture = ResourceDescriptorHeap[SceneTextureDescriptorIndex];
    Texture2D<float> DepthTexture = ResourceDescriptorHeap[DepthTextureDescriptorIndex];
    Texture3D<float4> AerialPerspectiveTexture = ResourceDescriptorHeap[AerialPerspectiveTextureDescriptorIndex];

    uint width, height;
    SceneTexture.GetDimensions(width, height);

    if (dispatchThreadID.x >= width || dispatchThreadID.y >= height)
        return;

    const float depth = DepthTexture.Load(int3(dispatchThreadID.xy, 0)).r;

    // Reversed depth: 0 is the far plane. Sky pixels already get their atmosphere from the sky rendering.
    if (depth == 0.0f)
        return;

    const float2 uv = (float2(dispatchThreadID.xy) + 0.5f) / float2(width, height);
    const float2 ndc = float2(uv.x * 2.0f - 1.0f, (1.0f - uv.y) * 2.0f - 1.0f);

    float4 worldPos = mul(SceneConstants.InvViewProjection, float4(ndc, depth, 1.0f));
    worldPos /= worldPos.w;

    const float distanceKm = length(worldPos.xyz - SceneConstants.CameraPosition) * WorldUnitsToKm;

    // The LUT stores slice distances with a squared distribution starting at the start depth. Invert it.
    const float depthInVolumeKm = max(distanceKm - AerialPerspectiveStartDepthKm, 0.0f);
    const float w = saturate(sqrt(depthInVolumeKm / AerialPerspectiveVolumeDepthKm));

    float4 aerialPerspective = AerialPerspectiveTexture.SampleLevel(g_SamplerBilinearClamp, float3(uv, w), 0);

    // Before the center of the first slice there is no data, so fade the effect in from nothing.
    const float weight = saturate(w * 2.0f * AerialPerspectiveLutDepthResolution);
    aerialPerspective = lerp(float4(0.0f, 0.0f, 0.0f, 1.0f), aerialPerspective, weight);

    float4 scene = SceneTexture[dispatchThreadID.xy];
    scene.rgb = scene.rgb * aerialPerspective.a + aerialPerspective.rgb;
    SceneTexture[dispatchThreadID.xy] = scene;
}
