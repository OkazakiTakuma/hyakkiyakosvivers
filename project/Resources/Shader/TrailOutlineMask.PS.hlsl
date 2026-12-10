float4 main(float4 color : COLOR) : SV_TARGET0
{
    // 消えかけの外光には輪郭線を付けない。
    clip(color.a - 0.15f);
    // PSOの書き込みマスクで色出力を抑止する。
    return color;
}
