// XSharper - post pass for the game's frame (Xbox 360 HLSL):
//   FXAA anti-aliasing, after FXAA 3.11 "Console" by Timothy Lottes (NVIDIA),
//        the variant written for Xbox 360 / PS3. ("Quality" preset 12 was
//        tried: 49 -> 39 fps in GTA IV, no visible gain.)
//   RCAS AMD FidelityFX Robust CAS (FSR 1's sharpener), from ffx_fsr1.h (MIT
//        License, (c) 2021 Advanced Micro Devices, Inc.): cross taps only
//        (5 fetches without FXAA), limits the lobe so edges get fewer halos.
//   EDGE our own anti-aliasing (XEdge in the menu): finds how far the step of a
//        jagged edge runs both ways, works out where the real edge crosses this
//        pixel and mixes in the one neighbour across it by exactly that much.
//        Nothing off the edge is touched, so textures stay sharp. 7 fetches on
//        top of the cross. Simulated against an 8x8 supersampled picture:
//        39.6 dB, FXAA 38.1, untouched 35.7.
//   XSHARP our own, for 720p frames the console then stretches to 1080p: fine
//        detail (cross) + local contrast (4 bilinear taps 1.5 px out). Less
//        on strong edges / HUD, dark and flat areas; refined = also smooths
//        flat, grainy areas. Luma only (no colour fringes).
// One pass does both: high-contrast edges get FXAA, the rest gets sharpened, so
// no second pass / resolve is needed. FXAA reads the whole 3x3, plus 4 fetches.
// FXAA only (SHARPEN 0): like the original FXAA Console, the 4 corner lumas come
// from bilinear fetches half a texel off (each the average of 4 pixels):
// 1 + 4 + 4 = 9 fetches instead of 13 (the pass is texture-fetch bound).
//
// No shader constants (setting c0 at runtime hangs the GPU here), so the
// options are compiled in; shaders.bat builds every combination:
//   SHARPEN 0 = no sharpening (FXAA only)     FXAA  1 = anti-aliasing on
//   NOISE  1 = RCAS denoise / XSharp grain    RSCALE  RCAS strength (2^-sharpness)
//   EDGE   1 = XEdge instead of FXAA
//   XSHARP 1 = XSharp instead of RCAS         XFINE / XWIDE  its two strengths
// The texel size comes from the uv gradients (ddx/ddy), the 3x3 neighbours
// from the fetch's own texel offsets: any resolution works.
// The texture swizzle gives real R,G,B in .rgb and the front buffer's extra
// byte in .a; the output is rotated back to the front buffer's byte order.

#ifndef SHARPEN
#define SHARPEN 1
#endif
#ifndef NOISE
#define NOISE 0
#endif
#ifndef FXAA
#define FXAA 0
#endif
#ifndef EDGE
#define EDGE 0
#endif
#ifndef RSCALE
#define RSCALE 0.66
#endif

#ifndef XSHARP
#define XSHARP 0
#endif
#ifndef XFINE
#define XFINE 1.0
#endif
#ifndef XWIDE
#define XWIDE 0.55
#endif

// The 4 corner taps: only when FXAA needs them
#define CORNERS (SHARPEN && FXAA)
#define RCAS_LIMIT (0.25 - 1.0 / 16.0)

// FXAA Console defaults
#define FXAA_EDGE_THRESHOLD     0.125   // relative local contrast for an edge
#define FXAA_EDGE_THRESHOLD_MIN 0.04    // ignore edges darker than this
#define FXAA_SHARPNESS          8.0     // longer search along near-axis edges

// Text guard (FXAA smeared HUD text badly):
//  - thin lines: a pixel brighter / darker than both neighbours (left+right
//    or up+down) by FXAA_LINE_DELTA is a 1-2 px stroke, not an edge: no FXAA
//  - contrast cap: text is near maximum contrast; FXAA fades out between
//    FXAA_CAP_LO and FXAA_CAP_HI of the 3x3 luma range
#define FXAA_LINE_DELTA         0.08
#define FXAA_CAP_LO             0.45
#define FXAA_CAP_HI             0.70

// XEdge
#define EDGE_LINE_DELTA         0.03    // a 1 px stroke (text) is not a step
#define EDGE_CORNER             0.12    // 45 degree stairs: fixed share

sampler2D frame : register(s0);

#define TAP(dst, ox, oy) \
    asm { tfetch2D dst, uv, frame, OffsetX = ox, OffsetY = oy };

// At any position; no mip choice from gradients (one size only), so it may
// stand in a branch
#define TAPAT(dst, at) \
    asm { tfetch2D dst, at, frame, UseComputedLOD = false };

float Luma(float3 rgb)
{
    return dot(rgb, float3(0.299, 0.587, 0.114));
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
#if SHARPEN || EDGE
    //  a b c
    //  d e f
    //  g h i
    // (tap names: single letters like c are register names inside asm)
    float4 tapB, tapD, tapE, tapF, tapH;
    TAP(tapB,  0.0, -1.0)
    TAP(tapD, -1.0,  0.0)
    TAP(tapE,  0.0,  0.0)
    TAP(tapF,  1.0,  0.0)
    TAP(tapH,  0.0,  1.0)
    float3 b = tapB.rgb, d = tapD.rgb, e = tapE.rgb, f = tapF.rgb, h = tapH.rgb;
#if CORNERS
    float4 tapA, tapC, tapG, tapI;
    TAP(tapA, -1.0, -1.0)
    TAP(tapC,  1.0, -1.0)
    TAP(tapG, -1.0,  1.0)
    TAP(tapI,  1.0,  1.0)
    float3 a = tapA.rgb, c = tapC.rgb, g = tapG.rgb, i = tapI.rgb;
#endif
#else
    // FXAA only: center + 4 bilinear corner taps
    float4 tapE, tapNw, tapNe, tapSw, tapSe;
    TAP(tapE,   0.0,  0.0)
    TAP(tapNw, -0.5, -0.5)
    TAP(tapNe,  0.5, -0.5)
    TAP(tapSw, -0.5,  0.5)
    TAP(tapSe,  0.5,  0.5)
    float3 e = tapE.rgb;
#endif

#if EDGE || (SHARPEN && (NOISE || FXAA || XSHARP))
    float lb = Luma(b), ld = Luma(d), le = Luma(e), lf = Luma(f), lh = Luma(h);
#if CORNERS
    float la = Luma(a), lc = Luma(c), lg = Luma(g), li = Luma(i);
#endif
#endif

    // ---------------------------------------------------------- Sharpening
#if !SHARPEN
    float3 o = e;
#elif XSHARP
    float4 tapNw, tapNe, tapSw, tapSe;
    TAP(tapNw, -1.5, -1.5)
    TAP(tapNe,  1.5, -1.5)
    TAP(tapSw, -1.5,  1.5)
    TAP(tapSe,  1.5,  1.5)
    float4 wideL = float4(Luma(tapNw.rgb), Luma(tapNe.rgb), Luma(tapSw.rgb), Luma(tapSe.rgb));
    float ringL = ((lb + ld) + (lf + lh)) * 0.25;
    float mnL = min(min(min(lb, ld), min(lf, lh)), le);
    float mxL = max(max(max(lb, ld), max(lf, lh)), le);
    float rngL = max(mxL, max(max(wideL.x, wideL.y), max(wideL.z, wideL.w))) -
                 min(mnL, min(min(wideL.x, wideL.y), min(wideL.z, wideL.w)));

    float gate   = saturate((rngL - 3.0 / 255.0) * (255.0 / 9.0));      // flat / grain: off
    float amount = gate * (1.0 - 0.75 * saturate((rngL - 0.20) * 2.5))  // strong edge: 1/4
                        * saturate(0.5 + le * 5.0);                     // dark: half
    float fineL = (le - ringL) * XFINE * amount;
#if NOISE
    fineL -= (le - ringL) * 0.6 * (1.0 - gate);                         // smooth the grain
#endif
    float midL = clamp(((ringL + le) * 0.5 - dot(wideL, 0.25)) * XWIDE * amount, -0.07, 0.07);
    // The fine part never leaves the cross's min..max: no halos
    float3 o = saturate(e + (clamp(le + fineL, mnL, mxL) + midL - le));
#else
    // Lobe: as strong as possible without leaving the cross's min..max
    float3 mn4 = min(min(b, d), min(f, h));
    float3 mx4 = max(max(b, d), max(f, h));
    float3 hitMin = min(mn4, e) / max(4.0 * mx4, 1.0 / 256.0);
    float3 hitMax = (1.0 - max(mx4, e)) / min(4.0 * mn4 - 4.0, -1.0 / 256.0);
    float3 lobeRGB = max(-hitMin, hitMax);
    float lobe = max(-RCAS_LIMIT, min(max(max(lobeRGB.r, lobeRGB.g), lobeRGB.b), 0.0)) * RSCALE;
#if NOISE
    // Denoise: less sharpening where the center stands out like grain
    float nz = 0.25 * ((lb + ld) + (lf + lh)) - le;
    float lr = max(max(max(lb, ld), max(lf, lh)), le) - min(min(min(lb, ld), min(lf, lh)), le);
    nz = saturate(abs(nz) / max(lr, 1.0 / 256.0));
    lobe *= 1.0 - 0.5 * nz;
#endif
    float3 o = saturate((lobe * ((b + d) + (f + h)) + e) / (4.0 * lobe + 1.0));
#endif

    // --------------------------------------------------------------- FXAA
    // One texel in uv units, from the interpolated uv itself
    float2 texel = float2(ddx(uv.x), ddy(uv.y));
#if FXAA
    // The 4 corner lumas (FXAA Console reads them with bilinear half-texel taps)
#if SHARPEN
    float lNw = (la + lb + ld + le) * 0.25;
    float lNe = (lb + lc + le + lf) * 0.25;
    float lSw = (ld + le + lg + lh) * 0.25;
    float lSe = (le + lf + lh + li) * 0.25;
#else
    float le  = Luma(e);
    float lNw = Luma(tapNw.rgb), lNe = Luma(tapNe.rgb);
    float lSw = Luma(tapSw.rgb), lSe = Luma(tapSe.rgb);
#endif

    float lMin = min(le, min(min(lNw, lNe), min(lSw, lSe)));
    float lMax = max(le, max(max(lNw, lNe), max(lSw, lSe)));
    float edge = step(max(FXAA_EDGE_THRESHOLD_MIN, lMax * FXAA_EDGE_THRESHOLD), lMax - lMin);

    // Edge direction
    float dirSwMinusNe = lSw - lNe;
    float dirSeMinusNw = lSe - lNw;
    float2 dir1 = float2(dirSwMinusNe + dirSeMinusNw, dirSwMinusNe - dirSeMinusNw);
    dir1 /= max(length(dir1), 1.0 / 1024.0);

    float3 n1 = tex2D(frame, uv - dir1 * texel * 0.5).rgb;
    float3 p1 = tex2D(frame, uv + dir1 * texel * 0.5).rgb;

    float  dirAbsMinTimesC = min(abs(dir1.x), abs(dir1.y)) * FXAA_SHARPNESS;
    float2 dir2 = clamp(dir1 / max(dirAbsMinTimesC, 1.0 / 1024.0), -2.0, 2.0);

    float3 n2 = tex2D(frame, uv - dir2 * texel * 2.0).rgb;
    float3 p2 = tex2D(frame, uv + dir2 * texel * 2.0).rgb;

    float3 rgbA = n1 + p1;
    float3 rgbB = (n2 + p2) * 0.25 + rgbA * 0.25;
    float  lB   = Luma(rgbB);
    float3 aa   = (lB < lMin || lB > lMax) ? rgbA * 0.5 : rgbB;

    // Text guard
#if SHARPEN
    float ridgeH = max(le - max(ld, lf), min(ld, lf) - le);
    float ridgeV = max(le - max(lb, lh), min(lb, lh) - le);
    float thin   = step(FXAA_LINE_DELTA, max(ridgeH, ridgeV));
    float rMin   = min(min(min(la, lb), min(lc, ld)), min(min(le, lf), min(min(lg, lh), li)));
    float rMax   = max(max(max(la, lb), max(lc, ld)), max(max(le, lf), max(max(lg, lh), li)));
    float range3 = rMax - rMin;
#else
    // From the corner averages: a 1-2 px stroke through the center makes the
    // center stand out from all 4 corners by about half its contrast; the
    // corner range is about half the true 3x3 range.
    float cMin   = min(min(lNw, lNe), min(lSw, lSe));
    float cMax   = max(max(lNw, lNe), max(lSw, lSe));
    float thin   = step(FXAA_LINE_DELTA * 0.5, max(le - cMax, cMin - le));
    float range3 = (lMax - lMin) * 2.0;
#endif
    float cap    = saturate((range3 - FXAA_CAP_LO) / (FXAA_CAP_HI - FXAA_CAP_LO));
    edge *= (1.0 - thin) * (1.0 - cap);

    o = lerp(o, aa, edge);
#endif

    // -------------------------------------------------------------- XEdge
#if EDGE
    // Most pixels are no edge: too little contrast, or a 1 px stroke. The
    // branch skips the 7 fetches below for them (GPU groups of pixels at once).
    float eMin  = min(le, min(min(lb, lh), min(ld, lf)));
    float eMax  = max(le, max(max(lb, lh), max(ld, lf)));
    float lineH = max(le - max(ld, lf), min(ld, lf) - le);
    float lineV = max(le - max(lb, lh), min(lb, lh) - le);
    [branch]
    if (eMax - eMin >= max(FXAA_EDGE_THRESHOLD_MIN, eMax * FXAA_EDGE_THRESHOLD) &&
        max(lineH, lineV) <= EDGE_LINE_DELTA)
    {
        // The bigger step up/down and left/right, and which side it is on
        float stepN = abs(lb - le), stepS = abs(lh - le), stepW = abs(ld - le), stepE = abs(lf - le);
        float stepV = max(stepN, stepS), stepH = max(stepW, stepE);
        float sideY = stepN >= stepS ? -1.0 : 1.0;
        float sideX = stepW >= stepE ? -1.0 : 1.0;

        // At a stair corner both are big: the edge runs the way the step goes on
        float4 tapV, tapO;
        float2 atV = uv + float2(sideX, -sideY) * texel;
        float2 atO = uv + float2(-sideX, sideY) * texel;
        TAPAT(tapV, atV)
        TAPAT(tapO, atO)
        float goesV = abs(Luma(tapV.rgb) - le);
        float goesH = abs(Luma(tapO.rgb) - le);
        float hor   = step(stepH + goesV, stepV + goesH);      // 1 = the edge runs sideways

        float3 across  = lerp(sideX < 0.0 ? d : f, sideY < 0.0 ? b : h, hor);
        float  delta   = Luma(across) - le;
        float2 along   = float2(hor, 1.0 - hor) * texel;
        float2 toEdge  = float2(sideX * (1.0 - hor), sideY * hor) * texel;
        float2 onEdge  = uv + toEdge * 0.5;
        float  mid     = le + delta * 0.5;
        float  gap     = max(abs(delta), 1.0 / 1024.0);

        // Each tap averages 2 x 2 pixels right on the edge. Away from 'mid' = the
        // step has ended: before both columns (2) or only the farther one (1)
        float4 tapN1, tapP1, tapN2, tapP2, tapBack;
        float2 atN1 = onEdge - along * 1.5, atP1 = onEdge + along * 1.5;
        float2 atN2 = onEdge - along * 3.5, atP2 = onEdge + along * 3.5;
        TAPAT(tapN1, atN1)
        TAPAT(tapP1, atP1)
        TAPAT(tapN2, atN2)
        TAPAT(tapP2, atP2)
        float4 v = float4(Luma(tapN1.rgb), Luma(tapP1.rgb), Luma(tapN2.rgb), Luma(tapP2.rgb)) - mid;
        float4 columns = clamp(abs(v) * 4.0 / gap, 1.0, 2.0);
        float4 ended   = step(gap * 0.2, abs(v));
        float2 dist    = lerp(lerp(5.0, 4.5 - columns.zw, ended.zw), 2.5 - columns.xy, ended.xy);
        float2 endV    = lerp(v.zw * ended.zw, v.xy, ended.xy);

        // Mix only if, at the nearer end, the edge turns to this pixel's side
        float nearV = dist.x < dist.y ? endV.x : endV.y;
        float share = 0.5 - min(dist.x, dist.y) / (dist.x + dist.y);
        share *= step(0.00001, nearV * delta);
        share  = max(share, EDGE_CORNER * step(abs(stepV - stepH), 0.25 * max(stepV, stepH)));

        // A 2 px stroke is no edge either: the colour across is back 2 px behind
        float2 atBack = uv - toEdge * 2.0;
        TAPAT(tapBack, atBack)
        float back = Luma(tapBack.rgb) - le;
        share *= step(back * delta, 0.5 * delta * delta);
        o = lerp(o, across, share);
    }
#endif

    return float4(tapE.a, o.r, o.g, o.b);
}
