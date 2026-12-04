#pragma once
#include "gpu/gpu.h"
#include <math.h>
namespace nx::reflectionProbe
{
    constexpr u32 side=64, width=256, height=128;
    constexpr u32 faceBytes=side*side*4, panoramaBytes=width*height*4;
    // Zero is static. Dynamic probes are opt-in and wait until the previous
    // capture (or failed attempt) has finished before scheduling another.
    inline bool refreshDue(bool attempted,float seconds,float now,float last)
    {return !attempted||(seconds>0&&now-last>=seconds);}
    constexpr u32 blendSteps=16;
    inline float influence(float distanceSquared,float radius)
    {
        if(!(radius>0)||distanceSquared>=radius*radius)return 0;
        const float linear=1.f-sqrtf(fmaxf(0,distanceSquared))/radius;
        return linear*linear;
    }
    // CPU reference for the raster shader. Fade to the continuous camera
    // ratio at the edge of both spheres rather than divide by tiny weights.
    inline float surfaceBlend(Vec3 place,Vec3 first,float firstRadius,Vec3 second,float secondRadius,float fallback)
    {
        const Vec3 a=place-first,b=place-second;
        const float wa=influence(a.dot(a),firstRadius),wb=influence(b.dot(b),secondRadius);
        const float sum=wa+wb;
        fallback=fminf(1,fmaxf(0,fallback));
        if(sum<=0)return fallback;
        const float coverage=fminf(1,sum*1000.f);
        return fallback+(wb/sum-fallback)*coverage;
    }
    inline u32 blendStep(float first,float second)
    {
        const float sum=first+second;
        return sum>0?static_cast<u32>(fminf(static_cast<float>(blendSteps),fmaxf(0,second/sum*static_cast<float>(blendSteps)+.5f))):0;
    }
    inline void blendPanorama(const u8* first,const u8* second,u8* out,u32 step)
    {
        if(step>blendSteps)step=blendSteps;
        for(u32 i=0;i<panoramaBytes;i+=4)
        {
            for(u32 channel=0;channel<3;++channel)
                out[i+channel]=static_cast<u8>((first[i+channel]*(blendSteps-step)+second[i+channel]*step+blendSteps/2)/blendSteps);
            out[i+3]=255;
        }
    }
    // Float targets store four components per pixel, as the byte path does.
    // Keep HDR samples in linear light; never clamp them to display white.
    inline float radiance(float v){return v>0?fminf(v,65504.f):0.f;}
    inline void blendHdr(const float* first,const float* second,float* out,u32 step)
    {
        if(step>blendSteps)step=blendSteps;
        const float t=static_cast<float>(step)/blendSteps;
        for(u32 i=0;i<panoramaBytes;i+=4)
        {
            for(u32 c=0;c<3;++c)out[i+c]=radiance(first[i+c])*(1-t)+radiance(second[i+c])*t;
            out[i+3]=1;
        }
    }
    // Half-float probe storage is supported on more raster devices than
    // RGBA32F. Convert nonnegative finite radiance without display clipping.
    inline u16 encodeHalf(float value)
    {
        value=radiance(value);
        if(value<0.00006103515625f)return static_cast<u16>(floorf(value*16777216.f+.5f));
        int exponent=0;const float fraction=frexpf(value,&exponent);
        u32 mantissa=static_cast<u32>(floorf((fraction*2.f-1.f)*1024.f+.5f));
        u32 biased=static_cast<u32>(exponent+14);
        if(mantissa==1024){mantissa=0;++biased;}
        return static_cast<u16>(biased>=31?0x7bffu:(biased<<10)|mantissa);
    }
    inline float decodeHalf(u16 bits)
    {
        if(bits&0x8000u)return 0;
        const u32 exponent=(bits>>10)&31u,mantissa=bits&1023u;
        if(exponent==31)return mantissa?0.f:65504.f;
        if(!exponent)return static_cast<float>(mantissa)/16777216.f;
        return ldexpf(1.f+static_cast<float>(mantissa)/1024.f,static_cast<int>(exponent)-15);
    }
    // Spherical panorama mip filter. A four-tap tent spans the periodic
    // longitude seam; taps crossing a pole reflect latitude and rotate
    // longitude by half a turn. Weight rows by their spherical solid angle.
    inline u32 mipDimension(u32 n){return n>1?n/2:1;}
    inline u32 mipCount(u32 w,u32 h)
    {
        u32 levels=1;while(w>1||h>1){w=mipDimension(w);h=mipDimension(h);++levels;}return levels;
    }
    inline size_t mipComponents(u32 w,u32 h)
    {
        size_t total=0;
        while(true){total+=static_cast<size_t>(w)*h*4;if(w==1&&h==1)return total;w=mipDimension(w);h=mipDimension(h);}
    }
    inline u32 sphereTap(int x,int y,u32 w,u32 h)
    {
        const int wi=static_cast<int>(w),hi=static_cast<int>(h);
        // The filter footprint is at most two taps outside a pole.
        while(y<0||y>=hi)
        {
            y=y<0?-y-1:2*hi-y-1;x+=wi/2;
        }
        x%=wi;if(x<0)x+=wi;
        return (static_cast<u32>(y)*w+static_cast<u32>(x))*4;
    }
    template<class T> inline void filterMip(const T* input,u32 w,u32 h,T* output)
    {
        constexpr float pi=3.14159265359f;
        constexpr float kernel[]={1,3,3,1};
        const u32 nw=mipDimension(w),nh=mipDimension(h);
        for(u32 y=0;y<nh;++y)
        {
            float rowWeight[4]={};
            for(int ky=0;ky<4;++ky)
            {
                const int sy=static_cast<int>(y*2)+ky-1;
                const u32 row=sphereTap(0,sy,w,h)/(w*4);
                rowWeight[ky]=kernel[ky]*sinf(pi*(static_cast<float>(row)+.5f)/static_cast<float>(h));
            }
            for(u32 x=0;x<nw;++x)
            {
                float rgb[3]={},total=0;
                for(int ky=0;ky<4;++ky)for(int kx=0;kx<4;++kx)
                {
                    const u32 at=sphereTap(static_cast<int>(x*2)+kx-1,static_cast<int>(y*2)+ky-1,w,h);
                    const float weight=rowWeight[ky]*kernel[kx];
                    for(u32 c=0;c<3;++c)rgb[c]+=weight*static_cast<float>(input[at+c]);
                    total+=weight;
                }
                const u32 out=(y*nw+x)*4;
                for(u32 c=0;c<3;++c)
                {
                    const float average=rgb[c]/fmaxf(total,1e-10f);
                    if constexpr(sizeof(T)==1)output[out+c]=static_cast<T>(fminf(255.f,fmaxf(0.f,average+.5f)));
                    else output[out+c]=static_cast<T>(radiance(average));
                }
                output[out+3]=static_cast<T>(sizeof(T)==1?255:1);
            }
        }
    }
    // Bounded split-sum style GGX prefilter for captured panoramas. The
    // material shaders address the chain with roughness * last mip.
    // Keep the finest downsample seam-aware, use that same source for every
    // coarser lobe (never recursively convolve previously roughened images).
    struct PanoramaTap
    {
        int x=0,y=0;
        float fx=0,fy=0;
    };
    inline PanoramaTap panoramaTap(u32 w,u32 h,Vec3 way)
    {
        constexpr float pi=3.14159265359f;
        float longitude=atan2f(-way.z,-way.x);
        if(longitude<0)longitude+=2*pi;
        const float x=longitude/(2*pi)*static_cast<float>(w)-.5f;
        const float y=acosf(fminf(1.f,fmaxf(-1.f,way.y)))/pi*static_cast<float>(h)-.5f;
        const int ix=static_cast<int>(floorf(x)),iy=static_cast<int>(floorf(y));
        return {ix,iy,x-static_cast<float>(ix),y-static_cast<float>(iy)};
    }
    template<class T> inline void samplePanoramaTap(const T* pixels,u32 w,u32 h,PanoramaTap tap,int longitudeShift,float (&rgb)[3])
    {
        const int ix=tap.x+longitudeShift,iy=tap.y;
        const float fx=tap.fx,fy=tap.fy;
        const u32 a=sphereTap(ix,iy,w,h),b=sphereTap(ix+1,iy,w,h);
        const u32 c=sphereTap(ix,iy+1,w,h),d=sphereTap(ix+1,iy+1,w,h);
        for(u32 ch=0;ch<3;++ch)
        {
            const float top=static_cast<float>(pixels[a+ch])*(1-fx)+static_cast<float>(pixels[b+ch])*fx;
            const float bottom=static_cast<float>(pixels[c+ch])*(1-fx)+static_cast<float>(pixels[d+ch])*fx;
            rgb[ch]=top*(1-fy)+bottom*fy;
        }
    }
    template<class T> inline void samplePanorama(const T* pixels,u32 w,u32 h,Vec3 way,float (&rgb)[3])
    {
        samplePanoramaTap(pixels,w,h,panoramaTap(w,h,way),0,rgb);
    }
    template<class T> inline T filteredComponent(float value)
    {
        if constexpr(sizeof(T)==1)return static_cast<T>(fminf(255.f,fmaxf(0.f,value+.5f)));
        else return static_cast<T>(radiance(value));
    }
    template<class T> inline void filterRoughnessMip(const T* base,u32 baseW,u32 baseH,const T* previous,u32 w,u32 h,T* output,u32 level,u32 levels,bool reuseLongitude=true)
    {
        constexpr float pi=3.14159265359f;
        const u32 nw=mipDimension(w),nh=mipDimension(h);
        if(nw==1&&nh==1)
        {
            // The final mip represents a direction-independent spherical mean,
            // not an arbitrary longitude or pole-biased recursive reduction.
            double sums[3]={},total=0;
            for(u32 y=0;y<baseH;++y)
            {
                const double weight=sin(pi*(static_cast<double>(y)+.5)/baseH);
                for(u32 x=0;x<baseW;++x)
                {
                    const auto at=(y*baseW+x)*4;
                    for(u32 ch=0;ch<3;++ch)sums[ch]+=weight*static_cast<double>(base[at+ch]);
                    total+=weight;
                }
            }
            for(u32 ch=0;ch<3;++ch)output[ch]=filteredComponent<T>(static_cast<float>(sums[ch]/total));
            output[3]=static_cast<T>(sizeof(T)==1?255:1);return;
        }
        if(level<=1||levels<=2){filterMip(previous,w,h,output);return;}
        const auto* source=base+static_cast<size_t>(baseW)*baseH*4;
        const u32 sw=mipDimension(baseW),sh=mipDimension(baseH);
        const float rough=static_cast<float>(level)/static_cast<float>(levels-1);
        const float alpha=rough*rough,alpha2=alpha*alpha;
        constexpr u32 samples=24;
        struct Tap{float x,y,z;};
        Tap taps[samples]={};
        float total=0;
        for(u32 i=0;i<samples;++i)
        {
            // Stratified GGX half-vector elevation and golden-angle azimuth.
            const float xi=(static_cast<float>(i)+.5f)/samples;
            const float cos2=(1-xi)/(1+(alpha2-1)*xi);
            const float z=2*cos2-1;
            if(z<=0)continue; // below the reflecting hemisphere
            const float radial=2*sqrtf(fmaxf(0,cos2*(1-cos2)));
            const float phi=static_cast<float>(i)*2.39996323f;
            taps[i]={radial*cosf(phi),radial*sinf(phi),z};total+=z;
        }
        for(u32 y=0;y<nh;++y)
        {
            const float latitude=(static_cast<float>(y)+.5f)/static_cast<float>(nh)*pi;
            const float sy=sinf(latitude),cy=cosf(latitude);
            // At a fixed latitude every GGX lobe rotates rigidly around Y.
            // For the power-of-two chains used by the GPU backends, moving
            // one output column shifts the source by an integer number of
            // texels. Reuse angular coordinates and bilinear fractions.
            const bool reuse=reuseLongitude&&sw%nw==0;
            const int stride=static_cast<int>(sw/nw);
            PanoramaTap row[samples]={};
            if(reuse)
            {
                const float longitude=pi/static_cast<float>(nw);
                const float sl=sinf(longitude),cl=cosf(longitude);
                const Vec3 n(-cl*sy,cy,-sl*sy),tangent(sl,0,-cl),bitangent=n.cross(tangent);
                for(u32 i=0;i<samples;++i)if(taps[i].z>0)
                {
                    const auto& tap=taps[i];
                    row[i]=panoramaTap(sw,sh,n*tap.z+tangent*tap.x+bitangent*tap.y);
                }
            }
            for(u32 x=0;x<nw;++x)
            {
                Vec3 n,tangent,bitangent;
                if(!reuse)
                {
                    const float longitude=(static_cast<float>(x)+.5f)/static_cast<float>(nw)*2*pi;
                    const float sl=sinf(longitude),cl=cosf(longitude);
                    n=Vec3(-cl*sy,cy,-sl*sy);tangent=Vec3(sl,0,-cl);bitangent=n.cross(tangent);
                }
                const int shift=static_cast<int>(x)*stride;
                float sum[3]={};
                for(u32 i=0;i<samples;++i)if(taps[i].z>0)
                {
                    const auto& tap=taps[i];
                    float rgb[3];
                    if(reuse)samplePanoramaTap(source,sw,sh,row[i],shift,rgb);
                    else samplePanorama(source,sw,sh,n*tap.z+tangent*tap.x+bitangent*tap.y,rgb);
                    for(u32 ch=0;ch<3;++ch)sum[ch]+=rgb[ch]*tap.z;
                }
                const u32 at=(y*nw+x)*4;
                for(u32 ch=0;ch<3;++ch)output[at+ch]=filteredComponent<T>(sum[ch]/total);
                output[at+3]=static_cast<T>(sizeof(T)==1?255:1);
            }
        }
    }
    // CPU reference for the material shaders' box exit calculation.
    inline Vec3 projectedDirection(const Vec3& place,const Vec3& way,const Vec3& center,const Vec3& halfSize)
    {
        const Vec3 local=place-center;
        if(halfSize.x<=0||halfSize.y<=0||halfSize.z<=0||fabsf(local.x)>halfSize.x||fabsf(local.y)>halfSize.y||fabsf(local.z)>halfSize.z)return way;
        const float pos[]={local.x,local.y,local.z},dir[]={way.x,way.y,way.z},half[]={halfSize.x,halfSize.y,halfSize.z};
        float reach=1e20f;
        for(unsigned i=0;i<3;++i)if(fabsf(dir[i])>1e-6f)
            reach=fminf(reach,((dir[i]>0?half[i]:-half[i])-pos[i])/dir[i]);
        if(reach<0||reach>=1e19f)return way;
        const Vec3 projected=local+way*reach;
        return projected.dot(projected)>1e-10f?projected.normalized():way;
    }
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
    // Bilinear reconstruction across cube edges. Out-of-face taps are
    // reprojected onto the adjacent face rather than clamped to the edge.
    inline u32 filterTap(u32 face,int x,int y)
    {
        if(x>=0&&y>=0&&x<static_cast<int>(side)&&y<static_cast<int>(side))
            return face*faceBytes+(static_cast<u32>(y)*side+static_cast<u32>(x))*4;
        const Vec3 f=forward(face),right=f.cross(up(face)),vertical=right.cross(f);
        const float u=2.f*(static_cast<float>(x)+0.5f)/static_cast<float>(side)-1.f;
        const float v=1.f-2.f*(static_cast<float>(y)+0.5f)/static_cast<float>(side);
        return sample(f+right*u+vertical*v);
    }
    inline void filtered(const u8* faces,const Vec3& d,u8* rgb)
    {
        const u32 face=faceOf(d);
        const Vec3 f=forward(face),right=f.cross(up(face)),vertical=right.cross(f);
        const float distance=fmaxf(0.00001f,d.dot(f));
        const float x=(0.5f+0.5f*d.dot(right)/distance)*static_cast<float>(side)-0.5f;
        const float y=(0.5f-0.5f*d.dot(vertical)/distance)*static_cast<float>(side)-0.5f;
        const int ix=static_cast<int>(floorf(x)),iy=static_cast<int>(floorf(y));
        const float fx=x-static_cast<float>(ix),fy=y-static_cast<float>(iy);
        const u32 a=filterTap(face,ix,iy),b=filterTap(face,ix+1,iy);
        const u32 c=filterTap(face,ix,iy+1),e=filterTap(face,ix+1,iy+1);
        for(u32 channel=0;channel<3;++channel)
        {
            const float top=faces[a+channel]*(1.f-fx)+faces[b+channel]*fx;
            const float bottom=faces[c+channel]*(1.f-fx)+faces[e+channel]*fx;
            rgb[channel]=static_cast<u8>(fminf(255.f,fmaxf(0.f,top*(1.f-fy)+bottom*fy+0.5f)));
        }
    }
    inline void filteredHdr(const float* faces,const Vec3& d,float* rgb)
    {
        const u32 face=faceOf(d);
        const Vec3 f=forward(face),right=f.cross(up(face)),vertical=right.cross(f);
        const float distance=fmaxf(.00001f,d.dot(f));
        const float x=(.5f+.5f*d.dot(right)/distance)*side-.5f;
        const float y=(.5f-.5f*d.dot(vertical)/distance)*side-.5f;
        const int ix=static_cast<int>(floorf(x)),iy=static_cast<int>(floorf(y));
        const float fx=x-static_cast<float>(ix),fy=y-static_cast<float>(iy);
        const u32 a=filterTap(face,ix,iy),b=filterTap(face,ix+1,iy),c=filterTap(face,ix,iy+1),e=filterTap(face,ix+1,iy+1);
        for(u32 ch=0;ch<3;++ch)
            rgb[ch]=(radiance(faces[a+ch])*(1-fx)+radiance(faces[b+ch])*fx)*(1-fy)+
                    (radiance(faces[c+ch])*(1-fx)+radiance(faces[e+ch])*fx)*fy;
    }
    // Match the existing physical-material sky sampler's longitude convention.
    inline Vec3 direction(u32 x,u32 y)
    {
        constexpr float pi=3.14159265359f;
        const float longitude=(static_cast<float>(x)+0.5f)/width*2*pi;
        const float latitude=(static_cast<float>(y)+0.5f)/height*pi;
        return {-cosf(longitude)*sinf(latitude),cosf(latitude),-sinf(longitude)*sinf(latitude)};
    }
    // Longitude and latitude are separable; compute each axis once per
    // assembly, not four transcendental calls for every output texel.
    // Keep the original reconstruction and accumulation order for both formats.
    template<class T> inline void assemblePanorama(const T* faces,T* panorama,gpu::Color& sky,gpu::Color& ground)
    {
        constexpr float pi=3.14159265359f;
        float longitudeCos[width],longitudeSin[width];
        for(u32 x=0;x<width;++x)
        {
            const float longitude=(static_cast<float>(x)+0.5f)/width*2*pi;
            longitudeCos[x]=cosf(longitude);longitudeSin[x]=sinf(longitude);
        }
        float sums[2][3]={},weights[2]={};
        for(u32 y=0;y<height;++y)
        {
            const float latitude=(static_cast<float>(y)+0.5f)/height*pi;
            const float sy=sinf(latitude),cy=cosf(latitude);
            const float weight=fabsf(cy)*sqrtf(fmaxf(0,1-cy*cy));
            const u32 half=y<height/2?0u:1u;
            for(u32 x=0;x<width;++x)
            {
                const Vec3 d(-longitudeCos[x]*sy,cy,-longitudeSin[x]*sy);
                const u32 at=(y*width+x)*4;
                if constexpr(sizeof(T)==1)
                {
                    filtered(faces,d,panorama+at);
                    for(u32 c=0;c<3;++c)sums[half][c]+=weight*panorama[at+c]/255.f;
                    panorama[at+3]=255;
                }
                else
                {
                    filteredHdr(faces,d,panorama+at);
                    for(u32 c=0;c<3;++c)sums[half][c]+=weight*panorama[at+c];
                    panorama[at+3]=1;
                }
                weights[half]+=weight;
            }
        }
        sky={sums[0][0]/weights[0],sums[0][1]/weights[0],sums[0][2]/weights[0],1};
        ground={sums[1][0]/weights[1],sums[1][1]/weights[1],sums[1][2]/weights[1],1};
    }
    inline void assembleHdr(const float* faces,float* panorama,gpu::Color& sky,gpu::Color& ground)
    {
        assemblePanorama(faces,panorama,sky,ground);
    }
    inline void assemble(const u8* faces,u8* panorama,gpu::Color& sky,gpu::Color& ground)
    {
        assemblePanorama(faces,panorama,sky,ground);
    }
}
