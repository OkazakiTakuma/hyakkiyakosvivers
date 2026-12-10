struct GrassInstanceData
{
    float3 position;
    float scale;
    float rotationY;
    float3 padding;
};

StructuredBuffer<GrassInstanceData> gInstances : register(t2);

struct GrassParameter
{
    float time;
    float windStrength;
    float windFrequency;
    float gustStrength;
    float4 interactors[16]; // xyz: world position, w: influence radius
    uint interactorCount;
    float interactionStrength;
    float interactionDownward;
    float padding;
};

ConstantBuffer<GrassParameter> gGrass : register(b5);

struct CameraData
{
    float4x4 viewProjection;
    float3 worldPosition;
    float environmentMultiplier;
    float3 horizonColor;
    float distanceFogDensity;
    float heightFogDensity;
    float aerialPerspectiveStrength;
    int enableAerialPerspective;
    float paddingAtmosphere;
};

ConstantBuffer<CameraData> gCamera : register(b3);

struct GrassVertexShaderOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float3 normal : NORMAL0;
    float heightRate : TEXCOORD1;
    float fogAmount : TEXCOORD2;
    nointerpolation float variation : TEXCOORD3;
};

GrassVertexShaderOutput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    GrassVertexShaderOutput output;
    GrassInstanceData instance = gInstances[instanceId];

    // 根元から左右一対の頂点を4段並べ、最後の頂点で葉先を閉じる。
    float heightRate = float(vertexId / 2u) * 0.25f;
    float side = (vertexId & 1u) == 0u ? -1.0f : 1.0f;
    float bendRate = heightRate * heightRate;
    float variation = frac(sin(dot(instance.position.xz, float2(127.1f, 311.7f))) * 43758.5453f);
    float2 widthAxis = float2(cos(instance.rotationY), sin(instance.rotationY));
    float2 leanAxis = float2(-widthAxis.y, widthAxis.x);
    float height = lerp(0.50f, 0.88f, variation);
    // 幅と反りで葉同士を重ね、真上からも地面の隙間を覆う。
    float halfWidth = lerp(0.055f, 0.11f, variation) * (1.0f - heightRate) * (0.75f + heightRate);
    float2 restLean = leanAxis * lerp(0.20f, 0.38f, variation);

    // 大小2種類の波を重ね、全ての葉が同じ振り子運動にならないようにする。
    float phase = instance.position.x * 0.35f + instance.position.z * 0.21f;
    float wind = sin(gGrass.time * gGrass.windFrequency + phase) * gGrass.windStrength;
    float gust = sin(gGrass.time * (gGrass.windFrequency * 0.37f) + phase * 0.43f) * gGrass.gustStrength;

    float2 bend = float2(wind + gust, wind * 0.28f - gust * 0.55f);
    float compression = 0.0f;
    [loop]
    for (uint i = 0; i < min(gGrass.interactorCount, 16u); ++i)
    {
        float4 interactor = gGrass.interactors[i];
        float2 fromInteractor = instance.position.xz - interactor.xz;
        float distanceSquared = dot(fromInteractor, fromInteractor);
        if (distanceSquared >= interactor.w * interactor.w)
        {
            continue;
        }
        float distanceFromInteractor = sqrt(distanceSquared);
        float influence = 1.0f - distanceFromInteractor / interactor.w;
        influence = influence * influence * (3.0f - 2.0f * influence);
        influence *= 1.0f - smoothstep(0.65f, 1.8f, abs(instance.position.y - interactor.y));
        float2 pushDirection = distanceFromInteractor > 0.001f
            ? fromInteractor / distanceFromInteractor
            : leanAxis;
        bend += pushDirection * influence * gGrass.interactionStrength;
        compression = max(compression, influence);
    }
    bend *= 0.76f / max(0.76f, length(bend));
    float2 tipOffset = restLean + bend;
    float downward = compression * gGrass.interactionDownward;
    float2 localXZ = widthAxis * (side * halfWidth) + tipOffset * bendRate;
    float localY = height * heightRate - downward * bendRate;
    float3 worldPosition3 = instance.position + float3(localXZ.x, localY, localXZ.y) * instance.scale;
    float4 worldPosition = float4(worldPosition3, 1.0f);
    output.position = mul(worldPosition, gCamera.viewProjection);
    output.texcoord = float2(vertexId == 8u ? 0.5f : side * 0.5f + 0.5f, heightRate);
    float2 tangentXZ = 2.0f * heightRate * tipOffset;
    float3 tangent = float3(tangentXZ.x, height - 2.0f * heightRate * downward, tangentXZ.y);
    output.normal = normalize(cross(float3(widthAxis.x, 0.0f, widthAxis.y), tangent));
    output.heightRate = heightRate;
    output.variation = variation;

    output.fogAmount = 0.0f;
    if (gCamera.enableAerialPerspective != 0)
    {
        const float distanceFromCamera = length(worldPosition.xyz - gCamera.worldPosition);
        const float distanceFog = 1.0f - exp(
            -distanceFromCamera * max(gCamera.distanceFogDensity, 0.0f));
        const float heightFog = exp(
            -max(worldPosition.y, 0.0f) * max(gCamera.heightFogDensity, 0.0f));
        output.fogAmount = saturate(
            distanceFog * heightFog * max(gCamera.aerialPerspectiveStrength, 0.0f));
    }
    
    return output;
}
