// The right side, included at the end of blueprint_workspace.cpp: the node library above, and what is
// known about the current selection below. Row positions match the input handling in update().
namespace nx
{
    void BlueprintWorkspace::drawLibrary(Canvas& c)
    {
        const float left=kRight+8,width=kWidth-kRight-16,right=left+width;
        studioSection(c,kRight+2,kTop,kWidth-kRight-2,28);c.text(*m_font,"ADD A NODE",kRight+12,kTop+5,accent);
        c.roundRect(left,kTop+38,width,30,4,m_focus==1?studioSelected:studioField);
        c.clip(kRight+12,kTop+38,width-8,30);
        drawEntryText(c,m_query.c_str(),kRight+14,kTop+43,text,m_focus==1,"Search all nodes...",Align::Left,width-12);c.noClip();
        const bool back=m_query.empty()&&!m_paletteGroup.empty();
        const size_t visible=kPaletteRows-(back?1u:0u),maxFirst=m_paletteRows.size()>visible?m_paletteRows.size()-visible:0;
        const float listTop=kTop+80+(back?26.f:0.f),listHeight=26.f*static_cast<float>(visible);
        const float rowWidth=width-(maxFirst?12.f:0.f);
        if(back)
        {
            c.roundRect(left,kTop+80,width,24,4,studioAction);
            c.line(left+14,kTop+87,left+9,kTop+92,1.5f,text);c.line(left+9,kTop+92,left+14,kTop+97,1.5f,text);
            c.text(*m_font,m_paletteGroup.c_str(),left+24,kTop+82,text);
        }
        for(size_t row=0;row<visible&&m_paletteFirst+row<m_paletteRows.size();++row)
        {
            const auto& item=m_paletteRows[m_paletteFirst+row];const float y=listTop+26*static_cast<float>(row);
            const bool hover=!modalOpen()&&in(m_studioPointerX,m_studioPointerY,left,y,left+rowWidth,y+24);
            if(hover)c.roundRect(left,y,rowWidth,24,4,studioSelected);
            const BlueprintNodeSpec* sample=item.spec;
            std::string label,note;
            if(item.spec)
            {
                label=xboxTag(item.spec->id)+item.spec->title;
                note=item.spec->category; // says which "pop" or "clear" this is
            }
            else
            {
                for(const auto* n:m_palette)if(item.group==paletteGroups[paletteGroup(*n)]){sample=n;break;}
                label=item.group;
                const auto open=item.label.rfind(" (");
                if(open!=std::string::npos&&item.label.size()>open+3)note=item.label.substr(open+2,item.label.size()-open-3);
            }
            const Color mark=sample?studioCategory(sample->id,sample):accent;
            c.roundRect(left+4,y+4,4,16,2,mark);
            const float noteWidth=note.empty()?0.f:c.measure(*m_font,note.c_str()).x;
            const bool room=noteWidth>0&&c.measure(*m_font,label.c_str()).x+noteWidth+30<rowWidth;
            if(room)c.text(*m_font,note.c_str(),left+rowWidth-6,y+2,muted,Align::Right);
            c.clip(left+15,y,(room?rowWidth-noteWidth-22:rowWidth-18),24);
            c.text(*m_font,label.c_str(),left+16,y+2,text);c.noClip();
        }
        if(m_paletteRows.empty())c.text(*m_font,"No node matches that.",left+8,listTop+4,muted);
        if(maxFirst)
        {
            const float thumb=std::max(18.f,listHeight*static_cast<float>(visible)/static_cast<float>(m_paletteRows.size()));
            c.roundRect(kWidth-14,listTop+(listHeight-thumb)*static_cast<float>(std::min(m_paletteFirst,maxFirst))/static_cast<float>(maxFirst),4,thumb,2,muted);
        }
        const auto summary=!m_query.empty()?std::to_string(m_palette.size())+" found. Click to add."
            :std::string(m_paletteGroup.empty()?"Pick a group, or just search.":"Click a node to add it.");
        c.clip(kRight+12,kTop+346+kPaletteExtra,width-8,26);
        c.text(*m_font,summary.c_str(),kRight+12,kTop+346+kPaletteExtra,muted);c.noClip();

        const float base=kTop+kPaletteExtra;
        c.rect(kRight,base+372,kWidth-kRight,4,studioBorder);
        studioSection(c,kRight+2,base+377,kWidth-kRight-2,25);c.text(*m_font,"DETAILS",kRight+12,base+379,accent);
        if(m_document.graphs.empty()||m_graph>=m_document.graphs.size())return;
        const auto& graph=m_document.graphs[m_graph];
        const auto line=[&](const std::string& value,float y,const Color& ink)
        {c.clip(left+4,y,width-6,22);c.text(*m_font,value.c_str(),left+6,y+1,ink);c.noClip();};
        if(m_selection>=graph.nodes.size())
        {
            // Nothing selected: say where you are and what to do next.
            line(graph.name,base+410,text);
            float y=base+432;
            if(!graph.comments.empty())
            {
                auto about=graph.comments.front().title;const auto bar=about.find(" | ");
                if(bar!=std::string::npos)about=about.substr(bar+3);
                for(const auto& part:flowWrap(about,28,3)){line(part,y,muted);y+=21;}
            }
            y+=8;
            for(const char* tip:{"Click a node for details.","Right-click the grid to add.","Drag from a pin to connect."})
            {if(y+20>kBottom)break;line(tip,y,muted);y+=21;}
            return;
        }
        const auto& n=graph.nodes[m_selection];const auto* spec=blueprintSpec(n.kind);const auto& pins=m_rows[m_selection];
        const float card=base+405;
        c.roundRect(left,card,width,43,5,studioRaised);c.roundRect(left+4,card+6,4,31,2,studioCategory(n.kind,spec));
        c.clip(left+14,card,width-18,43);
        c.text(*m_font,title(n).c_str(),left+15,card+2,text);
        c.text(*m_font,(spec?spec->category:std::string("Node")).c_str(),left+15,card+22,muted);c.noClip();
        const float field=base+456;
        const auto button=[&](const char* label,float y,const Color& fill)
        {c.roundRect(left,y,width,30,5,fill);c.text(*m_font,label,left+width*0.5f,y+5,text,Align::Center);};
        const bool named=n.kind.rfind("literal:",0)==0||n.kind.rfind("var:",0)==0||n.kind.rfind("global:",0)==0||n.kind.rfind("capture:",0)==0||blueprintNamedCall(n.kind)||blueprintBehaviourReference(n.kind)||n.kind.rfind("data:",0)==0||n.kind.rfind("typed:",0)==0;
        if(named)
        {
            const bool editing=m_focus==2||m_focus==3;
            c.roundRect(left,field,width,30,4,editing?studioSelected:studioField);
            c.clip(left+4,field,width-8,30);drawEntryText(c,(editing?m_edit:n.ref).c_str(),left+6,field+5,text,editing);c.noClip();
            line("Click to edit, Enter applies.",base+490,muted);
        }
        else if(blueprintPhysicsJoint(n.kind))button("Configure joint",field,studioAction);
        else if(n.kind=="camera:sequence")button("Open Sequencer",field,studioAction);
        else if(n.kind=="curve:cubic")button("Edit curve",field,studioAction);
        else
        {
            // The first values this node was given, readable without opening it.
            float y=field;
            for(size_t p=0;p<pins.inputs.size()&&p<pins.fieldValue.size()&&y<field+50;++p)
            {
                if(pins.fieldValue[p].empty())continue;
                const auto name=pins.inputs[p].substr(0,pins.inputs[p].find(':'));
                c.clip(left+4,y,width-6,22);c.text(*m_font,name.c_str(),left+6,y+1,muted);
                c.text(*m_font,pins.fieldValue[p].c_str(),right-6,y+1,text,Align::Right);c.noClip();y+=23;
            }
            if(y==field)line("No values to set.",y,muted);
        }
        button("Edit values",base+520,studioAction);
        c.roundRect(left,kBottom-40,width,32,5,{0.30f,0.18f,0.22f,1});
        c.text(*m_font,"Delete node",left+width*0.5f,kBottom-34,text,Align::Center);
    }
}
