#pragma once
#include "gpu/gpu.h"
#include <math.h>
namespace nx::reflectionProbe
{
    constexpr u32 side=64, width=256, height=128;
    constexpr u32 faceBytes=side*side*4, panoramaBytes=width*height*4;
    inline Vec3 forward(u32 face)
    {
        const Vec3 axes[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        return axes[face];
    }
    inline Vec3 up(u32 face) {return face==2?Vec3(0,0,-1):face==3?Vec3(0,0,1):Vec3(0,1,0);}
    inline u32 faceOf(const Vec3& d)
    {
        const float x=fabsf(d.x),y=fabsf(d.y),z=fabsf(d.z);
        return x>=y&&x>=z?(d.x>=0?0u:1u):y>=z?(d.y>=0?2u:3u):(d.z>=0?4u:5u);
    }
    inline u32 sample(const Vec3& d)
    {
        const u32 face=faceOf(d);
        const Vec3 f=forward(face),right=f.cross(up(face)),vertical=right.cross(f);
        const float distance=fmaxf(0.00001f,d.dot(f));
        const float x=0.5f+0.5f*d.dot(right)/distance,y=0.5f-0.5f*d.dot(vertical)/distance;
        const u32 ix=static_cast<u32>(fminf(static_cast<float>(side-1),fmaxf(0,x*side)));
        const u32 iy=static_cast<u32>(fminf(static_cast<float>(side-1),fmaxf(0,y*side)));
        return face*faceBytes+(iy*side+ix)*4;
    }
    // Match the existing physical-material sky sampler's longitude convention.
    inline Vec3 direction(u32 x,u32 y)
    {
        constexpr float pi=3.14159265359f;
        const float longitude=(static_cast<float>(x)+0.5f)/width*2*pi;
        const float latitude=(static_cast<float>(y)+0.5f)/height*pi;
        return {-cosf(longitude)*sinf(latitude),cosf(latitude),-sinf(longitude)*sinf(latitude)};
    }
    inline void assemble(const u8* faces,u8* panorama,gpu::Color& sky,gpu::Color& ground)
    {
        float sum[2][3]={},weights[2]={};
        for(u32 y=0;y<height;++y)for(u32 x=0;x<width;++x)
        {
            const Vec3 d=direction(x,y);const u32 at=sample(d),out=(y*width+x)*4;
            const u32 half=y<height/2?0u:1u;
            // Solid-angle and cosine weighted hemispheric ambient estimate.
            const float weight=fabsf(d.y)*sqrtf(fmaxf(0,1-d.y*d.y));
            for(u32 channel=0;channel<3;++channel){panorama[out+channel]=faces[at+channel];sum[half][channel]+=weight*faces[at+channel]/255.f;}
            panorama[out+3]=255;weights[half]+=weight;
        }
        sky={sum[0][0]/weights[0],sum[0][1]/weights[0],sum[0][2]/weights[0],1};
        ground={sum[1][0]/weights[1],sum[1][1]/weights[1],sum[1][2]/weights[1],1};
    }
}
