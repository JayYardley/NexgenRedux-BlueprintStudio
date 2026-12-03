#pragma once
#include "assets/model.h"
#include "base/json_tree.h"
#include "base/baked_indirect.h"
#include <math.h>

namespace nx
{
    // Bounded static-scene lighting recipe from the Studio compiler. No
    // asset dependency on the document compiler, and no target-side GPU rays.
    struct ModelBake
    {
        static constexpr u32 maxBoxes=8,maxLights=8,maxVertices=4096,maxIndices=24576;
        struct Box {Vec3 place,half;Quat inverse;};
        struct Light {Vec3 place,colour,forward;float radius,outer,inner;bool shadows;};
        float sun=1,ambient=1,shadow=.75f,reach=40;
        u32 boxCount=0,lightCount=0;
        Box boxes[maxBoxes];
        Light lights[maxLights];
        u32 patchCount=0;
        bakedIndirect::Patch patches[bakedIndirect::maxPatches];

        static float clamp(float v,float low,float high){return fminf(high,fmaxf(low,v));}
        bool read(JsonTree::Value value)
        {
            if(!value.isArray()||value.count()<7||(value[0u].number()!=1&&value[0u].number()!=2))return false;
            const bool indirect=value[0u].number()==2;patchCount=0;
            u32 cursor=1;
            const auto readNumber=[&](float& out,float low,float high)
            {
                const auto n=value[cursor++];if(!n.isNumber())return false;
                out=n.number();return out>=low&&out<=high;
            };
            const auto readVec=[&](Vec3& v,float low,float high)
            {return readNumber(v.x,low,high)&&readNumber(v.y,low,high)&&readNumber(v.z,low,high);};
            float boxesCount=0,lightsCount=0;
            if(!readNumber(sun,0,4)||!readNumber(ambient,0,4)||!readNumber(shadow,0,1)||!readNumber(reach,0,500)||
                !readNumber(boxesCount,0,static_cast<float>(maxBoxes))||!readNumber(lightsCount,0,static_cast<float>(maxLights))||
                floorf(boxesCount)!=boxesCount||floorf(lightsCount)!=lightsCount)return false;
            boxCount=static_cast<u32>(boxesCount);lightCount=static_cast<u32>(lightsCount);
            const u32 baseCount=7+boxCount*10+lightCount*13;
            if(indirect?value.count()<=baseCount:value.count()!=baseCount)return false;
            for(u32 i=0;i<boxCount;++i)
            {
                auto& b=boxes[i];
                if(!readVec(b.place,-2000000,2000000)||!readVec(b.half,.000001f,1000000)||
                    !readNumber(b.inverse.x,-1,1)||!readNumber(b.inverse.y,-1,1)||!readNumber(b.inverse.z,-1,1)||!readNumber(b.inverse.w,-1,1))return false;
                const float norm=b.inverse.x*b.inverse.x+b.inverse.y*b.inverse.y+b.inverse.z*b.inverse.z+b.inverse.w*b.inverse.w;
                if(norm<.99f||norm>1.01f)return false;
            }
            for(u32 i=0;i<lightCount;++i)
            {
                auto& a=lights[i];float cast=0;
                if(!readVec(a.place,-2000000,2000000)||!readVec(a.colour,0,16)||!readVec(a.forward,-1,1)||
                    !readNumber(a.radius,.000001f,1000)||!readNumber(a.outer,-2,1)||!readNumber(a.inner,-2,1)||
                    !readNumber(cast,0,1)||(cast!=0&&cast!=1)||a.inner<a.outer)return false;
                a.shadows=cast==1;
            }
            if(indirect)
            {
                float count=0;
                if(!readNumber(count,1,static_cast<float>(bakedIndirect::maxPatches))||floorf(count)!=count)return false;
                patchCount=static_cast<u32>(count);
                if(value.count()!=baseCount+1+patchCount*10)return false;
                for(u32 i=0;i<patchCount;++i)
                {
                    auto& patch=patches[i];
                    if(!readVec(patch.place,-2000000,2000000)||!readVec(patch.normal,-1,1)||!readVec(patch.colour,0,.5f)||!readNumber(patch.area,0,1e12f))return false;
                    const float norm=patch.normal.dot(patch.normal);if(norm<.99f||norm>1.01f)return false;
                }
            }
            return true;
        }
        bool blocked(Vec3 point,Vec3 direction,float limit)const
        {
            for(u32 i=0;i<boxCount;++i)
            {
                const auto& b=boxes[i];const auto local=b.inverse.rotate(point-b.place),ray=b.inverse.rotate(direction);
                const float p[]={local.x,local.y,local.z},d[]={ray.x,ray.y,ray.z},half[]={b.half.x,b.half.y,b.half.z};
                float enter=.001f,exit=limit;
                for(u32 k=0;k<3&&exit>=enter;++k)
                {
                    if(fabsf(d[k])<.000001f){if(fabsf(p[k])>half[k]){exit=-1;break;}}
                    else
                    {
                        const float a=(-half[k]-p[k])/d[k],z=(half[k]-p[k])/d[k];
                        enter=fmaxf(enter,fminf(a,z));exit=fminf(exit,fmaxf(a,z));
                    }
                }
                if(exit>=enter)return true;
            }
            return false;
        }
        Vec3 lightAt(Vec3 point,Vec3 normal)const
        {
            const Vec3 direction=Vec3(.4f,.8f,.45f).normalized();
            const float sky=clamp(normal.y*.5f+.5f,0,1);
            point=point+normal*.005f;
            const float direct=fmaxf(0,normal.dot(direction))*sun*(blocked(point,direction,reach)?1-shadow:1);
            Vec3 rgb=(Vec3(.38f,.44f,.55f)*sky+Vec3(.12f,.14f,.18f)*(1-sky))*ambient+Vec3(.9f,.86f,.78f)*direct;
            for(u32 i=0;i<lightCount;++i)
            {
                const auto& a=lights[i];const auto delta=a.place-point;const float distance=delta.length();
                if(distance<.001f||distance>=a.radius)continue;
                const Vec3 way=delta/distance;const float falloff=1-distance/a.radius;
                float power=fmaxf(0,normal.dot(way))*falloff*falloff;
                if(a.outer>-1.5f)power*=clamp((-way.dot(a.forward)-a.outer)/fmaxf(.0001f,a.inner-a.outer),0,1);
                if(power>0&&a.shadows&&blocked(point,way,distance-.005f))power=0;
                rgb=rgb+a.colour*power;
            }
            if(patchCount)rgb=rgb+bakedIndirect::sample(point,normal,patches,patchCount,[&](unsigned,Vec3 way,float distance){return !blocked(point,way,distance-.005f);});
            return {clamp(rgb.x,0,1),clamp(rgb.y,0,1),clamp(rgb.z,0,1)};
        }
        bool eligible(const ModelData& model)const
        {
            if(!model.gpuMesh||model.weights.count()||model.animations.count()||!model.parts.count()||
                !model.mesh.vertices.count()||model.mesh.vertices.count()>maxVertices||
                !model.mesh.indices.count()||model.mesh.indices.count()>maxIndices)return false;
            for(const auto& part:model.parts)
                if(part.see||part.indoors||part.twoSided||part.color.a<1||part.metal>.05f||part.rough<.5f||
                    part.glow>0||part.emissive.r>0||part.emissive.g>0||part.emissive.b>0||
                    part.normalMap>=0||part.materialMap>=0||part.emissiveMap>=0||part.occlusionMap>=0)return false;
            return true;
        }
        bool mesh(const MeshData& source,const Mat4& world,MeshData& out)const
        {
            if(!source.vertices.count()||source.vertices.count()>maxVertices||!source.indices.count()||source.indices.count()>maxIndices)return false;
            out.clear();
            if(!out.vertices.reserve(source.vertices.count())||!out.indices.reserve(source.indices.count()))return false;
            const Mat4 inverse=world.inverse();
            for(auto vertex:source.vertices)
            {
                // Inverse transpose handles nonuniform scaling without changing UVs.
                const Vec3 normal=Vec3(inverse.m[0]*vertex.nx+inverse.m[1]*vertex.ny+inverse.m[2]*vertex.nz,
                    inverse.m[4]*vertex.nx+inverse.m[5]*vertex.ny+inverse.m[6]*vertex.nz,
                    inverse.m[8]*vertex.nx+inverse.m[9]*vertex.ny+inverse.m[10]*vertex.nz).normalized();
                const Vec3 rgb=lightAt(world.transformPoint({vertex.x,vertex.y,vertex.z}),normal);
                vertex.r=static_cast<u8>(vertex.r*rgb.x+.5f);
                vertex.g=static_cast<u8>(vertex.g*rgb.y+.5f);
                vertex.b=static_cast<u8>(vertex.b*rgb.z+.5f);
                if(!out.vertices.push(vertex))return false;
            }
            for(u16 index:source.indices)if(index>=source.vertices.count()||!out.indices.push(index))return false;
            return true;
        }
    };
}
