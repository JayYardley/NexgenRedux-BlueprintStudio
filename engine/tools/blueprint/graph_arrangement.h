#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace nx
{
    struct BlueprintArrangeEdge {size_t from,to;float outputOffset,inputOffset;};

    // Layout-only heuristic. The caller supplies a validated DAG and its native
    // row sizes; neither node identities nor link order are changed.
    inline std::vector<float> blueprintArrangeGraphRows(const std::vector<size_t>& rank,
        const std::vector<size_t>& order,const std::vector<float>& heights,
        const std::vector<BlueprintArrangeEdge>& edges)
    {
        const size_t count=rank.size();
        if(!count)return {};
        std::vector<std::vector<size_t>> lanes(*std::max_element(rank.begin(),rank.end())+1);
        std::vector<std::vector<size_t>> incoming(count),outgoing(count);
        for(const auto i:order)lanes[rank[i]].push_back(i);
        for(size_t i=0;i<edges.size();++i)
        {incoming[edges[i].to].push_back(i);outgoing[edges[i].from].push_back(i);}
        std::vector<float> y(count),desired(count);
        const auto pack=[&](const std::vector<size_t>& lane)
        {
            float top=60.f;
            for(const auto node:lane){y[node]=top;top+=heights[node]+36.f;}
        };
        for(const auto& lane:lanes)pack(lane);
        struct Endpoints {size_t fromRank,toRank;float fromY,toY;};
        const auto score=[&]()
        {
            std::vector<Endpoints> ends;ends.reserve(edges.size());
            double distance=0;
            for(const auto& edge:edges)
            {
                const float a=y[edge.from]+edge.outputOffset,b=y[edge.to]+edge.inputOffset;
                ends.push_back({rank[edge.from],rank[edge.to],a,b});
                distance+=std::abs(static_cast<double>(a)-b);
            }
            std::sort(ends.begin(),ends.end(),[](const Endpoints& a,const Endpoints& b)
            {
                if(a.fromRank!=b.fromRank)return a.fromRank<b.fromRank;
                if(a.toRank!=b.toRank)return a.toRank<b.toRank;
                if(a.fromY!=b.fromY)return a.fromY<b.fromY;
                return a.toY<b.toY;
            });
            size_t crossings=0;
            // Count inverted socket order for each column pair in O(E log E).
            // Ties at a shared socket do not count as crossings.
            for(size_t first=0;first<ends.size();)
            {
                size_t last=first+1;
                while(last<ends.size()&&ends[last].fromRank==ends[first].fromRank&&ends[last].toRank==ends[first].toRank)++last;
                std::vector<float> targets;targets.reserve(last-first);
                for(size_t i=first;i<last;++i)targets.push_back(ends[i].toY);
                std::sort(targets.begin(),targets.end());
                targets.erase(std::unique(targets.begin(),targets.end()),targets.end());
                std::vector<size_t> seen(targets.size()+1,0);
                for(size_t i=first;i<last;++i)
                {
                    const size_t index=1+static_cast<size_t>(std::lower_bound(targets.begin(),targets.end(),ends[i].toY)-targets.begin());
                    size_t prefix=0;
                    for(size_t k=index;k;k&=k-1)prefix+=seen[k];
                    crossings+=i-first-prefix;
                    for(size_t k=index;k<seen.size();k+=k&(~k+1))++seen[k];
                }
                first=last;
            }
            return std::make_pair(crossings,distance);
        };
        auto best=y;auto bestScore=score();
        // Start from the historical topological ordering, then sweep both
        // directions. Retain the best candidate, including the baseline.
        for(unsigned pass=0;pass<6;++pass)
        {
            const bool forward=pass%2==0;
            for(size_t step=0;step<lanes.size();++step)
            {
                auto& lane=lanes[forward?step:lanes.size()-1-step];
                for(const auto node:lane)
                {
                    const auto& links=forward?incoming[node]:outgoing[node];
                    double total=0;
                    for(const auto index:links)
                    {
                        const auto& edge=edges[index];
                        total+=forward?y[edge.from]+edge.outputOffset-edge.inputOffset:
                            y[edge.to]+edge.inputOffset-edge.outputOffset;
                    }
                    desired[node]=links.empty()?y[node]:static_cast<float>(total/static_cast<double>(links.size()));
                }
                std::stable_sort(lane.begin(),lane.end(),[&](size_t a,size_t b){return desired[a]<desired[b];});
                pack(lane);
            }
            const auto candidate=score();
            if(candidate<bestScore){bestScore=candidate;best=y;}
        }
        return best;
    }
}
