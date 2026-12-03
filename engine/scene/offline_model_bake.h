#pragma once
#include "scene/model_bake.h"
#include <string>
#include <string.h>

namespace nx
{
    // Portable, bounded exported data. No GPU resources or pointers on disk.
    // All supported targets are little endian; encode scalar words explicitly.
    struct OfflineModelBake
    {
        static constexpr u32 magic=0x314c4d42u,version=1,headerBytes=4*8+16*4+8;
        static constexpr size_t maxBytes=headerBytes+ModelBake::maxVertices*3+
            ModelBake::maxAtlasTriangles*3*8+ModelBake::maxAtlasSide*ModelBake::maxAtlasSide*4;
        static u64 hash(const void* data,size_t bytes,u64 h=14695981039346656037ull)
        {
            const auto* p=static_cast<const u8*>(data);
            for(size_t i=0;i<bytes;++i){h^=p[i];h*=1099511628211ull;}
            return h;
        }
        static u64 geometry(const ModelData& model)
        {
            const auto& mesh=model.mesh;
            u64 h=hash(mesh.vertices.begin(),mesh.vertices.count()*sizeof(gpu::MeshVertex));
            h=hash(mesh.indices.begin(),mesh.indices.count()*sizeof(u16),h);
            for(const auto& part:model.parts)
            {
                h=hash(part.first,sizeof(part.first),h);h=hash(part.count,sizeof(part.count),h);
            }
            return h;
        }
        static void put(std::string& bytes,u32 v)
        {for(u32 i=0;i<4;++i)bytes.push_back(static_cast<char>((v>>(i*8))&255));}
        static u32 get(const u8* p)
        {return static_cast<u32>(p[0])|(static_cast<u32>(p[1])<<8)|(static_cast<u32>(p[2])<<16)|(static_cast<u32>(p[3])<<24);}
        static void putFloat(std::string& bytes,float v)
        {u32 bits;memcpy(&bits,&v,4);put(bytes,bits);}
        static float getFloat(const u8* p)
        {const u32 bits=get(p);float v;memcpy(&v,&bits,4);return v;}
        static bool validName(const char* name)
        {
            if(!name||strncmp(name,"bp-lightmap-",12)!=0)return false;
            const char* p=name+12;u32 digits=0;
            while(*p>='0'&&*p<='9'){++p;++digits;}
            return digits>0&&digits<=8&&strcmp(p,".bin")==0;
        }
        static bool encode(const ModelBake& recipe,const ModelData& model,const Mat4& world,std::string& result,const MeshBakeNeighbours* neighbours=nullptr)
        {
            const bool diffuse=recipe.eligible(model,false);
            const bool canAtlas=recipe.atlasEligible(model,true,false);
            if(!diffuse&&!canAtlas)return false;
            MeshData vertices,atlas;
            if(diffuse&&!recipe.mesh(model.mesh,world,vertices,neighbours))return false;
            GrowArray<u8,MemTag::General> pixels;
            GrowArray<gpu::LightmapUv,MemTag::General> uv;
            u32 side=0;
            if(canAtlas&&!recipe.atlas(model.mesh,world,atlas,pixels,side,&uv,&model,neighbours))
            {side=0;uv.clear();pixels.clear();}
            if(!side){if(!diffuse)return false;uv.clear();pixels.clear();}
            // Preserve the file layout. Complex materials carry original
            // colours in the unused vertex section and must never use it as a bake.
            const auto& fallback=diffuse?vertices.vertices:model.mesh.vertices;
            std::string payload;
            payload.reserve(fallback.count()*3+uv.count()*8+pixels.count());
            for(const auto& v:fallback)
            {payload.push_back(static_cast<char>(v.r));payload.push_back(static_cast<char>(v.g));payload.push_back(static_cast<char>(v.b));}
            for(const auto& t:uv){putFloat(payload,t.u);putFloat(payload,t.v);}
            if(pixels.count())payload.append(reinterpret_cast<const char*>(pixels.begin()),pixels.count());
            const u64 fingerprint=geometry(model),checksum=hash(payload.data(),payload.size());
            std::string bytes;
            put(bytes,magic);put(bytes,version);put(bytes,model.mesh.vertices.count());put(bytes,model.mesh.indices.count());
            put(bytes,side);put(bytes,uv.count());put(bytes,static_cast<u32>(fingerprint));put(bytes,static_cast<u32>(fingerprint>>32));
            for(float v:world.m)putFloat(bytes,v);
            put(bytes,static_cast<u32>(checksum));put(bytes,static_cast<u32>(checksum>>32));
            bytes+=payload;
            if(bytes.size()>maxBytes)return false;
            result.swap(bytes);return true;
        }
        static bool decode(const u8* bytes,size_t length,const ModelData& model,const Mat4& world,
            bool wantAtlas,bool separate,MeshData& out,GrowArray<u8,MemTag::General>& pixels,
            GrowArray<gpu::LightmapUv,MemTag::General>& uv,u32& side)
        {
            side=0;out.clear();pixels.clear();uv.clear();
            if(!bytes||length<headerBytes||length>maxBytes||get(bytes)!=magic||get(bytes+4)!=version)return false;
            const auto& source=model.mesh;
            const u32 vc=get(bytes+8),ic=get(bytes+12),size=get(bytes+16),uc=get(bytes+20);
            if(!vc||vc>ModelBake::maxVertices||vc!=source.vertices.count()||!ic||ic>ModelBake::maxIndices||ic!=source.indices.count())return false;
            if(size?(size<8||size>ModelBake::maxAtlasSide||(size&(size-1))||uc!=ic||ic%3||ic/3>ModelBake::maxAtlasTriangles):uc!=0)return false;
            const size_t payloadBytes=static_cast<size_t>(vc)*3+static_cast<size_t>(uc)*8+static_cast<size_t>(size)*size*4;
            if(length!=headerBytes+payloadBytes)return false;
            const u64 fingerprint=static_cast<u64>(get(bytes+24))|(static_cast<u64>(get(bytes+28))<<32);
            if(fingerprint!=geometry(model))return false;
            for(u32 i=0;i<16;++i)
            {
                const float baked=getFloat(bytes+32+i*4);
                if(!(fabsf(baked-world.m[i])<=.00001f))return false;
            }
            const auto* body=bytes+headerBytes;
            const u64 checksum=static_cast<u64>(get(bytes+96))|(static_cast<u64>(get(bytes+100))<<32);
            if(checksum!=hash(body,payloadBytes))return false;
            for(u16 index:source.indices)if(index>=vc)return false;
            const bool atlas=wantAtlas&&size;
            // An atlas-only PBR material must not silently become unlit
            // vertex colour on an unsupported device or failed atlas upload.
            ModelBake eligibility;
            if(atlas?!eligibility.atlasEligible(model,separate,false):!eligibility.eligible(model,false))return false;
            const u32 count=atlas?ic:vc;
            if(!out.vertices.reserve(count)||!out.indices.reserve(ic))return false;
            if(atlas)
            {
                const auto* coords=body+vc*3;
                if((separate&&!uv.reserve(ic))||!pixels.reserve(size*size*4))return false;
                for(u32 i=0;i<ic;++i)
                {
                    auto v=source.vertices[source.indices[i]];
                    const gpu::LightmapUv t{getFloat(coords+i*8),getFloat(coords+i*8+4)};
                    if(!(t.u>0&&t.u<1&&t.v>0&&t.v<1))return false;
                    if(separate){if(!uv.push(t))return false;}else{v.u=t.u;v.v=t.v;}
                    if(!out.vertices.push(v)||!out.indices.push(static_cast<u16>(i)))return false;
                }
                pixels.resize(size*size*4);memcpy(pixels.begin(),coords+uc*8,pixels.count());
                side=size;
            }
            else
            {
                for(u32 i=0;i<vc;++i)
                {
                    auto v=source.vertices[i];v.r=body[i*3];v.g=body[i*3+1];v.b=body[i*3+2];
                    if(!out.vertices.push(v))return false;
                }
                for(u16 index:source.indices)if(!out.indices.push(index))return false;
            }
            return true;
        }
    };
}
