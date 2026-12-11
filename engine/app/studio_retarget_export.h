#pragma once
#include "app/studio_retarget_preview.h"
#include "assets/assets.h"
#include "base/json_value.h"
#include "platform/platform.h"
#include "tools/blueprint/native_document.h"

namespace nx
{
    namespace studioRetargetExport
    {
        constexpr size_t limit=64u*1024u*1024u;
        inline u32 read32(const u8* p)
        {return static_cast<u32>(p[0])|(static_cast<u32>(p[1])<<8)|(static_cast<u32>(p[2])<<16)|(static_cast<u32>(p[3])<<24);}
        inline void append32(std::vector<u8>& out,u32 value)
        {for(u32 i=0;i<4;++i)out.push_back(static_cast<u8>(value>>(i*8)));}
        inline bool split(const u8* data,size_t size,JsonValue& root,std::vector<u8>& bin,std::string& error)
        {
            if(!data||size<28||size>limit||read32(data)!=0x46546c67u||read32(data+4)!=2||read32(data+8)!=size)
            {error="Destination must be a self-contained GLB v2 under 64 MiB.";return false;}
            const size_t jsonSize=read32(data+12);
            if(jsonSize%4||jsonSize>size-20||read32(data+16)!=0x4e4f534au||
               !root.parse(reinterpret_cast<const char*>(data+20),jsonSize,error)||root.type()!=JsonValue::Type::Object)
            {error="Invalid GLB JSON.";return false;}
            const size_t pos=20+jsonSize;
            if(size-pos<8||read32(data+pos+4)!=0x004e4942u||read32(data+pos)!=size-pos-8||(size-pos-8)%4)
            {error="Expected one embedded GLB binary buffer.";return false;}
            const auto* buffers=root.find("buffers");
            if(!buffers||buffers->type()!=JsonValue::Type::Array||buffers->count()!=1||
               !buffers->at(0)||buffers->at(0)->find("uri"))
            {error="External or multiple buffers are unsupported.";return false;}
            const auto* length=buffers->at(0)->find("byteLength");
            const size_t capacity=size-pos-8;
            if(!length||length->type()!=JsonValue::Type::Number||length->number()<0||
               length->number()>static_cast<double>(capacity)||std::floor(length->number())!=length->number()||
               static_cast<double>(capacity)-length->number()>3)
            {error="Invalid GLB buffer length.";return false;}
            if(const auto* images=root.find("images"))
                for(u32 i=0;i<images->count();++i)
                    if(images->at(i)->find("uri")){error="External image URI is unsupported; use an embedded GLB.";return false;}
            bin.assign(data+pos+8,data+size);return true;
        }
        inline bool pack(JsonValue& root,std::vector<u8>& bin,std::vector<u8>& out,std::string& error)
        {
            while(bin.size()%4)bin.push_back(0);
            root.find("buffers")->at(0)->put("byteLength")->setNumber(static_cast<double>(bin.size()));
            auto json=root.write(true);while(json.size()%4)json+=' ';
            if(json.size()>limit-28||bin.size()>limit-28-json.size())
            {error="Export exceeds 64 MiB.";return false;}
            const size_t total=28+json.size()+bin.size();
            // All chunk sizes are known. Fill one bounded allocation rather
            // than growing a reserved vector for each little-endian word.
            std::vector<u8> result(total);
            const auto put32=[&result](size_t offset,u32 value)
            {for(size_t byte=0;byte<4;++byte)result[offset+byte]=static_cast<u8>(value>>(byte*8));};
            put32(0,0x46546c67u);put32(4,2);put32(8,static_cast<u32>(total));
            put32(12,static_cast<u32>(json.size()));put32(16,0x4e4f534au);
            memcpy(result.data()+20,json.data(),json.size());
            const size_t binaryChunk=20+json.size();
            put32(binaryChunk,static_cast<u32>(bin.size()));put32(binaryChunk+4,0x004e4942u);
            if(!bin.empty())memcpy(result.data()+binaryChunk+8,bin.data(),bin.size());
            out.swap(result);return true;
        }
        // Build a private cropped copy. Keep all original interior key times and
        // sample exact fractional endpoints with the native skeletal sampler.
        inline bool trimClip(const ModelData& baked,float start,float end,ModelData& out,std::string& error)
        {
            if(&out==&baked||out.bones.count()||out.channels.count()||out.animations.count()||
               baked.animations.count()!=1||!baked.bones.count()||baked.bones.count()>kModelBones||
               !std::isfinite(start)||!std::isfinite(end)||start<0||end-start<0.001f)
            {error="Invalid export range.";return false;}
            const auto& clip=baked.animations[0];
            if(!std::isfinite(clip.length)||end>clip.length||!clip.count||
               clip.first>baked.channels.count()||clip.count>baked.channels.count()-clip.first||
               clip.count>kModelBones+1u)
            {error="Invalid baked clip or export range.";return false;}
            for(u32 i=0;i<clip.count;++i)
            {
                const auto& c=baked.channels[clip.first+i];
                if(c.bone>=baked.bones.count()||(c.path!=ModelPath::Turn&&c.path!=ModelPath::Place)||
                   c.stepped||c.width!=(c.path==ModelPath::Turn?4u:3u)||!c.times||!c.values||!c.count||c.count>3601)
                {error="Unsupported baked range channel.";return false;}
                for(u32 j=0;j<c.count;++j)
                {
                    if(!std::isfinite(c.times[j])||c.times[j]<0||(j&&c.times[j]<c.times[j-1]))
                    {error="Invalid baked range key time.";return false;}
                    for(u32 k=0;k<c.width;++k)if(!std::isfinite(c.values[j*c.width+k]))
                    {error="Invalid baked range key value.";return false;}
                }
            }
            BonePose first[kModelBones],last[kModelBones];baked.sample(0,start,first);baked.sample(0,end,last);
            out.low=baked.low;out.high=baked.high;
            for(u32 i=0;i<baked.bones.count();++i)if(!out.bones.push(baked.bones[i]))
            {error="Range skeleton allocation failed.";return false;}
            size_t budget=8u*1024u*1024u;
            for(u32 i=0;i<clip.count;++i)
            {
                const auto& c=baked.channels[clip.first+i];
                std::vector<float> times{0.f},values;
                const auto pushPose=[&](const BonePose& p)
                {
                    if(c.path==ModelPath::Turn)values.insert(values.end(),{p.turn.x,p.turn.y,p.turn.z,p.turn.w});
                    else values.insert(values.end(),{p.place.x,p.place.y,p.place.z});
                };
                pushPose(first[c.bone]);
                for(u32 j=0;j<c.count;++j)
                {
                    const float shifted=c.times[j]-start;
                    if(c.times[j]<=start||c.times[j]>=end||shifted<=times.back()||shifted>=end-start)continue;
                    times.push_back(shifted);values.insert(values.end(),c.values+j*c.width,c.values+(j+1)*c.width);
                }
                times.push_back(end-start);pushPose(last[c.bone]);
                const size_t timeBytes=times.size()*sizeof(float),valueBytes=values.size()*sizeof(float);
                if(times.size()>3601||timeBytes+valueBytes>budget)
                {error="Range exceeds the native key budget.";return false;}
                for(float v:values)if(!std::isfinite(v)){error="Invalid range endpoint.";return false;}
                budget-=timeBytes+valueBytes;
                ModelChannel next=c;next.count=static_cast<u32>(times.size());
                next.times=static_cast<float*>(memAlloc(timeBytes,MemTag::General));
                next.values=static_cast<float*>(memAlloc(valueBytes,MemTag::General));
                if(!next.times||!next.values){memFree(next.times);memFree(next.values);error="Range key allocation failed.";return false;}
                memcpy(next.times,times.data(),timeBytes);memcpy(next.values,values.data(),valueBytes);
                if(!out.channels.push(next)){memFree(next.times);memFree(next.values);error="Range channel allocation failed.";return false;}
            }
            ModelAnimation result=clip;result.first=0;result.length=end-start;
            if(!out.animations.push(result)){error="Range animation allocation failed.";return false;}
            error.clear();return true;
        }
        inline bool validExportName(const std::string& name)
        {
            if(name.size()>16)return false;
            for(char ch:name)
                if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-'))return false;
            return true;
        }
        inline bool appendClip(const u8* data,size_t size,const ModelData& target,const ModelData& baked,
            std::vector<u8>& out,std::string& name,std::string& error,const std::string& requestedName={})
        {
            if(!validExportName(requestedName)){error="Clip name must use up to 16 letters, digits, underscores or hyphens.";return false;}
            JsonValue root;std::vector<u8> bin;
            if(!split(data,size,root,bin,error))return false;
            auto* nodes=root.find("nodes");auto* accessors=root.find("accessors");auto* views=root.find("bufferViews");
            if(!nodes||nodes->type()!=JsonValue::Type::Array||nodes->count()!=target.bones.count()||
               !accessors||accessors->type()!=JsonValue::Type::Array||!views||views->type()!=JsonValue::Type::Array||
               !target.bones.count()||target.bones.count()>kModelBones||baked.bones.count()!=target.bones.count()||
               baked.animations.count()!=1)
            {error="GLB node layout or baked clip is incompatible.";return false;}
            int parents[kModelBones];for(auto& p:parents)p=-1;
            for(u32 i=0;i<nodes->count();++i)
            {
                const auto* node=nodes->at(i);const auto* label=node->find("name");
                const std::string n=label?label->text():"";
                if(n.substr(0,23)!=target.bones[i].name||strcmp(target.bones[i].name,baked.bones[i].name)||
                   target.bones[i].parent!=baked.bones[i].parent)
                {error="Destination rig changed.";return false;}
                if(const auto* children=node->find("children"))
                {
                    if(children->type()!=JsonValue::Type::Array){error="Invalid node children.";return false;}
                    for(u32 j=0;j<children->count();++j)
                    {
                        const auto* child=children->at(j);const double index=child->number();
                        if(child->type()!=JsonValue::Type::Number||index<0||index>=nodes->count()||std::floor(index)!=index||
                           parents[static_cast<u32>(index)]!=-1)
                        {error="Invalid GLB hierarchy.";return false;}
                        parents[static_cast<u32>(index)]=static_cast<int>(i);
                    }
                }
            }
            for(u32 i=0;i<nodes->count();++i)if(parents[i]!=target.bones[i].parent)
            {error="Destination hierarchy changed.";return false;}
            auto* animations=root.find("animations");
            if(!animations){animations=root.put("animations");animations->setArray();}
            if(animations->type()!=JsonValue::Type::Array){error="Invalid animations array.";return false;}
            const auto& clip=baked.animations[0];
            if(!clip.count||clip.first>baked.channels.count()||clip.count>baked.channels.count()-clip.first||
               !std::isfinite(clip.length)||clip.length<0)
            {error="Invalid baked clip.";return false;}
            std::string base="RT_"+(requestedName.empty()?std::string(clip.name):requestedName);
            base.resize(std::min<size_t>(base.size(),19));
            std::string chosen=base;
            const auto taken=[&](const std::string& wanted)
            {
                if(target.findAnimation(wanted.c_str())>=0)return true;
                for(u32 i=0;i<animations->count();++i)
                {const auto* n=animations->at(i)->find("name");if(n&&n->text().substr(0,23)==wanted)return true;}
                return false;
            };
            for(u32 i=1;taken(chosen)&&i<1000;++i)chosen=base+"_"+std::to_string(i);
            if(taken(chosen)){error="No available clip name.";return false;}
            auto* animation=animations->add();animation->put("name")->setText(chosen);
            auto* samplers=animation->put("samplers");samplers->setArray();
            auto* channels=animation->put("channels");channels->setArray();
            const auto accessor=[&](const float* values,u32 count,u32 width,bool times)
            {
                const u32 viewIndex=views->count();auto* view=views->add();
                view->put("buffer")->setNumber(0);view->put("byteOffset")->setNumber(static_cast<double>(bin.size()));
                const size_t bytes=static_cast<size_t>(count)*width*sizeof(float);
                view->put("byteLength")->setNumber(static_cast<double>(bytes));
                for(size_t i=0;i<static_cast<size_t>(count)*width;++i){u32 bits;memcpy(&bits,values+i,4);append32(bin,bits);}
                const u32 index=accessors->count();auto* a=accessors->add();
                a->put("bufferView")->setNumber(viewIndex);a->put("componentType")->setNumber(5126);
                a->put("count")->setNumber(count);a->put("type")->setText(width==1?"SCALAR":width==3?"VEC3":"VEC4");
                if(times){a->put("min")->setArray();a->find("min")->add()->setNumber(values[0]);a->put("max")->setArray();a->find("max")->add()->setNumber(values[count-1]);}
                return index;
            };
            for(u32 i=0;i<clip.count;++i)
            {
                const auto& c=baked.channels[clip.first+i];const u32 width=c.path==ModelPath::Turn?4u:3u;
                if(c.bone>=nodes->count()||nodes->at(c.bone)->find("matrix")||
                   (c.path!=ModelPath::Turn&&c.path!=ModelPath::Place)||c.width!=width||
                   !c.times||!c.values||!c.count||c.count>3601||
                   bin.size()+static_cast<size_t>(c.count)*(width+1)*4>limit)
                {error="Unsupported matrix node or invalid baked channel.";return false;}
                // The native bake may repeat its last time after float rounding;
                // glTF requires strictly increasing input times.
                u32 count=c.count;
                if(count>1&&c.times[count-1]==c.times[count-2])--count;
                for(u32 j=0;j<count;++j)
                {
                    if(!std::isfinite(c.times[j])||c.times[j]<0||(j&&c.times[j]<=c.times[j-1]))
                    {error="Invalid animation key time.";return false;}
                    for(u32 k=0;k<width;++k)if(!std::isfinite(c.values[j*width+k]))
                    {error="Non-finite animation value.";return false;}
                }
                auto* sampler=samplers->add();sampler->put("input")->setNumber(accessor(c.times,count,1,true));
                sampler->put("output")->setNumber(accessor(c.values,count,width,false));
                sampler->put("interpolation")->setText("LINEAR");
                auto* channel=channels->add();channel->put("sampler")->setNumber(i);
                auto* binding=channel->put("target");binding->put("node")->setNumber(c.bone);
                binding->put("path")->setText(c.path==ModelPath::Turn?"rotation":"translation");
            }
            if(!pack(root,bin,out,error))return false;
            name=chosen;error.clear();return true;
        }
        // The importer reads FLOAT accessors directly; verify every stored key,
        // not just a few evaluated poses. Only the duplicate terminal sample
        // deliberately omitted by appendClip may differ in count.
        inline bool verifyChannels(const ModelData& actual,const ModelAnimation& a,
            const ModelData& expected,const ModelAnimation& b,bool baked)
        {
            if(a.count!=b.count||a.first>actual.channels.count()||a.count>actual.channels.count()-a.first||
               b.first>expected.channels.count()||b.count>expected.channels.count()-b.first)return false;
            for(u32 j=0;j<b.count;++j)
            {
                const auto& c=actual.channels[a.first+j];const auto& d=expected.channels[b.first+j];
                if(c.bone!=d.bone||c.path!=d.path||c.stepped!=d.stepped||c.width!=d.width||
                   !c.width||!d.count||!c.times||!d.times||!c.values||!d.values)return false;
                u32 count=d.count;
                if(baked&&count>1&&d.times[count-1]==d.times[count-2])--count;
                if(c.count!=count)return false;
                for(u32 k=0;k<count;++k)
                {
                    if(!(std::abs(c.times[k]-d.times[k])<0.00001f))return false;
                    for(u32 w=0;w<d.width;++w)
                    {
                        const size_t offset=static_cast<size_t>(k)*d.width+w;
                        if(!(std::abs(c.values[offset]-d.values[offset])<0.00001f))return false;
                    }
                }
            }
            return true;
        }
        inline bool verify(const ModelData& original,const ModelData& baked,const std::vector<u8>& bytes,const std::string& name,std::string& error)
        {
            if(baked.animations.count()!=1||baked.bones.count()!=original.bones.count()||
               !original.bones.count()||original.bones.count()>kModelBones)
            {error="Invalid expected export model.";return false;}
            auto* model=loadModel(bytes.data(),bytes.size(),"retarget-export.glb");
            if(!model){error="Export failed native reload.";return false;}
            const int index=model->findAnimation(name.c_str());
            bool ok=index>=0&&static_cast<u32>(index)==original.animations.count()&&model->bones.count()==original.bones.count()&&model->animations.count()==original.animations.count()+1&&
                model->parts.count()==original.parts.count()&&model->weights.count()==original.weights.count()&&
                model->morphs.count()==original.morphs.count()&&model->morphDeltas.count()==original.morphDeltas.count()&&
                model->mesh.vertices.count()==original.mesh.vertices.count()&&model->mesh.indices.count()==original.mesh.indices.count()&&
                model->textures.count()==original.textures.count();
            for(u32 i=0;i<original.textures.count()&&ok;++i)
                ok=model->textures[i].width==original.textures[i].width&&model->textures[i].height==original.textures[i].height;
            for(u32 i=0;i<original.mesh.indices.count()&&ok;++i)ok=model->mesh.indices[i]==original.mesh.indices[i];
            for(u32 i=0;i<original.weights.count()&&ok;++i)
                for(u32 j=0;j<4&&ok;++j)ok=model->weights[i].bones[j]==original.weights[i].bones[j]&&model->weights[i].weights[j]==original.weights[i].weights[j];
            if(ok)
            {
                const auto& a=model->animations[static_cast<u32>(index)];const auto& b=baked.animations[0];
                ok=std::abs(a.length-b.length)<0.001f&&a.root==b.root&&verifyChannels(*model,a,baked,b,true);
                for(u32 i=0;i<original.animations.count()&&ok;++i)
                {
                    const auto& x=model->animations[i];const auto& y=original.animations[i];
                    ok=!strcmp(x.name,y.name)&&x.root==y.root&&std::abs(x.length-y.length)<0.001f&&
                        verifyChannels(*model,x,original,y,false);
                }
                for(u32 i=0;i<original.bones.count()&&ok;++i)
                {
                    const auto& x=model->bones[i];const auto& y=original.bones[i];
                    const float dot=x.turn.x*y.turn.x+x.turn.y*y.turn.y+x.turn.z*y.turn.z+x.turn.w*y.turn.w;
                    ok=x.parent==y.parent&&!strcmp(x.name,y.name)&&(x.place-y.place).length()<0.0001f&&
                        (x.size-y.size).length()<0.0001f&&std::abs(std::abs(dot)-1.f)<0.0001f;
                    for(u32 k=0;k<16&&ok;++k)ok=std::abs(x.inverseBind.m[k]-y.inverseBind.m[k])<0.0001f;
                }
                for(float phase:{0.f,0.5f,1.f})
                {
                    if(!ok)break;
                    BonePose x[kModelBones],y[kModelBones];model->sample(index,a.length*phase,x);baked.sample(0,b.length*phase,y);
                    for(u32 i=0;i<original.bones.count()&&ok;++i)
                    {
                        const auto& p=x[i];const auto& q=y[i];
                        const float dot=p.turn.x*q.turn.x+p.turn.y*q.turn.y+p.turn.z*q.turn.z+p.turn.w*q.turn.w;
                        ok=(p.place-q.place).length()<0.002f&&(p.size-q.size).length()<0.002f&&std::isfinite(dot)&&std::abs(std::abs(dot)-1.f)<0.002f;
                    }
                }
            }
            destroy(model);
            if(!ok){error="Reloaded clip or destination rig differs from the preview.";return false;}
            error.clear();return true;
        }
        // Use the same native importer as the runtime. Companion files must
        // resolve inside this model's directory and share the export budget.
        inline bool prepare(Platform& p,const std::string& path,std::vector<u8>& out,std::string& error)
        {
            FileData file;
            if(!p.readFile(path.c_str(),file,MemTag::General)||!file.size||file.size>limit)
            {error="Could not read destination model or exceeds 64 MiB.";return false;}
            const auto kind=modelKind(path.c_str(),file.data,file.size);
            if(kind==ModelKind::Glb){out.assign(file.data,file.data+file.size);return true;}
            if(kind!=ModelKind::Gltf&&kind!=ModelKind::Fbx)
            {error="Export supports GLB, glTF and FBX skeletal models.";return false;}
            const auto slash=path.find_last_of('/');
            if(slash==std::string::npos){error="Invalid destination path.";return false;}
            struct Context {Platform& platform;std::string folder;size_t remaining;bool overflow=false;};
            Context context{p,path.substr(0,slash+1),limit-file.size};
            const auto read=[](const char* name,std::vector<u8>& bytes,void* user)
            {
                auto& c=*static_cast<Context*>(user);
                const std::string relative=name;
                if(relative.empty()||relative.front()=='/'||relative.find("..")!=std::string::npos||
                   relative.find(':')!=std::string::npos||relative.find('\\')!=std::string::npos)return false;
                auto path=c.folder+relative;
                // The existing project/screen folder is authoritative. Only
                // imported companion names undergo the portable-name conversion.
                for(size_t i=c.folder.size();i<path.size();++i)
                    if(path[i]!='/')path[i]=plainLetter(path[i]);
                char clean[192];FileData companion;
                if(!Assets::cleanPath(path.c_str(),clean,sizeof(clean),false)||
                   std::string(clean).rfind(c.folder,0)!=0||
                   !c.platform.readFile(clean,companion,MemTag::General))return false;
                if(companion.size>c.remaining){c.overflow=true;return false;}
                c.remaining-=companion.size;bytes.assign(companion.data,companion.data+companion.size);return true;
            };
            std::vector<u8> glb;
            if(!importModel(path.c_str(),file.data,file.size,read,&context,glb,error))return false;
            if(context.overflow||glb.size()>limit){error="Converted model exceeds the 64 MiB budget.";return false;}
            out.swap(glb);return true;
        }
        // Isolate one existing clip without rewriting its channels, accessors or
        // binary data. Refuse extensions whose references to animation indices
        // we cannot safely remap. Unused buffer data deliberately stays intact.
        enum class ClipCopyEdit { Isolate, Rename, Remove };
        inline bool validMediaClipName(const std::string& name)
        {
            if(name.empty()||name.size()>23)return false;
            for(char ch:name)
                if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-'))return false;
            return true;
        }
        inline bool isolateClip(const u8* data,size_t size,const ModelData& original,u32 selected,
            std::vector<u8>& out,std::string& error,ClipCopyEdit edit=ClipCopyEdit::Isolate,const std::string& newName={})
        {
            if(selected>=original.animations.count())
            {error="Select an existing animation.";return false;}
            if(edit==ClipCopyEdit::Rename)
            {
                if(!validMediaClipName(newName)){error="Use 1-23 letters, digits, hyphens or underscores.";return false;}
                for(u32 i=0;i<original.animations.count();++i)
                    if(i!=selected&&(!memchr(original.animations[i].name,0,sizeof(original.animations[i].name))||newName==original.animations[i].name))
                    {error="Clip name is already in use or invalid.";return false;}
            }
            JsonValue root;std::vector<u8> bin;
            if(!split(data,size,root,bin,error))return false;
            if(root.find("extensionsUsed")||root.find("extensionsRequired")||root.find("extensions"))
            {error="Clip isolation does not remap glTF extensions.";return false;}
            auto* animations=root.find("animations");
            if(!animations||animations->type()!=JsonValue::Type::Array||animations->count()!=original.animations.count())
            {error="Model animation inventory changed.";return false;}
            const auto& expected=original.animations[selected];
            if(!memchr(expected.name,0,sizeof(expected.name))||!expected.name[0]||!expected.count)
            {error="Select a named animation with channels.";return false;}
            const auto* label=animations->at(selected)->find("name");
            if(!label||label->text().substr(0,23)!=expected.name)
            {error="Model clip identity changed.";return false;}
            if(edit==ClipCopyEdit::Rename)animations->at(selected)->put("name")->setText(newName);
            else if(edit==ClipCopyEdit::Remove)
            {
                animations->removeAt(selected);
                if(!animations->count())root.remove("animations");
            }
            else for(u32 i=animations->count();i>0;--i)
                if(i-1!=selected)animations->removeAt(i-1);
            std::vector<u8> candidate;
            if(!pack(root,bin,candidate,error))return false;
            auto* model=loadModel(candidate.data(),candidate.size(),"isolated-animation.glb");
            if(!model){error="Isolated model failed native reload.";return false;}
            const u32 wanted=edit==ClipCopyEdit::Isolate?1u:original.animations.count()-(edit==ClipCopyEdit::Remove?1u:0u);
            bool ok=model->animations.count()==wanted&&
                model->bones.count()==original.bones.count()&&model->parts.count()==original.parts.count()&&
                model->mesh.vertices.count()==original.mesh.vertices.count()&&model->mesh.indices.count()==original.mesh.indices.count()&&
                model->weights.count()==original.weights.count()&&model->textures.count()==original.textures.count()&&
                model->morphs.count()==original.morphs.count()&&model->morphDeltas.count()==original.morphDeltas.count();
            u32 index=0;
            for(u32 i=0;i<original.animations.count()&&ok;++i)
            {
                if((edit==ClipCopyEdit::Isolate&&i!=selected)||(edit==ClipCopyEdit::Remove&&i==selected))continue;
                const auto& before=original.animations[i];const auto& after=model->animations[index++];
                ok=memchr(before.name,0,sizeof(before.name))&&
                    std::string(after.name)==(edit==ClipCopyEdit::Rename&&i==selected?newName:std::string(before.name))&&
                    after.root==before.root&&std::abs(after.length-before.length)<0.00001f&&
                    verifyChannels(*model,after,original,before,false);
            }
            for(u32 i=0;i<original.bones.count()&&ok;++i)
                ok=model->bones[i].parent==original.bones[i].parent&&!strcmp(model->bones[i].name,original.bones[i].name);
            for(u32 i=0;i<original.mesh.indices.count()&&ok;++i)
                ok=model->mesh.indices[i]==original.mesh.indices[i];
            destroy(model);
            if(!ok){error="Isolated clip or model differs from the source.";return false;}
            out.swap(candidate);error.clear();return true;
        }
        inline bool saveIsolated(Platform& p,const std::string& root,const std::string& path,const ModelData& model,
            u32 selected,std::string& result,std::string& error,ClipCopyEdit edit=ClipCopyEdit::Isolate,const std::string& newName={})
        {
            char clean[192];
            if(!blueprintAssetRoot(root)||path.rfind("own/"+root+"/",0)!=0||
               !Assets::cleanPath(path.c_str(),clean,sizeof(clean),false)||path!=clean)
            {error="Select project-owned model media.";return false;}
            std::vector<u8> input,bytes;
            if(!prepare(p,path,input,error)||!isolateClip(input.data(),input.size(),model,selected,bytes,error,edit,newName))return false;
            const auto dir=root+"/_global",folder=dir+"/model";
            if((!p.fileTime(("own/"+dir).c_str())&&!p.createOwnFolder(dir.c_str()))||
               (!p.fileTime(("own/"+folder).c_str())&&!p.createOwnFolder(folder.c_str())))
            {error="Could not create shared model folder.";return false;}
            for(u32 i=1;i<=999;++i)
            {
                const auto relative="model/clip-"+std::to_string(i)+".glb",output="own/"+dir+"/"+relative;
                if(p.fileTime(output.c_str()))continue;
                if(!p.writeFile(output.c_str(),bytes.data(),bytes.size()))
                {error="Clip copy write failed.";return false;}
                FileData check;
                if(!p.readFile(output.c_str(),check,MemTag::General)||check.size!=bytes.size()||
                   memcmp(check.data,bytes.data(),bytes.size()))
                {error="Clip copy readback failed.";return false;}
                result="shared:"+relative+(edit==ClipCopyEdit::Remove?" | Removed: ":" | Clip: ")+
                    (edit==ClipCopyEdit::Rename?newName:std::string(model.animations[selected].name));
                error.clear();return true;
            }
            error="No free clip copy filename.";return false;
        }
        inline bool save(Platform& p,const std::string& root,const std::string& path,const ModelData& target,
            const StudioRetargetPreview& preview,std::string& result,std::string& error,std::string* modelReference=nullptr,std::string* clipName=nullptr,bool rangeOnly=false,const std::string& requestedName={})
        {
            if(modelReference)modelReference->clear();
            if(clipName)clipName->clear();
            if(!validExportName(requestedName)){error="Invalid export clip name.";return false;}
            const auto prefix="own/"+root+"/";
            const auto* baked=preview.bakedModel(target);
            char clean[192];
            if(!blueprintAssetRoot(root)||path.rfind(prefix,0)!=0||!baked||
               !Assets::cleanPath(path.c_str(),clean,sizeof(clean),false)||path!=clean)
            {error="Select a ready preview on a project-owned skeletal model.";return false;}
            ModelData cropped;
            if(rangeOnly)
            {
                if(!trimClip(*baked,preview.rangeStart(),preview.rangeEnd(),cropped,error))return false;
                baked=&cropped;
            }
            std::vector<u8> input,bytes;std::string name;
            if(!prepare(p,path,input,error)||!appendClip(input.data(),input.size(),target,*baked,bytes,name,error,requestedName)||
               !verify(target,*baked,bytes,name,error))return false;
            const auto dir=root+"/_global";
            if(!p.fileTime(("own/"+dir).c_str())&&!p.createOwnFolder(dir.c_str()))
            {error="Could not create shared media folder.";return false;}
            const auto folder=dir+"/model";
            if(!p.fileTime(("own/"+folder).c_str())&&!p.createOwnFolder(folder.c_str()))
            {error="Could not create shared model folder.";return false;}
            for(u32 i=1;i<=999;++i)
            {
                const auto relative="model/retarget-"+std::to_string(i)+".glb",output="own/"+dir+"/"+relative;
                if(p.fileTime(output.c_str()))continue;
                if(!p.writeFile(output.c_str(),bytes.data(),bytes.size())){error="Export write failed.";return false;}
                FileData check;
                if(!p.readFile(output.c_str(),check,MemTag::General)||check.size!=bytes.size()||memcmp(check.data,bytes.data(),bytes.size()))
                {error="Export write verification failed.";return false;}
                const auto reference="shared:"+relative;
                result=reference+" | Clip: "+name;
                if(modelReference)*modelReference=reference;
                if(clipName)*clipName=name;
                error.clear();return true;
            }
            error="No free export filename.";return false;
        }
    }
}
