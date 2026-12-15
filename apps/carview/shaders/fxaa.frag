#version 450
// carview: Post-process spatial AA pass (FXAA 3.11 when rcp_frame.z >= 0, or SMAA 1x
// color-edge morphological AA when rcp_frame.z < 0; always preserves alpha for HDR UI mask).

layout(set = 0, binding = 0) uniform sampler2D src_tex;

layout(push_constant) uniform FxaaPush {
  vec4 rcp_frame;  // x = 1/w, y = 1/h, z = subpix (>=0 FXAA, <0 SMAA 1x), w = edge_threshold
} pc;

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

float fxaa_luma(vec3 rgb) {
  return dot(rgb, vec3(0.299, 0.587, 0.114));
}

float smaa_color_delta(vec3 a, vec3 b) {
  vec3 d = abs(a - b);
  return max(d.r, max(d.g, d.b));
}

// Analytical SMAA-style trapezoidal coverage for an edge segment of lengths (d1, d2)
// with crossing-edge indicators (c1, c2) in [0, 1] on the active side of the edge.
float smaa_edge_weight(float d1, float d2, float c1, float c2) {
  float span = max(d1 + d2, 1.0);
  // Half-pixel distance from center of current pixel to the closer crossing edge.
  if (d1 <= d2) {
    if (c1 < 0.5) return 0.0;
    // Z/L-shape: linearly tapers from 0.5 at the crossing corner down to 0 at span midpoint.
    float mid = (c2 >= 0.5) ? (0.5 * span) : span;
    return clamp(0.5 * (1.0 - (d1 + 0.5) / max(mid, 1.0)), 0.0, 0.5);
  }
  if (c2 < 0.5) return 0.0;
  float mid = (c1 >= 0.5) ? (0.5 * span) : span;
  return clamp(0.5 * (1.0 - (d2 + 0.5) / max(mid, 1.0)), 0.0, 0.5);
}

vec4 run_smaa_1x(vec2 uv, vec2 rcp, vec4 center) {
  float thresh = pc.rcp_frame.w > 0.0 ? pc.rcp_frame.w : 0.08;
  vec3 cL = texture(src_tex, uv + vec2(-rcp.x, 0.0)).rgb;
  vec3 cR = texture(src_tex, uv + vec2(rcp.x, 0.0)).rgb;
  vec3 cT = texture(src_tex, uv + vec2(0.0, -rcp.y)).rgb;
  vec3 cB = texture(src_tex, uv + vec2(0.0, rcp.y)).rgb;

  float dL = smaa_color_delta(center.rgb, cL);
  float dR = smaa_color_delta(center.rgb, cR);
  float dT = smaa_color_delta(center.rgb, cT);
  float dB = smaa_color_delta(center.rgb, cB);

  // Local contrast adaptation (Jimenez et al. SMAA 1x §3.1): discard weak secondary edges
  // next to stronger neighbors so road asphalt & foliage grain stays razor sharp.
  float maxD = max(max(dL, dR), max(dT, dB));
  if (maxD < thresh) return center;
  float localThresh = max(thresh, 0.5 * maxD);

  float eH = max(dT, dB);
  float eV = max(dL, dR);
  bool isHorz = (eH >= eV);
  float activeDelta = isHorz ? eH : eV;
  if (activeDelta < localThresh) return center;

  // Determine which side of the pixel carries the stronger edge normal.
  float sideSign = isHorz ? ((dT >= dB) ? -1.0 : 1.0) : ((dL >= dR) ? -1.0 : 1.0);
  vec2 stepDir = isHorz ? vec2(rcp.x, 0.0) : vec2(0.0, rcp.y);
  vec2 normDir = isHorz ? vec2(0.0, sideSign * rcp.y) : vec2(sideSign * rcp.x, 0.0);

  // Bidirectional morphological span search (up to 16 px each direction) along the edge.
  float searchThresh = max(thresh * 0.75, activeDelta * 0.35);
  float distNeg = 0.0;
  float distPos = 0.0;
  bool stopNeg = false;
  bool stopPos = false;
  for (int i = 1; i <= 16; ++i) {
    if (stopNeg && stopPos) break;
    float fi = float(i);
    if (!stopNeg) {
      vec2 pA = uv - stepDir * fi;
      float ed = smaa_color_delta(texture(src_tex, pA).rgb, texture(src_tex, pA + normDir).rgb);
      if (ed >= searchThresh) {
        distNeg = fi;
      } else {
        stopNeg = true;
      }
    }
    if (!stopPos) {
      vec2 pB = uv + stepDir * fi;
      float ed = smaa_color_delta(texture(src_tex, pB).rgb, texture(src_tex, pB + normDir).rgb);
      if (ed >= searchThresh) {
        distPos = fi;
      } else {
        stopPos = true;
      }
    }
  }

  // Crossing-edge detection at both span ends to distinguish L-, Z-, and U-patterns
  // and protect sharp 90-degree corners from rounding.
  vec2 endNegA = uv - stepDir * (distNeg + 1.0);
  vec2 endNegB = endNegA + normDir;
  float crossNegSide = smaa_color_delta(texture(src_tex, endNegA).rgb,
                                        texture(src_tex, endNegA + stepDir).rgb);
  float crossNegOpp = smaa_color_delta(texture(src_tex, endNegB).rgb,
                                       texture(src_tex, endNegB + stepDir).rgb);
  float cNeg = (crossNegSide >= searchThresh && crossNegSide >= crossNegOpp * 0.85) ? 1.0 : 0.0;

  vec2 endPosA = uv + stepDir * (distPos + 1.0);
  vec2 endPosB = endPosA + normDir;
  float crossPosSide = smaa_color_delta(texture(src_tex, endPosA).rgb,
                                        texture(src_tex, endPosA - stepDir).rgb);
  float crossPosOpp = smaa_color_delta(texture(src_tex, endPosB).rgb,
                                       texture(src_tex, endPosB - stepDir).rgb);
  float cPos = (crossPosSide >= searchThresh && crossPosSide >= crossPosOpp * 0.85) ? 1.0 : 0.0;

  float weight = smaa_edge_weight(distNeg, distPos, cNeg, cPos);

  // Corner preservation: if both perpendicular crossing directions fire at distance 0 (sharp corner),
  // damp blend weight by 75% (SMAA_CORNER_ROUNDING = 25).
  if (distNeg < 0.5 && distPos < 0.5 && cNeg > 0.5 && cPos > 0.5) {
    weight *= 0.25;
  }

  // Diagonal micro-edge check when axis-aligned span is tiny (1-2 px staircases on 45-deg lines).
  if (weight <= 0.001 && distNeg <= 1.0 && distPos <= 1.0) {
    vec3 cDiag1 = texture(src_tex, uv + stepDir + normDir).rgb;
    vec3 cDiag2 = texture(src_tex, uv - stepDir + normDir).rgb;
    float dDiag1 = smaa_color_delta(center.rgb, cDiag1);
    float dDiag2 = smaa_color_delta(center.rgb, cDiag2);
    if (min(dDiag1, dDiag2) < searchThresh * 0.65 && max(dDiag1, dDiag2) >= searchThresh) {
      weight = 0.25;
    }
  }

  if (weight <= 0.001) return center;
  vec3 blended = texture(src_tex, uv + normDir * weight).rgb;
  return vec4(blended, center.a);
}

void main() {
  vec2 rcp = pc.rcp_frame.xy;
  vec4 center = texture(src_tex, v_uv);
  if (pc.rcp_frame.z < 0.0) {
    out_color = run_smaa_1x(v_uv, rcp, center);
    return;
  }
  float lumaM = fxaa_luma(center.rgb);
  float lumaN = fxaa_luma(textureOffset(src_tex, v_uv, ivec2(0, -1)).rgb);
  float lumaS = fxaa_luma(textureOffset(src_tex, v_uv, ivec2(0, 1)).rgb);
  float lumaW = fxaa_luma(textureOffset(src_tex, v_uv, ivec2(-1, 0)).rgb);
  float lumaE = fxaa_luma(textureOffset(src_tex, v_uv, ivec2(1, 0)).rgb);

  float rangeMin = min(lumaM, min(min(lumaN, lumaS), min(lumaW, lumaE)));
  float rangeMax = max(lumaM, max(max(lumaN, lumaS), max(lumaW, lumaE)));
  float range = rangeMax - rangeMin;
  float edgeThresh = pc.rcp_frame.w > 0.0 ? pc.rcp_frame.w : 0.125;
  if (range < max(0.0312, rangeMax * edgeThresh)) {
    out_color = center;
    return;
  }

  float lumaNW = fxaa_luma(textureOffset(src_tex, v_uv, ivec2(-1, -1)).rgb);
  float lumaNE = fxaa_luma(textureOffset(src_tex, v_uv, ivec2(1, -1)).rgb);
  float lumaSW = fxaa_luma(textureOffset(src_tex, v_uv, ivec2(-1, 1)).rgb);
  float lumaSE = fxaa_luma(textureOffset(src_tex, v_uv, ivec2(1, 1)).rgb);

  float lumaNS = lumaN + lumaS;
  float lumaWE = lumaW + lumaE;
  float subpixRcpRange = 1.0 / range;
  float subpixNSWE = lumaNS + lumaWE;
  float edgeHorz1 = (-2.0 * lumaM) + lumaNS;
  float edgeVert1 = (-2.0 * lumaM) + lumaWE;

  float lumaNESE = lumaNE + lumaSE;
  float lumaNWNE = lumaNW + lumaNE;
  float edgeHorz2 = (-2.0 * lumaE) + lumaNESE;
  float edgeVert2 = (-2.0 * lumaN) + lumaNWNE;

  float lumaNWSW = lumaNW + lumaSW;
  float lumaSWSE = lumaSW + lumaSE;
  float edgeHorz4 = (abs(edgeHorz1) * 2.0) + abs(edgeHorz2);
  float edgeVert4 = (abs(edgeVert1) * 2.0) + abs(edgeVert2);
  float edgeHorz3 = (-2.0 * lumaW) + lumaNWSW;
  float edgeVert3 = (-2.0 * lumaS) + lumaSWSE;
  float edgeHorz = abs(edgeHorz3) + edgeHorz4;
  float edgeVert = abs(edgeVert3) + edgeVert4;

  float subpixNWSWNESE = lumaNWSW + lumaNESE;
  float lengthSign = rcp.x;
  bool horzSpan = edgeHorz >= edgeVert;
  float subpixA = subpixNSWE * 2.0 + subpixNWSWNESE;

  if (!horzSpan) lumaN = lumaW;
  if (!horzSpan) lumaS = lumaE;
  if (horzSpan) lengthSign = rcp.y;
  float subpixB = (subpixA * (1.0 / 12.0)) - lumaM;

  float gradientN = lumaN - lumaM;
  float gradientS = lumaS - lumaM;
  float lumaNN = lumaN + lumaM;
  float lumaSS = lumaS + lumaM;
  bool pairN = abs(gradientN) >= abs(gradientS);
  float gradient = max(abs(gradientN), abs(gradientS));
  if (pairN) lengthSign = -lengthSign;
  float subpixC = clamp(abs(subpixB) * subpixRcpRange, 0.0, 1.0);

  vec2 posB = v_uv;
  vec2 offNP = vec2(horzSpan ? rcp.x : 0.0, horzSpan ? 0.0 : rcp.y);
  if (!horzSpan) posB.x += lengthSign * 0.5;
  if (horzSpan) posB.y += lengthSign * 0.5;

  vec2 posN = posB - offNP;
  vec2 posP = posB + offNP;
  float subpixD = ((-2.0) * subpixC) + 3.0;
  float lumaEndN = fxaa_luma(texture(src_tex, posN).rgb);
  float subpixE = subpixC * subpixC;
  float lumaEndP = fxaa_luma(texture(src_tex, posP).rgb);

  if (!pairN) lumaNN = lumaSS;
  float gradientScaled = gradient * (1.0 / 4.0);
  float lumaMM = lumaM - lumaNN * 0.5;
  float subpixF = subpixD * subpixE;
  bool lumaMLTZero = lumaMM < 0.0;

  lumaEndN -= lumaNN * 0.5;
  lumaEndP -= lumaNN * 0.5;
  bool doneN = abs(lumaEndN) >= gradientScaled;
  bool doneP = abs(lumaEndP) >= gradientScaled;
  if (!doneN) posN -= offNP * 1.5;
  if (!doneP) posP += offNP * 1.5;

  const float kSteps[4] = float[](2.0, 2.0, 4.0, 8.0);
  for (int s = 0; s < 4; ++s) {
    if (doneN && doneP) break;
    if (!doneN) lumaEndN = fxaa_luma(texture(src_tex, posN).rgb) - lumaNN * 0.5;
    if (!doneP) lumaEndP = fxaa_luma(texture(src_tex, posP).rgb) - lumaNN * 0.5;
    doneN = abs(lumaEndN) >= gradientScaled;
    doneP = abs(lumaEndP) >= gradientScaled;
    if (!doneN) posN -= offNP * kSteps[s];
    if (!doneP) posP += offNP * kSteps[s];
  }

  float dstN = horzSpan ? (v_uv.x - posN.x) : (v_uv.y - posN.y);
  float dstP = horzSpan ? (posP.x - v_uv.x) : (posP.y - v_uv.y);
  bool goodSpanN = (lumaEndN < 0.0) != lumaMLTZero;
  float spanLength = dstP + dstN;
  bool goodSpanP = (lumaEndP < 0.0) != lumaMLTZero;
  float spanLengthRcp = 1.0 / max(spanLength, 1e-6);

  bool directionN = dstN < dstP;
  float dst = min(dstN, dstP);
  bool goodSpan = directionN ? goodSpanN : goodSpanP;
  float subpixG = subpixF * subpixF;
  float pixelOffset = (dst * (-spanLengthRcp)) + 0.5;
  float subpixH = subpixG * (pc.rcp_frame.z > 0.0 ? pc.rcp_frame.z : 0.75);

  float pixelOffsetGood = goodSpan ? pixelOffset : 0.0;
  float pixelOffsetSubpix = max(pixelOffsetGood, subpixH);
  vec2 posM = v_uv;
  if (!horzSpan) posM.x += pixelOffsetSubpix * lengthSign;
  if (horzSpan) posM.y += pixelOffsetSubpix * lengthSign;

  out_color = vec4(texture(src_tex, posM).rgb, center.a);
}
