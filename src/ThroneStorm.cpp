#include "R3DInternal.h"

namespace {
constexpr const char* StormFragment=R"(#version 330
uniform vec2 resolution;
uniform float clock;
uniform float flash;
uniform float parallax;
out vec4 finalColor;
float hash(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float noise(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+vec2(1)),f.x),f.y);}
float fbm(vec2 p){float v=0.,a=.5;for(int i=0;i<5;i++){v+=a*noise(p);p=mat2(1.6,1.2,-1.2,1.6)*p;a*=.5;}return v;}
void main(){
    vec2 uv=gl_FragCoord.xy/resolution;
    vec2 p=vec2(uv.x*resolution.x/resolution.y,uv.y)*3.2;
    p.x+=clock*.10+parallax;
    p.y+=.12*sin(clock*.19+p.x*.7);
    vec2 curl=vec2(fbm(p+vec2(clock*.07,clock*.035)),fbm(p+vec2(4.7,-clock*.065)));
    float clouds=fbm(p+curl*2.7);
    float wisps=fbm(p*2.4+curl*3.3+vec2(-clock*.17,clock*.045));
    vec3 horizon=mix(vec3(.20,.28,.39),vec3(.035,.065,.115),smoothstep(.0,.95,uv.y));
    float density=smoothstep(.28,.73,clouds);
    vec3 mass=mix(vec3(.18,.24,.33),vec3(.027,.045,.08),density);
    float silver=pow(clamp(1.-abs(clouds-.48)*7.,0.,1.),3.)*(.3+.7*wisps);
    vec3 col=mix(horizon,mass,.82)+vec3(.15,.21,.30)*silver;
    // Light buried inside the clouds gives a blue-white rim instead of a flat grey flash.
    float halo=exp(-length((uv-vec2(.67,.74))*vec2(2.3,1.8))*5.);
    col+=vec3(.23,.34,.51)*halo*(.45+.55*wisps);
    // Slow light pockets travel behind the cloud banks; density masks their edges.
    vec2 lamp=vec2(.5+.29*sin(clock*.13),.66+.15*cos(clock*.17));
    float lantern=exp(-dot((uv-lamp)*vec2(3.4,4.5),(uv-lamp)*vec2(3.4,4.5)));
    float ripple=.5+.5*sin(clock*.65+clouds*7.+uv.x*3.);
    col+=vec3(.07,.15,.25)*lantern*(.4+.6*ripple)*(1.-density*.65);
    float back=exp(-dot((uv-vec2(.25+.15*cos(clock*.11),.82))*vec2(4.,5.),(uv-vec2(.25+.15*cos(clock*.11),.82))*vec2(4.,5.)));
    col+=vec3(.055,.095,.17)*back*(.5+.5*sin(clock*.83+wisps*4.));
    col+=flash*vec3(.35,.48,.68)*(halo+.17)*(1.-density*.5);
    float y=uv.y;
    float bolt=.68+.024*sin(y*67.)+.011*sin(y*163.)+.014*sin(y*29.+2.);
    float core=exp(-abs(uv.x-bolt)*1000.);
    float glow=exp(-abs(uv.x-bolt)*85.);
    float branch=.68-(.73-y)*.36+.011*sin(y*145.);
    float fork=exp(-abs(uv.x-branch)*850.)*step(y,.73)*step(.43,y);
    float visible=step(.35,y)*step(y,.96)*flash;
    col+=(vec3(.72,.85,1.)*glow*1.4+vec3(.9,.96,1.)*(core*3.+fork*1.7))*visible;
    finalColor=vec4(col,1.);
})";
}

void Renderer::BuildThroneStorm(){throneSky=LoadShaderFromMemory(nullptr,StormFragment);BuildThroneSeal();BuildThroneMasonry();}
void Renderer::DrawThroneSky(const Game& g) {
    Vector2 resolution{float(sceneW),float(sceneH)};
    float clock=g.time,flash=std::clamp(g.flashT/.45f,0.f,1.f),parallax=g.cam.x*.00012f;
    SetShaderValue(throneSky,GetShaderLocation(throneSky,"resolution"),&resolution,SHADER_UNIFORM_VEC2);
    SetShaderValue(throneSky,GetShaderLocation(throneSky,"clock"),&clock,SHADER_UNIFORM_FLOAT);
    SetShaderValue(throneSky,GetShaderLocation(throneSky,"flash"),&flash,SHADER_UNIFORM_FLOAT);
    SetShaderValue(throneSky,GetShaderLocation(throneSky,"parallax"),&parallax,SHADER_UNIFORM_FLOAT);
    BeginShaderMode(throneSky);DrawRectangle(0,0,sceneW,sceneH,WHITE);EndShaderMode();sunScreen={.68f,.74f};
}
