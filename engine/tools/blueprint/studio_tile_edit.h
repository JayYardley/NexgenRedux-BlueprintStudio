#pragma once
#include "base/json_value.h"
#include <algorithm>
#include <string>
#include <vector>

namespace nx
{
    // Native Redux letter-grid tile maps. Keep unknown JSON members intact.
    // Work on a draft; the caller owns conflict checking and filesystem writes.
    struct StudioTileLayer
    {
        unsigned index=0;
        std::vector<std::string> rows;
        std::string brushes;
    };
    inline bool studioTileLayers(const std::string& source,std::vector<StudioTileLayer>& layers,std::string& error)
    {
        JsonValue root;std::vector<StudioTileLayer> next;
        if(source.size()>1024*1024){error="Native scene exceeds editor size limit.";return false;}
        if(!root.parse(source.data(),source.size(),error))return false;
        const auto* maps=root.find("maps");
        if(!maps||maps->type()!=JsonValue::Type::Array||maps->count()>64){error="No supported native tile maps in scene.json.";return false;}
        for(unsigned i=0;i<maps->count();++i)
        {
            const auto* map=maps->at(i);const auto* rows=map->find("rows");const auto* legend=map->find("legend");
            if(!rows||!legend||rows->type()!=JsonValue::Type::Array||legend->type()!=JsonValue::Type::Object||!rows->count()||rows->count()>128||!legend->count()||legend->count()>32)continue;
            StudioTileLayer layer;layer.index=i;
            for(unsigned n=0;n<legend->count();++n)
            {
                const std::string key=legend->key(n);
                if(key.size()!=1||static_cast<unsigned char>(key[0])<32||static_cast<unsigned char>(key[0])>126)continue;
                layer.brushes+=key;
            }
            bool valid=!layer.brushes.empty();
            for(unsigned n=0;n<rows->count()&&valid;++n)
            {
                const auto* row=rows->at(n);
                if(row->type()!=JsonValue::Type::String||row->text().empty()||row->text().size()>128||
                    (!layer.rows.empty()&&row->text().size()!=layer.rows.front().size())||
                    row->text().find_first_not_of(layer.brushes)!=std::string::npos){valid=false;break;}
                layer.rows.push_back(row->text());
            }
            if(valid)next.push_back(std::move(layer));
        }
        if(next.empty()){error="No rectangular letter-grid maps with a supported legend.";return false;}
        layers.swap(next);error.clear();return true;
    }
    inline bool studioPaintTile(const std::string& source,unsigned layerIndex,size_t x,size_t y,char brush,std::string& result,std::string& error)
    {
        std::vector<StudioTileLayer> layers;
        if(!studioTileLayers(source,layers,error))return false;
        const auto layer=std::find_if(layers.begin(),layers.end(),[&](const StudioTileLayer& value){return value.index==layerIndex;});
        if(layer==layers.end()||y>=layer->rows.size()||x>=layer->rows[y].size()||layer->brushes.find(brush)==std::string::npos)
        {error="Invalid tile coordinates or brush.";return false;}
        if(layer->rows[y][x]==brush){result=source;error.clear();return true;}
        JsonValue root;if(!root.parse(source.data(),source.size(),error))return false;
        auto row=layer->rows[y];row[x]=brush;
        root.find("maps")->at(layerIndex)->find("rows")->at(static_cast<unsigned>(y))->setText(row);
        result=root.write(false);error.clear();return true;
    }
}
