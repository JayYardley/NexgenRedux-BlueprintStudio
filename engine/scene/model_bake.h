#pragma once
#include "assets/model.h"
#include "base/json_tree.h"
#include "base/baked_indirect.h"
#include "base/baked_shadow.h"
#include <math.h>
#include <string.h>

namespace nx
{
    // World-space triangle acceleration structure used only while baking.
    // Build from the highest LOD, never from overlapping simplified LODs.
    struct MeshBakeOcclusion
    {
        static constexpr u32 maxTriangles=1024;
        struct Triangle {Vec3 a,b,c,low,high,middle;u32 source;};
        struct Node {Vec3 low,high;u32 first,count,left,right;};
        GrowArray<Triangle,MemTag::General> triangles;
        GrowArray<Node,MemTag::General> nodes;
        static Vec3 low(Vec3 a,Vec3 b){return {fminf(a.x,b.x),fminf(a.y,b.y),fminf(a.z,b.z)};}
        static Vec3 high(Vec3 a,Vec3 b){return {fmaxf(a.x,b.x),fmaxf(a.y,b.y),fmaxf(a.z,b.z)};}
        static float axis(Vec3 v,u32 a){return a==0?v.x:a==1?v.y:v.z;}
        u32 buildNode(u32 first,u32 count)
        {
            Node n{};n.first=first;n.count=count;n.low=triangles[first].low;n.high=triangles[first].high;
            Vec3 lo=triangles[first].middle,hi=lo;
            for(u32 i=first+1;i<first+count;++i)
            {
                n.low=low(n.low,triangles[i].low);n.high=high(n.high,triangles[i].high);
                lo=low(lo,triangles[i].middle);hi=high(hi,triangles[i].middle);
            }
            const u32 at=nodes.count();nodes.push(n); // reserved at build
            if(count<=4)return at;
            const Vec3 size=hi-lo;
            const u32 dim=size.x>=size.y&&size.x>=size.z?0u:size.y>=size.z?1u:2u;
            const float split=(axis(lo,dim)+axis(hi,dim))*.5f;
            u32 mid=first;
            for(u32 i=first;i<first+count;++i)if(axis(triangles[i].middle,dim)<split)
            {const Triangle tmp=triangles[mid];triangles[mid++]=triangles[i];triangles[i]=tmp;}
            // Enforce balanced depth even for a pathological centroid distribution.
            if(mid-first<count/4||first+count-mid<count/4)mid=first+count/2;
            const u32 left=buildNode(first,mid-first),right=buildNode(mid,first+count-mid);
            nodes[at].count=0;nodes[at].left=left;nodes[at].right=right;return at;
        }
        bool build(const MeshData& mesh,const ModelPart* parts,u32 partCount,const Mat4& world)
        {
            triangles.clear();nodes.clear();
            if(!parts||!partCount||!triangles.reserve(maxTriangles)||!nodes.reserve(maxTriangles*2))return false;
            for(u32 p=0;p<partCount;++p)
            {
                const u32 first=parts[p].first[0],count=parts[p].count[0];
                if(first%3||count%3||first>mesh.indices.count()||count>mesh.indices.count()-first)return false;
                for(u32 i=first;i<first+count;i+=3)
                {
                    Vec3 v[3];
                    for(u32 k=0;k<3;++k)
                    {
                        const u32 index=mesh.indices[i+k];if(index>=mesh.vertices.count())return false;
                        const auto& src=mesh.vertices[index];v[k]=world.transformPoint({src.x,src.y,src.z});
                    }
                    const Vec3 cross=(v[1]-v[0]).cross(v[2]-v[0]);
                    if(cross.dot(cross)<1e-12f)continue;
                    if(triangles.count()==maxTriangles)return false;
                    const Triangle t{v[0],v[1],v[2],low(low(v[0],v[1]),v[2]),high(high(v[0],v[1]),v[2]),(v[0]+v[1]+v[2])/3.f,i/3};
                    if(!triangles.push(t))return false;
                }
            }
            if(!triangles.count())return false;
            buildNode(0,triangles.count());return true;
        }
        static bool bounds(const Node& n,Vec3 p,Vec3 d,float limit)
        {
            float enter=.001f,exit=limit;
            for(u32 k=0;k<3;++k)
            {
                const float v=axis(p,k),way=axis(d,k),lo=axis(n.low,k),hi=axis(n.high,k);
                if(fabsf(way)<1e-7f){if(v<lo||v>hi)return false;}
                else
                {
                    const float a=(lo-v)/way,b=(hi-v)/way;
                    enter=fmaxf(enter,fminf(a,b));exit=fminf(exit,fmaxf(a,b));
                    if(exit<enter)return false;
                }
            }
            return exit>=enter;
        }
        static bool hit(const Triangle& t,Vec3 p,Vec3 d,float limit)
        {
            const Vec3 e=t.b-t.a,f=t.c-t.a,h=d.cross(f);
            const float det=e.dot(h);if(fabsf(det)<1e-8f)return false;
            const Vec3 s=p-t.a;const float u=s.dot(h)/det;
            if(u<0||u>1)return false;
            const Vec3 q=s.cross(e);const float v=d.dot(q)/det;
            if(v<0||u+v>1)return false;
            const float distance=f.dot(q)/det;return distance>.001f&&distance<limit;
        }
        bool blocked(Vec3 p,Vec3 d,float limit,u32 skip)const
        {
            if(!nodes.count()||limit<=.001f)return false;
            u32 stack[32]={0},count=1;
            while(count)
            {
                const auto& n=nodes[stack[--count]];
                if(!bounds(n,p,d,limit))continue;
                if(n.count)
                {
                    for(u32 i=n.first;i<n.first+n.count;++i)
                        if(triangles[i].source!=skip&&hit(triangles[i],p,d,limit))return true;
                }
                else {stack[count++]=n.left;stack[count++]=n.right;}
            }
            return false;
        }
    };

    struct MeshBakeNeighbours
    {
        static constexpr u32 maxMeshes=4;
        const MeshBakeOcclusion* meshes[maxMeshes]={};
        u32 count=0;
        bool blocked(Vec3 p,Vec3 d,float limit)const
        {
            for(u32 i=0;i<count&&i<maxMeshes;++i)if(meshes[i]&&meshes[i]->blocked(p,d,limit,~0u))return true;
            return false;
        }
    };

    // Bounded static-scene lighting recipe from the Studio compiler. No
    // asset dependency on the document compiler, and no target-side GPU rays.
    struct ModelBake
    {
        static constexpr u32 maxBoxes=8,maxLights=8,maxVertices=4096,maxIndices=24576;
        struct Box {Vec3 place,half;Quat inverse;};
        struct Light {Vec3 place,colour,forward;float radius,outer,inner;bool shadows;float sourceRadius=0;};
        float sun=1,ambient=1,shadow=.75f,reach=40;
        u32 quality=1; // Fast, Balanced, High, Ultra
        float sunRadius=0; // baked angular radius in degrees
        char cachePath[192]={};
        u32 boxCount=0,lightCount=0;
        Box boxes[maxBoxes];
        Light lights[maxLights];
        u32 patchCount=0;
        bakedIndirect::Patch patches[bakedIndirect::maxPatches];
        // Zero denotes an external patch; otherwise highest-LOD triangle+1.
        u32 selfPatchSource[bakedIndirect::maxPatches]={};

        static float clamp(float v,float low,float high){return fminf(high,fmaxf(low,v));}
        bool read(JsonTree::Value value)
        {
            if(!value.isArray()||value.count()<7)return false;
            const float version=value[0u].number();
            if(version!=1&&version!=2&&version!=3&&version!=4&&version!=5&&version!=6&&version!=7&&version!=8&&version!=9)return false;
            const bool hasSelf=version==9;
            const bool indirect=version==2||version==4||version==6||version==8||hasSelf,hasQuality=version>=3,hasSunRadius=version>=5,hasLocalRadius=version>=7;
            patchCount=0;quality=1;sunRadius=0;
            for(auto& tag:selfPatchSource)tag=0;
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
            const u32 baseCount=7+boxCount*10+lightCount*(hasLocalRadius?14u:13u)+(hasQuality?1u:0u)+(hasSunRadius?1u:0u);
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
                a.shadows=cast==1;a.sourceRadius=0;
                if(hasLocalRadius&&!readNumber(a.sourceRadius,0,100))return false;
            }
            if(indirect)
            {
                float count=0;
                if(!readNumber(count,1,static_cast<float>(bakedIndirect::maxPatches))||floorf(count)!=count)return false;
                patchCount=static_cast<u32>(count);
                if(value.count()!=baseCount+1+patchCount*(hasSelf?11u:10u))return false;
                for(u32 i=0;i<patchCount;++i)
                {
                    auto& patch=patches[i];
                    if(!readVec(patch.place,-2000000,2000000)||!readVec(patch.normal,-1,1)||!readVec(patch.colour,0,.5f)||!readNumber(patch.area,0,1e12f))return false;
                    const float norm=patch.normal.dot(patch.normal);if(norm<.99f||norm>1.01f)return false;
                    if(hasSelf)
                    {
                        float tag=0;
                        if(!readNumber(tag,0,static_cast<float>(maxIndices/3))||floorf(tag)!=tag)return false;
                        selfPatchSource[i]=static_cast<u32>(tag);
                    }
                }
            }
            if(hasQuality)
            {
                float selected=0;
                if(!readNumber(selected,0,3)||floorf(selected)!=selected)return false;
                quality=static_cast<u32>(selected);
            }
            if(hasSunRadius&&!readNumber(sunRadius,0,10))return false;
            return cursor==value.count();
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
        Vec3 lightAt(Vec3 point,Vec3 normal,const MeshBakeOcclusion* mesh=nullptr,u32 skip=~0u,const MeshBakeNeighbours* neighbours=nullptr,float* sunStrength=nullptr,Vec3* gradient=nullptr,bool softShadows=true,const bakedIndirect::ExpandedPatches* expanded=nullptr)const
        {
            const Vec3 direction=Vec3(.4f,.8f,.45f).normalized();
            const float sky=clamp(normal.y*.5f+.5f,0,1);
            point=point+normal*.005f;
            const auto hidden=[&](Vec3 way,float distance){return blocked(point,way,distance)||(mesh&&mesh->blocked(point,way,distance,skip))||(neighbours&&neighbours->blocked(point,way,distance));};
            const float facing=fmaxf(0,normal.dot(direction));
            const float visibility=facing>0&&sun>0&&shadow>0?
                bakedShadow::visibility(direction,softShadows?sunRadius:0.f,quality,reach,hidden):1.f;
            const float strength=facing>0?sun*(1-shadow*(1-visibility)):0;
            const float direct=facing*strength;
            if(sunStrength)*sunStrength=strength;
            Vec3 rgb=(Vec3(.38f,.44f,.55f)*sky+Vec3(.12f,.14f,.18f)*(1-sky))*ambient+Vec3(.9f,.86f,.78f)*direct;
            if(gradient)
            {
                gradient[0]=direction*(.9f*strength)+Vec3(0,.13f*ambient,0);
                gradient[1]=direction*(.86f*strength)+Vec3(0,.15f*ambient,0);
                gradient[2]=direction*(.78f*strength)+Vec3(0,.185f*ambient,0);
            }
            for(u32 i=0;i<lightCount;++i)
            {
                const auto& a=lights[i];const auto delta=a.place-point;const float distance=delta.length();
                if(distance<.001f||distance>=a.radius)continue;
                const Vec3 way=delta/distance;const float falloff=1-distance/a.radius;
                const float cosine=fmaxf(0,normal.dot(way));
                float coefficient=falloff*falloff;
                if(a.outer>-1.5f)coefficient*=clamp((-way.dot(a.forward)-a.outer)/fmaxf(.0001f,a.inner-a.outer),0,1);
                if(cosine<=0)coefficient=0;
                else if(coefficient>0&&a.shadows)coefficient*=bakedShadow::localVisibility(way,distance,softShadows?a.sourceRadius:0.f,quality,hidden);
                rgb=rgb+a.colour*(cosine*coefficient);
                if(gradient)
                {
                    gradient[0]=gradient[0]+way*(a.colour.x*coefficient);
                    gradient[1]=gradient[1]+way*(a.colour.y*coefficient);
                    gradient[2]=gradient[2]+way*(a.colour.z*coefficient);
                }
            }
            if(patchCount)rgb=rgb+bakedIndirect::sample(point,normal,expanded?expanded->patches:patches,expanded?expanded->count:patchCount,
                [&](unsigned patchIndex,Vec3 way,float distance)
                {
                    const u32 tag=expanded?expanded->selfSource[patchIndex]:selfPatchSource[patchIndex];
                    // Never apply internal patches on a vertex/no-tree
                    // fallback or back onto their originating triangle.
                    return (!tag||(mesh&&mesh->nodes.count()&&skip!=~0u&&tag-1!=skip))&&
                        !hidden(way,distance-.005f);
                },gradient);
            return {clamp(rgb.x,0,1),clamp(rgb.y,0,1),clamp(rgb.z,0,1)};
        }
        // Alpha 255 means no directional correction, including old RGB-only
        // atlases. Store the visible sun coefficient in the remaining range.
        static u8 encodeSunStrength(float strength)
        {return static_cast<u8>(255-static_cast<u32>(clamp(strength,0,4)*63.75f+.5f));}
        // Signed first-order RGB irradiance gradients, world-space axes.
        // Constant linear encoding allows bilinear filtering without a
        // direction/scale interpolation mismatch. Extreme values saturate.
        static u8 encodeGradient(float value)
        {return static_cast<u8>(128+static_cast<int>(roundf(clamp(value,-4,4)*31.75f)));}
        static bool directionalAtlas(const ModelData* model)
        {
            if(model)for(const auto& part:model->parts)if(part.normalMap>=0)return true;
            return false;
        }
        static bool diffusePart(const ModelPart& part)
        {
            return part.metal<=.05f&&part.rough>=.5f&&part.emissive.r<=0&&part.emissive.g<=0&&part.emissive.b<=0&&
                part.normalMap<0&&part.materialMap<0&&part.emissiveMap<0&&part.occlusionMap<0;
        }
        bool staticEligible(const ModelData& model,bool requireGpu=true)const
        {
            if((requireGpu&&!model.gpuMesh)||model.weights.count()||model.animations.count()||!model.parts.count()||
                !model.mesh.vertices.count()||model.mesh.vertices.count()>maxVertices||
                !model.mesh.indices.count()||model.mesh.indices.count()>maxIndices)return false;
            for(const auto& part:model.parts)
                if(part.see||part.indoors||part.twoSided||part.color.a<1||part.glow>0)return false;
            return true;
        }
        bool eligible(const ModelData& model,bool requireGpu=true)const
        {
            if(!staticEligible(model,requireGpu))return false;
            for(const auto& part:model.parts)if(!diffusePart(part))return false;
            return true;
        }
        // Authoring-only receiver probes: retain one representative face
        // in each of six dominant-normal directions and four tangential
        // spatial quadrants. This spreads probes over large surfaces without
        // allowing a heavily tessellated region to consume all the slots.
        static constexpr u32 maxReceiverProbes=24;
        static u32 receiverProbes(const ModelData& model,const Mat4& world,bakedIndirect::ReceiverProbe* out,u32 capacity)
        {
            if(!out||!capacity||!ModelBake{}.staticEligible(model,false))return 0;
            const Mat4 inverse=world.inverse();
            const Vec3 center=world.transformPoint((model.low+model.high)*.5f);
            bakedIndirect::ReceiverProbe buckets[maxReceiverProbes]={};
            float areas[maxReceiverProbes]={};
            const auto& mesh=model.mesh;
            for(const auto& part:model.parts)
            {
                const u32 first=part.first[0],count=part.count[0];
                if(first%3||count%3||first>mesh.indices.count()||count>mesh.indices.count()-first)return 0;
                for(u32 index=first;index<first+count;index+=3)
                {
                    Vec3 p[3],normal{};
                    for(u32 k=0;k<3;++k)
                    {
                        if(mesh.indices[index+k]>=mesh.vertices.count())return 0;
                        const auto& v=mesh.vertices[mesh.indices[index+k]];
                        p[k]=world.transformPoint({v.x,v.y,v.z});
                        normal=normal+Vec3(inverse.m[0]*v.nx+inverse.m[1]*v.ny+inverse.m[2]*v.nz,
                            inverse.m[4]*v.nx+inverse.m[5]*v.ny+inverse.m[6]*v.nz,
                            inverse.m[8]*v.nx+inverse.m[9]*v.ny+inverse.m[10]*v.nz);
                    }
                    const Vec3 face=(p[1]-p[0]).cross(p[2]-p[0]);
                    const float area=face.length()*.5f;
                    if(!(area>1e-6f&&area<=1e12f))continue;
                    const float length=normal.length();
                    if(length>1e-6f&&length<1e12f)normal=normal/length;
                    else normal=face/(2.f*area);
                    const Vec3 point=(p[0]+p[1]+p[2])/3.f;
                    const float n[3]={normal.x,normal.y,normal.z};
                    const Vec3 offset=point-center;
                    const float d[3]={offset.x,offset.y,offset.z};
                    const u32 axis=fabsf(n[0])>=fabsf(n[1])&&fabsf(n[0])>=fabsf(n[2])?0u:
                        fabsf(n[1])>=fabsf(n[2])?1u:2u;
                    const u32 direction=axis*2u+(n[axis]<0?1u:0u);
                    const u32 quadrant=(d[(axis+1u)%3u]<0?1u:0u)+(d[(axis+2u)%3u]<0?2u:0u);
                    const u32 slot=direction*4u+quadrant;
                    if(area>areas[slot])
                    {
                        areas[slot]=area;buckets[slot]={point+normal*.005f,normal,index/3};
                    }
                }
            }
            // Round robin across directions for callers requesting fewer
            // probes. Equal-area ties retain stable source triangle order.
            u32 used=0;
            for(u32 quadrant=0;quadrant<4&&used<capacity;++quadrant)
                for(u32 direction=0;direction<6&&used<capacity;++direction)
                {
                    const u32 slot=direction*4u+quadrant;
                    if(areas[slot]>0)out[used++]=buckets[slot];
                }
            return used;
        }
        // Select actual world-space face centroids and areas, not a bounding
        // box approximation. Shortlist by area and material energy potential,
        // in stable source order on ties. Output colour is diffuse albedo.
        // Sample CPU-side RGBA images at bounded interior barycentric
        // points, refining by texel footprint. Repeat UVs; no GPU readback.
        // glTF base colour and emissive image channels are sRGB; factors
        // are already linear. Decode before averaging, never decode alpha
        // or the scalar material-map channels.
        static float emitterLinear(u8 channel)
        {
            const float s=static_cast<float>(channel)/255.f;
            return s<=.04045f?s/12.92f:powf((s+.055f)/1.055f,2.4f);
        }
        static constexpr float emitterWeights[4][3]={{1.f/3,1.f/3,1.f/3},{.6f,.2f,.2f},{.2f,.6f,.2f},{.2f,.2f,.6f}};
        // Large UV footprints need more than four probes. Keep the old
        // small-footprint path; refine larger triangles into equal-area
        // microtriangles (16 or 64 samples), regardless of texture size.
        static u32 emitterGrid(const ModelData& model,const Vec2 (&uv)[3],int base,int material,int emissive)
        {
            float span=0;
            for(int index:{base,material,emissive})
            {
                if(index<0||static_cast<u32>(index)>=model.textures.count())continue;
                const auto& t=model.textures[static_cast<u32>(index)];
                if(!t.pixels||!t.width||!t.height||t.width>16384||t.height>16384)continue;
                for(u32 i=0;i<3;++i)for(u32 j=i+1;j<3;++j)
                {
                    if(t.width>1)span=fmaxf(span,fabsf(uv[i].x-uv[j].x)*static_cast<float>(t.width));
                    if(t.height>1)span=fmaxf(span,fabsf(uv[i].y-uv[j].y)*static_cast<float>(t.height));
                }
            }
            return span>8.f?8u:(span>2.f?4u:0u);
        }
        template<class Sample>
        static bool emitterSamples(const Vec2 (&uv)[3],u32 grid,Sample sample)
        {
            if(grid!=4&&grid!=8)
            {
                for(const auto& w:emitterWeights)
                    if(!sample(uv[0]*w[0]+uv[1]*w[1]+uv[2]*w[2],.25f))return false;
                return true;
            }
            const float step=1.f/static_cast<float>(grid),weight=step*step;
            const Vec2 u=uv[1]-uv[0],v=uv[2]-uv[0];
            for(u32 i=0;i<grid;++i)for(u32 j=0;j<grid-i;++j)
            {
                const float x=static_cast<float>(i),y=static_cast<float>(j);
                if(!sample(uv[0]+u*((x+1.f/3.f)*step)+v*((y+1.f/3.f)*step),weight))return false;
                if(i+j+1<grid&&
                    !sample(uv[0]+u*((x+2.f/3.f)*step)+v*((y+2.f/3.f)*step),weight))return false;
            }
            return true;
        }
        static bool emitterTexel(const ModelData& model,int index,Vec2 p,const u8*& pixel)
        {
            pixel=nullptr;
            if(index<0)return true;
            if(static_cast<u32>(index)>=model.textures.count())return false;
            const auto& texture=model.textures[static_cast<u32>(index)];
            if(!texture.pixels||!texture.width||!texture.height||texture.width>16384||texture.height>16384)return false;
            if(!(fabsf(p.x)<1e6f&&fabsf(p.y)<1e6f))return false;
            const u32 x=static_cast<u32>((p.x-floorf(p.x))*texture.width)%texture.width;
            const u32 y=static_cast<u32>((p.y-floorf(p.y))*texture.height)%texture.height;
            pixel=texture.pixels+(static_cast<size_t>(y)*texture.width+x)*4;
            return true;
        }
        static bool emitterTexture(const ModelData& model,int index,const Vec2 (&uv)[3],Vec3& rgb,bool opaque,u32 grid)
        {
            rgb={1,1,1};
            if(index<0)return true;
            rgb={0,0,0};
            return emitterSamples(uv,grid,[&](Vec2 p,float weight)
            {
                const u8* pixel=nullptr;
                if(!emitterTexel(model,index,p,pixel)||!pixel||(opaque&&pixel[3]!=255))return false;
                rgb=rgb+Vec3(emitterLinear(pixel[0]),emitterLinear(pixel[1]),emitterLinear(pixel[2]))*weight;
                return true;
            });
        }
        // Joint UV samples preserve correlation between base colour and the
        // linear glTF metallic (B) / roughness (G) channels. Keep the coarse
        // rough-surface eligibility threshold; do not bake glossy specular.
        static bool emitterMappedDiffuse(const ModelData& model,const ModelPart& part,const Vec2 (&uv)[3],Vec3& rgb,u32 grid)
        {
            rgb={0,0,0};
            return emitterSamples(uv,grid,[&](Vec2 p,float weight)
            {
                const u8* base=nullptr;const u8* material=nullptr;
                if(!emitterTexel(model,part.texture,p,base)||!emitterTexel(model,part.materialMap,p,material)||!material||
                    (base&&base[3]!=255)){rgb={0,0,0};return false;}
                const float rough=clamp(part.rough*(material[1]/255.f),0,1);
                if(!(rough>=.5f))return true;
                const float metal=clamp(part.metal*(material[2]/255.f),0,1);
                const Vec3 colour=base?Vec3(emitterLinear(base[0]),emitterLinear(base[1]),emitterLinear(base[2])):Vec3(1,1,1);
                rgb=rgb+colour*((1-metal)*weight);
                return true;
            });
        }
        static constexpr u32 maxEmitterPatches=bakedIndirect::maxPerModel,maxEmitterCandidates=bakedIndirect::maxCandidatesPerModel;
        static u32 indirectEmitters(const ModelData& model,const Mat4& world,Vec3 tint,bakedIndirect::Patch* out,u32 capacity,Vec3* emission=nullptr,u32* sources=nullptr,bool mergePlanar=false,bakedIndirect::EmitterSamples* samples=nullptr)
        {
            if(!out||!capacity||model.weights.count()||model.animations.count()||!model.parts.count()||
                !model.mesh.vertices.count()||model.mesh.vertices.count()>maxVertices||
                !model.mesh.indices.count()||model.mesh.indices.count()>maxIndices)return 0;
            for(const auto& part:model.parts)if(part.see||part.indoors||part.twoSided||part.color.a<1)return 0;
            capacity=capacity>maxEmitterCandidates?maxEmitterCandidates:capacity;
            const auto& mesh=model.mesh;
            const Mat4 inverse=world.inverse();
            struct Candidate
            {
                bakedIndirect::Patch patch;
                Vec3 glow;
                u32 source=~0u,region=0;
                float priority=0;
                bakedIndirect::EmitterSamples samples;
            };
            Candidate strongest[maxEmitterCandidates]={};
            // World-space spatial octants crossed with six dominant normal
            // directions. Reserve part of a full shortlist for distinct
            // regions, but preserve actual triangle areas and source IDs.
            constexpr u32 regionCount=48;
            Candidate regions[regionCount]={};
            const bool diversify=capacity>=6;
            // Only the native offline caller opts in. Reuse the existing
            // strict planar chart topology with a bounded temporary array.
            GrowArray<IslandTriangle,MemTag::General> groups;
            const u32 triangleCount=mesh.indices.count()/3;
            bool canMerge=mergePlanar&&mesh.indices.count()%3==0&&triangleCount<=maxAtlasTriangles;
            if(canMerge)
            {
                for(u16 vertexIndex:mesh.indices)if(vertexIndex>=mesh.vertices.count())return 0;
                canMerge=groups.reserve(triangleCount);
                if(canMerge)for(u32 tri=0;tri<triangleCount;++tri)groups.push(IslandTriangle{});
            }
            const Vec3 center=world.transformPoint((model.low+model.high)*.5f);
            u32 used=0;
            for(const auto& part:model.parts)
            {
                const bool mapped=part.materialMap>=0;
                const bool diffuse=part.rough>=.5f&&(mapped||part.metal<=.05f);
                const bool emissive=emission&&(part.emissive.r>0||part.emissive.g>0||part.emissive.b>0);
                if(!diffuse&&!emissive)continue;
                if(part.glow>0&&!emissive)continue;
                const u32 first=part.first[0],count=part.count[0];
                if(first%3||count%3||first>mesh.indices.count()||count>mesh.indices.count()-first)return 0;
                const Vec3 albedo{clamp(part.color.r*tint.x,0,1),clamp(part.color.g*tint.y,0,1),clamp(part.color.b*tint.z,0,1)};
                const bool mergePart=canMerge&&part.texture<0&&part.normalMap<0&&part.materialMap<0&&
                    part.emissiveMap<0&&part.occlusionMap<0;
                if(mergePart)
                {
                    const u32 end=(first+count)/3;
                    for(u32 tri=first/3;tri<end;++tri)groups[tri]=IslandTriangle{};
                    for(u32 tri=first/3;tri<end;++tri)growIsland(mesh,world,tri,end,groups.begin());
                }
                for(u32 index=first;index<first+count;index+=3)
                {
                    if(mergePart&&groups[index/3].leader!=index/3)continue;
                    Vec3 p[3],normal{};Vec2 uv[3];
                    for(u32 k=0;k<3;++k)
                    {
                        if(mesh.indices[index+k]>=mesh.vertices.count())return 0;
                        const auto& v=mesh.vertices[mesh.indices[index+k]];
                        p[k]=world.transformPoint({v.x,v.y,v.z});uv[k]={v.u,v.v};
                        normal=normal+Vec3(inverse.m[0]*v.nx+inverse.m[1]*v.ny+inverse.m[2]*v.nz,
                            inverse.m[4]*v.nx+inverse.m[5]*v.ny+inverse.m[6]*v.nz,
                            inverse.m[8]*v.nx+inverse.m[9]*v.ny+inverse.m[10]*v.nz);
                    }
                    Vec3 face=(p[1]-p[0]).cross(p[2]-p[0]);
                    float area=face.length()*.5f;
                    if(!(area>1e-6f&&area<=1e12f))continue;
                    face=face/(area*2.f);
                    if(face.dot(normal)<0)face=face*-1.f;
                    Vec3 point=(p[0]+p[1]+p[2])/3.f;
                    u32 sourceTriangle=index/3;
                    bakedIndirect::EmitterSamples quadrature{};
                    if(mergePart&&groups[sourceTriangle].next!=~0u)
                    {
                        // Sum true areas, but keep the representative on an
                        // actual triangle, even for a concave planar island.
                        u32 members[maxIslandTriangles]={};
                        Vec3 centroids[maxIslandTriangles]={};
                        u32 memberCount=0;
                        float total=0;
                        Vec3 weighted{};
                        bool valid=true;
                        for(u32 member=sourceTriangle;member!=~0u;member=groups[member].next)
                        {
                            if(memberCount>=maxIslandTriangles){valid=false;break;}
                            members[memberCount]=member;
                            Vec3 positions[3];worldTriangle(mesh,world,member,positions);
                            Vec3 memberNormal=(positions[1]-positions[0]).cross(positions[2]-positions[0]);
                            const float memberArea=memberNormal.length()*.5f;
                            if(!(memberArea>1e-6f&&memberArea<=1e12f)){valid=false;break;}
                            memberNormal=memberNormal/(memberArea*2.f);
                            Vec3 authored{};
                            for(u32 corner=0;corner<3;++corner)
                            {
                                const auto& vertex=mesh.vertices[mesh.indices[member*3+corner]];
                                authored=authored+Vec3(inverse.m[0]*vertex.nx+inverse.m[1]*vertex.ny+inverse.m[2]*vertex.nz,
                                    inverse.m[4]*vertex.nx+inverse.m[5]*vertex.ny+inverse.m[6]*vertex.nz,
                                    inverse.m[8]*vertex.nx+inverse.m[9]*vertex.ny+inverse.m[10]*vertex.nz);
                            }
                            if(memberNormal.dot(authored)<0)memberNormal=memberNormal*-1.f;
                            if(!(memberNormal.dot(face)>.99999f)){valid=false;break;}
                            const Vec3 centroid=(positions[0]+positions[1]+positions[2])/3.f;
                            centroids[memberCount]=centroid;
                            if(samples)quadrature.points[memberCount]={centroid+memberNormal*.01f,memberNormal,memberArea,member};
                            ++memberCount;
                            weighted=weighted+centroid*memberArea;
                            total+=memberArea;
                        }
                        if(valid&&memberCount>1&&total<=1e12f)
                        {
                            const Vec3 middle=weighted/total;
                            float nearest=1e30f;
                            for(u32 memberIndex=0;memberIndex<memberCount;++memberIndex)
                            {
                                const Vec3 delta=centroids[memberIndex]-middle;
                                const float distance=delta.dot(delta);
                                if(distance<nearest)
                                {nearest=distance;point=centroids[memberIndex];sourceTriangle=members[memberIndex];}
                            }
                            area=total;
                            if(samples)quadrature.count=memberCount;
                        }
                        else
                        {
                            // Authored normal reversal or invalid area:
                            // restore separate candidates for every member.
                            u32 member=index/3;
                            while(member!=~0u)
                            {
                                const u32 nextMember=groups[member].next;
                                groups[member].leader=member;groups[member].next=~0u;
                                member=nextMember;
                            }
                        }
                    }
                    const Vec3 relative=point-center;
                    const float nx=fabsf(face.x),ny=fabsf(face.y),nz=fabsf(face.z);
                    const u32 direction=nx>=ny&&nx>=nz?(face.x<0?1u:0u):
                        ny>=nz?(face.y<0?3u:2u):(face.z<0?5u:4u);
                    const u32 region=direction*8u+(relative.x<0?1u:0u)+(relative.y<0?2u:0u)+(relative.z<0?4u:0u);
                    // Skip only when neither the global nor regional
                    // shortlist can be improved by this bounded face.
                    const float upper=area*3.1f;
                    if(used==capacity&&upper<=strongest[used-1].priority&&
                        (!diversify||upper<=regions[region].priority))continue;
                    const u32 grid=emitterGrid(model,uv,part.texture,diffuse?part.materialMap:-1,emissive?part.emissiveMap:-1);
                    Vec3 base,glow{0,0,0};
                    if(!emitterTexture(model,part.texture,uv,base,true,grid))continue;
                    Vec3 diffuseBase=diffuse?base:Vec3{};
                    if(diffuse&&mapped&&!emitterMappedDiffuse(model,part,uv,diffuseBase,grid))diffuseBase={0,0,0};
                    const Vec3 reflected{albedo.x*diffuseBase.x,albedo.y*diffuseBase.y,albedo.z*diffuseBase.z};
                    if(emissive)
                    {
                        Vec3 texel;
                        if(emitterTexture(model,part.emissiveMap,uv,texel,false,grid))
                            glow={clamp(part.emissive.r*texel.x,0,1),clamp(part.emissive.g*texel.y,0,1),clamp(part.emissive.b*texel.z,0,1)};
                    }
                    if(mapped&&reflected==Vec3{}&&glow==Vec3{})continue;
                    const float priority=bakedIndirect::materialPriority(area,reflected,glow);
                    const Candidate candidate{{point+face*.01f,face,reflected,area},glow,sourceTriangle,region,priority,quadrature};
                    if(diversify&&priority>regions[region].priority)regions[region]=candidate;
                    u32 at=0;
                    while(at<used&&strongest[at].priority>=priority)++at;
                    if(at>=capacity)continue;
                    if(used<capacity)++used;
                    for(u32 j=used-1;j>at;--j)strongest[j]=strongest[j-1];
                    strongest[at]=candidate;
                }
            }
            Candidate chosen[maxEmitterCandidates]={};
            u32 selected=0;
            const auto append=[&](const Candidate& candidate)
            {
                if(selected>=capacity||candidate.source==~0u)return false;
                for(u32 i=0;i<selected;++i)if(chosen[i].source==candidate.source)return false;
                chosen[selected++]=candidate;return true;
            };
            // Retain the strongest half first. Then cover regions that
            // are not represented yet before filling remaining slots.
            const u32 reserved=diversify&&used==capacity?capacity/2u:used;
            for(u32 i=0;i<reserved;++i)append(strongest[i]);
            if(diversify&&used==capacity)
            {
                // Track the regions of all already selected candidates,
                // not merely whether the regional winner was selected.
                bool covered[regionCount]={};
                for(u32 i=0;i<selected;++i)covered[chosen[i].region]=true;
                while(selected<capacity)
                {
                    u32 best=regionCount;
                    for(u32 region=0;region<regionCount;++region)
                        if(!covered[region]&&regions[region].source!=~0u&&
                            (best==regionCount||regions[region].priority>regions[best].priority))best=region;
                    if(best==regionCount)break;
                    covered[best]=true;append(regions[best]);
                }
            }
            for(u32 i=0;i<used&&selected<capacity;++i)append(strongest[i]);
            for(u32 i=0;i<selected;++i)
            {
                out[i]=chosen[i].patch;
                if(emission)emission[i]=chosen[i].glow;
                if(sources)sources[i]=chosen[i].source;
                if(samples)samples[i]=chosen[i].samples;
            }
            return selected;
        }
        // An independent triangle chart for every index triplet, including LODs.
        // The atlas mesh can use the ordinary base texture slot for untextured
        // diffuse models. The original asset and its material UVs remain intact.
        // On UV2-capable backends keep material UVs and emit a separate stream.
        static constexpr u32 atlasTile=8,maxAtlasTriangles=1024,maxAtlasSide=256;
        struct Chart {u32 x,y,tile;float area;float extentX=1,extentY=1;bool rotated=false;float complexity=0;};
        // Keep the same uniform texel scale on both axes; crop only unused
        // space beyond the island bounds and its bilinear sampling gutter.
        static u32 chartDimension(u32 tile,float extent)
        {
            const float needed=3.f+static_cast<float>(tile-3)*clamp(extent,0,1);
            u32 dimension=atlasTile;
            while(dimension<tile&&static_cast<float>(dimension)<needed)dimension*=2;
            return dimension;
        }
        static u32 chartWidth(const Chart& chart){return chartDimension(chart.tile,chart.rotated?chart.extentY:chart.extentX);}
        static u32 chartHeight(const Chart& chart){return chartDimension(chart.tile,chart.rotated?chart.extentX:chart.extentY);}
        // Rotate only the lightmap coordinates, never material UVs or the
        // world-space directional irradiance components.
        static Vec2 packedChartUv(const Chart& chart,Vec2 local)
        {return chart.rotated?Vec2(chart.extentY-local.y,local.x):local;}
        static Vec2 unpackedChartUv(const Chart& chart,Vec2 local)
        {return chart.rotated?Vec2(local.y,chart.extentY-local.x):local;}
        // Pack aligned padded rectangles, longest side then shortest side.
        // Try the original orientation first for backwards-stable placement;
        // only retry with quarter-turns when the original layout cannot fit.
        static bool packChartPass(Chart* charts,u32 count,u32 side,bool allowRotation)
        {
            bool occupied[(maxAtlasSide/atlasTile)*(maxAtlasSide/atlasTile)]={};
            const u32 cells=side/atlasTile;
            for(u32 i=0;i<count;++i)charts[i].rotated=false;
            for(u32 major=32;major>=atlasTile;major/=2)
                for(u32 minor=major;minor>=atlasTile;minor/=2)
                    for(u32 i=0;i<count;++i)
                    {
                        auto& chart=charts[i];
                        const u32 width=chartWidth(chart),height=chartHeight(chart);
                        if((width>height?width:height)!=major||(width<height?width:height)!=minor)continue;
                        bool placed=false;
                        u32 bestX=0,bestY=0,bestW=0,bestH=0;
                        bool rotated=false;
                        const u32 attempts=allowRotation&&width!=height?2u:1u;
                        for(u32 turn=0;turn<attempts;++turn)
                        {
                            const u32 sx=(turn?height:width)/atlasTile,sy=(turn?width:height)/atlasTile;
                            bool found=false;
                            for(u32 y=0;y+sy<=cells&&!found;y+=sy)for(u32 x=0;x+sx<=cells&&!found;x+=sx)
                            {
                                bool free=true;
                                for(u32 j=0;j<sy&&free;++j)for(u32 k=0;k<sx;++k)
                                    if(occupied[(y+j)*cells+x+k]){free=false;break;}
                                if(!free)continue;
                                found=true;
                                if(!placed||y<bestY||(y==bestY&&x<bestX))
                                {placed=true;bestX=x;bestY=y;bestW=sx;bestH=sy;rotated=turn!=0;}
                            }
                        }
                        if(!placed)return false;
                        for(u32 j=0;j<bestH;++j)for(u32 k=0;k<bestW;++k)occupied[(bestY+j)*cells+bestX+k]=true;
                        chart.x=bestX*atlasTile;chart.y=bestY*atlasTile;chart.rotated=rotated;
                    }
            return true;
        }
        static bool packCharts(Chart* charts,u32 count,u32 side)
        {
            if(!charts||!count||count>maxAtlasTriangles||side<atlasTile||side>maxAtlasSide||side%atlasTile)return false;
            for(u32 i=0;i<count;++i)if(charts[i].tile!=8&&charts[i].tile!=16&&charts[i].tile!=32)return false;
            if(packChartPass(charts,count,side,false))return true;
            bool rectangular=false;
            for(u32 i=0;i<count;++i)if(chartWidth(charts[i])!=chartHeight(charts[i])){rectangular=true;break;}
            return rectangular&&packChartPass(charts,count,side,true);
        }
        // Rectangular packing may fragment even when its total area fits.
        // Retry after bounded resolution reductions; all-minimum tiles fit
        // whenever the chart count fits the grid.
        static bool fitChartBudget(Chart* charts,u32 count,u32 side)
        {
            if(!charts||!count||count>maxAtlasTriangles||side<atlasTile||side>maxAtlasSide||side%atlasTile)return false;
            const u32 cells=side/atlasTile,capacity=cells*cells;
            if(count>capacity)return false;
            for(u32 i=0;i<count;++i)if(charts[i].tile!=8&&charts[i].tile!=16&&charts[i].tile!=32)return false;
            while(true)
            {
                u32 used=0;
                for(u32 i=0;i<count;++i)used+=(chartWidth(charts[i])/atlasTile)*(chartHeight(charts[i])/atlasTile);
                if(used<=capacity&&packCharts(charts,count,side))return true;
                u32 candidate=~0u;float best=0;
                for(u32 i=0;i<count;++i)
                {
                    const auto& chart=charts[i];
                    if(chart.tile<=atlasTile)continue;
                    const float span=static_cast<float>(chart.tile-3);
                    const float useful=span*span*fmaxf(.01f,chart.extentX*chart.extentY);
                    const float density=fmaxf(0,chart.area)*(1+2*clamp(chart.complexity,0,1))/useful;
                    if(candidate==~0u||density<best){candidate=i;best=density;}
                }
                if(candidate==~0u)return false;
                charts[candidate].tile/=2;
            }
        }

        // Upgrade high-contrast charts only inside the already selected atlas.
        // A bounded number of repacks keeps worst-case baking cost predictable.
        static bool promoteLitCharts(Chart* charts,u32 count,u32 side)
        {
            if(!charts||!count||count>maxAtlasTriangles)return false;
            bool tried[maxAtlasTriangles]={};
            for(u32 attempt=0;attempt<16;++attempt)
            {
                u32 best=~0u;
                float score=.2f;
                for(u32 i=0;i<count;++i)
                    if(!tried[i]&&charts[i].tile<32&&charts[i].complexity>score)
                    {best=i;score=charts[i].complexity;}
                if(best==~0u)break;
                tried[best]=true;
                charts[best].tile*=2;
                if(!packCharts(charts,count,side))charts[best].tile/=2;
            }
            // Failed tentative repacks can have changed placement metadata.
            return packCharts(charts,count,side);
        }

        // Grow small islands only within one material/LOD range.
        // Shared indices (or exact smooth seam duplicates for UV2) and a
        // common projection preserve shared lightmap UVs.
        // Desktop UV2 may use a gently curved patch: the seed plane bounds
        // projection compression, while real 3D positions/normals are baked.
        static constexpr u32 maxIslandTriangles=8;
        struct IslandTriangle {u32 leader=~0u,next=~0u,chart=~0u;Vec2 uv[3];};
        static float cross2(Vec2 a,Vec2 b){return a.x*b.y-a.y*b.x;}
        // Bake-only equivalence: join UV seam duplicates with exactly equal
        // object-space positions and normals, never weld the actual mesh.
        // Exact matching avoids bridging small gaps or hard normal seams.
        // The vertex count is already bounded by maxVertices at the caller.
        static void chartVertexIds(const MeshData& mesh,u16* ids)
        {
            for(u32 i=0;i<mesh.vertices.count();++i)
            {
                ids[i]=static_cast<u16>(i);
                const auto& a=mesh.vertices[i];
                for(u32 j=0;j<i;++j)
                {
                    const auto& b=mesh.vertices[j];
                    if(a.x==b.x&&a.y==b.y&&a.z==b.z&&a.nx==b.nx&&a.ny==b.ny&&a.nz==b.nz)
                    {ids[i]=ids[j];break;}
                }
            }
        }
        static bool sharedEdge(const MeshData& mesh,u32 first,u32 second,const u16* ids=nullptr)
        {
            u32 common=0;
            for(u32 i=0;i<3;++i)for(u32 j=0;j<3;++j)
            {
                const u16 a=mesh.indices[first*3+i],b=mesh.indices[second*3+j];
                if(ids?ids[a]==ids[b]:a==b)++common;
            }
            return common==2;
        }
        static bool interiorsOverlap(const Vec2 (&a)[3],const Vec2 (&b)[3])
        {
            // Separating axis test: touching edges/vertices are allowed,
            // but overlapping interiors (including duplicate triangles) are not.
            for(u32 shape=0;shape<2;++shape)for(u32 e=0;e<3;++e)
            {
                const auto* v=shape?b:a;
                const Vec2 edge=v[(e+1)%3]-v[e],axis{-edge.y,edge.x};
                float alo=a[0].dot(axis),ahi=alo,blo=b[0].dot(axis),bhi=blo;
                for(u32 k=1;k<3;++k)
                {
                    const float ap=a[k].dot(axis),bp=b[k].dot(axis);
                    alo=fminf(alo,ap);ahi=fmaxf(ahi,ap);blo=fminf(blo,bp);bhi=fmaxf(bhi,bp);
                }
                if(ahi<=blo||bhi<=alo)return false;
            }
            return true;
        }
        static void worldTriangle(const MeshData& mesh,const Mat4& world,u32 tri,Vec3 (&positions)[3])
        {
            for(u32 k=0;k<3;++k)
            {
                const auto& v=mesh.vertices[mesh.indices[tri*3+k]];
                positions[k]=world.transformPoint({v.x,v.y,v.z});
            }
        }
        // Extend a chart intrinsically along an existing edge. Reuse every
        // known vertex exactly; reject inconsistent loops and distorted faces.
        static bool unfoldFace(const MeshData& mesh,u32 candidate,const Vec3 (&positions)[3],
            const u32* members,u32 memberCount,const IslandTriangle* islands,const u16* ids,Vec2 (&uv)[3])
        {
            bool known[3]={};u32 count=0;
            for(u32 k=0;k<3;++k)
            {
                const u16 a=mesh.indices[candidate*3+k];
                for(u32 i=0;i<memberCount;++i)for(u32 j=0;j<3;++j)
                {
                    const u16 b=mesh.indices[members[i]*3+j];
                    if(!(ids?ids[a]==ids[b]:a==b))continue;
                    const Vec2 at=islands[members[i]].uv[j];
                    if(known[k])
                    {
                        if(uv[k].x!=at.x||uv[k].y!=at.y)return false;
                    }
                    else {uv[k]=at;known[k]=true;++count;}
                }
            }
            if(count<2)return false;
            if(count==2)
            {
                u32 c=0;while(known[c])++c;
                const u32 a=(c+1)%3,b=(c+2)%3;
                const Vec2 edge=uv[b]-uv[a];
                const float length2=edge.dot(edge);
                const Vec3 worldEdge=positions[b]-positions[a],delta=positions[c]-positions[a];
                const float worldLength2=worldEdge.dot(worldEdge);
                if(!(length2>1e-10f&&worldLength2>1e-10f))return false;
                // Preserve world-space distances, with the positive winding
                // of the seed chart. Existing edge compression is bounded
                // by the validation below instead of accumulating scale.
                const float along=(worldLength2+delta.dot(delta)-(positions[c]-positions[b]).dot(positions[c]-positions[b]))/(2.f*worldLength2);
                const Vec3 residual=delta-worldEdge*along;
                const float height2=residual.dot(residual);
                if(!(height2>1e-12f))return false;
                uv[c]=uv[a]+edge*along+Vec2(-edge.y,edge.x)*sqrtf(height2/length2);
            }
            const float area=cross2(uv[1]-uv[0],uv[2]-uv[0]);
            const float worldArea=(positions[1]-positions[0]).cross(positions[2]-positions[0]).length();
            if(!(area>worldArea*.9f&&area<worldArea*1.1f))return false;
            for(u32 k=0;k<3;++k)
            {
                const u32 j=(k+1)%3;
                const Vec2 d=uv[j]-uv[k];const Vec3 w=positions[j]-positions[k];
                const float ratio=d.dot(d)/fmaxf(w.dot(w),1e-12f);
                if(!(ratio>=.9025f&&ratio<=1.1025f))return false;
            }
            return true;
        }
        // Search vertex-pair directions (including convex hull edges) in a
        // bounded chart before normalization. Keep the original axes unless
        // an orientation saves padded space at a supported tile resolution
        // without worsening another resolution or reducing metric density.
        static void alignIsland(IslandTriangle* islands,const u32* members,u32 count)
        {
            Vec2 points[maxIslandTriangles*3];
            u32 n=0;
            for(u32 i=0;i<count;++i)for(const auto& uv:islands[members[i]].uv)points[n++]=uv;
            if(!n)return;
            const auto bounds=[&](Vec2 axis,Vec2& lo,Vec2& hi)
            {
                const Vec2 perpendicular{-axis.y,axis.x};
                lo=hi={points[0].dot(axis),points[0].dot(perpendicular)};
                for(u32 i=1;i<n;++i)
                {
                    const Vec2 p{points[i].dot(axis),points[i].dot(perpendicular)};
                    lo={fminf(lo.x,p.x),fminf(lo.y,p.y)};
                    hi={fmaxf(hi.x,p.x),fmaxf(hi.y,p.y)};
                }
            };
            const auto allocation=[](u32 tile,Vec2 extent,float span)
            {return chartDimension(tile,extent.x/span)*chartDimension(tile,extent.y/span);};
            Vec2 bestAxis{1,0},lo,hi;
            bounds(bestAxis,lo,hi);
            const Vec2 original=hi-lo;
            const float originalSpan=fmaxf(original.x,original.y);
            if(!(originalSpan>1e-6f))return;
            const u32 original16=allocation(16,original,originalSpan),original32=allocation(32,original,originalSpan);
            u32 bestCost=original16+original32;
            for(u32 i=0;i<n;++i)for(u32 j=i+1;j<n;++j)
            {
                const Vec2 edge=points[j]-points[i];
                const float length2=edge.dot(edge);
                if(!(length2>1e-12f))continue;
                const Vec2 axis=edge/sqrtf(length2);
                Vec2 a,b;bounds(axis,a,b);
                const Vec2 extent=b-a;
                const float span=fmaxf(extent.x,extent.y);
                if(!(span>1e-6f&&span<=originalSpan))continue;
                const u32 area16=allocation(16,extent,span),area32=allocation(32,extent,span);
                if(area16>original16||area32>original32||area16+area32>=bestCost)continue;
                bestCost=area16+area32;bestAxis=axis;
            }
            if(bestCost==original16+original32)return;
            const Vec2 perpendicular{-bestAxis.y,bestAxis.x};
            for(u32 i=0;i<count;++i)for(auto& uv:islands[members[i]].uv)
                uv={uv.dot(bestAxis),uv.dot(perpendicular)};
        }
        static void growIsland(const MeshData& mesh,const Mat4& world,u32 seed,u32 end,IslandTriangle* islands,bool allowCurved=false,const u16* ids=nullptr)
        {
            if(islands[seed].leader!=~0u)return;
            islands[seed].leader=seed;
            Vec3 seedPositions[3];worldTriangle(mesh,world,seed,seedPositions);
            const Vec3 origin=seedPositions[0],edge=seedPositions[1]-origin;
            const Vec3 cross=edge.cross(seedPositions[2]-origin);
            if(!(edge.dot(edge)>1e-10f&&cross.dot(cross)>1e-12f))return;
            const Vec3 normal=cross.normalized(),axisX=edge.normalized(),axisY=normal.cross(axisX);
            const float tolerance=edge.length()*.0001f;
            u32 members[maxIslandTriangles]={seed},memberCount=1;
            const auto project=[&](const Vec3 (&positions)[3],Vec2 (&uv)[3])
            {
                for(u32 k=0;k<3;++k){const Vec3 delta=positions[k]-origin;uv[k]={delta.dot(axisX),delta.dot(axisY)};}
            };
            project(seedPositions,islands[seed].uv);
            bool unfolded=false;
            // Repeat after adding a triangle so earlier candidates can become
            // connected via the newly accepted edge. Work stays bounded by 8.
            while(memberCount<maxIslandTriangles)
            {
                bool extended=false;
                for(u32 candidate=seed+1;candidate<end;++candidate)
                {
                    if(islands[candidate].leader!=~0u)continue;
                    bool adjacent=false;
                    for(u32 i=0;i<memberCount&&!adjacent;++i)adjacent=sharedEdge(mesh,members[i],candidate,ids);
                    if(!adjacent)continue;
                    Vec3 positions[3];worldTriangle(mesh,world,candidate,positions);
                    const Vec3 face=(positions[1]-positions[0]).cross(positions[2]-positions[0]);
                    // Retain the low-distortion projection for gentle
                    // patches, but allow intrinsic unfolding up to 60 degrees
                    // from the seed and 30 degrees across any shared edge.
                    const float minimumCosine=allowCurved?.5f:.99999f;
                    if(!(face.dot(face)>1e-12f&&normal.dot(face.normalized())>minimumCosine))continue;
                    if(!allowCurved)
                    {
                        bool planar=true;
                        for(const auto& position:positions)if(!(fabsf((position-origin).dot(normal))<=tolerance))planar=false;
                        if(!planar)continue;
                    }
                    else
                    {
                        // Split at local creases as well as the seed limit.
                        const Vec3 candidateNormal=face.normalized();
                        bool crease=false;
                        for(u32 i=0;i<memberCount&&!crease;++i)if(sharedEdge(mesh,members[i],candidate,ids))
                        {
                            Vec3 other[3];worldTriangle(mesh,world,members[i],other);
                            const Vec3 otherNormal=(other[1]-other[0]).cross(other[2]-other[0]).normalized();
                            if(!(candidateNormal.dot(otherNormal)>.8660254f))crease=true;
                        }
                        if(crease)continue;
                    }
                    Vec2 uv[3];
                    const bool useUnfold=allowCurved&&(unfolded||normal.dot(face.normalized())<=.9659258f);
                    if(useUnfold)
                    {
                        if(!unfoldFace(mesh,candidate,positions,members,memberCount,islands,ids,uv))continue;
                    }
                    else project(positions,uv);
                    bool overlaps=false;
                    for(u32 i=0;i<memberCount&&!overlaps;++i)overlaps=interiorsOverlap(islands[members[i]].uv,uv);
                    if(overlaps)continue;
                    unfolded=unfolded||useUnfold;
                    auto& item=islands[candidate];item.leader=seed;
                    for(u32 k=0;k<3;++k)item.uv[k]=uv[k];
                    islands[members[memberCount-1]].next=candidate;members[memberCount++]=candidate;
                    extended=true;break;
                }
                if(!extended)break;
            }
            if(memberCount==1)return;
            if(allowCurved)alignIsland(islands,members,memberCount);
            Vec2 lo=islands[seed].uv[0],hi=lo;
            for(u32 i=0;i<memberCount;++i)for(const auto& uv:islands[members[i]].uv)
            {lo={fminf(lo.x,uv.x),fminf(lo.y,uv.y)};hi={fmaxf(hi.x,uv.x),fmaxf(hi.y,uv.y)};}
            const float span=fmaxf(hi.x-lo.x,hi.y-lo.y);
            for(u32 i=0;i<memberCount;++i)for(auto& uv:islands[members[i]].uv)uv=(uv-lo)/span;
        }
        // Isolated UV2 faces also use their metric triangle rather than
        // stretching every shape to a fixed right triangle. Degenerate
        // geometry retains the legacy parameterization.
        static bool singleTriangleChart(const Vec3 (&positions)[3],IslandTriangle& island)
        {
            const Vec3 edge=positions[1]-positions[0],delta=positions[2]-positions[0];
            const Vec3 face=edge.cross(delta);
            if(!(edge.dot(edge)>1e-10f&&face.dot(face)>1e-12f))return false;
            const Vec3 axis=edge.normalized(),perpendicular=face.normalized().cross(axis);
            const Vec2 projected[3]={{0,0},{edge.length(),0},{delta.dot(axis),delta.dot(perpendicular)}};
            for(u32 k=0;k<3;++k)island.uv[k]=projected[k];
            const u32 member=0;alignIsland(&island,&member,1);
            Vec2 lo=island.uv[0],hi=lo;
            for(const auto& uv:island.uv)
            {lo={fminf(lo.x,uv.x),fminf(lo.y,uv.y)};hi={fmaxf(hi.x,uv.x),fmaxf(hi.y,uv.y)};}
            const float span=fmaxf(hi.x-lo.x,hi.y-lo.y);
            if(!(span>1e-6f&&span<1e30f))return false;
            for(auto& uv:island.uv)uv=(uv-lo)/span;
            return true;
        }
        // Closest point on a projected triangle; exact barycentric weights
        // inside, nearest edge outside (including the padding texels).
        static float chartWeights(Vec2 point,const Vec2 (&v)[3],float (&weights)[3])
        {
            const Vec2 a=v[1]-v[0],b=v[2]-v[0],p=point-v[0];
            const float det=cross2(a,b);
            if(fabsf(det)>1e-10f)
            {
                const float u=cross2(p,b)/det,w=cross2(a,p)/det;
                if(u>=0&&w>=0&&u+w<=1){weights[0]=1-u-w;weights[1]=u;weights[2]=w;return 0;}
            }
            // Even a malformed/nonfinite chart must leave a defined result.
            weights[0]=1.f;weights[1]=weights[2]=0.f;
            float best=1e30f;
            for(u32 i=0;i<3;++i)
            {
                const u32 j=(i+1)%3;const Vec2 edge=v[j]-v[i],d=point-v[i];
                const float t=clamp(d.dot(edge)/fmaxf(edge.dot(edge),1e-12f),0,1);
                const Vec2 delta=d-edge*t;const float distance=delta.dot(delta);
                if(distance<best){best=distance;weights[0]=weights[1]=weights[2]=0;weights[i]=1-t;weights[j]=t;}
            }
            return best;
        }
        // Sample actual shaded RGB across the chart, including occlusion,
        // local lights, normal variation and indirect patches. Native offline
        // export adds six edge quarters and three interior samples to the
        // legacy seven probes, with no extra texture storage.
        float chartLightVariation(const MeshData& source,const Mat4& world,const Mat4& inverse,
            const IslandTriangle* islands,u32 leader,const MeshBakeOcclusion* occlusion,
            const MeshBakeNeighbours* neighbours,const bakedIndirect::ExpandedPatches* expanded=nullptr)const
        {
            Vec3 low{1,1,1},high{0,0,0};
            constexpr float samples[16][3]={
                {1,0,0},{0,1,0},{0,0,1},{.5f,.5f,0},{.5f,0,.5f},{0,.5f,.5f},
                {1.f/3,1.f/3,1.f/3},
                {.75f,.25f,0},{.25f,.75f,0},{.75f,0,.25f},{.25f,0,.75f},
                {0,.75f,.25f},{0,.25f,.75f},
                {.5f,.25f,.25f},{.25f,.5f,.25f},{.25f,.25f,.5f}};
            const u32 sampleCount=expanded?16u:7u;
            for(u32 member=leader;member!=~0u;member=islands[member].next)
            {
                Vec3 positions[3],normals[3];
                worldTriangle(source,world,member,positions);
                for(u32 k=0;k<3;++k)
                {
                    const auto& v=source.vertices[source.indices[member*3+k]];
                    normals[k]={inverse.m[0]*v.nx+inverse.m[1]*v.ny+inverse.m[2]*v.nz,
                        inverse.m[4]*v.nx+inverse.m[5]*v.ny+inverse.m[6]*v.nz,
                        inverse.m[8]*v.nx+inverse.m[9]*v.ny+inverse.m[10]*v.nz};
                }
                for(u32 sampleIndex=0;sampleIndex<sampleCount;++sampleIndex)
                {
                    const auto& w=samples[sampleIndex];
                    const Vec3 point=positions[0]*w[0]+positions[1]*w[1]+positions[2]*w[2];
                    Vec3 n=normals[0]*w[0]+normals[1]*w[1]+normals[2]*w[2];
                    if(n.dot(n)<1e-10f)n=(positions[1]-positions[0]).cross(positions[2]-positions[0]);
                    if(n.dot(n)<1e-10f)n={0,1,0};
                    const Vec3 rgb=lightAt(point,n.normalized(),occlusion,member,neighbours,nullptr,nullptr,true,expanded);
                    low=MeshBakeOcclusion::low(low,rgb);high=MeshBakeOcclusion::high(high,rgb);
                }
            }
            const Vec3 range=high-low;
            return clamp(fmaxf(range.x,fmaxf(range.y,range.z)),0,1);
        }
        struct TexelLighting {Vec3 rgb;float sun=0;Vec3 gradient[3];};
        // Exact, bounded memoization for offline atlas gutters and repeated
        // clamped subtexel coordinates. Never interpolate cached visibility.
        static constexpr u32 texelCacheSize=128;
        struct TexelCacheEntry
        {
            u32 triangle=~0u;
            float barycentric[3]={};
            TexelLighting lighting{};
        };
        template<class Evaluate>
        static TexelLighting cachedTexel(TexelCacheEntry* entries,u32 triangle,const float* weights,Evaluate evaluate)
        {
            if(!entries)return evaluate();
            u32 hash=triangle*16777619u;
            for(u32 k=0;k<3;++k)
            {
                u32 bits=0;memcpy(&bits,&weights[k],sizeof(bits));
                hash=(hash^bits)*16777619u;
            }
            hash^=hash>>16;hash^=hash>>8;
            auto& entry=entries[hash&(texelCacheSize-1)];
            if(entry.triangle==triangle&&entry.barycentric[0]==weights[0]&&
                entry.barycentric[1]==weights[1]&&entry.barycentric[2]==weights[2])return entry.lighting;
            entry.triangle=triangle;
            for(u32 k=0;k<3;++k)entry.barycentric[k]=weights[k];
            entry.lighting=evaluate();
            return entry.lighting;
        }
        static float texelDifference(const TexelLighting& a,const TexelLighting& b,bool directional)
        {
            const Vec3 d=a.rgb-b.rgb;
            float difference=fmaxf(fabsf(a.sun-b.sun)*.25f,fmaxf(fabsf(d.x),fmaxf(fabsf(d.y),fabsf(d.z))));
            if(directional)for(u32 k=0;k<3;++k)
            {
                const Vec3 g=a.gradient[k]-b.gradient[k];
                difference=fmaxf(difference,.25f*fmaxf(fabsf(g.x),fmaxf(fabsf(g.y),fabsf(g.z))));
            }
            return difference;
        }
        // A center sample plus a diagonal pair detects many subtexel
        // transitions. Offline bakes can also inspect the other diagonal
        // before accepting a flat result, avoiding one-sided blind spots.
        // Average the four equal-area quarters when any samples disagree.
        template<class Sample>
        static TexelLighting adaptiveShadowTexel(Vec2 center,const Sample& sample,bool enabled,bool directional,bool exhaustive=false)
        {
            const TexelLighting middle=sample(center);
            if(!enabled)return middle;
            const auto a=sample(center+Vec2(-.25f,-.25f)),b=sample(center+Vec2(.25f,.25f));
            const float first=fmaxf(texelDifference(middle,a,directional),fmaxf(texelDifference(middle,b,directional),
                texelDifference(a,b,directional)));
            if(!exhaustive&&first<=.04f)return middle;
            const auto c=sample(center+Vec2(.25f,-.25f)),d=sample(center+Vec2(-.25f,.25f));
            if(exhaustive&&first<=.04f)
            {
                const TexelLighting probes[]={middle,a,b,c,d};
                float difference=first;
                for(u32 i=0;i<3;++i)for(u32 j=3;j<5;++j)
                    difference=fmaxf(difference,texelDifference(probes[i],probes[j],directional));
                difference=fmaxf(difference,texelDifference(c,d,directional));
                if(difference<=.04f)return middle;
            }
            TexelLighting result{};
            result.rgb=(a.rgb+b.rgb+c.rgb+d.rgb)*.25f;
            result.sun=(a.sun+b.sun+c.sun+d.sun)*.25f;
            if(directional)for(u32 k=0;k<3;++k)result.gradient[k]=(a.gradient[k]+b.gradient[k]+c.gradient[k]+d.gradient[k])*.25f;
            return result;
        }
        // Native Balanced bakes use the existing seven-point chart
        // variation estimate to focus indirect supersampling on non-flat
        // charts. Directional slopes may vary even when RGB is flat.
        static bool adaptiveIndirectChart(bool offline,bool lit,float variation,bool directional)
        {return offline&&lit&&(directional||variation>.02f);}
        template<class Sample>
        static TexelLighting qualityTexel(Vec2 center,const Sample& sample,u32 preset,bool adaptive,bool directional,bool exhaustive=false)
        {
            if(preset<2)return adaptiveShadowTexel(center,sample,preset==1&&adaptive,directional,exhaustive);
            const u32 grid=preset==2?2u:4u;
            const float weight=1.f/static_cast<float>(grid*grid);
            TexelLighting result{};
            for(u32 y=0;y<grid;++y)for(u32 x=0;x<grid;++x)
            {
                const Vec2 offset{(static_cast<float>(x)+.5f)/grid-.5f,(static_cast<float>(y)+.5f)/grid-.5f};
                const auto lit=sample(center+offset);
                result.rgb=result.rgb+lit.rgb*weight;result.sun+=lit.sun*weight;
                if(directional)for(u32 k=0;k<3;++k)result.gradient[k]=result.gradient[k]+lit.gradient[k]*weight;
            }
            return result;
        }
        bool atlasEligible(const ModelData& model,bool separateUv=false,bool requireGpu=true)const
        {
            if(!(separateUv?staticEligible(model,requireGpu):eligible(model,requireGpu))||
                model.mesh.indices.count()%3||model.mesh.indices.count()/3>maxAtlasTriangles)return false;
            if(!separateUv)for(const auto& part:model.parts)if(part.texture>=0)return false;
            return true;
        }

        bool atlas(const MeshData& source,const Mat4& world,MeshData& out,
            GrowArray<u8,MemTag::General>& pixels,u32& side,GrowArray<gpu::LightmapUv,MemTag::General>* uv2=nullptr,const ModelData* model=nullptr,const MeshBakeNeighbours* neighbours=nullptr,
            const bakedIndirect::ExpandedPatches* expanded=nullptr)const
        {
            side=0;out.clear();pixels.clear();if(uv2)uv2->clear();
            const u32 count=source.indices.count();
            if(!count||count%3||count/3>maxAtlasTriangles||!source.vertices.count()||
                source.vertices.count()>maxVertices)return false;
            for(u16 index:source.indices)if(index>=source.vertices.count())return false;
            const u32 triangles=count/3;
            u32 tiles=1;
            while(tiles*tiles<triangles)tiles*=2;
            u32 size=tiles*atlasTile;
            GrowArray<Chart,MemTag::General> charts;
            GrowArray<IslandTriangle,MemTag::General> islands;
            MeshBakeOcclusion occlusion;
            bool selfShadow=false;
            const Mat4 inverse=world.inverse();
            if(model)
            {
                if(!charts.reserve(triangles)||!islands.reserve(triangles))return false;
                for(u32 tri=0;tri<triangles;++tri)islands.push(IslandTriangle{});
                // Optional bounded scratch storage; allocation failure keeps
                // the previous indexed-only grouping rather than failing a bake.
                GrowArray<u16,MemTag::General> chartIds;
                const u16* ids=nullptr;
                if(uv2&&chartIds.reserve(source.vertices.count()))
                {
                    chartIds.resize(source.vertices.count());
                    chartVertexIds(source,chartIds.begin());ids=chartIds.begin();
                }
                for(const auto& part:model->parts)for(u32 lod=0;lod<kModelDetails;++lod)
                {
                    const u32 first=part.first[lod],length=part.count[lod];
                    if(first%3||length%3||first>count||length>count-first)continue;
                    const u32 end=(first+length)/3;
                    for(u32 tri=first/3;tri<end;++tri)growIsland(source,world,tri,end,islands.begin(),uv2!=nullptr,ids);
                }
                float total=0;
                for(u32 tri=0;tri<triangles;++tri)
                {
                    Vec3 v[3];
                    for(u32 k=0;k<3;++k){const auto& src=source.vertices[source.indices[tri*3+k]];v[k]=world.transformPoint({src.x,src.y,src.z});}
                    const float area=(v[1]-v[0]).cross(v[2]-v[0]).length()*.5f;
                    if(islands[tri].leader==~0u)islands[tri].leader=tri;
                    const u32 leader=islands[tri].leader;
                    if(leader<tri){islands[tri].chart=islands[leader].chart;charts[islands[tri].chart].area+=area;}
                    else {islands[tri].chart=charts.count();charts.push({0,0,atlasTile,area});}
                    total+=area;
                }
                const u32 chartCount=charts.count();
                if(uv2)for(u32 tri=0;tri<triangles;++tri)
                {
                    if(islands[tri].leader!=tri)continue;
                    if(islands[tri].next==~0u)
                    {
                        Vec3 positions[3];worldTriangle(source,world,tri,positions);
                        if(!singleTriangleChart(positions,islands[tri]))
                        {
                            islands[tri].uv[0]={0,0};islands[tri].uv[1]={1,0};islands[tri].uv[2]={0,1};
                        }
                    }
                    auto& chart=charts[islands[tri].chart];
                    chart.extentX=chart.extentY=0;
                    for(u32 member=tri;member!=~0u;member=islands[member].next)
                        for(const auto& uv:islands[member].uv)
                        {
                            chart.extentX=fmaxf(chart.extentX,uv.x);
                            chart.extentY=fmaxf(chart.extentY,uv.y);
                        }
                }
                tiles=1;while(tiles*tiles<chartCount)tiles*=2;size=tiles*atlasTile;
                // UV2 desktop receivers keep a per-triangle density baseline
                // even after planar islands merge. Legacy base-texture bakes
                // retain the previous lower memory policy.
                const float average=total/static_cast<float>(uv2?triangles:chartCount);
                for(auto& chart:charts)
                    chart.tile=chart.area>average*4&&average>0?32u:chart.area>average*1.5f&&average>0?16u:atlasTile;
                selfShadow=occlusion.build(source,model->parts.begin(),model->parts.count(),world);
                if(uv2&&quality!=0)for(u32 tri=0;tri<triangles;++tri)if(islands[tri].leader==tri)
                    charts[islands[tri].chart].complexity=chartLightVariation(source,world,inverse,islands.begin(),tri,
                        selfShadow?&occlusion:nullptr,neighbours,expanded);
                // Try a larger power-of-two atlas without exceeding the old maximum.
                while(!packCharts(charts.begin(),chartCount,size))
                {
                    if(size<maxAtlasSide){size*=2;continue;}
                    if(uv2)
                    {
                        if(!fitChartBudget(charts.begin(),chartCount,size))return false;
                    }
                    else
                    {
                        for(auto& chart:charts)chart.tile=atlasTile;
                        if(!packCharts(charts.begin(),chartCount,size))return false;
                    }
                    break;
                }
                if(uv2&&quality!=0&&!promoteLitCharts(charts.begin(),chartCount,size))return false;
            }
            const bool directional=uv2&&directionalAtlas(model);
            bool shadowLights=sun>0&&shadow>0;
            for(u32 i=0;i<lightCount;++i)if(lights[i].shadows)shadowLights=true;
            const bool antialias=model&&uv2&&shadowLights&&(boxCount||selfShadow||(neighbours&&neighbours->count));
            bool litIndirect=false;
            if(expanded&&quality==1)
                for(u32 i=0;i<expanded->count;++i)
                    if(bakedIndirect::peak(expanded->patches[i].colour)>0&&expanded->patches[i].area>0)
                    {litIndirect=true;break;}
            const u32 bandBytes=size*size*4,bytes=bandBytes*(directional?4u:1u);
            if(!out.vertices.reserve(count)||!out.indices.reserve(count)||!pixels.reserve(bytes)||(uv2&&!uv2->reserve(count)))return false;
            pixels.resize(bytes);
            for(u32 i=0;i<bytes;++i)pixels[i]=i<bandBytes?0:128;
            // Native export supplies expanded geometry; runtime atlas
            // regeneration allocates no cache. Allocation failure is harmless.
            GrowArray<TexelCacheEntry,MemTag::General> texelCache;
            if(expanded&&texelCache.reserve(texelCacheSize))
                for(u32 i=0;i<texelCacheSize;++i)texelCache.push(TexelCacheEntry{});
            for(u32 tri=0;tri<triangles;++tri)
            {
                const u32 chart=model?islands[tri].chart:tri;
                const u32 leader=model?islands[tri].leader:tri;
                const bool joined=model&&(leader!=tri||islands[tri].next!=~0u);
                const bool metricChart=joined||(model&&uv2);
                const u32 tile=model?charts[chart].tile:atlasTile;
                const float span=static_cast<float>(tile-3);
                const u32 chartW=model?chartWidth(charts[chart]):tile,chartH=model?chartHeight(charts[chart]):tile;
                const u32 ox=model?charts[chart].x:(tri%tiles)*atlasTile,oy=model?charts[chart].y:(tri/tiles)*atlasTile;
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
                    Vec2 local=metricChart?islands[tri].uv[corner]:Vec2(corner==1?1.f:0.f,corner==2?1.f:0.f);
                    if(metricChart)local=packedChartUv(charts[chart],local);
                    const gpu::LightmapUv uv{(static_cast<float>(ox)+1.5f+local.x*span)/size,
                        (static_cast<float>(oy)+1.5f+local.y*span)/size};
                    if(uv2){if(!uv2->push(uv))return false;}
                    else {v.u=uv.u;v.v=uv.v;}
                    if(!out.vertices.push(v)||!out.indices.push(static_cast<u16>(index)))return false;
                }
                if(leader!=tri)continue; // island already shaded
                struct Surface {u32 triangle;Vec3 positions[3],normals[3];};
                Surface surfaces[maxIslandTriangles]={};
                u32 surfaceCount=1;
                surfaces[0].triangle=tri;
                for(u32 k=0;k<3;++k){surfaces[0].positions[k]=position[k];surfaces[0].normals[k]=normal[k];}
                if(joined)for(u32 member=islands[tri].next;member!=~0u;member=islands[member].next)
                {
                    if(surfaceCount>=maxIslandTriangles)return false;
                    auto& surface=surfaces[surfaceCount++];surface.triangle=member;
                    for(u32 k=0;k<3;++k)
                    {
                        const auto& v=source.vertices[source.indices[member*3+k]];
                        surface.positions[k]=world.transformPoint({v.x,v.y,v.z});
                        surface.normals[k]={inverse.m[0]*v.nx+inverse.m[1]*v.ny+inverse.m[2]*v.nz,
                            inverse.m[4]*v.nx+inverse.m[5]*v.ny+inverse.m[6]*v.nz,
                            inverse.m[8]*v.nx+inverse.m[9]*v.ny+inverse.m[10]*v.nz};
                    }
                }
                const auto sampleLighting=[&](Vec2 texel)
                {
                    // Fill the whole chart, including its one-texel gutter,
                    // by projecting outside samples to the nearest chart edge.
                    float b=clamp((texel.x-1)/span,0,1);
                    float c=clamp((texel.y-1)/span,0,1);
                    if(b+c>1){const float excess=(b+c-1)*.5f;b-=excess;c-=excess;}
                    float weights[3]={1-b-c,b,c};u32 selectedSurface=0;
                    if(metricChart)
                    {
                        const Vec2 sample=unpackedChartUv(charts[chart],{(texel.x-1)/span,(texel.y-1)/span});
                        float best=1e30f;
                        for(u32 candidate=0;candidate<surfaceCount;++candidate)
                        {
                            float alternate[3]={1.f,0.f,0.f};
                            const float distance=chartWeights(sample,islands[surfaces[candidate].triangle].uv,alternate);
                            if(distance<best){best=distance;selectedSurface=candidate;for(u32 k=0;k<3;++k)weights[k]=alternate[k];}
                            if(best==0)break;
                        }
                    }
                    const Vec3* pos=surfaces[selectedSurface].positions;
                    const Vec3* norm=surfaces[selectedSurface].normals;
                    const Vec3 place=pos[0]*weights[0]+pos[1]*weights[1]+pos[2]*weights[2];
                    Vec3 n=norm[0]*weights[0]+norm[1]*weights[1]+norm[2]*weights[2];
                    if(n.dot(n)<1e-10f)n=(pos[1]-pos[0]).cross(pos[2]-pos[0]);
                    if(n.dot(n)<1e-10f)n={0,1,0};
                    return cachedTexel(texelCache.count()==texelCacheSize?texelCache.begin():nullptr,
                        surfaces[selectedSurface].triangle,weights,[&]()
                    {
                        TexelLighting result{};
                        result.rgb=lightAt(place,n.normalized(),selfShadow?&occlusion:nullptr,surfaces[selectedSurface].triangle,neighbours,uv2?&result.sun:nullptr,directional?result.gradient:nullptr,model&&uv2,expanded);
                        return result;
                    });
                };
                const bool chartAdaptive=antialias||(model&&uv2&&adaptiveIndirectChart(expanded!=nullptr,litIndirect,
                    charts[chart].complexity,directional));
                for(u32 y=0;y<chartH;++y)for(u32 x=0;x<chartW;++x)
                {
                    const auto lit=qualityTexel({static_cast<float>(x),static_cast<float>(y)},sampleLighting,model&&uv2?quality:0u,chartAdaptive,directional,expanded!=nullptr);
                    const Vec3 rgb=lit.rgb;
                    const u32 at=((oy+y)*size+ox+x)*4;
                    pixels[at]=static_cast<u8>(rgb.x*255+.5f);
                    pixels[at+1]=static_cast<u8>(rgb.y*255+.5f);
                    pixels[at+2]=static_cast<u8>(rgb.z*255+.5f);
                    pixels[at+3]=uv2?encodeSunStrength(lit.sun):255;
                    if(directional)for(u32 channel=0;channel<3;++channel)
                    {
                        const u32 offset=at+(channel+1)*bandBytes;
                        pixels[offset]=encodeGradient(lit.gradient[channel].x);
                        pixels[offset+1]=encodeGradient(lit.gradient[channel].y);
                        pixels[offset+2]=encodeGradient(lit.gradient[channel].z);
                        pixels[offset+3]=255;
                    }
                }
            }
            side=size;return true;
        }

        bool mesh(const MeshData& source,const Mat4& world,MeshData& out,const MeshBakeNeighbours* neighbours=nullptr)const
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
                const Vec3 rgb=lightAt(world.transformPoint({vertex.x,vertex.y,vertex.z}),normal,nullptr,~0u,neighbours,nullptr,nullptr,false);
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
