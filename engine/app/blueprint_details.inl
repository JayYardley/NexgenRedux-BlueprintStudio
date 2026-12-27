// The scene view's Details panel, included at the end of blueprint_workspace.cpp: one list of properties for
// whatever is selected, an actor or the sky. Rows are made once and both drawn and clicked from the same list,
// so what is seen is what is hit.
namespace nx
{
    namespace
    {
        constexpr float kDetailRow=26,kDetailHead=25,kDetailChip=27,kDetailLabel=0.46f;
        constexpr const char* kDetailAxes[]={"X","Y","Z"};
        struct DetailRange {const char* key;float low,high;};
        constexpr DetailRange kDetailRanges[]={{"camera",20,120},{"shine",0,1},{"glowing",0,4},{"mass",0,100},{"friction",0,1},{"bounce",0,1},{"gravity",-2,3},{"drag",0,10},
            {"lightIntensity",0,8},{"range",0,50},{"spotAngle",0,170},{"spotSoftness",0,1},{"bakeSourceRadius",0,2},{"probeRadius",0,50},{"probeAmbient",0,1},{"probeRefresh",0,10}};
        struct DetailHelp {const char* key;const char* text;};
        // What each setting does, in everyday words; shown while the pointer rests on its name.
        constexpr DetailHelp kDetailHelp[]={
            {"name","What this copy is called in the outliner."},
            {"xf:0","Where this copy sits: X across, Y up, Z forward."},{"xf:1","How this copy is turned, in degrees."},{"xf:2","How big this copy is. 1 is its normal size."},
            {"collision","What this copy bumps into things as."},{"component","Which part of the actor the settings below change."},
            {"cls:name","Name of this part. Scripts find it by this."},{"cls:model","The 3D model to draw."},{"cls:animate","Which of the model's animations to play."},
            {"cls:camera","How wide this camera sees, in degrees."},{"cls:skin","The picture wrapped round the model."},{"cls:color","A colour multiplied over the model."},
            {"cls:shine","How glossy it looks. 0 is matte."},{"cls:glowing","Makes it light itself up. 0 is off."},{"cls:twoSided","Draw the backs of surfaces too."},{"cls:shadow","Whether it casts a shadow."},
            {"cls:collision","The simple shape used for bumping into things."},{"cls:wall","On: things stop at it. Off: they pass through but it still notices."},
            {"cls:group","Which collision group it is in, 0 to 15."},{"cls:hits","Which group it watches for overlaps, 0 to 15."},{"cls:mass","How heavy it is. 0 never moves."},
            {"cls:friction","How much it grips when sliding."},{"cls:bounce","How much speed it keeps when it hits."},{"cls:gravity","How strongly it falls. 1 is normal."},{"cls:drag","How quickly it slows in the air."},
            {"cls:light","The colour of the light it gives off."},{"cls:lightIntensity","How strong the light is."},{"cls:range","How far the light reaches."},{"cls:lightShadows","Whether this light casts shadows. Costly on Xbox."},
            {"cls:spotAngle","Width of the beam in degrees. 0 shines all round."},{"cls:spotSoftness","How soft the edge of the beam is."},{"cls:bakeSourceRadius","Softens baked shadows. 0 is sharp."},
            {"cls:probeRadius","How far this reflection probe applies."},{"cls:probeAmbient","How much the probe lights nearby things."},{"cls:probeRefresh","Seconds between updates. 0 captures once."},{"cls:probeBox","Half the size of the room the probe reflects."},
            {"sky:preset","A ready-made sky. Choosing one replaces your changes."},{"sky:panorama","Your own wrap-around picture, twice as wide as high."},
            {"sky:zenith","Colour straight overhead."},{"sky:horizon","Colour where the sky meets the ground."},{"sky:ground","Colour below the horizon."},
            {"sky:horizonSharpness","How quickly the horizon colour fades into the top colour."},{"sky:hazeAmount","Mist along the horizon."},{"sky:haze","Colour of the mist."},{"sky:exposure","Overall brightness of the sky."},
            {"sky:sunElevation","How high the sun is. Below 0 has set."},{"sky:sunAzimuth","Compass direction of the sun."},{"sky:sunColor","Colour of the sun and its light."},{"sky:sunSize","How big the sun looks."},
            {"sky:sunGlow","The halo round the sun."},{"sky:sunLight","How strongly the sun lights the level."},
            {"sky:moon","How visible the moon is."},{"sky:moonSize","How big the moon looks."},{"sky:stars","How many stars show."},{"sky:twinkle","How much the stars flicker."},
            {"sky:cloudCover","How much of the sky is cloud."},{"sky:cloudDensity","How solid the clouds are."},{"sky:cloudSoftness","How wispy the edges are."},{"sky:cloudScale","Bigger number, bigger clouds."},
            {"sky:cloudHeight","How high the clouds float."},{"sky:cloudOpacity","How see-through the clouds are."},{"sky:cloudLayers","One or two layers of cloud."},{"sky:cloudSeed","A different number gives different cloud shapes."},
            {"sky:cloudColor","Colour of the sunlit side of clouds."},{"sky:cloudShadow","Colour of the shaded side of clouds."},{"sky:windDirection","Which way the clouds drift."},{"sky:windSpeed","How fast the clouds drift."},
            {"sky:panoramaOpacity","How much the picture covers the sky colours."},{"sky:panoramaBrightness","Brightness of the picture."},{"sky:panoramaTint","A colour multiplied over the picture."},
            {"sky:panoramaPitch","Moves the picture up or down."},{"sky:panX","Slides the picture sideways."},{"sky:panY","Slides the picture upwards."},
            {"sky:rotation","Turns the picture and stars round."},{"sky:rotationSpeed","Keeps turning at this many degrees a second."},{"sky:dayMinutes","Length of a whole day in play. 0 stops time."},{"sky:timeOfDay","Hour the day starts at."},
            {"sky:lightWorld","On: the sky lights the level. Off: your own lights do."},{"sky:ambient","Light that reaches everywhere, even shade."},{"sky:fogDistance","How far you can see before fog. 0 is no fog."}};
        constexpr DetailHelp kWidgetHelp[]={
            {"text","The words shown on screen."},{"fontFile","Which font the words use."},{"fontSize","How big the words are."},{"bold","Thicker letters."},{"italic","Slanted letters."},{"underline","A line under the words."},
            {"renderSize","How detailed the letters are drawn. It does not change their size."},{"supersample","Smooths letters by drawing them larger and shrinking them."},{"fontQuality","Normal or crisp letter edges."},
            {"shadowColor","Colour of the shadow behind the words."},{"shadowX","How far right the shadow falls."},{"shadowY","How far down the shadow falls."},{"outlineColor","Colour of the line round the letters."},{"outlineWidth","Thickness of the line round the letters."},
            {"width","How wide it is. Default sizes itself."},{"height","How tall it is. Default sizes itself."},{"visible","Off hides it in the game."},{"enabled","Off means it cannot be pressed."},
            {"translateX","Moves it a little without moving anything else."},{"gap","Space between the things inside."},{"padding","Space round the inside edge."},{"grow","Fill takes up spare room. Auto takes only what it needs."},
            {"align","Lines up the things inside, across the box."},{"justify","Spreads the things inside along the box."},{"self","Lines up just this one."},{"style","A saved look from the theme."},
            {"value","How full it is, from 0 to 1."},{"scaleMode","How the inside shrinks or grows to fit."},{"screenRules","Different settings for different screen sizes."},
            {"fillImage","Picture that shows how full it is."},{"backImage","Picture behind the fill."},{"frameImage","Picture drawn on top, round the edge."},{"maskImage","The fill stays inside this shape."},{"shineImage","A highlight that slides over the fill."},
            {"fillMode","Which way it fills up."},{"shineBlend","How the shine mixes with what is under it."},{"lowColor","Colour it turns when running low."},{"lowAt","Counts as low below this, from 0 to 1."},
            {"trailColor","Shows what was just lost."},{"segments","Splits the bar into this many pieces."},{"shineSpeed","How fast the shine moves."},{"bindTo","Follows this variable by itself. No graph needed."},{"bindMax","The variable's value when completely full."},
            {"minWidth","Never narrower, or wider, than this."},{"minHeight","Never shorter, or taller, than this."},{"columns","How many columns the grid has."},{"columnWidth","Width of each column."},{"rowHeight","Height of each row."},
            {"low","Smallest value."},{"high","Largest value."},{"step","How much one press moves it."},{"checked","Whether it starts ticked."},{"wrap","Long text moves onto new lines."},{"count","How many items the list holds."},
            {"gridSlot","Which cell of the grid: row, column, rows, columns."},{"anchor","Which point of the box it sticks to."},{"offset","Distance from the anchor point."}};
        const char* detailHelp(const std::string& key)
        {
            for(const auto& help:kDetailHelp)if(key==help.key)return help.text;
            return nullptr;
        }
        std::string detailTitle(std::string name)
        {
            if(!name.empty())name[0]=static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
            return name;
        }
        std::string detailHex(const gpu::Color& c)
        {
            char hex[8];std::snprintf(hex,sizeof(hex),"#%02X%02X%02X",static_cast<unsigned>(std::clamp(c.r,0.f,1.f)*255.f+0.5f),static_cast<unsigned>(std::clamp(c.g,0.f,1.f)*255.f+0.5f),static_cast<unsigned>(std::clamp(c.b,0.f,1.f)*255.f+0.5f));
            return hex;
        }
        float detailHeight(const BlueprintWorkspace::SheetRow& row)
        {
            using T=BlueprintWorkspace::SheetType;
            if(row.type==T::Header)return kDetailHead;
            if(row.type==T::Chips)return kDetailChip*static_cast<float>((row.options.size()+2)/3)+2;
            if(row.type==T::Buttons)return 32;
            return kDetailRow;
        }
    }

    float BlueprintWorkspace::detailTop() const{return kBottom-m_sceneDetailsHeight+62;}

    bool BlueprintWorkspace::skyShown() const{return m_skySelected&&m_placementSelectedId.empty();}

    std::vector<BlueprintWorkspace::SheetRow> BlueprintWorkspace::detailRows() const
    {
        using T=SheetType;
        std::vector<SheetRow> rows;
        const auto owner=assetScreen();
        const auto closed=[&](const std::string& key){return std::find(m_detailClosed.begin(),m_detailClosed.end(),key)!=m_detailClosed.end();};
        std::string section;bool open=true;
        const auto head=[&](const std::string& key,const std::string& label)
        {
            section=key;open=!m_sceneDetailsQuery.empty()||!closed(key);
            SheetRow row;row.type=T::Header;row.key=key;row.label=label;row.on=open;rows.push_back(std::move(row));
        };
        const auto add=[&](T type,std::string key,std::string label,std::string value={})->SheetRow*
        {
            if(!open||!outlinerMatch(label,key,section,m_sceneDetailsQuery))return nullptr;
            SheetRow row;row.type=type;row.key=std::move(key);row.label=std::move(label);row.values={std::move(value)};rows.push_back(std::move(row));
            return &rows.back();
        };

        // A search leaves no heading with nothing under it.
        const auto finish=[&]
        {
            if(!m_sceneDetailsQuery.empty())for(size_t i=rows.size();i-->0;)
                if(rows[i].type==T::Header&&(i+1==rows.size()||rows[i+1].type==T::Header))rows.erase(rows.begin()+static_cast<std::ptrdiff_t>(i));
        };
        if(skyShown())
        {
            const auto* setup=m_document.sceneSky(owner);
            if(!setup)return rows;
            SkySettings sky;skyPreset(sky,"sunny");skyParse(sky,*setup);
            const std::string preset=setup->rfind("preset=",0)==0?setup->substr(7,setup->find(';')-7):std::string();
            head("sky:Preset","Preset");
            if(auto* row=add(T::Chips,"sky:preset","Preset",setup->empty()?"None":detailTitle(preset)))
            {
                u32 count=0;const char* const* names=skyPresetNames(count);
                for(u32 i=0;i<count;++i)row->options.push_back(detailTitle(names[i]));
                row->options.push_back("None");
            }
            SkySettings plain;skyPreset(plain,preset.empty()?"sunny":preset.c_str());
            u32 count=0;const SkyField* fields=skyFields(count);
            std::string group;
            for(u32 i=0;i<count&&!setup->empty();++i)
            {
                const auto& f=fields[i];
                if(group!=f.group)
                {
                    group=f.group;head("sky:"+group,group);
                    if(group=="Panorama")if(auto* row=add(T::Choice,"sky:panorama","Picture",sky.panorama.empty()?"None":sky.panorama.substr(sky.panorama.rfind('/')+1)))
                    {
                        row->options={"None"};row->results={""};
                        for(const auto& file:m_skyPictures){row->options.push_back(file);row->results.push_back("asset:picture/"+file);}
                        row->changed=!sky.panorama.empty();
                    }
                }
                const std::string key=std::string("sky:")+f.key;
                if(f.color){if(auto* row=add(T::Colour,key,f.label,detailHex(sky.*f.color))){row->reset=detailHex(plain.*f.color);row->changed=row->reset!=row->values[0];}}
                else if(std::string(f.key)=="lightWorld"){if(auto* row=add(T::Toggle,key,"Light the world",sky.lightWorld>0.5f?"1":"0"))row->results={"0","1"};}
                else if(auto* row=add(T::Number,key,f.label,sceneNumber(std::round(sky.*f.number*1000.f)/1000.f))){row->low=f.low;row->high=f.high;row->reset=sceneNumber(std::round(plain.*f.number*1000.f)/1000.f);row->changed=row->reset!=row->values[0];}
            }
            finish();return rows;
        }

        const auto markers=actorMarkers(m_document,owner);
        const auto selected=std::find_if(markers.begin(),markers.end(),[&](const ActorMarker& m){return m.id==m_placementSelectedId;});
        if(selected==markers.end())return rows;
        const bool locked=sceneLocked(selected->id);
        const auto name=sceneInstanceValues(m_document,*selected,owner,3)[0];
        head("actor:Actor","Actor");
        add(T::Text,"name","Name",name.empty()?selected->label:name);
        head("actor:Transform","Transform");
        const char* transforms[]={"Location","Rotation","Scale"};
        for(unsigned r=0;r<3;++r)
        {
            auto values=sceneInstanceValues(m_document,*selected,owner,r);
            for(const auto& other:markers)if(other.id!=selected->id&&sceneHas(m_sceneMulti,other.id))
            {const auto theirs=sceneInstanceValues(m_document,other,owner,r);for(unsigned k=0;k<3;++k)if(values[k]!=theirs[k])values[k]="Mixed";}
            const unsigned mode=m_gizmoAxis<0?0:m_gizmoMode;
            if(m_sceneDragPreview&&r==mode&&selected->graph==m_placementGraph&&selected->node==m_placementNode)
                for(unsigned axis=0;axis<3;++axis)values[axis]=sceneNumber(m_sceneDragValues[axis]);
            if(auto* row=add(T::Vector,"xf:"+std::to_string(r),transforms[r])){row->values={values[0],values[1],values[2]};row->wired=sceneInstanceWired(m_document,*selected,r);}
        }
        if(auto* row=add(T::Choice,"collision","Collision","Inherit class"))
        {
            for(unsigned i=0;i<placedCollisionCount;++i){row->options.push_back(placedCollisionChoices[i].label);row->results.push_back(placedCollisionChoices[i].value);}
            const auto shown=[&](const ActorMarker& marker)
            {
                for(const auto& v:m_document.graphs[marker.graph].nodes[marker.node].values)if(v.pin=="collisionOverride")
                {
                    for(const auto& choice:placedCollisionChoices)if(v.value==choice.value)return std::string(choice.label);
                    return v.value;
                }
                return std::string("Inherit class");
            };
            row->values={shown(*selected)};
            for(const auto& other:markers)if(sceneHas(m_sceneMulti,other.id)&&shown(other)!=row->values[0]){row->values={"Mixed"};break;}
        }
        if(auto* row=add(T::Buttons,"actions","Edit class Open spawn graph"))row->options={"Edit class","Open spawn graph"};

        // What the class gives every copy of this actor.
        std::string json,error;JsonTree tree;
        if(m_document.visualActorSource(selected->asset,json,error)&&tree.parse(json.data(),json.size())&&tree.root()["entities"].count())
        {
            const auto entities=tree.root()["entities"];
            const auto component=std::min<size_t>(m_sceneComponent,entities.count()-1);const auto item=entities[static_cast<u32>(component)];
            const auto* definition=m_document.visualAsset(selected->asset);
            head("actor:Class","Class: "+(definition?definition->title:selected->asset)+" (all copies)");
            if(entities.count()>1)if(auto* row=add(T::Choice,"component","Part",std::string(item["name"].text("Root"))))
                for(u32 i=0;i<entities.count();++i){row->options.push_back(std::string(entities[i]["name"].text("Root")));row->results.push_back(std::to_string(i));}
            const char* groups[]={"Identity","Rendering","Physics","Lighting"};
            for(unsigned group=0;group<4;++group)
            {
                head(std::string("class:")+groups[group],groups[group]);
                for(const auto& p:sceneClassProperties)
                {
                    if(p.category!=group)continue;
                    const std::string prop=p.key,key="cls:"+prop,value=sceneClassValue(item,p.key);
                    const std::string label=prop=="name"?"Part name":prop=="color"?"Tint":prop=="light"?"Light colour":prop=="spotAngle"?"Spot cone":prop=="spotSoftness"?"Spot softness":prop=="bakeSourceRadius"?"Bake radius":prop=="probeRefresh"?"Probe refresh":prop=="probeBox"?"Probe box XYZ":p.label;
                    const DetailRange* range=nullptr;for(const auto& r:kDetailRanges)if(prop==r.key)range=&r;
                    if(range){if(auto* row=add(T::Number,key,label,value)){row->low=range->low;row->high=range->high;}}
                    else if(prop=="twoSided"||prop=="shadow"||prop=="wall"||prop=="lightShadows")
                    {if(auto* row=add(T::Toggle,key,label,value))row->results={"false","true"};}
                    else if(prop=="color"||prop=="light")add(T::Colour,key,label,value);
                    else if(prop=="collision")
                    {
                        // Named shapes here; a size typed in the class editor shows as it is.
                        if(auto* row=add(T::Choice,key,"Collision shape",value.empty()?"Default":value))
                            for(unsigned i=0;i<placedCollisionCount;++i){row->options.push_back(i?placedCollisionChoices[i].label:"Default");row->results.push_back(placedCollisionChoices[i].value);}
                        if(!rows.empty()&&rows.back().key==key)for(unsigned i=1;i<placedCollisionCount;++i)if(value==placedCollisionChoices[i].value)rows.back().values={placedCollisionChoices[i].label};
                    }
                    else if(prop=="skin"){if(auto* row=add(T::Choice,key,label,value.empty()?"Default":value))row->options={};}
                    else add(T::Text,key,label,value);
                    if(!rows.empty()&&rows.back().key==key&&!value.empty()&&prop!="name"&&prop!="wall"&&prop!="collision"&&prop!="model")rows.back().changed=true;
                }
            }
        }
        if(locked)for(auto& row:rows)if(row.type!=T::Header)row.wired=true;
        finish();return rows;
    }

    bool BlueprintWorkspace::commitDetail(const std::string& key,int axis,const std::string& value)
    {
        const auto owner=assetScreen();
        if(key.rfind("sky:",0)==0)
        {
            const auto field=key.substr(4);
            if(field=="preset")return value=="None"?m_document.setSceneSky(owner,"off","",m_status):m_document.setSceneSky(owner,"preset",std::string(1,static_cast<char>(std::tolower(static_cast<unsigned char>(value[0]))))+value.substr(1),m_status);
            if(field=="panorama")
            {
                // A picture brings its own clouds; the Cover slider puts ours back over it.
                if(!value.empty()&&!m_document.setSceneSky(owner,"cloudCover","0",m_status))return false;
                if(value.empty())if(const auto* setup=m_document.sceneSky(owner);setup&&setup->rfind("preset=",0)==0)
                {
                    // Taking the picture away brings the preset's clouds back.
                    SkySettings plain;skyPreset(plain,setup->substr(7,setup->find(';')-7).c_str());
                    if(!m_document.setSceneSky(owner,"cloudCover",sceneNumber(plain.cloudCover),m_status))return false;
                }
                return m_document.setSceneSky(owner,"panorama",value,m_status);
            }
            return m_document.setSceneSky(owner,field,value,m_status);
        }
        if(key=="component"){m_sceneComponent=static_cast<size_t>(std::strtoul(value.c_str(),nullptr,10));return true;}
        const auto markers=actorMarkers(m_document,owner);
        const auto selected=std::find_if(markers.begin(),markers.end(),[&](const ActorMarker& m){return m.id==m_placementSelectedId;});
        if(selected==markers.end())return false;
        if(sceneLocked(selected->id)){m_status="Unlock actor before editing.";return false;}
        const std::string id=selected->id,asset=selected->asset;
        if(key=="name")return applySceneProperty(owner,id,3,-1,value);
        if(key.rfind("xf:",0)==0)
        {
            const auto row=static_cast<unsigned>(key[3]-'0');
            if(sceneInstanceWired(m_document,*selected,row)){m_status="This value is wired. Edit its source graph.";return false;}
            if(axis>=0&&(value.empty()||value=="Mixed"))return true; // left as it was
            if(axis>=0&&value.rfind("by ",0)==0)
            {
                const float delta=std::strtof(value.c_str()+3,nullptr);
                std::vector<std::pair<std::string,std::string>> edits;
                for(const auto& each:sceneSelection())for(const auto& marker:markers)if(marker.id==each)
                {
                    if(sceneLocked(each)||sceneInstanceWired(m_document,marker,row)){m_status="A selected actor is locked or wired.";return false;}
                    auto parts=sceneInstanceValues(m_document,marker,owner,row);
                    auto& part=parts[static_cast<size_t>(axis)];part=sceneNumber(std::strtof(part.c_str(),nullptr)+delta);
                    edits.emplace_back(each,parts[0]+","+parts[1]+","+parts[2]);
                }
                if(!m_document.editSceneActorProperties(owner,edits,sceneInstanceProperties[row],m_status))return false;
                m_placementReady=false;return true;
            }
            return applySceneProperty(owner,id,row,axis,value);
        }
        if(key=="collision")
        {
            // Every selected actor, as one undo step.
            std::vector<std::pair<std::string,std::string>> edits;
            for(const auto& each:sceneSelection())
            {
                if(sceneLocked(each)){m_status="Unlock all selected actors before editing.";return false;}
                edits.emplace_back(each,value);
            }
            if(!m_document.editSceneActorProperties(owner,edits,"collisionOverride",m_status))return false;
            m_placementReady=false;return true;
        }
        if(key.rfind("cls:",0)==0)
        {
            if(!m_document.setVisualActorProperty(asset,m_sceneComponent,key.substr(4),value,m_status))return false;
            m_status="Class property updated for every copy.";return true;
        }
        return false;
    }

    // The sky follows a slider as it is dragged; the project takes the value when the button is let go.
    void BlueprintWorkspace::previewDetail(const std::string& key,const std::string& value)
    {
        const auto* setup=m_document.sceneSky(assetScreen());
        if(key.rfind("sky:",0)!=0||!setup||!m_placementWorld)return;
        SkySettings sky;skyPreset(sky,"sunny");skyParse(sky,*setup);
        const std::string preset=setup->rfind("preset=",0)==0?setup->substr(7,setup->find(';')-7):std::string("sunny");
        if(skySet(sky,key.substr(4),value))m_placementWorld->space().setSkySetup(skyText(sky,preset));
    }

    bool BlueprintWorkspace::updateDetails(Services& s,float gx,float gy,bool left,bool click)
    {
        using T=SheetType;
        Input& input=*s.input;
        const float right=kWidth-m_sceneRightWidth,top=detailTop(),bottom=kBottom-30,full=m_sceneRightWidth-18;
        if(!m_detailDrag.empty())
        {
            const float moved=gx-m_detailDragX;
            if(std::fabs(moved)>3)m_detailDragMoved=true;
            if(m_detailDragMoved)
            {
                float value;
                const bool mixed=m_detailDragText=="Mixed";
                if(m_detailDragHigh>m_detailDragLow)value=m_detailDragLow+(m_detailDragHigh-m_detailDragLow)*std::clamp((gx-m_detailDragFieldX)/std::max(1.f,m_detailDragFieldW),0.f,1.f);
                else value=m_detailDragFrom+moved*(input.raw().keys[static_cast<size_t>(Key::Shift)]?0.01f:m_detailDrag=="xf:1"?0.5f:0.05f);
                const float step=m_detailDragHigh-m_detailDragLow>60?1.f:0.01f;
                m_detailDragValue=sceneNumber(std::round(value/step)*step);
                if(mixed)m_detailDragValue=(value<0?"by ":"by +")+m_detailDragValue;
                previewDetail(m_detailDrag,m_detailDragValue);
            }
            if(!left)
            {
                const auto key=m_detailDrag;const int axis=m_detailDragAxis;m_detailDrag.clear();
                if(m_detailDragMoved)commitDetail(key,axis,m_detailDragValue);
                else
                {
                    // A click without a drag types the value.
                    m_detailEdit=key;m_detailEditAxis=axis;m_visualText=m_detailDragText=="Mixed"?std::string():m_detailDragText;m_sceneInlineReplace=true;m_visualInput=42;input.setTyping(true);
                    m_status="Type a value; Enter or click applies, Escape cancels.";
                }
            }
            return true;
        }
        if(!m_detailMenu.empty())
        {
            if(!click)return true;
            const auto rows=detailRows();
            for(const auto& row:rows)if(row.key==m_detailMenu)
            {
                const float height=comboRowHeight*static_cast<float>(row.options.size()),menuTop=std::max(80.f,std::min(m_detailMenuY,kBottom-height));
                if(gx>=m_detailMenuX&&gx<kWidth-6&&gy>=menuTop&&gy<menuTop+height)
                {
                    const auto at=static_cast<size_t>((gy-menuTop)/comboRowHeight);
                    if(at<row.results.size())commitDetail(row.key,-1,row.results[at]);
                }
                break;
            }
            m_detailMenu.clear();return true;
        }
        if(gx<right||gy<kBottom-m_sceneDetailsHeight+30||gy>=bottom)return false;
        if(gy<top)
        {
            if(click){m_visualInput=24;m_visualText=m_sceneDetailsQuery;m_visualProperty="SEARCH PROPERTIES";m_sceneInlineReplace=false;input.setTyping(true);}
            return true;
        }
        const auto rows=detailRows();
        float total=0;for(const auto& row:rows)total+=detailHeight(row);
        const float most=std::max(0.f,total-(bottom-top));
        if(input.wheel()<0)m_detailScroll+=kDetailRow*2;
        if(input.wheel()>0)m_detailScroll-=kDetailRow*2;
        m_detailScroll=std::clamp(m_detailScroll,0.f,most);
        if(!click)return true;
        float y=top-m_detailScroll;
        for(const auto& row:rows)
        {
            const float h=detailHeight(row),at=y;y+=h;
            if(gy<at||gy>=at+h)continue;
            const float x=right+6,labelW=full*(row.type==T::Vector?0.34f:kDetailLabel),fx=x+labelW,fw=full-labelW; // three boxes need the room
            if(row.type==T::Header)
            {
                const auto found=std::find(m_detailClosed.begin(),m_detailClosed.end(),row.key);
                if(found==m_detailClosed.end())m_detailClosed.push_back(row.key);else m_detailClosed.erase(found);
                return true;
            }
            if(row.type==T::Chips)
            {
                const float cw=full/3.f;
                const auto n=static_cast<size_t>((gy-at)/kDetailChip)*3+std::min<size_t>(2,static_cast<size_t>(std::max(0.f,gx-x)/cw));
                if(n<row.options.size())commitDetail(row.key,-1,row.options[n]);
                return true;
            }
            if(row.type==T::Buttons)
            {
                const auto markers=actorMarkers(m_document,assetScreen());
                const auto selected=std::find_if(markers.begin(),markers.end(),[&](const ActorMarker& m){return m.id==m_placementSelectedId;});
                if(selected==markers.end())return true;
                if(gx<x+full*0.5f){const auto id=selected->asset;rememberVisualTab();leaveVisualTab();openActorViewport(id);}
                else{const auto graph=selected->graph,node=selected->node;leaveVisualTab();selectGraph(graph);m_selection=node;m_selectedNodes={node};m_status="Selected scene instance's spawn node.";}
                return true;
            }
            if(row.changed&&!row.wired&&gx>=fx-20&&gx<fx)
            {
                if(row.key.rfind("cls:",0)==0){const auto markers=actorMarkers(m_document,assetScreen());for(const auto& m:markers)if(m.id==m_placementSelectedId)m_sceneClassEditAsset=m.asset;}
                commitDetail(row.key,-1,row.reset);return true;
            }
            if(gx<fx)return true;
            if(row.wired){m_status=sceneLocked(m_placementSelectedId)?"Unlock actor before editing.":"This value is wired. Edit its source graph.";return true;}
            const auto markers=actorMarkers(m_document,assetScreen());
            const auto selected=std::find_if(markers.begin(),markers.end(),[&](const ActorMarker& m){return m.id==m_placementSelectedId;});
            if(selected!=markers.end())m_sceneClassEditAsset=selected->asset;
            if(row.type==T::Toggle)
            {
                // Unset leaves it to the engine; the first click sets it on.
                const auto& v=row.values[0];
                commitDetail(row.key,-1,v.empty()?row.results[1]:v==row.results[1]?row.results[0]:row.results[1]);
                return true;
            }
            if(row.type==T::Colour)
            {
                if(row.key.rfind("sky:",0)==0){m_skyColourKey=row.key.substr(4);startRGB(row.values[0].substr(1),false,1);m_visualInput=41;}
                else
                {
                    float c[4]={1,1,1,1};std::sscanf(row.values[0].c_str(),"%f,%f,%f,%f",&c[0],&c[1],&c[2],&c[3]);
                    m_detailEdit=row.key.substr(4);startRGB(detailHex({c[0],c[1],c[2],1}).substr(1),true,c[3]);m_visualInput=26;
                }
                input.setTyping(true);return true;
            }
            if(row.type==T::Choice)
            {
                if(row.key=="cls:skin")
                {
                    m_visualProperty="skin";m_visualText=row.values[0]=="Default"?std::string():row.values[0];
                    m_sceneTextureFiles=imageFiles(s);m_sceneTextureFirst=0;
                    m_visualInput=27;input.setTyping(false);refreshSceneTexturePicker(s);return true;
                }
                if(row.key=="sky:panorama")m_skyPictures=imageFiles(s,"picture/"); // pictures dropped in since
                m_detailMenu=row.key;m_detailMenuX=fx;m_detailMenuY=at+h;return true;
            }
            const float resetW=row.type==T::Vector?18.f:0.f;
            if(row.type==T::Vector&&gx>=x+full-resetW){commitDetail(row.key,-1,row.key=="xf:0"?"0,0,0":"");return true;}
            if(row.type==T::Text){m_detailEdit=row.key;m_detailEditAxis=-1;m_visualText=row.values[0];m_sceneInlineReplace=true;m_visualInput=42;input.setTyping(true);return true;}
            const float cell=row.type==T::Vector?(fw-resetW)/3.f:fw;
            const int axis=row.type==T::Vector?std::clamp(static_cast<int>((gx-fx)/cell),0,2):-1;
            const auto& shown=row.values[static_cast<size_t>(std::max(0,axis))];
            m_detailDrag=row.key;m_detailDragAxis=axis;m_detailDragX=gx;m_detailDragMoved=false;m_detailDragText=shown;
            m_detailDragFrom=std::strtof(shown.c_str(),nullptr);m_detailDragValue=shown;
            m_detailDragLow=row.low;m_detailDragHigh=row.high;m_detailDragFieldX=fx;m_detailDragFieldW=cell;
            return true;
        }
        return true;
    }

    void BlueprintWorkspace::drawDetails(Canvas& c)
    {
        using T=SheetType;
        const float right=kWidth-m_sceneRightWidth,panel=kBottom-m_sceneDetailsHeight,top=detailTop(),bottom=kBottom-30,full=m_sceneRightWidth-18;
        c.rect(right,panel,m_sceneRightWidth,m_sceneDetailsHeight,studioPanel);studioSection(c,right+1,panel,m_sceneRightWidth-1,30);
        const auto markers=actorMarkers(m_document,assetScreen());
        const auto selected=std::find_if(markers.begin(),markers.end(),[&](const ActorMarker& m){return m.id==m_placementSelectedId;});
        const std::string title=skyShown()?"DETAILS / Sky":selected==markers.end()?"DETAILS":sceneSelection().size()>1?"DETAILS / "+std::to_string(sceneSelection().size())+" selected":"DETAILS / "+selected->label;
        c.clip(right+8,panel,m_sceneRightWidth-16,30);c.text(*m_font,title.c_str(),right+8,panel+7,accent);c.noClip();
        const auto rows=detailRows();
        if(rows.empty()&&m_sceneDetailsQuery.empty())
        {
            c.paragraph(*m_font,"Select an actor or the Sky in the World Outliner to edit it here.",right+12,panel+42,m_sceneRightWidth-24,muted);
            return;
        }
        drawInspectorField(c,right+6,panel+33,m_sceneRightWidth-12,24,m_sceneDetailsQuery.empty()?"Search properties...":m_sceneDetailsQuery,false);
        float total=0;for(const auto& row:rows)total+=detailHeight(row);
        m_detailScroll=std::clamp(m_detailScroll,0.f,std::max(0.f,total-(bottom-top)));
        const bool quiet=!m_visualInput&&m_detailMenu.empty()&&!m_sceneViewMenu;
        const auto hover=[&](float x,float y,float w,float h){return quiet&&m_studioPointerY>=top&&m_studioPointerY<bottom&&in(m_studioPointerX,m_studioPointerY,x,y,x+w,y+h);};
        // Rows that would be cut by an edge are left out, so nothing is drawn over the header or the status bar.
        float y=top-m_detailScroll;
        for(const auto& row:rows)
        {
            const float h=detailHeight(row),at=y;y+=h;
            if(at<top-0.5f||at+h>bottom+0.5f)continue;
            const float x=right+6,labelW=full*(row.type==T::Vector?0.34f:kDetailLabel),fx=x+labelW,fw=full-labelW; // three boxes need the room
            if(row.type==T::Header)
            {
                c.rect(x,at+1,full,h-3,studioRaised);studioExpander(c,x+10,at+h*0.5f,row.on,accent);
                c.clip(x+20,at,full-22,h);c.text(*m_font,row.label.c_str(),x+20,at+3,text);c.noClip();
                continue;
            }
            if(row.type==T::Chips)
            {
                const float cw=full/3.f;
                for(size_t i=0;i<row.options.size();++i)
                {
                    const float cx=x+cw*static_cast<float>(i%3),cy=at+kDetailChip*static_cast<float>(i/3);const bool on=row.options[i]==row.values[0];
                    studioButton(c,cx+1,cy+1,cw-3,kDetailChip-3,on?studioSelected:hover(cx,cy,cw,kDetailChip)?studioShade(studioRaised,1.28f):studioRaised,on?accent:studioBorder);
                    c.clip(cx+2,cy,cw-5,kDetailChip);c.text(*m_font,row.options[i].c_str(),cx+cw*0.5f,cy+4,text,Align::Center);c.noClip();
                }
                continue;
            }
            if(row.type==T::Buttons)
            {
                for(size_t i=0;i<2;++i)
                {
                    const float bx=x+full*0.5f*static_cast<float>(i),bw=full*0.5f-3;
                    studioButton(c,bx,at+2,bw,28,hover(bx,at,bw,h)?studioShade(studioRaised,1.28f):studioRaised,studioBorder);
                    c.clip(bx+3,at,bw-6,h);c.text(*m_font,row.options[i].c_str(),bx+bw*0.5f,at+7,text,Align::Center);c.noClip();
                }
                continue;
            }
            if(hover(x,at,full,h))c.rect(x,at,full,h,studioShade(studioPanel,1.18f));
            c.clip(x+2,at,labelW-(row.changed?22:6),h);c.text(*m_font,row.label.c_str(),x+4,at+4,row.changed?text:muted);c.noClip();
            if(row.changed&&!row.wired)detailResetArrow(c,fx-11,at+h*0.5f,accent,studioPanel);
            const Color ink=row.wired?muted:text;
            const bool editing=m_visualInput==42&&m_detailEdit==row.key,dragging=m_detailDrag==row.key&&m_detailDragMoved;
            const auto field=[&](float px,float pw,const std::string& value,bool active,float fill)
            {
                c.roundRect(px,at+2,pw-2,h-4,3,studioCanvas);
                if(fill>0)c.roundRect(px,at+2,(pw-2)*std::min(1.f,fill),h-4,3,studioSelected);
                c.roundLine(px,at+2,pw-2,h-4,3,1,active?accent:studioBorder);
                c.clip(px+4,at,pw-10,h);
                if(active)drawEntryText(c,m_visualText.c_str(),px+5,at+4,text,true,nullptr,Align::Left,pw-12);
                else c.text(*m_font,value.c_str(),px+5,at+4,ink);
                c.noClip();
            };
            if(row.type==T::Number)
            {
                const auto value=dragging?m_detailDragValue:row.values[0];
                const float fill=value.empty()?0.f:(std::strtof(value.c_str(),nullptr)-row.low)/std::max(0.0001f,row.high-row.low);
                field(fx,fw,value.empty()?"Default":value,editing,editing?0.f:fill);
            }
            else if(row.type==T::Vector)
            {
                const float cell=(fw-18)/3.f;const Color axis[3]={{0.86f,0.33f,0.31f,1},{0.45f,0.74f,0.35f,1},{0.33f,0.55f,0.90f,1}};
                for(int i=0;i<3;++i)
                {
                    const float px=fx+cell*static_cast<float>(i);
                    field(px,cell,dragging&&m_detailDragAxis==i?m_detailDragValue:row.values[static_cast<size_t>(i)],editing&&m_detailEditAxis==i,0);
                    c.rect(px,at+3,3,h-6,axis[i]);
                }
                detailResetArrow(c,x+full-9,at+h*0.5f,row.wired?muted:accent,studioPanel);
            }
            else if(row.type==T::Toggle)
            {
                const auto& v=row.values[0];
                if(v.empty()){c.roundRect(fx,at+5,34,h-10,8,studioCanvas);c.roundLine(fx,at+5,34,h-10,8,1,studioBorder);c.circle(fx+17,at+h*0.5f,5,muted);c.text(*m_font,"Default",fx+42,at+4,muted);}
                else
                {
                    const bool on=v==row.results[1];
                    c.roundRect(fx,at+5,34,h-10,8,on?studioAction:studioCanvas);c.roundLine(fx,at+5,34,h-10,8,1,on?accent:studioBorder);
                    c.circle(on?fx+25:fx+9,at+h*0.5f,6,on?text:muted);c.text(*m_font,on?"On":"Off",fx+42,at+4,ink);
                }
            }
            else if(row.type==T::Colour)
            {
                float v[3]={1,1,1};const auto& value=row.values[0];
                if(!value.empty()&&value[0]=='#'){unsigned n=0;blueprintParseRGB(value,n);const auto rgb=rgbColour(n,{1,1,1,1});v[0]=rgb.r;v[1]=rgb.g;v[2]=rgb.b;}
                else std::sscanf(value.c_str(),"%f,%f,%f",&v[0],&v[1],&v[2]);
                c.roundRect(fx,at+3,fw-2,h-6,3,{v[0],v[1],v[2],1});c.roundLine(fx,at+3,fw-2,h-6,3,1,studioBorder);
                if(value.empty())c.text(*m_font,"Default",fx+5,at+4,{0.1f,0.1f,0.1f,1});
            }
            else if(row.type==T::Choice)
            {
                studioCombo(c,*m_font,fx,at+2,fw-2,row.values[0]);
            }
            else
            {
                // A model is known by its file name; the whole path shows while it is being typed.
                const auto& v=row.values[0];
                field(fx,fw,v.empty()?"Default":row.key=="cls:model"?v.substr(v.find_last_of("/:")+1):v,editing,0);
            }
        }
        if(total>bottom-top)
        {
            const float track=bottom-top,thumb=std::max(20.f,track*track/total);
            c.roundRect(kWidth-8,top+(track-thumb)*m_detailScroll/(total-track),4,thumb,2,muted);
        }
    }

    void BlueprintWorkspace::drawDetailMenu(Canvas& c)
    {
        if(m_detailMenu.empty())return;
        for(const auto& row:detailRows())if(row.key==m_detailMenu)
        {
            const float height=comboRowHeight*static_cast<float>(row.options.size()),menuTop=std::max(80.f,std::min(m_detailMenuY,kBottom-height));
            for(size_t i=0;i<row.options.size();++i)
            {
                const float yy=menuTop+comboRowHeight*static_cast<float>(i);
                studioComboOption(c,*m_font,m_detailMenuX,yy,kWidth-6-m_detailMenuX,row.options[i],row.options[i]==row.values[0],
                    in(m_studioPointerX,m_studioPointerY,m_detailMenuX,yy,kWidth-6,yy+comboRowHeight));
            }
        }
    }

    void BlueprintWorkspace::drawDetailHelp(Canvas& c)
    {
        if(m_visualInput||!m_detailMenu.empty()||!m_detailDrag.empty()||m_sceneViewMenu)return;
        const float x=kWidth-m_sceneRightWidth+6,full=m_sceneRightWidth-18,top=detailTop(),bottom=kBottom-30;
        if(m_studioPointerX<x||m_studioPointerX>=x+full*kDetailLabel||m_studioPointerY<top||m_studioPointerY>=bottom)return;
        float y=top-m_detailScroll;
        for(const auto& row:detailRows())
        {
            const float h=detailHeight(row),at=y;y+=h;
            if(row.type==SheetType::Header||m_studioPointerY<at||m_studioPointerY>=at+h||at<top-0.5f||at+h>bottom+0.5f)continue;
            const char* help=detailHelp(row.key);if(!help)return;
            // Beside the panel, so it never covers the value it explains.
            const float w=250,bx=x-w-14,by=std::min(at,kBottom-96.f);
            c.roundRect(bx,by,w,64,4,studioRaised);c.roundLine(bx,by,w,64,4,1,accent);
            c.paragraph(*m_font,help,bx+10,by+8,w-20,text);
            return;
        }
    }

    // Drawn in the designer's own coordinates, to the left of the property list.
    void BlueprintWorkspace::drawWidgetHelp(Canvas& c)
    {
        const auto layout=widgetLayout();
        if(!layout.wide||m_widgetSelection.empty()||m_visualInput||m_targetResolutionMenu||m_widgetDragging)return;
        const auto* page=m_document.visualAsset(m_visualSelection);JsonTree tree;
        if(!page||!tree.parse(page->source.data(),page->source.size()))return;
        const float x=(m_studioPointerX-modalX()-630-layout.rightDx)/layout.rightScale+630,y=m_studioPointerY-modalY()-layout.propsDy;
        if(x<630||x>=760||y<439||y>=layout.propertyEnd)return;
        auto properties=widgetDetailsFor(tree.root(),m_widgetSelection,m_widgetAdvanced);
        if(!m_widgetPropertyQuery.empty())return; // a filtered list has its own order
        for(const std::string key:{"maxWidth","maxHeight","translateY"})properties.erase(std::remove_if(properties.begin(),properties.end(),[&](const char* q){return key==q;}),properties.end());
        const size_t at=m_widgetPropertyFirst+static_cast<size_t>((y-439)/26.f);
        if(at>=properties.size())return;
        for(const auto& help:kWidgetHelp)if(std::string(properties[at])==help.key)
        {
            const float w=250,bx=630+layout.rightDx-w-10,by=std::min(439+26.f*static_cast<float>(at-m_widgetPropertyFirst)+layout.propsDy,kBottom-modalY()-96.f);
            c.roundRect(bx,by,w,64,4,studioRaised);c.roundLine(bx,by,w,64,4,1,accent);
            c.paragraph(*m_font,help.text,bx+10,by+8,w-20,text);
            return;
        }
    }

    // The outliner's pinned row for the sky, above the actors.
    void BlueprintWorkspace::drawSkyRow(Canvas& c)
    {
        const float x=kWidth-m_sceneRightWidth+6,w=m_sceneRightWidth-12;
        c.rect(x,142,w,26,skyShown()?studioSelected:studioRaised);
        const Color sun={0.98f,0.76f,0.30f,1};
        c.circle(x+14,155,5,sun);for(unsigned i=0;i<8;++i){const float a=static_cast<float>(i)*0.785398f;c.circle(x+14+std::cos(a)*9,155+std::sin(a)*9,1.3f,sun);}
        c.text(*m_font,"Sky",x+32,146,text);
        const auto* setup=m_document.sceneSky(assetScreen());
        std::string state="None";
        if(setup&&setup->rfind("preset=",0)==0)state=detailTitle(setup->substr(7,setup->find(';')-7));
        c.text(*m_font,state.c_str(),x+w-8,146,muted,Align::Right);
    }

    void BlueprintWorkspace::selectSky(Services& s)
    {
        m_skySelected=true;m_placementSelectedId.clear();m_sceneMulti.clear();m_detailScroll=0;m_detailMenu.clear();
        m_skyPictures=imageFiles(s,"picture/");
        m_status="Sky: pick a preset, then drag any value. Saved with this screen.";
    }
}
