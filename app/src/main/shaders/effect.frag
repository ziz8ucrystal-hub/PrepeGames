#version 450
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform EffectUBO {
    mat4 uInvProj;
    mat4 uProj;
    vec2 uResolution;
    float uTime;
    float uDofAmount;
    float uWetness;
    int uEnableGTAO;
    int uEnableSSR;
    int uDebugMode;
} ubo;

layout(set = 0, binding = 1) uniform sampler2D uSceneTex;
layout(set = 0, binding = 2) uniform sampler2D uDepthTex;

float ign(vec2 uv) {
    vec3 magic = vec3(0.06711056, 0.00583715, 52.9829189);
    return fract(magic.z * fract(dot(uv, magic.xy)));
}

vec3 getViewPos(vec2 uv, float d) {
    vec4 ndc = vec4(uv * 2.0 - 1.0, d, 1.0);
    vec4 vp = ubo.uInvProj * ndc;
    return vp.xyz / vp.w;
}

vec3 reconstructViewNormal(vec2 uv, vec3 viewPos, vec2 texel) {
    float dR = texture(uDepthTex, uv + vec2(texel.x, 0.0)).r;
    float dU = texture(uDepthTex, uv - vec2(0.0, texel.y)).r;
    vec3 pR = getViewPos(uv + vec2(texel.x, 0.0), dR);
    vec3 pU = getViewPos(uv - vec2(0.0, texel.y), dU);
    return normalize(cross(pR - viewPos, pU - viewPos));
}

void main() {
    if (ubo.uDebugMode > 0) {
        outColor = texture(uSceneTex, vUv);
        return;
    }
    vec2 texel = 1.0 / ubo.uResolution;
    float noise = ign(gl_FragCoord.xy + fract(ubo.uTime) * 60.0);

    vec2 distFromCenter = vUv - 0.5;
    float caOffset = dot(distFromCenter, distFromCenter) * 0.0012; // light CA only
    vec3 col;
    col.r = texture(uSceneTex, vUv + distFromCenter * caOffset).r;
    col.g = texture(uSceneTex, vUv).g;
    col.b = texture(uSceneTex, vUv - distFromCenter * caOffset).b;

    // Real depth of field: CoC gather with autofocus on screen-center
    // depth (merged from B; clamped so sky focus cannot explode CoC).
    if (ubo.uDofAmount > 0.001) {
        float d0 = texture(uDepthTex, vUv).r;
        float viewZ = abs(getViewPos(vUv, d0).z);
        float centerDepth = texture(uDepthTex, vec2(0.5, 0.5)).r;
        float focusDist = clamp(abs(getViewPos(vec2(0.5, 0.5), centerDepth).z), 1.5, 60.0);
        float coc = clamp(abs(viewZ - focusDist) / max(viewZ, 0.1), 0.0, 1.0)
                  * ubo.uDofAmount;
        if (coc > 0.01) {
            vec2 px = coc * 14.0 / ubo.uResolution;
            vec3 acc = col; float wsum = 1.0;
            const vec2 taps[12] = vec2[12](
                vec2(1.0,0.0), vec2(-1.0,0.0), vec2(0.0,1.0), vec2(0.0,-1.0),
                vec2(0.7,0.7), vec2(-0.7,0.7), vec2(0.7,-0.7), vec2(-0.7,-0.7),
                vec2(0.5,0.0), vec2(-0.5,0.0), vec2(0.0,0.5), vec2(0.0,-0.5));
            for (int i = 0; i < 12; i++) {
                acc += texture(uSceneTex, vUv + taps[i] * px).rgb;
                wsum += 1.0;
            }
            col = acc / wsum;
        }
    }

    float depth = texture(uDepthTex, vUv).r;
    if (depth < 0.9995) {
        vec3 viewPos = getViewPos(vUv, depth);
        vec3 viewNormal = reconstructViewNormal(vUv, viewPos, texel);

        if (ubo.uEnableGTAO == 1) {
            float gtao = 0.0;
            float radiusVS = 0.75;
            for (int d = 0; d < 4; d++) {
                float angle = (float(d) + noise) * 0.78539816;
                vec2 dir = vec2(cos(angle), sin(angle));
                float maxH1 = -1.0, maxH2 = -1.0;
                for (int s = 1; s <= 3; s++) {
                    float stepFrac = float(s) / 3.0;
                    vec2 off = dir * stepFrac * (radiusVS / max(-viewPos.z, 0.5)) * 0.12;
                    vec2 uv1 = vUv + off, uv2 = vUv - off;
                    if (uv1.x > 0.0 && uv1.x < 1.0 && uv1.y > 0.0 && uv1.y < 1.0) {
                        float d1 = texture(uDepthTex, uv1).r;
                        if (d1 < 0.999) {
                            vec3 h1 = getViewPos(uv1, d1) - viewPos;
                            float l1 = length(h1);
                            if (l1 < radiusVS * 1.5 && l1 > 0.01) maxH1 = max(maxH1, dot(h1 / l1, normalize(-viewPos)));
                        }
                    }
                    if (uv2.x > 0.0 && uv2.x < 1.0 && uv2.y > 0.0 && uv2.y < 1.0) {
                        float d2 = texture(uDepthTex, uv2).r;
                        if (d2 < 0.999) {
                            vec3 h2 = getViewPos(uv2, d2) - viewPos;
                            float l2 = length(h2);
                            if (l2 < radiusVS * 1.5 && l2 > 0.01) maxH2 = max(maxH2, dot(h2 / l2, normalize(-viewPos)));
                        }
                    }
                }
                gtao += 0.5 * ((1.0 - max(0.0, maxH1)) + (1.0 - max(0.0, maxH2)));
            }
            col *= clamp(pow(gtao * 0.25, 1.35), 0.35, 1.0);
        }

        if (ubo.uEnableSSR == 1 && ubo.uWetness > 0.05 && viewNormal.y > 0.45) {
            vec3 viewDir = normalize(viewPos);
            vec3 reflDir = reflect(viewDir, viewNormal);
            if (reflDir.z < 0.2) {
                vec3 rayPos = viewPos;
                float stepSize = 0.45;
                vec3 ssrCol = vec3(0.0);
                float ssrHit = 0.0;
                for (int i = 1; i <= 12; i++) {
                    rayPos += reflDir * (stepSize * (1.0 + float(i) * 0.15));
                    vec4 proj = ubo.uProj * vec4(rayPos, 1.0);
                    vec2 rUV = (proj.xy / proj.w) * 0.5 + 0.5;
                    if (rUV.x < 0.0 || rUV.x > 1.0 || rUV.y < 0.0 || rUV.y > 1.0) break;
                    float rDepth = texture(uDepthTex, rUV).r;
                    if (rDepth < 0.9995) {
                        vec3 hitPos = getViewPos(rUV, rDepth);
                        float thickness = hitPos.z - rayPos.z;
                        if (thickness > 0.0 && thickness < 0.85) {
                            ssrCol = texture(uSceneTex, rUV).rgb;
                            float edgeFade = smoothstep(0.0, 0.1, rUV.x) * smoothstep(1.0, 0.9, rUV.x) * smoothstep(0.0, 0.15, rUV.y);
                            ssrHit = edgeFade * (1.0 - float(i) / 13.0);
                            break;
                        }
                    }
                }
                float fresnel = pow(1.0 - max(dot(-viewDir, viewNormal), 0.0), 3.0);
                col = mix(col, ssrCol, ssrHit * ubo.uWetness * (0.25 + 0.55 * fresnel));
            }
        }
    }
    outColor = vec4(col, 1.0);
}
