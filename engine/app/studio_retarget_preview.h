#pragma once
#include "app/studio_retarget_draft.h"
#include "base/memory.h"
#include <cmath>
#include <cstring>
#include <stdint.h>

namespace nx
{
    struct StudioRetargetSkeleton
    {
        Vec2 joints[kModelBones]{},center{};
        int parents[kModelBones]{};
        u32 count=0;
        float width=1,height=1;
    };

    // A bounded, copied page of native clip metadata; no asset reference survives a frame.
    struct StudioRetargetClipPage
    {
        struct Row {u32 index=0;std::string name;float duration=0;u32 channels=0;};
        Row rows[6]{};
        u32 count=0,total=0,first=0;
        static bool contains(const char* name,const std::string& query)
        {
            if(query.empty())return true;
            const auto lower=[](unsigned char c){return c>='A'&&c<='Z'?c+('a'-'A'):c;};
            for(const char* start=name;*start;++start)
            {
                size_t n=0;
                while(n<query.size()&&start[n]&&lower(static_cast<unsigned char>(start[n]))==lower(static_cast<unsigned char>(query[n])))++n;
                if(n==query.size())return true;
            }
            return false;
        }
        void refresh(const ModelData& model,u32 requested,bool retargetedOnly,const std::string& query={})
        {
            count=total=0;
            const auto included=[&](const ModelAnimation& clip){return memchr(clip.name,0,sizeof(clip.name))&&(!retargetedOnly||strncmp(clip.name,"RT_",3)==0)&&contains(clip.name,query);};
            for(u32 i=0;i<model.animations.count();++i)if(included(model.animations[i]))++total;
            first=std::min(requested,total>6?total-6:0u);
            u32 filtered=0;
            for(u32 i=0;i<model.animations.count()&&count<6;++i)
            {
                const auto& clip=model.animations[i];
                if(!included(clip))continue;
                if(filtered++<first)continue;
                rows[count++]={i,clip.name,clip.length,clip.count};
            }
        }
        void clear()
        {
            for(auto& row:rows)row=Row{};
            count=total=first=0;
        }
    };

    // Own only the private baked skeleton and channels, never GPU/mesh resources.
    class StudioRetargetPreview : NonCopyable
    {
        // Native allocation and destruction, including on every failed bake.
        // This owner has no dependency on unsupported library headers.
        struct OwnedModel : NonCopyable
        {
            ModelData* ptr=nullptr;
            explicit OwnedModel(ModelData* value=nullptr):ptr(value){}
            ~OwnedModel(){destroy(ptr);}
            explicit operator bool() const{return ptr!=nullptr;}
            ModelData* operator->() const{return ptr;}
            ModelData& operator*() const{return *ptr;}
            void reset(){destroy(ptr);ptr=nullptr;}
            ModelData* release(){auto* value=ptr;ptr=nullptr;return value;}
        };
        OwnedModel m_baked;
        uintptr_t m_target=0,m_source=0;
        u32 m_clip=0,m_sourceFirst=0,m_sourceCount=0;
        std::vector<std::string> m_sourceNames;
        u32 m_rateIndex=2;
        float m_rangeStart=0,m_rangeEnd=0;
        bool validSource(const ModelData& source) const
        {
            if(!ready()||m_source!=identity(source)||!source.bones.count()||
               source.bones.count()>kModelBones||m_clip>=source.animations.count())return false;
            if(source.bones.count()!=m_sourceNames.size()||source.bones.count()!=donor.count)return false;
            for(u32 i=0;i<source.bones.count();++i)
            {
                const auto& bone=source.bones[i];
                if(bone.parent!=donor.parents[i]||!memchr(bone.name,0,sizeof(bone.name))||
                   m_sourceNames[i]!=bone.name)return false;
            }
            const auto& clip=source.animations[m_clip];
            return memchr(clip.name,0,sizeof(clip.name))&&clipName==clip.name&&clip.length==duration&&
                clip.first==m_sourceFirst&&clip.count==m_sourceCount&&
                clip.first<=source.channels.count()&&clip.count<=source.channels.count()-clip.first;
        }
        bool validTarget(const ModelData& target) const
        {
            if(!ready()||m_target!=identity(target)||target.bones.count()!=m_baked->bones.count()||
               !target.bones.count()||target.bones.count()>kModelBones)return false;
            for(u32 i=0;i<target.bones.count();++i)
                if(target.bones[i].parent!=m_baked->bones[i].parent||
                   !memchr(target.bones[i].name,0,sizeof(target.bones[i].name))||
                   strcmp(target.bones[i].name,m_baked->bones[i].name))return false;
            return true;
        }
        static uintptr_t identity(const ModelData& m){return reinterpret_cast<uintptr_t>(&m);}
        static bool finite(const Vec3& v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
    public:
        static bool skeleton(const ModelData& model,int clip,float seconds,StudioRetargetSkeleton& out)
        {
            BonePose pose[kModelBones];Mat4 matrices[kModelBones];
            StudioRetargetSkeleton next;
            if(!model.bones.count()||model.bones.count()>kModelBones)return false;
            const auto project=[](const Vec3& v){return Vec2{v.x-v.z*0.4f,-v.y+(v.x+v.z)*0.15f};};
            model.sample(-1,0,pose);model.place(pose,matrices);
            float minX=0,maxX=0,minY=0,maxY=0;
            for(u32 i=0;i<model.bones.count();++i)
            {
                const auto p=project(matrices[i].transformPoint({}));
                if(!std::isfinite(p.x)||!std::isfinite(p.y))return false;
                if(!i){minX=maxX=p.x;minY=maxY=p.y;}
                else {minX=std::min(minX,p.x);maxX=std::max(maxX,p.x);minY=std::min(minY,p.y);maxY=std::max(maxY,p.y);}
            }
            next.center={(minX+maxX)*0.5f,(minY+maxY)*0.5f};
            next.width=std::max(0.001f,maxX-minX);next.height=std::max(0.001f,maxY-minY);
            if(!std::isfinite(next.width)||!std::isfinite(next.height)||!std::isfinite(next.center.x)||!std::isfinite(next.center.y))return false;
            model.sample(clip,seconds,pose);model.place(pose,matrices);
            next.count=model.bones.count();
            for(u32 i=0;i<next.count;++i)
            {
                next.joints[i]=project(matrices[i].transformPoint({}));next.parents[i]=model.bones[i].parent;
                if(!std::isfinite(next.joints[i].x)||!std::isfinite(next.joints[i].y))return false;
            }
            out=next;return true;
        }
    public:
        StudioRetargetSkeleton donor{},destination{};
        std::string clipName;
        float duration=0,time=0;
        bool playing=false,loop=true;
        bool ready() const {return static_cast<bool>(m_baked);}
        float rate() const
        {
            constexpr float rates[]={0.25f,0.5f,1.f,2.f};
            return rates[m_rateIndex];
        }
        const char* rateLabel() const
        {
            constexpr const char* labels[]={"0.25x","0.5x","1x","2x"};
            return labels[m_rateIndex];
        }
        void cycleRate(){m_rateIndex=(m_rateIndex+1u)%4u;}
        void resetRate(){m_rateIndex=2;}
        float rangeStart() const{return m_rangeStart;}
        float rangeEnd() const{return m_rangeEnd;}
        bool setRangeMark(bool end)
        {
            if(!ready()||!std::isfinite(time)||time<0||time>duration)return false;
            const float start=end?m_rangeStart:time,finish=end?time:m_rangeEnd;
            if(finish-start<0.001f)return false;
            m_rangeStart=start;m_rangeEnd=finish;playing=false;return true;
        }
        void resetRange(){m_rangeStart=0;m_rangeEnd=duration;playing=false;}
        bool togglePlayback(const ModelData& source)
        {
            if(!validSource(source))return false;
            if(playing){playing=false;return true;}
            if(m_rangeEnd<=m_rangeStart)return true;
            if((time<m_rangeStart||time>=m_rangeEnd)&&!seek(source,m_rangeStart))return false;
            playing=true;return true;
        }
        void clear()
        {
            m_baked.reset();m_target=m_source=0;m_clip=m_sourceFirst=m_sourceCount=0;donor={};destination={};
            clipName.clear();m_sourceNames.clear();duration=time=0;resetRange();
        }
        bool matches(const ModelData& target,const ModelData& source,u32 clip) const
        {return m_clip==clip&&validTarget(target)&&validSource(source);}
        bool build(const ModelData& target,const ModelData& source,const StudioRetargetDraft& draft,u32 clip,std::string& error)
        {
            clear();
            if(!draft.ready||draft.destination.size()!=target.bones.count()||draft.source.size()!=source.bones.count()||
               draft.overrides.size()!=draft.destination.size()||clip>=source.animations.count())
            {error="Select a mapped source clip.";return false;}
            ModelBorrowMapping mapping;
            if(!target.inspectBorrowMapping(source,mapping)){error="Invalid skeleton.";return false;}
            std::vector<std::string> pairs;std::vector<const char*> pointers;
            for(size_t i=0;i<draft.destination.size();++i)
            {
                if(draft.destination[i]!=target.bones[static_cast<u32>(i)].name){error="Destination changed.";return false;}
                const int s=draft.overrides[i];
                if(s< -1||s>=static_cast<int>(draft.source.size())){error="Invalid mapping override.";return false;}
                if(s>=0)pairs.push_back(draft.destination[i]+"="+draft.source[static_cast<size_t>(s)]);
            }
            for(size_t i=0;i<draft.source.size();++i)
                if(draft.source[i]!=source.bones[static_cast<u32>(i)].name){error="Source changed.";return false;}
            for(const auto& pair:pairs)pointers.push_back(pair.c_str());
            if(!target.inspectBorrowMapping(source,mapping,pointers.data(),static_cast<u32>(pointers.size()))||mapping.invalidPairs||mapping.matched<3)
            {error="At least three valid bone matches are required.";return false;}
            const auto& a=source.animations[clip];
            if(!memchr(a.name,0,sizeof(a.name))||!a.name[0]||!std::isfinite(a.length)||a.length<0||a.length>120||
               a.first>source.channels.count()||a.count>source.channels.count()-a.first)
            {error="Invalid or over-120-second clip.";return false;}
            for(u32 i=0;i<source.animations.count();++i)
                if(i!=clip&&(!memchr(source.animations[i].name,0,sizeof(a.name))||!strcmp(a.name,source.animations[i].name)))
                {error="Clip name is ambiguous or invalid.";return false;}
            // Conservative worst-case native key storage, including hip translation.
            const size_t steps=static_cast<size_t>(std::ceil(a.length*30.f))+1;
            if(steps*(static_cast<size_t>(mapping.matched)+1)*5*sizeof(float)>8u*1024u*1024u)
            {error="Preview exceeds the 8 MiB key budget.";return false;}
            for(u32 i=0;i<a.count;++i)
            {
                const auto& c=source.channels[a.first+i];
                if(c.path==ModelPath::Shapes)continue;
                if((c.path!=ModelPath::Turn&&c.path!=ModelPath::Place&&c.path!=ModelPath::Size)||
                   c.bone>=source.bones.count()||!c.count||!c.times||!c.values||c.width!=(c.path==ModelPath::Turn?4u:3u))
                {error="Invalid skeletal channel.";return false;}
            }
            if(!finite(target.low)||!finite(target.high)||!finite(source.low)||!finite(source.high))
            {error="Invalid model bounds.";return false;}
            OwnedModel baked(create<ModelData>(MemTag::General));
            if(!baked){error="Preview allocation failed.";return false;}
            baked->low=target.low;baked->high=target.high;
            for(u32 i=0;i<target.bones.count();++i)
                if(!baked->bones.push(target.bones[i])){error="Preview skeleton allocation failed.";return false;}
            if(baked->borrow(source,a.name,"",pointers.data(),static_cast<u32>(pointers.size()))!=1||baked->animations.count()!=1)
            {error="Native retarget bake failed.";return false;}
            StudioRetargetSkeleton left,right;
            if(!skeleton(source,static_cast<int>(clip),0,left)||!skeleton(*baked,0,0,right))
            {error="Invalid evaluated skeleton.";return false;}
            donor=left;destination=right;duration=a.length;clipName=a.name;resetRange();
            m_target=identity(target);m_source=identity(source);m_clip=clip;m_sourceFirst=a.first;m_sourceCount=a.count;
            m_sourceNames=draft.source;m_baked.ptr=baked.release();
            error.clear();return true;
        }
        const ModelData* bakedModel(const ModelData& target) const
        {
            BonePose locals[kModelBones];
            return destinationLocals(target,locals)?m_baked.ptr:nullptr;
        }
        bool sourceLocals(const ModelData& source,BonePose (&out)[kModelBones]) const
        {
            if(!validSource(source))return false;
            source.sample(static_cast<int>(m_clip),time,out);return true;
        }
        bool destinationLocals(const ModelData& target,BonePose (&out)[kModelBones]) const
        {
            if(!validTarget(target))return false;
            m_baked->sample(0,time,out);return true;
        }
        bool seek(const ModelData& source,float seconds)
        {
            if(!validSource(source)||!std::isfinite(seconds))return false;
            const float t=std::clamp(seconds,0.f,duration);
            StudioRetargetSkeleton a,b;
            if(!skeleton(source,static_cast<int>(m_clip),t,a)||!skeleton(*m_baked,0,t,b)){clear();return false;}
            donor=a;destination=b;time=t;return true;
        }
        // Step on the native 30 Hz bake grid, clamped to the exact clip endpoints.
        // A tiny tolerance handles float roundoff when already on a grid sample.
        bool stepFrame(const ModelData& source,bool forward)
        {
            if(!validSource(source))return false;
            const double frame=static_cast<double>(time)*30.0;
            const double next=forward?std::floor(frame+0.0005)+1.0:std::ceil(frame-0.0005)-1.0;
            if(!seek(source,static_cast<float>(next/30.0)))return false;
            playing=false;return true;
        }
        bool advance(const ModelData& source,float seconds)
        {
            if(!validSource(source)||!std::isfinite(seconds)||seconds<0)return false;
            if(!playing)return true;
            if(m_rangeEnd<=m_rangeStart){playing=false;return true;}
            const double start=m_rangeStart,end=m_rangeEnd;
            const double next=std::max(start,static_cast<double>(time))+static_cast<double>(seconds)*rate();
            const float t=loop?static_cast<float>(start+std::fmod(next-start,end-start)):
                static_cast<float>(std::min(next,end));
            if(!loop&&next>=end)playing=false;
            return seek(source,t);
        }
    };

    // Media transport owns only copied pose coordinates, never a model or GPU reference.
    struct StudioMediaClipPreview
    {
        StudioRetargetSkeleton frame{};
        float time=0,duration=0;
        bool playing=false,loop=true;
        uintptr_t modelIdentity=0;
        u32 clip=0,first=0,channels=0;
        std::string name;
        void clear(){*this={};}
        bool matches(const ModelData& model,u32 selected) const
        {
            if(!modelIdentity||modelIdentity!=reinterpret_cast<uintptr_t>(&model)||selected!=clip||
               clip>=model.animations.count()||model.bones.count()!=frame.count)return false;
            const auto& a=model.animations[clip];
            return memchr(a.name,0,sizeof(a.name))&&name==a.name&&a.length==duration&&
                a.first==first&&a.count==channels&&first<=model.channels.count()&&channels<=model.channels.count()-first;
        }
        bool bind(const ModelData& model,u32 selected)
        {
            clear();
            if(selected>=model.animations.count()||!model.bones.count()||model.bones.count()>kModelBones)return false;
            const auto& a=model.animations[selected];
            if(!memchr(a.name,0,sizeof(a.name))||!std::isfinite(a.length)||a.length<0||
               a.first>model.channels.count()||a.count>model.channels.count()-a.first)return false;
            // Validate hierarchy before the native model-space evaluator.
            for(u32 i=0;i<model.bones.count();++i)
            {
                int parent=model.bones[i].parent;
                u32 depth=0;
                while(parent>=0)
                {
                    if(static_cast<u32>(parent)>=model.bones.count()||++depth>=model.bones.count())return false;
                    parent=model.bones[static_cast<u32>(parent)].parent;
                }
                if(parent!= -1)return false;
            }
            for(u32 i=0;i<a.count;++i)
            {
                const auto& ch=model.channels[a.first+i];
                if(ch.path==ModelPath::Shapes)continue; // skeleton view only
                if(ch.bone>=model.bones.count()||!ch.count||!ch.times||!ch.values||
                   (ch.path!=ModelPath::Place&&ch.path!=ModelPath::Turn&&ch.path!=ModelPath::Size)||
                   ch.width!=(ch.path==ModelPath::Turn?4u:3u))return false;
                for(u32 j=0;j<ch.count;++j)
                    if(!std::isfinite(ch.times[j])||(j&&ch.times[j]<ch.times[j-1]))return false;
            }
            if(!StudioRetargetPreview::skeleton(model,static_cast<int>(selected),0,frame))return false;
            modelIdentity=reinterpret_cast<uintptr_t>(&model);clip=selected;first=a.first;channels=a.count;
            name=a.name;duration=a.length;return true;
        }
        bool seek(const ModelData& model,float seconds)
        {
            if(!matches(model,clip)||!std::isfinite(seconds))return false;
            const float next=std::clamp(seconds,0.f,duration);
            if(!StudioRetargetPreview::skeleton(model,static_cast<int>(clip),next,frame)){clear();return false;}
            time=next;return true;
        }
        bool toggle(const ModelData& model)
        {
            if(!matches(model,clip))return false;
            if(playing){playing=false;return true;}
            if(duration<=0)return true;
            if(time>=duration&&!seek(model,0))return false;
            playing=true;return true;
        }
        bool advance(const ModelData& model,float dt)
        {
            if(!matches(model,clip)||!std::isfinite(dt)||dt<0)return false;
            if(!playing||duration<=0)return true;
            const double next=static_cast<double>(time)+dt;
            if(!loop&&next>=duration)playing=false;
            return seek(model,loop?static_cast<float>(std::fmod(next,duration)):
                static_cast<float>(std::min(next,static_cast<double>(duration))));
        }
    };
}
