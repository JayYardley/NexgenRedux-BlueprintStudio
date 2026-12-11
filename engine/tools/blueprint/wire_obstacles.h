#pragma once
#include "tools/blueprint/graph_geometry.h"

namespace nx
{
    struct BlueprintWireRect {float left,top,right,bottom;};

    inline bool blueprintWireHitsRect(BlueprintDocument::Point a,BlueprintDocument::Point b,const BlueprintWireRect& rect)
    {
        if(std::max(a.x,b.x)<rect.left||std::min(a.x,b.x)>rect.right||
            std::max(a.y,b.y)<rect.top||std::min(a.y,b.y)>rect.bottom)return false;
        float enter=0.f,exit=1.f;
        const auto clip=[&](float start,float delta,float low,float high)
        {
            if(delta==0.f)return start>=low&&start<=high;
            float first=(low-start)/delta,last=(high-start)/delta;
            if(first>last)std::swap(first,last);
            enter=std::max(enter,first);exit=std::min(exit,last);
            return enter<=exit;
        };
        return clip(a.x,b.x-a.x,rect.left,rect.right)&&clip(a.y,b.y-a.y,rect.top,rect.bottom);
    }

    // Try a bounded, left-to-right corridor for one original anchor interval.
    // An empty result means keep its original sampled geometry unchanged.
    inline std::vector<BlueprintDocument::Point> blueprintWireDetour(
        const std::vector<BlueprintDocument::Point>& normal,size_t first,size_t last,
        const std::vector<BlueprintWireRect>& obstacles,unsigned style,float zoom)
    {
        using P=BlueprintDocument::Point;
        const P a=normal[first],b=normal[last];
        const float span=b.x-a.x;
        if(span<12.f*zoom)return {};
        const float clearance=6.f*zoom,bend=10.f*zoom;
        const float upper=std::min(a.y,b.y)-256.f*zoom,lower=std::max(a.y,b.y)+256.f*zoom;
        float routeLeft=a.x,routeRight=b.x;
        for(size_t i=first;i<=last;++i){routeLeft=std::min(routeLeft,normal[i].x);routeRight=std::max(routeRight,normal[i].x);}
        std::vector<BlueprintWireRect> nearby;nearby.reserve(32);
        bool blocked=false;
        for(const auto& box:obstacles)
        {
            const BlueprintWireRect rect{box.left-clearance,box.top-clearance,box.right+clearance,box.bottom+clearance};
            if(rect.right<routeLeft||rect.left>routeRight||rect.bottom<upper||rect.top>lower)continue;
            if(nearby.size()>=32)return {}; // bound dense-graph work
            nearby.push_back(rect);
            if(!blocked)for(size_t i=first+1;i<=last;++i)
                if(blueprintWireHitsRect(normal[i-1],normal[i],rect)){blocked=true;break;}
        }
        if(!blocked)return {};
        const auto clear=[&](const std::vector<P>& path)
        {
            for(size_t i=1;i<path.size();++i)for(const auto& rect:nearby)
                if(blueprintWireHitsRect(path[i-1],path[i],rect))return false;
            return true;
        };
        for(const auto& rect:nearby)
            if(blueprintWireHitsRect(a,a,rect)||blueprintWireHitsRect(b,b,rect))return {};
        std::vector<float> corridors{a.y,b.y};
        for(const auto& rect:nearby)
        {
            if(rect.top-bend>=upper)corridors.push_back(rect.top-bend);
            if(rect.bottom+bend<=lower)corridors.push_back(rect.bottom+bend);
        }
        const auto cost=[&](float y){return std::abs(a.y-y)+std::abs(b.y-y);};
        std::sort(corridors.begin(),corridors.end(),[&](float lhs,float rhs)
        {const float l=cost(lhs),r=cost(rhs);return l==r?lhs<rhs:l<r;});
        corridors.erase(std::unique(corridors.begin(),corridors.end()),corridors.end());
        if(corridors.size()>16)corridors.resize(16);
        const float leads[]={std::min(24.f*zoom,span*0.25f),std::min(8.f*zoom,span*0.125f),std::min(48.f*zoom,span*0.4f)};
        const auto append=[](std::vector<P>& path,P point)
        {if(path.empty()||path.back().x!=point.x||path.back().y!=point.y)path.push_back(point);};
        for(const float corridor:corridors)for(const float startLead:leads)for(const float endLead:leads)
        {
            const float x1=a.x+startLead,x2=b.x-endLead;
            std::vector<P> path{a};
            append(path,{x1,a.y});append(path,{x1,corridor});append(path,{x2,corridor});append(path,{x2,b.y});append(path,b);
            if(!clear(path))continue;
            if(style!=0)return path;
            // Smooth the elbows only if every sampled segment stays clear.
            std::vector<P> rounded{a};
            for(size_t i=1;i+1<path.size();++i)
            {
                const P prev=path[i-1],corner=path[i],next=path[i+1];
                const float before=std::hypot(corner.x-prev.x,corner.y-prev.y),after=std::hypot(next.x-corner.x,next.y-corner.y);
                if(before==0.f||after==0.f){append(rounded,corner);continue;}
                const float cut=std::min(bend,std::min(before,after)*0.4f);
                const P p{corner.x+(prev.x-corner.x)*cut/before,corner.y+(prev.y-corner.y)*cut/before};
                const P q{corner.x+(next.x-corner.x)*cut/after,corner.y+(next.y-corner.y)*cut/after};
                append(rounded,p);
                for(unsigned sample=1;sample<=4;++sample)
                {
                    const float t=static_cast<float>(sample)/4.f,u=1.f-t;
                    append(rounded,sample==4?q:P{u*u*p.x+2.f*u*t*corner.x+t*t*q.x,u*u*p.y+2.f*u*t*corner.y+t*t*q.y});
                }
            }
            append(rounded,b);
            return clear(rounded)?rounded:path;
        }
        return {};
    }

    // All generated segments retain their original manual-anchor interval.
    // Straight mode, backwards intervals and unsolved corridors are unchanged.
    inline std::vector<BlueprintDocument::Point> blueprintObstacleAwareWire(
        const std::vector<BlueprintDocument::Point>& anchors,unsigned style,float zoom,
        float top,float bottom,std::vector<size_t>* segments,float left,float right,
        const std::vector<BlueprintWireRect>& obstacles)
    {
        using P=BlueprintDocument::Point;
        if(style==2||obstacles.empty())return blueprintGraphWire(anchors,style,zoom,top,bottom,segments,left,right);
        std::vector<size_t> originalSegments;
        const auto normal=blueprintGraphWire(anchors,style,zoom,top,bottom,&originalSegments,left,right);
        if(segments)segments->clear();
        if(normal.empty())return {};
        std::vector<P> result{normal.front()};
        const auto append=[&](P point,size_t interval)
        {
            if(result.back().x==point.x&&result.back().y==point.y)return;
            result.push_back(point);if(segments)segments->push_back(interval);
        };
        for(size_t first=0;first<originalSegments.size();)
        {
            size_t last=first+1;
            while(last<originalSegments.size()&&originalSegments[last]==originalSegments[first])++last;
            const auto detour=blueprintWireDetour(normal,first,last,obstacles,style,zoom);
            if(detour.empty())for(size_t i=first+1;i<=last;++i)append(normal[i],originalSegments[first]);
            else for(size_t i=1;i<detour.size();++i)append(detour[i],originalSegments[first]);
            first=last;
        }
        return result;
    }
}
