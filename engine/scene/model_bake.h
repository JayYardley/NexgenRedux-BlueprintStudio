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
        // An independent triangle chart for every index triplet, including LODs.
        // The atlas mesh can use the ordinary base texture slot for untextured
        // diffuse models. The original asset and its material UVs remain intact.
        // On UV2-capable backends keep material UVs and emit a separate stream.
        static constexpr u32 atlasTile=8,maxAtlasTriangles=1024;
        bool atlasEligible(const ModelData& model,bool separateUv=false)const
        {
            if(!eligible(model)||model.mesh.indices.count()%3||model.mesh.indices.count()/3>maxAtlasTriangles)return false;
            if(!separateUv)for(const auto& part:model.parts)if(part.texture>=0)return false;
            return true;
        }

        bool atlas(const MeshData& source,const Mat4& world,MeshData& out,
            GrowArray<u8,MemTag::General>& pixels,u32& side,GrowArray<gpu::LightmapUv,MemTag::General>* uv2=nullptr)const
        {
            side=0;out.clear();pixels.clear();if(uv2)uv2->clear();
            const u32 count=source.indices.count();
            if(!count||count%3||count/3>maxAtlasTriangles||!source.vertices.count()||
                source.vertices.count()>maxVertices)return false;
            for(u16 index:source.indices)if(index>=source.vertices.count())return false;
            const u32 triangles=count/3;
            u32 tiles=1;
            while(tiles*tiles<triangles)tiles*=2;
            const u32 size=tiles*atlasTile,bytes=size*size*4;
            if(!out.vertices.reserve(count)||!out.indices.reserve(count)||!pixels.reserve(bytes)||(uv2&&!uv2->reserve(count)))return false;
            pixels.resize(bytes);
            for(u32 i=0;i<bytes;++i)pixels[i]=0;
            const Mat4 inverse=world.inverse();
            constexpr float span=static_cast<float>(atlasTile-3);
            for(u32 tri=0;tri<triangles;++tri)
            {
                const u32 ox=(tri%tiles)*atlasTile,oy=(tri/tiles)*atlasTile;
                Vec3 position[3],normal[3];
                for(u32 corner=0;corner<3;++corner)
                {
                    const u32 index=tri*3+corner;
                    auto v=source.vertices[source.indices[index]];
                    position[corner]=world.transformPoint({v.x,v.y,v.z});
                    normal[corner]=Vec3(inverse.m[0]*v.nx+inverse.m[1]*v.ny+inverse.m[2]*v.nz,
                        inverse.m[4]*v.nx+inverse.m[5]*v.ny+inverse.m[6]*v.nz,
                        inverse.m[8]*v.nx+inverse.m[9]*v.ny+inverse.m[10]*v.nz);
                    // Keep every part and LOD index range unchanged.
                    const gpu::LightmapUv uv{(static_cast<float>(ox)+1.5f+(corner==1?span:0))/size,
                        (static_cast<float>(oy)+1.5f+(corner==2?span:0))/size};
                    if(uv2){if(!uv2->push(uv))return false;}
                    else {v.u=uv.u;v.v=uv.v;}
                    if(!out.vertices.push(v)||!out.indices.push(static_cast<u16>(index)))return false;
                }
                const Vec3 geometric=(position[1]-position[0]).cross(position[2]-position[0]);
                for(u32 y=0;y<atlasTile;++y)for(u32 x=0;x<atlasTile;++x)
                {
                    // Fill the whole chart, including its one-texel gutter,
                    // by projecting outside samples to the nearest chart edge.
                    float b=clamp((static_cast<float>(x)-1)/span,0,1);
                    float c=clamp((static_cast<float>(y)-1)/span,0,1);
                    if(b+c>1){const float excess=(b+c-1)*.5f;b-=excess;c-=excess;}
                    const float a=1-b-c;
                    const Vec3 place=position[0]*a+position[1]*b+position[2]*c;
                    Vec3 n=normal[0]*a+normal[1]*b+normal[2]*c;
                    if(n.dot(n)<1e-10f)n=geometric;
                    if(n.dot(n)<1e-10f)n={0,1,0};
                    const Vec3 rgb=lightAt(place,n.normalized());
                    const u32 at=((oy+y)*size+ox+x)*4;
                    pixels[at]=static_cast<u8>(rgb.x*255+.5f);
                    pixels[at+1]=static_cast<u8>(rgb.y*255+.5f);
                    pixels[at+2]=static_cast<u8>(rgb.z*255+.5f);
                    pixels[at+3]=255;
                }
            }
            side=size;return true;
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
