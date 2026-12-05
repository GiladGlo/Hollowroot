#pragma once
// Hollowroot - embedded GLSL 330 shaders (only Render3D.cpp includes this)
namespace {
// ------------------------------------------------------------------ shaders (embedded, GLSL 330)

// Stationary start cliffs share the ground atlas. Evaluate scene lighting at the mesh
// vertices and reuse the baked joint shading; the pixel pass only resolves stone detail.
const char* CLIFF_VS=R"(#version 330
in vec3 vertexPosition; in vec3 vertexNormal; in vec2 vertexTexCoord; in vec4 vertexColor;
uniform mat4 mvp;
uniform vec3 sunDir,sunColor,skyAmb,groundAmb,viewPos;
uniform float fogNear,fogFar;
uniform int numLights; uniform vec4 lightPos[16],lightCol[16];
out vec3 colour; out vec2 uv; out float haze;
void main(){
    vec3 n=normalize(vertexNormal);
    vec3 illumination=mix(groundAmb,skyAmb,n.y*.5+.5)+sunColor*max(0.,dot(n,-sunDir));
    for(int i=0;i<numLights;++i){
        vec3 delta=lightPos[i].xyz-vertexPosition;
        float distanceToLight=length(delta);
        float strength=max(0.,1.-distanceToLight/lightPos[i].w);
        illumination+=lightCol[i].rgb*lightCol[i].a*strength*strength*
            (.22+.78*max(0.,dot(n,delta/max(distanceToLight,.001))));
    }
    colour=1.-exp(-vertexColor.rgb*illumination*1.19);
    haze=clamp((length(viewPos-vertexPosition)-fogNear)/(fogFar-fogNear),0.,1.);
    uv=vertexTexCoord;
    gl_Position=mvp*vec4(vertexPosition,1.);
})";
const char* CLIFF_FS=R"(#version 330
in vec3 colour; in vec2 uv; in float haze;
uniform sampler2D texture0,stoneAtlas; uniform vec3 fogColor;
out vec4 finalColor;
float stone(vec2 p) {
    return textureGrad(stoneAtlas,vec2(.004,.504)+.492*fract(p),
                       dFdx(p)*.492,dFdy(p)*.492).r;
}
void main(){
    float grain=texture(texture0,uv*2.8).r;
    float bedding=stone(uv*1.8);
    float exposure=clamp((grain-.65)*2.8+.56+.26*bedding,.36,1.09);
    finalColor=vec4(mix(colour*exposure,fogColor,haze),1.);
})";

const char* LIT_VS = R"(#version 330
in vec3 vertexPosition;
in vec4 vertexTangent;
uniform float surfaceDetail; in vec3 vertexNormal; in vec4 vertexColor; in vec2 vertexTexCoord;
uniform mat4 matModel; uniform mat4 matNormal; uniform mat4 matView; uniform mat4 matProjection;
uniform float uTime;
out vec3 fragPos; out vec3 fragNormal; out vec4 fragColor; out vec2 fragTexCoord; out vec3 objectPos;

uniform float uBridgeOn; uniform vec2 uBridgeSpan;
uniform vec4 uBridgeLoads[8]; uniform float uBridgeClock; uniform float uBridgeSway;
vec2 BridgeWarp(float x) {
    if(x<=uBridgeSpan.x||x>=uBridgeSpan.y)return vec2(0);
    float u=(x-uBridgeSpan.x)/(uBridgeSpan.y-uBridgeSpan.x);
    float envelope=sin(3.141592654*u);envelope*=envelope;
    float load=0;
    for(int i=0;i<8;++i){float q=(x-uBridgeLoads[i].x)/max(0.001,uBridgeLoads[i].z);load+=uBridgeLoads[i].y*exp(-q*q);}
    return vec2(-envelope*clamp(0.028+load,0.005,0.135),envelope*(uBridgeSway+0.003*sin(uBridgeClock*1.1+u*6.283185308)));
}

void main() {
    vec4 wp = matModel * vec4(vertexPosition, 1.0);
    float sway = 1.0 - vertexColor.a;                       // vertex alpha < 1 marks foliage that moves in the wind
    if (uBridgeOn<0.5 && sway > 0.0) {
        wp.x += sin(uTime * 1.7 + wp.x * 0.45 + wp.z * 0.3) * 0.10 * sway;
        wp.z += cos(uTime * 1.3 + wp.x * 0.35) * 0.05 * sway;
    }
    vec3 normal=normalize(mat3(matNormal)*vertexNormal);
    if(uBridgeOn>0.5) {
        vec2 displacement=BridgeWarp(wp.x)*vertexColor.a;
        vec2 slope=(BridgeWarp(wp.x+0.005)-BridgeWarp(wp.x-0.005))/0.01*vertexColor.a;
        wp.y+=displacement.x;wp.z+=displacement.y;
        normal=normalize(vec3(normal.x-normal.y*slope.x-normal.z*slope.y,normal.y,normal.z));
    }
    fragPos = wp.xyz;
    objectPos = surfaceDetail>3.5 && vertexTangent.w>0.5 ? vertexTangent.xyz : vertexPosition;
    fragNormal = normal;
    fragColor = vertexColor;
    fragTexCoord = vertexTexCoord;
    gl_Position = matProjection * matView * wp;
})";

const char* LIT_FS = R"(#version 330
in vec3 fragPos; in vec3 fragNormal; in vec4 fragColor; in vec2 fragTexCoord; in vec3 objectPos;
uniform sampler2D texture0; uniform vec4 colDiffuse;
uniform vec3 sunDir; uniform vec3 sunColor; uniform vec3 skyAmb; uniform vec3 groundAmb;
uniform vec3 viewPos; uniform vec3 fogColor; uniform float fogNear; uniform float fogFar;
uniform mat4 lightVP; uniform sampler2D shadowMap; uniform float shadowTexel;
uniform int numLights; uniform vec4 lightPos[16]; uniform vec4 lightCol[16];
uniform float emissive;
uniform float surfaceGloss;
uniform float surfaceWater;
uniform float enemyFill;
uniform float mineralGlow;
uniform float surfaceDetail; uniform float surfaceFur; uniform sampler2D texture2;
uniform float surfaceMetal; // opt-in hard-metal response; reset after the king armour pass
out vec4 finalColor;
float Shadow(vec3 n) {
    vec4 lp = lightVP * vec4(fragPos, 1.0);
    lp.xyz /= lp.w; lp.xyz = lp.xyz * 0.5 + 0.5;
    if (lp.x < 0.0 || lp.x > 1.0 || lp.y < 0.0 || lp.y > 1.0 || lp.z > 1.0) return 1.0;
    float bias = 0.0004 + 0.0012 * (1.0 - max(dot(n, -sunDir), 0.0));
    float s = 0.0;
    for (int x = -2; x <= 2; x++)
        for (int y = -2; y <= 2; y++)
            s += (lp.z - bias > texture(shadowMap, lp.xy + vec2(x, y) * shadowTexel).r) ? 0.0 : 1.0;
    return s / 25.0;
}
void main() {
    vec4 albedo = texture(texture0, fragTexCoord);
    vec3 materialPos=surfaceDetail>2.5?objectPos:fragPos;
    // Fine body scales and short fur keep their physical size on the new anatomy.
    if(surfaceDetail>5.5)materialPos*=4.0;
    else if(surfaceDetail>4.5)materialPos*=3.0;
    else if(surfaceDetail>3.5)materialPos*=8.0;
    vec3 blendWeights = pow(abs(normalize(fragNormal)), vec3(4.0));
    blendWeights /= max(blendWeights.x + blendWeights.y + blendWeights.z, 0.001);
    if (surfaceDetail > 1.5) {
        albedo = texture(texture0, materialPos.yz * 0.8) * blendWeights.x
               + texture(texture0, materialPos.xz * 0.8) * blendWeights.y
               + texture(texture0, materialPos.xy * 0.8) * blendWeights.z;
    }
    if (albedo.a < 0.35) discard;
    vec3 base = fragColor.rgb * colDiffuse.rgb * albedo.rgb;
    float dist = length(viewPos - fragPos);
    float fog = clamp((dist - fogNear) / (fogFar - fogNear), 0.0, 1.0);
    if (emissive > 0.0) {
        finalColor = vec4(mix(base * emissive, fogColor, fog * 0.6), colDiffuse.a);
        return;
    }
    vec3 n = normalize(fragNormal);
    float roughness = 1.0;
    if (surfaceDetail > 1.5) {
        vec4 x = texture(texture2, materialPos.yz * 0.8), y = texture(texture2, materialPos.xz * 0.8), z = texture(texture2, materialPos.xy * 0.8);
        vec2 nx = (x.xy * 2.0 - 1.0), ny = (y.xy * 2.0 - 1.0), nz = (z.xy * 2.0 - 1.0);
        vec3 grain = vec3(0, nx.x, nx.y) * blendWeights.x + vec3(ny.x, 0, ny.y) * blendWeights.y + vec3(nz.x, nz.y, 0) * blendWeights.z;
        n = normalize(n + grain * mix(0.65, 0.12, surfaceMetal));
        roughness = dot(vec3(x.a, y.a, z.a), blendWeights);
    } else if (surfaceDetail > 0.0) {
        vec4 detail = texture(texture2, fragTexCoord);
        vec3 p1 = dFdx(fragPos), p2 = dFdy(fragPos);
        vec2 uv1 = dFdx(fragTexCoord), uv2 = dFdy(fragTexCoord);
        vec3 p2p = cross(p2, n), p1p = cross(n, p1);
        vec3 t = p2p * uv1.x + p1p * uv2.x, b = p2p * uv1.y + p1p * uv2.y;
        float inv = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-8));
        n = normalize(mat3(t * inv, b * inv, n) * (detail.rgb * 2.0 - 1.0));
        roughness = detail.a;
    }
    // Negative detail selects clean polished blade facets, without disturbing armour roughness.
    if(surfaceDetail < -0.5) roughness = 0.24;
    float ndl = max(dot(n, -sunDir), 0.0);
    float sh = ndl > 0.0 ? Shadow(n) : 0.0;
    vec3 light = mix(groundAmb, skyAmb, n.y * 0.5 + 0.5) + sunColor * ndl * sh;
    for (int i = 0; i < numLights; i++) {
        vec3 d = lightPos[i].xyz - fragPos;
        float l = length(d);
        float att = clamp(1.0 - l / lightPos[i].w, 0.0, 1.0);
        light += lightCol[i].rgb * lightCol[i].a * att * att * (0.35 + 0.65 * max(dot(n, d / max(l, 0.001)), 0.0));
    }
    light += vec3(0.78, 0.85, 0.95) * enemyFill;
    if (surfaceFur > 0.0) light = max(light, vec3(0.34, 0.31, 0.26));
    vec3 v = normalize(viewPos - fragPos);
    float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0);
    vec3 col = base * light + rim * sunColor * 0.18 * (0.4 + 0.6 * sh);
    vec3 metalF0 = mix(clamp(base * 0.85 + vec3(0.10), vec3(0.12), vec3(0.88)), vec3(0.86, 0.57, 0.28), 0.45);
    if (surfaceMetal > 0.0) {
        // Conductors reflect the storm and adjacent light sources rather than returning chalky diffuse light.
        vec3 reflected = reflect(-v, n);
        float skyBand = smoothstep(-0.18, 0.62, reflected.y);
        vec3 environment = mix(groundAmb * 0.75 + vec3(0.02, 0.025, 0.035), skyAmb * 1.7, skyBand);
        float horizonStrip = exp(-pow((reflected.y - 0.16) / (0.08 + roughness * 0.08), 2.0));
        environment += sunColor * horizonStrip * (1.10 - roughness * 0.35);
        vec3 fresnel = metalF0 + (1.0 - metalF0) * pow(1.0 - max(dot(n, v), 0.0), 5.0);
        vec3 metal = base * light * 0.28 + environment * fresnel * (1.65 - roughness * 0.65);
        col = mix(col, metal, surfaceMetal);
    }
    if (surfaceGloss > 0.0) {
        float spec = pow(max(dot(n, normalize(v - sunDir)), 0.0), 44.0) * sh;
        vec3 sheen = sunColor * spec;
        for (int i = 0; i < numLights; ++i) {
            vec3 d = lightPos[i].xyz - fragPos;
            float len = length(d), att = clamp(1.0 - len / lightPos[i].w, 0.0, 1.0);
            vec3 h = normalize(v + d / max(len, 0.001));
            sheen += lightCol[i].rgb * lightCol[i].a * att * att * pow(max(dot(n, h), 0.0), 52.0);
        }
        col += sheen * mix(vec3(1.0), metalF0, surfaceMetal) * surfaceGloss * (1.0 - 0.75 * roughness) * 0.7;
    }
    if(surfaceWater>0.5) {
        float fresnel=pow(1.0-max(dot(n,v),0.0),5.0);
        vec3 reflected=reflect(-v,n);
        vec3 environment=mix(groundAmb,skyAmb,clamp(reflected.y*0.5+0.5,0.0,1.0));
        col=mix(col,environment*0.65+fogColor*0.12,0.20+fresnel*0.45);
    }
    if(mineralGlow>0.0) {
        // Milky quartz retains its lighting and hard facet reflections under its inner glow.
        vec3 reflected=reflect(-v,n);
        vec3 environment=mix(groundAmb,skyAmb,clamp(reflected.y*0.5+0.5,0.0,1.0));
        col+=base*mineralGlow+environment*(0.10+0.32*pow(1.0-max(dot(n,v),0.0),4.0));
    }
    col += base * surfaceFur * pow(1.0 - abs(dot(n, v)), 2.0) * 0.12;
    float low = clamp((1.5 - fragPos.y) / 8.0, 0.0, 1.0);       // depth darkening for pits / underground
    col *= 1.0 - low * 0.7;
    col = 1.0 - exp(-col * 1.4);                                 // filmic exposure curve
    col = mix(col, fogColor, fog);
    finalColor = vec4(col, colDiffuse.a);
})";

const char* DEPTH_VS = R"(#version 330
in vec3 vertexPosition; in vec4 vertexColor;
uniform mat4 matModel; uniform mat4 matView; uniform mat4 matProjection; uniform float uTime;

uniform float uBridgeOn; uniform vec2 uBridgeSpan;
uniform vec4 uBridgeLoads[8]; uniform float uBridgeClock; uniform float uBridgeSway;
vec2 BridgeWarp(float x) {
    if(x<=uBridgeSpan.x||x>=uBridgeSpan.y)return vec2(0);
    float u=(x-uBridgeSpan.x)/(uBridgeSpan.y-uBridgeSpan.x);
    float envelope=sin(3.141592654*u);envelope*=envelope;
    float load=0;
    for(int i=0;i<8;++i){float q=(x-uBridgeLoads[i].x)/max(0.001,uBridgeLoads[i].z);load+=uBridgeLoads[i].y*exp(-q*q);}
    return vec2(-envelope*clamp(0.028+load,0.005,0.135),envelope*(uBridgeSway+0.003*sin(uBridgeClock*1.1+u*6.283185308)));
}

void main() {
    vec4 wp = matModel * vec4(vertexPosition, 1.0);
    float sway = 1.0 - vertexColor.a;
    if (uBridgeOn<0.5 && sway > 0.0) wp.x += sin(uTime * 1.7 + wp.x * 0.45 + wp.z * 0.3) * 0.10 * sway;
    if(uBridgeOn>0.5){vec2 d=BridgeWarp(wp.x)*vertexColor.a;wp.y+=d.x;wp.z+=d.y;}
    gl_Position = matProjection * matView * wp;
})";

const char* DEPTH_FS = R"(#version 330
out vec4 finalColor;
void main() { finalColor = vec4(1.0); })";

// FXAA (after Timothy Lottes' FXAA, console-style): finds luma edges and blends along them, smoothing the jaggies
// and foliage edges the supersampling leaves behind.
const char* FXAA_FS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0; uniform vec2 texel;
out vec4 finalColor;
float L(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec2 uv = fragTexCoord;
    vec3 nw = texture(texture0, uv + vec2(-1.0, -1.0) * texel).rgb, ne = texture(texture0, uv + vec2(1.0, -1.0) * texel).rgb;
    vec3 sw = texture(texture0, uv + vec2(-1.0, 1.0) * texel).rgb, se = texture(texture0, uv + vec2(1.0, 1.0) * texel).rgb;
    vec3 m = texture(texture0, uv).rgb;
    float lnw = L(nw), lne = L(ne), lsw = L(sw), lse = L(se), lm = L(m);
    float lmin = min(lm, min(min(lnw, lne), min(lsw, lse))), lmax = max(lm, max(max(lnw, lne), max(lsw, lse)));
    if (lmax - lmin < max(0.0312, lmax * 0.125)) { finalColor = vec4(m, 1.0); return; }   // no edge: leave it sharp
    vec2 dir = vec2(-((lnw + lne) - (lsw + lse)), (lnw + lsw) - (lne + lse));
    float red = max((lnw + lne + lsw + lse) * 0.25 * (1.0 / 8.0), 1.0 / 128.0);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + red);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * texel;
    vec3 a = 0.5 * (texture(texture0, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(texture0, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(texture0, uv - dir * 0.5).rgb + texture(texture0, uv + dir * 0.5).rgb);
    float lb = L(b);
    finalColor = vec4((lb < lmin || lb > lmax) ? a : b, 1.0);
}
)";

const char* POST_FS = R"(
in vec2 fragTexCoord;
uniform sampler2D texture0; uniform sampler2D depthTex;
uniform vec2 texel; uniform float focus; uniform float nearP; uniform float farP; uniform float blurPx;
uniform vec2 sunUV; uniform vec3 rayCol; uniform float rayStrength;
// postSamples is a compile-time constant for each quality variant.
uniform int hazeN; uniform vec4 haze[6]; uniform float ptime;
uniform float frostAmt;
uniform mat4 VP; uniform mat4 invVP; uniform vec3 camPos; uniform vec3 sunL; uniform vec3 skyC; uniform int rtOn;
out vec4 finalColor;
vec3 WPos(vec2 t) { vec4 w = invVP * vec4(t * 2.0 - 1.0, texture(depthTex, t).r * 2.0 - 1.0, 1.0); return w.xyz / w.w; }
vec3 Proj(vec3 p) { vec4 c = VP * vec4(p, 1.0); return vec3(c.xy / c.w * 0.5 + 0.5, c.z / c.w * 0.5 + 0.5); }
float Lin(float d) { float z = d * 2.0 - 1.0; return 2.0 * nearP * farP / (farP + nearP - z * (farP - nearP)); }
float CoC(float z) { return max(smoothstep(focus + 3.0, focus + 40.0, z) * 0.85, (1.0 - smoothstep(focus - 6.5, focus - 2.0, z))); }
// box-filtered downscale of the supersampled scene: 4 bilinear taps across this screen pixel's footprint
vec3 Down(vec2 uv) {
    vec2 o = texel * 0.25;
    return 0.25 * (texture(texture0, uv + vec2(-o.x, -o.y)).rgb + texture(texture0, uv + vec2(o.x, -o.y)).rgb +
                   texture(texture0, uv + vec2(-o.x, o.y)).rgb + texture(texture0, uv + vec2(o.x, o.y)).rgb);
}
vec3 Bright(vec2 uv) {
    vec3 c = texture(texture0, uv).rgb;
    return c * smoothstep(0.86, 1.0, max(max(c.r, c.g), c.b));
}
void main() {
    vec2 uv = fragTexCoord;
    // heat haze: shimmering refraction around fire (explosions, firebolts, burning wolves)
    vec2 asp = vec2(texel.y / texel.x, 1.0), duv = vec2(0.0);
    for (int i = 0; i < 6; i++) {
        if (i >= hazeN) break;
        float r = length((uv - haze[i].xy) * asp) / haze[i].z;
        if (r < 1.0) {
            float k = (1.0 - r) * (1.0 - r) * haze[i].w;
            duv += vec2(sin(uv.y * 150.0 + ptime * 23.0 + float(i) * 1.7), cos(uv.x * 130.0 + ptime * 19.0)) * k * 0.0035;
        }
    }
    uv += duv;
    float z = Lin(texture(depthTex, uv).r);
    float coc = CoC(z);
    // depth of field: tilt-shift diorama look, foreground blur may spill over sharp background
    vec3 c = Down(uv), acc = c;
    float tw = 1.0;
    for (int i = 0; i < postSamples; i++) {
        float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) / float(postSamples));
        vec2 suv = uv + vec2(cos(a), sin(a)) * r * blurPx * texel;
        float sz = Lin(texture(depthTex, suv).r), sc = CoC(sz);
        float reach = sz < z ? sc : min(sc, coc);
        float w = smoothstep(r - 0.15, r, reach);
        acc += texture(texture0, suv).rgb * w; tw += w;
    }
    c = acc / tw;
    // ---- screen-space "ray traced" lighting: ambient occlusion, contact shadows, stream reflections
    float d0 = texture(depthTex, uv).r;
    if (rtOn == 1 && d0 < 0.99999) {
        vec3 P = WPos(uv);
        vec3 N = normalize(cross(dFdx(P), dFdy(P)));
        if (dot(N, camPos - P) < 0.0) N = -N;
        float rnd = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2832;
        vec3 T = normalize(cross(N, abs(N.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), B = cross(N, T);
        float occ = 0.0;
        for (int i = 0; i < 12; i++) {                       // hemisphere samples around the surface point
            float a = float(i) * 2.39996 + rnd, rr = 0.25 + 0.75 * fract(float(i) * 0.618);
            vec3 sdir = T * cos(a) * rr + B * sin(a) * rr + N * (0.2 + 0.8 * fract(float(i) * 0.37));
            vec3 q = Proj(P + sdir * 0.42 * (0.35 + 0.65 * float(i + 1) / 12.0));
            if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) continue;
            float sd = Lin(texture(depthTex, q.xy).r), qd = Lin(q.z);
            // Reject the receiver's own plane and convex surface. Only nearby geometry above it occludes.
            vec3 occluder = WPos(q.xy), delta = occluder - P;
            float separation = dot(delta, N), range = length(delta), gap = qd - sd;
            if (gap > 0.035 && gap < 0.65 && separation > 0.045 && range < 0.65)
                occ += smoothstep(0.045, 0.12, separation) * (1.0 - smoothstep(0.30, 0.65, range));
        }
        float ao = 1.0 - clamp(occ / 12.0, 0.0, 1.0) * 0.72;
        float sh = 1.0;
        float contact = 0.0;
        float facingLight = dot(N, sunL);
        if (facingLight > 0.05) {
            for (int i = 1; i <= 12; i++) {
                vec3 q = Proj(P + N * 0.045 + sunL * (0.035 * float(i) + 0.01 * rnd));
                if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) break;
                float sd = Lin(texture(depthTex, q.xy).r), qd = Lin(q.z);
                float separation = dot(WPos(q.xy) - P, N);
                if (sd < qd - 0.05 && sd > qd - 0.5 && separation > 0.08)
                    contact += smoothstep(0.08, 0.18, separation);
            }
            // Average contact coverage instead of switching an entire polygon to a fixed dark shade.
            sh = 1.0 - 0.28 * (contact / 12.0) * smoothstep(0.05, 0.25, facingLight);
        }
        float sharp = clamp(1.0 - coc * 2.5, 0.0, 1.0);    // only where the image is in focus (DOF-blurred pixels mix other depths)
        c *= mix(1.0, ao * sh, sharp);
        float alpha = texture(texture0, uv).a;               // the stream is the only surface drawn ~85% opaque
        if (alpha < 0.95 && alpha > 0.7 && P.z < -10.6 && P.z > -14.4) {
            vec3 V = normalize(P - camPos), R = reflect(V, vec3(0.0, 1.0, 0.0));
            vec2 ripple = vec2(sin(ptime * 1.7 + P.x * 7.0 + P.z * 3.0), cos(ptime * 1.3 + P.x * 5.0)) * 0.004;
            vec3 refl = mix(skyC, skyC * 0.75, clamp(R.y * 2.0, 0.0, 1.0));
            vec3 Q = P; float st = 0.2;
            for (int i = 0; i < 36; i++) {                   // screen-space ray march of the mirrored view ray
                Q += R * st; st *= 1.1;
                vec3 q = Proj(Q);
                if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) break;
                float sd = Lin(texture(depthTex, q.xy).r), qd = Lin(q.z);
                if (sd < qd && qd - sd < 1.0 + st * 2.0) { refl = texture(texture0, clamp(q.xy + ripple, 0.0, 1.0)).rgb; break; }
            }
            float fres = 0.3 + 0.55 * pow(1.0 - max(dot(-V, vec3(0.0, 1.0, 0.0)), 0.0), 3.0);
            c = mix(c, refl * vec3(0.82, 0.9, 0.95), fres);
        }
    }
    // bloom
    vec3 bloom = vec3(0.0); float bt = 0.0;
    for (int i = 0; i < postSamples; i++) {
        float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) * (48.0 / float(postSamples)));
        float w = 1.0 / (1.0 + r * 0.45);
        bloom += Bright(uv + vec2(cos(a), sin(a)) * r * texel * 4.5) * w; bt += w;
    }
    c += bloom / bt * 1.1;
    // god rays: march toward the sun through the sky mask (depth == far)
    if (rayStrength > 0.0) {
        vec2 st = (sunUV - uv) / 28.0, p = uv;
        float rays = 0.0, decay = 1.0;
        for (int i = 0; i < 28; i++) {
            p += st;
            rays += step(0.99999, texture(depthTex, clamp(p, 0.0, 1.0)).r) * decay;
            decay *= 0.95;
        }
        float sunDist = length((uv - sunUV) * vec2(texel.y / texel.x, 1.0));
        c += rayCol * (rays / 28.0) * rayStrength * (1.0 - smoothstep(0.0, 1.2, sunDist));
    }
    // grade + vignette
    float luma = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(luma), c, 1.15);
    c = (c - 0.5) * 1.07 + 0.5;
    c *= vec3(1.03, 1.0, 0.96);
    if (frostAmt > 0.0) {                                  // frost creeping in from the screen edges
        float fd = distance(uv, vec2(0.5));
        float fn = 0.5 + 0.5 * sin(uv.x * 95.0 + sin(uv.y * 63.0) * 3.0) * cos(uv.y * 87.0 - uv.x * 41.0);
        c = mix(c, vec3(0.84, 0.93, 1.0), frostAmt * smoothstep(0.36, 0.72, fd + fn * 0.09) * 0.8);
    }
    c *= 1.0 - smoothstep(0.42, 0.95, distance(uv, vec2(0.5))) * 0.6;
    finalColor = vec4(c, 1.0);
})";

} // namespace
