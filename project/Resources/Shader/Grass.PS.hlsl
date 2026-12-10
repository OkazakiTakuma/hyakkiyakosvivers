struct DirectionalLight
{
    float4 color;
    float3 direction;
    float intensity;
};

ConstantBuffer<DirectionalLight> gDirectionalLight : register(b2);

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

struct PixelShaderOutput
{
    float4 color : SV_Target0;
};

PixelShaderOutput main(GrassVertexShaderOutput input, bool isFrontFace : SV_IsFrontFace)
{
    // 葉色をテクスチャから読む代わりに、位置・高さ・細かな葉脈をシェーダーで生成する。
    float variation = input.variation;
    float3 rootColor = lerp(float3(0.055f, 0.17f, 0.035f), float3(0.09f, 0.24f, 0.045f), variation);
    float3 tipColor = lerp(float3(0.24f, 0.48f, 0.09f), float3(0.38f, 0.62f, 0.13f), variation);
    float3 bladeColor = lerp(rootColor, tipColor, smoothstep(0.05f, 1.0f, input.heightRate));
    float vein = 0.93f + 0.12f * (1.0f - smoothstep(0.03f, 0.17f, abs(input.texcoord.x - 0.5f)));
    bladeColor *= vein;

    // 平行光源の拡散反射に加え、根元を暗くして地面との接地感を補う。
    float3 normal = normalize(isFrontFace ? input.normal : -input.normal);
    float3 lightDirection = normalize(-gDirectionalLight.direction);
    float diffuse = saturate(dot(normal, lightDirection));
    float backLight = pow(saturate(dot(-normal, lightDirection)), 2.0f) * 0.22f;
    diffuse = 0.33f + (diffuse * 0.62f + backLight) * gDirectionalLight.intensity;
    const float rootShade = lerp(0.58f, 1.0f, smoothstep(0.0f, 0.55f, input.heightRate));

    PixelShaderOutput output;
    output.color = float4(bladeColor * gDirectionalLight.color.rgb * diffuse * rootShade, 1.0f);
    output.color.rgb = lerp(output.color.rgb, gCamera.horizonColor, input.fogAmount);
    return output;
}
