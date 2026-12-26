// The left panel, included at the end of blueprint_workspace.cpp: one tree for everything the Blueprint
// owns. Each section adds with the button on its own header; right-click a row for what can be done to it.
namespace nx
{
    namespace
    {
        constexpr float kPanelRow=27,kPanelMenuRow=28,kPanelMenuW=196;
        constexpr const char* kPanelVariables="panel:variables";
        constexpr const char* kPanelComponents="panel:components";
        constexpr const char* kPanelFunctions="category:2";
    }

    float BlueprintWorkspace::panelListTop() const{return kTop+30.f;}

    std::vector<BlueprintWorkspace::PanelPane> BlueprintWorkspace::panelPanes() const
    {
        std::vector<PanelPane> panes(2);
        for(auto& row:panelRows())
            panes[row.kind==PanelKind::Variable||row.key==kPanelVariables?1:0].rows.push_back(std::move(row));
        const float height=kBottom-4-panelListTop();
        const size_t all=static_cast<size_t>(std::max(2.f,std::floor((height-6)/kPanelRow)));
        // Variables take what they need, up to two fifths; the graphs have the rest.
        const size_t lower=std::min(panes[1].rows.size(),std::max<size_t>(1,all*2/5));
        panes[0].visible=all-lower;panes[0].top=panelListTop();
        panes[1].visible=lower;panes[1].top=kBottom-4-kPanelRow*static_cast<float>(lower);
        for(unsigned i=0;i<2;++i)
        {
            auto& pane=panes[i];const size_t over=pane.rows.size()>pane.visible?pane.rows.size()-pane.visible:0;
            pane.first=std::min(i?m_panelVariableFirst:m_panelFirst,over);
        }
        return panes;
    }

    std::vector<BlueprintWorkspace::PanelRow> BlueprintWorkspace::panelRows() const
    {
        std::vector<PanelRow> rows;
        const auto closed=[&](const std::string& key)
        {return std::find(m_navigationCollapsed.begin(),m_navigationCollapsed.end(),key)!=m_navigationCollapsed.end();};
        std::string owner;bool oneOwner=true;
        for(const auto& g:m_document.graphs){if(owner.empty())owner=g.owner;else if(g.owner!=owner)oneOwner=false;}
        bool functions=false;
        const auto addFunctions=[&]{if(!functions){rows.push_back({PanelKind::Section,kPanelFunctions,"Functions"});functions=true;}};
        for(const auto& item:navigationRows())
        {
            if(item.graph>=m_document.graphs.size())
            {
                // Keep Functions in its usual place, and always there to add to.
                if(item.key=="category:3"||item.key=="category:4"||item.key=="category:5"||item.key=="category:6")addFunctions();
                if(item.key==kPanelFunctions)functions=true;
                rows.push_back({PanelKind::Section,item.key,item.label,"",item.graph,item.depth});
                continue;
            }
            const auto& g=m_document.graphs[item.graph];
            PanelRow row{PanelKind::Graph,"graph",oneOwner?g.name:item.label,"",item.graph,std::max(1u,item.depth)};
            if(!g.comments.empty()){const auto bar=g.comments.front().title.find(" | ");if(bar!=std::string::npos&&bar<=16)row.tag=g.comments.front().title.substr(0,bar);}
            rows.push_back(std::move(row));
        }
        addFunctions();
        const auto variables=variableRows();
        rows.push_back({PanelKind::Section,kPanelVariables,"Variables"});
        if(!closed(kPanelVariables))for(size_t i=0;i<variables.size();++i)
            rows.push_back({PanelKind::Variable,"variable",std::string(variables[i].global?"Global / ":"")+variables[i].field.name,variables[i].field.type,i,1});
        const auto components=componentNavigation();
        if(!components.empty())
        {
            rows.push_back({PanelKind::Section,kPanelComponents,"Components"});
            if(!closed(kPanelComponents))for(size_t i=0;i<components.size();++i)
                rows.push_back({PanelKind::Component,"component",components[i].label,"",i,std::min(components[i].depth,4u)+1});
        }
        return rows;
    }

    std::vector<std::string> BlueprintWorkspace::panelMenuItems() const
    {
        if(m_panelMenu.kind==PanelKind::Variable)return {"Edit variable","Delete variable"};
        if(m_panelMenu.kind!=PanelKind::Graph||m_panelMenu.index>=m_document.graphs.size())return {};
        const auto& g=m_document.graphs[m_panelMenu.index];
        if(g.kind!="event")return {"Open","Delete function"};
        return {"Open",g.owner.rfind("behaviour:",0)==0?"Delete whole class":"Delete whole screen"};
    }

    void BlueprintWorkspace::panelChoose(Services& s,size_t item)
    {
        const auto row=m_panelMenu;m_panelMenuOpen=false;
        if(row.kind==PanelKind::Variable)
        {
            const auto variables=variableRows();if(row.index>=variables.size())return;
            const auto& r=variables[row.index];
            if(item==0)
            {
                m_variableFirst=0;resetVariableEditor(r.global);m_focus=10;s.input->setTyping(true);
                m_variableOld=m_variableName=r.field.name;m_variableType=r.field.type;m_variableValue=r.field.value;
                m_variableInitialized=r.field.initialized;m_variableInput=0;m_status="Edit, then Apply.";
                return;
            }
            const auto widget=m_document.widgetGraphAssets()[m_graph];
            if(widget.empty()?m_document.editVariableDeclaration(m_document.graphs[m_graph].owner,std::string(r.global?"global -":"field -")+r.field.name,m_status)
                             :m_document.editWidgetVariable(widget,"-"+r.field.name,m_status))
            {clearWire();rebuildPins();filterCatalogue();m_diagnostic={};m_status="Variable removed. Ctrl+Z brings it back.";}
            return;
        }
        if(row.index>=m_document.graphs.size())return;
        if(item==0){selectGraph(row.index);return;}
        const auto& g=m_document.graphs[row.index];
        const std::string owner=g.owner;
        const bool removed=g.kind!="event"?m_document.removeFunction(row.index,m_status)
            :owner.rfind("behaviour:",0)==0?m_document.removeBehaviour(owner.substr(10),m_status):m_document.removeScreen(owner,m_status);
        if(removed){m_first=0;selectGraph(0);m_status="Deleted. Ctrl+Z brings it back.";}
    }

    bool BlueprintWorkspace::updatePanel(Services& s,float x,float y,bool left,bool right,bool click)
    {
        Input& input=*s.input;
        const bool rightClick=right&&!m_panelRight;m_panelRight=right;
        if(m_panelMenuOpen)
        {
            const auto items=panelMenuItems();
            if(click||rightClick)
            {
                if(click&&in(x,y,m_panelMenuX,m_panelMenuY,m_panelMenuX+kPanelMenuW,m_panelMenuY+kPanelMenuRow*static_cast<float>(items.size())))
                    panelChoose(s,static_cast<size_t>((y-m_panelMenuY)/kPanelMenuRow));
                else m_panelMenuOpen=false;
                return true;
            }
            return true;
        }
        // Scroll to whatever was just opened, from here or from anywhere else.
        if(m_panelShown!=m_graph)
        {
            m_panelShown=m_graph;const auto pane=panelPanes().front();
            for(size_t i=0;i<pane.rows.size();++i)if(pane.rows[i].kind==PanelKind::Graph&&pane.rows[i].index==m_graph)
            {if(i<pane.first)m_panelFirst=i;else if(i>=pane.first+pane.visible)m_panelFirst=i+1-pane.visible;break;}
        }
        if(x>=kLeft-4||y<kTop||y>=kBottom)return false;
        if(click&&y<panelListTop())
        {
            if(in(x,y,kLeft-86,kTop+2,kLeft-4,kTop+26))openSceneBrowser(input);
            else openFloatingPanel(s,static_cast<unsigned>(StudioPanel::Graphs));
            return true;
        }
        const auto panes=panelPanes();const unsigned which=y>=panes[1].top?1u:0u;const auto& pane=panes[which];
        const auto& rows=pane.rows;const size_t visible=pane.visible;
        size_t& first=which?m_panelVariableFirst:m_panelFirst;first=pane.first;
        if(input.wheel()<0&&first+visible<rows.size())first=std::min(rows.size()-visible,first+3);
        if(input.wheel()>0)first-=std::min<size_t>(first,3);
        if(y<pane.top||(!click&&!rightClick))return true;
        const size_t at=pane.first+static_cast<size_t>((y-pane.top)/kPanelRow);
        if(at>=rows.size()||at>=pane.first+visible)return true;
        const auto& row=rows[at];
        if(rightClick)
        {
            m_panelMenu=row;
            const auto items=panelMenuItems();
            if(!items.empty()){m_panelMenuOpen=true;m_panelMenuX=std::min(x,kLeft-20.f);m_panelMenuY=std::min(y,kBottom-kPanelMenuRow*static_cast<float>(items.size())-4);}
            return true;
        }
        if(!left)return true;
        switch(row.kind)
        {
        case PanelKind::Section:
            if(x>=kLeft-40&&row.key=="category:0"){m_edit.clear();m_focus=7;input.setTyping(true);m_status="Type a lowercase screen name, then Enter.";}
            else if(x>=kLeft-40&&row.key==kPanelFunctions){m_edit.clear();m_focus=4;input.setTyping(true);m_status="Type a function name, then Enter.";}
            else if(x>=kLeft-40&&row.key==kPanelVariables){m_variableFirst=0;resetVariableEditor();m_focus=10;input.setTyping(true);m_status="Name the variable, pick a type, then Apply.";}
            else
            {
                const auto found=std::find(m_navigationCollapsed.begin(),m_navigationCollapsed.end(),row.key);
                if(found==m_navigationCollapsed.end())m_navigationCollapsed.push_back(row.key);else m_navigationCollapsed.erase(found);
            }
            break;
        case PanelKind::Graph:selectGraph(row.index);break;
        case PanelKind::Variable:
        {
            const auto variables=variableRows();
            if(row.index<variables.size()){m_quickVariable=variables[row.index];m_quickDrag=true;m_quickX=x;m_quickY=y;clearWire();m_status="Drag "+m_quickVariable.field.name+" into the graph.";}
            break;
        }
        case PanelKind::Component:
        {
            const auto components=componentNavigation();
            if(row.index<components.size())
            {
                const auto item=components[row.index];openActorViewport(item.id);
                if(item.index!=static_cast<size_t>(-1)){m_visualComponent=item.index;m_visualComponentFirst=item.index>2?item.index-2:0;}
            }
            break;
        }
        }
        return true;
    }

    void BlueprintWorkspace::drawPanel(Canvas& c,bool widgetPage)
    {
        studioSection(c,0,kTop,kLeft,28);c.text(*m_font,widgetPage?"MY WIDGET":"MY BLUEPRINT",10,kTop+5,accent);
        c.roundRect(kLeft-86,kTop+2,82,24,4,studioAction);c.text(*m_font,"Screens",kLeft-45,kTop+5,text,Align::Center);
        const auto hovered=[&](float y){return !m_panelMenuOpen&&!modalOpen()&&in(m_studioPointerX,m_studioPointerY,0,y,kLeft-4,y+kPanelRow);};
        const auto panes=panelPanes();
        c.rect(4,panes[1].top-4,kLeft-12,2,studioBorder);
        for(const auto& pane:panes)
        {
        const auto& rows=pane.rows;const size_t visible=pane.visible,first=pane.first;
        for(size_t i=0;i<visible&&first+i<rows.size();++i)
        {
            const auto& row=rows[first+i];const float y=pane.top+kPanelRow*static_cast<float>(i);
            const float indent=10+10.f*static_cast<float>(row.depth);
            c.clip(0,y,kLeft-4,kPanelRow);
            if(row.kind==PanelKind::Section)
            {
                c.rect(4,y+2,kLeft-12,kPanelRow-3,studioRaised);
                const bool shut=std::find(m_navigationCollapsed.begin(),m_navigationCollapsed.end(),row.key)!=m_navigationCollapsed.end();
                if(shut){c.line(indent,y+9,indent+5,y+13,1.5f,muted);c.line(indent+5,y+13,indent,y+17,1.5f,muted);}
                else {c.line(indent,y+11,indent+4,y+16,1.5f,muted);c.line(indent+4,y+16,indent+8,y+11,1.5f,muted);}
                c.text(*m_font,row.label.c_str(),indent+16,y+5,text);
                if(row.key=="category:0"||row.key==kPanelFunctions||row.key==kPanelVariables)
                {
                    const bool over=hovered(y)&&m_studioPointerX>=kLeft-40;
                    c.roundRect(kLeft-36,y+4,24,kPanelRow-7,4,over?studioSelected:studioAction);
                    c.line(kLeft-29,y+14,kLeft-19,y+14,2,text);c.line(kLeft-24,y+9,kLeft-24,y+19,2,text);
                }
                c.noClip();continue;
            }
            const bool open=row.kind==PanelKind::Graph&&row.index==m_graph;
            if(open){c.rect(4,y+1,kLeft-12,kPanelRow-2,studioSelected);c.rect(4,y+1,3,kPanelRow-2,accent);}
            else if(hovered(y))c.rect(4,y+1,kLeft-12,kPanelRow-2,studioChrome);
            std::string tag=row.tag;
            if(row.kind==PanelKind::Variable){const auto variables=variableRows();if(row.index<variables.size())c.circle(indent+5,y+14,4,pinColor(variables[row.index].field.type));}
            else
            {
                const bool event=row.kind==PanelKind::Graph&&m_document.graphs[row.index].kind=="event";
                c.roundLine(indent,y+9,10,10,2,1.5f,event?Color{0.86f,0.37f,0.42f,1}:accent);
            }
            const float tagWidth=tag.empty()?0.f:c.measure(*m_font,tag.c_str()).x;
            const bool room=tagWidth>0&&indent+17+c.measure(*m_font,row.label.c_str()).x+tagWidth+18<kLeft;
            if(room)c.text(*m_font,tag.c_str(),kLeft-14,y+5,muted,Align::Right);
            c.clip(indent+17,y,(room?kLeft-22-tagWidth:kLeft-8)-indent-17,kPanelRow);
            c.text(*m_font,row.label.c_str(),indent+17,y+5,text);
            c.noClip();
        }
        if(rows.size()>visible)
        {
            const float height=kPanelRow*static_cast<float>(visible),thumb=std::max(20.f,height*static_cast<float>(visible)/static_cast<float>(rows.size()));
            c.roundRect(kLeft-6,pane.top+(height-thumb)*static_cast<float>(first)/static_cast<float>(rows.size()-visible),3,thumb,1,muted);
        }
        }
        // Naming something new happens here, beside the button that was pressed.
        if(m_focus==4||m_focus==7)
        {
            c.roundRect(6,kBottom-66,kLeft-12,60,6,studioPanel);c.roundLine(6,kBottom-66,kLeft-12,60,6,1,accent);
            c.text(*m_font,m_focus==4?"New function  (Enter)":"New screen  (Enter)",14,kBottom-62,muted);
            c.rect(12,kBottom-40,kLeft-24,28,studioField);c.clip(16,kBottom-40,kLeft-32,28);
            drawEntryText(c,m_edit.c_str(),18,kBottom-36,text,true,"Name...");c.noClip();
        }
        if(m_panelMenuOpen)
        {
            const auto items=panelMenuItems();
            c.roundRect(m_panelMenuX,m_panelMenuY,kPanelMenuW,kPanelMenuRow*static_cast<float>(items.size()),5,studioPanel);
            c.roundLine(m_panelMenuX,m_panelMenuY,kPanelMenuW,kPanelMenuRow*static_cast<float>(items.size()),5,1,studioBorder);
            for(size_t i=0;i<items.size();++i)
            {
                const float y=m_panelMenuY+kPanelMenuRow*static_cast<float>(i);
                if(in(m_studioPointerX,m_studioPointerY,m_panelMenuX,y,m_panelMenuX+kPanelMenuW,y+kPanelMenuRow))c.rect(m_panelMenuX+2,y+2,kPanelMenuW-4,kPanelMenuRow-4,studioSelected);
                c.text(*m_font,items[i].c_str(),m_panelMenuX+12,y+5,text);
            }
        }
    }
}
