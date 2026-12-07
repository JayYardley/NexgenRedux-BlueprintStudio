#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>
#include <utility>
#include <cstddef>

namespace nx
{
    // Normalized phase/weight draft shared by the editor and document authoring.
    struct MorphCurveDraft
    {
        std::vector<float> x{0.f,0.5f,1.f},y{0.f,0.5f,0.f};
        bool valid() const
        {
            if(x.size()<2||x.size()>64||x.size()!=y.size()||x.front()!=0||x.back()!=1)return false;
            for(size_t i=0;i<x.size();++i)
                if(!std::isfinite(x[i])||!std::isfinite(y[i])||y[i]<0||y[i]>1||
                   (i&&x[i]-x[i-1]<0.0001f))return false;
            return true;
        }
        float sample(float phase) const
        {
            if(!valid()||!std::isfinite(phase))return -1;
            phase=std::clamp(phase,0.f,1.f);
            for(size_t i=1;i<x.size();++i)if(phase<=x[i])
                return y[i-1]+(y[i]-y[i-1])*((phase-x[i-1])/(x[i]-x[i-1]));
            return y.back();
        }
        bool move(size_t index,float phase,float weight)
        {
            if(!valid()||index>=x.size()||!std::isfinite(phase)||!std::isfinite(weight))return false;
            auto next=*this;
            if(index&&index+1<x.size())
            {
                const float low=x[index-1]+0.0002f,high=x[index+1]-0.0002f;
                if(low<=high)next.x[index]=std::clamp(phase,low,high);
            }
            next.y[index]=std::clamp(weight,0.f,1.f);
            if(!next.valid())return false;
            *this=std::move(next);return true;
        }
        bool add(size_t& index)
        {
            if(!valid()||x.size()>=64)return false;
            size_t best=1;
            for(size_t i=2;i<x.size();++i)if(x[i]-x[i-1]>x[best]-x[best-1])best=i;
            const float phase=(x[best]+x[best-1])*0.5f,weight=sample(phase);
            auto next=*this;next.x.insert(next.x.begin()+static_cast<std::ptrdiff_t>(best),phase);next.y.insert(next.y.begin()+static_cast<std::ptrdiff_t>(best),weight);
            if(!next.valid())return false;
            index=best;*this=std::move(next);return true;
        }
        bool remove(size_t index)
        {
            if(!valid()||index==0||index+1>=x.size())return false;
            x.erase(x.begin()+static_cast<std::ptrdiff_t>(index));y.erase(y.begin()+static_cast<std::ptrdiff_t>(index));return true;
        }
        std::string json() const
        {
            if(!valid())return {};
            std::string value="[";
            for(size_t i=0;i<x.size();++i){if(i)value+=",";value+="\""+std::to_string(x[i])+","+std::to_string(y[i])+"\"";}
            return value+"]";
        }
    };
    struct NamedMorphCurve
    {
        std::string name;
        MorphCurveDraft curve;
        bool enabled=true;
    };
}
