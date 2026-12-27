// Flow aids, included at the end of blueprint_workspace.cpp:
//   Quick jump (Ctrl+K): type a few letters to reach any graph, node or command.
//   Project guide (Ctrl+H): the project's graphs and what each one does, taken from their comments.
namespace nx
{
    namespace
    {
        constexpr float flowJumpX=300,flowJumpY=96,flowJumpW=680,flowRow=34;
        constexpr size_t flowJumpRows=12;
        constexpr float kGuideRow=54;
        std::vector<std::string> flowWrap(const std::string& text,size_t width,size_t limit)
        {
            std::vector<std::string> lines;size_t at=0;
            while(at<text.size()&&lines.size()<limit)
            {
                size_t end=std::min(text.size(),at+width);
                if(end<text.size()){const auto space=text.rfind(' ',end);if(space!=std::string::npos&&space>at)end=space;}
                lines.push_back(text.substr(at,end-at));at=end;
                while(at<text.size()&&text[at]==' ')++at;
            }
            if(at<text.size()&&!lines.empty())lines.back()+="...";
            return lines;
        }
        std::string flowLower(std::string text)
        {
            for(char& ch:text)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return text;
        }
        // Every word typed must appear somewhere in the entry, in any order.
        bool flowMatches(const std::string& entry,const std::string& query)
        {
            const auto hay=flowLower(entry),words=flowLower(query);
            size_t at=0;
            while(at<words.size())
            {
                auto end=words.find(' ',at);if(end==std::string::npos)end=words.size();
                if(end>at&&hay.find(words.substr(at,end-at))==std::string::npos)return false;
                at=end+1;
            }
            return true;
        }
    }

    bool BlueprintWorkspace::flowAvailable() const
    {return m_notice.empty()&&!m_browsing&&(!m_assetBrowser||visualTabOpen())&&!m_tileActive&&!m_playing&&!m_document.graphs.empty()&&(m_jumpOpen||(visualTabOpen()?!m_focus&&!m_visualInput:!modalOpen()));}

    bool BlueprintWorkspace::flowOnGraph() const
    {return !m_actorEditor&&!visualTabOpen()&&m_graph<m_document.graphs.size();}

    std::vector<BlueprintWorkspace::JumpEntry> BlueprintWorkspace::jumpEntries()
    {
        std::vector<JumpEntry> all={
            {"Play test","Run the game  (Ctrl+Enter)",JumpKind::Play},
            {"Project guide","What each part of this project does  (Ctrl+H)",JumpKind::Guide},
            {"Graph editor","Visual scripting",JumpKind::Graph},
            {"Scene editor","Place and move things in the level",JumpKind::Scene},
            {"UI designer (UMG)","Menus and HUD widgets",JumpKind::Widgets}};
        for(size_t i=0;i<m_document.graphs.size();++i)
        {
            const auto& g=m_document.graphs[i];
            std::string about=g.comments.empty()?std::string():g.comments.front().title;
            all.push_back({"Open "+g.owner+" / "+g.name,about,JumpKind::OpenGraph,i});
        }
        static const char* menus[]={"File","Edit","Window","Tools","Help"};
        for(unsigned group=0;group<5;++group)
        {
            const auto items=studioMenuItems(group);
            for(size_t row=0;row<items.size();++row)
            {
                // Menu labels pad their shortcut with spaces.
                auto label=items[row];std::string keys;
                const auto gap=label.find("    ");
                if(gap!=std::string::npos){keys="  ("+label.substr(gap+4)+")";label.resize(gap);}
                all.push_back({label,std::string(menus[group])+" menu"+keys,JumpKind::Menu,group,row});
            }
        }
        std::vector<JumpEntry> found;
        for(auto& e:all)if(flowMatches(e.label+" "+e.hint,m_jumpText))found.push_back(std::move(e));
        // Then the nodes themselves, once something has been typed.
        if(m_jumpText.size()>1)
        {
            const auto keep=m_findText;m_findText=m_jumpText;
            const auto nodes=findResults();m_findText=keep;
            for(size_t i=0;i<nodes.size()&&i<40;++i)found.push_back({nodes[i].label,"Node",JumpKind::Node,nodes[i].graph,nodes[i].node});
        }
        return found;
    }

    void BlueprintWorkspace::openJump(Services& s)
    {m_jumpOpen=true;m_jumpText.clear();m_jumpSelected=0;m_studioMenu=-1;m_focus=0;s.input->setTyping(true);}

    void BlueprintWorkspace::closeJump(Services& s)
    {m_jumpOpen=false;s.input->setTyping(false);}

    void BlueprintWorkspace::flowGoToGraph(size_t index)
    {
        if(m_actorEditor)leaveActorViewport(false);
        if(visualTabOpen())leaveVisualTab();
        selectGraph(index);
    }

    void BlueprintWorkspace::runJump(Services& s,const JumpEntry& e)
    {
        closeJump(s);
        const auto toGraphView=[&](){if(m_actorEditor)leaveActorViewport(false);if(visualTabOpen())leaveVisualTab();};
        switch(e.kind)
        {
        case JumpKind::Play:if(m_actorEditor)leaveActorViewport(false);playWorkspace(s);break;
        case JumpKind::Guide:toGraphView();m_guideOpen=true;m_guideFirst=0;break;
        case JumpKind::Graph:toGraphView();break;
        case JumpKind::Scene:openSceneWorkspace(s);break;
        case JumpKind::Widgets:openWidgetWorkspace(s);break;
        case JumpKind::OpenGraph:flowGoToGraph(e.index);break;
        case JumpKind::Node:toGraphView();openFindResult({e.index,e.row,e.label},*s.input);break;
        case JumpKind::Menu:
        {
            // Press the menu item itself, so a command behaves the same from here as from its menu.
            constexpr float edges[]={38,88,138,212,274};
            m_studioMenu=static_cast<int>(e.index);
            updateStudioMenu(s,edges[e.index]+20,35+28.f*static_cast<float>(e.row)+14,true);
            break;
        }
        }
    }

    std::vector<BlueprintWorkspace::GuideRow> BlueprintWorkspace::guideRows() const
    {
        std::vector<GuideRow> rows;
        for(size_t i=0;i<m_document.graphs.size();++i)
        {
            const auto& g=m_document.graphs[i];
            if(g.comments.empty())continue;
            // A comment reads "TITLE | what it does".
            const auto& text=g.comments.front().title;
            const auto bar=text.find(" | ");
            if(bar==std::string::npos&&g.nodes.size()<2)continue;
            const auto about=bar==std::string::npos?text:text.substr(bar+3);
            if(about.rfind("The screen",0)==0||(bar!=std::string::npos&&(text.rfind("SUSPEND",0)==0||text.rfind("RESUME",0)==0||text.rfind("EXIT",0)==0||
                text.rfind("RELEASE",0)==0||text.rfind("LIFECYCLE",0)==0)))continue;
            rows.push_back({i,bar==std::string::npos?g.name:g.name+"  -  "+text.substr(0,bar),about});
        }
        return rows;
    }

    // The guide and the two helper buttons take only the clicks on them; everything else stays usable.
    bool BlueprintWorkspace::updateFlow(Services& s,float x,float y,bool click)
    {
        auto& input=*s.input;const auto& raw=input.raw();
        const auto down=[&](Key key){return raw.keys[static_cast<size_t>(key)];};
        const bool control=down(Key::Control);
        const unsigned now=(control&&down(Key::K)?1u:0u)|(control&&down(Key::H)?2u:0u)|(control&&down(Key::Enter)?4u:0u)|
            (down(Key::Up)?8u:0u)|(down(Key::Down)?16u:0u)|(down(Key::Escape)?32u:0u);
        const unsigned edge=now&~m_flowKeys;m_flowKeys=now;
        if(!flowAvailable()){if(m_jumpOpen)closeJump(s);return false;}
        if(edge&1u){if(m_jumpOpen)closeJump(s);else openJump(s);return true;}
        if(m_jumpOpen)
        {
            if(edge&32u){closeJump(s);input.consume();return true;}
            auto entries=jumpEntries();
            const auto before=m_jumpText;
            bool accept=false;
            for(u32 i=0;i<input.typedCount();++i)
            {
                const auto ch=input.typed(i);
                if(ch==13)accept=true;
                else if(ch==8){if(!m_jumpText.empty())m_jumpText.pop_back();}
                else if(ch>=32)appendCharacter(m_jumpText,ch,80);
            }
            if(m_jumpText!=before){m_jumpSelected=0;entries=jumpEntries();}
            if((edge&16u)&&m_jumpSelected+1<entries.size())++m_jumpSelected;
            if((edge&8u)&&m_jumpSelected)--m_jumpSelected;
            if(input.wheel()<0&&m_jumpSelected+1<entries.size())++m_jumpSelected;
            if(input.wheel()>0&&m_jumpSelected)--m_jumpSelected;
            if(click)
            {
                const float top=flowJumpY+52;
                if(!in(x,y,flowJumpX,flowJumpY,flowJumpX+flowJumpW,top+flowRow*flowJumpRows+28)){closeJump(s);return true;}
                if(y>=top&&y<top+flowRow*flowJumpRows)
                {
                    const size_t first=m_jumpSelected<flowJumpRows?0:m_jumpSelected-flowJumpRows+1;
                    const auto at=first+static_cast<size_t>((y-top)/flowRow);
                    if(at<entries.size()){m_jumpSelected=at;accept=true;}
                }
            }
            if(accept&&m_jumpSelected<entries.size())runJump(s,entries[m_jumpSelected]);
            return true;
        }
        if(edge&4u){if(m_actorEditor)leaveActorViewport(false);playWorkspace(s);return true;}
        if(edge&2u){m_guideOpen=!m_guideOpen;m_guideFirst=0;return true;}
        if(!flowOnGraph())return false;
        const float right=graphAreaRight()-8,top=graphAreaTop()+8;
        if(click&&in(x,y,right-148,top,right,top+28)){openJump(s);return true;}
        if(click&&in(x,y,right-254,top,right-154,top+28)){m_guideOpen=!m_guideOpen;m_guideFirst=0;return true;}
        if(!m_guideOpen)return false;
        const float left=right-320,body=top+36,bottom=tabTop()-8;
        if(!in(x,y,left,body,right,bottom))return false;
        const auto rows=guideRows();
        if(input.wheel()<0&&m_guideFirst+1<rows.size())++m_guideFirst;
        if(input.wheel()>0&&m_guideFirst)--m_guideFirst;
        if(click)
        {
            if(in(x,y,right-40,body+6,right-8,body+34))m_guideOpen=false;
            else if(y>=body+96)
            {
                const auto at=m_guideFirst+static_cast<size_t>((y-body-96)/kGuideRow);
                if(at<rows.size())selectGraph(rows[at].graph);
            }
        }
        return true;
    }

    void BlueprintWorkspace::drawFlow(Canvas& c)
    {
        if(!m_font||!flowAvailable())return;
        if(flowOnGraph()&&!m_jumpOpen&&m_studioMenu<0)
        {
            const float right=graphAreaRight()-8,top=graphAreaTop()+8;
            studioButton(c,right-254,top,100,28,studioRaised,m_guideOpen?accent:studioBorder);
            c.text(*m_font,"Guide",right-204,top+5,text,Align::Center);
            studioButton(c,right-148,top,148,28,studioRaised,studioBorder);
            c.text(*m_font,"Jump (Ctrl+K)",right-74,top+5,text,Align::Center);
            if(m_guideOpen)
            {
                const float left=right-320,body=top+36,bottom=tabTop()-8;
                c.roundRect(left,body,right-left,bottom-body,8,{0.09f,0.12f,0.18f,0.97f});
                c.rect(left,body+8,3,bottom-body-16,accent);
                c.text(*m_font,"PROJECT GUIDE",left+16,body+10,accent);
                c.text(*m_font,"x",right-24,body+9,muted,Align::Center);
                c.text(*m_font,"Ctrl+Enter play  |  Esc back  |  Ctrl+K find",left+16,body+40,text);
                const auto hint=std::to_string(guideRows().size())+" parts. Click to open, scroll for more.";
                c.text(*m_font,hint.c_str(),left+16,body+68,muted);
                const auto rows=guideRows();
                for(size_t i=m_guideFirst;i<rows.size();++i)
                {
                    const float yy=body+96+kGuideRow*static_cast<float>(i-m_guideFirst);
                    if(yy+kGuideRow-6>bottom)break;
                    c.roundRect(left+10,yy,right-left-20,kGuideRow-6,5,rows[i].graph==m_graph?studioAction:studioRaised);
                    c.clip(left+18,yy,right-left-34,kGuideRow-6);
                    c.text(*m_font,rows[i].title.c_str(),left+18,yy+4,text);
                    const auto lines=flowWrap(rows[i].about,30,1);
                    for(size_t line=0;line<lines.size();++line)c.text(*m_font,lines[line].c_str(),left+18,yy+25,muted);
                    c.noClip();
                }
            }
        }
        if(!m_jumpOpen)return;
        const auto entries=jumpEntries();
        const float top=flowJumpY+52,height=52+flowRow*flowJumpRows+28;
        c.rect(0,0,kWidth,kHeight,{0.02f,0.03f,0.05f,0.55f});
        c.roundRect(flowJumpX,flowJumpY,flowJumpW,height,10,{0.11f,0.14f,0.2f,1});
        c.roundRect(flowJumpX+12,flowJumpY+10,flowJumpW-24,34,5,studioField);
        drawEntryText(c,m_jumpText.c_str(),flowJumpX+22,flowJumpY+16,text,true,"Jump to a graph, node or command...");
        const size_t first=m_jumpSelected<flowJumpRows?0:m_jumpSelected-flowJumpRows+1;
        for(size_t i=first;i<entries.size()&&i<first+flowJumpRows;++i)
        {
            const float yy=top+flowRow*static_cast<float>(i-first);
            if(i==m_jumpSelected)c.roundRect(flowJumpX+8,yy,flowJumpW-16,flowRow-2,4,studioAction);
            c.clip(flowJumpX+18,yy,280,flowRow);c.text(*m_font,entries[i].label.c_str(),flowJumpX+18,yy+6,text);c.noClip();
            c.clip(flowJumpX+310,yy,flowJumpW-322,flowRow);c.text(*m_font,entries[i].hint.c_str(),flowJumpX+310,yy+6,muted);c.noClip();
        }
        c.text(*m_font,entries.empty()?"Nothing matches.":"Up / Down choose  |  Enter go  |  Esc close",flowJumpX+18,flowJumpY+height-24,muted);
    }
}
