#pragma once

#include "assets/geometry.h"
#include "base/baked_geometry.h"
#include <math.h>

namespace nx
{
    // Low-memory, single-pass textured plane lighting. The skin's original
    // UVs stay intact; interpolate the offline bake at a bounded grid of
    // vertices, using the same winding and UV convention as MeshData::plane.
    inline bool appendBakedSurface(const u8* rgba,u32 side,unsigned face,MeshData& mesh)
    {
        if(!rgba||(side!=16&&side!=32))return false;
        if(face>6)return false;
        const u32 squares=side/2, stride=squares+1,first=mesh.vertices.count();
        if(!mesh.vertices.reserve(first+stride*stride)||!mesh.indices.reserve(mesh.indices.count()+squares*squares*6))return false;
        const auto sample=[&](float u,float v,u32 channel)
        {
            const float x=fminf(static_cast<float>(side-1),fmaxf(0.f,u*static_cast<float>(side)-0.5f));
            const float y=fminf(static_cast<float>(side-1),fmaxf(0.f,v*static_cast<float>(side)-0.5f));
            const u32 ix=static_cast<u32>(x),iy=static_cast<u32>(y);
            const u32 nx=ix+1<side?ix+1:ix,ny=iy+1<side?iy+1:iy;
            const float fx=x-static_cast<float>(ix),fy=y-static_cast<float>(iy);
            const float a=rgba[(iy*side+ix)*4+channel]*(1.f-fx)+rgba[(iy*side+nx)*4+channel]*fx;
            const float b=rgba[(ny*side+ix)*4+channel]*(1.f-fx)+rgba[(ny*side+nx)*4+channel]*fx;
            return (a*(1.f-fy)+b*fy)/255.f;
        };
        for(u32 y=0;y<=squares;++y)for(u32 x=0;x<=squares;++x)
        {
            const float u=static_cast<float>(x)/static_cast<float>(squares),v=static_cast<float>(y)/static_cast<float>(squares);
            if(!mesh.vertex(bakedGeometry::point(face,u,v),bakedGeometry::normal(face),{sample(u,v,0),sample(u,v,1),sample(u,v,2),1},u,v))return false;
        }
        for(u32 y=0;y<squares;++y)for(u32 x=0;x<squares;++x)
        {
            const u32 a=first+y*stride+x,b=a+stride;
            if(!mesh.triangle(a,b,b+1)||!mesh.triangle(a,b+1,a+1))return false;
        }
        return true;
    }
    inline bool bakedSurfaceMesh(const u8* rgba,u32 side,MeshData& mesh)
    {
        mesh.clear();return appendBakedSurface(rgba,side,6,mesh);
    }
}
