#pragma once
#include "assets/model.h"
#include "scene/two_bone_ik.h"
#include "tools/blueprint/pose_graph.h"
#include <algorithm>

namespace nx
{
    // Bind clip names once per model. The evaluation loop holds no strings and
    // performs no allocations, script calls, time advancement or World mutations.
    struct BoundPoseStep
    {
        PoseGraphKind kind=PoseGraphKind::Rest;
        int a=-1,b=-1,dest=-1,clip=-1;
        float weight=0.5f,length=0;
        bool mask[kModelBones]{};
        int weightParameter=-1;
        PoseClipTiming timing=PoseClipTiming::Synchronized;
        float clipRate=1;
        std::string nodeId{};
        TwoBoneIKChain ikChain{};
        Vec3 ikTarget{},ikPole{},ikAuthoredPole{};
        bool ikWorld=false,ikSuspended=false;
        bool ikGroundMode=false,ikGroundLocked=false;
        u32 ikGroundEntity=0;
        Vec3 ikGroundAnchor{};
        bool ikGroundAnchorValid=false;
        float ikGroundBlend=1;
        float ikGroundDrop=0;
        bool ikGroundSampled=false,ikGroundNormalValid=false;
        Vec3 ikGroundNormal{0,1,0},ikSoleAxis{0,1,0};
        float ikAlignWeight=0,ikAlignMax=45;
        float ikHeightResponse=0,ikNormalResponse=0,ikHeightLag=0.1f;
        float ikMinBend=0,ikMaxBend=180;
    };
    struct BoundPoseGraph
    {
        const ModelData* model=nullptr; // borrowed; caller owns model lifetime
        BoundPoseStep steps[kPoseGraphNodes]{};
        unsigned count=0;
        float duration=0; // synchronized cycle length, computed once at binding
        int pelvisBone=-1,pelvisStep=-1;
        float pelvisDrop=0;
    };
    struct PoseGraphScratch
    {
        BonePose locals[kPoseGraphSlots][kModelBones];
    };

    inline bool bindPoseGraph(const PoseGraphDraft& draft,const ModelData& model,BoundPoseGraph& out,std::string& error)
    {
        PoseGraphPlan plan;
        if(!compilePoseGraph(draft,plan,error))return false;
        if(!model.bones.count()||model.bones.count()>kModelBones){error="Invalid skeleton size.";return false;}
        // Loaded models can have parents after their children; reject malformed
        // parent indices and cycles before calling the native component transform.
        for(u32 i=0;i<model.bones.count();++i)
        {
            int parent=static_cast<int>(i);u32 depth=0;
            while(parent>=0)
            {
                if(static_cast<u32>(parent)>=model.bones.count()||++depth>model.bones.count())
                {error="Invalid skeleton hierarchy.";return false;}
                parent=model.bones[static_cast<u32>(parent)].parent;
            }
            if(parent!=-1){error="Invalid skeleton parent.";return false;}
        }
        BoundPoseGraph candidate;candidate.model=&model;candidate.count=plan.count;
        float durations[kPoseGraphSlots]{};
        for(unsigned i=0;i<plan.count;++i)
        {
            const auto& step=plan.steps[i];auto& bound=candidate.steps[i];
            bound.kind=step.kind;bound.a=step.a;bound.b=step.b;bound.dest=step.dest;bound.weight=step.weight;bound.weightParameter=step.weightParameter;bound.timing=step.timing;bound.clipRate=step.clipRate;
            if((step.kind==PoseGraphKind::Clip&&step.timing!=PoseClipTiming::Synchronized)||step.kind==PoseGraphKind::TwoBoneIK)bound.nodeId=step.nodeId;
            if(step.kind==PoseGraphKind::Clip)
            {
                bound.clip=model.findAnimation(step.clip.c_str());
                if(bound.clip<0){error="Missing animation clip: "+step.clip;return false;}
                const auto& animation=model.animations[static_cast<u32>(bound.clip)];
                if(!std::isfinite(animation.length)||animation.length<0||animation.first>model.channels.count()||
                   animation.count>model.channels.count()-animation.first)
                {error="Invalid animation clip: "+step.clip;return false;}
                for(u32 j=0;j<animation.count;++j)
                {
                    const auto& channel=model.channels[animation.first+j];
                    if(!channel.count||!channel.times||!channel.values||channel.bone>=model.bones.count()||
                       (channel.path!=ModelPath::Place&&channel.path!=ModelPath::Turn&&channel.path!=ModelPath::Size))
                    {error="Invalid animation channel.";return false;}
                }
                bound.length=animation.length;
            }
            if(step.kind==PoseGraphKind::LayeredBlend)
            {
                int root=-1;
                for(u32 j=0;j<model.bones.count();++j)
                {
                    const auto& name=model.bones[j].name;
                    if(step.maskRoot==std::string(name,std::find(name,name+sizeof(name),'\0')))
                    {
                        if(root>=0){error="Ambiguous mask bone: "+step.maskRoot;return false;}
                        root=static_cast<int>(j);
                    }
                }
                if(root<0){error="Missing mask bone: "+step.maskRoot;return false;}
                for(u32 j=0;j<model.bones.count();++j)
                    for(int at=static_cast<int>(j);at>=0;at=model.bones[static_cast<u32>(at)].parent)
                        if(at==root){bound.mask[j]=true;break;}
            }
            if(step.kind==PoseGraphKind::TwoBoneIK)
            {
                if(!bindTwoBoneIK(model,step.maskRoot,bound.ikChain)){error="Missing or invalid IK tip chain: "+step.maskRoot;return false;}
                bound.ikTarget={step.ik.target[0],step.ik.target[1],step.ik.target[2]};
                bound.ikPole={step.ik.pole[0],step.ik.pole[1],step.ik.pole[2]};
                bound.ikAuthoredPole=bound.ikPole;
                bound.ikMinBend=step.ik.minBend;bound.ikMaxBend=step.ik.maxBend;
            }
            if(step.kind==PoseGraphKind::Rest||step.kind==PoseGraphKind::Clip)
                durations[step.dest]=bound.length;
            else if(step.kind==PoseGraphKind::Blend)
                durations[step.dest]=durations[step.a]+(durations[step.b]-durations[step.a])*step.weight;
            else if(step.kind==PoseGraphKind::LayeredBlend||step.kind==PoseGraphKind::AdditiveBlend)
                durations[step.dest]=durations[step.a]>0?durations[step.a]:durations[step.b];
            else if(step.kind==PoseGraphKind::TwoBoneIK)
                durations[step.dest]=durations[step.a];
            else if(step.kind==PoseGraphKind::LocalToComponent)
                candidate.duration=durations[step.a];
        }
        out=candidate;error.clear();return true;
    }

    // Small per-instance transport; graph/model and scratch ownership stay separate.
    // A rest-only or zero-duration graph remains stationary. Invalid edits never
    // alter the clock; paused and completed non-looping instances retain their pose.
    struct PoseGraphPlayback
    {
        float phase=0;
        float speed=1;
        bool playing=true,loop=true;
        double elapsed=-1; // negative sentinel: derive from phase after a seek
        double clipOrigins[kPoseGraphNodes]{}; // elapsed at last explicit restart, by bound step
    };

    inline bool seekPoseGraph(PoseGraphPlayback& playback,float phase)
    {
        if(!std::isfinite(phase))return false;
        playback.phase=std::clamp(phase,0.f,1.f);playback.elapsed=-1;
        for(auto& origin:playback.clipOrigins)origin=0;
        return true;
    }

    inline bool advancePoseGraph(const BoundPoseGraph& graph,PoseGraphPlayback& playback,float seconds)
    {
        if(!graph.model||!graph.count||!std::isfinite(graph.duration)||graph.duration<0||
           !std::isfinite(seconds)||seconds<0||!std::isfinite(playback.phase)||
           playback.phase<0||playback.phase>1||!std::isfinite(playback.speed)||playback.speed<0)return false;
        if(!playback.playing||graph.duration==0||seconds==0||playback.speed==0)return true;
        // Double intermediate avoids overflow for finite float inputs and
        // supports crossing multiple cycles without a loop per crossing.
        const double delta=static_cast<double>(seconds)*static_cast<double>(playback.speed);
        const double next=static_cast<double>(playback.phase)+delta/static_cast<double>(graph.duration);
        const double elapsed=playback.elapsed<0?static_cast<double>(playback.phase)*graph.duration:playback.elapsed;
        if(!std::isfinite(elapsed+delta))return false;
        playback.elapsed=elapsed+(playback.loop?delta:std::min(delta,static_cast<double>(1.f-playback.phase)*graph.duration));
        if(playback.loop)
            playback.phase=static_cast<float>(std::fmod(next,1.0));
        else if(next>=1.0)
        {
            playback.phase=1;playback.playing=false;
        }
        else playback.phase=static_cast<float>(next);
        return true;
    }

    inline bool restartPoseClip(const BoundPoseGraph& graph,PoseGraphPlayback& playback,const std::string& nodeId)
    {
        if(nodeId.empty()||!graph.model||graph.count>kPoseGraphNodes)return false;
        const double elapsed=playback.elapsed<0?static_cast<double>(playback.phase)*graph.duration:playback.elapsed;
        if(!std::isfinite(elapsed)||elapsed<0)return false;
        for(unsigned i=0;i<graph.count;++i)
        {
            const auto& step=graph.steps[i];
            if(step.kind==PoseGraphKind::Clip&&step.timing!=PoseClipTiming::Synchronized&&step.nodeId==nodeId)
            {
                playback.clipOrigins[i]=elapsed;return true;
            }
        }
        return false;
    }
    // Bound graphs belong to one actor. Update the existing step in place:
    // no new allocation, no shared model mutation and no clock reset.
    inline bool poseIKPointValid(const Vec3& point)
    {return ikFinite(point)&&std::abs(point.x)<=10000.f&&std::abs(point.y)<=10000.f&&std::abs(point.z)<=10000.f;}

    inline BoundPoseStep* findPoseIKStep(BoundPoseGraph& graph,const std::string& nodeId)
    {
        if(!graph.model||graph.count>kPoseGraphNodes||nodeId.empty()||nodeId.size()>48)return nullptr;
        for(unsigned i=0;i<graph.count;++i)
        {
            auto& step=graph.steps[i];
            if(step.kind==PoseGraphKind::TwoBoneIK&&step.nodeId==nodeId)return &step;
        }
        return nullptr;
    }
    inline bool setPoseIKTarget(BoundPoseGraph& graph,const std::string& nodeId,const Vec3& target,const Vec3& pole,bool world=false)
    {
        auto* step=findPoseIKStep(graph,nodeId);
        if(!step||!poseIKPointValid(target)||!poseIKPointValid(pole))return false;
        step->ikTarget=target;step->ikPole=pole;step->ikWorld=world;step->ikSuspended=false;
        step->ikGroundMode=false;step->ikGroundLocked=false;step->ikGroundBlend=1;
        step->ikGroundSampled=false;step->ikGroundNormalValid=false;step->ikGroundDrop=0;
        step->ikGroundEntity=0;step->ikGroundAnchorValid=false;return true;
    }

    inline bool setPoseIKAlignment(BoundPoseGraph& graph,const std::string& nodeId,const Vec3& soleAxis,float influence,float maxAngle)
    {
        auto* step=findPoseIKStep(graph,nodeId);
        const float length=soleAxis.length();
        if(!step||!poseIKPointValid(soleAxis)||!std::isfinite(length)||length<1.e-5f||
           !std::isfinite(influence)||influence<0||influence>1||
           !std::isfinite(maxAngle)||maxAngle<0||maxAngle>180)return false;
        step->ikSoleAxis=soleAxis/length;step->ikAlignWeight=influence;step->ikAlignMax=maxAngle;
        return true;
    }

    inline bool setPoseIKGroundSmoothing(BoundPoseGraph& graph,const std::string& nodeId,float heightResponse,float normalResponse,float maxLag)
    {
        auto* step=findPoseIKStep(graph,nodeId);
        if(!step||!std::isfinite(heightResponse)||heightResponse<0||heightResponse>10||
           !std::isfinite(normalResponse)||normalResponse<0||normalResponse>10||
           !std::isfinite(maxLag)||maxLag<0||maxLag>10)return false;
        step->ikHeightResponse=heightResponse;step->ikNormalResponse=normalResponse;step->ikHeightLag=maxLag;
        return true;
    }

    // Filter retained terrain contacts only, never a newly acquired contact
    // or a moving collider. Rising ground is immediate; downward lag is
    // bounded. The raw ray remains authoritative for validity.
    inline void smoothPoseIKGround(BoundPoseStep& step,float previousY,const Vec3& previousNormal,float seconds)
    {
        if(step.ikHeightResponse>0&&previousY>step.ikTarget.y)
        {
            const float lag=(previousY-step.ikTarget.y)*std::exp(-seconds/step.ikHeightResponse);
            step.ikTarget.y=std::min(10000.f,step.ikTarget.y+std::min(lag,step.ikHeightLag));
        }
        if(step.ikNormalResponse>0&&step.ikGroundNormalValid)
        {
            const float alpha=1.f-std::exp(-seconds/step.ikNormalResponse);
            const Vec3 before=previousNormal.normalized(),after=step.ikGroundNormal;
            if(ikFinite(before)&&before.length()>0.5f)
            {
                const Quat arc=ikShortestArc(before,after,ikPerpendicular(before));
                const Vec3 filtered=Quat::slerp(Quat{},arc,alpha).rotate(before).normalized();
                if(ikFinite(filtered)&&filtered.y>0)step.ikGroundNormal=filtered;
            }
        }
    }

    // Only serial terminal IK chains can share one upstream pelvis offset.
    // Reject branching or a pelvis outside any limb ancestry instead of
    // applying a translation multiple times or after the leg solve.
    inline bool updatePosePelvis(BoundPoseGraph& graph,const std::string& name,float maxDrop,float seconds,float response,const float* parameters=nullptr)
    {
        if(!graph.model||!graph.count||graph.count>kPoseGraphNodes||name.empty()||name.size()>64||
           !std::isfinite(maxDrop)||maxDrop<0||maxDrop>10||!std::isfinite(seconds)||seconds<0||
           !std::isfinite(response)||response<0||response>10)return false;
        const auto& model=*graph.model;int pelvis=-1,first=-1,last=-1;
        for(u32 i=0;i<model.bones.count();++i)
        {
            const auto& boneName=model.bones[i].name;
            if(name!=std::string(boneName,std::find(boneName,boneName+sizeof(boneName),'\0')))continue;
            if(pelvis>=0)return false;
            pelvis=static_cast<int>(i);
        }
        if(pelvis<0)return false;
        float wanted=0;
        for(unsigned i=0;i<graph.count;++i)
        {
            const auto& step=graph.steps[i];
            if(step.kind==PoseGraphKind::TwoBoneIK)
            {
                if(first<0)first=static_cast<int>(i);
                else if(last+1!=static_cast<int>(i)||step.a!=graph.steps[last].dest)return false;
                last=static_cast<int>(i);
                bool ancestor=false;
                for(int at=model.bones[static_cast<u32>(step.ikChain.upper)].parent;at>=0;at=model.bones[static_cast<u32>(at)].parent)
                    if(at==pelvis){ancestor=true;break;}
                if(!ancestor)return false;
                float influence=step.weight;
                if(parameters&&step.weightParameter>=0)
                {
                    if(step.weightParameter>=static_cast<int>(kPoseParameters)||!std::isfinite(parameters[step.weightParameter]))return false;
                    influence=std::clamp(parameters[step.weightParameter],0.f,1.f);
                }
                if(step.ikGroundSampled&&!step.ikSuspended)
                    wanted=std::max(wanted,std::clamp(step.ikGroundDrop,0.f,maxDrop)*influence*(step.ikGroundMode?step.ikGroundBlend:1.f));
            }
            else if(first>=0)
            {
                if(step.kind==PoseGraphKind::LocalToComponent)
                {
                    if(last+1!=static_cast<int>(i)||step.a!=graph.steps[last].dest||i+2!=graph.count||graph.steps[i+1].kind!=PoseGraphKind::Output)return false;
                    break;
                }
                return false;
            }
        }
        if(first<0||last<0||static_cast<unsigned>(last+3)!=graph.count)return false;
        const float old=graph.pelvisBone==pelvis?std::min(graph.pelvisDrop,maxDrop):0.f;
        const float alpha=response>0?1.f-std::exp(-seconds/response):1.f;
        graph.pelvisBone=pelvis;graph.pelvisStep=first;graph.pelvisDrop=old+(wanted-old)*alpha;
        return true;
    }

    struct PoseGraphInstance
    {
        BoundPoseGraph graph;
        PoseGraphPlayback playback;
    };

    // Apply a full local pose as a delta from the model rest pose. Work bone by
    // bone so the destination may also be either input, with no extra scratch.
    inline void applyRestAdditivePose(const ModelData& model,BonePose* base,const BonePose* overlay,float weight)
    {
        if(weight<=0)return;
        for(u32 i=0;i<model.bones.count();++i)
        {
            const auto sample=overlay[i];const auto& rest=model.bones[i];
            auto& dst=base[i];
            dst.place=dst.place+(sample.place-rest.place)*weight;
            const Quat delta=(rest.turn.normalized().conjugate()*sample.turn.normalized()).normalized();
            dst.turn=(dst.turn*Quat::slerp(Quat{},delta,weight)).normalized();
            // Additive scale uses local component differences, not ratios:
            // zero rest scale is well defined and no divide is required.
            dst.size=dst.size+(sample.size-rest.size)*weight;
        }
    }

    // Optional editor inspection of the actual incoming parent transform at
    // one IK step. Runtime callers pass nothing and pay no hierarchy walk.
    struct PoseIKInspection
    {
        std::string nodeId;
        Mat4 parent{};
        bool found=false,solved=false;
        // A gameplay probe can stop at the exact incoming pose, avoiding
        // feedback from its previous IK correction and subsequent nodes.
        const BoundPoseStep* sampleStep=nullptr;
        Vec3 inputTip{};
    };

    // Invert an affine parent basis directly. Reject singular or nonfinite
    // transforms rather than using Mat4::inverse's identity fallback.
    inline bool poseIKWorldToParent(const Mat4& matrix,const Vec3& world,Vec3& local)
    {
        const Vec3 x=matrix.transformDirection({1,0,0}),y=matrix.transformDirection({0,1,0}),z=matrix.transformDirection({0,0,1});
        const Vec3 offset=world-matrix.transformPoint({});
        const Vec3 yz=y.cross(z),zx=z.cross(x),xy=x.cross(y);
        const float determinant=x.dot(yz);
        const float scale=x.length()*y.length()*z.length();
        if(!ikFinite(offset)||!std::isfinite(determinant)||!std::isfinite(scale)||scale<=0||
           std::abs(determinant)<=1.e-6f*scale)return false;
        const Vec3 result{offset.dot(yz)/determinant,offset.dot(zx)/determinant,offset.dot(xy)/determinant};
        if(!ikFinite(result))return false;
        local=result;return true;
    }

    // Rotate only the tip after positional IK. A proper uniform basis is
    // required: sheared, reflected or nonuniformly scaled rigs safely skip tilt.
    inline bool alignPoseIKTip(const Mat4& worldParent,BonePose& tip,const Vec3& soleAxis,const Vec3& normal,float influence,float maxAngle)
    {
        if(!ikFinite(tip.turn)||!ikUniformScale(tip.size)||!ikFinite(soleAxis)||!ikFinite(normal)||
           !std::isfinite(influence)||influence<0||influence>1||!std::isfinite(maxAngle)||maxAngle<0||maxAngle>180)return false;
        if(influence==0||maxAngle==0)return true;
        const Vec3 bx=worldParent.transformDirection({1,0,0}),by=worldParent.transformDirection({0,1,0}),bz=worldParent.transformDirection({0,0,1});
        const Vec3 sizes{bx.length(),by.length(),bz.length()};
        if(!ikUniformScale(sizes))return false;
        const Vec3 x=bx/sizes.x,y=by/sizes.y,z=bz/sizes.z;
        if(std::abs(x.dot(y))>1.e-4f||std::abs(x.dot(z))>1.e-4f||std::abs(y.dot(z))>1.e-4f||x.cross(y).dot(z)<0.999f)return false;
        const Vec3 wanted=Vec3{normal.dot(x),normal.dot(y),normal.dot(z)}.normalized();
        const Quat initial=tip.turn.normalized();
        const Vec3 current=initial.rotate(soleAxis).normalized();
        if(!ikFinite(wanted)||!ikFinite(current)||wanted.length()<0.5f||current.length()<0.5f)return false;
        const float angle=std::acos(std::clamp(current.dot(wanted),-1.f,1.f));
        if(angle<1.e-5f)return true;
        const float fraction=std::min(1.f,maxAngle*0.017453292519943295f/angle)*influence;
        const Quat correction=ikShortestArc(current,wanted,ikPerpendicular(current));
        const Quat result=(Quat::slerp(Quat{},correction,fraction)*initial).normalized();
        if(!ikFinite(result))return false;
        tip.turn=result;return true;
    }

    // Expose the terminal local pose to the native actor's existing pose path.
    // Returned storage is borrowed from scratch until the next evaluation.
    inline const BonePose* evaluatePoseGraphLocals(const BoundPoseGraph& graph,float phase,PoseGraphScratch& scratch,const float* parameters=nullptr,double elapsed=-1,const double* clipOrigins=nullptr,PoseIKInspection* inspection=nullptr,const Mat4* actorWorld=nullptr)
    {
        if(inspection){inspection->found=false;inspection->solved=false;}
        if(!graph.model||!graph.count||graph.count>kPoseGraphNodes||!std::isfinite(phase))return nullptr;
        const auto& model=*graph.model;
        phase=std::clamp(phase,0.f,1.f);
        if(!std::isfinite(elapsed))return nullptr;
        if(elapsed<0)elapsed=static_cast<double>(phase)*graph.duration;
        for(unsigned i=0;i<graph.count;++i)
        {
            const auto& step=graph.steps[i];
            switch(step.kind)
            {
                case PoseGraphKind::Rest:
                case PoseGraphKind::Clip:
                {
                    float time=phase*step.length;
                    if(step.length>0&&step.timing!=PoseClipTiming::Synchronized)
                    {
                        const double origin=clipOrigins?clipOrigins[i]:0;
                        const double localTime=std::max(0.0,elapsed-origin)*step.clipRate;
                        if(!std::isfinite(origin)||!std::isfinite(localTime))return nullptr;
                        time=step.timing==PoseClipTiming::Loop?
                            static_cast<float>(std::fmod(localTime,static_cast<double>(step.length))):
                            static_cast<float>(std::min(localTime,static_cast<double>(step.length)));
                    }
                    model.sample(step.clip,time,scratch.locals[step.dest]);break;
                }
                case PoseGraphKind::Blend:
                case PoseGraphKind::LayeredBlend:
                case PoseGraphKind::AdditiveBlend:
                {
                    auto* dest=scratch.locals[step.dest];const auto* a=scratch.locals[step.a];
                    if(dest!=a)for(u32 j=0;j<model.bones.count();++j)dest[j]=a[j];
                    float weight=step.weight;
                    if(parameters&&step.weightParameter>=0)
                    {
                        if(step.weightParameter>=static_cast<int>(kPoseParameters))return nullptr;
                        const float value=parameters[step.weightParameter];
                        if(!std::isfinite(value))return nullptr;
                        weight=std::clamp(value,0.f,1.f);
                    }
                    if(step.kind==PoseGraphKind::AdditiveBlend)
                        applyRestAdditivePose(model,dest,scratch.locals[step.b],weight);
                    else if(step.a!=step.b&&weight>0)model.mix(dest,scratch.locals[step.b],weight,step.kind==PoseGraphKind::LayeredBlend?step.mask:nullptr);
                    break;
                }
                case PoseGraphKind::TwoBoneIK:
                {
                    auto* dest=scratch.locals[step.dest];const auto* source=scratch.locals[step.a];
                    if(dest!=source)for(u32 j=0;j<model.bones.count();++j)dest[j]=source[j];
                    if(actorWorld&&graph.pelvisStep==static_cast<int>(i)&&graph.pelvisBone>=0&&graph.pelvisDrop>0&&!(inspection&&inspection->sampleStep))
                    {
                        Mat4 pelvisParent;
                        for(int at=model.bones[static_cast<u32>(graph.pelvisBone)].parent;at>=0;at=model.bones[static_cast<u32>(at)].parent)
                        {
                            const auto& local=dest[static_cast<u32>(at)];
                            pelvisParent=compose(local.place,local.turn,local.size)*pelvisParent;
                        }
                        const Mat4 worldParent=(*actorWorld)*pelvisParent;
                        Vec3 delta;
                        if(poseIKWorldToParent(worldParent,worldParent.transformPoint({})+Vec3{0,-graph.pelvisDrop,0},delta))
                            dest[graph.pelvisBone].place=dest[graph.pelvisBone].place+delta;
                    }
                    float weight=step.weight;
                    if(parameters&&step.weightParameter>=0)
                    {
                        if(step.weightParameter>=static_cast<int>(kPoseParameters)||!std::isfinite(parameters[step.weightParameter]))return nullptr;
                        weight=std::clamp(parameters[step.weightParameter],0.f,1.f);
                    }
                    if(step.ikSuspended)weight=0;
                    else if(step.ikGroundMode)weight*=step.ikGroundBlend;
                    const bool sample=inspection&&inspection->sampleStep==&step;
                    const bool inspect=sample||(inspection&&!inspection->nodeId.empty()&&inspection->nodeId==step.nodeId);
                    Mat4 parent;
                    if(inspect||step.ikWorld)
                    {
                        for(int at=model.bones[static_cast<u32>(step.ikChain.upper)].parent;at>=0;at=model.bones[static_cast<u32>(at)].parent)
                        {
                            const auto& local=dest[static_cast<u32>(at)];
                            parent=compose(local.place,local.turn,local.size)*parent;
                        }
                        if(inspect){inspection->parent=parent;inspection->found=true;}
                    }
                    if(sample)
                    {
                        Mat4 tip=parent;
                        for(const int bone:{step.ikChain.upper,step.ikChain.lower,step.ikChain.tip})
                        {
                            const auto& local=source[static_cast<u32>(bone)];
                            tip=tip*compose(local.place,local.turn,local.size);
                        }
                        inspection->inputTip=tip.transformPoint({});
                        return source;
                    }
                    Vec3 target=step.ikTarget,pole=step.ikPole;
                    bool valid=true;
                    if(step.ikWorld&&weight>0)
                    {
                        if(!actorWorld)valid=false;
                        else
                        {
                            const Mat4 worldParent=(*actorWorld)*parent;
                            valid=poseIKWorldToParent(worldParent,step.ikTarget,target)&&poseIKWorldToParent(worldParent,step.ikPole,pole);
                        }
                    }
                    // Unsupported transforms or degenerate limbs retain the incoming pose.
                    const bool solved=valid&&solveTwoBoneIK(model,step.ikChain,dest,target,pole,weight,step.ikMinBend,step.ikMaxBend);
                    if(solved&&actorWorld&&weight>0&&step.ikGroundNormalValid&&step.ikAlignWeight>0)
                    {
                        const auto& upper=dest[step.ikChain.upper];const auto& lower=dest[step.ikChain.lower];
                        const Mat4 tipParent=(*actorWorld)*parent*compose(upper.place,upper.turn,upper.size)*compose(lower.place,lower.turn,lower.size);
                        alignPoseIKTip(tipParent,dest[step.ikChain.tip],step.ikSoleAxis,step.ikGroundNormal,weight*step.ikAlignWeight,step.ikAlignMax);
                    }
                    if(inspect)inspection->solved=solved;
                    break;
                }
                case PoseGraphKind::LocalToComponent:
                    return scratch.locals[step.a];
                case PoseGraphKind::Output:break;
            }
        }
        return nullptr;
    }

    // Component output is model-space joint transforms, NOT world transforms
    // or inverse-bind skin matrices. Inputs must be a successfully bound graph.
    inline bool evaluatePoseGraph(const BoundPoseGraph& graph,float phase,PoseGraphScratch& scratch,Mat4 (&component)[kModelBones],double elapsed=-1)
    {
        const auto* locals=evaluatePoseGraphLocals(graph,phase,scratch,nullptr,elapsed);
        if(!locals)return false;
        graph.model->place(locals,component);
        return true;
    }

    // Native renderer/bender expects inverse-bind skin matrices, while sockets
    // and skeleton inspection need component joints. Reuse the same evaluation
    // and native multiplication order, without another pose buffer.
    inline bool evaluatePoseGraphSkin(const BoundPoseGraph& graph,float phase,PoseGraphScratch& scratch,Mat4 (&skin)[kModelBones])
    {
        if(!evaluatePoseGraph(graph,phase,scratch,skin))return false;
        for(u32 i=0;i<graph.model->bones.count();++i)
            skin[i]=skin[i]*graph.model->bones[i].inverseBind;
        return true;
    }
}
