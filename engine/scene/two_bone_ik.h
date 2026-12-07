#pragma once
#include "assets/model.h"
#include <algorithm>
#include <cmath>

namespace nx
{
    // Two-bone IK in the upper joint's parent coordinate system. The solver
    // operates on a private local pose, never on the shared ModelData.
    struct TwoBoneIKChain
    {
        int upper=-1,lower=-1,tip=-1;
    };

    inline bool ikFinite(const Vec3& v)
    {return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}

    inline bool ikFinite(const Quat& q)
    {
        const float square=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
        return std::isfinite(square)&&square>1.e-10f;
    }

    inline bool bindTwoBoneIK(const ModelData& model,const std::string& tipName,TwoBoneIKChain& out)
    {
        const auto count=model.bones.count();
        if(tipName.empty()||!count||count>kModelBones)return false;
        int tip=-1;
        for(u32 i=0;i<count;++i)
        {
            const auto& name=model.bones[i].name;
            if(tipName!=std::string(name,std::find(name,name+sizeof(name),'\0')))continue;
            if(tip>=0)return false;
            tip=static_cast<int>(i);
        }
        if(tip<0)return false;
        const int lower=model.bones[static_cast<u32>(tip)].parent;
        if(lower<0||lower>=static_cast<int>(count)||lower==tip)return false;
        const int upper=model.bones[static_cast<u32>(lower)].parent;
        if(upper<0||upper>=static_cast<int>(count)||upper==lower||upper==tip)return false;
        // Guard malformed ancestry even when used outside the graph binder.
        int at=upper;
        for(u32 depth=0;at>=0;++depth)
        {
            if(at>=static_cast<int>(count)||at==lower||at==tip||depth>=count)return false;
            at=model.bones[static_cast<u32>(at)].parent;
        }
        if(at!=-1)return false;
        out={upper,lower,tip};return true;
    }

    inline bool ikUniformScale(const Vec3& s)
    {
        return ikFinite(s)&&s.x>1.e-6f&&std::abs(s.x-s.y)<=1.e-5f*s.x&&std::abs(s.x-s.z)<=1.e-5f*s.x;
    }

    inline Vec3 ikPerpendicular(const Vec3& axis)
    {
        const Vec3 reference=std::abs(axis.x)<0.8f?Vec3{1,0,0}:Vec3{0,1,0};
        return (reference-axis*reference.dot(axis)).normalized();
    }

    inline Quat ikShortestArc(const Vec3& from,const Vec3& to,const Vec3& fallback)
    {
        const float dot=std::clamp(from.dot(to),-1.f,1.f);
        if(dot>0.999999f)return {};
        if(dot< -0.999999f)
        {
            Vec3 axis=fallback-from*fallback.dot(from);
            axis=axis.length()>1.e-5f?axis.normalized():ikPerpendicular(from);
            return Quat::axisAngle(axis,3.14159265358979323846f);
        }
        const Vec3 cross=from.cross(to);
        return Quat{cross.x,cross.y,cross.z,1.f+dot}.normalized();
    }

    // Bend is the angle between the two forward limb segments:
    // zero is straight, 180 degrees is completely folded.
    inline bool ikValidBend(float minimum,float maximum)
    {return std::isfinite(minimum)&&std::isfinite(maximum)&&minimum>=0&&minimum<=maximum&&maximum<=180;}

    // Solve in constant memory: no full-skeleton component matrices, heap
    // allocation, iterative convergence, or pose scratch slot. Only rotations
    // of the upper and lower joints change. The tip keeps its local rotation.
    // Nonuniform/negative scales are deliberately rejected rather than shearing.
    inline bool solveTwoBoneIK(const ModelData& model,const TwoBoneIKChain& chain,BonePose* pose,
        const Vec3& target,const Vec3& pole,float weight,float minBend=0,float maxBend=180)
    {
        const int count=static_cast<int>(model.bones.count());
        if(!pose||count<=0||count>static_cast<int>(kModelBones)||
           chain.upper<0||chain.lower<0||chain.tip<0||chain.upper>=count||chain.lower>=count||chain.tip>=count||
           chain.upper==chain.lower||chain.upper==chain.tip||chain.lower==chain.tip||
           model.bones[static_cast<u32>(chain.tip)].parent!=chain.lower||
           model.bones[static_cast<u32>(chain.lower)].parent!=chain.upper||
           !ikFinite(target)||!ikFinite(pole)||!std::isfinite(weight)||weight<0.f||weight>1.f||!ikValidBend(minBend,maxBend))return false;
        if(weight==0.f)return true;
        auto& upper=pose[chain.upper];auto& lower=pose[chain.lower];const auto& tip=pose[chain.tip];
        if(!ikFinite(upper.place)||!ikFinite(lower.place)||!ikFinite(tip.place)||
           !ikFinite(upper.turn)||!ikFinite(lower.turn)||!ikUniformScale(upper.size)||!ikUniformScale(lower.size))return false;
        const Quat upperTurn=upper.turn.normalized(),lowerTurn=lower.turn.normalized();
        const Vec3 first=upperTurn.rotate(lower.place*upper.size.x);
        const Vec3 second=(upperTurn*lowerTurn).rotate(tip.place*(upper.size.x*lower.size.x));
        const float a=first.length(),b=second.length();
        if(!std::isfinite(a)||!std::isfinite(b)||a<1.e-5f||b<1.e-5f)return false;
        const Vec3 delta=target-upper.place;
        const float distance=delta.length();
        if(!std::isfinite(distance))return false;
        Vec3 direction;
        if(distance>1.e-5f)direction=delta/distance;
        else
        {
            const Vec3 original=first+second;
            direction=original.length()>1.e-5f?original.normalized():first/a;
        }
        Vec3 bend=pole-upper.place;
        bend=bend-direction*bend.dot(direction);
        if(!ikFinite(bend)||!std::isfinite(bend.length()))return false;
        if(bend.length()<1.e-5f)
        {
            bend=first-direction*first.dot(direction);
            if(bend.length()<1.e-5f)bend=ikPerpendicular(direction);
        }
        bend=bend.normalized();
        // Work in double for the triangle law, including near-folded limbs.
        const double aa=a,bb=b;
        const auto reachAt=[&](float degrees)
        {
            if(degrees<=0)return aa+bb;
            if(degrees>=180)return std::abs(aa-bb);
            // Stable near full fold; avoid subtracting nearly equal squares.
            const double cosine=std::cos(static_cast<double>(degrees)*3.14159265358979323846/360.0);
            return std::sqrt((aa-bb)*(aa-bb)+4.0*aa*bb*cosine*cosine);
        };
        const double least=std::max(reachAt(maxBend),1.e-7);
        const double most=std::max(reachAt(minBend),least);
        const double reach=std::clamp(static_cast<double>(distance),least,most);
        const double along=(static_cast<double>(a)*a-static_cast<double>(b)*b+reach*reach)/(2.0*reach);
        const double height=std::sqrt(std::max(0.0,static_cast<double>(a)*a-along*along));
        const Vec3 elbow=direction*static_cast<float>(along)+bend*static_cast<float>(height);
        const Vec3 goal=direction*static_cast<float>(reach);
        const Vec3 newFirst=elbow.normalized(),newSecond=(goal-elbow).normalized();
        if(!ikFinite(newFirst)||!ikFinite(newSecond)||newFirst.length()<0.5f||newSecond.length()<0.5f)return false;
        const Quat solvedUpper=(ikShortestArc(first/a,newFirst,bend)*upperTurn).normalized();
        const Quat rotatedLower=(solvedUpper*lowerTurn).normalized();
        const Vec3 rotatedSecond=rotatedLower.rotate(tip.place).normalized();
        const Quat solvedLower=(solvedUpper.conjugate()*ikShortestArc(rotatedSecond,newSecond,bend)*rotatedLower).normalized();
        if(!ikFinite(solvedUpper)||!ikFinite(solvedLower))return false;
        const Quat blendedUpper=Quat::slerp(upperTurn,solvedUpper,weight).normalized();
        const Quat blendedLower=Quat::slerp(lowerTurn,solvedLower,weight).normalized();
        if(!ikFinite(blendedUpper)||!ikFinite(blendedLower))return false;
        upper.turn=blendedUpper;lower.turn=blendedLower;return true;
    }
}
