#pragma once
#include <string>

// Runtime variants of the existing mesh shaders. Keep the generated
// HLSL binaries and shared GLSL base intact for legacy and custom paths.
namespace nx::gpu::probeShaders
{
    inline std::string dualProbeHlsl(const char* meshSource)
    {
        std::string source=meshSource;
        const std::string fields="float4 probeCenter, probeHalf;";
        const auto declaration=source.find(fields);
        const auto helper=source.find("// One light, from a way:");
        const std::string oldCall="skyAt(probeWay(place, reflect(-toEye, normal)), rough)";
        if(declaration==std::string::npos||helper==std::string::npos||source.find(oldCall)==std::string::npos)return {};
        source.insert(helper,R"(
Texture2D secondProbeImage : register(t12);
float3 secondProbeWay(float3 place,float3 way)
{
    if(secondProbeHalf.w<0.5)return way;
    float3 local=place-secondProbeCenter.xyz;
    float3 halfSize=secondProbeHalf.xyz;
    if(any(abs(local)>halfSize))return way;
    float3 hit=float3(1e20,1e20,1e20);
    [unroll] for(int axis=0;axis<3;++axis)
if(abs(way[axis])>1e-6)
    hit[axis]=((way[axis]>0.0?halfSize[axis]:-halfSize[axis])-local[axis])/way[axis];
    float distanceToWall=min(hit.x,min(hit.y,hit.z));
    float3 projected=local+way*distanceToWall;
    return distanceToWall>=0.0&&distanceToWall<1e19&&dot(projected,projected)>1e-10?normalize(projected):way;
}
float probeInfluence(float3 place,float3 center,float radius)
{
    float linear=radius>0.0?saturate(1.0-length(place-center)/max(radius,1e-6)):0.0;
    return linear*linear;
}
float3 projectedEnvironment(float3 place,float3 way,float rough)
{
    float3 first=skyAt(probeWay(place,way),rough);
    if(secondProbeInfo.w<0.5)return first;
    float wa=probeInfluence(place,probeCenter.xyz,secondProbeInfo.y);
    float wb=probeInfluence(place,secondProbeCenter.xyz,secondProbeInfo.z);
    float sum=wa+wb;
    float fallback=saturate(secondProbeCenter.w);
    float weight=sum>0.0?lerp(fallback,wb/max(sum,1e-20),saturate(sum*1000.0)):fallback;
    if(weight<=0.0)return first;
    float3 second=secondProbeImage.SampleLevel(skySampler,skyPlace(secondProbeWay(place,way)),rough*secondProbeInfo.x).rgb;
    return lerp(first,second,weight);
}
)");
        source.insert(declaration+fields.size(),"\n    float4 secondProbeCenter, secondProbeHalf, secondProbeInfo;");
        source.replace(source.find(oldCall),oldCall.size(),"projectedEnvironment(place, reflect(-toEye, normal), rough)");
        return source;
    }

    inline bool dualProbeGlsl(const char* commonSource,const char* shadeSource,const char* finishSource,
        std::string& common,std::string& shading,bool effectSlot)
    {
        common=commonSource;
        const std::string fields="vec4 probeCenter, probeHalf;";
        const auto declaration=common.find(fields);
        shading=std::string(shadeSource)+finishSource;
        const std::string oldCall="skyAt(probeWay(place, reflect(-toEye, normal)), rough)";
        const auto helper=shading.find("// One light, from a way:");
        if(declaration==std::string::npos||helper==std::string::npos||shading.find(oldCall)==std::string::npos)return false;
        common.insert(declaration+fields.size(),"\n    vec4 secondProbeCenter, secondProbeHalf, secondProbeInfo;");
        shading.insert(helper,R"(
uniform sampler2D secondProbeImage;
vec3 secondProbeWay(vec3 place,vec3 way)
{
    if(secondProbeHalf.w<0.5)return way;
    vec3 local=place-secondProbeCenter.xyz;
    vec3 halfSize=secondProbeHalf.xyz;
    if(any(greaterThan(abs(local),halfSize)))return way;
    vec3 hit=vec3(1e20);
    for(int axis=0;axis<3;++axis)
if(abs(way[axis])>1e-6)
    hit[axis]=((way[axis]>0.0?halfSize[axis]:-halfSize[axis])-local[axis])/way[axis];
    float distanceToWall=min(hit.x,min(hit.y,hit.z));
    vec3 projected=local+way*distanceToWall;
    return distanceToWall>=0.0&&distanceToWall<1e19&&dot(projected,projected)>1e-10?normalize(projected):way;
}
float probeInfluence(vec3 place,vec3 center,float radius)
{
    float linear=radius>0.0?clamp(1.0-length(place-center)/max(radius,1e-6),0.0,1.0):0.0;
    return linear*linear;
}
vec3 projectedEnvironment(vec3 place,vec3 way,float rough)
{
    vec3 first=skyAt(probeWay(place,way),rough);
    if(secondProbeInfo.w<0.5)return first;
    float wa=probeInfluence(place,probeCenter.xyz,secondProbeInfo.y);
    float wb=probeInfluence(place,secondProbeCenter.xyz,secondProbeInfo.z);
    float sum=wa+wb;
    float fallback=clamp(secondProbeCenter.w,0.0,1.0);
    float weight=sum>0.0?mix(fallback,wb/max(sum,1e-20),clamp(sum*1000.0,0.0,1.0)):fallback;
    if(weight<=0.0)return first;
    vec3 second=textureLod(secondProbeImage,skyPlace(secondProbeWay(place,way)),rough*secondProbeInfo.x).rgb;
    return mix(first,second,weight);
}
)");
        shading.replace(shading.find(oldCall),oldCall.size(),"projectedEnvironment(place, reflect(-toEye, normal), rough)");
        // Vulkan and Metal map this name to their existing effect binding.
        if(effectSlot)
        {
            const std::string name="secondProbeImage";
            size_t at=0;
            while((at=shading.find(name,at))!=std::string::npos)
            {
                shading.replace(at,name.size(),"effectExtra1");
                at+=sizeof("effectExtra1")-1;
            }
        }
        return true;
    }

    inline bool patchLightmap(std::string& pixel)
    {
        const std::string oldCall="skyAt(probeWay(place,reflect(-toEye,normal)),rough)";
        const auto at=pixel.find(oldCall);
        if(at==std::string::npos)return false;
        pixel.replace(at,oldCall.size(),"projectedEnvironment(place,reflect(-toEye,normal),rough)");
        return true;
    }
}
