#include "CopyImage.hlsli"

Texture2D<float> gDepthTexture : register(t0);
Texture2D<float4> gFogNoiseTexture : register(t1);
SamplerState gDepthSampler : register(s0);
SamplerState gFogSampler : register(s1);

static const float kDepthEpsilon = 0.0001f;
static const float kLowLayerFadeBelow = 0.20f;
static const float kLowLayerFadeAbove = 0.42f;
static const float kVerticalWindRate = 0.27f;
static const float kBroadNoiseScale = 0.22f;
static const float kDetailNoiseScale = 0.53f;
static const float kDetailWindRate = 0.65f;
static const float2 kDetailNoiseOffset = float2(0.37f, 0.61f);
static const float kDetailNoiseWeight = 0.28f;
static const float2 kParticleDetailThresholds = float2(0.48f, 0.82f);
static const float2 kParticleBroadThresholds = float2(0.35f, 0.72f);
static const float kParticleBroadBase = 0.55f;
static const float kParticleBroadVariation = 0.45f;
static const float kParticleNearDensity = 0.22f;
static const float kParticleDistanceDensity = 0.38f;
static const float kDistanceFogWeight = 0.58f;
static const float kLowLayerWeight = 0.52f;

cbuffer ColorInfo : register(b0)
{
    float4 tintColor;
    int enableGrayscale;
    int enableVignetting;
    int enableSmoothing;
    int enableGaussianFilter;
    int enableRadialBlur;
    int enableRandom;
    int radialBlurSamples;
    int enableOutline;
    int enableDissolve;
    float vignetteIntensity;
    float vignetteRadius;
    float vignetteSoftness;
    float radialBlurStrength;
    float randomStrength;
    float outlineStrength;
    float outlineThreshold;
    float outlineThickness;
    float dissolveThreshold;
    float dissolveEdgeWidth;
    float time;
    float2 texelSize;
    float2 cameraNearFar;
    float4 outlineColor;
    float4 dissolveEdgeColor;
    float damageVignetteIntensity;
    float damageVignetteRadius;
    float damageVignetteSoftness;
    float paddingDamageVignette;
    int enableBloom;
    float bloomThreshold;
    float bloomIntensity;
    float bloomRadius;
    float exposure;
    int enableToneMapping;
    float bloomKnee;
    float paddingHdr;
    int enableFog;
    float fogDensity;
    float fogHeight;
    float fogNoiseScale;
    float4 fogColor;
    float fogNoiseStrength;
    float fogSpeed;
    float fogDistanceStart;
    float fogDistanceEnd;
    float fogParticleAmount;
    int fogHighQuality;
    float2 paddingFog;
};

float main(VertexShaderOutput input) : SV_TARGET
{
    const float deviceDepth = gDepthTexture.Sample(gDepthSampler, input.uv);
    const float nearClip = max(cameraNearFar.x, kDepthEpsilon);
    const float farClip = max(cameraNearFar.y, nearClip + kDepthEpsilon);
    const float linearDepth = (nearClip * farClip) /
        max(farClip - deviceDepth * (farClip - nearClip), kDepthEpsilon);
    const float distanceFog = smoothstep(fogDistanceStart, fogDistanceEnd, linearDepth);
    const float lowLayer = smoothstep(
        fogHeight - kLowLayerFadeBelow, min(fogHeight + kLowLayerFadeAbove, 1.0f), input.uv.y);
    const float2 wind = float2(time * fogSpeed, time * fogSpeed * kVerticalWindRate);
    const float broadNoise = gFogNoiseTexture.Sample(
        gFogSampler, input.uv * fogNoiseScale * kBroadNoiseScale + wind).r;
    float detailNoise = broadNoise;
    if (fogHighQuality != 0)
    {
        detailNoise = gFogNoiseTexture.Sample(
            gFogSampler, input.uv * fogNoiseScale * kDetailNoiseScale - wind * kDetailWindRate + kDetailNoiseOffset).r;
    }
    const float detailWeight = fogHighQuality != 0 ? kDetailNoiseWeight : 0.0f;
    const float shapedNoise = saturate(
        broadNoise * (1.0f - detailWeight) + detailNoise * detailWeight);
    const float densityVariation = lerp(
        1.0f - fogNoiseStrength, 1.0f + fogNoiseStrength, shapedNoise);
    float particleFog = 0.0f;
    if (fogHighQuality != 0)
    {
        const float particleShape = smoothstep(kParticleDetailThresholds.x, kParticleDetailThresholds.y, detailNoise) *
            (kParticleBroadBase + kParticleBroadVariation *
                smoothstep(kParticleBroadThresholds.x, kParticleBroadThresholds.y, broadNoise));
        particleFog = particleShape * lowLayer * fogParticleAmount *
            (kParticleNearDensity + distanceFog * kParticleDistanceDensity);
    }
    return saturate(
        (distanceFog * kDistanceFogWeight + lowLayer * kLowLayerWeight) * fogDensity * densityVariation + particleFog);
}
