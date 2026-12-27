#include "ui/screen_rules.h"
#include "gpu/xbox_video.h"
#include "script/debugger_numbers.h"
#include "script/breakpoint_value.h"
#include "script/studio_input.h"
#include "script/source_fingerprint.h"
#include "test.h"
#include "script/source_fingerprint.h"
#include "rig.h"
#include "blueprint_fixtures.h"
#include "scene/world.h"
#include "scene/reflection_probe.h"
#include "scene/probe_capture_schedule.h"
#include "gpu/mesh_uniforms.h"
#include "gpu/probe_shaders.h"
#include "gpu/d3d11/shaders/mesh_source.h"
#include "gpu/gl/mesh_shaders.h"
#include "scene/baked_surface.h"
#include "scene/model_bake.h"
#include "scene/offline_model_bake.h"
#include "scene/hulls.h"
#include "tools/blueprint/xbox_guard.h"
#include "tools/blueprint/native_compile.h"
#include "app/studio_terrain_preview.h"
#include "app/studio_animation_preview.h"
#include "app/studio_update.h"
#include "app/studio_retarget_draft.h"
#include "app/studio_retarget_profile.h"
#include "app/studio_retarget_export.h"
#include "app/studio_retarget_preview.h"
#include "scene/pose_graph_runtime.h"
#include "scene/two_bone_ik.h"
#include "scene/pose_state_runtime.h"
#include "app/studio_pose_preview.h"
#include "tools/blueprint/native_import.h"
#include "tools/blueprint/graph_geometry.h"
#include "tools/blueprint/studio_appearance.h"
#include "tools/blueprint/trace_actor_filter.h"
#include "tools/blueprint/studio_diff.h"
#ifdef NX_DESKTOP_BLUEPRINT
#include "app/blueprint_workspace.h"
#include "script/debugger.h"
#include "tools/blueprint/native_assets.h"
#include "tools/blueprint/studio_forest_preview.h"
#include "tools/blueprint/studio_procedural_preview.h"
#include "assets/decode.h"
#endif

#include <math.h>
#include <chrono>
#include <thread>
#include <stdlib.h>
#include <string.h>

using namespace nx;
using namespace nx::test;

namespace
{
    bool compile(ScriptHost& host, const char* text)
    {
        return host.compile("blueprint", "blueprint.as", text, strlen(text));
    }
}

NX_TEST(nativeStudioUpdateReleaseSelection)
{
    studioUpdate::Version a{},b{};
    NX_EXPECT(studioUpdate::parseVersion("8.95",a)&&studioUpdate::parseVersion("8.9",b)&&a>b);
    NX_EXPECT(studioUpdate::parseVersion("9",a)&&studioUpdate::parseVersion("8.95.9",b)&&a>b);
    NX_EXPECT(!studioUpdate::parseVersion("9-development",a)&&!studioUpdate::parseVersion("9.",a)&&
        !studioUpdate::parseVersion("9.0.1.2",a)&&!studioUpdate::parseVersion("09",a)&&!studioUpdate::parseVersion("9999999",a));
    const std::string base=studioUpdate::releases;
    const auto row=[&](const std::string& tag,const std::string& package,bool draft,bool pre,bool safe)
    {
        return std::string("{\"tag_name\":\"")+tag+"\",\"draft\":"+(draft?"true":"false")+
            ",\"prerelease\":"+(pre?"true":"false")+",\"assets\":[{\"name\":\""+package+
            "\",\"state\":\"uploaded\",\"size\":123,\"browser_download_url\":\""+
            (safe?base:"https://example.invalid")+"/download/"+tag+"/"+package+"\"}]}";
    };
    const std::string prefix="blueprint-studio-beta.";
    const std::string win="Nexgen-windows-x64.zip",mac="Nexgen-macos-arm64.zip";
    const auto json="["+row(prefix+"8.9",mac,false,true,true)+","+row(prefix+"8.95",win,false,true,true)+","+
        row(prefix+"9",win,true,true,true)+","+row(prefix+"10",win,false,false,true)+","+row("v99",win,false,true,true)+","+
        row(prefix+"8.96",win,false,true,false)+"]";
    const auto windows=studioUpdate::select(json,win),apple=studioUpdate::select(json,mac);
    NX_EXPECT(windows.valid&&windows.latest.beta=="8.96"&&windows.compatible.beta=="8.95");
    NX_EXPECT(apple.valid&&apple.compatible.beta=="8.9"&&apple.compatible.url==base+"/download/"+prefix+"8.9/"+mac);
    NX_EXPECT(studioUpdate::select(json,"Nexgen-linux-x64.tar.gz").compatible.tag.empty());
    NX_EXPECT(!studioUpdate::select("invalid",win).valid&&!studioUpdate::select("{}",win).valid);
    NX_EXPECT(studioUpdate::parseVersion("9",a)&&studioUpdate::parseVersion("9.0.0",b)&&a<=b&&b<=a);
    NX_EXPECT(studioUpdate::parseVersion("9.2.10",a)&&studioUpdate::parseVersion("9.10.1",b)&&b>a);
    const auto newer=row(prefix+"9.1",win,false,true,true);
    const auto older=row(prefix+"8.95",win,false,true,true);
    for(const char* size:{"0","-1","1.5","2147483649"})
    {
        auto invalid=newer;
        invalid.replace(invalid.find("\"size\":123")+7,3,size);
        const auto selection=studioUpdate::select("["+older+","+invalid+"]",win);
        NX_EXPECT(selection.valid&&selection.latest.beta=="9.1"&&selection.compatible.beta=="8.95");
    }
    auto duplicate=newer;
    const auto assetStart=duplicate.find("[{");
    const auto assetEnd=duplicate.find("}]");
    NX_EXPECT(assetStart!=std::string::npos&&assetEnd!=std::string::npos);
    if(assetStart!=std::string::npos&&assetEnd!=std::string::npos)
    {
        const auto asset=duplicate.substr(assetStart+1,assetEnd-assetStart);
        duplicate.insert(assetEnd+1,","+asset);
        const auto selection=studioUpdate::select("["+older+","+duplicate+"]",win);
        NX_EXPECT(selection.valid&&selection.compatible.beta=="8.95");
    }
}

NX_TEST(nativeStudioAnimationClipScrub)
{
    ModelData model;
    ModelAnimation clip{};snprintf(clip.name,sizeof(clip.name),"Walk");clip.length=2;
    model.animations.push(clip);
    Asset asset;asset.model=&model;Appearance look{};look.model=&asset;look.animation=0;look.speed=1;look.change=0.5f;look.bentReady=true;
    NX_EXPECT(studioAnimationClip(&look)&&studioSeekAnimation(&look,1.5f));
    NX_EXPECT(look.time==1.5f&&look.speed==0&&look.change==0&&!look.bentReady&&!look.loop);
    NX_EXPECT(studioSeekAnimation(&look,99)&&look.time==2);
    NX_EXPECT(!studioAdvanceAnimation(&look,0.05f,false)&&look.time==2);
    NX_EXPECT(studioAdvanceAnimation(&look,0.05f,true)&&fabsf(look.time-0.05f)<0.001f);
    NX_EXPECT(studioSeekAnimation(&look,-1)&&look.time==0);
    NX_EXPECT(!studioSeekAnimation(&look,NAN)&&look.time==0);
    look.animation=-1;NX_EXPECT(!studioSeekAnimation(&look,1)&&!studioAnimationClip(&look));
    NX_EXPECT(model.animations[0].length==2&&std::string(model.animations[0].name)=="Walk");
}

NX_TEST(nativeRetargetMapping)
{
    ModelData from,to;
    const auto add=[](ModelData& model,const char* name,int parent)
    {
        ModelBone b{};b.parent=parent;b.size={1,1,1};b.turn={};
        snprintf(b.name,sizeof(b.name),"%s",name);model.bones.push(b);
    };
    add(from,"Hips",-1);add(from,"forearm.L",0);add(from,"Head",0);
    add(from,"LeftForeArm",0);add(from,"Custom",0);
    add(to,"Pelvis",-1);add(to,"LeftForeArm",0);add(to,"Head",0);
    add(to,"Unmapped",0);add(to,"lowerarm_l",0);
    ModelBorrowMapping mapping;
    NX_EXPECT(to.inspectBorrowMapping(from,mapping));
    NX_EXPECT(mapping.count==5&&mapping.matched==4&&mapping.hips==0);
    NX_EXPECT(mapping.entries[0].source==0&&mapping.entries[0].match==BorrowMatch::BodyPart);
    NX_EXPECT(mapping.entries[1].source==3&&mapping.entries[1].match==BorrowMatch::ExactName&&!mapping.entries[1].ambiguous);
    NX_EXPECT(mapping.entries[2].source==2&&mapping.entries[2].match==BorrowMatch::ExactName);
    NX_EXPECT(mapping.entries[3].source==-1&&mapping.entries[3].match==BorrowMatch::Unmatched);
    NX_EXPECT(mapping.entries[4].source==1&&mapping.entries[4].ambiguous);
    StudioRetargetDraft draft;
    NX_EXPECT(draft.refresh(to,from)&&draft.ready&&draft.mapping.matched==4);
    NX_EXPECT(draft.set(3,4)&&draft.refresh(to,from)&&draft.mapping.matched==5);
    NX_EXPECT(draft.mapping.entries[3].match==BorrowMatch::Explicit);
    NX_EXPECT(!draft.set(5,0)&&!draft.set(0,99));
    NX_EXPECT(draft.set(3,-1)&&draft.refresh(to,from)&&draft.mapping.matched==4);
    snprintf(from.bones[4].name,sizeof(from.bones[4].name),"Head");
    NX_EXPECT(draft.refresh(to,from)&&!draft.set(3,4)&&draft.mapping.entries[2].ambiguous);
    snprintf(from.bones[4].name,sizeof(from.bones[4].name),"Custom");
    NX_EXPECT(draft.refresh(to,from)&&draft.overrides[3]==-1);
    std::string profile,error;
    NX_EXPECT(draft.set(3,4)&&draft.refresh(to,from)&&studioWriteRetargetProfile(to,from,draft,profile,error));
    StudioRetargetDraft restored;
    NX_EXPECT(studioReadRetargetProfile(to,from,profile,restored,error)&&restored.overrides==draft.overrides&&restored.mapping.matched==5);
    const auto key=studioRetargetProfileName(draft.targetRig,draft.sourceRig);
    NX_EXPECT(key==studioRetargetProfileName(restored.targetRig,restored.sourceRig)&&key!=studioRetargetProfileName(draft.sourceRig,draft.targetRig));
    std::string named;
    NX_EXPECT(studioRetargetProfileName(draft.targetRig,draft.sourceRig,"walk")!=key);
    NX_EXPECT(studioRetargetProfileName(draft.targetRig,draft.sourceRig,"../bad").empty());
    const auto walkName=studioRetargetProfileName(draft.targetRig,draft.sourceRig,"walk");
    const auto runName=studioRetargetProfileName(draft.targetRig,draft.sourceRig,"run");
    const std::vector<std::string> files={walkName,key,runName,walkName,"folder/"+key,
        studioRetargetProfileName(draft.sourceRig,draft.targetRig,"other"),"not-a-profile.json",
        key.substr(0,key.find(".bpretarget.json"))+"-../bad.bpretarget.json"};
    const auto variants=studioRetargetProfileVariants(draft.targetRig,draft.sourceRig,files);
    NX_EXPECT(variants.size()==3&&variants[0].empty()&&variants[1]=="run"&&variants[2]=="walk");
    NX_EXPECT(studioWriteRetargetProfile(to,from,draft,named,error,"walk"));
    NX_EXPECT(!studioReadRetargetProfile(to,from,named,restored,error)&&restored.overrides[3]==4);
    NX_EXPECT(!studioReadRetargetProfile(to,from,profile,restored,error,"walk"));
    NX_EXPECT(!studioReadRetargetProfile(to,from,named,restored,error,"run"));
    NX_EXPECT(studioReadRetargetProfile(to,from,named,restored,error,"walk")&&restored.overrides==draft.overrides);
    to.bones[3].parent=2;
    NX_EXPECT(!studioReadRetargetProfile(to,from,profile,restored,error)&&restored.overrides[3]==4);
    NX_EXPECT(draft.refresh(to,from)&&draft.overrides[3]==-1);
    to.bones[3].parent=0;
    NX_EXPECT(!studioReadRetargetProfile(to,from,"{}",restored,error)&&restored.overrides[3]==4);
    NX_EXPECT(studioReadRetargetProfile(to,from,profile,restored,error)&&restored.mapping.matched==5);
    const char* pairs[]={"LeftForeArm=forearm.L","Unmapped=Custom","Bad=Head"};
    NX_EXPECT(to.inspectBorrowMapping(from,mapping,pairs,3));
    NX_EXPECT(mapping.matched==5&&mapping.invalidPairs==1);
    NX_EXPECT(mapping.entries[1].match==BorrowMatch::Explicit&&mapping.entries[1].source==1&&mapping.entries[1].reused&&mapping.entries[4].reused);
    NX_EXPECT(mapping.entries[3].source==4&&mapping.entries[3].match==BorrowMatch::Explicit);
    NX_EXPECT(!from.animations.count()&&!to.animations.count()&&!to.channels.count());
    to.bones[0].parent=1;
    NX_EXPECT(!to.inspectBorrowMapping(from,mapping)&&mapping.matched==5);
    NX_EXPECT(to.borrow(from)==0);
    to.bones[0].parent=-1;
    NX_EXPECT(!to.inspectBorrowMapping(from,mapping,nullptr,1));
    NX_EXPECT(!to.inspectBorrowMapping(to,mapping));
    ModelAnimation clip{};snprintf(clip.name,sizeof(clip.name),"Rest");clip.root=-1;
    from.animations.push(clip);from.high.y=to.high.y=2;
    NX_EXPECT(to.borrow(from,"Rest","Copy-",pairs,3)==1);
    NX_EXPECT(to.animations.count()==1&&to.findAnimation("Copy-Rest")==0&&to.channels.count()==5);
    NX_EXPECT(from.animations.count()==1&&!from.channels.count());
}

NX_TEST(nativeRetargetPrivatePreview)
{
    ModelData from,to;
    from.low=to.low={0,0,0};from.high=to.high={0,3,0};
    for(auto* model:{&from,&to})
    {
        ModelBone b{};b.size={1,1,1};b.turn={};b.parent=-1;
        snprintf(b.name,sizeof(b.name),"Hips");model->bones.push(b);
        b.parent=0;b.place={0,1,0};snprintf(b.name,sizeof(b.name),"Head");model->bones.push(b);
        b.parent=1;b.place={0,1,0};snprintf(b.name,sizeof(b.name),"Tip");model->bones.push(b);
    }
    ModelChannel channel{};channel.bone=0;channel.path=ModelPath::Place;channel.count=2;channel.width=3;
    channel.times=static_cast<float*>(memAlloc(2*sizeof(float),MemTag::General));
    channel.values=static_cast<float*>(memAlloc(6*sizeof(float),MemTag::General));
    NX_EXPECT(channel.times&&channel.values);
    if(!channel.times||!channel.values){memFree(channel.times);memFree(channel.values);return;}
    channel.times[0]=0;channel.times[1]=1;
    const float values[]={0,0,0,1,0,0};memcpy(channel.values,values,sizeof(values));from.channels.push(channel);
    ModelAnimation clip{};snprintf(clip.name,sizeof(clip.name),"Walk");clip.length=1;clip.count=1;clip.root=0;from.animations.push(clip);
    StudioMediaClipPreview media;
    NX_EXPECT(media.bind(from,0)&&media.frame.count==3&&media.duration==1);
    NX_EXPECT(media.toggle(from)&&media.advance(from,0.5f)&&fabsf(media.frame.joints[0].x-0.5f)<0.002f);
    NX_EXPECT(media.advance(from,0.75f)&&fabsf(media.time-0.25f)<0.00001f);
    media.loop=false;
    NX_EXPECT(media.advance(from,2)&&media.time==1&&!media.playing);
    NX_EXPECT(media.toggle(from)&&media.time==0);
    NX_EXPECT(!media.seek(to,0.5f)&&!media.seek(from,NAN));
    NX_EXPECT(media.seek(from,0.75f)&&fabsf(media.frame.joints[0].x-0.75f)<0.002f);
    from.bones[0].parent=2;
    NX_EXPECT(!media.bind(from,0)&&!media.modelIdentity);
    from.bones[0].parent=-1;
    NX_EXPECT(!media.bind(from,99)&&media.bind(from,0));
    media.clear();NX_EXPECT(!media.modelIdentity&&!media.frame.count);
    StudioRetargetDraft draft;StudioRetargetPreview preview;std::string error;
    NX_EXPECT(draft.refresh(to,from)&&preview.build(to,from,draft,0,error));
    NX_EXPECT(preview.ready()&&preview.matches(to,from,0)&&preview.duration==1);
    NX_EXPECT(preview.seek(from,0.5f));
    NX_EXPECT(fabsf(preview.donor.joints[0].x-0.5f)<0.002f&&fabsf(preview.destination.joints[0].x-0.5f)<0.002f);
    NX_EXPECT(preview.destination.count==3&&preview.destination.parents[2]==1);
    BonePose bakedLocals[kModelBones];
    NX_EXPECT(preview.destinationLocals(to,bakedLocals)&&fabsf(bakedLocals[0].place.x-0.5f)<0.002f);
    NX_EXPECT(!preview.destinationLocals(from,bakedLocals));
    BonePose sourceLocals[kModelBones];
    NX_EXPECT(preview.sourceLocals(from,sourceLocals)&&fabsf(sourceLocals[0].place.x-0.5f)<0.002f);
    NX_EXPECT(!preview.sourceLocals(to,sourceLocals));
    from.bones[2].parent=0;
    NX_EXPECT(!preview.sourceLocals(from,sourceLocals)&&!preview.matches(to,from,0));
    NX_EXPECT(!preview.seek(from,0.25f)&&!preview.advance(from,0.25f)&&preview.time==0.5f);
    from.bones[2].parent=1;
    snprintf(from.bones[2].name,sizeof(from.bones[2].name),"Changed");
    NX_EXPECT(!preview.matches(to,from,0)&&!preview.sourceLocals(from,sourceLocals));
    memset(from.bones[2].name,65,sizeof(from.bones[2].name));
    NX_EXPECT(!preview.matches(to,from,0)&&!preview.seek(from,0.25f));
    snprintf(from.bones[2].name,sizeof(from.bones[2].name),"Tip");
    NX_EXPECT(preview.matches(to,from,0));
    from.animations[0].length=2;
    NX_EXPECT(!preview.matches(to,from,0)&&!preview.seek(from,0.25f));
    from.animations[0].length=1;
    from.animations[0].count=0;
    NX_EXPECT(!preview.matches(to,from,0)&&!preview.sourceLocals(from,sourceLocals));
    from.animations[0].count=1;
    NX_EXPECT(preview.matches(to,from,0));
    NX_EXPECT(preview.sourceLocals(from,sourceLocals));
    const auto* baked=preview.bakedModel(to);
    NX_EXPECT(baked&&baked->animations.count()==1&&!preview.bakedModel(from));
    // Minimal embedded GLB fixture exercises real animation chunk construction.
    JsonValue gltf;std::string errorGLB,name;
    const char json[]="{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":4}],\"bufferViews\":[],\"accessors\":[],\"nodes\":[{\"name\":\"Hips\",\"children\":[1]},{\"name\":\"Head\",\"children\":[2]},{\"name\":\"Tip\"}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0}";
    NX_EXPECT(gltf.parse(json,sizeof(json)-1,errorGLB));
    std::vector<u8> bin(4,0),input,output;
    NX_EXPECT(studioRetargetExport::pack(gltf,bin,input,errorGLB));
    if(baked)
    {
        NX_EXPECT(studioRetargetExport::appendClip(input.data(),input.size(),to,*baked,output,name,errorGLB)&&name=="RT_Walk");
        JsonValue exported;std::vector<u8> payload;
        NX_EXPECT(studioRetargetExport::split(output.data(),output.size(),exported,payload,errorGLB));
        const auto* clips=exported.find("animations");
        NX_EXPECT(clips&&clips->count()==1&&clips->at(0)->find("channels")->count()==baked->channels.count());
        NX_EXPECT(payload.size()>4&&payload[0]==0&&payload[3]==0);
        NX_EXPECT(!studioRetargetExport::appendClip(input.data(),10,to,*baked,output,name,errorGLB));
    }
    to.bones[2].parent=0;NX_EXPECT(!preview.destinationLocals(to,bakedLocals)&&!preview.matches(to,from,0));to.bones[2].parent=1;
    NX_EXPECT(!preview.seek(from,NAN)&&preview.time==0.5f);
    preview.playing=true;
    NX_EXPECT(preview.stepFrame(from,true)&&!preview.playing&&fabsf(preview.time-16.f/30.f)<0.00001f);
    NX_EXPECT(preview.stepFrame(from,false)&&fabsf(preview.time-0.5f)<0.00001f);
    NX_EXPECT(preview.seek(from,0.51f)&&preview.stepFrame(from,false)&&fabsf(preview.time-0.5f)<0.00001f);
    NX_EXPECT(preview.seek(from,0.99f)&&preview.stepFrame(from,true)&&preview.time==1);
    NX_EXPECT(preview.stepFrame(from,true)&&preview.time==1);
    NX_EXPECT(preview.seek(from,0)&&preview.stepFrame(from,false)&&preview.time==0);
    NX_EXPECT(preview.rate()==1.f);
    preview.cycleRate();NX_EXPECT(preview.rate()==2.f);
    preview.playing=true;preview.loop=false;
    NX_EXPECT(preview.advance(from,0.125f)&&fabsf(preview.time-0.25f)<0.00001f);
    preview.cycleRate();NX_EXPECT(preview.rate()==0.25f);
    NX_EXPECT(preview.advance(from,0.4f)&&fabsf(preview.time-0.35f)<0.00001f);
    preview.cycleRate();NX_EXPECT(preview.rate()==0.5f);
    preview.resetRate();NX_EXPECT(preview.rate()==1.f);
    preview.playing=true;preview.loop=false;
    NX_EXPECT(preview.advance(from,2)&&preview.time==1&&!preview.playing);
    preview.playing=true;preview.loop=true;
    NX_EXPECT(preview.advance(from,0.25f)&&fabsf(preview.time-0.25f)<0.001f);
    NX_EXPECT(preview.rangeStart()==0&&preview.rangeEnd()==1);
    NX_EXPECT(preview.setRangeMark(false)&&!preview.playing&&preview.rangeStart()==0.25f);
    NX_EXPECT(preview.seek(from,0.75f)&&preview.setRangeMark(true)&&preview.rangeEnd()==0.75f);
    NX_EXPECT(!preview.setRangeMark(false)&&preview.rangeStart()==0.25f);
    NX_EXPECT(preview.togglePlayback(from)&&preview.playing&&preview.time==0.25f);
    NX_EXPECT(preview.advance(from,0.625f)&&fabsf(preview.time-0.375f)<0.00001f);
    preview.loop=false;
    NX_EXPECT(preview.advance(from,1)&&!preview.playing&&preview.time==0.75f);
    NX_EXPECT(preview.seek(from,0.9f)&&preview.togglePlayback(from)&&preview.time==0.25f);
    NX_EXPECT(preview.stepFrame(from,false)&&!preview.playing&&preview.time<preview.rangeStart());
    preview.resetRange();NX_EXPECT(preview.rangeStart()==0&&preview.rangeEnd()==preview.duration);
    NX_EXPECT(preview.bakedModel(to)&&preview.bakedModel(to)->animations[0].length==1);
    NX_EXPECT(!to.animations.count()&&!to.channels.count()&&from.animations.count()==1&&from.channels.count()==1);
    StudioRetargetClipPage page;
    page.refresh(from,0,true);NX_EXPECT(!page.count&&!page.total&&!page.first);
    ModelData browse; browse.animations.push(clip);
    for(u32 i=0;i<8;++i)
    {
        ModelAnimation extra{};snprintf(extra.name,sizeof(extra.name),i%2?"RT_Clip%u":"Clip%u",i);
        extra.length=2.f+i;extra.count=0;browse.animations.push(extra);
    }
    ModelAnimation malformed{};memset(malformed.name,65,sizeof(malformed.name));browse.animations.push(malformed);
    page.refresh(browse,999,false);
    NX_EXPECT(page.total==9&&page.count==6&&page.first==3&&page.rows[0].index==3&&page.rows[5].index==8);
    page.refresh(browse,0,true);
    NX_EXPECT(page.total==4&&page.count==4&&page.rows[0].index==2&&page.rows[0].name=="RT_Clip1"&&page.rows[0].duration==3.f&&page.rows[0].channels==0);
    page.refresh(browse,999,false,"cLiP1");
    NX_EXPECT(page.total==1&&page.count==1&&!page.first&&page.rows[0].index==2);
    page.refresh(browse,0,true,"CLIP2");
    NX_EXPECT(!page.total&&!page.count);
    page.refresh(browse,0,true,"clip");
    NX_EXPECT(page.total==4&&page.rows[3].index==8);
    page.refresh(browse,0,false,"walk");
    NX_EXPECT(page.total==1&&page.rows[0].index==0);
    page.clear();NX_EXPECT(!page.total&&!page.count&&!page.first);
    for(const auto& row:page.rows)NX_EXPECT(row.name.empty()&&!row.index&&!row.duration&&!row.channels);
    from.animations[0].length=121;
    NX_EXPECT(!preview.build(to,from,draft,0,error)&&!preview.ready()&&!preview.destination.count);
    NX_EXPECT(!to.animations.count()&&!to.channels.count());
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeRetargetExportRoundTrip)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintDocument doc;doc.create();std::string error;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    NX_EXPECT(blueprintEnsureAssetFolder(r.platform,doc.assetRoot,"Screen",error));
    const auto folder="own/"+doc.assetRoot+"/Screen/asset/";
    const auto path=folder+"rig.gltf";
    const std::string json="{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":68,\"uri\":\"mesh.bin\"}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36,\"target\":34962},{\"buffer\":0,\"byteOffset\":36,\"byteLength\":8},{\"buffer\":0,\"byteOffset\":44,\"byteLength\":24}],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,2,0]},{\"bufferView\":1,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1]},{\"bufferView\":2,\"componentType\":5126,\"count\":2,\"type\":\"VEC3\"}],\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],\"nodes\":[{\"name\":\"Hips\",\"children\":[1],\"mesh\":0},{\"name\":\"Head\",\"translation\":[0,1,0],\"children\":[2]},{\"name\":\"Tip\",\"translation\":[0,1,0]}],\"animations\":[{\"name\":\"Walk\",\"samplers\":[{\"input\":1,\"output\":2,\"interpolation\":\"LINEAR\"}],\"channels\":[{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"translation\"}}]}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0}";
    const float values[]={0,0,0,1,0,0,0,2,0,0,1,0,0,0,1,0,0};
    std::vector<u8> payload;
    for(float v:values){u32 bits;memcpy(&bits,&v,4);studioRetargetExport::append32(payload,bits);}
    r.platform.files[path]=json;
    r.platform.files[folder+"mesh.bin"]=std::string(reinterpret_cast<const char*>(payload.data()),payload.size());
    std::vector<u8> glb;
    const bool prepared=studioRetargetExport::prepare(r.platform,path,glb,error);
    if(!prepared)NX_ERROR("Retarget export fixture preparation: %s",error.c_str());
    NX_EXPECT(prepared);
    if(!prepared||glb.empty())return;
    auto* original=loadModel(glb.data(),glb.size(),"fixture.glb");
    auto* donor=loadModel(glb.data(),glb.size(),"fixture-source.glb");
    NX_EXPECT(original&&donor);
    if(original&&donor)
    {
        StudioRetargetDraft draft;StudioRetargetPreview preview;
        NX_EXPECT(draft.refresh(*original,*donor)&&preview.build(*original,*donor,draft,0,error));
        std::string result,reference,clip;
        const bool savedOK=studioRetargetExport::save(r.platform,doc.assetRoot,path,*original,preview,result,error,&reference,&clip);
        if(!savedOK)NX_ERROR("Retarget export fixture save: %s",error.c_str());
        NX_EXPECT(savedOK);
        NX_EXPECT(result=="shared:model/retarget-1.glb | Clip: RT_Walk"&&reference=="shared:model/retarget-1.glb"&&clip=="RT_Walk");
        std::string actor,child,source,graph;
        NX_EXPECT(doc.createVisualAsset("animation",graph,error)&&
            doc.createVisualAsset("actor",actor,error)&&
            doc.setVisualActorProperty(actor,0,"model","asset:rig.gltf",error)&&
            doc.setVisualActorProperty(actor,0,"animate","Walk",error)&&
            doc.setVisualActorProperty(actor,0,"animationBlueprint",graph,error)&&
            doc.setVisualActorProperty(actor,0,"place","1,2,3",error)&&
            doc.createVisualActorChild(actor,child,error));
        NX_EXPECT(doc.setVisualActorProperty(child,0,"model",reference,error)&&doc.visualActorSource(child,source,error));
        {
            JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
            const auto item=tree.root()["entities"].first();
            NX_EXPECT(std::string(item["model"].text())==reference&&std::string(item["animate"].text())=="Walk"&&item["place"][static_cast<u32>(1)].number()==2);
        }
        NX_EXPECT(doc.visualActorSource(actor,source,error));
        {
            JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
            NX_EXPECT(std::string(tree.root()["entities"].first()["model"].text())=="asset:rig.gltf");
        }
        NX_EXPECT(doc.undo()&&doc.visualActorSource(child,source,error));
        {
            JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
            NX_EXPECT(std::string(tree.root()["entities"].first()["model"].text())=="asset:rig.gltf");
        }
        const auto revision=doc.revision();
        NX_EXPECT(!doc.setVisualActorProperty(child,0,"model",reference,error,"bad\nclip")&&doc.revision()==revision);
        NX_EXPECT(doc.setVisualActorProperty(child,0,"model",reference,error,clip)&&doc.visualActorSource(child,source,error));
        {
            JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
            const auto item=tree.root()["entities"].first();
            NX_EXPECT(std::string(item["model"].text())==reference&&std::string(item["animate"].text())==clip&&
                std::string(item["animationBlueprint"].text())==graph&&item["place"][static_cast<u32>(1)].number()==2);
        }
        NX_EXPECT(doc.visualActorSource(actor,source,error));
        {
            JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
            const auto item=tree.root()["entities"].first();
            NX_EXPECT(std::string(item["model"].text())=="asset:rig.gltf"&&std::string(item["animate"].text())=="Walk");
        }
        NX_EXPECT(doc.undo()&&doc.visualActorSource(child,source,error));
        {
            JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
            const auto item=tree.root()["entities"].first();
            NX_EXPECT(std::string(item["model"].text())=="asset:rig.gltf"&&std::string(item["animate"].text())=="Walk"&&std::string(item["animationBlueprint"].text())==graph);
        }
        const auto output="own/"+doc.assetRoot+"/_global/model/retarget-1.glb";
        const auto saved=r.platform.files[output];
        auto* exported=loadModel(reinterpret_cast<const u8*>(saved.data()),saved.size(),"export.glb");
        NX_EXPECT(exported&&exported->findAnimation("Walk")==0&&exported->findAnimation("RT_Walk")==1);
        const auto* expectedBake=preview.bakedModel(*original);
        if(expectedBake)
        {
            const std::vector<u8> savedBytes(saved.begin(),saved.end());
            NX_EXPECT(studioRetargetExport::verify(*original,*expectedBake,savedBytes,"RT_Walk",error));
            // Alter one expected interior key, away from the old three pose checks.
            for(u32 i=0;i<expectedBake->channels.count();++i)
            {
                const auto& ch=expectedBake->channels[i];
                if(ch.path!=ModelPath::Place||ch.count<9)continue;
                const float old=ch.values[7u*ch.width];ch.values[7u*ch.width]=old+0.125f;
                NX_EXPECT(!studioRetargetExport::verify(*original,*expectedBake,savedBytes,"RT_Walk",error));
                ch.values[7u*ch.width]=old;
                NX_EXPECT(studioRetargetExport::verify(*original,*expectedBake,savedBytes,"RT_Walk",error));
                break;
            }
            const auto& oldBone=original->bones[2].place;
            const Vec3 rest=oldBone;
            original->bones[2].place.x+=0.25f;
            NX_EXPECT(!studioRetargetExport::verify(*original,*expectedBake,savedBytes,"RT_Walk",error));
            original->bones[2].place=rest;
        }
        if(exported)
        {
            BonePose locals[kModelBones];exported->sample(1,0.5f,locals);
            NX_EXPECT(fabsf(locals[0].place.x-0.5f)<0.002f&&exported->mesh.indices.count()==original->mesh.indices.count());
            destroy(exported);
        }
        NX_EXPECT(studioRetargetExport::save(r.platform,doc.assetRoot,path,*original,preview,result,error)&&result=="shared:model/retarget-2.glb | Clip: RT_Walk");
        NX_EXPECT(r.platform.files[output]==saved&&r.platform.files[path]==json&&original->animations.count()==1);
        NX_EXPECT(preview.seek(*donor,0.23f)&&preview.setRangeMark(false));
        NX_EXPECT(preview.seek(*donor,0.71f)&&preview.setRangeMark(true));
        const auto* full=preview.bakedModel(*original);
        NX_EXPECT(full&&full->animations[0].length==1.f);
        if(full)
        {
            ModelData invalid;
            NX_EXPECT(!studioRetargetExport::trimClip(*full,0.7f,0.2f,invalid,error)&&!invalid.animations.count());
            NX_EXPECT(studioRetargetExport::save(r.platform,doc.assetRoot,path,*original,preview,result,error,&reference,&clip,true));
            NX_EXPECT(reference=="shared:model/retarget-3.glb"&&clip=="RT_Walk");
            const auto croppedFile=r.platform.files["own/"+doc.assetRoot+"/_global/model/retarget-3.glb"];
            auto* cropped=loadModel(reinterpret_cast<const u8*>(croppedFile.data()),croppedFile.size(),"range.glb");
            NX_EXPECT(cropped&&cropped->findAnimation("RT_Walk")==1);
            if(cropped&&cropped->animations.count()==2)
            {
                NX_EXPECT(fabsf(cropped->animations[1].length-0.48f)<0.00001f&&cropped->animations[0].length==1.f);
                for(float phase:{0.f,0.25f,0.5f,0.75f,1.f})
                {
                    BonePose x[kModelBones],y[kModelBones];
                    cropped->sample(1,0.48f*phase,x);full->sample(0,0.23f+0.48f*phase,y);
                    for(u32 i=0;i<original->bones.count();++i)
                        NX_EXPECT((x[i].place-y[i].place).length()<0.002f&&fabsf(fabsf(x[i].turn.x*y[i].turn.x+x[i].turn.y*y[i].turn.y+x[i].turn.z*y[i].turn.z+x[i].turn.w*y[i].turn.w)-1.f)<0.002f);
                }
            }
            destroy(cropped);
            NX_EXPECT(full->animations[0].length==1.f&&preview.rangeStart()==0.23f&&preview.rangeEnd()==0.71f);
            NX_EXPECT(studioRetargetExport::validExportName("")&&studioRetargetExport::validExportName("Walk-fast_2"));
            NX_EXPECT(!studioRetargetExport::validExportName("bad/name")&&!studioRetargetExport::validExportName("12345678901234567"));
            NX_EXPECT(!studioRetargetExport::save(r.platform,doc.assetRoot,path,*original,preview,result,error,&reference,&clip,true,"bad/name")&&reference.empty()&&clip.empty());
            NX_EXPECT(studioRetargetExport::save(r.platform,doc.assetRoot,path,*original,preview,result,error,&reference,&clip,true,"Walk-fast_2"));
            NX_EXPECT(reference=="shared:model/retarget-4.glb"&&clip=="RT_Walk-fast_2");
            const auto namedFile=r.platform.files["own/"+doc.assetRoot+"/_global/model/retarget-4.glb"];
            auto* named=loadModel(reinterpret_cast<const u8*>(namedFile.data()),namedFile.size(),"named.glb");
            NX_EXPECT(named&&named->findAnimation("RT_Walk-fast_2")==1);
            if(named)
            {
                const auto namedPath="own/"+doc.assetRoot+"/_global/model/retarget-4.glb";
                NX_EXPECT(!studioRetargetExport::saveIsolated(r.platform,doc.assetRoot,namedPath,*named,99,result,error));
                NX_EXPECT(studioRetargetExport::saveIsolated(r.platform,doc.assetRoot,namedPath,*named,1,result,error));
                NX_EXPECT(result=="shared:model/clip-1.glb | Clip: RT_Walk-fast_2");
                const auto isolated=r.platform.files["own/"+doc.assetRoot+"/_global/model/clip-1.glb"];
                auto* single=loadModel(reinterpret_cast<const u8*>(isolated.data()),isolated.size(),"single.glb");
                NX_EXPECT(single&&single->animations.count()==1&&single->findAnimation("RT_Walk-fast_2")==0);
                if(single&&single->animations.count()==1)
                    NX_EXPECT(studioRetargetExport::verifyChannels(*single,single->animations[0],*named,named->animations[1],false));
                destroy(single);
                NX_EXPECT(r.platform.files[namedPath]==namedFile&&named->animations.count()==2);
                NX_EXPECT(studioRetargetExport::saveIsolated(r.platform,doc.assetRoot,namedPath,*named,0,result,error)&&result=="shared:model/clip-2.glb | Clip: Walk");
                using Edit=studioRetargetExport::ClipCopyEdit;
                NX_EXPECT(!studioRetargetExport::saveIsolated(r.platform,doc.assetRoot,namedPath,*named,1,result,error,Edit::Rename,"Walk"));
                NX_EXPECT(!studioRetargetExport::saveIsolated(r.platform,doc.assetRoot,namedPath,*named,1,result,error,Edit::Rename,"bad/name"));
                NX_EXPECT(studioRetargetExport::saveIsolated(r.platform,doc.assetRoot,namedPath,*named,1,result,error,Edit::Rename,"Sprint"));
                NX_EXPECT(result=="shared:model/clip-3.glb | Clip: Sprint");
                const auto renamedFile=r.platform.files["own/"+doc.assetRoot+"/_global/model/clip-3.glb"];
                auto* renamedModel=loadModel(reinterpret_cast<const u8*>(renamedFile.data()),renamedFile.size(),"rename.glb");
                NX_EXPECT(renamedModel&&renamedModel->animations.count()==2&&renamedModel->findAnimation("Walk")==0&&renamedModel->findAnimation("Sprint")==1);
                if(renamedModel&&renamedModel->animations.count()==2)
                    NX_EXPECT(studioRetargetExport::verifyChannels(*renamedModel,renamedModel->animations[1],*named,named->animations[1],false));
                destroy(renamedModel);
                NX_EXPECT(studioRetargetExport::saveIsolated(r.platform,doc.assetRoot,namedPath,*named,0,result,error,Edit::Remove));
                NX_EXPECT(result=="shared:model/clip-4.glb | Removed: Walk");
                const auto removedFile=r.platform.files["own/"+doc.assetRoot+"/_global/model/clip-4.glb"];
                auto* removedModel=loadModel(reinterpret_cast<const u8*>(removedFile.data()),removedFile.size(),"remove.glb");
                NX_EXPECT(removedModel&&removedModel->animations.count()==1&&removedModel->findAnimation("RT_Walk-fast_2")==0);
                destroy(removedModel);
                NX_EXPECT(r.platform.files[namedPath]==namedFile&&named->animations.count()==2);
                std::vector<u8> renamed;
                std::string unique;
                NX_EXPECT(studioRetargetExport::appendClip(reinterpret_cast<const u8*>(namedFile.data()),namedFile.size(),*named,*full,renamed,unique,error,"Walk-fast_2")&&unique=="RT_Walk-fast_2_1");
                destroy(named);
            }
        }
        NX_EXPECT(r.platform.files[output]==saved&&r.platform.files[path]==json);
        r.platform.files.erase(folder+"mesh.bin");
        NX_EXPECT(!studioRetargetExport::prepare(r.platform,path,glb,error));
    }
    destroy(original);destroy(donor);
}
#endif

NX_TEST(nativeTwoBoneIK)
{
    ModelData model;
    ModelBone upper{},lower{},tip{},other{};
    upper.parent=-1;upper.size={1,1,1};upper.turn={};upper.place={1,0,0};
    lower=upper;lower.parent=0;lower.place={1,0,0};
    tip=lower;tip.parent=1;
    other=upper;other.parent=0;other.place={0,0,1};
    snprintf(upper.name,sizeof(upper.name),"Upper");
    snprintf(lower.name,sizeof(lower.name),"Lower");
    snprintf(tip.name,sizeof(tip.name),"Tip");
    snprintf(other.name,sizeof(other.name),"Other");
    model.bones.push(upper);model.bones.push(lower);model.bones.push(tip);model.bones.push(other);
    TwoBoneIKChain chain;
    NX_EXPECT(bindTwoBoneIK(model,"Tip",chain)&&chain.upper==0&&chain.lower==1&&chain.tip==2);
    NX_EXPECT(!bindTwoBoneIK(model,"Lower",chain)&&chain.tip==2);
    BonePose pose[kModelBones];Mat4 joints[kModelBones];
    const auto near=[](const Vec3& a,const Vec3& b){return (a-b).length()<0.002f;};
    model.sample(-1,0,pose);
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{2,1,0},{1,0,2},1));
    model.place(pose,joints);
    NX_EXPECT(near(joints[2].transformPoint({}),{2,1,0}));
    NX_EXPECT(joints[1].transformPoint({}).z>0.5f);
    NX_EXPECT(near(pose[1].place,{1,0,0})&&near(pose[2].place,{1,0,0})&&near(pose[3].place,{0,0,1}));
    model.sample(-1,0,pose);
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{10,0,0},{1,1,0},1));
    model.place(pose,joints);NX_EXPECT(near(joints[2].transformPoint({}),{3,0,0}));
    model.sample(-1,0,pose);
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{10,0,0},{1,1,0},1,60,120));
    model.place(pose,joints);
    NX_EXPECT(near(joints[2].transformPoint({}),{1+std::sqrt(3.f),0,0}));
    model.sample(-1,0,pose);
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{1,0,0},{1,1,0},1,60,120));
    model.place(pose,joints);
    NX_EXPECT(near(joints[2].transformPoint({}),{2,0,0}));
    model.sample(-1,0,pose);
    NX_EXPECT(!solveTwoBoneIK(model,chain,pose,{2,1,0},{1,0,2},1,120,60)&&pose[0].turn.w==1&&pose[1].turn.w==1);
    NX_EXPECT(!solveTwoBoneIK(model,chain,pose,{2,1,0},{1,0,2},1,NAN,180));
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{-3,0,0},{1,0,0},1));
    model.place(pose,joints);NX_EXPECT(near(joints[2].transformPoint({}),{-1,0,0}));
    model.sample(-1,0,pose);
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{1,0,0},{1,1,0},1));
    model.place(pose,joints);NX_EXPECT(near(joints[2].transformPoint({}),{1,0,0}));
    model.sample(-1,0,pose);
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{2,1,0},{1,0,2},0));
    model.place(pose,joints);NX_EXPECT(near(joints[2].transformPoint({}),{3,0,0}));
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{2,1,0},{1,0,2},0.5f));
    model.place(pose,joints);
    const Vec3 half=joints[2].transformPoint({});
    NX_EXPECT(!near(half,{3,0,0})&&!near(half,{2,1,0}));
    model.sample(-1,0,pose);pose[0].size={1,2,1};
    NX_EXPECT(!solveTwoBoneIK(model,chain,pose,{2,1,0},{1,0,2},1)&&pose[0].turn.w==1&&pose[1].turn.w==1);
    NX_EXPECT(!solveTwoBoneIK(model,chain,pose,{NAN,0,0},{1,0,2},1));
    model.sample(-1,0,pose);pose[0].size={2,2,2};
    NX_EXPECT(solveTwoBoneIK(model,chain,pose,{3,2,0},{1,0,2},1));
    model.place(pose,joints);NX_EXPECT(near(joints[2].transformPoint({}),{3,2,0}));
    PoseGraphDraft graph;graph.count=4;
    graph.nodes[0]={PoseGraphKind::Rest};
    graph.nodes[1]={PoseGraphKind::TwoBoneIK,0,-1,"",1.f,"Tip"};
    graph.nodes[1].ik.target[0]=2;graph.nodes[1].ik.target[1]=1;
    graph.nodes[1].ik.pole[0]=1;graph.nodes[1].ik.pole[1]=0;graph.nodes[1].ik.pole[2]=2;
    graph.nodes[2]={PoseGraphKind::LocalToComponent,1};graph.nodes[3]={PoseGraphKind::Output,2};
    BoundPoseGraph bound;PoseGraphScratch scratch;std::string error;
    NX_EXPECT(bindPoseGraph(graph,model,bound,error)&&evaluatePoseGraph(bound,0,scratch,joints));
    NX_EXPECT(near(joints[2].transformPoint({}),{2,1,0}));
    graph.nodes[1].ik.minBend=120;graph.nodes[1].ik.maxBend=120;
    NX_EXPECT(bindPoseGraph(graph,model,bound,error)&&evaluatePoseGraph(bound,0,scratch,joints));
    NX_EXPECT(fabsf((joints[2].transformPoint({})-Vec3{1,0,0}).length()-1.f)<0.002f);
    graph.nodes[1].ik.minBend=0;graph.nodes[1].ik.maxBend=180;
    graph.nodes[1].nodeId="ik";
    NX_EXPECT(bindPoseGraph(graph,model,bound,error));
    PoseIKInspection inspection;inspection.nodeId="ik";
    NX_EXPECT(evaluatePoseGraphLocals(bound,0,scratch,nullptr,-1,nullptr,&inspection)!=nullptr&&inspection.found&&inspection.solved);
    NX_EXPECT(near(inspection.parent.transformPoint({}),{}));
    Vec3 dragged;
    const Mat4 parent=compose({3,4,5},Quat::fromAngles({20,40,10}),{2,2,2});
    const Vec3 original{1,2,3};const Vec2 movement{20,-15};
    NX_EXPECT(studioPoseIKDrag(parent,50,movement,original,dragged));
    const Vec2 projected=studioPoseProject(parent.transformDirection(dragged-original))*50.f;
    NX_EXPECT(fabsf(projected.x-movement.x)<0.001f&&fabsf(projected.y-movement.y)<0.001f);
    NX_EXPECT(!studioPoseIKDrag(Mat4::scale({0,0,0}),50,movement,original,dragged));
    NX_EXPECT(!studioPoseIKDrag(parent,0,movement,original,dragged));
    BoundPoseGraph independent;
    NX_EXPECT(bindPoseGraph(graph,model,independent,error));
    NX_EXPECT(setPoseIKTarget(bound,"ik",{1,1,0},{1,0,2}));
    NX_EXPECT(evaluatePoseGraph(bound,0,scratch,joints)&&near(joints[2].transformPoint({}),{1,1,0}));
    NX_EXPECT(!setPoseIKTarget(bound,"missing",{2,1,0},{1,0,2}));
    NX_EXPECT(!setPoseIKTarget(bound,"ik",{NAN,0,0},{1,0,2}));
    NX_EXPECT(!setPoseIKTarget(bound,"ik",{2,1,0},{0,10001,0}));
    NX_EXPECT(evaluatePoseGraph(bound,0,scratch,joints)&&near(joints[2].transformPoint({}),{1,1,0}));
    NX_EXPECT(evaluatePoseGraph(independent,0,scratch,joints)&&near(joints[2].transformPoint({}),{2,1,0}));
    const Mat4 actor=compose({10,4,-2},Quat::fromAngles({0,90,0}),{2,2,2});
    const Vec3 goal=actor.transformPoint({2,1,0}),worldPole=actor.transformPoint({1,0,2});
    NX_EXPECT(setPoseIKTarget(bound,"ik",goal,worldPole,true));
    auto checkWorld=[&](const Mat4& world)
    {
        const auto* local=evaluatePoseGraphLocals(bound,0,scratch,nullptr,-1,nullptr,nullptr,&world);
        if(!local)return false;
        model.place(local,joints);
        return near(world.transformPoint(joints[2].transformPoint({})),goal);
    };
    NX_EXPECT(checkWorld(actor));
    const Mat4 moved=compose({10,4.25f,-2},Quat::fromAngles({0,90,0}),{2,2,2});
    NX_EXPECT(checkWorld(moved));
    const Mat4 singular=Mat4::scale({0,1,1});
    const auto* bypass=evaluatePoseGraphLocals(bound,0,scratch,nullptr,-1,nullptr,nullptr,&singular);
    NX_EXPECT(bypass!=nullptr);
    if(bypass){model.place(bypass,joints);NX_EXPECT(near(joints[2].transformPoint({}),{3,0,0}));}
    NX_EXPECT(setPoseIKTarget(bound,"ik",{1,1,0},{1,0,2}));
    NX_EXPECT(evaluatePoseGraph(bound,0,scratch,joints)&&near(joints[2].transformPoint({}),{1,1,0}));
    PoseStateInstance state;
    state.machine.model=&model;state.machine.stateCount=2;
    state.machine.poses[0]=independent;state.machine.poses[1]=independent;
    NX_EXPECT(setPoseStateIKTarget(state,"ik",{1,1,0},{1,0,2}));
    state.playback.state=1;state.playback.outgoing=0;
    NX_EXPECT(setPoseStateIKTarget(state,"ik",{1,-1,0},{1,0,2}));
    NX_EXPECT(evaluatePoseGraph(state.machine.poses[0],0,scratch,joints)&&near(joints[2].transformPoint({}),{1,1,0}));
    NX_EXPECT(evaluatePoseGraph(state.machine.poses[1],0,scratch,joints)&&near(joints[2].transformPoint({}),{1,-1,0}));
    graph.nodes[1].weightParameter=0;
    NX_EXPECT(bindPoseGraph(graph,model,bound,error));
    const float parameters[kPoseParameters]={0,0,0,0};
    const auto* locals=evaluatePoseGraphLocals(bound,0,scratch,parameters);
    NX_EXPECT(locals!=nullptr);
    if(locals){model.place(locals,joints);NX_EXPECT(near(joints[2].transformPoint({}),{3,0,0}));}
    graph.nodes[1].maskRoot="Missing";NX_EXPECT(!bindPoseGraph(graph,model,bound,error));
    model.bones.push(tip);
    NX_EXPECT(!bindTwoBoneIK(model,"Tip",chain));
}

NX_TEST(nativeGroundIKAlignment)
{
    BonePose foot{};foot.turn={};foot.size={1,1,1};foot.place={1,2,3};
    const Vec3 normal=Vec3{0,1,1}.normalized();
    NX_EXPECT(alignPoseIKTip(Mat4{},foot,{0,1,0},normal,1,90));
    NX_EXPECT((foot.turn.rotate({0,1,0})-normal).length()<0.002f);
    NX_EXPECT((foot.place-Vec3{1,2,3}).length()<0.002f);
    foot.turn={};
    NX_EXPECT(alignPoseIKTip(Mat4{},foot,{0,1,0},normal,1,15));
    NX_EXPECT(fabsf(foot.turn.rotate({0,1,0}).z-std::sin(15.f*0.017453292519943295f))<0.002f);
    foot.turn={};
    const Mat4 rotated=compose({3,4,5},Quat::fromAngles({0,90,0}),{2,2,2});
    NX_EXPECT(alignPoseIKTip(rotated,foot,{0,1,0},normal,1,90));
    NX_EXPECT((rotated.transformDirection(foot.turn.rotate({0,1,0})).normalized()-normal).length()<0.002f);
    foot.turn={};
    NX_EXPECT(!alignPoseIKTip(Mat4::scale({1,2,1}),foot,{0,1,0},normal,1,90)&&foot.turn.w==1);
    NX_EXPECT(!alignPoseIKTip(Mat4::scale({-1,1,1}),foot,{0,1,0},normal,1,90)&&foot.turn.w==1);
    NX_EXPECT(alignPoseIKTip(Mat4{},foot,{0,1,0},normal,0,90)&&foot.turn.w==1);
}
NX_TEST(nativeGroundIKSmoothing)
{
    BoundPoseStep step;
    step.ikHeightResponse=0.1f;step.ikNormalResponse=0.1f;step.ikHeightLag=0.2f;
    step.ikGroundNormalValid=true;step.ikGroundNormal=Vec3{0,1,1}.normalized();
    step.ikTarget={2,0,3};
    smoothPoseIKGround(step,0.1f,{0,1,0},0.1f);
    NX_EXPECT(fabsf(step.ikTarget.y-0.1f*std::exp(-1.f))<0.002f&&step.ikTarget.x==2&&step.ikTarget.z==3);
    NX_EXPECT(step.ikGroundNormal.z>0&&step.ikGroundNormal.z<0.7071f&&fabsf(step.ikGroundNormal.length()-1)<0.002f);
    step.ikTarget.y=0;smoothPoseIKGround(step,2,{0,1,0},0);
    NX_EXPECT(fabsf(step.ikTarget.y-0.2f)<0.002f);
    step.ikTarget.y=1;smoothPoseIKGround(step,0,{0,1,0},0.1f);
    NX_EXPECT(step.ikTarget.y==1);
    step.ikHeightResponse=0;step.ikNormalResponse=0;step.ikTarget.y=0;
    const Vec3 normal=step.ikGroundNormal;
    smoothPoseIKGround(step,1,{0,1,0},0.1f);
    NX_EXPECT(step.ikTarget.y==0&&(step.ikGroundNormal-normal).length()<0.002f);
}
NX_TEST(nativeGroundIKProbe)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    ModelData model;
    ModelBone upper{},lower{},tip{};
    upper.parent=-1;upper.turn={};upper.size={1,1,1};
    lower=upper;lower.parent=0;lower.place={1,0,0};
    tip=lower;tip.parent=1;
    snprintf(upper.name,sizeof(upper.name),"Upper");
    snprintf(lower.name,sizeof(lower.name),"Lower");
    snprintf(tip.name,sizeof(tip.name),"Tip");
    model.bones.push(upper);model.bones.push(lower);model.bones.push(tip);
    Asset asset;asset.model=&model;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    if(!doc.createVisualAsset("actor",id,error)||!doc.visualActorSource(id,source,error)){NX_EXPECT(false);return;}
    JsonTree tree;if(!tree.parse(source.data(),source.size())){NX_EXPECT(false);return;}
    World world(r.assets,r.host,"blueprint",64,0);auto& space=world.space();space.init(&r.solids);
    const auto entity=space.makeActor(tree.root(),"showcase/main",{0,1,0});
    auto* look=entity?space.getAppearance(entity):nullptr;NX_EXPECT(look!=nullptr);if(!look)return;
    auto* original=look->model;look->model=&asset;look->animation=-1;look->change=0;
    PoseGraphDraft graph;graph.count=4;
    graph.nodes[0]={PoseGraphKind::Rest};
    graph.nodes[1]={PoseGraphKind::TwoBoneIK,0,-1,"",1.f,"Tip"};
    graph.nodes[1].nodeId="foot";
    graph.nodes[2]={PoseGraphKind::LocalToComponent,1};graph.nodes[3]={PoseGraphKind::Output,2};
    if(space.setPoseGraph(entity,graph,error))
    {
        space.setGround(0);
        Vec3 joints[kModelBones];
        NX_EXPECT(space.actorPoseIKGround(entity,"foot",{1,0.1f,0},{0,1,2},0.5f,0.5f,0.1f,0.5f,65535));
        NX_EXPECT(space.editorBonePositions(entity,joints)==3&&(joints[2]-Vec3{1,0.1f,0}).length()<0.002f);
        NX_EXPECT(!space.actorPoseIKGround(entity,"foot",{1,0.1f,0},{0,1,2},0.5f,-1,0.1f,0.5f,65535));
        NX_EXPECT(space.editorBonePositions(entity,joints)==3&&(joints[2]-Vec3{1,0.1f,0}).length()<0.002f);
        NX_EXPECT(!space.actorPoseIKGround(entity,"foot",{1,5,0},{0,1,2},0.5f,0.5f,0.1f,0.5f,65535));
        NX_EXPECT(space.editorBonePositions(entity,joints)==3&&(joints[2]-Vec3{2,1,0}).length()<0.002f);
        NX_EXPECT(space.actorPoseIKTarget(entity,"foot",{1,-1,0},{0,0,2}));
        NX_EXPECT(space.editorBonePositions(entity,joints)==3&&(joints[2]-Vec3{1,0,0}).length()<0.002f);
        auto* step=findPoseIKStep(look->poseGraph->graph,"foot");
        NX_EXPECT(step!=nullptr);
        // The previous IK result is at x=1, but automatic sampling must
        // probe the uncorrected incoming tip at x=2 on every call.
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535));
        NX_EXPECT(step&&step->ikWorld&&!step->ikSuspended&&(step->ikTarget-Vec3{2,0.1f,0}).length()<0.002f);
        NX_EXPECT(step&&(step->ikPole-Vec3{0,2,0}).length()<0.002f);
        NX_EXPECT(step&&step->ikGroundNormalValid&&(step->ikGroundNormal-Vec3{0,1,0}).length()<0.002f);
        NX_EXPECT(space.actorPoseIKAlignment(entity,"foot",{0,1,0},1,90));
        NX_EXPECT(!space.actorPoseIKAlignment(entity,"foot",{},1,90));
        NX_EXPECT(step&&step->ikAlignWeight==1&&step->ikAlignMax==90);
        PoseGraphScratch alignScratch;const Mat4 actorWorld=compose({0,1,0},Quat{},{1,1,1});
        const auto* aligned=evaluatePoseGraphLocals(look->poseGraph->graph,0,alignScratch,nullptr,-1,nullptr,nullptr,&actorWorld);
        NX_EXPECT(aligned!=nullptr);
        if(aligned)
        {
            Mat4 component[kModelBones];model.place(aligned,component);
            NX_EXPECT((component[2].transformDirection({0,1,0}).normalized()-Vec3{0,1,0}).length()<0.002f);
        }
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535));
        NX_EXPECT(step&&(step->ikTarget-Vec3{2,0.1f,0}).length()<0.002f);
        NX_EXPECT(!space.actorPoseIKAutoGround(entity,"foot",false,0.5f,2,0.1f,0.5f,65535));
        NX_EXPECT(step&&step->ikSuspended&&space.editorBonePositions(entity,joints)==3&&(joints[2]-Vec3{2,1,0}).length()<0.002f);
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535));
        NX_EXPECT(step&&!step->ikSuspended);
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,0.5f,0.05f,0.1f));
        NX_EXPECT(step&&step->ikGroundLocked&&fabsf(step->ikGroundBlend-0.5f)<0.001f);
        // Shift the incoming reference while retaining the same actor/graph.
        model.bones[0].place.x=0.25f;
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,0.5f,0.05f,0.1f));
        NX_EXPECT(step&&step->ikGroundLocked&&step->ikGroundBlend==1&&fabsf(step->ikTarget.x-2)<0.002f);
        model.bones[0].place.x=0.75f;
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,0.5f,0.05f,0.1f));
        NX_EXPECT(step&&fabsf(step->ikTarget.x-2.75f)<0.002f&&fabsf(step->ikGroundBlend-0.5f)<0.001f);
        NX_EXPECT(!space.actorPoseIKAutoGround(entity,"foot",false,0.5f,2,0.1f,0.5f,65535,true,0.5f,0.025f,0.1f));
        NX_EXPECT(step&&!step->ikGroundLocked&&!step->ikSuspended&&fabsf(step->ikGroundBlend-0.25f)<0.001f);
        NX_EXPECT(!space.actorPoseIKAutoGround(entity,"foot",false,0.5f,2,0.1f,0.5f,65535,true,0.5f,0.025f,0.1f));
        NX_EXPECT(step&&step->ikSuspended);
        NX_EXPECT(space.actorPoseIKTarget(entity,"foot",{1,-1,0},{0,0,2}));
        NX_EXPECT(step&&!step->ikGroundMode&&!step->ikSuspended&&step->ikGroundBlend==1&&!step->ikGroundNormalValid);
        model.bones[0].place.x=0;
        NX_EXPECT(space.actorPoseIKGroundSmoothing(entity,"foot",0.1f,0.1f,0.2f));
        NX_EXPECT(!space.actorPoseIKGroundSmoothing(entity,"foot",-1,0.1f,0.2f));
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f));
        space.setGround(-0.1f);
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f));
        NX_EXPECT(step&&fabsf(step->ikTarget.y-0.1f*std::exp(-1.f))<0.002f);
        space.setGround(0);
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f));
        NX_EXPECT(step&&fabsf(step->ikTarget.y-0.1f)<0.002f);
        // Automatic contact is based on the uncorrected animated tip,
        // with different acquisition and release clearances.
        NX_EXPECT(space.actorPoseIKTarget(entity,"foot",{1,-1,0},{0,0,2}));
        model.bones[0].place.y=-0.85f;
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f,true,0.08f,0.18f));
        NX_EXPECT(step&&step->ikGroundLocked&&step->ikGroundBlend==1);
        model.bones[0].place.y=-0.75f;
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f,true,0.08f,0.18f));
        NX_EXPECT(step&&step->ikGroundLocked);
        model.bones[0].place.y=-0.5f;
        NX_EXPECT(!space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.05f,0.1f,true,0.08f,0.18f));
        NX_EXPECT(step&&!step->ikGroundLocked&&fabsf(step->ikGroundBlend-0.5f)<0.002f);
        model.bones[0].place.y=-0.75f;
        NX_EXPECT(!space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.05f,0.1f,true,0.08f,0.18f));
        NX_EXPECT(step&&step->ikSuspended);
        model.bones[0].place.y=-0.85f;
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f,true,0.08f,0.18f));
        NX_EXPECT(!space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f,true,0.2f,0.1f));
        NX_EXPECT(step&&step->ikGroundLocked);
        NX_EXPECT(!space.actorPoseIKAutoGround(entity,"foot",false,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f,true,0.08f,0.18f));
        NX_EXPECT(step&&step->ikSuspended);
        model.bones[0].place.y=0;
        // A narrow supporting box moves and rotates under the locked foot.
        const u32 platform=world.spawn({});
        space.spatial(platform)->place={1.75f,0.25f,0};
        auto* platformCollider=space.collider(platform);
        platformCollider->shape=Shape3::Box;platformCollider->half={0.75f,0.25f,0.75f};platformCollider->wall=true;
        space.transform(platform&0xFFFF);
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f));
        NX_EXPECT(step&&step->ikGroundEntity==platform&&step->ikGroundAnchorValid&&fabsf(step->ikTarget.y-0.6f)<0.002f);
        space.getSpatial(platform)->place.x+=0.25f;
        space.transform(platform&0xFFFF);
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f));
        NX_EXPECT(step&&step->ikGroundEntity==platform&&fabsf(step->ikTarget.x-2.25f)<0.002f);
        space.getSpatial(platform)->turn=Quat::fromAngles({0,90,0});
        space.transform(platform&0xFFFF);
        const Vec3 predicted=space.getSpatial(platform)->world.transformPoint({0.25f,0.25f,0});
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.1f,0.1f));
        NX_EXPECT(step&&step->ikGroundEntity==platform&&fabsf(step->ikTarget.x-predicted.x)<0.002f&&fabsf(step->ikTarget.z-predicted.z)<0.002f);
        space.getSpatial(platform)->place.x=20;
        space.transform(platform&0xFFFF);
        NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535,true,1,0.05f,0.1f));
        NX_EXPECT(step&&step->ikGroundEntity==0&&!step->ikGroundAnchorValid&&fabsf(step->ikTarget.x-2)<0.002f&&fabsf(step->ikGroundBlend-0.5f)<0.002f);
        space.clearPoseGraph(entity);
        ModelBone pelvis=upper;snprintf(pelvis.name,sizeof(pelvis.name),"Pelvis");
        model.bones.push(pelvis);model.bones[0].parent=3;
        if(space.setPoseGraph(entity,graph,error))
        {
            NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535));
            NX_EXPECT(!space.actorPosePelvis(entity,"Upper",1,0.1f,0));
            NX_EXPECT(space.actorPosePelvis(entity,"Pelvis",0.5f,0.1f,0));
            NX_EXPECT(space.editorBonePositions(entity,joints)==4&&fabsf(joints[3].y-0.5f)<0.002f);
            NX_EXPECT(fabsf(space.worldPlace(entity).y-1)<0.002f);
            NX_EXPECT(space.actorPoseIKAutoGround(entity,"foot",true,0.5f,2,0.1f,0.5f,65535));
            const auto* sampled=findPoseIKStep(look->poseGraph->graph,"foot");
            NX_EXPECT(sampled&&fabsf(sampled->ikGroundDrop-0.9f)<0.002f);
            NX_EXPECT(!space.actorPoseIKAutoGround(entity,"foot",false,0.5f,2,0.1f,0.5f,65535));
            NX_EXPECT(space.actorPosePelvis(entity,"Pelvis",0.5f,0.1f,0.1f));
            NX_EXPECT(look->poseGraph->graph.pelvisDrop>0&&look->poseGraph->graph.pelvisDrop<0.5f);
            NX_EXPECT(space.actorPosePelvis(entity,"Pelvis",0.5f,0.1f,0));
            NX_EXPECT(space.editorBonePositions(entity,joints)==4&&fabsf(joints[3].y-1)<0.002f);
        }
        else NX_EXPECT(false);
    }
    else NX_EXPECT(false);
    space.clearPoseGraph(entity);look->model=original;look->animation=-1;
}
NX_TEST(nativeStudioSkeletonProjectionAndPose)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    ModelData model;ModelBone root{},child{};
    root.parent=-1;root.turn={0,0,0,1};root.size={1,1,1};root.place={1,0,0};
    child.parent=0;child.turn={0,0,0,1};child.size={1,1,1};child.place={0,2,0};
    snprintf(root.name,sizeof(root.name),"Root");snprintf(child.name,sizeof(child.name),"Spine");
    root.inverseBind=compose({-1,0,0},root.turn,root.size);
    child.inverseBind=compose({-1,-2,0},child.turn,child.size);
    model.bones.push(root);model.bones.push(child);
    ModelAnimation clip{};clip.length=2;clip.count=1;clip.root=-1;
    ModelChannel channel{};channel.bone=1;channel.path=ModelPath::Place;channel.count=2;
    channel.times=static_cast<float*>(memAlloc(2*sizeof(float),MemTag::General));
    channel.values=static_cast<float*>(memAlloc(6*sizeof(float),MemTag::General));
    NX_EXPECT(channel.times&&channel.values);
    if(!channel.times||!channel.values){memFree(channel.times);memFree(channel.values);return;}
    channel.times[0]=0;channel.times[1]=2;
    const float values[]={0,2,0,0,6,0};memcpy(channel.values,values,sizeof(values));
    model.channels.push(channel);snprintf(clip.name,sizeof(clip.name),"Move");model.animations.push(clip);
    ModelAnimation rest{};snprintf(rest.name,sizeof(rest.name),"Rest");rest.length=1;rest.root=-1;model.animations.push(rest);
    ModelAnimation third=rest;snprintf(third.name,sizeof(third.name),"Third");third.length=4;model.animations.push(third);
    // The typed pose plan runs the same ModelData sampling/mixing as the existing
    // animation system, but does not touch a World or actor's playback clock.
    PoseGraphDraft pose;pose.count=5;
    pose.nodes[0]={PoseGraphKind::Clip,-1,-1,"Move"};
    pose.nodes[1]={PoseGraphKind::Rest};
    pose.nodes[2]={PoseGraphKind::Blend,0,1,"",0.5f};
    pose.nodes[3]={PoseGraphKind::LocalToComponent,2};
    pose.nodes[4]={PoseGraphKind::Output,3};
    BoundPoseGraph bound;std::string poseError;PoseGraphScratch scratch;Mat4 component[kModelBones];
    NX_EXPECT(bindPoseGraph(pose,model,bound,poseError)&&evaluatePoseGraph(bound,0.5f,scratch,component));
    if(bound.model)
    {
        const auto rootJoint=component[0].transformPoint({0,0,0}),childJoint=component[1].transformPoint({0,0,0});
        NX_EXPECT(fabsf(rootJoint.x-1)<0.001f&&fabsf(childJoint.y-3)<0.001f);
        NX_EXPECT(bound.duration==1);
        PoseGraphPlayback first,second;second.loop=false;
        NX_EXPECT(advancePoseGraph(bound,first,0.25f)&&first.phase==0.25f&&second.phase==0);
        NX_EXPECT(advancePoseGraph(bound,first,2)&&first.phase==0.25f);
        NX_EXPECT(advancePoseGraph(bound,second,2)&&second.phase==1&&!second.playing);
        NX_EXPECT(advancePoseGraph(bound,second,1)&&second.phase==1);
        NX_EXPECT(!seekPoseGraph(first,NAN)&&first.phase==0.25f);
        NX_EXPECT(!advancePoseGraph(bound,first,-1)&&first.phase==0.25f);
        first.playing=false;
        NX_EXPECT(advancePoseGraph(bound,first,1)&&first.phase==0.25f);
        NX_EXPECT(seekPoseGraph(first,0.5f)&&first.phase==0.5f);
        Mat4 skin[kModelBones];
        NX_EXPECT(evaluatePoseGraphSkin(bound,first.phase,scratch,skin));
        const auto skinRoot=skin[0].transformPoint({0,0,0}),skinChild=skin[1].transformPoint({0,0,0});
        NX_EXPECT(fabsf(skinRoot.x)<0.001f&&fabsf(skinChild.y-1)<0.001f);
        auto single=pose;single.count=3;
        single.nodes[1]={PoseGraphKind::LocalToComponent,0};
        single.nodes[2]={PoseGraphKind::Output,1};
        BoundPoseGraph singleBound;
        NX_EXPECT(bindPoseGraph(single,model,singleBound,poseError)&&singleBound.duration==2);
        if(singleBound.model)
        {
            Mat4 stock[kModelBones];model.pose(0,1,stock);
            NX_EXPECT(evaluatePoseGraphSkin(singleBound,0.5f,scratch,skin));
            NX_EXPECT(fabsf(skin[1].transformPoint({0,0,0}).y-stock[1].transformPoint({0,0,0}).y)<0.001f);
        }
        auto restOnly=single;restOnly.nodes[0]={PoseGraphKind::Rest};
        BoundPoseGraph staticBound;
        NX_EXPECT(bindPoseGraph(restOnly,model,staticBound,poseError)&&staticBound.duration==0);
        NX_EXPECT(advancePoseGraph(staticBound,first,1)&&first.phase==0.5f);
        NX_EXPECT(!evaluatePoseGraph(bound,NAN,scratch,component));
        auto bad=pose;bad.nodes[0].clip="missing";
        NX_EXPECT(!bindPoseGraph(bad,model,bound,poseError)&&bound.model==&model);
        NX_EXPECT(evaluatePoseGraph(bound,1,scratch,component)&&fabsf(component[1].transformPoint({0,0,0}).y-4)<0.001f);
        auto layered=pose;layered.nodes[2].kind=PoseGraphKind::LayeredBlend;layered.nodes[2].maskRoot="Spine";layered.nodes[2].weight=1;
        BoundPoseGraph layerBound;
        NX_EXPECT(bindPoseGraph(layered,model,layerBound,poseError)&&layerBound.duration==2);
        NX_EXPECT(!layerBound.steps[2].mask[0]&&layerBound.steps[2].mask[1]);
        NX_EXPECT(evaluatePoseGraph(layerBound,0.5f,scratch,component)&&fabsf(component[1].transformPoint({0,0,0}).y-2)<0.001f&&fabsf(component[0].transformPoint({0,0,0}).x-1)<0.001f);
        layered.nodes[2].maskRoot="Root";
        NX_EXPECT(bindPoseGraph(layered,model,layerBound,poseError)&&layerBound.steps[2].mask[0]&&layerBound.steps[2].mask[1]);
        layered.nodes[2].maskRoot="Missing";
        NX_EXPECT(!bindPoseGraph(layered,model,layerBound,poseError)&&layerBound.steps[2].mask[1]);
        layered.nodes[2].maskRoot="Spine";layered.nodes[2].weight=0;
        NX_EXPECT(bindPoseGraph(layered,model,layerBound,poseError)&&evaluatePoseGraph(layerBound,0.5f,scratch,component)&&fabsf(component[1].transformPoint({0,0,0}).y-4)<0.001f);
    }
    // Additive deltas preserve the base with a rest overlay, and can amplify a
    // shared clip without allocating an extra local pose.
    {
        auto add=pose;add.nodes[2].kind=PoseGraphKind::AdditiveBlend;
        BoundPoseGraph additive;
        NX_EXPECT(bindPoseGraph(add,model,additive,poseError)&&additive.duration==2);
        const auto* local=evaluatePoseGraphLocals(additive,0.5f,scratch);
        NX_EXPECT(local&&fabsf(local[1].place.y-4)<0.001f);
        add.nodes[2].a=1;add.nodes[2].b=0;add.nodes[2].weight=0.5f;
        NX_EXPECT(bindPoseGraph(add,model,additive,poseError));
        local=evaluatePoseGraphLocals(additive,0.5f,scratch);
        NX_EXPECT(local&&fabsf(local[1].place.y-3)<0.001f);
        add.nodes[2].weightParameter=0;
        NX_EXPECT(bindPoseGraph(add,model,additive,poseError));
        float weights[kPoseParameters]={1};
        local=evaluatePoseGraphLocals(additive,0.5f,scratch,weights);
        NX_EXPECT(local&&fabsf(local[1].place.y-4)<0.001f);
        weights[0]=0;local=evaluatePoseGraphLocals(additive,0.5f,scratch,weights);
        NX_EXPECT(local&&fabsf(local[1].place.y-2)<0.001f);
        auto shared=pose;shared.count=4;shared.nodes[1]={PoseGraphKind::AdditiveBlend,0,0,"",0.5f};
        shared.nodes[2]={PoseGraphKind::LocalToComponent,1};shared.nodes[3]={PoseGraphKind::Output,2};
        NX_EXPECT(bindPoseGraph(shared,model,additive,poseError));
        local=evaluatePoseGraphLocals(additive,0.5f,scratch);
        NX_EXPECT(local&&fabsf(local[1].place.y-5)<0.001f);
        BonePose base[kModelBones],overlay[kModelBones];model.sample(-1,0,base);model.sample(-1,0,overlay);
        overlay[1].turn=Quat::axisAngle({0,0,1},1.f);overlay[1].size={3,1,1};
        applyRestAdditivePose(model,base,overlay,0.5f);
        NX_EXPECT(fabsf(base[1].size.x-2)<0.001f&&fabsf(base[1].turn.rotate({1,0,0}).y-std::sin(0.5f))<0.001f);
    }
    // Full typed poses inside states; independent clocks and crossfade using
    // the native local-pose mixer and the same four-slot scratch.
    {
        PoseStateMachine machine;machine.stateCount=2;machine.transitionCount=2;machine.entry="move";
        machine.states[0]={"move",defaultPoseAsset(),true};
        machine.states[0].pose.nodes[0].kind=PoseGraphKind::Clip;machine.states[0].pose.nodes[0].clip="Move";
        machine.states[1]={"idle",defaultPoseAsset(),true};
        machine.transitions[0]={"move","idle",PoseTransitionRule::Below,0,0.5f,0.5f};
        machine.transitions[1]={"idle","move",PoseTransitionRule::Requested,0,0,0};
        BoundPoseStateMachine boundMachine;
        NX_EXPECT(bindPoseStateMachine(machine,model,boundMachine,poseError));
        PoseStatePlayback a,b;
        NX_EXPECT(resetPoseStateMachine(boundMachine,a)&&resetPoseStateMachine(boundMachine,b));
        NX_EXPECT(setPoseStateParameter(a,0,1)&&advancePoseStateMachine(boundMachine,a,1)&&a.current.phase==0.5f&&b.current.phase==0);
        NX_EXPECT(setPoseStateParameter(a,0,0)&&advancePoseStateMachine(boundMachine,a,0.25f)&&a.state==1&&a.outgoing==0);
        BonePose local[kModelBones];
        NX_EXPECT(evaluatePoseStateLocals(boundMachine,a,scratch,local)&&fabsf(local[1].place.y-3.25f)<0.001f);
        NX_EXPECT(requestPoseState(boundMachine,a,0)&&advancePoseStateMachine(boundMachine,a,0.25f)&&a.state==1&&a.outgoing==-1);
        NX_EXPECT(evaluatePoseStateLocals(boundMachine,a,scratch,local)&&fabsf(local[1].place.y-2)<0.001f);
        NX_EXPECT(advancePoseStateMachine(boundMachine,a,0.25f)&&a.state==0&&a.outgoing==-1&&a.requested==-1&&a.current.phase==0.125f);
        a.paused=true;NX_EXPECT(advancePoseStateMachine(boundMachine,a,1)&&a.current.phase==0.125f);
        NX_EXPECT(!setPoseStateParameter(a,0,NAN)&&!requestPoseState(boundMachine,a,4)&&!advancePoseStateMachine(boundMachine,a,-1));
        auto invalid=machine;invalid.states[0].pose.nodes[0].clip="Missing";
        NX_EXPECT(!bindPoseStateMachine(invalid,model,boundMachine,poseError)&&boundMachine.model==&model);
        NX_EXPECT(b.state==0&&b.outgoing==-1&&b.current.phase==0);
    }
    {
        auto machine=defaultPoseStateMachine();
        auto& graph=machine.states[0].pose;
        graph.nodes[0].kind=PoseGraphKind::Clip;graph.nodes[0].clip="Move";
        int overlay=-1,layer=-1;
        NX_EXPECT(addPoseDraftNode(graph,PoseGraphKind::Rest,0,0,overlay)&&addPoseDraftNode(graph,PoseGraphKind::LayeredBlend,0,0,layer));
        NX_EXPECT(connectPoseDraft(graph,0,static_cast<unsigned>(layer),false)&&connectPoseDraft(graph,static_cast<unsigned>(overlay),static_cast<unsigned>(layer),true)&&connectPoseDraft(graph,static_cast<unsigned>(layer),1,false));
        auto& node=graph.nodes[static_cast<unsigned>(layer)];node.maskRoot="Spine";node.weightParameter=1;node.weight=0.25f;
        BoundPoseStateMachine dynamicMachine;NX_EXPECT(bindPoseStateMachine(machine,model,dynamicMachine,poseError));
        PoseStatePlayback one,two;NX_EXPECT(resetPoseStateMachine(dynamicMachine,one)&&resetPoseStateMachine(dynamicMachine,two));
        one.current.phase=two.current.phase=0.5f;
        BonePose locals[kModelBones];
        NX_EXPECT(evaluatePoseStateLocals(dynamicMachine,one,scratch,locals)&&fabsf(locals[1].place.y-4)<0.001f);
        NX_EXPECT(setPoseStateParameter(one,1,0.5f)&&evaluatePoseStateLocals(dynamicMachine,one,scratch,locals)&&fabsf(locals[1].place.y-3)<0.001f);
        NX_EXPECT(evaluatePoseStateLocals(dynamicMachine,two,scratch,locals)&&fabsf(locals[1].place.y-4)<0.001f);
        NX_EXPECT(setPoseStateParameter(one,1,2)&&evaluatePoseStateLocals(dynamicMachine,one,scratch,locals)&&fabsf(locals[1].place.y-2)<0.001f);
        NX_EXPECT(setPoseStateParameter(one,1,-2)&&evaluatePoseStateLocals(dynamicMachine,one,scratch,locals)&&fabsf(locals[1].place.y-4)<0.001f);
        const auto* fallback=evaluatePoseGraphLocals(dynamicMachine.poses[0],0.5f,scratch);
        NX_EXPECT(fallback&&fabsf(fallback[1].place.y-3.5f)<0.001f);
        NX_EXPECT(one.current.phase==0.5f&&two.current.phase==0.5f);
    }
    {
        // The authored graph cycle is two seconds, while its overlay clip
        // runs on its own native time and survives graph phase wrapping.
        auto timed=pose;timed.nodes[0].timing=PoseClipTiming::Loop;
        timed.nodes[2].weight=0.5f; // one-second graph cycle
        BoundPoseGraph timedBound;NX_EXPECT(bindPoseGraph(timed,model,timedBound,poseError)&&timedBound.duration==1);
        PoseGraphPlayback clock,other;
        NX_EXPECT(advancePoseGraph(timedBound,clock,1.5f)&&clock.phase==0.5f&&clock.elapsed==1.5&&other.elapsed<0);
        const auto* local=evaluatePoseGraphLocals(timedBound,clock.phase,scratch,nullptr,clock.elapsed);
        NX_EXPECT(local&&fabsf(local[1].place.y-3.5f)<0.001f);
        NX_EXPECT(advancePoseGraph(timedBound,clock,1)&&clock.phase==0.5f&&clock.elapsed==2.5);
        local=evaluatePoseGraphLocals(timedBound,clock.phase,scratch,nullptr,clock.elapsed);
        NX_EXPECT(local&&fabsf(local[1].place.y-2.5f)<0.001f);
        timed.nodes[0].timing=PoseClipTiming::Once;
        NX_EXPECT(bindPoseGraph(timed,model,timedBound,poseError));
        local=evaluatePoseGraphLocals(timedBound,clock.phase,scratch,nullptr,clock.elapsed);
        NX_EXPECT(local&&fabsf(local[1].place.y-4)<0.001f);
        NX_EXPECT(seekPoseGraph(clock,0.5f)&&clock.elapsed<0);
        local=evaluatePoseGraphLocals(timedBound,clock.phase,scratch,nullptr,clock.elapsed);
        NX_EXPECT(local&&fabsf(local[1].place.y-2.5f)<0.001f);
        clock.playing=false;NX_EXPECT(advancePoseGraph(timedBound,clock,1)&&clock.elapsed<0);
        timed.nodes[0].nodeId="reload";timed.nodes[0].clipRate=2;
        NX_EXPECT(bindPoseGraph(timed,model,timedBound,poseError));
        clock.playing=true;
        NX_EXPECT(advancePoseGraph(timedBound,clock,1)&&clock.phase==0.5f);
        NX_EXPECT(restartPoseClip(timedBound,clock,"reload")&&!restartPoseClip(timedBound,clock,"missing"));
        local=evaluatePoseGraphLocals(timedBound,clock.phase,scratch,nullptr,clock.elapsed,clock.clipOrigins);
        NX_EXPECT(local&&fabsf(local[1].place.y-2)<0.001f);
        NX_EXPECT(advancePoseGraph(timedBound,clock,0.25f)&&clock.phase==0.75f);
        local=evaluatePoseGraphLocals(timedBound,clock.phase,scratch,nullptr,clock.elapsed,clock.clipOrigins);
        NX_EXPECT(local&&fabsf(local[1].place.y-2.5f)<0.001f);
        NX_EXPECT(other.clipOrigins[0]==0&&clock.clipOrigins[0]>0);
        NX_EXPECT(seekPoseGraph(clock,0.5f)&&clock.clipOrigins[0]==0);
    }
    auto previewAsset=defaultPoseAsset();
    previewAsset.nodes[0].kind=PoseGraphKind::Clip;previewAsset.nodes[0].clip="Move";
    StudioPosePreview preview;
    NX_EXPECT(studioEvaluatePosePreview(previewAsset,model,0.5f,preview,poseError)&&preview.count==2&&preview.duration==2);
    NX_EXPECT(fabsf(preview.joints[1].y+3.85f)<0.001f&&preview.parents[1]==0);
    previewAsset.nodes[0].clip="missing";
    NX_EXPECT(!studioEvaluatePosePreview(previewAsset,model,0.5f,preview,poseError)&&preview.count==2);
    Asset asset;asset.model=&model;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    if(!doc.createVisualAsset("actor",id,error)||!doc.visualActorSource(id,source,error)){NX_EXPECT(false);return;}
    JsonTree tree;if(!tree.parse(source.data(),source.size())){NX_EXPECT(false);return;}
    World world(r.assets,r.host,"blueprint",64,0);auto& space=world.space();space.init(&r.solids);
    const auto entity=space.makeActor(tree.root(),"showcase/main",{3,4,5});
    auto* look=entity?space.getAppearance(entity):nullptr;NX_EXPECT(look!=nullptr);if(!look)return;
    // Borrow the fixture only for pose inspection; restore the owned model before destruction.
    auto* original=look->model;look->model=&asset;look->animation=0;look->change=0;
    Vec3 positions[kModelBones];
    NX_EXPECT(studioSeekAnimation(look,1)&&space.editorBonePositions(entity,positions)==2);
    NX_EXPECT(fabsf(positions[0].x-4)<0.001f&&fabsf(positions[0].y-4)<0.001f&&fabsf(positions[1].y-8)<0.001f);
    NX_EXPECT(studioSeekAnimation(look,2)&&space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-10)<0.001f);
    {
        BonePose overridePose[kModelBones];model.sample(-1,0,overridePose);
        overridePose[0].place={0,0,0};overridePose[1].place={0,3,0};
        Space::EditorPoseScope invalid(space,entity,&model,overridePose,1);
        NX_EXPECT(!invalid);
        Space::EditorPoseScope scoped(space,entity,&model,overridePose,2);
        NX_EXPECT(scoped&&space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-7)<0.001f);
        Space::EditorPoseScope nested(space,entity,&model,overridePose,2);
        NX_EXPECT(!nested&&look->time==2&&look->animation==0);
    }
    NX_EXPECT(!look->bentReady&&space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-10)<0.001f);
    NX_EXPECT(!studioSelectBlend(space,entity,0,0,0,0.5f));
    NX_EXPECT(studioSelectBlend(space,entity,0,1,0.5f,0.5f));
    NX_EXPECT(fabsf(studioBlendDuration(look)-1.5f)<0.001f);
    NX_EXPECT(space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-7)<0.001f);
    NX_EXPECT(studioSeekBlend(look,0.5f,1)&&space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-6)<0.001f);
    NX_EXPECT(studioSeekBlend(look,0.95f,1)&&studioAdvanceBlend(look,0.1f,true)&&fabsf(look->time-0.05f)<0.001f);
    NX_EXPECT(!studioSeekBlend(look,NAN,0.5f));
    NX_EXPECT(!studioSelectBlend(space,entity,0,1,0.5f,0.5f,0));
    NX_EXPECT(studioSelectBlend(space,entity,0,2,0.5f,0.25f,1));
    NX_EXPECT(fabsf(studioBlendDuration(look)-1.5f)<0.001f&&space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-7)<0.001f);
    NX_EXPECT(studioSeekBlend(look,0.5f,0.5f)&&fabsf(studioBlendDuration(look)-1)<0.001f&&space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-6)<0.001f);
    NX_EXPECT(studioSeekBlend(look,0.5f,0.75f)&&fabsf(studioBlendDuration(look)-2.5f)<0.001f);
    // The line editor must never reinterpret a native planar blend as a line.
    look->moves->blends.plane=true;
    StudioBlendDraft planarDraft;
    const float planarPhase=look->time,planarWeight=look->moves->blends.by;
    NX_EXPECT(!planarDraft.read(look)&&studioBlendDuration(look)==0&&!studioSeekBlend(look,0.1f,0.2f));
    NX_EXPECT(look->time==planarPhase&&look->moves->blends.by==planarWeight&&look->moves->blends.plane);
    look->moves->blends.plane=false;
    StudioBlendDraft draft;NX_EXPECT(draft.read(look)&&draft.count==3);
    NX_EXPECT(!draft.remove(0)&&!draft.remove(2)&&!draft.move(2,0.2f));
    NX_EXPECT(draft.move(1,0.25f)&&draft.apply(space,entity,0.5f,0.25f));
    NX_EXPECT(fabsf(studioBlendDuration(look)-1)<0.001f&&space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-6)<0.001f);
    u32 selected=0;NX_EXPECT(!draft.add(&model,selected)); // all three clips are used
    NX_EXPECT(draft.remove(1)&&draft.add(&model,selected)&&selected==1&&draft.points[1]==0.5f);
    NX_EXPECT(draft.apply(space,entity,0.5f,0.5f));
    StudioPlanarBlendDraft plane;
    NX_EXPECT(plane.fromLine(draft,&model)&&plane.count==3);
    NX_EXPECT(plane.apply(space,entity,0.5f,0,0));
    NX_EXPECT(fabsf(studioPlanarBlendDuration(space,entity)-2)<0.001f);
    NX_EXPECT(space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-8)<0.001f);
    NX_EXPECT(studioSeekPlanarBlend(look,0.5f,0.5f,1)&&fabsf(studioPlanarBlendDuration(space,entity)-1)<0.001f);
    NX_EXPECT(space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-6)<0.001f);
    StudioPlanarBlendDraft loadedPlane;NX_EXPECT(loadedPlane.read(look)&&loadedPlane.count==3);
    NX_EXPECT(!loadedPlane.move(&model,1,0,0)&&loadedPlane.x[1]==0.5f&&loadedPlane.y[1]==1);
    NX_EXPECT(loadedPlane.move(&model,1,0.25f,0.75f)&&loadedPlane.apply(space,entity,0.95f,0.25f,0.75f));
    NX_EXPECT(studioAdvancePlanarBlend(space,entity,0.1f,true)&&fabsf(look->time-0.05f)<0.001f);
    NX_EXPECT(!studioSeekPlanarBlend(look,0.5f,NAN,0)&&fabsf(look->time-0.05f)<0.001f);
    u32 planarSelected=1;
    NX_EXPECT(!loadedPlane.add(&model,planarSelected)&&planarSelected==1);
    NX_EXPECT(!loadedPlane.remove(&model,1)&&!loadedPlane.cycle(&model,1)&&loadedPlane.count==3);
    ModelAnimation fourth=rest;snprintf(fourth.name,sizeof(fourth.name),"Fourth");fourth.length=3;model.animations.push(fourth);
    {
        auto lineCopy=draft;auto planeCopy=loadedPlane;
        const auto lineOriginal=lineCopy.clips[1],planeOriginal=planeCopy.clips[1];
        const float linePoint=lineCopy.points[1],planeX=planeCopy.x[1],planeY=planeCopy.y[1];
        NX_EXPECT(!lineCopy.replaceClip(&model,1,lineCopy.clips[0])&&lineCopy.clips[1]==lineOriginal);
        NX_EXPECT(!planeCopy.replaceClip(&model,1,256)&&planeCopy.clips[1]==planeOriginal);
        NX_EXPECT(lineCopy.replaceClip(&model,1,3)&&lineCopy.clips[1]==3&&lineCopy.points[1]==linePoint);
        NX_EXPECT(planeCopy.replaceClip(&model,1,3)&&planeCopy.clips[1]==3&&planeCopy.x[1]==planeX&&planeCopy.y[1]==planeY);
    }
    NX_EXPECT(loadedPlane.add(&model,planarSelected)&&planarSelected==3&&loadedPlane.count==4&&loadedPlane.clips[3]==3);
    NX_EXPECT(loadedPlane.apply(space,entity,0.5f,loadedPlane.x[3],loadedPlane.y[3]));
    NX_EXPECT(fabsf(studioPlanarBlendDuration(space,entity)-3)<0.001f);
    NX_EXPECT(!loadedPlane.add(&model,planarSelected)&&!loadedPlane.cycle(&model,0));
    NX_EXPECT(loadedPlane.remove(&model,1)&&loadedPlane.count==3&&loadedPlane.clips[2]==3);
    NX_EXPECT(loadedPlane.cycle(&model,2)&&loadedPlane.clips[2]==1&&loadedPlane.valid(&model));
    NX_EXPECT(loadedPlane.apply(space,entity,0.5f,loadedPlane.x[2],loadedPlane.y[2]));
    NX_EXPECT(fabsf(studioPlanarBlendDuration(space,entity)-1)<0.001f);
    NX_EXPECT(studioSelectAnimation(space,entity,0)&&studioAnimationClip(look)&&studioBlendDuration(look)==0);
    // Bind a saved graph draft to an actual native actor. The ordinary renderer,
    // editor bounds and skeleton all consume Space::posed, not a separate preview.
    NX_EXPECT(space.setPoseGraph(entity,pose,poseError));
    NX_EXPECT(space.seekActorPoseGraph(entity,0.5f)&&space.editorBonePositions(entity,positions)==2);
    NX_EXPECT(fabsf(positions[1].y-7)<0.001f);
    gpu::MeshVertex vertex{};vertex.y=2;model.mesh.vertices.push(vertex);
    ModelWeight weight{};weight.bones[0]=1;weight.weights[0]=255;model.weights.push(weight);
    Vec3 low,high;
    NX_EXPECT(space.editorMeshBounds(entity,low,high)&&fabsf(low.y-7)<0.001f&&fabsf(high.y-7)<0.001f);
    {
        BonePose overridePose[kModelBones];model.sample(-1,0,overridePose);
        overridePose[0].place={0,0,0};overridePose[1].place={0,5,0};
        Space::EditorPoseScope scoped(space,entity,&model,overridePose,2);
        NX_EXPECT(scoped&&space.editorMeshBounds(entity,low,high)&&fabsf(low.y-9)<0.001f);
        NX_EXPECT(look->poseGraph&&fabsf(look->poseGraph->playback.phase-0.5f)<0.001f);
    }
    NX_EXPECT(space.editorMeshBounds(entity,low,high)&&fabsf(low.y-7)<0.001f);
    auto invalid=pose;invalid.nodes[0].clip="absent";
    NX_EXPECT(!space.setPoseGraph(entity,invalid,poseError));
    NX_EXPECT(!space.seekActorPoseGraph(entity,NAN)&&!space.actorPoseTransport(entity,true,true,-1));
    NX_EXPECT(space.actorPoseTransport(entity,false,false,1));
    space.update(0.25f);
    NX_EXPECT(space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-7)<0.001f&&!space.played(entity));
    NX_EXPECT(space.actorPoseTransport(entity,true,false,2));
    space.update(0.25f);
    NX_EXPECT(space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-8)<0.001f&&space.played(entity));
    NX_EXPECT(!space.play(entity,"absent",true,0)&&look->poseGraph);
    NX_EXPECT(space.play(entity,"Move",true,0)&&!look->poseGraph);
    NX_EXPECT(space.setPoseGraph(entity,pose,poseError));
    NX_EXPECT(studioSelectBlend(space,entity,0,1,0.5f,0.5f)&&!look->poseGraph);
    NX_EXPECT(space.setPoseGraph(entity,pose,poseError));
    space.clearPoseGraph(entity);
    NX_EXPECT(!look->poseGraph&&!space.seekActorPoseGraph(entity,0));
    // A model asset can arrive after actor JSON construction. Pending drafts
    // are owned until binding, then released, without restarting every frame.
    asset.model=nullptr;
    NX_EXPECT(space.queuePoseGraph(entity,pose,poseError)&&look->pendingPoseGraph&&!look->poseGraph);
    space.update(0.1f);
    NX_EXPECT(look->pendingPoseGraph&&!look->poseGraph);
    asset.model=&model;
    space.update(0.25f);
    NX_EXPECT(!look->pendingPoseGraph&&look->poseGraph&&space.editorBonePositions(entity,positions)==2);
    NX_EXPECT(fabsf(positions[1].y-6.5f)<0.001f);
    NX_EXPECT(studioSeekPoseGraph(look,0.5f)&&space.editorBonePositions(entity,positions)==2);
    NX_EXPECT(fabsf(positions[1].y-7)<0.001f);
    const auto actorPlace=space.worldPlace(entity);
    NX_EXPECT(studioAdvancePoseGraph(look,1,true)&&fabsf(look->poseGraph->playback.phase-0.6f)<0.001f);
    NX_EXPECT(space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-7.2f)<0.001f);
    NX_EXPECT(space.worldPlace(entity).y==actorPlace.y);
    NX_EXPECT(studioSeekPoseGraph(look,0.95f)&&!studioAdvancePoseGraph(look,0.1f,false)&&look->poseGraph->playback.phase==1);
    NX_EXPECT(!studioSeekPoseGraph(look,NAN)&&!studioAdvancePoseGraph(look,-1,true));
    // The canvas's private actor uses the same native skinning as the runtime.
    auto canvasAsset=defaultPoseAsset();canvasAsset.nodes[0].kind=PoseGraphKind::Clip;canvasAsset.nodes[0].clip="Move";
    std::string cachedSource;
    NX_EXPECT(studioBindPosePreviewActor(space,entity,canvasAsset,0.5f,cachedSource,poseError));
    NX_EXPECT(space.editorMeshBounds(entity,low,high)&&fabsf(low.y-8)<0.001f);
    const auto sourceBefore=cachedSource;
    NX_EXPECT(studioBindPosePreviewActor(space,entity,canvasAsset,0.75f,cachedSource,poseError)&&cachedSource==sourceBefore);
    NX_EXPECT(space.editorMeshBounds(entity,low,high)&&fabsf(low.y-9)<0.001f);
    canvasAsset.nodes[0].clip="Missing";
    NX_EXPECT(!studioBindPosePreviewActor(space,entity,canvasAsset,0,cachedSource,poseError)&&cachedSource==sourceBefore);
    NX_EXPECT(space.editorMeshBounds(entity,low,high)&&fabsf(low.y-9)<0.001f);
    canvasAsset.nodes[0].kind=PoseGraphKind::Rest;canvasAsset.nodes[0].clip="";
    NX_EXPECT(studioBindPosePreviewActor(space,entity,canvasAsset,0,cachedSource,poseError)&&cachedSource!=sourceBefore);
    NX_EXPECT(space.editorMeshBounds(entity,low,high)&&fabsf(low.y-6)<0.001f);
    space.clearPoseGraph(entity);
    PoseStateMachine actorMachine=defaultPoseStateMachine();
    int added=-1,link=-1;
    NX_EXPECT(addPoseState(actorMachine,added)&&connectPoseStates(actorMachine,0,1,link));
    actorMachine.states[0].pose.nodes[0].kind=PoseGraphKind::Clip;
    actorMachine.states[0].pose.nodes[0].clip="Move";
    actorMachine.transitions[0].seconds=0.5f;
    actorMachine.parameterNames[0]="Speed";
    asset.model=nullptr;
    NX_EXPECT(space.queuePoseStateMachine(entity,actorMachine,poseError)&&look->pendingPoseState&&!look->poseState);
    NX_EXPECT(space.actorPoseParameterNamed(entity,"Speed",0.5f)&&space.actorPoseParameter(entity,1,0.75f));
    NX_EXPECT(!space.actorPoseParameterNamed(entity,"missing",1)&&!space.actorPoseParameter(entity,4,1)&&!space.actorRequestPoseState(entity,"missing"));
    asset.model=&model;space.update(1);
    NX_EXPECT(look->poseState&&look->poseState->playback.parameters[0]==0.5f&&look->poseState->playback.parameters[1]==0.75f);
    NX_EXPECT(look->poseState&&!look->pendingPoseState&&space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-8)<0.001f);
    NX_EXPECT(space.actorPoseParameterNamed(entity,"Speed",1)&&!space.actorPoseParameter(entity,4,1));
    NX_EXPECT(space.actorPoseStateName(entity)=="state-1"&&fabsf(space.actorPoseStatePhase(entity)-0.5f)<0.001f&&!space.actorPoseTransitioning(entity));
    NX_EXPECT(!space.actorRequestPoseState(entity,"missing")&&space.actorRequestPoseState(entity,"state-2"));
    NX_EXPECT(space.advanceActorPoseState(entity,0.25f)&&space.editorMeshBounds(entity,low,high)&&fabsf(low.y-7.25f)<0.001f);
    NX_EXPECT(space.actorPoseStateName(entity)=="state-2"&&space.actorPoseTransitioning(entity));
    NX_EXPECT(!space.setPoseStateMachine(entity,PoseStateMachine{},poseError)&&look->poseState);
    NX_EXPECT(space.advanceActorPoseState(entity,0.25f)&&space.editorMeshBounds(entity,low,high)&&fabsf(low.y-6)<0.001f);
    NX_EXPECT(!space.actorPoseTransitioning(entity));
    NX_EXPECT(space.play(entity,"Move",true,0)&&!look->poseState&&!look->pendingPoseState&&space.actorPoseStateName(entity).empty());
    NX_EXPECT(!space.actorRestartPoseClip(entity,"rest"));
    NX_EXPECT(!space.actorPoseIKTarget(entity,"missing",{1,0,0},{0,1,0}));
    auto restartMachine=actorMachine;
    restartMachine.states[0].pose.nodes[0].timing=PoseClipTiming::Once;
    NX_EXPECT(space.setPoseStateMachine(entity,restartMachine,poseError)&&space.advanceActorPoseState(entity,0.5f));
    NX_EXPECT(space.actorRestartPoseClip(entity,"rest")&&!space.actorRestartPoseClip(entity,"missing"));
    NX_EXPECT(space.actorPoseStateName(entity)=="state-1"&&space.actorPoseStatePhase(entity)==0.25f);
    NX_EXPECT(space.editorBonePositions(entity,positions)==2&&fabsf(positions[1].y-6)<0.001f);
    space.clearPoseGraph(entity);
    NX_EXPECT(compile(r.host,"void probe(Entity@ e) { if(e !is null) { bool a=e.poseParameter(0,1); bool n=e.poseParameterNamed(\"Speed\",1); bool restart=e.restartPoseClip(\"rest\"); bool ik=e.poseIKTarget(\"ik\",Vec3(1,0,0),Vec3(0,1,0)); bool worldIK=e.poseIKWorldTarget(\"ik\",Vec3(1,0,0),Vec3(0,1,0)); bool ground=e.poseIKGround(\"ik\",Vec3(1,0,0),Vec3(0,1,0),0.5f,1,0.05f,0.5f,65535); bool plant=e.poseIKAutoGround(\"ik\",true,0.5f,1,0.05f,0.5f,65535); bool locked=e.poseIKLockGround(\"ik\",true,0.5f,1,0.05f,0.5f,65535,0.5f,0.016f,0.1f); bool pelvis=e.posePelvis(\"Pelvis\",0.3f,0.016f,0.1f); bool align=e.poseIKAlignment(\"ik\",Vec3(0,1,0),1,45); bool smoothing=e.poseIKGroundSmoothing(\"ik\",0.1f,0.1f,0.1f); bool autoContact=e.poseIKAutoContact(\"ik\",true,0.5f,1,0.05f,0.5f,65535,0.5f,0.016f,0.1f,0.08f,0.18f); bool b=e.requestPoseState(\"state-2\"); string s=e.poseState; float p=e.posePhase; bool c=e.poseTransitioning; } }"));
    asset.model=nullptr;
    NX_EXPECT(space.queuePoseStateMachine(entity,actorMachine,poseError)&&space.actorRequestPoseState(entity,"state-2"));
    NX_EXPECT(space.actorRequestPoseState(entity,"state-1")&&space.actorRequestPoseState(entity,"state-2"));
    asset.model=&model;space.update(0);
    NX_EXPECT(look->poseState&&look->poseState->playback.requested==1);
    NX_EXPECT(space.advanceActorPoseState(entity,0.25f)&&space.actorPoseStateName(entity)=="state-2");
    NX_EXPECT(space.setPoseStateMachine(entity,actorMachine,poseError)&&space.setPoseGraph(entity,pose,poseError)&&!look->poseState&&look->poseGraph);
    space.clearPoseGraph(entity);
    // Native morph overrides are per appearance and group equal names across materials.
    asset.ready=true;look->animation=-1;look->change=0;
    ModelMorph smile{};snprintf(smile.name,sizeof(smile.name),"Smile");smile.rest=0.2f;model.morphs.push(smile);
    smile.node=1;model.morphs.push(smile);
    ModelMorph blink{};snprintf(blink.name,sizeof(blink.name),"Blink");blink.rest=0.1f;model.morphs.push(blink);
    NX_EXPECT(space.morphCount(entity)==2&&std::string(space.morphName(entity,0))=="Smile");
    NX_EXPECT(fabsf(space.morphWeight(entity,"Smile")-0.2f)<0.001f&&!studioMorphHeld(look,"Smile"));
    NX_EXPECT(!studioHoldMorph(space,entity,2,0.5f)&&!studioHoldMorph(space,entity,0,NAN));
    NX_EXPECT(studioHoldMorph(space,entity,0,0.75f)&&studioMorphHeld(look,"Smile"));
    NX_EXPECT(fabsf(space.morphWeight(entity,"Smile")-0.75f)<0.001f&&look->moves->shapes[1]==0.75f);
    NX_EXPECT(studioHoldMorph(space,entity,1,2)&&fabsf(space.morphWeight(entity,"Blink")-1)<0.001f);
    space.releaseMorph(entity,"Smile");
    NX_EXPECT(!studioMorphHeld(look,"Smile")&&fabsf(space.morphWeight(entity,"Smile")-0.2f)<0.001f&&studioMorphHeld(look,"Blink"));
    space.releaseMorph(entity,nullptr);
    NX_EXPECT(!studioMorphHeld(look,"Blink")&&fabsf(space.morphWeight(entity,"Blink")-0.1f)<0.001f);
    NamedMorphCurve smileTrack;smileTrack.name="Smile";smileTrack.curve.y[1]=0.8f;
    MorphCurveDraft blinkCurve;blinkCurve.y[1]=0.6f;
    StudioMorphTransport transport;
    float previewPhase=0.75f;
    transport.duration=2.f;
    NX_EXPECT(transport.advance(previewPhase,1.f)&&fabsf(previewPhase-0.25f)<0.001f);
    transport.loop=false;previewPhase=0.75f;
    NX_EXPECT(!transport.advance(previewPhase,1.f)&&previewPhase==1.f);
    NX_EXPECT(!transport.advance(previewPhase,-1.f)&&previewPhase==1.f);
    transport.duration=8.f;transport.cycleDuration();
    NX_EXPECT(transport.duration==0.25f);
    StudioMorphPreview facial;
    NX_EXPECT(studioHoldMorph(space,entity,0,0.3f));
    NX_EXPECT(facial.begin(space,entity,{smileTrack},"Blink")&&facial.apply(space,entity,blinkCurve,0.5f,false));
    NX_EXPECT(fabsf(space.morphWeight(entity,"Smile")-0.8f)<0.001f&&fabsf(space.morphWeight(entity,"Blink")-0.6f)<0.001f);
    NX_EXPECT(facial.apply(space,entity,blinkCurve,0.25f,true)&&fabsf(space.morphWeight(entity,"Smile")-0.3f)<0.001f);
    NX_EXPECT(facial.toggleMute(0)&&facial.apply(space,entity,blinkCurve,0.5f,false));
    NX_EXPECT(fabsf(space.morphWeight(entity,"Smile")-0.3f)<0.001f&&fabsf(space.morphWeight(entity,"Blink")-0.6f)<0.001f);
    NX_EXPECT(facial.toggleMute(0)&&facial.apply(space,entity,blinkCurve,0.5f,false));
    NX_EXPECT(fabsf(space.morphWeight(entity,"Smile")-0.8f)<0.001f&&!facial.toggleMute(2));
    NX_EXPECT(!facial.apply(space,0,blinkCurve,0.5f,false));
    facial.restore(space,0);
    NX_EXPECT(facial.ownerEntity==entity);
    facial.restore(space,entity);
    NX_EXPECT(studioMorphHeld(look,"Smile")&&!studioMorphHeld(look,"Blink")&&fabsf(space.morphWeight(entity,"Smile")-0.3f)<0.001f);
    space.releaseMorph(entity,nullptr);
    asset.ready=false;look->model=original;look->animation=-1;
    StudioBonePoint points[3];points[0].screen={10,10};points[0].visible=true;
    points[1].screen={15,10};points[1].visible=true;points[2].screen={14,10};
    NX_EXPECT(studioPickBone(points,3,14,10)==1&&studioPickBone(points,3,100,100)==-1);
    NX_EXPECT(studioPickBone(points,3,NAN,0)==-1);
}

NX_TEST(blueprintSavedSnapshotDiff)
{
    const std::string saved=R"({"graphs":[{"owner":"Screen","name":"update","nodes":[{"id":"a","x":1,"kind":"entry"},{"id":"b","kind":"literal:int","value":"4"}],"links":[{"from":"a","to":"b","output":"then","input":"in"}]}]})";
    const std::string changed=R"({"graphs":[{"owner":"Screen","name":"update","nodes":[{"id":"b","kind":"literal:int","value":"5"},{"id":"a","x":2,"kind":"entry"}],"links":[]}]})";
    StudioDiff diff;
    NX_EXPECT(compareStudioSnapshots(saved,saved,diff)&&diff.rows.empty());
    NX_EXPECT(compareStudioSnapshots(saved,changed,diff)&&diff.rows.size()==3);
    size_t layout=0,values=0,links=0;
    for(const auto& row:diff.rows)
    {
        if(row.layout){++layout;NX_EXPECT(row.node==1);}
        if(row.path.find("/nodes/b/value")!=std::string::npos){++values;NX_EXPECT(row.node==0&&row.before=="4"&&row.after=="5");}
        if(row.path.find("/links/")!=std::string::npos)++links;
    }
    NX_EXPECT(layout==1&&values==1&&links==1);
    NX_EXPECT(!compareStudioSnapshots("{}",changed,diff));
}
NX_TEST(blueprintRemoteTraceActorFilter)
{
    StudioTraceActorFilter filter;
    NX_EXPECT(filter.matches(0,0)&&filter.matches(4,8));
    NX_EXPECT(!filter.select(0,8)&&!filter.select(4,0)&&!filter.active());
    NX_EXPECT(filter.select(4,8)&&filter.active()&&filter.matches(4,8));
    NX_EXPECT(!filter.matches(4,9)&&!filter.matches(5,8)&&!filter.matches(0,0));
    NX_EXPECT(!filter.select(0,9)&&filter.matches(4,8));
    filter.observeWorld(0);filter.observeWorld(4);
    NX_EXPECT(filter.active());
    filter.observeWorld(5);
    NX_EXPECT(!filter.active()&&filter.matches(5,8));
    NX_EXPECT(filter.select(5,8));filter.clear();
    NX_EXPECT(filter.matches(0,0)&&!filter.active());
}
NX_TEST(blueprintAppearanceProfile)
{
    using namespace studioAppearance;
    unsigned rgb=0;
    NX_EXPECT(parseAccent("#000000",rgb)&&rgb==1&&accentText(rgb)=="#000000");
    NX_EXPECT(parseAccent("ff00a0",rgb)&&accentText(rgb)=="#FF00A0");
    const auto previous=rgb;
    NX_EXPECT(!parseAccent("#12GG00",rgb)&&rgb==previous);
    const Profile original{3,2,rgb,3,true};
    const auto bytes=exportProfile(original);
    Profile copy;
    NX_EXPECT(importProfile(bytes.data(),bytes.size(),copy));
    NX_EXPECT(copy.theme==3&&copy.vision==2&&copy.accent==rgb&&copy.wireWidth==3&&copy.shapes);
    const std::string bad="{\"version\":1,\"kind\":\"StudioAppearance\",\"theme\":999,\"vision\":0,\"accent\":\"Default\",\"wireWidth\":1,\"shapes\":false}";
    NX_EXPECT(!importProfile(bad.data(),bad.size(),copy)&&copy.theme==3&&copy.accent==rgb);
    for(unsigned theme=0;theme<themeCount;++theme)
    {
        for(unsigned value:{1u,0x1000000u,rgb})
        {
            const auto p=customized(theme,value);
            NX_EXPECT(contrast(p.accent,p.raised)>=4.5f&&contrast(p.accent,p.canvas)>=4.5f);
            NX_EXPECT(contrast(p.text,p.action)>=4.5f&&contrast(p.text,p.selected)>=4.5f);
        }
    }
}
NX_TEST(blueprintAppearancePalettes)
{
    using namespace studioAppearance;
    for(unsigned i=0;i<themeCount;++i)
    {
        const auto p=palette(i);
        NX_EXPECT(contrast(p.text,p.canvas)>=4.5f&&contrast(p.text,p.panel)>=4.5f);
        NX_EXPECT(contrast(p.text,p.field)>=4.5f&&contrast(p.text,p.raised)>=4.5f);
        NX_EXPECT(contrast(readable(p.action),p.action)>=4.5f);
        NX_EXPECT(themeName(i)[0]!=0);
        for(unsigned v=0;v<visionCount;++v)for(unsigned group=0;group<6;++group)
        {
            const auto ink=pin(group,v,i);
            NX_EXPECT(ink.r>=0&&ink.r<=1&&ink.g>=0&&ink.g<=1&&ink.b>=0&&ink.b<=1&&ink.a==1);
        }
    }
    NX_EXPECT(palette(99).canvas.r==palette(0).canvas.r);
    NX_EXPECT(pin(0,1,0).g!=pin(0,0,0).g&&pin(0,3,0).g!=pin(0,1,0).g);
}
NX_TEST(blueprintPreviewLightingRasterFallback)
{
    gpu::EditorLightingLook settings;
    gpu::SpaceLook authored;authored.focus=3.f;
    const auto unchanged=settings.effective(authored,true,false,false);
    NX_EXPECT(unchanged.reflections==0.f&&unchanged.occlusion==0.f&&unchanged.exposure==0.f&&unchanged.focus==3.f);
    settings.reflections=true;
    const auto ssr=settings.effective(authored,true,false,false);
    NX_EXPECT(ssr.reflections==settings.reflectionStrength&&ssr.occlusion==0.f&&ssr.exposure==0.f);
    settings.smartLighting=true;
    const auto raster=settings.effective(authored,true,false,false);
    NX_EXPECT(raster.reflections==settings.reflectionStrength&&raster.occlusion==settings.occlusionStrength&&raster.exposure==settings.exposure&&raster.focus==3.f);
    const auto traced=settings.effective(authored,true,true,true);
    NX_EXPECT(traced.reflections==0.f&&traced.occlusion==0.f&&traced.exposure==settings.exposure);
    const auto rayShadows=settings.effective(authored,true,false,true);
    NX_EXPECT(rayShadows.reflections==settings.reflectionStrength&&rayShadows.occlusion==0.f);
    settings.reflections=false;
    const auto smartOnly=settings.effective(authored,true,false,false);
    NX_EXPECT(smartOnly.reflections==0.f&&smartOnly.occlusion==settings.occlusionStrength);
    const auto unsupported=settings.effective(authored,false,false,false);
    NX_EXPECT(unsupported.reflections==0.f&&unsupported.occlusion==0.f&&unsupported.exposure==0.f&&unsupported.focus==3.f);
    NX_EXPECT(authored.reflections==0.f&&authored.occlusion==0.f&&authored.exposure==0.f);
}

NX_TEST(blueprintGraphCurvedWiresAndReroutes)
{
    using P=BlueprintDocument::Point;
    std::vector<size_t> segments;
    auto path=blueprintGraphWire({{100,40},{300,140}},0,1,0,200,&segments);
    NX_EXPECT(path.size()>4&&segments.size()+1==path.size());
    NX_EXPECT(path.front().x==100&&path.back().x==300&&path.back().y==140);
    NX_EXPECT(path[1].x>100&&path[path.size()-2].x<300);
    path=blueprintGraphWire({{300,40},{100,140}},0,1,0,200,&segments);
    NX_EXPECT(path[1].x>300&&path[path.size()-2].x<100);
    bool around=false;for(const P& p:path)if(p.y<0||p.y>200)around=true;
    NX_EXPECT(!around);
    path=blueprintGraphWire({{300,40},{100,140}},1,1,0,200,&segments,-50,500);
    float minX=300,maxX=300;for(const P& p:path){minX=std::min(minX,p.x);maxX=std::max(maxX,p.x);}
    NX_EXPECT(minX<-50&&maxX>500);
    path=blueprintGraphWire({{300,40},{301,400}},0,1,0,500,&segments);
    for(const P& p:path)NX_EXPECT(p.x>=299.999f&&p.x<=301.001f);
    path=blueprintGraphWire({{100,40},{200,200},{300,140}},0,1,0,200,&segments);
    bool through=false,second=false;
    for(const P& p:path)if(p.x==200&&p.y==200)through=true;
    for(size_t i:segments)if(i==1)second=true;
    NX_EXPECT(through&&second&&segments.size()+1==path.size());
    NX_EXPECT(blueprintGraphWire({{100,40},{300,140}},2,1,0,200,nullptr).size()==2);
    NX_EXPECT(blueprintGraphWire({{100,40},{300,140}},1,1,0,200,nullptr).size()==4);
}
NX_TEST(blueprintCatalogueMatchesNativeBindings)
{
    Rig r;
    NX_EXPECT(r.ok);
    for (const char* code : blueprint::catalogue)
    {
        NX_EXPECT(compile(r.host, code));
        r.host.discard("blueprint");
        r.host.collectAll();
    }
}

NX_TEST(blueprintScreenEventsAndTypedFunctions)
{
    Rig r;
    NX_EXPECT(r.ok);
    World world(r.assets, r.host, "blueprint", 64, 32);
    world.space().init(&r.solids, &r.audio);
    r.services.world = &world;
    if (!compile(r.host, blueprint::arcade)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    if (!type) { NX_EXPECT(false); return; }
    asIScriptObject* object = r.host.create(type);
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    const u32 player = world.findNamed("Player");
    NX_EXPECT(player != 0);
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void update(float)"), 1.0f));
    const World::Entity* e = world.find(player);
    NX_EXPECT(e && fabsf(e->rotation - 45) < 0.01f);
    r.input.simulate(Action::Accept);
    r.input.update(r.platform.state, 1.0f / 60);
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void update(float)"), 1.0f / 60));
    NX_EXPECT(strcmp(r.save.get("bp_score", "missing"), "1") == 0);
    r.device->beginFrame({});
    r.canvas.begin();
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void draw(Canvas@)"), &r.canvas));
    r.canvas.end();
    r.device->endFrame();
    r.host.release(object);
    r.services.world = nullptr;
}

NX_TEST(blueprintBehaviourUsesEngineLifecycle)
{
    Rig r;
    NX_EXPECT(r.ok);
    World world(r.assets, r.host, "blueprint", 64, 32);
    world.space().init(&r.solids, &r.audio);
    r.services.world = &world;
    std::string source = blueprint::spinner;
    source += R"(
        void setup() {
            Entity@ a = Scene::spawn(Vec2(0,0));
            a.name = "spinner";
            a.circle(10, 1, 1 << 2);
            a.add(BP_Spinner());
            Entity@ b = Scene::spawn(Vec2(0,0));
            b.name = "other";
            b.circle(10, 2, 0);
        }
    )";
    if (!compile(r.host, source.c_str())) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.call(r.host.find("blueprint", "void setup()")));
    NX_EXPECT(world.update(1.0f / 60));
    NX_EXPECT(world.update(1.0f / 60));
    NX_EXPECT(strcmp(r.save.get("bp_started", "missing"), "yes") == 0);
    NX_EXPECT(strcmp(r.save.get("bp_hits", "missing"), "1") == 0);
    NX_EXPECT(strcmp(r.save.get("bp_other", "missing"), "other") == 0);
    r.services.world = nullptr;
}

NX_TEST(blueprintFlowAndStateArePerInstance)
{
    Rig r;
    NX_EXPECT(r.ok);
    if (!compile(r.host, blueprint::flow)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    if (!type) { NX_EXPECT(false); return; }
    asIScriptObject* first = r.host.create(type);
    asIScriptObject* second = r.host.create(type);
    if (!first || !second) { NX_EXPECT(false); r.host.release(first); r.host.release(second); return; }
    auto* enter = type->GetMethodByDecl("void onEnter()");
    NX_EXPECT(r.host.callMethod(first, enter));
    NX_EXPECT(strcmp(r.save.get("bp_count", "missing"), "4") == 0);
    NX_EXPECT(strcmp(r.save.get("bp_flip", "missing"), "A") == 0);
    r.save.set("bp_flip", "unchanged");
    NX_EXPECT(r.host.callMethod(first, enter));
    NX_EXPECT(strcmp(r.save.get("bp_count", "missing"), "8") == 0);
    NX_EXPECT(strcmp(r.save.get("bp_flip", "missing"), "unchanged") == 0);
    NX_EXPECT(r.host.callMethod(second, enter));
    NX_EXPECT(strcmp(r.save.get("bp_count", "missing"), "4") == 0);
    NX_EXPECT(strcmp(r.save.get("bp_flip", "missing"), "A") == 0);
    r.host.release(first);
    r.host.release(second);
}

NX_TEST(blueprintLatentExecutionArraysAndReusableComponents)
{
    Rig r;
    NX_EXPECT(r.ok);
    World world(r.assets, r.host, "blueprint", 64, 32);
    world.space().init(&r.solids, &r.audio);
    r.services.world = &world;
    if (!compile(r.host, blueprint::advanced)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    if (!type) { NX_EXPECT(false); return; }
    asIScriptObject* object = r.host.create(type);
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    NX_EXPECT(world.update(1.0f / 60));
    NX_EXPECT(strcmp(r.save.get("bp_started", "missing"), "yes") == 0);
    auto* update = type->GetMethodByDecl("void update(float)");
    NX_EXPECT(strcmp(r.save.get("bp_delayed", "missing"), "missing") == 0);
    NX_EXPECT(r.host.callMethod(object, update, 0.02f));
    NX_EXPECT(strcmp(r.save.get("bp_delayed", "missing"), "missing") == 0);
    NX_EXPECT(r.host.callMethod(object, update, 0.04f));
    NX_EXPECT(strcmp(r.save.get("bp_delayed", "missing"), "7") == 0);
    r.save.set("bp_delayed", "once");
    NX_EXPECT(r.host.callMethod(object, update, 0.1f));
    NX_EXPECT(strcmp(r.save.get("bp_delayed", "missing"), "once") == 0);
    r.host.release(object);
    r.services.world = nullptr;
}

NX_TEST(blueprintScreenLoadsThroughNormalScreenManager)
{
    Rig r;
    NX_EXPECT(r.ok);
    r.platform.files["showcase/main/screen.json"] = "{\"title\":\"Blueprint Arcade\"}";
    r.platform.files["showcase/main/main.as"] = blueprint::arcade;
    if (!r.screens.init(r.services, "showcase", "main")) { NX_EXPECT(false); return; }
    r.step(3);
    NX_EXPECT(!r.screens.failed());
    r.press(Action::Accept);
    NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("bp_score", "missing"), "1") == 0);
    r.press(Action::Accept);
    NX_EXPECT(strcmp(r.save.get("bp_score", "missing"), "2") == 0);
    r.screens.restart();
    r.step(3);
    NX_EXPECT(!r.screens.failed());
    r.press(Action::Accept);
    NX_EXPECT(strcmp(r.save.get("bp_score", "missing"), "1") == 0);
}

NX_TEST(blueprintTimelineAndDispatcher)
{
    Rig r;
    NX_EXPECT(r.ok);
    if (!compile(r.host, blueprint::gameplay)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    asIScriptObject* object = type ? r.host.create(type) : nullptr;
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    NX_EXPECT(strcmp(r.save.get("bp_dispatch_total", "missing"), "3") == 0);
    auto* update = type->GetMethodByDecl("void update(float)");
    NX_EXPECT(r.host.callMethod(object, update, 0.25f));
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_progress", "-1"))) - 2.5f) < 0.001f);
    NX_EXPECT(strcmp(r.save.get("bp_timeline_done", "missing"), "missing") == 0);
    NX_EXPECT(r.host.callMethod(object, update, 0.75f));
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_progress", "-1"))) - 10.0f) < 0.001f);
    NX_EXPECT(strcmp(r.save.get("bp_timeline_done", "missing"), "yes") == 0);
    r.save.set("bp_progress", "stopped");
    NX_EXPECT(r.host.callMethod(object, update, 0.2f));
    NX_EXPECT(strcmp(r.save.get("bp_progress", "missing"), "stopped") == 0);
    r.host.release(object);
}

NX_TEST(blueprintInheritsAndCallsParent)
{
    Rig r;
    NX_EXPECT(r.ok);
    if (!compile(r.host, blueprint::child)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    NX_EXPECT(type && strcmp(type->GetName(), "BP_Child") == 0);
    asIScriptObject* object = type ? r.host.create(type) : nullptr;
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    NX_EXPECT(strcmp(r.save.get("bp_inherited", "missing"), "7") == 0);
    r.host.release(object);
}

NX_TEST(blueprintMacrosPureFunctionsLocalsLoopsSwitchAndCurve)
{
    Rig r;
    NX_EXPECT(r.ok);
    if (!compile(r.host, blueprint::extended)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    asIScriptObject* object = type ? r.host.create(type) : nullptr;
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    NX_EXPECT(strcmp(r.save.get("bp_extended", "missing"), "yes") == 0);
    auto* update = type->GetMethodByDecl("void update(float)");
    NX_EXPECT(r.host.callMethod(object, update, 0.25f));
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_curve", "-1"))) - 1.0f) < 0.001f);
    NX_EXPECT(r.host.callMethod(object, update, 0.5f));
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_curve", "-1"))) - 6.0f) < 0.001f);
    NX_EXPECT(r.host.callMethod(object, update, 0.25f));
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_curve", "-1"))) - 10.0f) < 0.001f);
    r.host.release(object);
}

NX_TEST(blueprintParentLatentStateSurvivesChildUpdateOverride)
{
    Rig r;
    NX_EXPECT(r.ok);
    if (!compile(r.host, blueprint::delayed_child)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    asIScriptObject* object = type ? r.host.create(type) : nullptr;
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    auto* update = type->GetMethodByDecl("void update(float)");
    NX_EXPECT(r.host.callMethod(object, update, 0.1f));
    NX_EXPECT(strcmp(r.save.get("bp_parent_delay", "missing"), "missing") == 0);
    NX_EXPECT(r.host.callMethod(object, update, 0.15f));
    NX_EXPECT(strcmp(r.save.get("bp_parent_delay", "missing"), "yes") == 0);
    r.host.release(object);
}

NX_TEST(blueprintInterfacesFindMatchingBehaviourAndHandleMissing)
{
    Rig r;
    NX_EXPECT(r.ok);
    World world(r.assets, r.host, "blueprint", 64, 32);
    world.space().init(&r.solids, &r.audio);
    r.services.world = &world;
    if (!compile(r.host, blueprint::messages)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    asIScriptObject* object = type ? r.host.create(type) : nullptr;
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    NX_EXPECT(strcmp(r.save.get("bp_health", "missing"), "75") == 0);
    NX_EXPECT(strcmp(r.save.get("bp_missing", "missing"), "yes") == 0);
    NX_EXPECT(world.update(1.0f / 60));
    NX_EXPECT(strcmp(r.save.get("bp_started", "missing"), "yes") == 0);
    r.host.release(object);
    r.services.world = nullptr;
}

NX_TEST(blueprintTypedTimelineTracksAndPlayback)
{
    Rig r;
    NX_EXPECT(r.ok);
    if (!compile(r.host, blueprint::tracks)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    asIScriptObject* object = type ? r.host.create(type) : nullptr;
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    auto* update = type->GetMethodByDecl("void update(float)");
    NX_EXPECT(r.host.callMethod(object, update, 0.25f));
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_track_y", "-1"))) - 25.0f) < 0.001f);
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_pingpong", "-1"))) - 2.5f) < 0.001f);
    NX_EXPECT(r.host.callMethod(object, update, 1.0f));
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_track_y", "-1"))) - 10.0f) < 0.001f);
    NX_EXPECT(strcmp(r.save.get("bp_reverse_done", "missing"), "yes") == 0);
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_pingpong", "-1"))) - 7.5f) < 0.001f);
    NX_EXPECT(r.host.callMethod(object, update, 2.25f));
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_pingpong", "-1"))) - 5.0f) < 0.001f);
    NX_EXPECT(strcmp(r.save.get("bp_pingpong_done", "missing"), "missing") == 0);
    r.host.release(object);
}

NX_TEST(blueprintAnimationStateMachineControlsNativeSprites)
{
    Rig r;
    NX_EXPECT(r.ok);
    World world(r.assets, r.host, "blueprint", 64, 32);
    world.space().init(&r.solids, &r.audio);
    r.services.world = &world;
    if (!compile(r.host, blueprint::animation)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    asIScriptObject* object = type ? r.host.create(type) : nullptr;
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    auto* update = type->GetMethodByDecl("void update(float)");
    NX_EXPECT(r.host.callMethod(object, update, 1.0f / 60));
    const u32 actor = world.findNamed("AnimatedActor");
    NX_EXPECT(actor != 0);
    NX_EXPECT(strcmp(r.save.get("bp_anim_state", "missing"), "Idle") == 0);
    const Animation* anim = world.getAnimation(actor);
    NX_EXPECT(anim && anim->first == 0 && anim->last == 0);
    r.input.simulate(Action::Accept);
    r.input.update(r.platform.state, 1.0f / 60);
    NX_EXPECT(r.host.callMethod(object, update, 1.0f / 60));
    NX_EXPECT(strcmp(r.save.get("bp_anim_state", "missing"), "Attack") == 0);
    anim = world.getAnimation(actor);
    NX_EXPECT(anim && anim->first == 1 && anim->last == 3 && !anim->loop);
    NX_EXPECT(world.update(0.5f));
    NX_EXPECT(world.getAnimation(actor) && world.getAnimation(actor)->done);
    r.input.update(r.platform.state, 1.0f / 60);
    NX_EXPECT(r.host.callMethod(object, update, 0.1f));
    NX_EXPECT(world.getAnimation(actor) && world.getAnimation(actor)->done);
    NX_EXPECT(strcmp(r.save.get("bp_anim_state", "missing"), "Attack") == 0);
    NX_EXPECT(fabsf(static_cast<float>(atof(r.save.get("bp_anim_elapsed", "-1"))) - 0.1f) < 0.001f);
    r.host.release(object);
    r.services.world = nullptr;
}

NX_TEST(blueprintModelAnimationMachineCompiles)
{
    Rig r;
    NX_EXPECT(r.ok);
    NX_EXPECT(compile(r.host, blueprint::model_animation));
}

NX_TEST(blueprintHierarchySpawnsNative2DAnd3DParentsAndBehaviours)
{
    Rig r;
    NX_EXPECT(r.ok);
    World world(r.assets, r.host, "blueprint", 64, 32);
    world.space().init(&r.solids, &r.audio);
    r.services.world = &world;
    if (!compile(r.host, blueprint::hierarchies)) { NX_EXPECT(false); return; }
    asITypeInfo* type = r.host.findClass("blueprint", "Screen");
    asIScriptObject* object = type ? r.host.create(type) : nullptr;
    if (!object) { NX_EXPECT(false); return; }
    NX_EXPECT(r.host.callMethod(object, type->GetMethodByDecl("void onEnter()")));
    NX_EXPECT(strcmp(r.save.get("bp_hierarchy", "missing"), "yes") == 0);
    const u32 player = world.findNamed("Player2D"), weapon = world.findNamed("WeaponRenamed"), muzzle = world.findNamed("Muzzle2D");
    NX_EXPECT(player != 0 && weapon != 0 && muzzle != 0);
    NX_EXPECT(world.parentOf(weapon) == player && world.parentOf(muzzle) == weapon);
    const Vec2 worldMuzzle = world.worldPosition(muzzle);
    NX_EXPECT(fabsf(worldMuzzle.x - 160.0f) < 0.001f && fabsf(worldMuzzle.y - 220.0f) < 0.001f);
    NX_EXPECT(world.behaviourAt(weapon, 0) != nullptr && world.behaviourAt(weapon, 1) == nullptr);
    NX_EXPECT(world.debugBehaviourOwner(world.behaviourAt(weapon,0))==weapon);
    NX_EXPECT(world.debugBehaviourOwner(object)==0&&world.debugBehaviourOwner(nullptr)==0);
    const u32 root = world.findNamed("Root3D"), child = world.findNamed("Child3D");
    NX_EXPECT(root != 0 && child != 0 && world.parentOf(child) == root);
    const Vec3 worldChild = world.space().worldPlace(child);
    NX_EXPECT(fabsf(worldChild.x - 14.0f) < 0.001f && fabsf(worldChild.y - 22.0f) < 0.001f && fabsf(worldChild.z - 33.0f) < 0.001f);
    NX_EXPECT(world.space().getAppearance(root) != nullptr && world.space().getAppearance(child) != nullptr);
    NX_EXPECT(world.update(1.0f / 60));
    NX_EXPECT(strcmp(r.save.get("bp_started", "missing"), "yes") == 0);
    r.host.release(object);
    r.services.world = nullptr;
}

#include "blueprint_ui_fixture.h"
#include "ui/ui.h"

NX_TEST(blueprintDesignedMenuUsesNativeWidgets)
{
    Rig r;
    NX_EXPECT(r.ok);
    r.platform.files["showcase/main/screen.json"] = "{\"title\":\"Blueprint Menu\"}";
    r.platform.files["showcase/main/main.as"] = blueprint_ui::script;
    r.platform.files["showcase/main/asset/ui/menu.json"] = blueprint_ui::page;
    r.platform.files["showcase/main/asset/ui/theme.json"] = blueprint_ui::theme;
    if (!r.screens.init(r.services, "showcase", "main")) { NX_EXPECT(false); return; }
    r.step(3);
    NX_EXPECT(!r.screens.failed());
    if (!r.services.ui) { NX_EXPECT(false); return; }
    NX_EXPECT(r.services.ui->find("play") != nullptr);
    NX_EXPECT(r.services.ui->find("volume") != nullptr);
    r.press(Action::Accept);
    NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("ui_clicked", "missing"), "yes") == 0);
}

#include "blueprint_media_fixture.h"

NX_TEST(blueprintSharedMediaReadsFromBothScreens)
{
    for (const char* script : {blueprint_media::screen0, blueprint_media::screen1})
    {
        Rig r;
        NX_EXPECT(r.ok);
        r.platform.files["showcase/main/screen.json"] = "{\"title\":\"Shared media\"}";
        r.platform.files["showcase/main/main.as"] = script;
        r.platform.files["showcase/shared/blueprint_demo/data/message.txt"] = "Shared message";
        if (!r.screens.init(r.services, "showcase", "main")) { NX_EXPECT(false); continue; }
        r.step(2);
        NX_EXPECT(!r.screens.failed());
        NX_EXPECT(strcmp(r.save.get("shared_result", "missing"), "Shared message") == 0);
    }
}

#include "blueprint_scene_fixture.h"

NX_TEST(blueprintDesignedSceneLoadsNativeObjects)
{
    Rig r;
    NX_EXPECT(r.ok);
    r.platform.files["showcase/main/screen.json"] = "{\"title\":\"Blueprint scene\"}";
    r.platform.files["showcase/main/main.as"] = blueprint_scene::script;
    r.platform.files["showcase/main/asset/levels/demo.json"] = blueprint_scene::level;
    if (!r.screens.init(r.services, "showcase", "main")) { NX_EXPECT(false); return; }
    r.step(3);
    NX_EXPECT(!r.screens.failed());
    if (!r.services.world) { NX_EXPECT(false); return; }
    World& world = *r.services.world;
    const u32 crate = world.findNamed("Crate"), lamp = world.findNamed("Lamp"), floor = world.findNamed("Floor");
    NX_EXPECT(crate && lamp && floor);
    if (!crate || !lamp || !floor) return;
    const Spatial* spatial = world.space().getSpatial(crate);
    NX_EXPECT(spatial && fabsf(spatial->place.x - 3) < 0.001f && fabsf(spatial->place.y - 2) < 0.001f && fabsf(spatial->place.z + 4) < 0.001f);
    NX_EXPECT(spatial && fabsf(spatial->size.x - 2) < 0.001f && fabsf(spatial->size.z - 4) < 0.001f);
    NX_EXPECT(spatial && fabsf(spatial->turn.rotate({1, 0, 0}).z + 1) < 0.001f);
    const Appearance* appearance = world.space().getAppearance(crate);
    NX_EXPECT(appearance && appearance->solid == Solid::Box);
    const Collider3* collider = world.space().getCollider(crate);
    NX_EXPECT(collider && collider->shape == Shape3::Box);
    const Light3* light = world.space().light(lamp);
    NX_EXPECT(light && fabsf(light->range - 12) < 0.001f);
    const Appearance* ground = world.space().getAppearance(floor);
    NX_EXPECT(ground && ground->solid == Solid::Plane);
    NX_EXPECT(world.behaviourAt(crate, 0) != nullptr);
    NX_EXPECT(strcmp(r.save.get("bp_started", "missing"), "yes") == 0);
}

#include "blueprint_mixed_fixture.h"

NX_TEST(blueprintMixedScriptsKeepOriginalBehaviour)
{
    for (const char* script : {blueprint_mixed::original, blueprint_mixed::converted})
    {
        Rig r;
        NX_EXPECT(r.ok);
        r.platform.files["showcase/main/screen.json"] = "{\"title\":\"Mixed script\"}";
        r.platform.files["showcase/main/main.as"] = script;
        if (!r.screens.init(r.services, "showcase", "main")) { NX_EXPECT(false); continue; }
        r.step(3);
        NX_EXPECT(!r.screens.failed());
        NX_EXPECT(strcmp(r.save.get("mixed_result", "missing"), "yes") == 0);
    }
}

NX_TEST(nativeStudioBlendGraphCompilesAndGuardsMissingEntity)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.addNode(0,"animation:blend-two",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(0,"null:entity",0,0,error)&&doc.connect(0,2,"value",1,"actor",error)&&
        doc.setInputValue(0,1,"clipA","Idle",error)&&doc.setInputValue(0,1,"clipB","Walk",error)&&
        doc.addNode(0,"branch",0,0,error)&&doc.connect(0,1,"then",3,"in",error)&&doc.connect(0,1,"result",3,"condition",error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,3,"false",4,"in",error)&&
        doc.setInputValue(0,4,"key","null_animation_blend",error)&&doc.setInputValue(0,4,"value","safe",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/blend/screen.json"]="{\"title\":\"Animation blend\"}";
    r.platform.files["showcase/blend/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","blend")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("null_animation_blend","missing"),"safe")==0);
}

NX_TEST(nativeStudioBlendSpaceValidationRuntime)
{
    // Generate the same helper used by authored graphs, then exercise the
    // exported pure validation and guarded play functions in AngelScript.
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.editVariableDeclaration("Screen","field names:array<string>=[\"Idle\",\"Walk\"]",error)&&
        doc.editVariableDeclaration("Screen","field points:array<float>=[0,1]",error)&&
        doc.addVariableNode(0,"names",false,false,0,0,error)&&doc.addVariableNode(0,"points",false,false,0,0,error)&&
        doc.addNode(0,"animation:blend-valid",0,0,error)&&doc.connectCompatible(0,1,"value",3,"names",error)&&doc.connectCompatible(0,2,"value",3,"points",error)&&
        doc.addNode(0,"branch",0,0,error)&&doc.connect(0,0,"then",4,"in",error)&&doc.connect(0,3,"result",4,"condition",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    const auto entry=source.find("void onEnter(");
    const auto body=entry==std::string::npos?entry:source.find('{',entry);
    if(body==std::string::npos){NX_EXPECT(false);return;}
    source.insert(body+1,"\n        bp_test_blend_validation();\n");
    source+=R"AS(
void bp_test_blend_validation()
{
        array<string> names = {"Idle","Walk","Run"};
        array<float> points = {0.0f,0.3f,1.0f};
        bool ok = bp_animation_blend_valid(names,points) && !bp_animation_blend_space(null,names,points,0.5f,0.25f);
        points[1] = 1.0f;
        ok = ok && !bp_animation_blend_valid(names,points);
        points[1] = 0.3f;
        names[1] = "Idle";
        ok = ok && !bp_animation_blend_valid(names,points);
        names[1] = "Walk";
        points.resize(2);
        ok = ok && !bp_animation_blend_valid(names,points);
        ok = ok && !bp_animation_blend_valid(null,points);
        if (ok) Save::set("blend_validation","safe");
}
)AS";
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/blendvalidation/screen.json"]="{\"title\":\"Blend validation\"}";
    r.platform.files["showcase/blendvalidation/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","blendvalidation")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("blend_validation","missing"),"safe")==0);
}

NX_TEST(nativeStudioMorphPhaseRuntime)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.addNode(0,"animation:morph-phase",0,0,error)&&doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&
        doc.connect(0,0,"then",2,"in",error)&&doc.setInputValue(0,2,"key","morph_phase_generated",error)&&
        doc.setInputValue(0,2,"value","ok",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    const auto entry=source.find("void onEnter(");
    const auto body=entry==std::string::npos?entry:source.find('{',entry);
    if(body==std::string::npos){NX_EXPECT(false);return;}
    source.insert(body+1,"\n        bp_test_morph_phase();\n");
    source+=R"AS(
void bp_test_morph_phase()
{
    bool ok = abs(bp_morph_phase(0.25f,0.5f,2.0f,true,false)-0.5f)<0.001f &&
        abs(bp_morph_phase(0.75f,0.5f,1.0f,true,true)-0.25f)<0.001f &&
        bp_morph_phase(0.75f,0.5f,1.0f,true,false)==1.0f &&
        bp_morph_phase(0.25f,0.5f,1.0f,false,true)==0.25f &&
        bp_morph_phase(0.25f,0.5f,0.0f,true,true)==0.25f &&
        bp_morph_phase(0.25f,-1.0f,1.0f,true,true)==0.25f &&
        abs(bp_morph_phase(0.25f,4.5f,1.0f,true,true)-0.75f)<0.001f;
    if(ok) Save::set("morph_phase","safe");
}
)AS";
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/morphphase/screen.json"]="{\"title\":\"Morph phase\"}";
    r.platform.files["showcase/morphphase/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","morphphase")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("morph_phase","missing"),"safe")==0);
}

NX_TEST(nativeStudioMorphCurveRuntime)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.editVariableDeclaration("Screen","field keys:array<Vec2>=[\"0,0\",\"0.5,0.8\",\"1,0\"]",error)&&
        doc.addVariableNode(0,"keys",false,false,0,0,error)&&doc.addNode(0,"null:entity",0,0,error)&&
        doc.addNode(0,"animation:morph-curve",0,0,error)&&doc.connect(0,0,"then",3,"in",error)&&
        doc.connect(0,2,"value",3,"actor",error)&&doc.connectCompatible(0,1,"value",3,"keys",error)&&
        doc.setInputValue(0,3,"name","Smile",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    const auto entry=source.find("void onEnter(");
    const auto body=entry==std::string::npos?entry:source.find('{',entry);
    if(body==std::string::npos){NX_EXPECT(false);return;}
    source.insert(body+1,"\n        bp_test_morph_curve();\n");
    source+=R"AS(
void bp_test_morph_curve()
{
    array<Vec2> keys = {Vec2(0,0),Vec2(0.5,0.8),Vec2(1,0)};
    bool ok = abs(bp_morph_curve_sample(keys,0.25f)-0.4f)<0.001f &&
        abs(bp_morph_curve_sample(keys,0.75f)-0.4f)<0.001f &&
        bp_morph_curve_sample(keys,-1.0f)==0 && bp_morph_curve_sample(keys,2.0f)==0 &&
        !bp_animation_morph_curve(null,"Smile",keys,0.5f,true);
    keys[1]=Vec2(1,0.8);
    ok = ok && bp_morph_curve_sample(keys,0.1f)<0 && bp_morph_curve_sample(null,0.5f)<0;
    if(ok) Save::set("morph_curve","safe");
}
)AS";
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/morphcurve/screen.json"]="{\"title\":\"Morph curve\"}";
    r.platform.files["showcase/morphcurve/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","morphcurve")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("morph_curve","missing"),"safe")==0);
}

NX_TEST(nativeStudioThreeClipBlendGuardsMissingEntity)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.addNode(0,"animation:blend-three",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(0,"null:entity",0,0,error)&&doc.connect(0,2,"value",1,"actor",error)&&
        doc.setInputValue(0,1,"clipA","Idle",error)&&doc.setInputValue(0,1,"middle","Walk",error)&&doc.setInputValue(0,1,"clipB","Run",error)&&
        doc.addNode(0,"branch",0,0,error)&&doc.connect(0,1,"then",3,"in",error)&&doc.connect(0,1,"result",3,"condition",error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,3,"false",4,"in",error)&&
        doc.setInputValue(0,4,"key","null_three_blend",error)&&doc.setInputValue(0,4,"value","safe",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/threeblend/screen.json"]="{\"title\":\"Three clip blend\"}";
    r.platform.files["showcase/threeblend/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","threeblend")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("null_three_blend","missing"),"safe")==0);
}

NX_TEST(nativeStudioAnimationStateGuardsMissingEntity)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.addNode(0,"animation:state-two",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(0,"null:entity",0,0,error)&&doc.connect(0,2,"value",1,"actor",error)&&
        doc.setInputValue(0,1,"clipA","Idle",error)&&doc.setInputValue(0,1,"clipB","Walk",error)&&
        doc.addNode(0,"equal:int",0,0,error)&&doc.connect(0,1,"result",3,"a",error)&&doc.setInputValue(0,3,"b","-1",error)&&
        doc.addNode(0,"branch",0,0,error)&&doc.connect(0,1,"then",4,"in",error)&&doc.connect(0,3,"result",4,"condition",error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,4,"true",5,"in",error)&&
        doc.setInputValue(0,5,"key","null_animation_state",error)&&doc.setInputValue(0,5,"value","safe",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/state/screen.json"]="{\"title\":\"Animation state\"}";
    r.platform.files["showcase/state/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","state")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("null_animation_state","missing"),"safe")==0);
}

NX_TEST(nativeStudioNamedAnimationStatePreservesAppliedOnMissingEntity)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.addNode(0,"animation:state-named",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(0,"null:entity",0,0,error)&&doc.connect(0,2,"value",1,"actor",error)&&
        doc.setInputValue(0,1,"desired","Run",error)&&doc.setInputValue(0,1,"applied","Walk",error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,1,"then",3,"in",error)&&
        doc.connect(0,1,"result",3,"value",error)&&doc.setInputValue(0,3,"key","applied_animation",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/namedstate/screen.json"]="{\"title\":\"Named animation state\"}";
    r.platform.files["showcase/namedstate/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","namedstate")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("applied_animation","missing"),"Walk")==0);
}

NX_TEST(nativeBlueprintCompilerRunsThroughReduxScreenLifecycle)
{
    BlueprintDocument doc;doc.create();
    std::string error,source;
    const bool authored=doc.addNode(0,"api:Save:Save::set:string,string",300,50,error)&&
        doc.addNode(0,"literal:string",20,200,error)&&doc.addNode(0,"literal:string",20,300,error)&&
        doc.setLiteral(0,2,"native_graph",error)&&doc.setLiteral(0,3,"ran",error)&&
        doc.connect(0,0,"then",1,"in",error)&&doc.connect(0,2,"value",1,"key",error)&&
        doc.connect(0,3,"value",1,"value",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(authored);
    if(!authored)return;
    Rig r;
    NX_EXPECT(r.ok);
    if(!r.ok||!compile(r.host,source.c_str())){NX_EXPECT(false);return;}
    auto* type=r.host.findClass("blueprint","Screen");
    auto* object=type?r.host.create(type):nullptr;
    NX_EXPECT(object!=nullptr);
    if(!object)return;
    NX_EXPECT(r.host.callMethod(object,type->GetMethodByDecl("void onEnter()")));
    NX_EXPECT(strcmp(r.save.get("native_graph","missing"),"ran")==0);
    r.host.release(object);
}

NX_TEST(nativeBlueprintStateSurvivesAcrossRealScreenEvents)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool authored=doc.addNode(0,"var:set:string",0,0,error)&&doc.addNode(0,"literal:string",0,0,error)&&
        doc.setReference(0,1,"message",error)&&doc.setLiteral(0,2,"persisted",error)&&
        doc.connect(0,0,"then",1,"in",error)&&doc.connect(0,2,"value",1,"value",error)&&
        doc.addNode(1,"api:Save:Save::set:string,string",0,0,error)&&doc.addNode(1,"literal:string",0,0,error)&&
        doc.addNode(1,"var:get:string",0,0,error)&&doc.setLiteral(1,2,"native_state",error)&&doc.setReference(1,3,"message",error)&&
        doc.connect(1,0,"then",1,"in",error)&&doc.connect(1,2,"value",1,"key",error)&&doc.connect(1,3,"value",1,"value",error)&&
        compileBlueprint(doc,source,error);
    NX_EXPECT(authored);if(!authored)return;
    Rig r;NX_EXPECT(r.ok);
    if(!r.ok||!compile(r.host,source.c_str())){NX_EXPECT(false);return;}
    auto* type=r.host.findClass("blueprint","Screen");auto* object=type?r.host.create(type):nullptr;
    auto* fresh=type?r.host.create(type):nullptr;
    NX_EXPECT(object&&fresh);
    if(object&&fresh)
    {
        NX_EXPECT(r.host.callMethod(object,type->GetMethodByDecl("void onEnter()")));
        NX_EXPECT(r.host.callMethod(object,type->GetMethodByDecl("void update(float)"),1.0f/60));
        NX_EXPECT(strcmp(r.save.get("native_state","missing"),"persisted")==0);
        NX_EXPECT(r.host.callMethod(fresh,type->GetMethodByDecl("void update(float)"),1.0f/60));
        NX_EXPECT(strcmp(r.save.get("native_state","missing"),"")==0);
    }
    if(object)r.host.release(object);
    if(fresh)r.host.release(fresh);
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeBlueprintPreviewUsesOriginalScreenStackAndIsolatedSave)
{
    Rig r; NX_EXPECT(r.ok); if(!r.ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);
    r.save.set("preview_key","original");
    r.audio.setMasterVolume(0.65f);
    r.screens.setDevelopmentPaused(true);
    const std::string code="class Preview : Screen { void onEnter() { Save::set(\"preview_key\", \"temporary\"); } void update(float dt) { Save::set(\"updated\", \"yes\"); } }";
    std::string error;
    NX_EXPECT(r.screens.startPreview(code,error));
    if(!r.screens.previewing())return;
    r.step(3);
    NX_EXPECT(r.screens.depth()==2 && r.services.save!=&r.save);
    NX_EXPECT(strcmp(r.services.save->get("preview_key","missing"),"temporary")==0);
    NX_EXPECT(strcmp(r.services.save->get("updated","missing"),"yes")==0);
    r.audio.setMasterVolume(0.15f);
    r.screens.home();r.step(1);
    NX_EXPECT(r.screens.depth()==2);
    r.screens.stopPreview();
    NX_EXPECT(r.screens.depth()==1 && r.services.save==&r.save && r.screens.menuOpen());
    NX_EXPECT(strcmp(r.save.get("preview_key","missing"),"original")==0);
    NX_EXPECT(strcmp(r.save.get("updated","missing"),"missing")==0);
    NX_EXPECT(fabsf(r.audio.masterVolume()-0.65f)<0.001f);
    NX_EXPECT(!r.screens.startPreview("not valid AngelScript",error));
    NX_EXPECT(!r.screens.previewing() && r.services.save==&r.save && r.screens.depth()==1);
}
#endif

NX_TEST(nativeBlueprintExportLoadsAsOrdinaryReduxScreen)
{
    BlueprintDocument doc;doc.create();doc.name="Exported game";
    std::string error,source,manifest;
    const bool authored=doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&
        doc.addNode(0,"literal:string",0,0,error)&&doc.addNode(0,"literal:string",0,0,error)&&
        doc.setLiteral(0,2,"export_test",error)&&doc.setLiteral(0,3,"ran",error)&&
        doc.connect(0,0,"then",1,"in",error)&&doc.connect(0,2,"value",1,"key",error)&&
        doc.connect(0,3,"value",1,"value",error)&&compileBlueprintScreen(doc,source,manifest,error);
    NX_EXPECT(authored);if(!authored)return;
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/exported/screen.json"]=manifest;
    r.platform.files["showcase/exported/main.as"]=source;
    NX_EXPECT(r.screens.init(r.services,"showcase","exported"));
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("export_test","missing"),"ran")==0);
}

NX_TEST(nativeBlueprintInlineInputsRunOnRealEngine)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool authored=doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&
        doc.connect(0,0,"then",1,"in",error)&&doc.setInputValue(0,1,"key","inline_test",error)&&
        doc.setInputValue(0,1,"value","works",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(authored);if(!authored)return;
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/inline_values/screen.json"]="{\"title\":\"Inline values\"}";
    r.platform.files["showcase/inline_values/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","inline_values")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("inline_test","missing"),"works")==0);
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeBlueprintWorkspaceAuthorsSavesAndRunsThroughMouseAndKeyboard)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    BlueprintWorkspace studio;studio.open(r.services);
    NX_EXPECT(studio.active());if(!studio.active())return;
    auto& state=r.platform.state;state.hasMouse=true;
    auto frame=[&]()
    {
        r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;
        if(studio.previewing())studio.updatePreview(r.services,1.0f/60);
        else studio.update(r.services);
        studio.checkpoint(r.services);
        r.device->beginFrame({});r.canvas.begin();
        if(!studio.previewing()||studio.tracePaused())studio.draw(r.canvas);else r.screens.draw();
        if(studio.previewing())studio.drawPreviewOverlay(r.canvas);
        r.canvas.end();r.device->endFrame();
    };
    auto click=[&](float x,float y)
    {
        state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();
        state.mouseButtons[0]=false;frame();
    };
    auto type=[&](const char* value)
    {
        for(const char* p=value;*p;++p){state.type(static_cast<u32>(*p));frame();}
        state.type(13);frame();
    };
    frame();
    // Search the real library, insert its first result, and connect it to onEnter.
    click(1100,130);type("api:Save:Save::set:string,string");click(1100,167);
    click(468,138);click(630,353);
    click(630,375);type("workspace_key");
    click(630,397);type("first");
    // Double-click the node header and stage an edit; Cancel preserves original values.
    click(650,330);click(650,330);click(500,215);
    state.type('x');frame();click(1055,620);
    click(77,18);click(77,48);click(755,133);type("Workspace Test");
    const std::string path="own/blueprint-project-Workspace Test.bp.json";
    auto found=r.platform.files.find(path);
    NX_EXPECT(found!=r.platform.files.end());
    if(found==r.platform.files.end()){studio.close(r.services);return;}
    BlueprintDocument doc;std::string source,error;
    NX_EXPECT(doc.load(found->second.data(),found->second.size(),error));
    NX_EXPECT(compileBlueprint(doc,source,error)&&source.find("Save::set(\"workspace_key\", \"first\")")!=std::string::npos);
    // Import an ordinary native asset through the real workspace and export it with the project.
    NX_EXPECT(!doc.assetRoot.empty());
    r.platform.files["own/test_scene.json"]="{\"objects\":[]}";
    click(243,18);click(243,48);r.platform.dropped="test_scene.json";frame();
    const auto assetPath="own/"+doc.assetRoot+"/Screen/asset/test_scene.json";
    NX_EXPECT(r.platform.files.count(assetPath)&&r.platform.files[assetPath]=="{\"objects\":[]}");
    // The real UI launches the installed editor session and requires confirmation before returning.
    r.platform.files["showcase/editor/main.as"]="class Editor : Screen { void onEnter() { Assets::write(\"asset:scene.json\", \"{}\"); } }";
    click(614,133);
    NX_EXPECT(studio.previewing()&&r.services.sceneEditorAssets);
    if(studio.previewing())
    {
        for(int i=0;i<4;++i)frame();
        state.keys[static_cast<size_t>(Key::Escape)]=true;frame();
        state.keys[static_cast<size_t>(Key::Escape)]=false;frame();
        NX_EXPECT(studio.previewing());
        state.keys[static_cast<size_t>(Key::Enter)]=true;frame();
        state.keys[static_cast<size_t>(Key::Enter)]=false;frame();
        NX_EXPECT(!studio.previewing()&&!r.services.sceneEditorAssets);
    }
    NX_EXPECT(r.platform.files["own/"+doc.assetRoot+"/Screen/asset/scene.json"]=="{}");
    click(930,133);click(675,53);
    bool exported=false;
    for(const auto& item:r.platform.files)
        if(item.first.rfind("own/bp-",0)==0&&item.first.ends_with("/Screen/asset/test_scene.json")&&item.second=="{\"objects\":[]}")
        {
            const auto prefix=item.first.substr(0,item.first.size()-strlen("asset/test_scene.json"));
            exported=r.platform.files.count(prefix+"main.as")&&r.platform.files.count(prefix+"screen.json");
        }
    NX_EXPECT(exported);
    // Run what the user actually authored, through the workspace Play button.
    click(553,53);
    NX_EXPECT(studio.previewing());
    if(studio.previewing())
    {
        for(int i=0;i<4;++i)frame();
        NX_EXPECT(strcmp(r.services.save->get("workspace_key","missing"),"first")==0);
        state.keys[static_cast<size_t>(Key::Escape)]=true;frame();
        state.keys[static_cast<size_t>(Key::Escape)]=false;frame();
        NX_EXPECT(!studio.previewing());
        NX_EXPECT(strcmp(r.save.get("workspace_key","missing"),"missing")==0);
    }
    // Modify the saved file out-of-band, edit a pin, and ensure Save never overwrites it.
    const std::string external=found->second+"\n";
    r.platform.files[path]=external;
    click(630,397);
    for(int i=0;i<5;++i){state.type(8);frame();}
    type("second");
    click(64,18);click(64,76);
    NX_EXPECT(r.platform.files[path]==external);
    studio.close(r.services);
    const auto recovered=r.platform.files.find("own/blueprint-recovery.bp.json");
    NX_EXPECT(recovered!=r.platform.files.end()&&!recovered->second.empty());
    if(recovered!=r.platform.files.end())
    {
        BlueprintDocument draft;
        NX_EXPECT(draft.load(recovered->second.data(),recovered->second.size(),error)&&
            compileBlueprint(draft,source,error)&&source.find("\"second\"")!=std::string::npos);
    }
}
#endif

NX_TEST(nativeScriptCompileErrorRetainsSourceLine)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    const char invalid[]="class Broken : Screen {\n void onEnter() {\n invalid_call();\n }\n}";
    NX_EXPECT(!r.host.compile("broken","blueprint.as",invalid,strlen(invalid)));
    NX_EXPECT(blueprintErrorLine(r.host.lastError(),"blueprint.as")==3);
    NX_EXPECT(compile(r.host,"class Valid : Screen {}"));
    NX_EXPECT(r.host.lastError()[0]==0);
}

NX_TEST(nativeBuiltinOperatorsCompileThroughAngelScript)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    for(const auto& spec:blueprintCatalogue())
    {
        if(spec.operation.empty())continue;
        BlueprintDocument doc;doc.create();std::string source,error;
        bool authored=doc.addNode(0,spec.id,0,0,error)&&doc.addNode(0,"var:set:"+spec.result,0,0,error)&&
            doc.connect(0,0,"then",2,"in",error)&&doc.connect(0,1,"result",2,"value",error);
        for(const auto& p:spec.inputs)
            authored=authored&&doc.setInputValue(0,1,p.name,p.type=="string"?"test":p.type=="bool"?"true":p.type=="Vec3"?"1,2,3":p.type=="Vec2"?"1,2":p.type=="Quat"?"0,0,0,1":"2",error);
        const bool compiled=authored&&compileBlueprint(doc,source,error);
        if(!compiled)NX_ERROR("Operator %s: %s",spec.id.c_str(),error.c_str());
        NX_EXPECT(compiled);
        if(compiled&&!source.empty())
        {
            NX_EXPECT(compile(r.host,source.c_str()));
            r.host.discard("blueprint");
        }
    }
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeBlueprintProjectPreviewNavigatesWithoutTouchingHostStack)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    BlueprintDocument doc;doc.create();std::string error;
    const bool authored=doc.addScreen("level",error)&&
        doc.addNode(0,"api:Screens:Screens::push:string",0,0,error)&&doc.setInputValue(0,1,"id","level",error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(6,"api:Save:Save::set:string,string",0,0,error)&&doc.setInputValue(6,1,"key","level",error)&&doc.setInputValue(6,1,"value","entered",error)&&doc.connect(6,0,"then",1,"in",error);
    std::vector<BlueprintScreenOutput> output;
    NX_EXPECT(doc.importScreenManifest("Screen","{\"title\":\"Start menu\",\"description\":\"Preview description\",\"category\":\"Game\",\"demo\":\"Press A\",\"seconds\":12.5,\"order\":20}",error));
    NX_EXPECT(doc.importScreenManifest("level","{\"title\":\"Level one\",\"order\":1}",error));
    NX_EXPECT(authored&&compileBlueprintProject(doc,output,error));if(output.size()!=2)return;
    std::vector<Screens::PreviewScreen> preview;
    for(const auto& o:output)
    {
        Screens::PreviewScreen p;snprintf(p.info.id,sizeof(p.info.id),"%s",o.id.c_str());p.source=o.source;p.manifest=o.manifest;preview.push_back(p);
    }
    auto broken=preview;broken[0].manifest="{\"title\":false}";
    NX_EXPECT(!r.screens.startProjectPreview(broken,"Screen",error));
    NX_EXPECT(!r.screens.previewing()&&r.screens.depth()==1&&r.services.save==&r.save);
    NX_EXPECT(r.screens.startProjectPreview(preview,"Screen",error));if(!r.screens.previewing())return;
    // The preview owns decoded demo text, even after the caller releases all source metadata.
    preview.clear();preview.shrink_to_fit();
    NX_EXPECT(r.screens.info(0)&&strcmp(r.screens.info(0)->id,"level")==0);
    const auto* meta=r.screens.info(1);
    NX_EXPECT(meta&&strcmp(meta->id,"Screen")==0&&strcmp(meta->title,"Start menu")==0&&
        strcmp(meta->description,"Preview description")==0&&strcmp(meta->category,"Game")==0&&
        strcmp(meta->demo,"Press A")==0&&meta->seconds==12.5f&&meta->order==20);
    r.step(5);
    NX_EXPECT(r.screens.depth()==3&&strcmp(r.screens.current(),"level")==0&&r.screens.count()==2);
    NX_EXPECT(strcmp(r.services.save->get("level","missing"),"entered")==0);
    r.screens.push("main");r.step(1);NX_EXPECT(strcmp(r.screens.current(),"level")==0);
    r.screens.home();r.step(1);NX_EXPECT(r.screens.depth()==2&&strcmp(r.screens.current(),"Screen")==0);
    r.screens.pop();r.step(1);NX_EXPECT(r.screens.depth()==2);
    r.screens.stopPreview();
    NX_EXPECT(r.screens.depth()==1&&r.services.save==&r.save&&strcmp(r.screens.current(),"main")==0);
    NX_EXPECT(strcmp(r.save.get("level","missing"),"missing")==0);
}
#endif

NX_TEST(nativeBlueprintProjectExportRunsWithoutStudio)
{
    BlueprintDocument doc;doc.create();std::string error;
    const bool authored=doc.addScreen("level",error)&&
        doc.addNode(0,"api:Screens:Screens::push:string",0,0,error)&&doc.setInputValue(0,1,"id","level",error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(6,"api:Save:Save::set:string,string",0,0,error)&&doc.setInputValue(6,1,"key","export_level",error)&&
        doc.setInputValue(6,1,"value","entered",error)&&doc.connect(6,0,"then",1,"in",error);
    std::vector<BlueprintScreenOutput> output;
    NX_EXPECT(authored&&compileBlueprintProject(doc,output,error));if(output.size()!=2)return;
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    for(const auto& screen:output)
    {
        r.platform.files["project/"+screen.id+"/main.as"]=screen.source;
        r.platform.files["project/"+screen.id+"/screen.json"]=screen.manifest;
    }
    NX_EXPECT(r.screens.init(r.services,"project","Screen"));
    r.step(5);
    NX_EXPECT(r.screens.depth()==2&&strcmp(r.screens.current(),"level")==0);
    NX_EXPECT(strcmp(r.save.get("export_level","missing"),"entered")==0);
}

NX_TEST(nativeGeneratedBehaviourAttachesAndRunsInOriginalWorld)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool authored=doc.addBehaviour("Spinner",error)&&
        doc.addNode(0,"api:Scene:Scene::spawn:Vec2",0,0,error)&&doc.addNode(0,"make:Vec2",0,0,error)&&
        doc.setInputValue(0,2,"x","0",error)&&doc.setInputValue(0,2,"y","0",error)&&doc.connect(0,2,"result",1,"position",error)&&
        doc.addNode(0,"attach:behaviour",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&doc.connect(0,1,"then",3,"in",error)&&
        doc.connect(0,1,"result",3,"target",error)&&
        doc.addNode(6,"api:Save:Save::set:string,string",0,0,error)&&doc.setInputValue(6,1,"key","native_behaviour",error)&&
        doc.setInputValue(6,1,"value","started",error)&&doc.connect(6,0,"then",1,"in",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(authored);if(!authored)return;
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/behaviour/screen.json"]="{\"title\":\"Behaviour\"}";
    r.platform.files["showcase/behaviour/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","behaviour")){NX_EXPECT(false);return;}
    r.step(5);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("native_behaviour","missing"),"started")==0);
}

NX_TEST(nativeBehaviourStateAndCollisionValuesArePerEntity)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addBehaviour("Counter",error);
    // start: increment the instance field; check that every instance begins at one.
    auto add=[&](size_t g,const char* kind){ok=ok&&doc.addNode(g,kind,0,0,error);};
    auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in)
    {ok=ok&&doc.connect(g,a,out,b,in,error);};
    auto input=[&](size_t g,size_t n,const char* pin,const char* value)
    {ok=ok&&doc.setInputValue(g,n,pin,value,error);};
    add(6,"var:get:int");add(6,"add:int");add(6,"var:set:int");
    add(6,"equal:int");add(6,"branch");add(6,"event:entity");
    add(6,"api:Entity:get_name:Entity@");add(6,"api:Save:Save::set:string,string");
    wire(6,1,"value",2,"a");input(6,2,"b","1");wire(6,2,"result",3,"value");
    wire(6,0,"then",3,"in");wire(6,3,"then",5,"in");
    wire(6,1,"value",4,"a");input(6,4,"b","1");wire(6,4,"result",5,"condition");
    wire(6,6,"value",7,"target");wire(6,7,"result",8,"key");
    wire(6,5,"true",8,"in");input(6,8,"value","started");
    // onHit: store the owning entity name under the collision partner's name.
    add(8,"event:entity");add(8,"event:other");
    add(8,"api:Entity:get_name:Entity@");add(8,"api:Entity:get_name:Entity@");
    add(8,"api:Save:Save::set:string,string");
    wire(8,1,"value",3,"target");wire(8,2,"value",4,"target");
    wire(8,4,"result",5,"key");wire(8,3,"result",5,"value");wire(8,0,"then",5,"in");
    NX_EXPECT(ok&&compileBlueprint(doc,source,error));if(!ok||source.empty())return;
    source+=R"(
        void setup() {
            Entity@ a = Scene::spawn(Vec2(0,0));
            a.name = "first";
            a.circle(10, 1, 1 << 2);
            a.add(BP_Behaviour_Counter());
            Entity@ b = Scene::spawn(Vec2(100,0));
            b.name = "second";
            b.circle(10, 1, 1 << 2);
            b.add(BP_Behaviour_Counter());
            Entity@ c = Scene::spawn(Vec2(0,0));
            c.name = "partner_a";
            c.circle(10, 2, 0);
            Entity@ d = Scene::spawn(Vec2(100,0));
            d.name = "partner_b";
            d.circle(10, 2, 0);
        }
    )";
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    World world(r.assets,r.host,"blueprint",64,32);world.space().init(&r.solids,&r.audio);
    r.services.world=&world;
    if(!compile(r.host,source.c_str())){NX_EXPECT(false);r.services.world=nullptr;return;}
    NX_EXPECT(r.host.call(r.host.find("blueprint","void setup()")));
    NX_EXPECT(world.update(1.0f/60));NX_EXPECT(world.update(1.0f/60));
    NX_EXPECT(strcmp(r.save.get("first","missing"),"started")==0);
    NX_EXPECT(strcmp(r.save.get("second","missing"),"started")==0);
    NX_EXPECT(strcmp(r.save.get("partner_a","missing"),"first")==0);
    NX_EXPECT(strcmp(r.save.get("partner_b","missing"),"second")==0);
    r.services.world=nullptr;
}

NX_TEST(nativeTypedFunctionCallsExecuteThroughAngelScript)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addFunction("Join",error)&&doc.editFunctionSignature(6,"string(a:string, b:string)",error);
    auto add=[&](size_t g,const char* kind){ok=ok&&doc.addNode(g,kind,0,0,error);};
    auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){ok=ok&&doc.connect(g,a,out,b,in,error);};
    auto input=[&](size_t g,size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(g,n,pin,value,error);};
    add(6,"add:string");add(6,"return:function");
    wire(6,0,"arg_a",1,"a");wire(6,0,"arg_b",1,"b");wire(6,0,"then",2,"in");wire(6,1,"result",2,"value");
    add(0,"call:function");add(0,"api:Save:Save::set:string,string");
    input(0,1,"arg_a","hello ");input(0,1,"arg_b","world");input(0,2,"key","function_result");
    wire(0,0,"then",1,"in");wire(0,1,"then",2,"in");wire(0,1,"result",2,"value");
    NX_EXPECT(ok&&compileBlueprint(doc,source,error));if(!ok||source.empty())return;
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/functions/screen.json"]="{\"title\":\"Functions\"}";
    r.platform.files["showcase/functions/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","functions")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("function_result","missing"),"hello world")==0);
}

NX_TEST(nativeFunctionEarlyReturnAndBranchContinuationExecuteCorrectly)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addFunction("Choose",error)&&doc.editFunctionSignature(6,"int(flag:bool)",error);
    auto add=[&](const char* kind){ok=ok&&doc.addNode(6,kind,0,0,error);};
    auto wire=[&](size_t a,const char* out,size_t b,const char* in){ok=ok&&doc.connect(6,a,out,b,in,error);};
    add("branch");add("return:function");add("return:function");
    wire(0,"then",1,"in");wire(0,"arg_flag",1,"condition");
    wire(1,"true",2,"in");wire(1,"then",3,"in");
    ok=ok&&doc.setInputValue(6,2,"value","7",error)&&doc.setInputValue(6,3,"value","8",error);
    NX_EXPECT(ok&&compileBlueprint(doc,source,error));if(!ok||source.empty())return;
    source+=R"(
        void check() {
            BP_NativeScreen screen;
            Save::set("branch_true", screen.bp_fn_Choose(true)==7?"yes":"no");
            Save::set("branch_false", screen.bp_fn_Choose(false)==8?"yes":"no");
        }
    )";
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    if(!compile(r.host,source.c_str())){NX_EXPECT(false);return;}
    NX_EXPECT(r.host.call(r.host.find("blueprint","void check()")));
    NX_EXPECT(strcmp(r.save.get("branch_true","missing"),"yes")==0);
    NX_EXPECT(strcmp(r.save.get("branch_false","missing"),"yes")==0);
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeProjectAssetsAreCopiedWithoutChangingOriginals)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    std::string root,clone,error;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,root,error));
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,clone,error));
    r.platform.files["own/scene.json"]="{\"scene\":[]}";
    NX_EXPECT(blueprintImportAsset(r.platform,root,"Screen","scene.json",error));
    NX_EXPECT(!blueprintImportAsset(r.platform,root,"Screen","scene.json",error));
    NX_EXPECT(!blueprintImportAsset(r.platform,root,"Screen","../scene.json",error));
    const auto base="own/"+root+"/Screen/asset/";
    const std::string binary("a\0b",3);
    r.platform.files[base+"model/mesh.glb"]=binary;
    std::vector<std::string> files;
    NX_EXPECT(blueprintListAssets(r.platform,root,"Screen",files,error)&&files.size()==2);
    NX_EXPECT(blueprintCopyAssets(r.platform,root,clone,"Screen",error));
    NX_EXPECT(r.platform.files["own/"+clone+"/Screen/asset/model/mesh.glb"]==binary);
    NX_EXPECT(r.platform.files["own/"+clone+"/Screen/asset/scene.json"]=="{\"scene\":[]}");
    NX_EXPECT(r.platform.files["own/scene.json"]=="{\"scene\":[]}");
    NX_EXPECT(!blueprintCopyAssets(r.platform,root,clone,"Screen",error));
}
NX_TEST(nativeAudioSynthesisProducesPlayablePortableWav)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintTone tone;std::string wav,again,error,relative;
    for(unsigned wave=0;wave<5;++wave)
    {
        tone.wave=wave;NX_EXPECT(blueprintToneWave(tone,wav,error));
        NX_EXPECT(blueprintToneWave(tone,again,error)&&again==wav);
        auto* sound=loadSound(reinterpret_cast<const u8*>(wav.data()),wav.size());
        NX_EXPECT(sound!=nullptr);if(!sound)return;
        NX_EXPECT(sound->rate==tone.rate&&sound->channels==1&&sound->frames==13230);
        PlayOptions options;
        const auto voice=r.audio.playOwn(*sound,sound,[](void* owner){freeSound(static_cast<SoundData*>(owner));},options);
        NX_EXPECT(static_cast<bool>(voice));if(!voice){freeSound(sound);return;}
        r.step(45);NX_EXPECT(!r.audio.playing(voice));
    }
    NX_EXPECT(wav.size()>48&&wav[44]==0&&wav[45]==0&&wav[wav.size()-1]==0&&wav[wav.size()-2]==0);
    tone.seconds=0;NX_EXPECT(!blueprintToneWave(tone,again,error));tone.seconds=0.6f;
    BlueprintDocument doc;doc.create();
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    NX_EXPECT(blueprintSaveTone(r.platform,doc.assetRoot,"Screen",tone,relative,error)&&relative=="sound/synth-1.wav");
    NX_EXPECT(blueprintSaveTone(r.platform,doc.assetRoot,"Screen",tone,relative,error)&&relative=="sound/synth-2.wav");
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"tone.bp.zip",error));
    BlueprintDocument restored;NX_EXPECT(blueprintImportPackage(r.platform,"tone.bp.zip",restored,error));
    NX_EXPECT(r.platform.files["own/"+restored.assetRoot+"/Screen/asset/sound/synth-1.wav"]==wav);
}
NX_TEST(nativeAudioEffectsAndPresetRoundTrip)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintTone tone;std::string dry,wet,again,error,relative;
    NX_EXPECT(blueprintToneWave(tone,dry,error));
    tone.channels=2;tone.effects.reverb=0.4f;tone.effects.echo=0.5f;tone.effects.distortion=0.3f;
    tone.effects.chorus=0.2f;tone.effects.flanger=0.1f;tone.effects.low=-3;
    tone.tail=0.5f;tone.frequency=437.12345f;tone.effects.chorusRate=1.2345678f;
    NX_EXPECT(blueprintToneWave(tone,wet,error));
    NX_EXPECT(blueprintToneWave(tone,again,error)&&again==wet&&wet!=dry);
    auto* sound=loadSound(reinterpret_cast<const u8*>(wet.data()),wet.size());
    NX_EXPECT(sound!=nullptr);if(!sound)return;
    NX_EXPECT(sound->channels==2&&sound->rate==22050&&sound->frames==24255);
    freeSound(sound);
    NX_EXPECT(r.audio.effects(Bus::Effects).reverb==0&&r.audio.effects(Bus::Effects).echo==0);
    BlueprintDocument doc;doc.create();
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    NX_EXPECT(blueprintSaveTonePreset(r.platform,doc.assetRoot,"Screen",tone,relative,error));
    BlueprintTone loaded;NX_EXPECT(blueprintLoadTonePreset(r.platform,doc.assetRoot,"Screen",relative,loaded,error));
    NX_EXPECT(loaded.frequency==tone.frequency&&loaded.effects.chorusRate==tone.effects.chorusRate);
    NX_EXPECT(blueprintToneWave(loaded,again,error)&&again==wet);
    NX_EXPECT(!blueprintLoadTonePreset(r.platform,doc.assetRoot,"Screen","sound/../bad.bptone.json",loaded,error));
    NX_EXPECT(loaded.channels==2);
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"preset.bp.zip",error));
    BlueprintDocument restored;NX_EXPECT(blueprintImportPackage(r.platform,"preset.bp.zip",restored,error));
    NX_EXPECT(blueprintLoadTonePreset(r.platform,restored.assetRoot,"Screen",relative,loaded,error));
    NX_EXPECT(blueprintToneWave(loaded,again,error)&&again==wet);
    tone.effects.echoFeedback=1.1f;NX_EXPECT(!blueprintToneWave(tone,again,error));
    tone.effects.echoFeedback=0.4f;tone.channels=0;NX_EXPECT(!blueprintToneWave(tone,again,error));
}
NX_TEST(nativeFirstPersonTemplateCompilesAndRuns)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintDocument doc;std::string source,error,bytes;
    if(!blueprintProjectTemplate("first-person",doc,error)||!compileBlueprint(doc,source,error)||!doc.serialize(bytes,error))
    {NX_ERROR("First-person template: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(doc.graphs.size()==20&&source.find("bp_player_motion(")!=std::string::npos);
    for(const auto& g:doc.graphs)NX_EXPECT(!g.comments.empty());
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    NX_EXPECT(blueprintStageTemplateMedia(r.platform,doc.assetRoot,"first-person",error));
    NX_EXPECT(r.platform.files.count("own/"+doc.assetRoot+"/_global/model/studio-viewmodel.glb")==1);
    r.platform.files["project/main/screen.json"]="{\"title\":\"First person\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(120);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(r.services.world!=nullptr);if(!r.services.world)return;
    // Exercise real inputs and check the actual native world's state.
    World& world=*r.services.world;
    const u32 hero=world.findNamed("Player"),marker=world.findNamed("Orange marker");
    NX_EXPECT(hero&&marker);if(!hero||!marker)return;
    NX_EXPECT(world.findNamed("Training blaster")&&world.findNamed("Range target A")&&world.findNamed("Traversal platform"));
    NX_EXPECT(source.find("Space::pick(")!=std::string::npos&&source.find("bp_fn_UpdateWeapon(")!=std::string::npos&&source.find("bp_fn_UpdateWeaponState(")!=std::string::npos);
    NX_EXPECT(source.find("Input::padTriggers(")!=std::string::npos);
    r.platform.state.keys[static_cast<size_t>(Key::F)]=true;r.step(6);r.platform.state.keys[static_cast<size_t>(Key::F)]=false;r.step(2);
    const auto* hitAppearance=world.space().getAppearance(marker);NX_EXPECT(hitAppearance&&hitAppearance->color.g>hitAppearance->color.r);
    const auto* shape=world.space().getCollider(hero);
    const auto* appearance=world.space().getAppearance(hero);
    NX_EXPECT(shape&&appearance&&appearance->model&&world.space().getCollider(marker));
    const auto* obstacleShape=world.space().getCollider(marker);NX_EXPECT(obstacleShape&&obstacleShape->wall&&std::abs(obstacleShape->half.x-0.8f)<0.01f);
    const auto* spatial=world.space().getSpatial(hero);
    NX_EXPECT(spatial);if(!spatial)return;
    const Vec3 start=spatial->place;
    r.platform.state.keys[static_cast<size_t>(Key::W)]=true;
    r.step(45);
    r.platform.state.keys[static_cast<size_t>(Key::W)]=false;
    r.step(10);
    NX_EXPECT(!r.screens.failed()&&world.space().getSpatial(hero)->place.z<start.z-0.2f);
    const float beforeJump=world.space().getSpatial(hero)->place.y;
    r.platform.state.keys[static_cast<size_t>(Key::Space)]=true;
    r.step(10);
    r.platform.state.keys[static_cast<size_t>(Key::Space)]=false;
    NX_EXPECT(!r.screens.failed()&&world.space().getSpatial(hero)->place.y>beforeJump+0.1f);
    r.step(100);
    NX_EXPECT(std::abs(world.space().getSpatial(hero)->place.y-beforeJump)<0.2f);
    const auto eye=world.space().cameraPlace();
    NX_EXPECT(std::abs(eye.y-world.space().getSpatial(hero)->place.y-1.55f)<0.2f);
    r.platform.state.keys[static_cast<size_t>(Key::W)]=true;r.step(180);r.platform.state.keys[static_cast<size_t>(Key::W)]=false;r.step(10);
    const auto stopped=world.space().getSpatial(hero)->place;NX_EXPECT(stopped.z<-4.5f&&stopped.z>-6.1f);
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"first-person.bp.zip",error));
    BlueprintDocument restored;
    NX_EXPECT(blueprintImportPackage(r.platform,"first-person.bp.zip",restored,error));
    NX_EXPECT(compileBlueprint(restored,source,error));
}
NX_TEST(nativeStaticLightmapRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool built=doc.createPlacedPrimitive("Screen","plane","0,0,0",id,error)&&
        doc.setSceneLighting("Screen","bakeResolution","16",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(built);if(!built)return;
    r.platform.files["project/main/screen.json"]="{\"title\":\"Baked\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}r.step(10);
    NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;const auto entity=world.findNamed("Plane");NX_EXPECT(entity);if(!entity)return;
    const auto* a=world.space().getAppearance(entity);
    NX_EXPECT(a&&a->bakedLightmap&&a->bakedLightmap->ready&&a->bakedLightmap->width==16&&a->bakedLightmap->height==16);
}
NX_TEST(nativeTexturedLightmapMesh)
{
    u8 pixels[16*16*4]={};
    for(u32 y=0;y<16;++y)for(u32 x=0;x<16;++x)
    {
        const u32 at=(y*16+x)*4;
        pixels[at]=static_cast<u8>(x*16);pixels[at+1]=static_cast<u8>(y*16);pixels[at+2]=128;pixels[at+3]=255;
    }
    MeshData mesh;
    NX_EXPECT(!bakedSurfaceMesh(pixels,8,mesh));
    if(!bakedSurfaceMesh(pixels,16,mesh)){NX_EXPECT(false);return;}
    NX_EXPECT(mesh.vertices.count()==81&&mesh.indices.count()==384);
    const auto& first=mesh.vertices[0];const auto& middle=mesh.vertices[40];const auto& last=mesh.vertices[80];
    NX_EXPECT(first.u==0&&first.v==0&&first.x==-0.5f&&first.z==-0.5f&&first.r==0&&first.g==0);
    NX_EXPECT(middle.u==0.5f&&middle.v==0.5f&&middle.r==120&&middle.g==120&&middle.b==128&&middle.a==255);
    NX_EXPECT(last.u==1&&last.v==1&&last.x==0.5f&&last.z==0.5f&&last.r==240&&last.g==240);
    NX_EXPECT(mesh.indices[0]==0&&mesh.indices[1]==9&&mesh.indices[2]==10);
}
NX_TEST(nativeImportedMeshIndirectEmitters)
{
    ModelData model;auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({2,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,2},{0,1,0},white,0,1);
    mesh.vertex({4,0,0},{0,1,0},white,0,0);
    mesh.vertex({5,0,0},{0,1,0},white,1,0);
    mesh.vertex({4,0,1},{0,1,0},white,0,1);
    mesh.triangle(0,1,2);mesh.triangle(3,4,5);
    ModelPart part{};part.first[0]=0;part.count[0]=6;part.color={1,.5f,.25f,1};part.rough=1;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    model.parts.push(part);
    bakedIndirect::Patch patches[2]={};
    const Mat4 world=Mat4::scale({2,1,3});
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{.5f,1,1},patches,2)==2);
    NX_EXPECT(fabsf(patches[0].area-12)<.0001f&&fabsf(patches[1].area-3)<.0001f);
    NX_EXPECT(patches[0].normal.y>.99f&&patches[0].colour.x==.5f&&patches[0].colour.y==.5f);
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,1)==1&&patches[0].area>11.9f);
    model.parts[0].texture=0;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,2)==0);
    // CPU texture data is borrowed only for this test; clear it before
    // destruction so the importer does not free stack storage.
    u8 rgba[]={128,64,255,255};
    ModelTexture texture{};texture.pixels=rgba;texture.width=texture.height=1;
    if(!model.textures.push(texture)){NX_EXPECT(false);return;}
    Vec3 emission[2]={};
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,2,emission)==2);
    NX_EXPECT(fabsf(patches[0].colour.x-.2158605f)<.0001f&&fabsf(patches[0].colour.y-.0256347f)<.0001f);
    NX_EXPECT(emission[0]==Vec3());
    model.parts[0].emissive={1,.5f,0,1};model.parts[0].emissiveMap=0;model.parts[0].glow=1;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,2,emission)==2);
    NX_EXPECT(fabsf(emission[0].x-.2158605f)<.0001f&&fabsf(emission[0].y-.0256347f)<.0001f&&emission[0].z==0);
    rgba[3]=128;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,2,emission)==0);
    model.textures[0].pixels=nullptr;
    model.parts[0].texture=-1;model.parts[0].see=true;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,2)==0);
}
NX_TEST(nativeMappedDiffuseEmitters)
{
    ModelData model;auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({2,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,2},{0,1,0},white,0,1);
    mesh.triangle(0,1,2);
    ModelPart part{};part.count[0]=3;part.color=white;part.rough=1;part.metal=1;
    part.texture=0;part.materialMap=1;part.normalMap=part.emissiveMap=part.occlusionMap=-1;
    if(!model.parts.push(part)){NX_EXPECT(false);return;}
    u8 base[]={255,0,0,255,0,255,0,255};
    u8 material[]={255,255,0,0,0,255,255,0};
    ModelTexture texture{};texture.pixels=base;texture.width=2;texture.height=1;
    if(!model.textures.push(texture)){NX_EXPECT(false);return;}
    texture.pixels=material;
    if(!model.textures.push(texture)){model.textures[0].pixels=nullptr;NX_EXPECT(false);return;}
    const Mat4 world=Mat4::scale({1,1,1});
    bakedIndirect::Patch patch[1]={};Vec3 emission[1]={};
    // Three samples hit red dielectric, one hits green metal. Averaging
    // colour and metallic separately would incorrectly bounce green.
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patch,1,emission)==1);
    NX_EXPECT(fabsf(patch[0].colour.x-.75f)<.0001f&&patch[0].colour.y==0);
    material[2]=128;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patch,1,emission)==1);
    NX_EXPECT(fabsf(patch[0].colour.x-.75f*127.f/255.f)<.0001f);
    material[1]=64;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patch,1,emission)==0);
    model.parts[0].emissive={.5f,0,0,1};model.parts[0].glow=1;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patch,1,emission)==1);
    NX_EXPECT(patch[0].colour==Vec3()&&emission[0].x==.5f);
    model.parts[0].materialMap=2;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patch,1,emission)==1);
    NX_EXPECT(patch[0].colour==Vec3()&&emission[0].x==.5f);
    base[3]=128;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patch,1,emission)==0);
    model.textures[0].pixels=nullptr;model.textures[1].pixels=nullptr;
}
NX_TEST(nativeAdaptiveEmitterTextureSampling)
{
    ModelData model;
    u8 rgba[]={0,0,0,255,0,0,0,255,0,0,0,255,255,0,0,255};
    ModelTexture texture{};texture.pixels=rgba;texture.width=4;texture.height=1;
    if(!model.textures.push(texture)){NX_EXPECT(false);return;}
    const Vec2 uv[3]={{0,0},{1,0},{0,1}};
    const Vec2 shifted[3]={{-1,0},{0,0},{-1,1}};
    const Vec2 repeat[3]={{0,0},{3,0},{0,1}};
    NX_EXPECT(ModelBake::emitterGrid(model,uv,0,-1,-1)==4);
    NX_EXPECT(ModelBake::emitterGrid(model,repeat,0,-1,-1)==8);
    NX_EXPECT(ModelBake::emitterGrid(model,uv,-1,-1,-1)==0);
    Vec3 colour{};
    NX_EXPECT(ModelBake::emitterTexture(model,0,uv,colour,true,0)&&colour==Vec3());
    // The narrow final stripe is missed by the old four probes. Its
    // exact area in the triangular UV domain is 1/16.
    NX_EXPECT(ModelBake::emitterTexture(model,0,uv,colour,true,4)&&fabsf(colour.x-.0625f)<.0001f);
    NX_EXPECT(ModelBake::emitterTexture(model,0,shifted,colour,true,4)&&fabsf(colour.x-.0625f)<.0001f);
    rgba[15]=128;
    NX_EXPECT(!ModelBake::emitterTexture(model,0,uv,colour,true,4));
    NX_EXPECT(ModelBake::emitterTexture(model,0,uv,colour,false,4)&&fabsf(colour.x-.0625f)<.0001f);
    for(u32 grid:{0u,4u,8u})
    {
        u32 count=0;float weight=0;Vec2 centroid{};
        NX_EXPECT(ModelBake::emitterSamples(uv,grid,[&](Vec2 p,float w)
        {++count;weight+=w;centroid=centroid+p*w;return true;}));
        NX_EXPECT(count==(grid?grid*grid:4u)&&fabsf(weight-1)<.0001f);
        NX_EXPECT(fabsf(centroid.x-1.f/3.f)<.0001f&&fabsf(centroid.y-1.f/3.f)<.0001f);
    }
    // The material map uses the same refined samples as its base.
    ModelPart part{};part.texture=-1;part.materialMap=0;part.rough=1;part.metal=1;
    for(u32 i=0;i<4;++i){rgba[i*4+1]=i==3?255:0;rgba[i*4+2]=0;}
    NX_EXPECT(ModelBake::emitterMappedDiffuse(model,part,uv,colour,4)&&fabsf(colour.x-.0625f)<.0001f&&fabsf(colour.y-.0625f)<.0001f);
    model.textures[0].pixels=nullptr;
}
NX_TEST(nativeImportedReceiverProbes)
{
    ModelData model;auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({2,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,2},{0,1,0},white,0,1);
    mesh.vertex({10,0,0},{0,1,0},white,0,0);
    mesh.vertex({12,0,0},{0,1,0},white,1,0);
    mesh.vertex({10,0,2},{0,1,0},white,0,1);
    mesh.vertex({10,0,0},{1,0,0},white,0,0);
    mesh.vertex({10,2,0},{1,0,0},white,1,0);
    mesh.vertex({10,0,2},{1,0,0},white,0,1);
    mesh.triangle(0,1,2);mesh.triangle(3,4,5);mesh.triangle(6,7,8);
    ModelPart part{};part.count[0]=9;part.color=white;part.rough=1;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    if(!model.parts.push(part)){NX_EXPECT(false);return;}
    model.low={0,0,0};model.high={12,2,2};
    bakedIndirect::ReceiverProbe probes[ModelBake::maxReceiverProbes]={};
    const Mat4 world=Mat4::scale({2,3,4});
    const u32 count=ModelBake::receiverProbes(model,world,probes,ModelBake::maxReceiverProbes);
    NX_EXPECT(count==3);
    bool left=false,right=false,wall=false;
    for(u32 i=0;i<count;++i)
    {
        const auto& p=probes[i];
        if(p.normal.y>.99f&&fabsf(p.place.y-.005f)<.0001f)
        {
            left=left||fabsf(p.place.x-4.f/3.f)<.0001f;
            right=right||fabsf(p.place.x-64.f/3.f)<.0001f;
        }
        wall=wall||(p.normal.x>.99f&&fabsf(p.place.x-20.005f)<.0001f);
    }
    NX_EXPECT(left&&right&&wall);
    const bakedIndirect::Patch nearPatch={{64.f/3.f,1,8.f/3.f},{0,-1,0},{.3f,0,0},1};
    const bakedIndirect::Patch farPatch={{0,1,0},{0,-1,0},{.5f,0,0},1};
    const auto visible=[](const bakedIndirect::ReceiverProbe&,Vec3,float){return true;};
    NX_EXPECT(bakedIndirect::receiverPriority(nearPatch,{},probes,count,visible)>
        bakedIndirect::receiverPriority(farPatch,{},probes,count,visible));
    NX_EXPECT(ModelBake::receiverProbes(model,world,probes,1)==1);
    model.parts[0].see=true;
    NX_EXPECT(ModelBake::receiverProbes(model,world,probes,ModelBake::maxReceiverProbes)==0);
}
NX_TEST(nativeReceiverSelfOcclusionPriority)
{
    ModelData model;auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    // Floor probe below an overhang on the same imported model.
    mesh.vertex({-1,0,-1},{0,1,0},white,0,0);
    mesh.vertex({1,0,-1},{0,1,0},white,1,0);
    mesh.vertex({0,0,2},{0,1,0},white,0,1);
    mesh.vertex({-1,1,-1},{0,-1,0},white,0,0);
    mesh.vertex({1,1,-1},{0,-1,0},white,1,0);
    mesh.vertex({0,1,2},{0,-1,0},white,0,1);
    mesh.triangle(0,1,2);mesh.triangle(3,4,5);
    ModelPart part{};part.count[0]=6;part.color=white;part.rough=1;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    if(!model.parts.push(part)){NX_EXPECT(false);return;}
    model.low={-1,0,-1};model.high={1,1,2};
    const Mat4 world=Mat4::scale({1,1,1});
    bakedIndirect::ReceiverProbe probes[ModelBake::maxReceiverProbes]={};
    const u32 count=ModelBake::receiverProbes(model,world,probes,ModelBake::maxReceiverProbes);
    NX_EXPECT(count==2);
    bakedIndirect::ReceiverProbe floor{};
    bool found=false;
    for(u32 i=0;i<count;++i)if(probes[i].normal.y>.99f){floor=probes[i];found=true;}
    NX_EXPECT(found&&floor.source==0);
    if(!found)return;
    MeshBakeOcclusion self;
    const bool built=self.build(mesh,model.parts.begin(),model.parts.count(),world);
    NX_EXPECT(built);if(!built)return;
    const bakedIndirect::Patch blocked={{0,2,0},{0,-1,0},{.5f,0,0},1};
    const bakedIndirect::Patch open={{0,.5f,0},{0,-1,0},{.2f,0,0},1};
    const auto visible=[](const bakedIndirect::ReceiverProbe&,Vec3,float){return true;};
    const auto selfVisible=[&](const bakedIndirect::ReceiverProbe& probe,Vec3 way,float distance)
    {return !self.blocked(probe.place,way,distance-.005f,probe.source);};
    const float unobstructed=bakedIndirect::receiverPriority(blocked,{},&floor,1,visible);
    const float obstructed=bakedIndirect::receiverPriority(blocked,{},&floor,1,selfVisible);
    NX_EXPECT(obstructed>0&&obstructed<unobstructed);
    NX_EXPECT(bakedIndirect::receiverPriority(open,{},&floor,1,selfVisible)>
        obstructed);
    NX_EXPECT(!self.blocked(floor.place,{0,1,0},.5f,floor.source));
    NX_EXPECT(self.blocked(floor.place,{0,1,0},2.f,floor.source));
}
NX_TEST(nativePlanarEmitterAggregation)
{
    ModelData model;auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({2,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,2},{0,1,0},white,0,1);
    mesh.vertex({2,0,2},{0,1,0},white,1,1);
    mesh.vertex({2,2,0},{1,0,0},white,0,1);
    mesh.triangle(0,1,2);mesh.triangle(1,3,2);mesh.triangle(1,4,3);
    ModelPart part{};part.count[0]=9;part.color=white;part.rough=1;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    if(!model.parts.push(part)){NX_EXPECT(false);return;}
    model.low={0,0,0};model.high={2,2,2};
    const Mat4 world=Mat4::scale({2,1,3});
    bakedIndirect::Patch patches[6]={};u32 sources[6]={};
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,6,nullptr,sources)==3);
    bakedIndirect::EmitterSamples samples[6]={};
    const u32 merged=ModelBake::indirectEmitters(model,world,{1,1,1},patches,6,nullptr,sources,true,samples);
    NX_EXPECT(merged==2);
    if(merged!=2)return;
    NX_EXPECT(fabsf(patches[0].area-24.f)<.0001f&&patches[0].normal.y>.99f);
    NX_EXPECT(sources[0]<2&&sources[1]==2&&fabsf(patches[1].area-6.f)<.0001f);
    NX_EXPECT(samples[0].count==2&&samples[1].count==0);
    NX_EXPECT(samples[0].points[0].source==0&&samples[0].points[1].source==1);
    NX_EXPECT(fabsf(samples[0].points[0].area-12.f)<.0001f&&fabsf(samples[0].points[1].area-12.f)<.0001f);
    const auto seed=bakedIndirect::seedRadiance(patches[0],{1,1,1},{0,.2f,0},.5f,sources[0],samples[0],
        [](Vec3,Vec3,unsigned triangle){return triangle==0?Vec3(1,0,0):Vec3{};});
    NX_EXPECT(fabsf(seed.x-.25f)<.0001f&&fabsf(seed.y-.1f)<.0001f);
    NX_EXPECT(fabsf(patches[0].place.y-.01f)<.0001f);
    // The representative must be an actual member centroid, not a
    // point floating between unrelated surfaces.
    NX_EXPECT(fabsf(patches[0].place.x-4.f/3.f)<.0001f||fabsf(patches[0].place.x-8.f/3.f)<.0001f);
    model.parts[0].normalMap=0;
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,6,nullptr,sources,true)==3);
}
NX_TEST(nativeDiverseImportedEmitters)
{
    ModelData model;auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    // A dense cluster of large faces on one side of the model previously
    // filled every slot, excluding a smaller remote floor and wall.
    for(u32 face=0;face<12;++face)
    {
        const float x=static_cast<float>(face)*.1f;
        mesh.vertex({x,0,0},{0,1,0},white,0,0);
        mesh.vertex({x+2,0,0},{0,1,0},white,1,0);
        mesh.vertex({x,0,2},{0,1,0},white,0,1);
        mesh.triangle(static_cast<u16>(face*3),static_cast<u16>(face*3+1),static_cast<u16>(face*3+2));
    }
    mesh.vertex({10,0,0},{0,1,0},white,0,0);
    mesh.vertex({11,0,0},{0,1,0},white,1,0);
    mesh.vertex({10,0,1},{0,1,0},white,0,1);
    mesh.vertex({10,0,0},{1,0,0},white,0,0);
    mesh.vertex({10,1,0},{1,0,0},white,1,0);
    mesh.vertex({10,0,1},{1,0,0},white,0,1);
    mesh.triangle(36,37,38);mesh.triangle(39,40,41);
    ModelPart part{};part.count[0]=42;part.color=white;part.rough=1;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    if(!model.parts.push(part)){NX_EXPECT(false);return;}
    model.low={0,0,0};model.high={11,1,2};
    const Mat4 world=Mat4::scale({1,1,1});
    bakedIndirect::Patch patches[8]={};u32 ids[8]={},repeat[8]={};
    const u32 count=ModelBake::indirectEmitters(model,world,{1,1,1},patches,8,nullptr,ids);
    NX_EXPECT(count==8);
    bool floor=false,wall=false;
    for(u32 i=0;i<count;++i)
    {
        floor=floor||ids[i]==12;wall=wall||ids[i]==13;
        for(u32 j=0;j<i;++j)NX_EXPECT(ids[i]!=ids[j]);
        if(ids[i]>=12)NX_EXPECT(fabsf(patches[i].area-.5f)<.0001f);
    }
    NX_EXPECT(floor&&wall&&ids[0]==0);
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,8,nullptr,repeat)==count);
    for(u32 i=0;i<count;++i)NX_EXPECT(ids[i]==repeat[i]);
    NX_EXPECT(ModelBake::indirectEmitters(model,world,{1,1,1},patches,1,nullptr,ids)==1&&ids[0]==0);
}
NX_TEST(nativeIndirectEmitterPriority)
{
    ModelData model;auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({4,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,4},{0,1,0},white,0,1);
    mesh.vertex({6,0,0},{0,1,0},white,0,0);
    mesh.vertex({8,0,0},{0,1,0},white,1,0);
    mesh.vertex({6,0,2},{0,1,0},white,0,1);
    mesh.triangle(0,1,2);mesh.triangle(3,4,5);
    ModelPart dark{};dark.count[0]=3;dark.color={.01f,.01f,.01f,1};dark.rough=1;
    dark.texture=dark.normalMap=dark.materialMap=dark.emissiveMap=dark.occlusionMap=-1;
    ModelPart bright=dark;bright.first[0]=3;bright.color=white;bright.emissive={1,0,0,1};bright.glow=1;
    if(!model.parts.push(dark)||!model.parts.push(bright)){NX_EXPECT(false);return;}
    bakedIndirect::Patch patch[1]={};Vec3 glow[1]={};
    u32 sources[1]={~0u};
    NX_EXPECT(ModelBake::indirectEmitters(model,Mat4::scale({1,1,1}),{1,1,1},patch,1,glow,sources)==1);
    NX_EXPECT(patch[0].area==2&&glow[0].x==1&&patch[0].colour.x==1&&sources[0]==1);
    const bakedIndirect::Patch unlit={{},{0,1,0},{0,0,0},8},lit={{},{0,1,0},{.5f,0,0},2};
    NX_EXPECT(bakedIndirect::illuminatedPriority(lit,{.5f,.5f,.5f})>
        bakedIndirect::illuminatedPriority(unlit,{.5f,.5f,.5f}));
    const float scores[]={1,9,9,8,7,6,5,4,3,2};
    const unsigned owners[]={1,1,1,1,1,1,1,1,2,2};
    unsigned selected[bakedIndirect::maxPatches]={};
    NX_EXPECT(bakedIndirect::selectCandidates(scores,owners,10,2,selected)==2&&selected[0]==1&&selected[1]==2);
    NX_EXPECT(bakedIndirect::selectCandidates(scores,owners,10,24,selected)==8&&selected[5]==6&&selected[6]==8&&selected[7]==9);
    NX_EXPECT(bakedIndirect::selectCandidates(scores,owners,10,0,selected)==0);
}
NX_TEST(nativeLinearDiffuseTransportBudget)
{
    NX_EXPECT(ModelBake::emitterLinear(0)==0&&ModelBake::emitterLinear(255)==1);
    NX_EXPECT(fabsf(ModelBake::emitterLinear(10)-.00303527f)<.000001f);
    NX_EXPECT(fabsf(ModelBake::emitterLinear(128)-.2158605f)<.000001f);
    // Three very large facing patches would independently deliver nearly
    // three times the same radiance. The transport pass limits their sum.
    bakedIndirect::Patch patches[]={
        {{0,0,0},{0,1,0},{0,0,0},1},
        {{0,1,0},{0,-1,0},{.2f,.1f,0},1000},
        {{0,1,0},{0,-1,0},{.2f,.1f,0},1000},
        {{0,1,0},{0,-1,0},{.2f,.1f,0},1000}};
    const auto visible=[](unsigned,Vec3,float){return true;};
    const auto legacy=bakedIndirect::sample({0,0,0},{0,1,0},patches,4,visible);
    const auto bounded=bakedIndirect::sample({0,0,0},{0,1,0},patches,4,visible,nullptr,true);
    NX_EXPECT(legacy.x==.35f&&fabsf(bounded.x-.2f)<.0001f&&fabsf(bounded.y-.1f)<.0001f);
    const Vec3 reflectance[]={{.5f,.5f,.5f},{0,0,0},{0,0,0},{0,0,0}};
    bakedIndirect::accumulateBounces(patches,reflectance,4,2,
        [](unsigned,unsigned,Vec3,float){return true;});
    NX_EXPECT(fabsf(patches[0].colour.x-.1f)<.0001f&&fabsf(patches[0].colour.y-.05f)<.0001f);
}
NX_TEST(nativeSampledDiffuseTransport)
{
    using namespace bakedIndirect;
    const Patch seed[]={
        {{0,0,0},{0,1,0},{0,0,0},4},
        {{0,1,0},{0,-1,0},{.25f,0,0},4}};
    Patch patches[]={seed[0],seed[1]};
    const Vec3 reflectance[]={{.5f,.5f,.5f},{0,0,0}};
    const unsigned sources[]={1,3};
    EmitterSamples samples[2]={};
    samples[0].count=2;
    samples[0].points[0]={{0,0,0},{0,1,0},1,1};
    samples[0].points[1]={{0,0,0},{0,1,0},3,2};
    samples[1].count=2;
    samples[1].points[0]={{0,1,0},{0,-1,0},2,3};
    samples[1].points[1]={{0,1,0},{0,-1,0},2,4};
    unsigned rays=0;
    const auto visible=[&](unsigned,unsigned,const EmitterSample& receiver,const EmitterSample& emitter,Vec3,float)
    {++rays;return receiver.source==2&&emitter.source==3;};
    accumulateSampledBounces(patches,reflectance,2,2,sources,samples,visible);
    const float expected=.25f*.5f*.75f*2.f/(3.14159265f+2.f);
    NX_EXPECT(fabsf(patches[0].colour.x-expected)<.0001f);
    NX_EXPECT(patches[0].colour.y==0&&patches[1].colour.x==.25f&&rays==8);
    patches[0]=seed[0];patches[1]=seed[1];rays=0;
    accumulateSampledBounces(patches,reflectance,2,4,sources,samples,visible);
    NX_EXPECT(fabsf(patches[0].colour.x-expected)<.0001f&&rays==8);
    // Empty quadrature retains the legacy path exactly.
    samples[0].count=samples[1].count=0;
    patches[0]=seed[0];patches[1]=seed[1];
    Patch legacy[]={seed[0],seed[1]};
    accumulateBounces(legacy,reflectance,2,2,[](unsigned,unsigned,Vec3,float){return true;});
    accumulateSampledBounces(patches,reflectance,2,2,sources,samples,
        [](unsigned,unsigned,const EmitterSample&,const EmitterSample&,Vec3,float){return true;});
    NX_EXPECT(patches[0].colour==legacy[0].colour);
}
NX_TEST(nativeMultiBounceDiffuseTransfer)
{
    const bakedIndirect::Patch seed[]={
        {{0,0,0},{0,1,0},{.25f,0,0},4},
        {{0,1,0},{0,-1,0},{0,0,0},4}};
    const Vec3 reflectance[]={{.5f,.5f,.5f},{.5f,.5f,.5f}};
    const auto visible=[](unsigned,unsigned,Vec3,float){return true;};
    const auto blocked=[](unsigned,unsigned,Vec3,float){return false;};
    bakedIndirect::Patch patches[2]={seed[0],seed[1]};
    bakedIndirect::accumulateBounces(patches,reflectance,2,1,visible);
    NX_EXPECT(patches[1].colour.x==0);
    bakedIndirect::accumulateBounces(patches,reflectance,2,2,visible);
    NX_EXPECT(patches[1].colour.x>0&&patches[1].colour.y==0&&patches[0].colour.x==.25f);
    const float second=patches[1].colour.x;
    patches[0]=seed[0];patches[1]=seed[1];
    bakedIndirect::accumulateBounces(patches,reflectance,2,3,visible);
    NX_EXPECT(patches[0].colour.x>.25f&&patches[1].colour.x==second);
    patches[0]=seed[0];patches[1]=seed[1];
    bakedIndirect::accumulateBounces(patches,reflectance,2,4,blocked);
    NX_EXPECT(patches[0].colour.x==.25f&&patches[1].colour.x==0);
    patches[0]=seed[1];patches[1]=seed[0];
    bakedIndirect::accumulateBounces(patches,reflectance,2,2,visible);
    NX_EXPECT(patches[0].colour.x==second&&patches[1].colour.x==.25f);
    const Vec3 absorb[]={{.5f,.5f,.5f},{0,.5f,.5f}};
    patches[0]=seed[0];patches[1]=seed[1];
    bakedIndirect::accumulateBounces(patches,absorb,2,4,visible);
    NX_EXPECT(patches[1].colour.x==0&&patches[0].colour.x==.25f);
}
NX_TEST(nativeBakedIndirectPatch)
{
    const bakedIndirect::Patch patch{{0,1,0},{0,-1,0},{.5f,0,0},4};
    const auto visible=[](unsigned,Vec3,float){return true;};
    const auto blocked=[](unsigned,Vec3,float){return false;};
    const auto lit=bakedIndirect::sample({0,0,0},{0,1,0},&patch,1,visible);
    NX_EXPECT(lit.x>0.2f&&lit.x<=.35f&&lit.y==0&&lit.z==0);
    NX_EXPECT(bakedIndirect::sample({0,0,0},{0,1,0},&patch,1,blocked)==Vec3());
    NX_EXPECT(bakedIndirect::sample({0,0,0},{0,-1,0},&patch,1,visible)==Vec3());
    ModelBake recipe;JsonTree tree;
    const char versionTwo[]="[2,0,0,0,40,0,0,1,0,1,0,0,-1,0,0.5,0,0,4]";
    NX_EXPECT(tree.parse(versionTwo,sizeof(versionTwo)-1)&&recipe.read(tree.root())&&recipe.patchCount==1);
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0}).x>0.2f);
}
NX_TEST(nativeOfflineTexelCacheAndDarkPatchCulling)
{
    ModelBake::TexelCacheEntry entries[ModelBake::texelCacheSize]={};
    const float weights[]={.25f,.5f,.25f};
    unsigned calls=0;
    const auto evaluate=[&]()
    {
        ++calls;
        ModelBake::TexelLighting lit{};
        lit.rgb={.25f,.5f,.75f};lit.sun=.5f;lit.gradient[0]={1,0,0};
        return lit;
    };
    const auto first=ModelBake::cachedTexel(entries,7,weights,evaluate);
    const auto cached=ModelBake::cachedTexel(entries,7,weights,evaluate);
    NX_EXPECT(calls==1&&first.rgb==cached.rgb&&first.sun==cached.sun&&first.gradient[0]==cached.gradient[0]);
    ModelBake::cachedTexel(entries,8,weights,evaluate);
    const float changed[]={.25f,.25f,.5f};
    ModelBake::cachedTexel(entries,8,changed,evaluate);
    NX_EXPECT(calls==3);
    ModelBake::cachedTexel(nullptr,8,changed,evaluate);
    NX_EXPECT(calls==4);
    const bakedIndirect::Patch patches[]={
        {{0,1,0},{0,-1,0},{0,0,0},100},
        {{0,1,0},{0,-1,0},{.2f,.1f,0},100}};
    unsigned rays=0;
    const auto visible=[&](unsigned,Vec3,float){++rays;return true;};
    Vec3 gradient[3]={};
    const auto lit=bakedIndirect::sample({0,0,0},{0,1,0},patches,2,visible,gradient);
    NX_EXPECT(rays==1&&lit.x>0&&gradient[0].y>0);
    const auto onlyLit=bakedIndirect::sample({0,0,0},{0,1,0},patches+1,1,visible);
    NX_EXPECT(onlyLit==lit);
    rays=0;
    const auto normalized=bakedIndirect::sample({0,0,0},{0,1,0},patches,2,visible,nullptr,true);
    NX_EXPECT(rays==2&&fabsf(normalized.x-.1f)<.0001f);
}
NX_TEST(nativeExpandedFinalLightmapSamples)
{
    using namespace bakedIndirect;
    const Patch patch={{0,1,0},{0,-1,0},{.25f,0,0},4};
    EmitterSamples quadrature{};
    quadrature.count=2;
    quadrature.points[0]={{0,1,0},{0,-1,0},1,0};
    quadrature.points[1]={{2,1,0},{0,-1,0},3,1};
    ExpandedPatches expanded;
    const unsigned ownTag=1;
    expanded.build(&patch,1,&quadrature,&ownTag);
    NX_EXPECT(expanded.count==2&&expanded.selfSource[0]==1&&expanded.selfSource[1]==2);
    NX_EXPECT(expanded.patches[0].area==1&&expanded.patches[1].area==3);
    const auto partial=sample({0,0,0},{0,1,0},expanded.patches,expanded.count,
        [](unsigned index,Vec3,float){return index==0;});
    NX_EXPECT(fabsf(partial.x-.25f/(3.14159265f+1.f))<.0001f);
    ModelBake recipe;recipe.sun=recipe.ambient=0;recipe.patchCount=1;recipe.patches[0]=patch;recipe.selfPatchSource[0]=ownTag;
    // Without a self-occlusion tree neither internal child may contribute.
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0},nullptr,0,nullptr,nullptr,nullptr,true,&expanded)==Vec3());
    expanded.build(&patch,1,&quadrature);
    recipe.selfPatchSource[0]=0;
    const Vec3 sampled=recipe.lightAt({0,0,0},{0,1,0},nullptr,~0u,nullptr,nullptr,nullptr,true,&expanded);
    NX_EXPECT(sampled.x>0&&sampled.x<recipe.lightAt({0,0,0},{0,1,0}).x);
    quadrature.count=0;
    expanded.build(&patch,1,&quadrature);
    NX_EXPECT(expanded.count==1&&expanded.patches[0].area==patch.area&&expanded.patches[0].colour==patch.colour);
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0},nullptr,~0u,nullptr,nullptr,nullptr,true,&expanded)==recipe.lightAt({0,0,0},{0,1,0}));
}
NX_TEST(nativeInternalBounceRecipe)
{
    ModelBake recipe;JsonTree tree;
    const char tagged[]="[9,0,0,0,40,0,0,1,0,1,0,0,-1,0,0.5,0,0,4,2,1,0]";
    NX_EXPECT(tree.parse(tagged,sizeof(tagged)-1)&&recipe.read(tree.root())&&recipe.patchCount==1&&recipe.selfPatchSource[0]==2);
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0})==Vec3());
    ModelData model;const gpu::Color white{1,1,1,1};
    model.mesh.vertex({-1,0,-1},{0,1,0},white,0,0);
    model.mesh.vertex({1,0,-1},{0,1,0},white,1,0);
    model.mesh.vertex({0,0,2},{0,1,0},white,0,1);
    model.mesh.vertex({-1,1,-1},{0,-1,0},white,0,0);
    model.mesh.vertex({1,1,-1},{0,-1,0},white,1,0);
    model.mesh.vertex({0,1,2},{0,-1,0},white,0,1);
    model.mesh.triangle(0,1,2);model.mesh.triangle(3,4,5);
    ModelPart part{};part.count[0]=6;part.color=white;part.rough=1;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    if(!model.parts.push(part)){NX_EXPECT(false);return;}
    const Mat4 world=Mat4::scale({1,1,1});
    MeshBakeOcclusion self;
    const bool built=self.build(model.mesh,model.parts.begin(),model.parts.count(),world);
    NX_EXPECT(built);if(!built)return;
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0},&self,0).x>.2f);
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0},&self,1)==Vec3());
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0},&self,~0u)==Vec3());
    MeshData fallback;
    NX_EXPECT(recipe.mesh(model.mesh,world,fallback)&&fallback.vertices[0].r==0);
    const auto fingerprint=OfflineModelBake::fingerprint(recipe,model);
    recipe.selfPatchSource[0]=0;
    NX_EXPECT(OfflineModelBake::fingerprint(recipe,model)!=fingerprint);
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0}).x>.2f);
    const char legacy[]="[2,0,0,0,40,0,0,1,0,1,0,0,-1,0,0.5,0,0,4]";
    NX_EXPECT(tree.parse(legacy,sizeof(legacy)-1)&&recipe.read(tree.root())&&recipe.selfPatchSource[0]==0);
    const char bad[]="[9,0,0,0,40,0,0,1,0,1,0,0,-1,0,0.5,0,0,4,8193,1,0]";
    NX_EXPECT(tree.parse(bad,sizeof(bad)-1)&&!recipe.read(tree.root()));
}
NX_TEST(nativeStaticModelVertexBake)
{
    ModelBake recipe;JsonTree tree;
    const char valid[]="[1,1,1,0.75,40,0,0]";
    NX_EXPECT(tree.parse(valid,sizeof(valid)-1)&&recipe.read(tree.root()));
    const char invalid[]="[1,1,1,0.75,40,9,0]";
    NX_EXPECT(tree.parse(invalid,sizeof(invalid)-1)&&!recipe.read(tree.root()));
    MeshData source,output;
    const gpu::Color white{1,1,1,1};
    source.vertex({0,0,0},{0,1,0},white,.25f,.5f);
    source.vertex({1,0,0},{0,-1,0},white,.75f,.5f);
    source.vertex({0,0,1},{0,0,1},white,.25f,.75f);
    source.triangle(0,1,2);
    NX_EXPECT(recipe.mesh(source,Mat4::scale({2,1,3}),output));
    if(output.vertices.count()!=3){NX_EXPECT(false);return;}
    NX_EXPECT(output.vertices[0].r>output.vertices[1].r&&output.vertices[1].r>0);
    NX_EXPECT(output.vertices[0].u==.25f&&output.vertices[1].u==.75f&&output.vertices[2].v==.75f);
    NX_EXPECT(output.indices.count()==3&&output.indices[2]==2&&source.vertices[0].r==255);
    ModelData model;NX_EXPECT(!recipe.eligible(model));
}
NX_TEST(nativeStaticModelLightmapAtlas)
{
    ModelBake recipe;recipe.sun=0;recipe.ambient=1;
    MeshData source,output;const gpu::Color white{1,1,1,1};
    source.vertex({0,0,0},{0,1,0},white,.25f,.5f);
    source.vertex({1,0,0},{0,1,0},white,.75f,.5f);
    source.vertex({0,0,1},{0,1,0},white,.25f,.75f);
    source.vertex({1,0,1},{0,-1,0},white,.8f,.8f);
    source.triangle(0,1,2);source.triangle(1,3,2);
    GrowArray<u8,MemTag::General> pixels;u32 side=0;
    NX_EXPECT(recipe.atlas(source,Mat4::scale({2,1,3}),output,pixels,side));
    if(side!=16||output.vertices.count()!=6||output.indices.count()!=6){NX_EXPECT(false);return;}
    NX_EXPECT(output.vertices[0].u==1.5f/16&&output.vertices[3].u==9.5f/16);
    NX_EXPECT(output.indices[3]==3&&source.indices[3]==1&&source.vertices[0].u==.25f);
    const u32 upper=(1*side+1)*4,lower=(1*side+14)*4;
    NX_EXPECT(pixels[upper]>pixels[lower]&&pixels[upper+3]==255&&pixels[lower+3]==255);
    NX_EXPECT(pixels[0]==pixels[upper]&&pixels[(7*side+7)*4+3]==255);
    NX_EXPECT(output.vertices[0].r==255);
    GrowArray<gpu::LightmapUv,MemTag::General> uv2;
    NX_EXPECT(recipe.atlas(source,Mat4::scale({2,1,3}),output,pixels,side,&uv2));
    if(uv2.count()!=6||output.vertices.count()!=6){NX_EXPECT(false);return;}
    NX_EXPECT(output.vertices[0].u==.25f&&output.vertices[0].v==.5f&&output.vertices[3].u==.75f);
    NX_EXPECT(uv2[0].u==1.5f/16&&uv2[3].u==9.5f/16&&uv2[0].u!=uv2[3].u);
    source.indices[0]=100;
    NX_EXPECT(!recipe.atlas(source,Mat4::scale({1,1,1}),output,pixels,side)&&side==0);
}
NX_TEST(nativeConnectedLightmapChart)
{
    ModelData model;ModelBake recipe;recipe.sun=0;
    const gpu::Color white{1,1,1,1};
    auto& mesh=model.mesh;
    mesh.vertex({0,0,0},{0,1,0},white,.25f,.5f);
    mesh.vertex({1,0,0},{0,1,0},white,.75f,.5f);
    mesh.vertex({0,0,1},{0,1,0},white,.25f,.75f);
    mesh.vertex({1,0,1},{0,1,0},white,.75f,.75f);
    mesh.triangle(0,1,2);mesh.triangle(1,3,2);
    ModelPart part{};part.count[0]=6;model.parts.push(part);
    const Mat4 world=Mat4::scale({2,1,3});
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,&uv,&model));
    if(side!=16||uv.count()!=6||out.vertices.count()!=6){NX_EXPECT(false);return;}
    NX_EXPECT(uv[1].u==uv[3].u&&uv[1].v==uv[3].v&&uv[2].u==uv[5].u&&uv[2].v==uv[5].v);
    NX_EXPECT(out.vertices[1].u==.75f&&out.vertices[3].u==.75f&&out.indices[5]==5);
    for(u32 i=0;i<side*side;++i)NX_EXPECT(pixels[i*4+3]==255);
    // Sharp folds must remain independent.
    mesh.vertices[3].y=1;
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,&uv,&model)&&side==16);
    mesh.vertices[3].y=0;
    // Material boundaries must remain independent.
    model.parts[0].count[0]=3;part.first[0]=3;part.count[0]=3;model.parts.push(part);
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,&uv,&model)&&side==16);
}
NX_TEST(nativeConnectedLightmapIsland)
{
    ModelData model;ModelBake recipe;recipe.sun=0;
    auto& mesh=model.mesh;
    const gpu::Color white{1,1,1,1};
    for(u32 z=0;z<2;++z)for(u32 x=0;x<3;++x)
        mesh.vertex({static_cast<float>(x),0,static_cast<float>(z)},{0,1,0},white,static_cast<float>(x)*.5f,static_cast<float>(z));
    mesh.triangle(0,1,3);mesh.triangle(1,4,3);
    mesh.triangle(1,2,4);mesh.triangle(2,5,4);
    ModelPart part{};part.count[0]=12;model.parts.push(part);
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    const Mat4 world=Mat4::scale({1,1,1});
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||side!=16||uv.count()!=12)
    {NX_EXPECT(false);return;}
    // Shared vertices agree across every triangle, including beyond pairs.
    for(u32 i=0;i<12;++i)for(u32 j=i+1;j<12;++j)
        if(mesh.indices[i]==mesh.indices[j])NX_EXPECT(uv[i].u==uv[j].u&&uv[i].v==uv[j].v);
    for(u32 i=0;i<side*side;++i)NX_EXPECT(pixels[i*4+3]==255);
    const Vec2 a[3]={{0,0},{1,0},{0,1}},b[3]={{1,0},{1,1},{0,1}},overlap[3]={{0,0},{1,0},{.1f,.8f}};
    NX_EXPECT(!ModelBake::interiorsOverlap(a,b)&&ModelBake::interiorsOverlap(a,overlap));
    // Separating by material must not merge the two rectangles.
    model.parts[0].count[0]=6;part.first[0]=6;part.count[0]=6;model.parts.push(part);
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,&uv,&model)&&side==32);
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,nullptr,&model)&&side==16);
}
NX_TEST(nativeGentlyCurvedLightmapIsland)
{
    ModelData model;ModelBake recipe;recipe.sun=0;
    auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,.25f,.5f);
    mesh.vertex({1,0,0},{0,1,0},white,.75f,.5f);
    mesh.vertex({0,0,1},{0,1,0},white,.25f,.75f);
    mesh.vertex({1,.1f,1},{0,1,0},white,.75f,.75f);
    mesh.triangle(0,1,2);mesh.triangle(1,3,2);
    ModelPart part{};part.count[0]=6;model.parts.push(part);
    const Mat4 world=Mat4::scale({1,1,1});
    ModelBake::IslandTriangle planar[2]={},curved[2]={};
    ModelBake::growIsland(mesh,world,0,2,planar);
    ModelBake::growIsland(mesh,world,0,2,curved,true);
    NX_EXPECT(planar[0].next==~0u&&curved[0].next==1&&curved[1].leader==0);
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||uv.count()!=6)
    {NX_EXPECT(false);return;}
    NX_EXPECT(uv[1].u==uv[3].u&&uv[1].v==uv[3].v&&uv[2].u==uv[5].u&&uv[2].v==uv[5].v);
    NX_EXPECT(out.vertices[4].y==.1f&&out.vertices[4].u==.75f&&out.vertices[4].v==.75f);
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,nullptr,&model));
    NX_EXPECT(out.vertices[1].u!=out.vertices[3].u||out.vertices[1].v!=out.vertices[3].v);
    mesh.vertices[3].y=.5f;
    ModelBake::IslandTriangle steep[2]={};
    ModelBake::growIsland(mesh,world,0,2,steep,true);
    NX_EXPECT(steep[0].next==~0u);
    // A same-winding projected overlap must never enter the curved chart.
    mesh.vertices[3].x=.2f;mesh.vertices[3].y=.02f;mesh.vertices[3].z=.2f;
    mesh.indices[3]=2;mesh.indices[5]=1;
    ModelBake::IslandTriangle overlap[2]={};
    ModelBake::growIsland(mesh,world,0,2,overlap,true);
    NX_EXPECT(overlap[0].next==~0u);
}
NX_TEST(nativeLightmapDuplicatedUvSeam)
{
    ModelData model;ModelBake recipe;recipe.sun=0;
    auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({1,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,1},{0,1,0},white,0,1);
    mesh.vertex({1,0,0},{0,1,0},white,0,.25f);
    mesh.vertex({1,0,1},{0,1,0},white,1,1);
    mesh.vertex({0,0,1},{0,1,0},white,1,.25f);
    mesh.triangle(0,1,2);mesh.triangle(3,4,5);
    ModelPart part{};part.count[0]=6;model.parts.push(part);
    u16 ids[6]={};ModelBake::chartVertexIds(mesh,ids);
    NX_EXPECT(ids[1]==ids[3]&&ids[2]==ids[5]&&ids[0]!=ids[4]);
    NX_EXPECT(!ModelBake::sharedEdge(mesh,0,1)&&ModelBake::sharedEdge(mesh,0,1,ids));
    const Mat4 world=Mat4::scale({1,1,1});
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||uv.count()!=6)
    {NX_EXPECT(false);return;}
    NX_EXPECT(uv[1].u==uv[3].u&&uv[1].v==uv[3].v&&uv[2].u==uv[5].u&&uv[2].v==uv[5].v);
    NX_EXPECT(out.vertices[1].u==1&&out.vertices[3].u==0&&out.vertices[3].v==.25f);
    // Legacy path retains its original index-only policy.
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,nullptr,&model));
    NX_EXPECT(out.vertices[1].u!=out.vertices[3].u||out.vertices[1].v!=out.vertices[3].v);
    // Do not cross hard normals, tiny physical gaps or material boundaries.
    mesh.vertices[3].ny=0;mesh.vertices[3].nx=1;
    ModelBake::chartVertexIds(mesh,ids);
    NX_EXPECT(!ModelBake::sharedEdge(mesh,0,1,ids));
    mesh.vertices[3].ny=1;mesh.vertices[3].nx=0;mesh.vertices[3].x=1.00001f;
    ModelBake::chartVertexIds(mesh,ids);
    NX_EXPECT(!ModelBake::sharedEdge(mesh,0,1,ids));
    mesh.vertices[3].x=1;
    model.parts[0].count[0]=3;part.first[0]=3;part.count[0]=3;model.parts.push(part);
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,&uv,&model));
    NX_EXPECT(uv[1].u!=uv[3].u||uv[1].v!=uv[3].v);
}
NX_TEST(nativeIntrinsicCurvedLightmapIsland)
{
    ModelData model;ModelBake recipe;recipe.sun=0;
    auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({1,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,1},{0,1,0},white,0,1);
    mesh.vertex({1,.3f,1},{0,1,0},white,1,1);
    mesh.triangle(0,1,2);mesh.triangle(1,3,2);
    ModelPart part{};part.count[0]=6;model.parts.push(part);
    const Mat4 world=Mat4::scale({1,1,1});
    ModelBake::IslandTriangle islands[2]={};
    ModelBake::growIsland(mesh,world,0,2,islands,true);
    if(islands[0].next!=1||islands[1].leader!=0){NX_EXPECT(false);return;}
    // After uniform chart normalization the two formerly foreshortened
    // edges must retain their true length relative to the shared edge.
    const Vec2 shared=islands[1].uv[2]-islands[1].uv[0];
    const Vec2 lifted=islands[1].uv[1]-islands[1].uv[0];
    NX_EXPECT(fabsf(lifted.dot(lifted)/shared.dot(shared)-.545f)<.0001f);
    NX_EXPECT(!ModelBake::interiorsOverlap(islands[0].uv,islands[1].uv));
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||uv.count()!=6)
    {NX_EXPECT(false);return;}
    NX_EXPECT(uv[1].u==uv[3].u&&uv[1].v==uv[3].v&&uv[2].u==uv[5].u&&uv[2].v==uv[5].v);
    // A pre-existing edge stretched by 2x must fail the distortion gate.
    ModelBake::IslandTriangle distorted[2]={};
    distorted[0].uv[0]={0,0};distorted[0].uv[1]={2,0};distorted[0].uv[2]={0,2};
    const u32 members[]={0};Vec3 positions[3];Vec2 projected[3];
    ModelBake::worldTriangle(mesh,world,1,positions);
    NX_EXPECT(!ModelBake::unfoldFace(mesh,1,positions,members,1,distorted,nullptr,projected));
    mesh.vertices[3].y=.6f;
    ModelBake::IslandTriangle steep[2]={};
    ModelBake::growIsland(mesh,world,0,2,steep,true);
    NX_EXPECT(steep[0].next==~0u);
}
NX_TEST(nativeRectangularLightmapPacking)
{
    ModelBake::Chart charts[8]={};
    for(auto& chart:charts){chart.tile=16;chart.area=1;chart.extentY=.25f;}
    NX_EXPECT(ModelBake::chartWidth(charts[0])==16&&ModelBake::chartHeight(charts[0])==8);
    NX_EXPECT(ModelBake::chartDimension(16,.5f)==16);
    NX_EXPECT(ModelBake::packCharts(charts,8,32));
    for(u32 i=0;i<8;++i)
    {
        const auto& a=charts[i];
        NX_EXPECT(a.x+16<=32&&a.y+8<=32);
        for(u32 j=i+1;j<8;++j)
        {
            const auto& b=charts[j];
            NX_EXPECT(a.x+16<=b.x||b.x+16<=a.x||a.y+8<=b.y||b.y+8<=a.y);
        }
    }
    NX_EXPECT(ModelBake::fitChartBudget(charts,8,32));
    for(const auto& chart:charts)NX_EXPECT(chart.tile==16);
    ModelBake::Chart mixed[]={{0,0,32,1,1,.1f},{0,0,32,1,.1f,1},{0,0,16,1}};
    NX_EXPECT(ModelBake::fitChartBudget(mixed,3,32));
    ModelData model;ModelBake recipe;recipe.sun=0;
    auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({4,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,1},{0,1,0},white,0,1);
    mesh.vertex({4,0,1},{0,1,0},white,1,1);
    mesh.triangle(0,1,2);mesh.triangle(1,3,2);
    ModelPart part{};part.count[0]=6;model.parts.push(part);
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    const Mat4 world=Mat4::scale({1,1,1});
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||side!=16||uv.count()!=6)
    {NX_EXPECT(false);return;}
    NX_EXPECT(uv[1].u==uv[3].u&&uv[1].v==uv[3].v);
    NX_EXPECT(fabsf((uv[2].v-uv[0].v)/(uv[1].u-uv[0].u)-.25f)<.0001f);
    for(u32 y=0;y<16;++y)for(u32 x=0;x<16;++x)
        NX_EXPECT(pixels[(y*16+x)*4+3]==(y<8?255:0));
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,nullptr,&model)&&side==8);
}
NX_TEST(nativeRotatedLightmapPacking)
{
    ModelBake::Chart charts[]={{0,0,32,1,1,.1f},{0,0,32,1,.1f,1},{0,0,16,1}};
    NX_EXPECT(!ModelBake::packChartPass(charts,3,32,false));
    NX_EXPECT(ModelBake::packCharts(charts,3,32));
    NX_EXPECT(!charts[0].rotated&&charts[1].rotated&&charts[1].tile==32);
    NX_EXPECT(ModelBake::chartWidth(charts[1])==32&&ModelBake::chartHeight(charts[1])==8);
    const Vec2 point{.04f,.75f};
    const auto packed=ModelBake::packedChartUv(charts[1],point);
    const auto unpacked=ModelBake::unpackedChartUv(charts[1],packed);
    NX_EXPECT(fabsf(unpacked.x-point.x)<.00001f&&fabsf(unpacked.y-point.y)<.00001f);
    NX_EXPECT(ModelBake::fitChartBudget(charts,3,32)&&charts[1].tile==32);
    NX_EXPECT(ModelBake::packCharts(charts,3,64)&&!charts[1].rotated);
    // Two perpendicular 4:1 islands fit a 16-square atlas after rotation.
    ModelData model;ModelBake recipe;recipe.sun=0;recipe.ambient=0;
    recipe.lightCount=1;recipe.lights[0]={{10,1,4},{1,1,1},{0,-1,0},2,-2,-2,false};
    auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({4,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,1},{0,1,0},white,0,1);
    mesh.vertex({4,0,1},{0,1,0},white,1,1);
    mesh.vertex({10,0,0},{0,1,0},white,0,0);
    mesh.vertex({11,0,0},{0,1,0},white,1,0);
    mesh.vertex({10,0,4},{0,1,0},white,0,1);
    mesh.vertex({11,0,4},{0,1,0},white,1,1);
    mesh.triangle(0,1,2);mesh.triangle(1,3,2);
    mesh.triangle(4,5,6);mesh.triangle(5,7,6);
    ModelPart part{};part.count[0]=12;model.parts.push(part);
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    const Mat4 world=Mat4::scale({1,1,1});
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||side!=16||uv.count()!=12)
    {NX_EXPECT(false);return;}
    NX_EXPECT(uv[7].u==uv[9].u&&uv[7].v==uv[9].v&&uv[8].u==uv[11].u&&uv[8].v==uv[11].v);
    NX_EXPECT(uv[6].u>uv[8].u&&uv[6].v==uv[8].v);
    const u32 x=static_cast<u32>(uv[8].u*side),y=static_cast<u32>(uv[8].v*side);
    const u32 darkX=static_cast<u32>(uv[6].u*side);
    NX_EXPECT(x<side&&y<side&&darkX<side);
    if(x<side&&y<side&&darkX<side)
    {
        const auto expected=recipe.lightAt({10,0,4},{0,1,0});
        NX_EXPECT(pixels[(y*side+x)*4]==static_cast<u8>(expected.x*255+.5f));
        NX_EXPECT(pixels[(y*side+darkX)*4]==0);
    }
    NX_EXPECT(out.vertices[8].u==0&&out.vertices[8].v==1);
}
NX_TEST(nativeDiagonalLightmapAlignment)
{
    ModelData model;ModelBake recipe;recipe.sun=0;
    auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({4,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,1},{0,1,0},white,0,1);
    mesh.vertex({4,0,1},{0,1,0},white,1,1);
    // Use the diagonal as the initial projection axis.
    mesh.triangle(0,3,2);mesh.triangle(0,1,3);
    ModelPart part{};part.count[0]=6;model.parts.push(part);
    const Mat4 world=Mat4::scale({1,1,1});
    ModelBake::IslandTriangle legacy[2]={},aligned[2]={};
    ModelBake::growIsland(mesh,world,0,2,legacy);
    ModelBake::growIsland(mesh,world,0,2,aligned,true);
    if(legacy[0].next!=1||aligned[0].next!=1){NX_EXPECT(false);return;}
    const auto dimensions=[](const ModelBake::IslandTriangle (&islands)[2])
    {
        ModelBake::Chart chart{0,0,16,1,0,0};
        for(const auto& item:islands)for(const auto& uv:item.uv)
        {chart.extentX=fmaxf(chart.extentX,uv.x);chart.extentY=fmaxf(chart.extentY,uv.y);}
        return ModelBake::chartWidth(chart)*ModelBake::chartHeight(chart);
    };
    NX_EXPECT(dimensions(legacy)==256&&dimensions(aligned)==128);
    const Vec2 longEdge=aligned[1].uv[1]-aligned[1].uv[0];
    const Vec2 shortEdge=aligned[0].uv[2]-aligned[0].uv[0];
    NX_EXPECT(fabsf(longEdge.dot(longEdge)-1)<.0001f);
    NX_EXPECT(fabsf(shortEdge.dot(shortEdge)-.0625f)<.0001f);
    NX_EXPECT(fabsf(longEdge.dot(shortEdge))<.0001f);
    NX_EXPECT(aligned[0].uv[0].x==aligned[1].uv[0].x&&aligned[0].uv[0].y==aligned[1].uv[0].y);
    NX_EXPECT(aligned[0].uv[1].x==aligned[1].uv[2].x&&aligned[0].uv[1].y==aligned[1].uv[2].y);
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||side!=16||uv.count()!=6)
    {NX_EXPECT(false);return;}
    u32 covered=0;
    for(u32 i=0;i<side*side;++i)if(pixels[i*4+3]==255)++covered;
    NX_EXPECT(covered==128);
    NX_EXPECT(out.vertices[1].u==1&&out.vertices[1].v==1);
}
NX_TEST(nativeMetricSingleTriangleLightmap)
{
    ModelData model;ModelBake recipe;recipe.sun=recipe.ambient=0;
    recipe.lightCount=1;recipe.lights[0]={{4,1,0},{1,1,1},{0,-1,0},2,-2,-2,false};
    auto& mesh=model.mesh;const gpu::Color white{1,1,1,1};
    mesh.vertex({0,0,0},{0,1,0},white,.25f,.5f);
    mesh.vertex({4,0,0},{0,1,0},white,.75f,.5f);
    mesh.vertex({1,0,1},{0,1,0},white,.25f,.75f);
    mesh.vertex({10,0,0},{0,1,0},white,0,0);
    mesh.vertex({10.1f,0,0},{0,1,0},white,1,0);
    mesh.vertex({10,0,.1f},{0,1,0},white,0,1);
    mesh.triangle(0,1,2);mesh.triangle(3,4,5);
    ModelPart part{};part.count[0]=6;model.parts.push(part);
    const Mat4 world=Mat4::scale({1,1,1});
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||side!=16||uv.count()!=6)
    {NX_EXPECT(false);return;}
    const Vec2 a{uv[1].u-uv[0].u,uv[1].v-uv[0].v},b{uv[2].u-uv[0].u,uv[2].v-uv[0].v};
    NX_EXPECT(fabsf(b.dot(b)/a.dot(a)-.125f)<.0001f);
    NX_EXPECT(fabsf(a.dot(b)/a.dot(a)-.25f)<.0001f);
    NX_EXPECT(out.vertices[0].u==.25f&&out.vertices[2].v==.75f);
    const u32 x=static_cast<u32>(uv[1].u*side),y=static_cast<u32>(uv[1].v*side);
    const u32 darkX=static_cast<u32>(uv[0].u*side),darkY=static_cast<u32>(uv[0].v*side);
    if(x>=side||y>=side||darkX>=side||darkY>=side){NX_EXPECT(false);return;}
    const auto expected=recipe.lightAt({4,0,0},{0,1,0});
    NX_EXPECT(pixels[(y*side+x)*4]==static_cast<u8>(expected.x*255+.5f));
    NX_EXPECT(pixels[(darkY*side+darkX)*4]==0);
    u32 covered=0;
    for(u32 i=0;i<side*side;++i)if(pixels[i*4+3]==255)++covered;
    NX_EXPECT(covered==192); // 16x8 + 8x8
    if(!recipe.atlas(mesh,world,out,pixels,side,nullptr,&model)||out.vertices.count()!=6)
    {NX_EXPECT(false);return;}
    NX_EXPECT(out.vertices[1].u-out.vertices[0].u==out.vertices[2].v-out.vertices[0].v);
    const Vec3 degenerate[3]={{0,0,0},{1,0,0},{2,0,0}};
    ModelBake::IslandTriangle fallback{};
    NX_EXPECT(!ModelBake::singleTriangleChart(degenerate,fallback));
}
NX_TEST(nativeLightingAwareChartResolution)
{
    // Equal geometry areas: retain extra resolution on the high-contrast
    // chart when the cap requires a reduction.
    ModelBake::Chart budget[]={{0,0,32,1},{0,0,32,1}};
    budget[1].complexity=1;
    NX_EXPECT(ModelBake::fitChartBudget(budget,2,32));
    NX_EXPECT(budget[0].tile==16&&budget[1].tile==16);
    ModelBake::Chart priority[]={{0,0,16,1},{0,0,16,1},{0,0,16,1},{0,0,16,1},{0,0,16,1}};
    priority[0].complexity=1;
    NX_EXPECT(ModelBake::fitChartBudget(priority,5,32)&&priority[0].tile==16&&priority[1].tile==8);
    ModelData model;ModelBake recipe;recipe.sun=recipe.ambient=0;
    recipe.lightCount=1;recipe.lights[0]={{0,.25f,0},{1,1,1},{0,-1,0},1,-2,-2,false};
    const gpu::Color white{1,1,1,1};
    auto& mesh=model.mesh;
    for(u32 i=0;i<5;++i)
    {
        const float x=static_cast<float>(i)*4;
        mesh.vertex({x,0,0},{0,1,0},white,0,0);
        mesh.vertex({x+1,0,0},{0,1,0},white,1,0);
        mesh.vertex({x,0,1},{0,1,0},white,0,1);
        mesh.triangle(static_cast<u16>(i*3),static_cast<u16>(i*3+1),static_cast<u16>(i*3+2));
    }
    ModelPart part{};part.count[0]=15;model.parts.push(part);
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    const Mat4 world=Mat4::scale({1,1,1});
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||side!=32||uv.count()!=15)
    {NX_EXPECT(false);return;}
    NX_EXPECT(fabsf(uv[1].u-uv[0].u-13.f/32)<.0001f);
    NX_EXPECT(fabsf(uv[4].u-uv[3].u-5.f/32)<.0001f);
    recipe.lightCount=0;
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||side!=32||uv.count()!=15)
    {NX_EXPECT(false);return;}
    NX_EXPECT(fabsf(uv[1].u-uv[0].u-5.f/32)<.0001f);
    // No atlas growth or lost packing when an upgrade cannot fit.
    ModelBake::Chart tight[]={{0,0,8,1},{0,0,8,1},{0,0,8,1},{0,0,8,1}};
    tight[0].complexity=1;
    NX_EXPECT(ModelBake::promoteLitCharts(tight,4,16)&&tight[0].tile==8);
    NX_EXPECT(tight[0].x!=tight[1].x||tight[0].y!=tight[1].y);
}
NX_TEST(nativeOfflineChartLocalizedLighting)
{
    ModelData model;ModelBake recipe;recipe.sun=recipe.ambient=0;
    const gpu::Color white{1,1,1,1};
    auto& mesh=model.mesh;
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({4,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,4},{0,1,0},white,0,1);
    mesh.triangle(0,1,2);
    ModelBake::IslandTriangle island{};
    const Mat4 world=Mat4::scale({1,1,1}),inverse=world.inverse();
    bakedIndirect::ExpandedPatches expanded{};
    recipe.lightCount=1;
    // A small pool of light at an interior quarter, then at an edge
    // quarter. Neither intersects any of the original seven probes.
    const Vec3 spots[]={{1,.05f,1},{1,.05f,0}};
    for(const auto& spot:spots)
    {
        recipe.lights[0]={spot,{1,1,1},{0,-1,0},.4f,-2,-2,false};
        const float legacy=recipe.chartLightVariation(mesh,world,inverse,&island,0,nullptr,nullptr);
        const float offline=recipe.chartLightVariation(mesh,world,inverse,&island,0,nullptr,nullptr,&expanded);
        NX_EXPECT(legacy==0&&offline>.7f);
        NX_EXPECT(ModelBake::adaptiveIndirectChart(true,true,offline,false));
        ModelBake::Chart charts[]={{0,0,8,1},{0,0,8,1}};
        charts[0].complexity=offline;
        NX_EXPECT(ModelBake::promoteLitCharts(charts,2,32)&&charts[0].tile==16&&charts[1].tile==8);
    }
    recipe.lightCount=0;
    NX_EXPECT(recipe.chartLightVariation(mesh,world,inverse,&island,0,nullptr,nullptr,&expanded)==0);
}
NX_TEST(nativeFiniteLocalShadowDisk)
{
    const Vec3 direction{0,1,0};
    u32 calls=0;
    const auto half=[&](Vec3 ray,float limit)
    {
        ++calls;
        NX_EXPECT(fabsf(ray.dot(ray)-1)<.0001f&&limit>=1.995f);
        return ray.x+ray.z*.37f>0;
    };
    NX_EXPECT(bakedShadow::localVisibility(direction,2,0,3,half)==1&&calls==1);
    for(u32 quality=1;quality<4;++quality)
    {
        calls=0;NX_EXPECT(bakedShadow::localVisibility(direction,2,1,quality,half)==.5f&&calls==(2u<<quality));
    }
    ModelBake recipe;recipe.sun=recipe.ambient=0;recipe.quality=3;
    recipe.lightCount=1;recipe.lights[0]={{0,2,0},{1,1,1},{0,-1,0},8,-2,-2,true};
    recipe.boxCount=1;recipe.boxes[0]={{.5f,1,0},{.5f,.01f,2},{0,0,0,1}};
    const auto hard=recipe.lightAt({.001f,0,0},{0,1,0});
    ModelData model;const auto hash=OfflineModelBake::fingerprint(recipe,model);
    recipe.lights[0].sourceRadius=1;
    const auto soft=recipe.lightAt({.001f,0,0},{0,1,0});
    NX_EXPECT(hard.x==0&&soft.x>0&&soft.x<.57f);
    NX_EXPECT(recipe.lightAt({.001f,0,0},{0,1,0},nullptr,~0u,nullptr,nullptr,nullptr,false).x==hard.x);
    NX_EXPECT(OfflineModelBake::fingerprint(recipe,model)!=hash);
    const char* data="[7,1,1,0.75,40,0,1,0,2,0,1,1,1,0,-1,0,8,-2,-2,1,1.5,3,0]";
    JsonTree tree;
    NX_EXPECT(tree.parse(data,strlen(data))&&recipe.read(tree.root())&&recipe.lights[0].sourceRadius==1.5f&&recipe.quality==3);
}
NX_TEST(nativeFiniteSunShadowDisk)
{
    const Vec3 direction{0,1,0};
    u32 calls=0;
    const auto half=[&](Vec3 ray,float reach)
    {
        ++calls;NX_EXPECT(reach==40&&fabsf(ray.dot(ray)-1)<.0001f);return ray.z>=0;
    };
    NX_EXPECT(bakedShadow::visibility(direction,0,3,40,half)==0&&calls==1);
    calls=0;NX_EXPECT(bakedShadow::visibility(direction,5,0,40,half)==0&&calls==1);
    // Choose an axis with no exact zero-offset pairs.
    const auto split=[&](Vec3 ray,float){++calls;return ray.z+ray.x*.37f>0;};
    for(u32 quality=1;quality<4;++quality)
    {
        calls=0;NX_EXPECT(bakedShadow::visibility(direction,5,quality,40,split)==.5f&&calls==(2u<<quality));
    }
    const auto clear=[](Vec3,float){return false;};
    NX_EXPECT(bakedShadow::visibility(direction,5,3,40,clear)==1);
    ModelBake recipe;
    JsonTree tree;
    const char* data="[5,1,1,0.75,40,0,0,3,2.5]";
    NX_EXPECT(tree.parse(data,strlen(data))&&recipe.read(tree.root())&&recipe.sunRadius==2.5f&&recipe.quality==3);
    ModelData model;
    const auto soft=OfflineModelBake::fingerprint(recipe,model);
    recipe.sunRadius=0;
    NX_EXPECT(OfflineModelBake::fingerprint(recipe,model)!=soft);
    const char* old="[1,1,1,0.75,40,0,0]";
    JsonTree legacy;
    NX_EXPECT(legacy.parse(old,strlen(old))&&recipe.read(legacy.root())&&recipe.sunRadius==0&&recipe.quality==1);
    const char* invalid="[5,1,1,0.75,40,0,0,3,11]";
    JsonTree bad;
    NX_EXPECT(bad.parse(invalid,strlen(invalid))&&!recipe.read(bad.root()));
}
NX_TEST(nativeBakeQualityPresets)
{
    u32 calls=0;
    const auto sample=[&](Vec2 p)
    {
        ++calls;ModelBake::TexelLighting lit{};
        lit.rgb={p.x>=0?1.f:0.f,0,0};lit.sun=lit.rgb.x;lit.gradient[0]={lit.rgb.x,0,0};return lit;
    };
    for(u32 preset=0;preset<4;++preset)
    {
        calls=0;const auto lit=ModelBake::qualityTexel({0,0},sample,preset,true,true);
        const u32 expected[]={1,5,4,16};
        NX_EXPECT(calls==expected[preset]&&lit.rgb.x==(preset==0?1.f:.5f)&&lit.gradient[0].x==lit.rgb.x);
    }
    const auto read=[](const char* json,ModelBake& recipe)
    {
        JsonTree tree;return tree.parse(json,strlen(json))&&recipe.read(tree.root());
    };
    ModelBake recipe;
    NX_EXPECT(read("[3,1,1,0.75,40,0,0,3]",recipe)&&recipe.quality==3);
    NX_EXPECT(read("[1,1,1,0.75,40,0,0]",recipe)&&recipe.quality==1);
    NX_EXPECT(!read("[3,1,1,0.75,40,0,0,1.5]",recipe));
    NX_EXPECT(!read("[3,1,1,0.75,40,0,0]",recipe));
    NX_EXPECT(!read("[3,1,1,0.75,40,0,0,4]",recipe));
    ModelData model;recipe.quality=1;
    const auto balanced=OfflineModelBake::fingerprint(recipe,model);
    recipe.quality=3;NX_EXPECT(OfflineModelBake::fingerprint(recipe,model)!=balanced);
    recipe.quality=1;NX_EXPECT(OfflineModelBake::fingerprint(recipe,model)==balanced);
}
NX_TEST(nativeAdaptiveIndirectChartSampling)
{
    NX_EXPECT(!ModelBake::adaptiveIndirectChart(false,true,1,true));
    NX_EXPECT(!ModelBake::adaptiveIndirectChart(true,false,1,true));
    NX_EXPECT(!ModelBake::adaptiveIndirectChart(true,true,.01f,false));
    NX_EXPECT(ModelBake::adaptiveIndirectChart(true,true,.03f,false));
    NX_EXPECT(ModelBake::adaptiveIndirectChart(true,true,0,true));
    unsigned calls=0;
    const auto sample=[&](Vec2 p)
    {
        ++calls;ModelBake::TexelLighting lit{};
        lit.rgb={p.x>=0?.2f:0.f,0,0};return lit;
    };
    const auto flat=ModelBake::qualityTexel({0,0},sample,1,
        ModelBake::adaptiveIndirectChart(true,true,.01f,false),false);
    NX_EXPECT(calls==1&&flat.rgb.x==.2f);
    calls=0;
    const auto edge=ModelBake::qualityTexel({0,0},sample,1,
        ModelBake::adaptiveIndirectChart(true,true,.2f,false),false);
    NX_EXPECT(calls==5&&fabsf(edge.rgb.x-.1f)<.0001f);
    calls=0;
    const auto directional=[&](Vec2 p)
    {
        ++calls;ModelBake::TexelLighting lit{};
        lit.rgb={.1f,0,0};lit.gradient[0]={p.x>=0?1.f:0.f,0,0};return lit;
    };
    const auto slope=ModelBake::qualityTexel({0,0},directional,1,
        ModelBake::adaptiveIndirectChart(true,true,0,true),true);
    NX_EXPECT(calls==5&&slope.gradient[0].x==.5f);
}
NX_TEST(nativeOfflineAdaptiveDiagonalCoverage)
{
    unsigned calls=0;
    const auto corner=[&](Vec2 p)
    {
        ++calls;ModelBake::TexelLighting lit{};
        const float value=p.x>0&&p.y<0?1.f:0.f;
        lit.rgb={value,0,0};lit.sun=value;lit.gradient[0]={value,0,0};return lit;
    };
    const auto legacy=ModelBake::qualityTexel({0,0},corner,1,true,true);
    NX_EXPECT(calls==3&&legacy.rgb.x==0);
    calls=0;
    const auto offline=ModelBake::qualityTexel({0,0},corner,1,true,true,true);
    NX_EXPECT(calls==5&&offline.rgb.x==.25f&&offline.sun==.25f&&offline.gradient[0].x==.25f);
    calls=0;
    const auto flat=[&](Vec2)
    {
        ++calls;ModelBake::TexelLighting lit{};lit.rgb={.2f,0,0};return lit;
    };
    NX_EXPECT(ModelBake::qualityTexel({0,0},flat,1,true,false,true).rgb.x==.2f&&calls==5);
    calls=0;
    NX_EXPECT(ModelBake::qualityTexel({0,0},flat,1,false,false,true).rgb.x==.2f&&calls==1);
    for(u32 preset=0;preset<4;++preset)
    {
        calls=0;ModelBake::qualityTexel({0,0},corner,preset,true,true,true);
        const u32 expected[]={1,5,4,16};NX_EXPECT(calls==expected[preset]);
    }
}
NX_TEST(nativeAdaptiveShadowLightmapSampling)
{
    u32 calls=0;
    const auto sample=[&](Vec2 p)
    {
        ++calls;ModelBake::TexelLighting result{};
        const float visible=p.x>=0?1.f:0.f;
        result.rgb={visible,visible,visible};result.sun=visible;
        result.gradient[0]={visible,0,0};return result;
    };
    const auto edge=ModelBake::adaptiveShadowTexel({0,0},sample,true,true);
    NX_EXPECT(calls==5&&edge.rgb.x==.5f&&edge.sun==.5f&&edge.gradient[0].x==.5f);
    calls=0;
    const auto flat=ModelBake::adaptiveShadowTexel({1,0},sample,true,true);
    NX_EXPECT(calls==3&&flat.rgb.x==1);
    calls=0;
    const auto legacy=ModelBake::adaptiveShadowTexel({0,0},sample,false,true);
    NX_EXPECT(calls==1&&legacy.rgb.x==1);
    // Real box shadow crosses a texel on a planar UV2 receiver.
    ModelData model;ModelBake recipe;recipe.sun=1;recipe.ambient=0;recipe.shadow=1;
    recipe.boxCount=1;recipe.boxes[0]={{2.55f,1,2},{.5f,.01f,10},{0,0,0,1}};
    const gpu::Color white{1,1,1,1};
    auto& mesh=model.mesh;
    mesh.vertex({0,0,0},{0,1,0},white,0,0);
    mesh.vertex({4,0,0},{0,1,0},white,1,0);
    mesh.vertex({0,0,4},{0,1,0},white,0,1);
    mesh.vertex({4,0,4},{0,1,0},white,1,1);
    mesh.triangle(0,1,2);mesh.triangle(1,3,2);
    ModelPart part{};part.count[0]=6;model.parts.push(part);
    MeshData out;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    const Mat4 world=Mat4::scale({1,1,1});
    if(!recipe.atlas(mesh,world,out,pixels,side,&uv,&model)||side!=16)
    {NX_EXPECT(false);return;}
    bool lit=false,shadowed=false,partial=false;
    for(u32 i=0;i<side*side;++i)
    {
        const auto alpha=pixels[i*4+3];
        lit=lit||alpha==191;shadowed=shadowed||alpha==255;partial=partial||(alpha>191&&alpha<255);
    }
    NX_EXPECT(lit&&shadowed&&partial);
    NX_EXPECT(recipe.atlas(mesh,world,out,pixels,side,nullptr,&model));
    for(u32 i=0;i<side*side;++i)NX_EXPECT(pixels[i*4+3]==255);
}
NX_TEST(nativeLightmapChartBudget)
{
    // Two large charts cannot both fit in a 32-square atlas with
    // three small charts. Retain the largest-area chart's detail
    // and only reduce resolution as far as the budget requires.
    ModelBake::Chart charts[]={{0,0,32,20},{0,0,32,1},{0,0,8,1},{0,0,8,1},{0,0,8,1}};
    NX_EXPECT(ModelBake::fitChartBudget(charts,5,32));
    NX_EXPECT(charts[0].tile==16&&charts[1].tile==8);
    for(u32 i=0;i<5;++i)
    {
        const auto& a=charts[i];
        NX_EXPECT(a.x+a.tile<=32&&a.y+a.tile<=32);
        for(u32 j=i+1;j<5;++j)
        {
            const auto& b=charts[j];
            NX_EXPECT(a.x+a.tile<=b.x||b.x+b.tile<=a.x||a.y+a.tile<=b.y||b.y+b.tile<=a.y);
        }
    }
    ModelBake::Chart uneven[]={{0,0,32,40},{0,0,32,2},{0,0,8,1}};
    NX_EXPECT(ModelBake::fitChartBudget(uneven,3,32));
    NX_EXPECT(uneven[0].tile==16&&uneven[1].tile==8);
    NX_EXPECT(!ModelBake::fitChartBudget(uneven,3,8));
}
NX_TEST(nativeMeshBakeOcclusion)
{
    const gpu::Color white{1,1,1,1};
    MeshData mesh;
    mesh.vertex({-2,1,-2},{0,1,0},white,0,0);
    mesh.vertex({2,1,-2},{0,1,0},white,1,0);
    mesh.vertex({0,1,2},{0,1,0},white,0,1);
    mesh.triangle(0,1,2);
    ModelPart part{};part.count[0]=3;
    MeshBakeOcclusion tree;
    NX_EXPECT(tree.build(mesh,&part,1,Mat4::scale({1,1,1})));
    NX_EXPECT(tree.blocked({0,0,0},{0,1,0},2,~0u));
    NX_EXPECT(!tree.blocked({0,0,0},{0,1,0},.5f,~0u));
    NX_EXPECT(!tree.blocked({0,0,0},{0,1,0},2,0));
    NX_EXPECT(!tree.blocked({4,0,0},{0,1,0},2,~0u));
    ModelBake recipe;recipe.ambient=0;recipe.shadow=1;
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0}).x>0);
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0},&tree).x==0);
    MeshBakeNeighbours neighbours;neighbours.meshes[0]=&tree;neighbours.count=1;
    NX_EXPECT(neighbours.blocked({0,0,0},{0,1,0},2));
    NX_EXPECT(recipe.lightAt({0,0,0},{0,1,0},nullptr,~0u,&neighbours).x==0);
    MeshData receiver,baked;receiver.vertex({0,0,0},{0,1,0},white,0,0);
    receiver.vertex({.1f,0,0},{0,1,0},white,1,0);receiver.vertex({0,0,.1f},{0,1,0},white,0,1);receiver.triangle(0,1,2);
    NX_EXPECT(recipe.mesh(receiver,Mat4::scale({1,1,1}),baked,&neighbours));
    NX_EXPECT(baked.vertices.count()==3&&baked.vertices[0].r==0);
    ModelBake::Chart charts[]={{0,0,32,10},{0,0,16,2},{0,0,8,1}};
    NX_EXPECT(!ModelBake::packCharts(charts,3,32));
    NX_EXPECT(ModelBake::packCharts(charts,3,64));
    NX_EXPECT(charts[0].x==0&&charts[0].y==0&&charts[1].x>=32&&charts[2].x>=32);
}
NX_TEST(nativeOfflineModelBake)
{
    ModelData model;ModelBake recipe;recipe.sun=0;
    const gpu::Color white{1,1,1,1};
    model.mesh.vertex({0,0,0},{0,1,0},white,.25f,.5f);
    model.mesh.vertex({1,0,0},{0,1,0},white,.75f,.5f);
    model.mesh.vertex({0,0,1},{0,1,0},white,.25f,.75f);
    model.mesh.triangle(0,1,2);
    ModelPart part{};part.count[0]=3;part.color=white;part.rough=1;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    model.parts.push(part);
    const Mat4 world=Mat4::scale({2,1,3});
    std::string blob;
    NX_EXPECT(OfflineModelBake::encode(recipe,model,world,blob));
    MeshData mesh;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    const auto* bytes=reinterpret_cast<const u8*>(blob.data());
    NX_EXPECT(OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,true,true,mesh,pixels,uv,side));
    if(side!=8||mesh.vertices.count()!=3||uv.count()!=3){NX_EXPECT(false);return;}
    NX_EXPECT(mesh.vertices[0].u==.25f&&uv[0].u==1.5f/8&&pixels.count()==8*8*4);
    NX_EXPECT(OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,false,false,mesh,pixels,uv,side));
    NX_EXPECT(side==0&&mesh.vertices.count()==3&&mesh.vertices[0].u==.25f&&mesh.vertices[0].r==static_cast<u8>(recipe.lightAt({0,0,0},{0,1,0}).x*255+.5f));
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size()-1,model,world,recipe,true,true,mesh,pixels,uv,side));
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size(),model,Mat4::scale({3,1,3}),recipe,true,true,mesh,pixels,uv,side));
    // A changed lighting recipe must never reuse stale irradiance.
    recipe.ambient=.25f;
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,true,true,mesh,pixels,uv,side));
    recipe.ambient=1;
    recipe.lightCount=1;recipe.lights[0]={{0,1,0},{1,1,1},{0,-1,0},2,-2,-2,true};
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,false,false,mesh,pixels,uv,side));
    recipe.lightCount=0;
    // Old exports remain playable, with the legacy geometry-only check.
    std::string legacy=blob,header;
    OfflineModelBake::put(header,OfflineModelBake::legacyVersion);
    legacy.replace(4,4,header);
    header.clear();const auto oldHash=OfflineModelBake::geometry(model);
    OfflineModelBake::put(header,static_cast<u32>(oldHash));OfflineModelBake::put(header,static_cast<u32>(oldHash>>32));
    legacy.replace(24,8,header);
    NX_EXPECT(OfflineModelBake::decode(reinterpret_cast<const u8*>(legacy.data()),legacy.size(),model,world,recipe,true,true,mesh,pixels,uv,side));
    blob.back()^=1;
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,true,true,mesh,pixels,uv,side));
    NX_EXPECT(OfflineModelBake::validName("bp-lightmap-12.bin")&&!OfflineModelBake::validName("bp-lightmap-../x.bin"));
}
NX_TEST(nativeDirectionalSunLightmap)
{
    ModelBake recipe;recipe.ambient=0;recipe.sun=1;recipe.shadow=1;
    float strength=0;
    recipe.lightAt({0,0,0},{0,1,0},nullptr,~0u,nullptr,&strength);
    NX_EXPECT(strength==1&&ModelBake::encodeSunStrength(strength)==191);
    recipe.lightAt({0,0,0},{0,-1,0},nullptr,~0u,nullptr,&strength);
    NX_EXPECT(strength==0&&ModelBake::encodeSunStrength(strength)==255);
    recipe.boxCount=1;recipe.boxes[0]={{0,1,0},{2,.1f,2},{0,0,0,1}};
    recipe.lightAt({0,0,0},{0,1,0},nullptr,~0u,nullptr,&strength);
    NX_EXPECT(strength==0);
    recipe.boxCount=0;
    ModelData model;const gpu::Color white{1,1,1,1};
    model.mesh.vertex({0,0,0},{0,1,0},white,0,0);
    model.mesh.vertex({1,0,0},{0,1,0},white,1,0);
    model.mesh.vertex({0,0,1},{0,1,0},white,0,1);
    model.mesh.triangle(0,1,2);
    ModelPart part{};part.count[0]=3;part.color=white;part.rough=1;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    model.parts.push(part);
    const Mat4 world;MeshData out;GrowArray<u8,MemTag::General> pixels;
    GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    if(!recipe.atlas(model.mesh,world,out,pixels,side,&uv,&model)||!pixels.count()){NX_EXPECT(false);return;}
    NX_EXPECT(pixels[3]==191);
    std::string blob;
    if(!OfflineModelBake::encode(recipe,model,world,blob)){NX_EXPECT(false);return;}
    const auto* bytes=reinterpret_cast<const u8*>(blob.data());
    NX_EXPECT(OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,true,true,out,pixels,uv,side)&&pixels[3]==191);
    NX_EXPECT(OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,true,false,out,pixels,uv,side)&&pixels[3]==255);
}
NX_TEST(nativeDirectionalLocalLightmap)
{
    ModelBake recipe;recipe.sun=recipe.ambient=0;
    recipe.lightCount=1;recipe.lights[0]={{1,1,0},{1,0,0},{0,-1,0},4,-2,-2,true};
    Vec3 slope[3]={};
    const auto rgb=recipe.lightAt({0,0,0},{0,1,0},nullptr,~0u,nullptr,nullptr,slope);
    NX_EXPECT(rgb.x>0&&slope[0].x>0&&slope[0].y>0&&slope[1].dot(slope[1])==0);
    recipe.boxCount=1;recipe.boxes[0]={{.5f,.5f,0},{.2f,.2f,.2f},{0,0,0,1}};
    recipe.lightAt({0,0,0},{0,1,0},nullptr,~0u,nullptr,nullptr,slope);
    NX_EXPECT(slope[0].dot(slope[0])==0);
    recipe.boxCount=0;recipe.lightCount=0;recipe.patchCount=1;
    recipe.patches[0]={{1,1,0},{0,-1,0},{0,1,0},1};
    recipe.lightAt({0,0,0},{0,1,0},nullptr,~0u,nullptr,nullptr,slope);
    NX_EXPECT(slope[1].x>0&&slope[1].y>0);
    NX_EXPECT(ModelBake::encodeGradient(0)==128&&ModelBake::encodeGradient(-4)==1&&ModelBake::encodeGradient(4)==255);
    ModelData model;const gpu::Color white{1,1,1,1};
    model.mesh.vertex({0,0,0},{0,1,0},white,0,0);
    model.mesh.vertex({1,0,0},{0,1,0},white,1,0);
    model.mesh.vertex({0,0,1},{0,1,0},white,0,1);
    model.mesh.triangle(0,1,2);
    ModelPart part{};part.count[0]=3;part.color=white;part.rough=1;
    part.texture=part.materialMap=part.emissiveMap=part.occlusionMap=-1;part.normalMap=0;
    model.parts.push(part);
    const Mat4 world;MeshData out;GrowArray<u8,MemTag::General> pixels;
    GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    std::string blob;
    if(!OfflineModelBake::encode(recipe,model,world,blob)){NX_EXPECT(false);return;}
    const auto* bytes=reinterpret_cast<const u8*>(blob.data());
    NX_EXPECT(OfflineModelBake::get(bytes+4)==OfflineModelBake::directionalVersion);
    if(!OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,true,true,out,pixels,uv,side)){NX_EXPECT(false);return;}
    NX_EXPECT(side==8&&pixels.count()==8*8*16&&pixels[8*8*8]>128);
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size()-1,model,world,recipe,true,true,out,pixels,uv,side));
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,false,false,out,pixels,uv,side));
}
NX_TEST(nativePhysicalLightmapEligibility)
{
    ModelData model;ModelBake recipe;
    const gpu::Color white{1,1,1,1};
    model.mesh.vertex({0,0,0},{0,1,0},white,0,0);
    model.mesh.vertex({1,0,0},{0,1,0},white,1,0);
    model.mesh.vertex({0,0,1},{0,1,0},white,0,1);
    model.mesh.triangle(0,1,2);
    ModelPart part{};part.count[0]=3;part.color=white;part.rough=.2f;part.metal=.8f;
    part.texture=part.normalMap=part.materialMap=part.emissiveMap=part.occlusionMap=-1;
    model.parts.push(part);
    NX_EXPECT(!recipe.eligible(model,false)&&recipe.staticEligible(model,false));
    NX_EXPECT(recipe.atlasEligible(model,true,false)&&!recipe.atlasEligible(model,false,false));
    std::string blob;const Mat4 world;
    NX_EXPECT(OfflineModelBake::encode(recipe,model,world,blob));
    MeshData mesh;GrowArray<u8,MemTag::General> pixels;GrowArray<gpu::LightmapUv,MemTag::General> uv;u32 side=0;
    const auto* bytes=reinterpret_cast<const u8*>(blob.data());
    NX_EXPECT(OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,true,true,mesh,pixels,uv,side)&&side==8);
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,false,false,mesh,pixels,uv,side));
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,true,false,mesh,pixels,uv,side));
    model.parts[0].metal=0;model.parts[0].rough=1;
    NX_EXPECT(!OfflineModelBake::decode(bytes,blob.size(),model,world,recipe,false,false,mesh,pixels,uv,side));
    model.parts[0].see=true;
    NX_EXPECT(!recipe.atlasEligible(model,true,false)&&!OfflineModelBake::encode(recipe,model,world,blob));
}
NX_TEST(nativeBakedBoxMesh)
{
    u8 pixels[16*16*4];
    memset(pixels,255,sizeof(pixels));
    MeshData mesh;
    for(unsigned face=0;face<6;++face)if(!appendBakedSurface(pixels,16,face,mesh)){NX_EXPECT(false);return;}
    NX_EXPECT(mesh.vertices.count()==6*81&&mesh.indices.count()==6*384);
    for(unsigned face=0;face<6;++face)
    {
        const auto& first=mesh.vertices[face*81];
        const auto& a=mesh.vertices[mesh.indices[face*384]],&b=mesh.vertices[mesh.indices[face*384+1]],&c=mesh.vertices[mesh.indices[face*384+2]];
        const auto normal=Vec3(b.x-a.x,b.y-a.y,b.z-a.z).cross(Vec3(c.x-a.x,c.y-a.y,c.z-a.z));
        NX_EXPECT(first.u==0&&first.v==0&&normal.dot(bakedGeometry::normal(face))>0);
    }
}
NX_TEST(nativeBakedBoxRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool built=doc.createPlacedPrimitive("Screen","box","0,0,0",id,error)&&
        doc.setVisualActorProperty(id,0,"angles","0,35,0",error)&&
        doc.setSceneLighting("Screen","bakeResolution","16",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(built);if(!built)return;
    r.platform.files["project/main/screen.json"]="{\"title\":\"Baked box\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}r.step(10);
    NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;const auto entity=world.findNamed("Cube");NX_EXPECT(entity);if(!entity)return;
    const auto* a=world.space().getAppearance(entity);
    NX_EXPECT(a&&a->bakedSurface&&!a->bakedLightmap);
}
NX_TEST(nativeTexturedLightmapRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool built=doc.createPlacedPrimitive("Screen","plane","0,0,0",id,error)&&
        doc.setVisualActorProperty(id,0,"skin","asset:picture/ground.tga",error)&&
        doc.setSceneLighting("Screen","bakeResolution","16",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(built);if(!built)return;
    // Uncompressed 2x2 24-bit top-origin TGA.
    const u8 image[]={0,0,2,0,0,0,0,0,0,0,0,0,2,0,2,0,24,32,255,0,0,0,255,0,0,0,255,255,255,255};
    r.platform.files["project/main/asset/picture/ground.tga"]=std::string(reinterpret_cast<const char*>(image),sizeof(image));
    r.platform.files["project/main/screen.json"]="{\"title\":\"Textured bake\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}r.step(10);
    NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;const auto entity=world.findNamed("Plane");NX_EXPECT(entity);if(!entity)return;
    const auto* a=world.space().getAppearance(entity);
    NX_EXPECT(a&&a->texture&&a->bakedSurface&&!a->bakedLightmap);
}
NX_TEST(nativeReflectionProbeProjection)
{
    using namespace reflectionProbe;
    const Vec3 center{10,0,0},halfSize{2,3,4},way{0,0,1};
    const auto same=projectedDirection(center,way,center,halfSize);
    NX_EXPECT(same==way);
    const auto shifted=projectedDirection({11,0,0},way,center,halfSize);
    NX_EXPECT(shifted.x>0.24f&&shifted.x<0.25f&&shifted.z>0.96f);
    NX_EXPECT(projectedDirection({13,0,0},way,center,halfSize)==way);
    NX_EXPECT(projectedDirection({11,0,0},way,center,{})==way);
    const auto negative=projectedDirection({11,0,0},{0,0,-1},center,halfSize);
    NX_EXPECT(negative.x>0.24f&&negative.z<-.96f);
    gpu::View view;view.probeCenter=center;view.probeHalf=halfSize;
    gpu::ViewUniforms uniforms;gpu::fillView(uniforms,view,false);
    NX_EXPECT(uniforms.probeHalf[3]==0&&uniforms.probeCenter[0]==10);
}
NX_TEST(nativeReflectionProbeOverlap)
{
    using namespace reflectionProbe;
    NX_EXPECT(influence(0,10)==1.f&&influence(25,10)==.25f&&influence(100,10)==0.f);
    NX_EXPECT(blendStep(1,0)==0&&blendStep(0,1)==blendSteps&&blendStep(1,1)==blendSteps/2);
    NX_EXPECT(blendStep(3,1)==blendSteps/4);
    GrowArray<u8,MemTag::General> first,second,out;
    if(!first.reserve(panoramaBytes)||!second.reserve(panoramaBytes)||!out.reserve(panoramaBytes)){NX_EXPECT(false);return;}
    first.resize(panoramaBytes);second.resize(panoramaBytes);out.resize(panoramaBytes);
    memset(first.begin(),0,panoramaBytes);memset(second.begin(),200,panoramaBytes);
    blendPanorama(first.begin(),second.begin(),out.begin(),blendSteps/2);
    NX_EXPECT(out[0]==100&&out[1]==100&&out[2]==100&&out[3]==255&&out[panoramaBytes-4]==100);
    blendPanorama(first.begin(),second.begin(),out.begin(),0);
    NX_EXPECT(out[0]==0&&out[3]==255);
    blendPanorama(first.begin(),second.begin(),out.begin(),blendSteps);
    NX_EXPECT(out[0]==200&&out[3]==255);
}
NX_TEST(nativeDualProbeShaderSource)
{
    using namespace gpu;
    const auto hlsl=probeShaders::dualProbeHlsl(shaders::kMeshSource);
    NX_EXPECT(!hlsl.empty()&&hlsl.find("register(t14)")!=std::string::npos);
    NX_EXPECT(hlsl.find("projectedEnvironment(place, way, rough)")!=std::string::npos);
    NX_EXPECT(hlsl.find("clusterMap : register(t13)")!=std::string::npos);
    NX_EXPECT(hlsl.find("float4x4 tileShadow[16]") < hlsl.find("float4 probeCenter, probeHalf;"));
    NX_EXPECT(hlsl.find("float3 projectedEnvironment(") < hlsl.find("float3 mirroredAt("));
    NX_EXPECT(hlsl.find("if (reflectBox[1].w > 0.5)") < hlsl.find("seen = projectedEnvironment(place, way, rough)"));
    NX_EXPECT(probeShaders::dualProbeHlsl("unrecognised source").empty());
    std::string pixel="skyAt(probeWay(place,reflect(-toEye,normal)),rough)";
    NX_EXPECT(probeShaders::patchLightmap(pixel)&&pixel=="mirroredAt(place,reflect(-toEye,normal),rough)");
    NX_EXPECT(!probeShaders::patchLightmap(pixel));
    std::string common,shading;
    NX_EXPECT(probeShaders::dualProbeGlsl(shaders::kMeshCommon,shaders::kShade,shaders::kMeshFinish,common,shading,false));
    NX_EXPECT(common.find("vec4 secondProbeCenter")!=std::string::npos&&shading.find("textureLod(secondProbeImage,")!=std::string::npos);
    NX_EXPECT(common.find("mat4 tileShadow[16]") < common.find("vec4 probeCenter, probeHalf;"));
    NX_EXPECT(shading.find("vec3 projectedEnvironment(") < shading.find("vec3 mirroredAt("));
    NX_EXPECT(shading.find("if (reflectBox[1].w > 0.5)") < shading.find("return projectedEnvironment(place, way, rough)"));
    NX_EXPECT(probeShaders::dualProbeGlsl(shaders::kMeshCommon,shaders::kShade,shaders::kMeshFinish,common,shading,true));
    NX_EXPECT(shading.find("uniform sampler2D effectExtra1;")!=std::string::npos&&shading.find("secondProbeImage")==std::string::npos);
    NX_EXPECT(!probeShaders::dualProbeGlsl("",shaders::kShade,shaders::kMeshFinish,common,shading,true));
    View view;view.secondProbeCenter={1,2,3};view.secondProbeHalf={4,5,6};view.secondProbeWeight=.25f;
    view.probeRadius=12;view.secondProbeRadius=8;
    ViewUniforms base;fillView(base,view,false);
    const auto enabled=probeViewUniforms(base,view,true,8);
    NX_EXPECT(enabled.center[0]==1&&enabled.center[3]==.25f&&enabled.half[3]==1);
    NX_EXPECT(enabled.info[0]==8&&enabled.info[1]==12&&enabled.info[2]==8&&enabled.info[3]==1);
    const auto disabled=probeViewUniforms(base,view,false,8);
    NX_EXPECT(disabled.center[3]==0&&disabled.info[3]==0&&disabled.base.probeHalf[3]==base.probeHalf[3]);
}
NX_TEST(nativeReflectionProbeSurfaceInfluence)
{
    using namespace reflectionProbe;
    const Vec3 first{0,0,0},second{8,0,0};
    NX_EXPECT(surfaceBlend(first,first,6,second,6,.9f)==0.f);
    NX_EXPECT(surfaceBlend(second,first,6,second,6,.1f)==1.f);
    NX_EXPECT(fabsf(surfaceBlend({4,0,0},first,6,second,6,.1f)-.5f)<.00001f);
    NX_EXPECT(surfaceBlend({20,0,0},first,6,second,6,.25f)==.25f);
    NX_EXPECT(surfaceBlend({4,0,0},first,0,second,0,.75f)==.75f);
    const float nearEdge=surfaceBlend({0,5.999f,0},first,6,second,6,.25f);
    NX_EXPECT(fabsf(nearEdge-.25f)<.001f);
    NX_EXPECT(surfaceBlend({4,0,0},first,10,second,5,.5f)<.2f);
}
NX_TEST(nativeHdrReflectionProbe)
{
    using namespace reflectionProbe;
    GrowArray<float,MemTag::General> faces,first,second,out;
    if(!faces.reserve(6*faceBytes)||!first.reserve(panoramaBytes)||!second.reserve(panoramaBytes)||!out.reserve(panoramaBytes)){NX_EXPECT(false);return;}
    faces.resize(6*faceBytes);first.resize(panoramaBytes);second.resize(panoramaBytes);out.resize(panoramaBytes);
    for(auto& v:faces)v=4;
    gpu::Color sky{},ground{};
    assembleHdr(faces.begin(),first.begin(),sky,ground);
    NX_EXPECT(fabsf(sky.r-4)<.001f&&fabsf(ground.g-4)<.001f&&first[0]==4&&first[3]==1);
    for(auto& v:second)v=8;
    blendHdr(first.begin(),second.begin(),out.begin(),blendSteps/2);
    NX_EXPECT(out[0]==6&&out[1]==6&&out[3]==1&&out[panoramaBytes-4]==6);
    NX_EXPECT(radiance(-1)==0&&radiance(8)==8);
}
NX_TEST(nativeHalfReflectionRadiance)
{
    using namespace reflectionProbe;
    NX_EXPECT(encodeHalf(1)==0x3c00&&encodeHalf(4)==0x4400&&encodeHalf(65504)==0x7bff);
    NX_EXPECT(decodeHalf(0x3c00)==1&&decodeHalf(0x4400)==4&&decodeHalf(0x7bff)==65504);
    NX_EXPECT(decodeHalf(1)==1.f/16777216.f&&encodeHalf(1.f/16777216.f)==1);
    NX_EXPECT(encodeHalf(-1)==0&&decodeHalf(0x7e00)==0&&decodeHalf(0x7c00)==65504);
    NX_EXPECT(fabsf(decodeHalf(encodeHalf(3.14159f))-3.14159f)<.002f);
}
NX_TEST(nativeSphericalReflectionMips)
{
    using namespace reflectionProbe;
    float hdr[8*4*4]={},next[4*2*4]={};
    for(u32 i=0;i<8*4*4;i+=4){hdr[i]=4;hdr[i+1]=8;hdr[i+2]=2;hdr[i+3]=1;}
    filterMip(hdr,8,4,next);
    for(u32 i=0;i<4*2*4;i+=4)
        NX_EXPECT(fabsf(next[i]-4)<.001f&&fabsf(next[i+1]-8)<.001f&&next[i+3]==1);
    u8 source[8*4*4]={},mip[4*2*4]={};
    for(u32 y=0;y<4;++y)source[(y*8+7)*4]=255;
    filterMip(source,8,4,mip);
    NX_EXPECT(mip[0]>0&&mip[(4-1)*4]>0&&mip[3]==255);
    NX_EXPECT(sphereTap(0,-1,8,4)==4*4);
    NX_EXPECT(sphereTap(0,4,8,4)==(3*8+4)*4);
    NX_EXPECT(sphereTap(-1,2,8,4)==(2*8+7)*4);
    NX_EXPECT(mipCount(256,128)==9&&mipComponents(8,4)==(32+8+2+1)*4);
}
NX_TEST(nativeGgxReflectionRoughness)
{
    using namespace reflectionProbe;
    constexpr u32 w=16,h=8;
    float chain[(16*8+8*4+4*2+2+1)*4]={};
    for(u32 i=0;i<w*h*4;i+=4){chain[i]=4;chain[i+1]=8;chain[i+2]=2;chain[i+3]=1;}
    const u32 levels=mipCount(w,h);
    u32 mw=w,mh=h,offset=0;
    for(u32 level=1;level<levels;++level)
    {
        const u32 next=offset+mw*mh*4;
        filterRoughnessMip(chain,w,h,chain+offset,mw,mh,chain+next,level,levels);
        mw=mipDimension(mw);mh=mipDimension(mh);offset=next;
        for(u32 i=0;i<mw*mh*4;i+=4)
            NX_EXPECT(fabsf(chain[offset+i]-4)<.002f&&fabsf(chain[offset+i+1]-8)<.002f&&chain[offset+i+3]==1);
    }
    // Equal-area longitude halves must contribute equally to the final mip.
    u8 pixels[8*4*4]={},last[4]={};
    for(u32 y=0;y<4;++y)for(u32 x=0;x<4;++x)pixels[(y*8+x)*4]=200;
    filterRoughnessMip(pixels,8,4,pixels,2,1,last,3,4);
    NX_EXPECT(last[0]==100&&last[1]==0&&last[3]==255);
    float rgb[3];
    samplePanorama(chain,w,h,Vec3(-1,0,0),rgb);
    NX_EXPECT(fabsf(rgb[0]-4)<.001f&&fabsf(rgb[1]-8)<.001f);
}
NX_TEST(nativeGgxLongitudeReuse)
{
    using namespace reflectionProbe;
    // Nonuniform HDR panorama: longitude seam, polar rows and differing
    // RGB values expose a bad rotation, incorrect wrap or interpolation.
    constexpr u32 w=64,h=32,sw=32,sh=16;
    float chain[(w*h+sw*sh)*4]={};
    auto* source=chain+w*h*4;
    for(u32 y=0;y<sh;++y)for(u32 x=0;x<sw;++x)
    {
        const u32 at=(y*sw+x)*4;
        source[at]=static_cast<float>((x*17+y*11)%31)*.25f;
        source[at+1]=x==0?12.f:static_cast<float>(y)*.1f;
        source[at+2]=y==0||y==sh-1?8.f:1.f;
        source[at+3]=1;
    }
    float fast[16*8*4]={},reference[16*8*4]={};
    u32 mw=sw,mh=sh;
    for(u32 level=2;level<6;++level)
    {
        filterRoughnessMip(chain,w,h,source,mw,mh,fast,level,7);
        filterRoughnessMip(chain,w,h,source,mw,mh,reference,level,7,false);
        mw=mipDimension(mw);mh=mipDimension(mh);
        for(u32 i=0;i<mw*mh*4;++i)NX_EXPECT(fabsf(fast[i]-reference[i])<.005f);
    }
}
NX_TEST(nativeReflectionCapturePhases)
{
    using namespace reflectionProbe;
    CaptureSchedule capture;
    for(u32 face=0;face<6;++face)
    {
        NX_EXPECT(capture.phase==CapturePhase::Draw&&capture.face==face);
        capture.advance();
        NX_EXPECT(capture.phase==CapturePhase::Read&&capture.face==face);
        capture.advance();
    }
    NX_EXPECT(capture.phase==CapturePhase::Assemble&&capture.face==6);
    capture.advance();NX_EXPECT(capture.phase==CapturePhase::Upload);
    capture.advance();NX_EXPECT(capture.phase==CapturePhase::Complete);
    capture.advance();NX_EXPECT(capture.phase==CapturePhase::Complete);
    capture.reset();NX_EXPECT(capture.phase==CapturePhase::Draw&&capture.face==0);
    capture.advance();capture.reset();
    NX_EXPECT(capture.phase==CapturePhase::Draw&&capture.face==0);
}
NX_TEST(nativeReflectionProbeRefreshSchedule)
{
    using namespace reflectionProbe;
    NX_EXPECT(refreshDue(false,0,0,0));
    NX_EXPECT(!refreshDue(true,0,100,0));
    NX_EXPECT(!refreshDue(true,3,7,5));
    NX_EXPECT(refreshDue(true,3,8,5));
    NX_EXPECT(refreshDue(true,1,6,5));
}
NX_TEST(nativeReflectionProbePanorama)
{
    using namespace reflectionProbe;
    GrowArray<u8,MemTag::General> faces,pixels;
    if(!faces.reserve(6*faceBytes)||!pixels.reserve(panoramaBytes)){NX_EXPECT(false);return;}
    faces.resize(6*faceBytes);pixels.resize(panoramaBytes);
    for(u32 face=0;face<6;++face)
    {
        NX_EXPECT(faceOf(forward(face))==face);
        NX_EXPECT(sample(forward(face))==face*faceBytes+(side/2*side+side/2)*4);
        for(u32 i=0;i<faceBytes;i+=4){faces[face*faceBytes+i]=static_cast<u8>(face*40);faces[face*faceBytes+i+1]=0;faces[face*faceBytes+i+2]=0;faces[face*faceBytes+i+3]=255;}
    }
    u8 edge[3]={},left[3]={},right[3]={},centre[3]={};
    filtered(faces.begin(),Vec3(1,0,1),edge);
    filtered(faces.begin(),Vec3(1,0,0.9999f),left);
    filtered(faces.begin(),Vec3(0.9999f,0,1),right);
    filtered(faces.begin(),forward(4),centre);
    NX_EXPECT(edge[0]==80&&left[0]>=79&&left[0]<=81&&right[0]>=79&&right[0]<=81);
    NX_EXPECT(centre[0]==160&&edge[1]==0&&edge[2]==0);
    gpu::Color sky,ground;assemble(faces.begin(),pixels.begin(),sky,ground);
    NX_EXPECT(faceOf(direction(width/2,height/2))==0);
    NX_EXPECT(faceOf(direction(0,height/2))==1);
    NX_EXPECT(faceOf(direction(width/2,0))==2&&faceOf(direction(width/2,height-1))==3);
    NX_EXPECT(ground.r>sky.r&&pixels[3]==255);
}
NX_TEST(nativeReflectionPanoramaAxisReuse)
{
    using namespace reflectionProbe;
    GrowArray<u8,MemTag::General> ldr,pixels;
    GrowArray<float,MemTag::General> hdr,hdrPixels;
    if(!ldr.reserve(6*faceBytes)||!pixels.reserve(panoramaBytes)||
       !hdr.reserve(6*faceBytes)||!hdrPixels.reserve(panoramaBytes)){NX_EXPECT(false);return;}
    ldr.resize(6*faceBytes);pixels.resize(panoramaBytes);
    hdr.resize(6*faceBytes);hdrPixels.resize(panoramaBytes);
    for(u32 i=0;i<6*faceBytes;++i)
    {
        ldr[i]=static_cast<u8>((i*37u+i/side*11u)%251u);
        hdr[i]=static_cast<float>(ldr[i])*.0625f;
    }
    gpu::Color sky{},ground{},hdrSky{},hdrGround{};
    assemble(ldr.begin(),pixels.begin(),sky,ground);
    assembleHdr(hdr.begin(),hdrPixels.begin(),hdrSky,hdrGround);
    float ldrSum[2][3]={},hdrSum[2][3]={},weights[2]={};
    bool ldrMatches=true,hdrMatches=true;
    for(u32 y=0;y<height;++y)for(u32 x=0;x<width;++x)
    {
        const Vec3 d=direction(x,y);const u32 at=(y*width+x)*4,half=y<height/2?0u:1u;
        u8 byteReference[3]={};float floatReference[3]={};
        filtered(ldr.begin(),d,byteReference);
        filteredHdr(hdr.begin(),d,floatReference);
        const float weight=fabsf(d.y)*sqrtf(fmaxf(0,1-d.y*d.y));
        for(u32 c=0;c<3;++c)
        {
            ldrMatches=ldrMatches&&fabsf(static_cast<float>(pixels[at+c])-byteReference[c])<=1.f;
            hdrMatches=hdrMatches&&fabsf(hdrPixels[at+c]-floatReference[c])<.001f;
            ldrSum[half][c]+=weight*byteReference[c]/255.f;
            hdrSum[half][c]+=weight*floatReference[c];
        }
        ldrMatches=ldrMatches&&pixels[at+3]==255;
        hdrMatches=hdrMatches&&hdrPixels[at+3]==1.f;
        weights[half]+=weight;
    }
    NX_EXPECT(ldrMatches&&hdrMatches);
    const float ldrAmbient[2][3]={{sky.r,sky.g,sky.b},{ground.r,ground.g,ground.b}};
    const float hdrAmbient[2][3]={{hdrSky.r,hdrSky.g,hdrSky.b},{hdrGround.r,hdrGround.g,hdrGround.b}};
    for(u32 half=0;half<2;++half)for(u32 c=0;c<3;++c)
    {
        NX_EXPECT(fabsf(ldrAmbient[half][c]-ldrSum[half][c]/weights[half])<.001f);
        NX_EXPECT(fabsf(hdrAmbient[half][c]-hdrSum[half][c]/weights[half])<.001f);
    }
}
NX_TEST(nativeReflectionProbeLoadsOnBasicRenderer)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool built=doc.createPlacedPrimitive("Screen","reflectionProbe","1,2,3",id,error)&&
        doc.setVisualActorProperty(id,0,"probeRadius","12",error)&&doc.setVisualActorProperty(id,0,"probeRefresh","2",error)&&doc.setVisualActorProperty(id,0,"probeBox","5,3,7",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(built);if(!built)return;
    r.platform.files["project/main/screen.json"]="{\"title\":\"Probe\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}r.step(32);
    NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;const auto entity=world.findNamed("ReflectionProbe");NX_EXPECT(entity);
    const auto* probe=world.space().getSpatial(entity);
    NX_EXPECT(probe&&probe->probeRadius==12.f&&probe->probeAmbient==0.15f&&probe->probeRefresh==2.f&&probe->probeHalf.x==5.f&&probe->probeHalf.y==3.f&&probe->probeHalf.z==7.f);
}
NX_TEST(nativeAuthoredLightingAndSpotlightRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool built=doc.setSceneLighting("Screen","mode","enhanced",error)&&
        doc.createPlacedPrimitive("Screen","spotlight","0,3,0",id,error)&&
        doc.setVisualActorProperty(id,0,"lightIntensity","2",error)&&
        doc.setVisualActorProperty(id,0,"range","15",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(built);if(!built){NX_ERROR("Lighting: %s",error.c_str());return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Lighting\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}r.step(10);
    NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;const auto idLight=world.findNamed("SpotLight");NX_EXPECT(idLight);
    if(!idLight)return;
    const auto* light=world.space().light(idLight);
    NX_EXPECT(light&&light->range==15.f&&light->color.r==2.f&&light->shadows&&light->outer>0.f&&light->inner>light->outer);
    NX_EXPECT(!world.space().rays()&&world.space().look().reflections>0.f&&world.space().look().occlusion>0.f);
}
NX_TEST(nativeLaunchpadTutorialActorTriggersPlayer)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;std::string error,id,source;
    const bool built=blueprintProjectTemplate("first-person",doc,error)&&doc.createLaunchpadActor(id,error)&&doc.placeVisualActor("Screen",id,"0,0.2,-2",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(built);if(!built){NX_ERROR("Launchpad tutorial: %s",error.c_str());return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Launchpad\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}r.step(100);
    NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;const auto hero=world.findNamed("Player"),trigger=world.findNamed("Trigger");NX_EXPECT(hero&&trigger);if(!hero||!trigger)return;
    const auto* collider=world.space().getCollider(trigger);NX_EXPECT(collider&&!collider->wall&&collider->hits==(1u<<1));
    float maxHeight=0;r.platform.state.keys[static_cast<size_t>(Key::W)]=true;
    for(unsigned n=0;n<100;++n){r.step(1);const auto* spatial=world.space().getSpatial(hero);if(spatial)maxHeight=std::max(maxHeight,spatial->place.y);}
    r.platform.state.keys[static_cast<size_t>(Key::W)]=false;
    NX_EXPECT(!r.screens.failed()&&maxHeight>1.f);
}
NX_TEST(nativeAdditionalProjectTemplatesCompileAndRun)
{
    for(const std::string id:{"third-person","cinematic","flight","rolling-ball"})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
        BlueprintDocument doc;std::string error,source,bytes;
        if(!blueprintProjectTemplate(id,doc,error)||!compileBlueprint(doc,source,error)||!doc.serialize(bytes,error))
        {NX_ERROR("Template %s: %s",id.c_str(),error.c_str());NX_EXPECT(false);return;}
        for(const auto& g:doc.graphs)NX_EXPECT(!g.comments.empty());
        NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error)&&blueprintStageTemplateMedia(r.platform,doc.assetRoot,id,error));
        r.platform.files["project/main/screen.json"]="{\"title\":\"Template\"}";r.platform.files["project/main/main.as"]=source;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}r.step(120);
        NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;auto& world=*r.services.world;
        if(id=="third-person"){const auto hero=world.findNamed("Player");const auto* spatial=world.space().getSpatial(hero);NX_EXPECT(spatial!=nullptr);if(!spatial)return;const auto eye=world.space().cameraPlace();NX_EXPECT(std::abs(eye.z-spatial->place.z-5.f)<0.2f);}
        else if(id=="cinematic")
        {
            const auto boss=world.findNamed("Boss");
            NX_EXPECT(boss&&doc.visualAssets().size()==1&&world.findNamed("Left stage light")&&world.findNamed("Boss dais"));
            r.step(300);NX_EXPECT(!r.screens.failed());
            const auto* appearance=world.space().getAppearance(boss);
            NX_EXPECT(appearance&&appearance->material&&std::abs(appearance->metal-0.65f)<0.01f&&std::abs(appearance->rough-0.28f)<0.01f);
        }
        else
        {
            const auto hero=world.findNamed(id=="flight"?"Aircraft":"Player Ball");
            const auto* spatial=world.space().getSpatial(hero);NX_EXPECT(spatial!=nullptr);if(!spatial)return;
            NX_EXPECT(world.findNamed("Left gate")&&world.findNamed("Finish")&&world.findNamed("Control tower")&&world.findNamed("Second gate header"));
            if(id=="flight")NX_EXPECT(world.findNamed("Main wing")&&world.findNamed("Cockpit"));
            NX_EXPECT(source.find("bp_fn_UpdateCourse(")!=std::string::npos&&source.find("bp_fn_ResetCourse(")!=std::string::npos&&source.find("bp_fn_DrawCourseHUD(")!=std::string::npos);
            if(id=="rolling-ball")NX_EXPECT(world.space().getCollider(hero)!=nullptr);
            const Vec3 start=spatial->place;
            r.platform.state.keys[static_cast<size_t>(Key::W)]=true;r.step(45);
            r.platform.state.keys[static_cast<size_t>(Key::W)]=false;r.step(5);
            NX_EXPECT(!r.screens.failed()&&world.space().getSpatial(hero)->place.z<start.z-0.2f);
            r.platform.state.keys[static_cast<size_t>(Key::Shift)]=true;r.step(1);r.platform.state.keys[static_cast<size_t>(Key::Shift)]=false;r.step(3);
            NX_EXPECT(!r.screens.failed()&&std::abs(world.space().getSpatial(hero)->place.z)<0.25f);
        }
        NX_EXPECT(blueprintExportPackage(r.platform,doc,"extra-template.bp.zip",error));BlueprintDocument restored;NX_EXPECT(blueprintImportPackage(r.platform,"extra-template.bp.zip",restored,error)&&compileBlueprint(restored,source,error));
    }
}
NX_TEST(nativePhysicsPlaygroundTemplateUsesRealConstraints)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
    BlueprintDocument doc,reopened;std::string error,source,bytes;
    if(!blueprintProjectTemplate("physics-playground",doc,error)||!doc.serialize(bytes,error)||!reopened.load(bytes.data(),bytes.size(),error)||!compileBlueprint(reopened,source,error))
    {NX_ERROR("Physics Playground: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(source.find("Space::rope(")!=std::string::npos&&source.find("Space::spring(")!=std::string::npos&&source.find("Space::hinge(")!=std::string::npos);
    NX_EXPECT(source.find("Space::debugLine(")!=std::string::npos&&source.find("const Vec3 &in bp_arg_anchor")!=std::string::npos);
    const auto* link=reopened.function("Screen","DrawLink");NX_EXPECT(link&&link->parameters.size()==3&&link->parameters[0].constRef);
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error)&&blueprintStageTemplateMedia(r.platform,doc.assetRoot,"physics-playground",error));
    r.platform.files["project/main/screen.json"]="{\"title\":\"Physics Playground\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(45);NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;
    const auto bob=world.findNamed("Rope bob"),weight=world.findNamed("Spring weight"),door=world.findNamed("Hinged door");
    NX_EXPECT(bob&&weight&&door&&world.space().joints()==3);if(!bob||!weight||!door)return;
    const auto* spatial=world.space().getSpatial(bob);NX_EXPECT(spatial);if(!spatial)return;
    const Vec3 before=spatial->place;
    r.platform.state.keys[static_cast<size_t>(Key::Space)]=true;r.step(1);r.platform.state.keys[static_cast<size_t>(Key::Space)]=false;r.step(15);
    const auto after=world.space().getSpatial(bob)->place;
    NX_EXPECT(!r.screens.failed()&&std::abs(after.x-before.x)>0.05f&&world.space().joints()==3);
    NX_EXPECT((after-Vec3( -4,5,0)).length()<2.8f);
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"physics-playground.bp.zip",error));
    BlueprintDocument restored;NX_EXPECT(blueprintImportPackage(r.platform,"physics-playground.bp.zip",restored,error)&&compileBlueprint(restored,source,error));
}

NX_TEST(nativeLightingLabTemplateUsesNativeMaterialsAndMovingLight)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
    BlueprintDocument doc,reopened;std::string error,source,bytes;
    if(!blueprintProjectTemplate("lighting-lab",doc,error)||!doc.serialize(bytes,error)||!reopened.load(bytes.data(),bytes.size(),error)||!compileBlueprint(reopened,source,error))
    {NX_ERROR("Lighting Lab: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& graph:doc.graphs)NX_EXPECT(!graph.comments.empty());
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error)&&blueprintStageTemplateMedia(r.platform,doc.assetRoot,"lighting-lab",error));
    r.platform.files["project/main/screen.json"]="{\"title\":\"Lighting Lab\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(60);NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;
    const auto steel=world.findNamed("Polished steel"),ceramic=world.findNamed("Matte ceramic"),lamp=world.findNamed("Orbiting key light");
    NX_EXPECT(steel&&ceramic&&lamp);if(!steel||!ceramic||!lamp)return;
    const auto* polished=world.space().getAppearance(steel);const auto* matte=world.space().getAppearance(ceramic);
    NX_EXPECT(polished&&matte&&polished->material&&matte->material&&std::abs(polished->metal-1)<0.01f&&std::abs(matte->rough-0.82f)<0.01f);
    const auto* spatial=world.space().getSpatial(lamp);NX_EXPECT(spatial);if(!spatial)return;
    const Vec3 start=spatial->place;
    r.step(60);NX_EXPECT((world.space().getSpatial(lamp)->place-start).length()>0.5f);
    r.platform.state.keys[static_cast<size_t>(Key::Space)]=true;r.step(1);r.platform.state.keys[static_cast<size_t>(Key::Space)]=false;
    r.platform.state.keys[static_cast<size_t>(Key::Shift)]=true;r.step(1);r.platform.state.keys[static_cast<size_t>(Key::Shift)]=false;r.step(3);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"lighting-lab.bp.zip",error));
    BlueprintDocument restored;NX_EXPECT(blueprintImportPackage(r.platform,"lighting-lab.bp.zip",restored,error)&&compileBlueprint(restored,source,error));
}


NX_TEST(nativeVisualTerrainCallbacksAndCopyNodes)
{
    BlueprintDocument doc;doc.create();std::string error,source,bytes;
    bool ok=doc.addFunction("Height",error)&&doc.setFunctionSignature(6,{{"x","float"},{"z","float"}},"float",error);
    ok=ok&&doc.addNode(6,"multiply:float",0,0,error)&&doc.addNode(6,"multiply:float",0,0,error)&&
        doc.addNode(6,"add:float",0,0,error)&&doc.addNode(6,"return:function",0,0,error);
    ok=ok&&doc.connect(6,0,"arg_x",1,"a",error)&&doc.setInputValue(6,1,"b","0.1",error)&&
        doc.connect(6,0,"arg_z",2,"a",error)&&doc.setInputValue(6,2,"b","0.05",error)&&
        doc.connect(6,1,"result",3,"a",error)&&doc.connect(6,2,"result",3,"b",error)&&
        doc.connect(6,0,"then",4,"in",error)&&doc.connect(6,3,"result",4,"value",error);
    ok=ok&&doc.addFunction("Biome",error)&&doc.setFunctionSignature(7,{{"x","float"},{"z","float"}},"Color",error)&&
        doc.addNode(7,"less:float",0,0,error)&&doc.addNode(7,"select:Color",0,0,error)&&doc.addNode(7,"return:function",0,0,error)&&
        doc.connect(7,0,"arg_x",1,"a",error)&&doc.setInputValue(7,1,"b","0",error)&&
        doc.connect(7,1,"result",2,"condition",error)&&doc.setInputValue(7,2,"true","0,0,1,1",error)&&
        doc.setInputValue(7,2,"false","1,0,0,1",error)&&doc.connect(7,0,"then",3,"in",error)&&doc.connect(7,2,"result",3,"value",error);
    ok=ok&&doc.addNode(0,"space:sourced-land",0,0,error)&&doc.setInputValue(0,1,"colorFunction","Biome",error)&&
        doc.connect(0,0,"then",1,"in",error)&&doc.addNode(0,"api:Space:Space::set_copyDetail:bool",0,0,error)&&
        doc.connect(0,1,"then",2,"in",error)&&doc.setInputValue(0,2,"value","true",error)&&
        doc.addNode(0,"spawn:box",0,0,error)&&doc.setInputValue(0,3,"name","Instanced test",error)&&doc.connect(0,2,"then",3,"in",error)&&
        doc.addNode(0,"space:add-copy",0,0,error)&&doc.connect(0,3,"then",4,"in",error)&&doc.connect(0,3,"result",4,"actor",error)&&
        doc.setInputValue(0,4,"place","0,3,0",error)&&doc.setInputValue(0,4,"angles","0,45,0",error)&&
        doc.addNode(0,"quat:from-euler",0,0,error)&&doc.setInputValue(0,5,"angles","0,90,0",error)&&
        doc.addNode(0,"space:add-copy-quat",0,0,error)&&doc.connect(0,4,"then",6,"in",error)&&
        doc.connect(0,3,"result",6,"actor",error)&&doc.connect(0,5,"result",6,"rotation",error)&&
        doc.addNode(2,"render:space",0,0,error)&&doc.connect(2,0,"then",1,"in",error);
    if(!ok||!doc.serialize(bytes,error)||!compileBlueprint(doc,source,error))
    {NX_ERROR("Visual terrain authoring: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(source.find("LandRegion(this.bp_land_fill_0_1)")!=std::string::npos&&source.find("bp_fn_Height(px, pz)")!=std::string::npos&&source.find("Quat(angles)")!=std::string::npos);
    BlueprintDocument copy;NX_EXPECT(copy.load(bytes.data(),bytes.size(),error));
    NX_EXPECT(copy.renameFunction(6,"Slope",error)&&compileBlueprint(copy,source,error)&&source.find("bp_fn_Slope(px, pz)")!=std::string::npos);
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["project/main/screen.json"]="{\"title\":\"Terrain callback\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(1);NX_EXPECT(!r.screens.failed()&&r.services.world);if(r.screens.failed()||!r.services.world)return;
    auto& world=*r.services.world;auto& space=world.space();
    // Unlike heightAt, groundColor reads sourced colors only from resident regions.
    // This minimal graph has no camera node; supply a camera focus each update.
    for(int frame=1;frame<30;++frame)
    {
        space.setCamera({0,10,10},{0,0,0},60);
        r.step(1);
    }
    NX_EXPECT(!r.screens.failed()&&space.hasLand()&&space.copyDetail());
    NX_EXPECT(space.regions()>=2);
    NX_EXPECT(std::abs(space.heightAt(13.5f,7)-1.7f)<0.01f&&std::abs(space.heightAt(-40,0)+4.f)<0.01f);
    const auto west=space.groundColor(-40,6),east=space.groundColor(20,6);
    NX_EXPECT(west.b>0.9f&&east.r>0.9f);
    NX_EXPECT(west.r<0.1f&&west.g<0.1f&&east.b<0.1f&&east.g<0.1f);
    const auto actor=world.findNamed("Instanced test");
    const auto* a=actor?space.getAppearance(actor):nullptr;
    NX_EXPECT(a&&a->copies&&a->copies->each.count()==2);
}

NX_TEST(nativeTerrainLabTemplateStreamsAndInstances)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
    BlueprintDocument doc;std::string source,error,bytes;
    if(!blueprintProjectTemplate("terrain-lab",doc,error)||!doc.serialize(bytes,error)||!compileBlueprint(doc,source,error))
    {NX_ERROR("Terrain Lab: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error)&&blueprintStageTemplateMedia(r.platform,doc.assetRoot,"terrain-lab",error));
    r.platform.files["project/main/screen.json"]="{\"title\":\"Terrain Lab\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(30);NX_EXPECT(!r.screens.failed()&&r.services.world);if(!r.services.world)return;
    auto& world=*r.services.world;auto& space=world.space();
    const auto actor=world.findNamed("Boulder instances");const auto* a=actor?space.getAppearance(actor):nullptr;
    NX_EXPECT(a&&a->copies&&a->copies->each.count()==144&&space.copyDetail()&&space.hasLand());
    NX_EXPECT(std::abs(space.heightAt(0,0)-4.f)<0.01f);
    const auto north=space.groundColor(0,20),south=space.groundColor(0,-20);
    NX_EXPECT(north.g>north.r&&south.r>south.g);
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"terrain-lab.bp.zip",error));
    BlueprintDocument restored;NX_EXPECT(blueprintImportPackage(r.platform,"terrain-lab.bp.zip",restored,error)&&compileBlueprint(restored,source,error));
}

NX_TEST(nativeStudioPixelFontAndGameSoundPresets)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
    std::string root,error,relative,again;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,root,error));
    auto rows=blueprintGlyphStarter();NX_EXPECT(rows.size()==95*8);if(rows.size()!=95*8)return;
    NX_EXPECT(rows[33*8]!=0);rows[33*8]=255;
    NX_EXPECT(blueprintSaveGlyphFont(r.platform,root,rows,relative,error));
    NX_EXPECT(relative=="font/glyph-1.fnt");
    const auto prefix="own/"+root+"/_global/font/";
    FileData descriptor,atlas;
    NX_EXPECT(r.platform.readFile((prefix+"glyph-1.fnt").c_str(),descriptor,MemTag::General));
    NX_EXPECT(r.platform.readFile((prefix+"glyph-1.png").c_str(),atlas,MemTag::General));
    u32 w=0,h=0;auto* rgba=decodeImage(atlas.data,atlas.size,w,h);
    NX_EXPECT(rgba&&w==256&&h==64);
    if(rgba){if(w==256&&h==64)NX_EXPECT(rgba[((1+2*10)*w+1+10)*4+3]==255);freeImage(rgba);}
    NX_EXPECT(blueprintSaveGlyphFont(r.platform,root,rows,again,error)&&again!=relative);
    NX_EXPECT(!blueprintSaveGlyphFont(r.platform,root,std::vector<u8>(95*8,0),again,error));
    for(unsigned i=0;i<sizeof(blueprintSfxNames)/sizeof(blueprintSfxNames[0]);++i)
    {
        BlueprintTone tone;std::string wav,copy;
        NX_EXPECT(blueprintSfxPreset(i,tone));
        NX_EXPECT(blueprintToneWave(tone,wav,error)&&wav.size()>44);
        NX_EXPECT(blueprintToneWave(tone,copy,error)&&copy==wav);
    }
    BlueprintTone tone;NX_EXPECT(!blueprintSfxPreset(99,tone));
}
NX_TEST(nativeEditableDiggerTemplate)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
    BlueprintDocument doc,reopened;std::string error,bytes,source;
    if(!blueprintProjectTemplate("digger",doc,error)||!doc.serialize(bytes,error)||
       !reopened.load(bytes.data(),bytes.size(),error)||!compileBlueprint(reopened,source,error))
    {NX_ERROR("Digger template: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(reopened.graphs.size()>=6);
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,reopened.assetRoot,error)&&blueprintStageTemplateMedia(r.platform,reopened.assetRoot,"digger",error));
    r.platform.files["project/main/screen.json"]="{\"title\":\"Digger\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(15);r.platform.state.keys[static_cast<size_t>(Key::Right)]=true;r.step(30);
    r.platform.state.keys[static_cast<size_t>(Key::Right)]=false;r.step(15);
    NX_EXPECT(!r.screens.failed());
}
NX_TEST(nativeAudioGraphTemplatesCompileAndRun)
{
    BlueprintTone tone;tone.channels=2;tone.independentStereo=true;tone.rate=22050;
    tone.rightFrequency=660;tone.seconds=0.5f;
    for(bool stream:{false,true})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        BlueprintDocument doc;std::string source,error,bytes;
        if(!blueprintAudioGraph(tone,stream,doc,error)||!doc.serialize(bytes,error)||!compileBlueprint(doc,source,error))
        {NX_ERROR("Audio template: %s",error.c_str());NX_EXPECT(false);return;}
        NX_EXPECT(source.find(stream?"bp_audio_stream_stereo(":"bp_audio_render_channel(")!=std::string::npos);
        r.platform.files["project/main/screen.json"]="{\"title\":\"Audio template\"}";
        r.platform.files["project/main/main.as"]=source;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(10);NX_EXPECT(!r.screens.failed()&&r.audio.voicesInUse()==1);
        r.step(40);NX_EXPECT(!r.screens.failed());
        if(stream)NX_EXPECT(r.audio.voicesInUse()==1);
    }
}
NX_TEST(nativeIndependentStereoOscillators)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintTone tone;tone.channels=2;tone.independentStereo=true;tone.rightWave=3;
    tone.rightFrequency=880;tone.rightEndFrequency=220;tone.rightAmplitude=0;
    std::string wav,error,relative,again;
    NX_EXPECT(blueprintToneWave(tone,wav,error));
    auto* sound=loadSound(reinterpret_cast<const u8*>(wav.data()),wav.size());
    NX_EXPECT(sound&&sound->channels==2);if(!sound)return;
    bool left=false,right=false;
    const auto* pcm=reinterpret_cast<const i16*>(sound->data);
    for(unsigned i=0;i<sound->frames;++i){left|=pcm[i*2]!=0;right|=pcm[i*2+1]!=0;}
    freeSound(sound);NX_EXPECT(left&&!right);
    BlueprintDocument doc;doc.create();
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    NX_EXPECT(blueprintSaveTonePreset(r.platform,doc.assetRoot,"Screen",tone,relative,error));
    BlueprintTone loaded;NX_EXPECT(blueprintLoadTonePreset(r.platform,doc.assetRoot,"Screen",relative,loaded,error));
    NX_EXPECT(loaded.independentStereo&&loaded.rightWave==3&&loaded.rightFrequency==880);
    NX_EXPECT(blueprintToneWave(loaded,again,error)&&wav==again);
}
NX_TEST(nativeImportedAudioEditsAreNonDestructive)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintDocument doc;doc.create();std::string error,wav,edited,relative;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    BlueprintTone tone;tone.channels=2;tone.rate=22050;tone.seconds=1;
    NX_EXPECT(blueprintSaveTone(r.platform,doc.assetRoot,"Screen",tone,relative,error));
    const auto source="own/"+doc.assetRoot+"/Screen/asset/"+relative;
    const auto original=r.platform.files[source];
    BlueprintAudioClip clip;
    NX_EXPECT(blueprintLoadAudioClip(r.platform,doc.assetRoot,"Screen",relative,clip,error));
    NX_EXPECT(clip.channels==2&&clip.rate==22050&&clip.pcm.size()==44100);
    BlueprintClipEdit edit;edit.start=0.25f;edit.end=0.75f;edit.reverse=true;edit.normalize=true;edit.fadeIn=0.1f;edit.fadeOut=0.1f;
    NX_EXPECT(blueprintEditAudioClip(clip,edit,tone,edited,error));
    auto* sound=loadSound(reinterpret_cast<const u8*>(edited.data()),edited.size());
    NX_EXPECT(sound!=nullptr);if(!sound)return;
    NX_EXPECT(sound->frames==11025&&sound->channels==2);freeSound(sound);
    NX_EXPECT(blueprintSaveEditedAudio(r.platform,doc.assetRoot,"Screen",clip,edit,tone,relative,error));
    NX_EXPECT(r.platform.files[source]==original);
    NX_EXPECT(r.platform.files["own/"+doc.assetRoot+"/Screen/asset/"+relative]==edited);
    const std::string sourceRelative=source.substr(("own/"+doc.assetRoot+"/Screen/asset/").size());
    std::string preset,loadedSource;BlueprintAudioClip loaded;BlueprintClipEdit loadedEdit;BlueprintTone loadedOutput;
    NX_EXPECT(blueprintSaveClipPreset(r.platform,doc.assetRoot,"Screen",sourceRelative,clip,edit,tone,preset,error));
    NX_EXPECT(blueprintLoadClipPreset(r.platform,doc.assetRoot,"Screen",preset,loadedSource,loaded,loadedEdit,loadedOutput,error));
    NX_EXPECT(loadedSource==sourceRelative&&loaded.pcm==clip.pcm&&loadedEdit.reverse&&loadedEdit.start==edit.start);
    NX_EXPECT(blueprintEditAudioClip(loaded,loadedEdit,loadedOutput,wav,error)&&wav==edited);
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"clip-preset.bp.zip",error));
    BlueprintDocument restored;NX_EXPECT(blueprintImportPackage(r.platform,"clip-preset.bp.zip",restored,error));
    NX_EXPECT(blueprintLoadClipPreset(r.platform,restored.assetRoot,"Screen",preset,loadedSource,loaded,loadedEdit,loadedOutput,error));
    r.platform.files[source]="bad audio";
    NX_EXPECT(!blueprintLoadClipPreset(r.platform,doc.assetRoot,"Screen",preset,loadedSource,loaded,loadedEdit,loadedOutput,error));
    r.platform.files[source]=original;
    edit.end=edit.start;NX_EXPECT(!blueprintEditAudioClip(clip,edit,tone,wav,error));
    NX_EXPECT(!blueprintLoadAudioClip(r.platform,doc.assetRoot,"Screen","../bad.wav",clip,error));
    NX_EXPECT(clip.pcm.size()==44100);
}
NX_TEST(nativeBitmapFontImportsCompanionAndRejectsInvalidPairs)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    std::string root,error;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,root,error));
    const auto descriptor=[](const std::string& page,unsigned width=2)
    {
        return "common lineHeight=2 base=2 scaleW="+std::to_string(width)+" scaleH=2 pages=1\npage id=0 file=\""+page+"\"\nchar id=65 x=0 y=0 width=1 height=2 xoffset=0 yoffset=0 xadvance=1 page=0\n";
    };
    r.platform.files["own/hud.fnt"]=descriptor("atlas.png");
    const auto base="own/"+root+"/Screen/asset/";
    NX_EXPECT(blueprintAssetImportPath("hud.fnt")=="font/hud.fnt");
    NX_EXPECT(!blueprintImportAsset(r.platform,root,"Screen","hud.fnt",error));
    NX_EXPECT(r.platform.files.count(base+"font/hud.fnt")==0);
    const u8 rgba[16]={255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255};
    size_t size=0;auto* png=encodePng(rgba,2,2,size);
    NX_EXPECT(png!=nullptr);if(!png)return;
    const std::string atlas(reinterpret_cast<const char*>(png),size);freeImage(png);
    r.platform.files["own/atlas.png"]=atlas;
    NX_EXPECT(blueprintImportAsset(r.platform,root,"Screen","hud.fnt",error));
    NX_EXPECT(r.platform.files[base+"font/atlas.png"]==atlas);
    NX_EXPECT(r.platform.files[base+"font/hud.fnt"]==r.platform.files["own/hud.fnt"]);
    r.platform.files["own/second.fnt"]=descriptor("atlas.png");
    NX_EXPECT(blueprintImportAsset(r.platform,root,"Screen","second.fnt",error));
    r.platform.files["own/unsafe.fnt"]=descriptor("../atlas.png");
    NX_EXPECT(!blueprintImportAsset(r.platform,root,"Screen","unsafe.fnt",error));
    r.platform.files["own/wrong.fnt"]=descriptor("atlas.png",4);
    NX_EXPECT(!blueprintImportAsset(r.platform,root,"Screen","wrong.fnt",error));
    r.platform.files["own/atlas.png"]="different";
    r.platform.files["own/conflict.fnt"]=descriptor("atlas.png");
    NX_EXPECT(!blueprintImportAsset(r.platform,root,"Screen","conflict.fnt",error));
    NX_EXPECT(r.platform.files[base+"font/atlas.png"]==atlas);
    NX_EXPECT(r.platform.files.count(base+"font/conflict.fnt")==0);
    BlueprintDocument project;project.create();project.assetRoot=root;
    NX_EXPECT(blueprintExportPackage(r.platform,project,"font-project.bp.zip",error));
    BlueprintDocument restored;
    NX_EXPECT(blueprintImportPackage(r.platform,"font-project.bp.zip",restored,error));
    NX_EXPECT(r.platform.files["own/"+restored.assetRoot+"/Screen/asset/font/atlas.png"]==atlas);
    NX_EXPECT(r.platform.files["own/"+restored.assetRoot+"/Screen/asset/font/hud.fnt"]==r.platform.files["own/hud.fnt"]);
}
NX_TEST(nativeProjectPreviewReadsItsOwnAssetsNotSavedHostOverlays)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    std::string root,error;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,root,error));
    r.platform.files["own/"+root+"/Screen/asset/level.json"]="project";
    r.platform.kept["Screen.level"]="stale-host";
    Screens::PreviewScreen p;
    snprintf(p.info.id,sizeof(p.info.id),"Screen");
    p.source=R"(class Preview : Screen { void onEnter() {
        Save::set("asset_value", Assets::read("asset:level.json"));
        Assets::write("asset:level.json", "changed");
    } })";
    NX_EXPECT(r.screens.startProjectPreview({p},"Screen",error,root));
    if(!r.screens.previewing())return;
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.services.save->get("asset_value","missing"),"project")==0);
    NX_EXPECT(r.platform.files["own/"+root+"/Screen/asset/level.json"]=="project");
    NX_EXPECT(r.platform.kept["Screen.level"]=="stale-host");
    r.screens.stopPreview();
    NX_EXPECT(!r.services.previewAssets&&r.services.save==&r.save);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeSceneEditorSessionUsesInstalledScriptAndWritesOnlyProjectScenes)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    // A small stand-in for the installed tool exercises the identical session and binding path.
    r.platform.files["showcase/editor/main.as"]=R"(class Editor : Screen {
        void onEnter() {
            Save::set("scene_loaded", Assets::read("asset:scene.json"));
            Save::set("allowed", Assets::write("asset:scene.json", "{\"ground\":2}")?"yes":"no");
            Save::set("blocked", Assets::write("asset:other.json", "{}")?"no":"yes");
            Save::set("own_blocked", Assets::write("own:motion.json", "{}")?"no":"yes");
            Save::set("loose", Assets::list("own:").length()==0?"hidden":"visible");
            Assets::forget("asset:scene.json");
        }
    })";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    std::string root,error;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,root,error)&&blueprintPrepareSceneEditor(r.platform,root,"Screen",error));
    const auto base="own/"+root+"/Screen/asset/";
    r.platform.kept["Screen.scene"]="old-host";
    NX_EXPECT(r.screens.startSceneEditor(root,"Screen",error));
    if(!r.screens.previewing())return;
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&r.services.sceneEditorAssets&&r.services.previewAssets);
    NX_EXPECT(strcmp(r.services.save->get("allowed",""),"yes")==0&&strcmp(r.services.save->get("blocked",""),"yes")==0);
    NX_EXPECT(strcmp(r.services.save->get("loose",""),"hidden")==0);
    NX_EXPECT(strcmp(r.services.save->get("own_blocked",""),"yes")==0&&!r.platform.files.count("own/motion.json"));
    NX_EXPECT(strstr(r.services.save->get("scene_loaded",""),"entities")!=nullptr);
    NX_EXPECT(r.platform.files[base+"scene.json"]=="{\"ground\":2}");
    std::string preview;unsigned omitted=0;
    const auto preservedScene=r.platform.files[base+"scene.json"];
    r.platform.files[base+"scene.json"]=R"({"entities":[{"shape":"box","place":[1,2,3],"behaviour":"Bad","sound":"bad.wav","camera":60,"emit":{}},{"camera":60}]})";
    const auto beforePreview=r.platform.files[base+"scene.json"];
    NX_EXPECT(blueprintScenePreview(r.platform,root,"Screen",preview,omitted,error));
    NX_EXPECT(omitted==1&&preview.find("box")!=std::string::npos&&preview.find("behaviour")==std::string::npos&&preview.find("camera")==std::string::npos&&preview.find("sound")==std::string::npos&&preview.find("emit")==std::string::npos);
    NX_EXPECT(r.platform.files[base+"scene.json"]==beforePreview);
    r.platform.files[base+"scene.json"]=preservedScene;
    NX_EXPECT(r.platform.files.count(base+".scene.json.backup")&&r.platform.files.count(base+"other.json")==0);
    NX_EXPECT(r.platform.kept["Screen.scene"]=="old-host");
    r.screens.stopPreview();
    NX_EXPECT(!r.services.sceneEditorAssets&&!r.services.previewAssets&&r.services.save==&r.save);
    NX_EXPECT(blueprintPrepareSceneEditor(r.platform,root,"Screen",error));
    r.platform.files[base+"scenes.json"]="{\"scenes\":[{\"name\":\"bad\",\"file\":\"../other\"}]}";
    NX_EXPECT(!blueprintPrepareSceneEditor(r.platform,root,"Screen",error));
    NX_EXPECT(r.platform.files[base+"scene.json"]=="{\"ground\":2}");
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeInstalledSceneEditorOpensAndSavesRealScene)
{
    Rig r(128*1024*1024);NX_EXPECT(r.ok);if(!r.ok)return;
    r.host.setStatementLimit(5000000);
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    std::string root,error;
    if(!blueprintCreateAssetRoot(r.platform,root,error)||!blueprintPrepareSceneEditor(r.platform,root,"Screen",error))
    {NX_EXPECT(false);return;}
    // Do not substitute the script or theme: use the media submodule selected by Redux.
    NX_EXPECT(r.screens.startSceneEditor(root,"Screen",error));
    if(!r.screens.previewing())return;
    for(int i=0;i<1000&&r.screens.loading()&&!r.screens.failed();++i)
    {
        r.step();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    NX_EXPECT(!r.screens.failed()&&!r.screens.loading());
    if(!r.screens.failed()&&!r.screens.loading())
    {
        r.step(2);
        auto* object=r.screens.object();
        auto* method=object?object->GetObjectType()->GetMethodByDecl("void onSave(Widget@)"):nullptr;
        NX_EXPECT(method&&r.host.callMethod(object,method,static_cast<void*>(nullptr)));
        const auto path="own/"+root+"/Screen/asset/scene.json";
        NX_EXPECT(r.platform.files.count(path)&&r.platform.files[path].find("\"entities\"")!=std::string::npos);
        NX_EXPECT(r.platform.files.count("own/"+root+"/Screen/asset/.scene.json.backup"));
    }
    r.screens.stopPreview();
    NX_EXPECT(r.screens.depth()==1&&r.services.save==&r.save&&!r.services.sceneEditorAssets);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeLevelGraphLoadsAProjectSceneThroughOriginalLevelHelper)
{
    Rig r(128*1024*1024);NX_EXPECT(r.ok);if(!r.ok)return;
    r.host.setStatementLimit(5000000);
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    std::string root,error,source;
    if(!blueprintCreateAssetRoot(r.platform,root,error)||!blueprintPrepareSceneEditor(r.platform,root,"Screen",error))
    {NX_EXPECT(false);return;}
    BlueprintDocument doc;doc.create();
    bool ok=doc.addNode(0,"level:load",0,0,error)&&doc.setInputValue(0,1,"file","asset:scene.json",error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(0,"branch",0,0,error)&&doc.connect(0,1,"then",2,"in",error)&&doc.connect(0,1,"result",2,"condition",error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,2,"true",3,"in",error)&&
        doc.setInputValue(0,3,"key","level_loaded",error)&&doc.setInputValue(0,3,"value","yes",error)&&
        doc.addNode(1,"level:update",0,0,error)&&doc.addNode(1,"event:delta",0,0,error)&&doc.connect(1,0,"then",1,"in",error)&&doc.connect(1,2,"value",1,"dt",error)&&
        compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    // Missing include must not contaminate the next compile.
    NX_EXPECT(!r.screens.validateBlueprintSource("#include \"global:scene.as\"\n#include \"global:missing-test.as\"\nclass Test : Screen {}",error));
    NX_EXPECT(r.screens.validateBlueprintSource(source,error));
    Screens::PreviewScreen p;snprintf(p.info.id,sizeof(p.info.id),"Screen");p.source=source;
    NX_EXPECT(r.screens.startProjectPreview({p},"Screen",error,root));if(!r.screens.previewing())return;
    for(int i=0;i<1000&&r.screens.loading()&&!r.screens.failed();++i)
    {r.step();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
    r.step(2);
    NX_EXPECT(!r.screens.failed()&&!r.screens.loading());
    NX_EXPECT(strcmp(r.services.save->get("level_loaded","missing"),"yes")==0);
    r.screens.stopPreview();
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeLevelTriggerDelegatesAndNamedBehaviourRunInOriginalLevel)
{
    Rig r(128*1024*1024);NX_EXPECT(r.ok);if(!r.ok)return;
    r.host.setStatementLimit(5000000);r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    std::string root,error,source;
    if(!blueprintCreateAssetRoot(r.platform,root,error)||!blueprintEnsureAssetFolder(r.platform,root,"Screen",error))
    {NX_EXPECT(false);return;}
    r.platform.files["own/"+root+"/Screen/asset/scene.json"]=R"({"ground":0,"entities":[{"name":"door","shape":"box","place":[0,0,0],"size":[1,1,1]},{"name":"target","trigger":true,"when":"shot","once":true,"place":[0,0,0],"size":[4,4,4]}]})";
    BlueprintDocument doc;doc.create();bool ok=doc.addLevelEvents("Screen",error)&&doc.addBehaviour("Door",error);
    auto add=[&](size_t g,const char* kind){ok=ok&&doc.addNode(g,kind,0,0,error);};
    auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){ok=ok&&doc.connect(g,a,out,b,in,error);};
    auto input=[&](size_t g,size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(g,n,pin,value,error);};
    add(0,"level:load");input(0,1,"file","asset:scene.json");wire(0,0,"then",1,"in");
    add(0,"level:attach");input(0,2,"name","door");wire(0,1,"then",2,"in");
    add(0,"level:attach");input(0,3,"name","missing");wire(0,2,"then",3,"in");
    add(0,"branch");wire(0,3,"then",4,"in");wire(0,3,"result",4,"condition");
    add(0,"api:Save:Save::set:string,string");input(0,5,"key","missing_attach");input(0,5,"value","safe");wire(0,4,"false",5,"in");
    add(1,"level:update");input(1,1,"dt","0.016");input(1,1,"shot","true");wire(1,0,"then",1,"in");
    add(6,"event:levelName");add(6,"api:Save:Save::set:string,string");wire(6,0,"then",2,"in");wire(6,1,"value",2,"key");input(6,2,"value","hit");
    add(8,"api:Save:Save::set:string,string");wire(8,0,"then",1,"in");input(8,1,"key","door_behaviour");input(8,1,"value","started");
    NX_EXPECT(ok&&compileBlueprint(doc,source,error));if(!ok||source.empty())return;
    NX_EXPECT(r.screens.validateBlueprintSource(source,error));
    Screens::PreviewScreen p;snprintf(p.info.id,sizeof(p.info.id),"Screen");p.source=source;
    NX_EXPECT(r.screens.startProjectPreview({p},"Screen",error,root));if(!r.screens.previewing())return;
    for(int i=0;i<1000&&r.screens.loading()&&!r.screens.failed();++i)
    {r.step();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
    r.step(3);
    NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.services.save->get("door_behaviour","missing"),"started")==0);
    NX_EXPECT(strcmp(r.services.save->get("missing_attach","missing"),"safe")==0);
    NX_EXPECT(strcmp(r.services.save->get("target","missing"),"hit")==0);
    r.screens.stopPreview();
}
#endif

NX_TEST(nativeBehaviourAttachmentWithNullEntityReturnsFalse)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addBehaviour("Actor",error)&&doc.addNode(0,"var:get:Entity@",0,0,error)&&
        doc.addNode(0,"attach:behaviour",0,0,error)&&doc.connect(0,1,"value",2,"target",error)&&doc.connect(0,0,"then",2,"in",error)&&
        doc.addNode(0,"branch",0,0,error)&&doc.connect(0,2,"then",3,"in",error)&&doc.connect(0,2,"result",3,"condition",error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,3,"false",4,"in",error)&&
        doc.setInputValue(0,4,"key","null_attachment",error)&&doc.setInputValue(0,4,"value","safe",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/attach/screen.json"]="{\"title\":\"Attach\"}";
    r.platform.files["showcase/attach/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","attach")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("null_attachment","missing"),"safe")==0);
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeDebuggerLocalTraceUsesRealStatementCallbacksWithoutNetwork)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    ScriptDebugger debugger;
    struct Trace { ScriptDebugger* debugger; unsigned hits=0; bool found=false,global=false,stack=false; } trace{&debugger};
    NX_EXPECT(debugger.startLocalTrace(r.host,[](void* user,const char* section,int line,u32,asIScriptContext* context)
    {
        auto& state=*static_cast<Trace*>(user);
        if(strcmp(section,"blueprint.as")||line<=0)return;
        ++state.hits;std::vector<std::string> values;state.debugger->traceValues(context,values);
        for(const auto& v:values){if(v=="amount = 42")state.found=true;if(v=="global counter = 7")state.global=true;}
        std::vector<std::string> frames;state.debugger->traceStack(context,frames);
        if(frames.size()>=2&&frames[0].find("sample")!=std::string::npos&&frames[1].find("check")!=std::string::npos)state.stack=true;
    },&trace));
    NX_EXPECT(!debugger.listening()&&!debugger.connected());
    NX_EXPECT(compile(r.host,"int bp_global_counter=7; void sample() { int amount = 42;\n Save::set(\"traced\", amount==42 ? \"yes\" : \"no\");\n } void check(){sample();}"));
    NX_EXPECT(r.host.call(r.host.find("blueprint","void check()")));
    NX_EXPECT(trace.hits>0&&trace.found&&trace.global&&trace.stack&&strcmp(r.save.get("traced","missing"),"yes")==0);
    debugger.stopLocalTrace();const auto hits=trace.hits;
    NX_EXPECT(r.host.call(r.host.find("blueprint","void check()"))&&trace.hits==hits);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspacePlayControlsPauseStepAndRestart)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    BlueprintDocument doc;doc.create();std::string error,bytes;
    const bool authored=doc.addNode(1,"var:set:int",350,240,error)&&doc.setInputValue(1,1,"value","5",error)&&doc.connect(1,0,"then",1,"in",error)&&doc.serialize(bytes,error);
    NX_EXPECT(authored);if(!authored)return;
    r.platform.files["own/play-controls.bp.json"]=bytes;
    BlueprintWorkspace studio;studio.open(r.services);NX_EXPECT(studio.active());if(!studio.active())return;
    auto& state=r.platform.state;state.hasMouse=true;
    auto frame=[&](){r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;if(studio.previewing())studio.updatePreview(r.services,1.0f/60);else studio.update(r.services);r.device->beginFrame({});r.canvas.begin();if(!studio.previewing()||studio.tracePaused()||studio.playPaused())studio.draw(r.canvas);else r.screens.draw();if(studio.previewing())studio.drawPreviewOverlay(r.canvas);r.canvas.end();r.device->endFrame();};
    auto chord=[&](Key key){state.keys[static_cast<size_t>(Key::Control)]=true;state.keys[static_cast<size_t>(key)]=true;frame();state.keys[static_cast<size_t>(key)]=false;state.keys[static_cast<size_t>(Key::Control)]=false;frame();};
    frame();r.platform.dropped="play-controls.bp.json";frame();state.mouseX=553;state.mouseY=53;state.mouseButtons[0]=true;frame();state.mouseButtons[0]=false;frame();
    for(int i=0;i<10&&studio.previewing();++i)frame();
    NX_EXPECT(studio.previewing());if(studio.previewing())
    {
        chord(Key::P);NX_EXPECT(studio.playPaused());const auto paused=r.host.runs();frame();frame();NX_EXPECT(r.host.runs()==paused);
        chord(Key::N);NX_EXPECT(studio.playPaused()&&r.host.runs()>paused);const auto stepped=r.host.runs();frame();NX_EXPECT(r.host.runs()==stepped);
        chord(Key::R);NX_EXPECT(studio.previewing()&&!studio.playPaused()&&r.services.save!=&r.save);
    }
    studio.stopPreview(r.services);studio.close(r.services);NX_EXPECT(!studio.previewing()&&r.services.save==&r.save);
}
NX_TEST(nativeWorkspaceWatchPausesAtBoundaryAndStepsWithoutRunningWhilePaused)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    ScriptDebugger debugger;r.services.debugger=&debugger;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    BlueprintDocument doc;doc.create();std::string error,bytes;
    bool ok=doc.addNode(0,"api:Save:Save::set:string,string",350,240,error)&&
        doc.setInputValue(0,1,"key","watch_test",error)&&doc.setInputValue(0,1,"value","executed",error)&&
        doc.connect(0,0,"then",1,"in",error)&&doc.toggleWatch(0,1)&&
        doc.addNode(1,"var:set:int",350,240,error)&&doc.setInputValue(1,1,"value","5",error)&&doc.connect(1,0,"then",1,"in",error)&&
        doc.serialize(bytes,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["own/trace.bp.json"]=bytes;
    BlueprintWorkspace studio;studio.open(r.services);
    NX_EXPECT(studio.active());if(!studio.active())return;
    auto& state=r.platform.state;state.hasMouse=true;
    auto frame=[&]()
    {
        r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;
        if(studio.previewing())studio.updatePreview(r.services,1.0f/60);else studio.update(r.services);
        r.device->beginFrame({});r.canvas.begin();
        if(!studio.previewing()||studio.tracePaused())studio.draw(r.canvas);else r.screens.draw();
        if(studio.previewing())studio.drawPreviewOverlay(r.canvas);
        r.canvas.end();r.device->endFrame();
    };
    auto click=[&](float x,float y)
    {
        state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();state.mouseButtons[0]=false;frame();
    };
    frame();r.platform.dropped="trace.bp.json";frame();
    click(243,18);click(243,217);click(553,53);
    for(int i=0;i<10&&studio.previewing()&&!studio.tracePaused();++i)frame();
    NX_EXPECT(studio.previewing()&&studio.tracePaused());
    if(studio.tracePaused())
    {
        // This is deliberately an update-boundary watch: the watched action has already run.
        NX_EXPECT(strcmp(r.services.save->get("watch_test","missing"),"executed")==0);
        const auto stopped=r.host.runs();
        frame();frame();NX_EXPECT(r.host.runs()==stopped);
        click(934,398);click(120,435);click(1140,398);click(720,398);NX_EXPECT(r.host.runs()==stopped&&studio.tracePaused());
        click(566,640);
        for(int i=0;i<3&&!studio.tracePaused();++i)frame();
        NX_EXPECT(studio.tracePaused()&&r.host.runs()>stopped);
        const auto stepped=r.host.runs();frame();NX_EXPECT(r.host.runs()==stepped);
        click(360,640);frame();NX_EXPECT(studio.previewing()&&!studio.tracePaused()&&r.host.runs()>stepped);
        const auto beforeLive=r.host.runs();state.keys[static_cast<size_t>(Key::Control)]=true;state.keys[static_cast<size_t>(Key::L)]=true;frame();
        state.keys[static_cast<size_t>(Key::L)]=false;state.keys[static_cast<size_t>(Key::Control)]=false;frame();
        NX_EXPECT(studio.liveTraceView()&&r.host.runs()>beforeLive);
        r.device->beginFrame({});r.canvas.begin();studio.draw(r.canvas);studio.drawPreviewOverlay(r.canvas);r.canvas.end();r.device->endFrame();
    }
    studio.stopPreview(r.services);studio.close(r.services);
    NX_EXPECT(!studio.previewing()&&!studio.tracePaused()&&r.services.save==&r.save);
    NX_EXPECT(strcmp(r.save.get("watch_test","missing"),"missing")==0);
}
#endif

NX_TEST(nativeImportedVectorArithmeticMatchesOriginal)
{
    const std::string original=R"(class VectorDemo : Screen {
        void onEnter() {
            Vec2 p=Vec2();
            p+=Vec2(3,4);
            p*=2;
            Vec2 q=p/2;
            Vec3 a=Vec3(6,8,0)-Vec3(3,4,0);
            Vec3 b=a.normalized();
            Vec3 c=a/2;
            float length=a.length();
            float dot=b.dot(Vec3(0,1,0));
            float distance=c.distance(Vec3());
            if(q.length()>4.99f && q.length()<5.01f && length>4.99f && length<5.01f &&
                dot>0.79f && dot<0.81f && distance>2.49f && distance<2.51f)
                Save::set("vector","ok");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Vector runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto* code:std::vector<const std::string*>{&original,&generated})
    {
        Rig rig;NX_EXPECT(rig.ok);if(!rig.ok)return;
        rig.platform.files["showcase/imported/screen.json"]="{\"title\":\"Vector import\"}";
        rig.platform.files["showcase/imported/main.as"]=*code;
        if(!rig.screens.init(rig.services,"showcase","imported")){NX_EXPECT(false);return;}
        rig.step(3);
        NX_EXPECT(!rig.screens.failed()&&strcmp(rig.save.get("vector",""),"ok")==0);
    }
}

NX_TEST(nativeImportedConstInputReferencesMatchOriginal)
{
    const std::string original=R"(class ReferenceDemo : Screen {
        array<float> samples={2.0f,3.0f};
        float magnitude(const Vec3 &in position) { return position.length(); }
        float sample(const array<float> &in values) { return values[0]+values[1]; }
        void tell(const string &in label) { Save::set("ref",label); }
        void onEnter() {
            if(magnitude(Vec3(3,4,0))>4.99f && sample(samples)>4.99f) tell("ok");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Reference runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto* code:std::vector<const std::string*>{&original,&generated})
    {
        Rig rig;NX_EXPECT(rig.ok);if(!rig.ok)return;
        rig.platform.files["showcase/imported/screen.json"]="{\"title\":\"Read-only input references\"}";
        rig.platform.files["showcase/imported/main.as"]=*code;
        if(!rig.screens.init(rig.services,"showcase","imported")){NX_EXPECT(false);return;}
        rig.step(3);NX_EXPECT(!rig.screens.failed()&&strcmp(rig.save.get("ref",""),"ok")==0);
    }
}

NX_TEST(nativeImportedPureMemberChainsMatchOriginal)
{
    const std::string original=R"(class MemberDemo : Screen {
        void onEnter() {
            Vec3 a=Vec3(3,4,0);
            float x=a.normalized().x;
            float y=(a+Vec3(0,1,0)).normalized().y;
            float len=Vec3(6,8,0).normalized().length();
            float trigger=Input::padTriggers(0).x;
            if(x>0.59f && x<0.61f && y>0.85f && y<0.87f && len>0.99f && len<1.01f && trigger>=0)
                Save::set("chain","ok");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Pure member runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto* code:std::vector<const std::string*>{&original,&generated})
    {
        Rig rig;NX_EXPECT(rig.ok);if(!rig.ok)return;
        rig.platform.files["showcase/imported/screen.json"]="{\"title\":\"Member chains\"}";
        rig.platform.files["showcase/imported/main.as"]=*code;
        if(!rig.screens.init(rig.services,"showcase","imported")){NX_EXPECT(false);return;}
        rig.step(3);NX_EXPECT(!rig.screens.failed()&&strcmp(rig.save.get("chain",""),"ok")==0);
    }
}

NX_TEST(nativeImportedScreenAndOriginalProduceSameState)
{
    const std::string original=R"(class Original : Screen {
        int score;
        void onEnter() { score = 1; Save::set("start", "yes"); }
        void update(float elapsed) {
            if (score < 3 && elapsed > 0.0f) { score = score + 1; }
            else { Save::set("result", "done"); }
            Save::set("after", "yes");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    NX_EXPECT(importBlueprintScreen(original,doc,error)&&compileBlueprint(doc,generated,error));if(generated.empty())return;
    for(const std::string* code:std::vector<const std::string*>{&original,&generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["showcase/imported/screen.json"]="{\"title\":\"Import\"}";
        r.platform.files["showcase/imported/main.as"]=*code;
        if(!r.screens.init(r.services,"showcase","imported")){NX_EXPECT(false);return;}
        r.step(8);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("start",""),"yes")==0&&strcmp(r.save.get("result",""),"done")==0&&strcmp(r.save.get("after",""),"yes")==0);
    }
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspaceImportsSourceWithoutOverwritingOriginal)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    const std::string original="class Imported : Screen { int amount; void onEnter() { amount = Pick(true); if (amount == 7) { Save::set(\"imported\", \"yes\"); } } int Pick(bool flag) { if(flag) {return 7;} return 0; } }";
    r.platform.files["own/original.as"]=original;
    BlueprintWorkspace studio;studio.open(r.services);NX_EXPECT(studio.active());if(!studio.active())return;
    auto& state=r.platform.state;state.hasMouse=true;
    auto frame=[&]()
    {
        r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;
        if(studio.previewing())studio.updatePreview(r.services,1.0f/60);else studio.update(r.services);
        studio.checkpoint(r.services);
        r.device->beginFrame({});r.canvas.begin();
        if(!studio.previewing()||studio.tracePaused())studio.draw(r.canvas);else r.screens.draw();
        if(studio.previewing())studio.drawPreviewOverlay(r.canvas);
        r.canvas.end();r.device->endFrame();
    };
    auto click=[&](float x,float y){state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();state.mouseButtons[0]=false;frame();};
    r.platform.dropped="original.as";frame();
    const auto recovery=r.platform.files.find("own/blueprint-recovery.bp.json");
    NX_EXPECT(recovery!=r.platform.files.end());
    if(recovery!=r.platform.files.end())
    {
        BlueprintDocument imported;std::string error;
        NX_EXPECT(imported.load(recovery->second.data(),recovery->second.size(),error)&&imported.function("Screen","Pick"));
    }
    click(553,53);
    NX_EXPECT(studio.previewing());
    if(studio.previewing())
    {
        for(int i=0;i<4;++i)frame();
        NX_EXPECT(strcmp(r.services.save->get("imported","missing"),"yes")==0);
        studio.stopPreview(r.services);
    }
    NX_EXPECT(r.platform.files["own/original.as"]==original&&strcmp(r.save.get("imported","missing"),"missing")==0);
    studio.close(r.services);
}
#endif

NX_TEST(nativeImportedLocalSnapshotsAndActionResultsMatchOriginal)
{
    const std::string original=R"(class Original : Screen {
        int score;
        void onEnter() {
            score = 3;
            int initial = score;
            score = 8;
            string label = Save::get("original", "old");
            Save::set("original", "new");
            if(initial == 3) { Save::set("captured", label); }
            Entity@ actor = Scene::spawn(Vec2(0.0f, 0.0f));
            actor.name = "imported";
            Save::set("actor", actor.name);
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    const bool imported=importBlueprintScreen(original,doc,error);
    if(!imported)NX_ERROR("Import diagnostic: %s",error.c_str());
    NX_EXPECT(imported&&compileBlueprint(doc,generated,error));if(generated.empty())return;
    for(const std::string* source:std::vector<const std::string*>{&original,&generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["showcase/imported/screen.json"]="{\"title\":\"Import\"}";
        r.platform.files["showcase/imported/main.as"]=*source;
        if(!r.screens.init(r.services,"showcase","imported")){NX_EXPECT(false);return;}
        r.step(5);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("captured",""),"old")==0&&strcmp(r.save.get("original",""),"new")==0);
        NX_EXPECT(strcmp(r.save.get("actor",""),"imported")==0);
    }
}

NX_TEST(nativeImportedMutableLocalsAndHandleReassignmentMatchOriginal)
{
    const std::string original=R"(class Example : Screen {
        void onEnter() {
            int total = 1;
            if(true) { total += 2; } else { total = 8; }
            total++;
            if(total == 4) { Save::set("local", "correct"); }
            Entity@ actor = Scene::spawn(Vec2(0.0f, 0.0f));
            actor.name = "first";
            Entity@ previous = actor;
            @actor = Scene::spawn(Vec2(10.0f, 0.0f));
            actor.name = "second";
            Save::set("first", previous.name);
            Save::set("second", actor.name);
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    const bool imported=importBlueprintScreen(original,doc,error);
    if(!imported)NX_ERROR("Import diagnostic: %s",error.c_str());
    NX_EXPECT(imported&&compileBlueprint(doc,generated,error));if(generated.empty())return;
    for(const std::string* source:std::vector<const std::string*>{&original,&generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["showcase/imported/screen.json"]="{\"title\":\"Import\"}";
        r.platform.files["showcase/imported/main.as"]=*source;
        if(!r.screens.init(r.services,"showcase","imported")){NX_EXPECT(false);return;}
        r.step(5);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("local",""),"correct")==0);
        NX_EXPECT(strcmp(r.save.get("first",""),"first")==0&&strcmp(r.save.get("second",""),"second")==0);
    }
}

NX_TEST(nativeImportedBoundedLoopsMatchOriginalExecution)
{
    const std::string original=R"(class Example : Screen {
        void onEnter() {
            int sum = 0;
            for(int i=0; i<3; ++i) {
                for(int j=0; j<2; j++) { sum += i+j; }
            }
            for(int k=0; k<0; ++k) { sum = 999; }
            if(sum == 9) { Save::set("loops", "correct"); }
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    const bool imported=importBlueprintScreen(original,doc,error);
    if(!imported)NX_ERROR("Import diagnostic: %s",error.c_str());
    NX_EXPECT(imported&&compileBlueprint(doc,generated,error));if(generated.empty())return;
    for(const std::string* source:std::vector<const std::string*>{&original,&generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["showcase/imported/screen.json"]="{\"title\":\"Import\"}";
        r.platform.files["showcase/imported/main.as"]=*source;
        if(!r.screens.init(r.services,"showcase","imported")){NX_EXPECT(false);return;}
        r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("loops",""),"correct")==0);
    }
}

NX_TEST(nativeImportedElseIfChainsMatchOriginalExecution)
{
    const std::string original=R"(class Example : Screen {
        int Pick(int score) {
            if(score < 0) { return 10; }
            else if(score == 0) { return 20; }
            else if(score == 1) { return 30; }
            else { return 40; }
        }
        int Optional(int score) {
            if(score == 1) { return 5; }
            else if(score == 2) { return 6; }
            return 7;
        }
        void onEnter() {
            int first = Pick(-1);
            int second = Pick(0);
            int third = Pick(1);
            int fourth = Pick(2);
            int fallback = Optional(3);
            int other = Optional(2);
            int total = 0;
            if(first == 10) { total = 1; }
            else if(second == 20) { total = 99; }
            if(second == 0) { total = 99; }
            else if(third == 30) { total += 2; }
            else { total = 99; }
            if(fourth == 40 && fallback == 7 && other == 6 && total == 3) {
                Save::set("else_if", "correct");
            }
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    const bool imported=importBlueprintScreen(original,doc,error);
    if(!imported)NX_ERROR("Import diagnostic: %s",error.c_str());
    NX_EXPECT(imported&&compileBlueprint(doc,generated,error));if(generated.empty())return;
    for(const std::string* source:std::vector<const std::string*>{&original,&generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["showcase/imported/screen.json"]="{\"title\":\"Import\"}";
        r.platform.files["showcase/imported/main.as"]=*source;
        if(!r.screens.init(r.services,"showcase","imported")){NX_EXPECT(false);return;}
        r.step(3);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("else_if",""),"correct")==0);
    }
}

NX_TEST(nativeImportedSingleStatementControlFlowMatchesOriginal)
{
    const std::string original=R"(class Example : Screen {
        int score;
        int Pick(bool flag) {
            if(flag) return 3;
            else return 4;
        }
        void onEnter() {
            int total = 0;
            if(true)
                if(false) total = 99;
                else ++total;
            if(false)
                if(true) total = 99;
                else total = 99;
            for(int i=0;i<3;++i) total += i;
            for(int j=0;j<0;++j) total = 99;
            ++score;
            --score;
            int picked = Pick(true);
            int other = Pick(false);
            if(total == 4 && score == 0 && picked == 3 && other == 4)
                Save::set("single_statement", "correct");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    const bool imported=importBlueprintScreen(original,doc,error);
    if(!imported)NX_ERROR("Import diagnostic: %s",error.c_str());
    NX_EXPECT(imported&&compileBlueprint(doc,generated,error));if(generated.empty())return;
    for(const std::string* source:std::vector<const std::string*>{&original,&generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["showcase/imported/screen.json"]="{\"title\":\"Import\"}";
        r.platform.files["showcase/imported/main.as"]=*source;
        if(!r.screens.init(r.services,"showcase","imported")){NX_EXPECT(false);return;}
        r.step(3);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("single_statement",""),"correct")==0);
    }
}

NX_TEST(nativeImportedExplicitInstanceReferencesMatchOriginal)
{
    const std::string original=R"(class Example : Screen {
        int score;
        void Set(int score) { this.score = score; }
        int Read(int score) { return this.score + score; }
        void onEnter() {
            this.Set(4);
            ++this.score;
            this.score += 2;
            int result = this.Read(3);
            if(this.score == 7 && result == 10)
                Save::set("instance", "correct");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    const bool imported=importBlueprintScreen(original,doc,error);
    if(!imported)NX_ERROR("Import diagnostic: %s",error.c_str());
    NX_EXPECT(imported&&compileBlueprint(doc,generated,error));if(generated.empty())return;
    for(const std::string* source:std::vector<const std::string*>{&original,&generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["showcase/imported/screen.json"]="{\"title\":\"Import\"}";
        r.platform.files["showcase/imported/main.as"]=*source;
        if(!r.screens.init(r.services,"showcase","imported")){NX_EXPECT(false);return;}
        r.step(3);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("instance",""),"correct")==0);
    }
}

NX_TEST(nativeImportedStandaloneBlocksAndInclusiveLoopsMatchOriginal)
{
    const std::string original=R"(class Example : Screen {
        void onEnter() {
            int total=1;
            { int local=2; total+=local; }
            { int local=3; total+=local; }
            for(int i=0;i<=2;++i) total+=i;
            if(total==9) Save::set("scoped","yes");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    NX_EXPECT(importBlueprintScreen(original,doc,error)&&compileBlueprint(doc,generated,error));if(generated.empty())return;
    for(const std::string* source:std::vector<const std::string*>{&original,&generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["showcase/imported/screen.json"]="{\"title\":\"Import\"}";
        r.platform.files["showcase/imported/main.as"]=*source;
        if(!r.screens.init(r.services,"showcase","imported")){NX_EXPECT(false);return;}
        r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("scoped",""),"yes")==0);
    }
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeSourceCompanionAssetsCopyOriginalTree)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    NX_EXPECT(r.platform.createOwnFolder("original"));
    NX_EXPECT(r.platform.createOwnFolder("original/asset"));
    const std::string binary("x\0y",3);
    r.platform.files["own/original/asset/model/mesh.glb"]=binary;
    r.platform.files["own/original/asset/level.json"]="data";
    std::string root,error;
    NX_EXPECT(blueprintImportSourceAssets(r.platform,"original.as",root,error)&&!root.empty());
    NX_EXPECT(r.platform.files["own/"+root+"/Screen/asset/model/mesh.glb"]==binary);
    NX_EXPECT(r.platform.files["own/"+root+"/Screen/asset/level.json"]=="data");
    NX_EXPECT(r.platform.files["own/original/asset/model/mesh.glb"]==binary);
    std::string none;
    NX_EXPECT(blueprintImportSourceAssets(r.platform,"missing.as",none,error)&&none.empty());
    r.platform.files["own/original/asset/Bad.bin"]="invalid";
    NX_EXPECT(!blueprintImportSourceAssets(r.platform,"original.as",none,error)&&none.empty());
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspaceRepeatedRecoveryPreviewAndFailedCheckpointRetry)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    const std::string original=R"(class Original : Screen {
        void onEnter() { Save::set("recovery_cycle","ok"); }
    })";
    r.platform.files["own/original.as"]=original;
    const std::string recovery="own/blueprint-recovery.bp.json";
    auto& state=r.platform.state;state.hasMouse=true;
    std::string saved;
    for(int cycle=0;cycle<8;++cycle)
    {
        // Construct a fresh workspace each time so no in-memory document survives.
        BlueprintWorkspace studio;studio.open(r.services);
        NX_EXPECT(studio.active());if(!studio.active())return;
        auto frame=[&]()
        {
            r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;
            if(studio.previewing())studio.updatePreview(r.services,1.0f/60);
            else studio.update(r.services);
            studio.checkpoint(r.services);
            r.device->beginFrame({});r.canvas.begin();
            if(!studio.previewing()||studio.tracePaused())studio.draw(r.canvas);else r.screens.draw();
            if(studio.previewing())studio.drawPreviewOverlay(r.canvas);
            r.canvas.end();r.device->endFrame();
        };
        auto click=[&](float x,float y)
        {
            state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();
            state.mouseButtons[0]=false;frame();
        };
        frame();
        if(cycle==0)
        {
            r.platform.failOwnWrites=true;
            r.platform.dropped="original.as";frame();
            NX_EXPECT(!r.platform.files.count(recovery));
            NX_EXPECT(!studio.recoveryProtected());
            click(1200,53);
            NX_EXPECT(studio.active()&&!studio.recoveryProtected());
            r.platform.failOwnWrites=false;
            studio.checkpoint(r.services,true);
            NX_EXPECT(r.platform.files.count(recovery));
            NX_EXPECT(studio.recoveryProtected());
            if(!r.platform.files.count(recovery)){studio.close(r.services);return;}
            saved=r.platform.files[recovery];
        }
        NX_EXPECT(r.platform.files[recovery]==saved);
        click(553,53);
        NX_EXPECT(studio.previewing());
        if(studio.previewing())
        {
            for(int i=0;i<8;++i)frame();
            NX_EXPECT(!r.screens.failed());
            NX_EXPECT(strcmp(r.services.save->get("recovery_cycle","missing"),"ok")==0);
            studio.stopPreview(r.services);
        }
        NX_EXPECT(r.services.save==&r.save&&strcmp(r.save.get("recovery_cycle","missing"),"missing")==0);
        studio.close(r.services);
        NX_EXPECT(!studio.active()&&!studio.previewing());
        NX_EXPECT(r.platform.files[recovery]==saved&&r.platform.files["own/original.as"]==original);
    }
    BlueprintDocument draft;std::string error,source;
    NX_EXPECT(draft.load(saved.data(),saved.size(),error)&&compileBlueprint(draft,source,error));
    NX_EXPECT(source.find("recovery_cycle")!=std::string::npos);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspaceArchivesDamagedRecoveryBeforeReplacingIt)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    const std::string path="own/blueprint-recovery.bp.json";
    const std::string damaged="{\"version\":2,\"graphs\":[";
    r.platform.files[path]=damaged;
    r.platform.files["own/new.as"]="class NewScreen : Screen { void onEnter(){ Save::set(\"new\",\"ok\"); } }";
    BlueprintWorkspace studio;studio.open(r.services);
    NX_EXPECT(studio.active());if(!studio.active())return;
    NX_EXPECT(r.platform.files[path]==damaged);
    r.platform.failOwnWrites=true;
    r.platform.dropped="new.as";
    r.input.update(r.platform.state,1.0f/60);studio.update(r.services);
    NX_EXPECT(r.platform.files[path]==damaged);
    studio.checkpoint(r.services,true);
    NX_EXPECT(r.platform.files[path]==damaged);
    r.platform.failOwnWrites=false;
    studio.checkpoint(r.services,true);
    NX_EXPECT(r.platform.files[path]!=damaged);
    size_t archives=0;
    for(const auto& item:r.platform.files)
        if(item.first.rfind("own/blueprint-recovery-damaged-",0)==0)
        {++archives;NX_EXPECT(item.second==damaged);}
    NX_EXPECT(archives==1);
    BlueprintDocument doc;std::string error,code;
    const auto& bytes=r.platform.files[path];
    NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&compileBlueprint(doc,code,error));
    NX_EXPECT(code.find("Save::set(\"new\", \"ok\")")!=std::string::npos);
    studio.close(r.services);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspacePreservesExternallyReplacedRecoveryAcrossEditAndSave)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    const std::string path="own/blueprint-recovery.bp.json";
    r.platform.files["own/original.as"]="class Example : Screen { void onEnter(){ Save::set(\"a\",\"b\"); } }";
    BlueprintWorkspace studio;studio.open(r.services);
    NX_EXPECT(studio.active());if(!studio.active())return;
    auto& state=r.platform.state;state.hasMouse=true;
    auto frame=[&]()
    {
        r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;
        studio.update(r.services);
        r.device->beginFrame({});r.canvas.begin();studio.draw(r.canvas);r.canvas.end();r.device->endFrame();
    };
    auto click=[&](float x,float y)
    {
        state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();
        state.mouseButtons[0]=false;frame();
    };
    auto type=[&](const char* value)
    {
        for(const char* p=value;*p;++p){state.type(static_cast<u32>(*p));frame();}
        state.type(13);frame();
    };
    frame();r.platform.dropped="original.as";frame();
    NX_EXPECT(r.platform.files.count(path));
    NX_EXPECT(studio.recoveryProtected());
    const auto originalCheckpoint=r.platform.files[path];
    // A missing checkpoint must be detected even with no new graph edit.
    r.platform.files.erase(path);
    r.platform.failOwnWrites=true;
    studio.checkpoint(r.services,true);
    NX_EXPECT(!studio.recoveryProtected()&&!r.platform.files.count(path));
    r.platform.failOwnWrites=false;
    studio.checkpoint(r.services,true);
    NX_EXPECT(studio.recoveryProtected()&&r.platform.files[path]==originalCheckpoint);
    BlueprintDocument external;external.create();external.name="External Draft";
    std::string other,error;
    NX_EXPECT(external.serialize(other,error));
    r.platform.files[path]=other;
    r.platform.failOwnWrites=true;
    studio.checkpoint(r.services,true);
    NX_EXPECT(!studio.recoveryProtected()&&r.platform.files[path]==other);
    r.platform.failOwnWrites=false;
    studio.checkpoint(r.services,true);
    NX_EXPECT(studio.recoveryProtected()&&r.platform.files[path]==originalCheckpoint);
    click(1100,130);type("literal:int");click(1100,167);
    studio.checkpoint(r.services,true);
    size_t archives=0;
    for(const auto& item:r.platform.files)
        if(item.first.rfind("own/blueprint-recovery-conflict-",0)==0)
        {++archives;NX_EXPECT(item.second==other);}
    NX_EXPECT(archives==1&&r.platform.files[path]!=other);
    BlueprintDocument current;
    const auto& bytes=r.platform.files[path];
    NX_EXPECT(current.load(bytes.data(),bytes.size(),error)&&current.graphs[0].nodes.size()==3);
    external.name="Another Draft";NX_EXPECT(external.serialize(other,error));
    r.platform.files[path]=other;
    click(77,18);click(77,48);click(755,133);type("Conflict Save");
    NX_EXPECT(r.platform.files.count("own/blueprint-project-Conflict Save.bp.json"));
    NX_EXPECT(r.platform.files[path]==other);
    studio.close(r.services);
    NX_EXPECT(r.platform.files[path]==other);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspaceRejectsConcurrentLeaseAndReleasesOnClose)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintWorkspace first,second;
    first.open(r.services);NX_EXPECT(first.active()&&r.platform.blueprintLease);
    if(!first.active())return;
    second.open(r.services);NX_EXPECT(!second.active()&&r.platform.blueprintLease);
    second.recover(r.services);second.close(r.services);
    NX_EXPECT(r.platform.blueprintLease);
    first.close(r.services);NX_EXPECT(!r.platform.blueprintLease);
    second.open(r.services);NX_EXPECT(second.active()&&r.platform.blueprintLease);
    second.close(r.services);NX_EXPECT(!r.platform.blueprintLease);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeBlueprintDropNamesProtectManagedFilesAndKeepExtensions)
{
    NX_EXPECT(protectedBlueprintDrop("blueprint-recovery.bp.json"));
    NX_EXPECT(protectedBlueprintDrop("blueprint-project-test.bp.json"));
    NX_EXPECT(protectedBlueprintDrop("example.bp.json"));
    NX_EXPECT(!protectedBlueprintDrop("example.as"));
    NX_EXPECT(blueprintDropName("blueprint-recovery.bp.json",0)=="import-blueprint-recovery.bp.json");
    NX_EXPECT(blueprintFileName(blueprintDropName("blueprint-recovery.bp.json",0)));
    NX_EXPECT(blueprintDropName("blueprint-project-test.bp.json",1)=="import-blueprint-project-test-2.bp.json");
    NX_EXPECT(blueprintDropName("example.bp.json",2)=="example-3.bp.json");
    NX_EXPECT(blueprintDropName("example.as",1)=="example-2.as");
    NX_EXPECT(blueprintDropName("texture.png",1)=="texture-2.png");
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspaceBrowserRecoversArchivesAndImportsSource)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
    r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    const std::string archive="own/blueprint-recovery-conflict-123-1.bak";
    const std::string corrupt="own/blueprint-recovery-damaged-123-2.bak";
    const std::string source="class Source : Screen { void onEnter(){ Save::set(\"source\",\"ok\"); } }";
    BlueprintDocument original;std::string error,bytes,code;
    NX_EXPECT(importBlueprintScreen("class Archived : Screen { void onEnter(){ Save::set(\"archive\",\"ok\"); } }",original,error));
    NX_EXPECT(original.serialize(bytes,error));
    r.platform.files[archive]=bytes;r.platform.files[corrupt]="broken";
    r.platform.files["own/example.as"]=source;
    BlueprintWorkspace studio;studio.open(r.services);
    NX_EXPECT(studio.active());if(!studio.active())return;
    auto& state=r.platform.state;state.hasMouse=true;
    auto frame=[&]()
    {
        r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;
        studio.update(r.services);studio.checkpoint(r.services);
        r.device->beginFrame({});r.canvas.begin();studio.draw(r.canvas);r.canvas.end();r.device->endFrame();
    };
    auto click=[&](float x,float y)
    {
        state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();
        state.mouseButtons[0]=false;frame();
    };
    auto type=[&](const char* value)
    {
        for(const char* p=value;*p;++p){state.type(static_cast<u32>(*p));frame();}
        state.type(13);frame();
    };
    frame();click(77,18);click(77,48);click(140,282); // Import & recover
    // A malformed archive does not replace the current document or close the browser.
    click(500,216);NX_EXPECT(r.platform.files[corrupt]=="broken");
    click(500,180);
    const std::string recovery="own/blueprint-recovery.bp.json";
    NX_EXPECT(r.platform.files.count(recovery)&&studio.recoveryProtected());
    BlueprintDocument restored;
    const auto restoredBytes=r.platform.files[recovery];
    NX_EXPECT(restored.load(restoredBytes.data(),restoredBytes.size(),error)&&compileBlueprint(restored,code,error));
    NX_EXPECT(code.find("Save::set(\"archive\", \"ok\")")!=std::string::npos);
    click(77,18);click(77,48);click(755,133);type("Restored Archive");
    NX_EXPECT(r.platform.files.count("own/blueprint-project-Restored Archive.bp.json"));
    NX_EXPECT(r.platform.files[archive]==bytes&&r.platform.files[corrupt]=="broken");
    // Import & recover excludes managed projects: two archives, then standalone source.
    click(77,18);click(77,48);click(140,282);click(500,252);
    const auto importedBytes=r.platform.files[recovery];
    BlueprintDocument imported;
    NX_EXPECT(imported.load(importedBytes.data(),importedBytes.size(),error)&&compileBlueprint(imported,code,error));
    NX_EXPECT(code.find("Save::set(\"source\", \"ok\")")!=std::string::npos);
    NX_EXPECT(r.platform.files["own/example.as"]==source&&r.platform.files[archive]==bytes);
    studio.close(r.services);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspaceImportsNativeExportScreensAndTheirAssets)
{
    // Ordinary IDs, the default Screen, a single default Screen, native main and Behaviour conflicts.
    for(int scenario=0;scenario<7;++scenario)
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.workspaceFiles=true;
        r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";
        r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
        if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
        r.step(3);r.screens.setDevelopmentPaused(true);
        NX_EXPECT(blueprintImportProjectFolderName("project-demo"));
        NX_EXPECT(blueprintImportProjectFolderName("bp-1790000000-1"));
        NX_EXPECT(!blueprintImportProjectFolderName("bp-1790000000-"));
        NX_EXPECT(!blueprintImportProjectFolderName("bp-1790000000-1-2"));
        NX_EXPECT(!blueprintImportProjectFolderName("project-"));
        NX_EXPECT(!blueprintImportProjectFolderName("bpa-1790000000-1"));
        const std::string staged="own/bp-1790000000-1";
        const bool cooked=scenario==6;
        const std::string folder=cooked?staged+"/media/cook-game":staged;
        const std::string scope=cooked?"/shared":"/_global";
        const std::string firstId=cooked?"start":scenario==0?"intro":scenario>=3?"main":"Screen";
        if(cooked)
        {
            r.platform.files[staged+"/media/game.json"]="{\"title\":\"Cooked Template\",\"folder\":\"cook-game\",\"home\":\"start\"}";
            r.platform.files[folder+scope+"/README.md"]="Cook documentation, not runtime media";
        }
        const bool multiple=scenario!=2;
        const std::vector<std::string> expected=multiple?std::vector<std::string>{firstId,"level"}:std::vector<std::string>{firstId};
        const std::string first=scenario>=4?"class Actor : Behaviour {void start(){Save::set(\"actor\",\"first\");}} class Start : Screen {void onEnter(){Entity@ a=Scene::spawn(Vec2(0.0f,0.0f));a.add(Actor());}}":scenario==3?"class Start : Screen { void onEnter(){ LaunchLevel(); } }":multiple?"class Start : Screen { void onEnter(){ Screens::push(\"level\"); } }":"class Start : Screen { void onEnter(){ Save::set(\"start\",\"ok\"); } }";
        const std::string second=scenario>=4?std::string("class Actor : Behaviour {void start(){Save::set(\"actor\",\"")+(scenario==4?"first":"second")+"\");}} class LevelScreen : Screen {void onEnter(){Entity@ a=Scene::spawn(Vec2(0.0f,0.0f));a.add(Actor());}}":"class LevelScreen : Screen { void onEnter(){ Save::set(\"level\",\"ok\"); } }";
        const std::string originalManifest="{\n  \"title\": \"Original title\", \"category\": \"Game\", \"order\": 7, \"custom\": [1,2]\n}\n";
        r.platform.files[folder+"/"+firstId+"/screen.json"]=originalManifest;
        r.platform.ownFolders.insert(folder+scope);
        r.platform.files[folder+scope+"/shared/data.bin"]=std::string("shared\0bytes",12);
        const std::string entry=scenario==3?"#include \"global:shared/entry.as\"\n":first;
        if(scenario==3)r.platform.files[folder+scope+"/shared/entry.as"]="#include \"asset:entry.as\"\nvoid LaunchLevel(){ Save::set(\"helper\",\"ran\"); Screens::push(\"level\"); }\n";
        if(scenario==3)r.platform.files[folder+"/"+firstId+"/asset/entry.as"]=first;
        r.platform.files[folder+"/"+firstId+"/main.as"]=entry;
        if(multiple)r.platform.files[folder+"/level/main.as"]=second;
        for(const auto& screen:expected)
        {
            r.platform.ownFolders.insert(folder+"/"+screen+"/asset");
            r.platform.files[folder+"/"+screen+"/asset/data.bin"]=std::string(screen)+std::string("\0\xff",2);
        }
        BlueprintWorkspace studio;studio.open(r.services);
        NX_EXPECT(studio.active());if(!studio.active())return;
        auto& state=r.platform.state;state.hasMouse=true;
        auto frame=[&]()
        {
            r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;
            studio.update(r.services);studio.checkpoint(r.services);
            r.device->beginFrame({});r.canvas.begin();studio.draw(r.canvas);r.canvas.end();r.device->endFrame();
        };
        auto click=[&](float x,float y)
        {
            state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();
            state.mouseButtons[0]=false;frame();
        };
        frame();click(77,18);click(77,48);click(140,282);click(500,180); // Import & recover
        const std::string recovery="own/blueprint-recovery.bp.json";
        NX_EXPECT(r.platform.files.count(recovery)&&studio.recoveryProtected());
        BlueprintDocument project;std::string error;
        const auto bytes=r.platform.files[recovery];
        NX_EXPECT(project.load(bytes.data(),bytes.size(),error));
        std::vector<BlueprintScreenOutput> output;
        NX_EXPECT(compileBlueprintProject(project,output,error)&&output.size()==expected.size());
        NX_EXPECT(project.screens()==expected);
        NX_EXPECT(project.screenManifest(firstId)&&*project.screenManifest(firstId)==originalManifest);
        if(!output.empty())NX_EXPECT(output[0].manifest==originalManifest);
        NX_EXPECT(r.platform.files[folder+"/"+firstId+"/screen.json"]==originalManifest);
        NX_EXPECT(project.name==(cooked?"Cooked Template":"bp-1790000000-1"));
        const auto shared="own/"+project.assetRoot+"/_global/shared/data.bin";
        NX_EXPECT(r.platform.files[shared]==r.platform.files[folder+scope+"/shared/data.bin"]);
        if(cooked)NX_EXPECT(!r.platform.files.count("own/"+project.assetRoot+"/_global/README.md"));
        std::string cloned;NX_EXPECT(blueprintCreateAssetRoot(r.platform,cloned,error)&&blueprintCopySharedAssets(r.platform,project.assetRoot,cloned,error));
        NX_EXPECT(r.platform.files["own/"+cloned+"/_global/shared/data.bin"]==r.platform.files[shared]);
        for(const auto& screen:expected)
            NX_EXPECT(r.platform.files["own/"+project.assetRoot+"/"+screen+"/asset/data.bin"]==r.platform.files[folder+"/"+screen+"/asset/data.bin"]);
        NX_EXPECT(r.platform.files[folder+"/"+firstId+"/main.as"]==entry);
        if(multiple)NX_EXPECT(r.platform.files[folder+"/level/main.as"]==second);
        if(scenario>=4&&output.size()==2)
        {
            NX_EXPECT(project.behaviours().size()==(scenario==4?1u:2u));
            std::vector<Screens::PreviewScreen> preview;
            for(const auto& o:output)
            {
                Screens::PreviewScreen p;snprintf(p.info.id,sizeof(p.info.id),"%s",o.id.c_str());p.source=o.source;p.manifest=o.manifest;preview.push_back(p);
            }
            NX_EXPECT(r.screens.startProjectPreview(preview,"level",error,project.assetRoot));
            if(r.screens.previewing())
            {
                r.step(5);NX_EXPECT(!r.screens.failed()&&strcmp(r.services.save->get("actor","missing"),scenario==4?"first":"second")==0);
                r.screens.stopPreview();
            }
        }
        if(scenario==3&&output.size()==2)
        {
            NX_EXPECT(project.function("main","LaunchLevel"));
            // Play an imported main while the real Redux main is still on the host stack.
            std::vector<Screens::PreviewScreen> preview;
            for(const auto& o:output)
            {
                Screens::PreviewScreen p;snprintf(p.info.id,sizeof(p.info.id),"%s",o.id.c_str());p.source=o.source;p.manifest=o.manifest;preview.push_back(p);
            }
            NX_EXPECT(r.screens.startProjectPreview(preview,"main",error,project.assetRoot));
            if(r.screens.previewing())
            {
                char resolved[192];
                NX_EXPECT(resolveAsset(r.services,"global:shared/data.bin",resolved,sizeof(resolved))&&shared==resolved);
                NX_EXPECT(resolveAsset(r.services,"shared:shared/data.bin",resolved,sizeof(resolved))&&shared==resolved);
                NX_EXPECT(resolveAsset(r.services,"engine:freesans.sfn",resolved,sizeof(resolved))&&strcmp(resolved,"engine/freesans.sfn")==0);
                NX_EXPECT(resolveAsset(r.services,"global:freesans.sfn",resolved,sizeof(resolved))&&strcmp(resolved,"engine/freesans.sfn")==0);
                r.step(5);NX_EXPECT(r.screens.depth()==3&&strcmp(r.screens.current(),"level")==0);
                NX_EXPECT(strcmp(r.services.save->get("level","missing"),"ok")==0);
                NX_EXPECT(strcmp(r.services.save->get("helper","missing"),"ran")==0);
                r.screens.home();r.step(1);NX_EXPECT(r.screens.depth()==2&&strcmp(r.screens.current(),"main")==0);
                r.screens.stopPreview();
                NX_EXPECT(r.screens.depth()==1&&r.services.save==&r.save&&strcmp(r.screens.current(),"main")==0);
                NX_EXPECT(strcmp(r.save.get("level","missing"),"missing")==0);
                NX_EXPECT(resolveAsset(r.services,"global:shared/data.bin",resolved,sizeof(resolved))&&strcmp(resolved,"showcase/shared/shared/data.bin")==0);
            }
        }
        studio.close(r.services);
    }
}
#endif

NX_TEST(nativeImportedBehaviourExecutesInOriginalWorld)
{
    BlueprintDocument doc;std::string error,source;
    const char* code=R"(class Counter : Behaviour {
        int count;
        void start(){count=1;Record();}
        void Record(){if(count==1){Save::set(entity.name,"started");}}
        void onHit(Entity@ partner){Save::set(partner.name,entity.name);}
    }
    class Example : Screen {})";
    if(!importBlueprintScreen(code,doc,error)||!compileBlueprint(doc,source,error)){NX_EXPECT(false);return;}
    source+=R"(void setup(){
        Entity@ a=Scene::spawn(Vec2(0,0)); a.name="imported"; a.circle(10,1,1 << 2); a.add(BP_Behaviour_Counter());
        Entity@ b=Scene::spawn(Vec2(0,0)); b.name="partner"; b.circle(10,2,0);
    })";
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    World world(r.assets,r.host,"blueprint",64,32);world.space().init(&r.solids,&r.audio);r.services.world=&world;
    if(!compile(r.host,source.c_str())){NX_EXPECT(false);r.services.world=nullptr;return;}
    NX_EXPECT(r.host.call(r.host.find("blueprint","void setup()")));
    NX_EXPECT(world.update(1.0f/60));NX_EXPECT(world.update(1.0f/60));
    NX_EXPECT(strcmp(r.save.get("imported","missing"),"started")==0);
    NX_EXPECT(strcmp(r.save.get("partner","missing"),"imported")==0);
    r.services.world=nullptr;
}

NX_TEST(nativeImportedDirectAttachmentRunsThroughScreenLifecycle)
{
    BlueprintDocument doc;std::string error,source;
    const char* original=R"(class Actor : Behaviour {void start(){Save::set("actor","started");}}
        class Example : Screen {void onEnter(){Entity@ a=Scene::spawn(Vec2(0.0f,0.0f));a.add(Actor());}})";
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,source,error)){NX_ERROR("Attachment import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& code:std::vector<std::string>{original,source})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Attachment\"}";
        r.platform.files["project/main/main.as"]=code;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(5);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("actor","missing"),"started")==0);
    }
}

NX_TEST(nativeImportedInitializersRunAtInstanceConstruction)
{
    BlueprintDocument doc;std::string error,source;
    const char* original=R"(class Actor : Behaviour {int count=5;void start(){count++;if(count==6){Save::set(entity.name,"ok");}}}
        class Example : Screen {int count=7;void onEnter(){if(count==7){Save::set("screen","ok");}count++;Entity@ a=Scene::spawn(Vec2(0.0f,0.0f));a.name="first";a.add(Actor());Entity@ b=Scene::spawn(Vec2(1.0f,0.0f));b.name="second";b.add(Actor());}})";
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,source,error)){NX_ERROR("Initializer import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& code:std::vector<std::string>{original,source})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Initializers\"}";
        r.platform.files["project/main/main.as"]=code;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(5);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("screen","missing"),"ok")==0&&strcmp(r.save.get("first","missing"),"ok")==0&&strcmp(r.save.get("second","missing"),"ok")==0);
    }
}

NX_TEST(nativeImportedModuleGlobalsShareStateAcrossBehaviourInstances)
{
    BlueprintDocument doc;std::string error,source;
    const char* original=R"(int count=2; void Bump(){count++;}
        class Actor : Behaviour {void start(){count++;if(count==4){Save::set("first","ok");}if(count==5){Save::set("second","ok");}}}
        class Example : Screen {void onEnter(){Bump();Entity@ a=Scene::spawn(Vec2(0.0f,0.0f));a.add(Actor());Entity@ b=Scene::spawn(Vec2(1.0f,0.0f));b.add(Actor());}})";
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,source,error)){NX_ERROR("Global import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& code:std::vector<std::string>{original,source})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Globals\"}";
        r.platform.files["project/main/main.as"]=code;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(5);
        NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("first","missing"),"ok")==0&&strcmp(r.save.get("second","missing"),"ok")==0);
    }
}

NX_TEST(nativeImportedMultiScreenGlobalsRunInSeparateModules)
{
    BlueprintDocument project;project.name="Modules";std::string error;
    for(const auto& owner:std::vector<std::string>{"main","level"})
    {
        const auto code=std::string("int count=")+(owner=="main"?"1":"9")+"; class Actor : Behaviour {void start(){count++;if(count==3){Save::set(\"main_count\",\"ok\");}if(count==11){Save::set(\"level_count\",\"ok\");}}} class Example : Screen {void onEnter(){count++;Entity@ a=Scene::spawn(Vec2(0.0f,0.0f));a.add(Actor());}}";
        BlueprintDocument doc;if(!importBlueprintScreen(code,doc,error)||!mergeImportedBlueprintScreen(project,std::move(doc),owner,error)){NX_ERROR("Module import: %s",error.c_str());NX_EXPECT(false);return;}
    }
    std::vector<BlueprintScreenOutput> output;if(!compileBlueprintProject(project,output,error)){NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    for(const auto& o:output){r.platform.files["project/"+o.id+"/screen.json"]=o.manifest;r.platform.files["project/"+o.id+"/main.as"]=o.source;}
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(5);NX_EXPECT(strcmp(r.save.get("main_count","missing"),"ok")==0&&strcmp(r.save.get("level_count","missing"),"missing")==0);
    r.screens.push("level");r.step(5);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("level_count","missing"),"ok")==0);
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspaceGraphicalVariableEditorCreatesAndRemovesDeclarations)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    BlueprintWorkspace studio;studio.open(r.services);if(!studio.active()){NX_EXPECT(false);return;}
    auto& state=r.platform.state;state.hasMouse=true;
    auto frame=[&](){r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;studio.update(r.services);studio.checkpoint(r.services);r.device->beginFrame({});r.canvas.begin();studio.draw(r.canvas);r.canvas.end();r.device->endFrame();};
    auto click=[&](float x,float y){state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();state.mouseButtons[0]=false;frame();};
    auto type=[&](const char* s){for(;*s;++s){state.typed[state.typedCount%InputState::kTyped]=static_cast<u32>(*s);++state.typedCount;}frame();};
    frame();/* + on the Variables header */click(224,656);click(260,170);type("score");click(800,339);type("12");click(750,481);click(1040,132);studio.checkpoint(r.services,true);
    const std::string recovery="own/blueprint-recovery.bp.json";std::string error;
    BlueprintDocument doc;auto bytes=r.platform.files[recovery];
    NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].fields.size()==1);
    if(!doc.graphs.empty()&&!doc.graphs[0].fields.empty())NX_EXPECT(doc.graphs[0].fields[0].name=="score"&&doc.graphs[0].fields[0].value=="12");
    // Drag the declared field from My Blueprint, choose Get, then undo just that placement.
    state.mouseX=120;state.mouseY=656;state.mouseButtons[0]=true;frame();state.mouseX=500;state.mouseY=280;frame();state.mouseButtons[0]=false;frame();
    click(560,320);studio.checkpoint(r.services,true);
    bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].nodes.size()==2);
    if(!doc.graphs.empty()&&doc.graphs[0].nodes.size()==2)NX_EXPECT(doc.graphs[0].nodes[1].kind=="var:get:int"&&doc.graphs[0].nodes[1].ref=="score");
    click(900,53);
    click(224,629);click(300,205);click(980,481);click(1040,132);studio.checkpoint(r.services,true);
    bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].fields.empty());
    studio.close(r.services);
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeWorkspaceRightClickSearchPlacesNodeAndUndoRemovesIt)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;r.platform.files["showcase/main/screen.json"]="{\"title\":\"Home\"}";r.platform.files["showcase/main/main.as"]="class Home : Screen {}";
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);BlueprintWorkspace studio;studio.open(r.services);if(!studio.active()){NX_EXPECT(false);return;}
    auto& state=r.platform.state;state.hasMouse=true;
    auto frame=[&](){r.assets.finish();r.input.update(state,1.0f/60);r.platform.now+=1.0/60;studio.update(r.services);studio.checkpoint(r.services);r.device->beginFrame({});r.canvas.begin();studio.draw(r.canvas);r.canvas.end();r.device->endFrame();};
    auto click=[&](float x,float y){state.mouseX=x;state.mouseY=y;state.mouseButtons[0]=true;frame();state.mouseButtons[0]=false;frame();};
    frame();state.mouseX=500;state.mouseY=200;state.mouseButtons[1]=true;frame();state.mouseButtons[1]=false;frame();
    for(char ch:std::string("branch")){state.typed[state.typedCount%InputState::kTyped]=static_cast<u32>(ch);++state.typedCount;}frame();
    click(550,275);studio.checkpoint(r.services,true);
    BlueprintDocument doc;std::string error;const std::string recovery="own/blueprint-recovery.bp.json";auto bytes=r.platform.files[recovery];
    NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].nodes.size()==2);
    if(!doc.graphs.empty()&&doc.graphs[0].nodes.size()==2)NX_EXPECT(doc.graphs[0].nodes[1].kind=="branch");
    // Undo to the original clean document deliberately clears the recovery draft.
    click(900,53);studio.checkpoint(r.services,true);NX_EXPECT(r.platform.files[recovery].empty());
    click(990,53);studio.checkpoint(r.services,true);bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].nodes.size()==2);
    click(900,53);studio.checkpoint(r.services,true);NX_EXPECT(r.platform.files[recovery].empty());
    // Fit leaves the entry node at (272,100), with its execution output at (468,138).
    auto drag=[&](float x1,float y1,float x2,float y2){state.mouseX=x1;state.mouseY=y1;state.mouseButtons[0]=true;frame();state.mouseX=x2;state.mouseY=y2;frame();state.mouseButtons[0]=false;frame();};
    auto type=[&](const char* value){for(;*value;++value){state.typed[state.typedCount%InputState::kTyped]=static_cast<u32>(*value);++state.typedCount;}frame();};
    drag(468,138,600,200);type("branch");type("\r");studio.checkpoint(r.services,true);
    bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].nodes.size()==2&&doc.graphs[0].links.size()==1);
    if(!doc.graphs.empty()&&doc.graphs[0].nodes.size()==2)NX_EXPECT(doc.graphs[0].nodes[1].kind=="branch");
    // The newly placed branch begins at (600,200); its condition is the second input.
    drag(600,260,420,380);type("bool");type("\r");studio.checkpoint(r.services,true);
    bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].nodes.size()==3&&doc.graphs[0].links.size()==2);
    click(900,53);studio.checkpoint(r.services,true);bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].nodes.size()==2&&doc.graphs[0].links.size()==1);
    state.keys[static_cast<size_t>(Key::Control)]=true;state.mouseX=534;state.mouseY=180;state.mouseButtons[1]=true;frame();state.mouseButtons[1]=false;frame();state.keys[static_cast<size_t>(Key::Control)]=false;frame();
    studio.checkpoint(r.services,true);bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].links.size()==1);
    if(doc.graphs[0].links.size()==1)NX_EXPECT(doc.graphs[0].links[0].route.size()==1);
    // Marquee both nodes, align with Q, then undo without changing the original route.
    drag(260,90,950,330);state.keys[static_cast<size_t>(Key::Q)]=true;frame();state.keys[static_cast<size_t>(Key::Q)]=false;frame();
    studio.checkpoint(r.services,true);bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error));
    if(doc.graphs[0].nodes.size()==2)NX_EXPECT(doc.graphs[0].nodes[0].y==doc.graphs[0].nodes[1].y);
    click(900,53);drag(260,90,950,330);
    // Shift snaps the anchor to a 16-unit grid while preserving group offsets.
    state.keys[static_cast<size_t>(Key::Shift)]=true;drag(320,115,350,147);state.keys[static_cast<size_t>(Key::Shift)]=false;frame();
    studio.checkpoint(r.services,true);bytes=r.platform.files[recovery];NX_EXPECT(doc.load(bytes.data(),bytes.size(),error));
    if(doc.graphs[0].nodes.size()==2){NX_EXPECT(std::fmod(doc.graphs[0].nodes[0].x,16.f)==0&&std::fmod(doc.graphs[0].nodes[0].y,16.f)==0);}
    click(900,53);drag(260,90,950,330);
    click(112,18);click(112,104);click(410,140);type("\r");studio.checkpoint(r.services,true);bytes=r.platform.files[recovery];
    NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].comments.size()==1);
    if(doc.graphs[0].comments.size()==1)NX_EXPECT(doc.graphs[0].comments[0].members.size()==2);
    click(112,18);click(112,104);click(410,50);studio.checkpoint(r.services,true);bytes=r.platform.files[recovery];
    NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].links.size()==1&&doc.graphs[0].links[0].route.empty());
    click(900,53);studio.checkpoint(r.services,true);bytes=r.platform.files[recovery];
    NX_EXPECT(doc.load(bytes.data(),bytes.size(),error)&&doc.graphs[0].links.size()==1&&doc.graphs[0].links[0].route.size()==1);
    studio.close(r.services);
}
#endif

NX_TEST(nativeCollapsedFunctionExecutesLikeOriginalSource)
{
    const std::string original=R"(class Example : Screen {int score=4;void onEnter(){score++;score=score+2;if(score==7){Save::set("collapse","ok");}}})";
    BlueprintDocument doc;std::string error,uncollapsed,collapsed;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,uncollapsed,error)){NX_ERROR("Collapse source: %s",error.c_str());NX_EXPECT(false);return;}
    // Select the first two assignments and their data dependencies, excluding the branch.
    const auto& g=doc.graphs[0];std::vector<size_t> selected;std::vector<bool> seen(g.nodes.size(),false);
    for(size_t i=0;i<g.nodes.size();++i)if(g.nodes[i].kind=="var:set:int"){selected.push_back(i);seen[i]=true;}
    for(size_t i=0;i<selected.size();++i)for(const auto& l:g.links)if(l.to==selected[i]&&l.input!="in"&&!seen[l.from]){seen[l.from]=true;selected.push_back(l.from);}
    if(!doc.collapseToFunction(0,selected,"ApplyScore",error)||!compileBlueprint(doc,collapsed,error)){NX_ERROR("Collapse function: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& code:std::vector<std::string>{original,uncollapsed,collapsed})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Collapse\"}";r.platform.files["project/main/main.as"]=code;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(5);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("collapse","missing"),"ok")==0);
    }
}

NX_TEST(nativeInlineMacrosPreserveRuntimeAcrossRepeatedCalls)
{
    const std::string original=R"(class Example : Screen {int score=1;void Add(int amount){score=score+amount;}void onEnter(){Add(2);Add(4);if(score==7){Save::set("macro","ok");}}})";
    BlueprintDocument doc;std::string error,source;
    if(!importBlueprintScreen(original,doc,error)){NX_ERROR("Macro import: %s",error.c_str());NX_EXPECT(false);return;}
    const auto* fn=doc.function("Screen","Add");NX_EXPECT(fn);if(!fn)return;
    if(!doc.setInlineMacro(static_cast<size_t>(fn-doc.graphs.data()),true,error)||!compileBlueprint(doc,source,error)){NX_ERROR("Macro compile: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& code:std::vector<std::string>{original,source})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Macro\"}";r.platform.files["project/main/main.as"]=code;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(5);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("macro","missing"),"ok")==0);
    }
}

NX_TEST(nativeImportedArraysExecuteLikeOriginalScript)
{
    const std::string original=R"(array<int> shared;class Example : Screen {array<int> scores;void onEnter(){scores.insertLast(3);scores.resize(2);scores[1]=7;shared.insertLast(scores[1]);if(shared.length()==uint(1)&&shared[0]==7){Save::set("arrays","ok");}shared.removeAt(0);if(shared.length()==uint(0)){Save::set("empty","ok");}}})";
    BlueprintDocument doc;std::string error,source;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,source,error)){NX_ERROR("Array import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& code:std::vector<std::string>{original,source})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Arrays\"}";r.platform.files["project/main/main.as"]=code;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(5);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("arrays","missing"),"ok")==0&&strcmp(r.save.get("empty","missing"),"ok")==0);
    }
}

#include "blueprint_orbit_fixture.h"
NX_TEST(nativeBlueprintCameraOrbitKeepsCubeCenteredAndReturnsToStart)
{
    for(const int variant:{0,1,2})
    {
    BlueprintDocument doc;std::string error,source,manifest;
    if(!blueprint_orbit::author(doc,error,variant)||!compileBlueprintScreen(doc,source,manifest,error)){NX_ERROR("Orbit compile: %s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["project/main/screen.json"]=manifest;r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    // Screens::draw deliberately skips the loading frame until the first update.
    r.step(2);if(r.screens.failed()||!r.services.world){NX_EXPECT(false);return;}
    auto& world=*r.services.world;auto& space=world.space();
    const auto cube=world.findNamed("Cube"),floor=world.findNamed("Floor");NX_EXPECT(cube&&floor);if(!cube||!floor)return;
    const auto* box=space.getAppearance(cube);const auto* plane=space.getAppearance(floor);
    NX_EXPECT(box&&box->solid==Solid::Box&&plane&&plane->solid==Solid::Plane);
    const auto* cubeSpatial=space.getSpatial(cube);const auto* floorSpatial=space.getSpatial(floor);
    NX_EXPECT(cubeSpatial&&fabsf(cubeSpatial->place.y-0.5f)<0.001f&&floorSpatial&&fabsf(floorSpatial->place.y)<0.001f&&fabsf(floorSpatial->size.x-20)<0.001f);
    auto check=[&](float x,float z,float tolerance)
    {
        const Vec3 eye=space.cameraPlace();Vec2 projected{};
        const bool visible=space.toScreen({0,0.5f,0},projected);
        NX_INFO("Orbit variant %d: expected (%.3f, %.3f), actual (%.3f, %.3f, %.3f), projected (%.2f, %.2f), drawn %u",variant,x,z,eye.x,eye.y,eye.z,projected.x,projected.y,static_cast<unsigned>(space.stats().drawn));
        NX_EXPECT(fabsf(eye.x-x)<tolerance&&fabsf(eye.y-2.5f)<0.001f&&fabsf(eye.z-z)<tolerance);
        NX_EXPECT(fabsf(sqrtf(eye.x*eye.x+eye.z*eye.z)-6)<0.001f);
        NX_EXPECT(visible&&fabsf(projected.x-640)<1&&fabsf(projected.y-360)<1);
        NX_EXPECT(space.stats().drawn>=2&&r.device->stats().rejected==0);
    };
    check(0,6,0.20f);r.step(120);check(6,0,0.20f);r.step(120);check(0,-6,0.20f);r.step(120);check(-6,0,0.20f);r.step(122);check(0,6,0.001f);
    const auto stopped=space.cameraPlace();r.step(120);const auto later=space.cameraPlace();
    NX_EXPECT(fabsf(stopped.x-later.x)<0.00001f&&fabsf(stopped.z-later.z)<0.00001f&&!r.screens.failed());
    if(variant==2)
    {
        // The completed action must still follow its live target and tolerate deletion.
        auto* spatial=space.getSpatial(cube);NX_EXPECT(spatial!=nullptr);if(!spatial)return;
        spatial->place={2,1.5f,-3};r.step(2);
        const Vec3 moved=space.cameraPlace();Vec2 projected{};
        NX_EXPECT(fabsf(moved.x-2)<0.001f&&fabsf(moved.y-3.5f)<0.001f&&fabsf(moved.z-3)<0.001f);
        NX_EXPECT(space.toScreen({2,1.5f,-3},projected)&&fabsf(projected.x-640)<1&&fabsf(projected.y-360)<1);
        world.destroyEntity(cube);r.step(3);const Vec3 after=space.cameraPlace();
        NX_EXPECT(!r.screens.failed()&&fabsf(after.x-moved.x)<0.001f&&fabsf(after.y-moved.y)<0.001f&&fabsf(after.z-moved.z)<0.001f);
    }
    NX_INFO("Blueprint orbit variant %d: completed position, projection and endpoint assertions.",variant);
    }
}

NX_TEST(nativeCameraSequencerFollowsActorAndDispatchesMarkersOnce)
{
    BlueprintDocument doc;std::string error,source,manifest,id;
    // The timeline fixture renders without setting another camera in Draw.
    NX_EXPECT(blueprint_orbit::author(doc,error,1));
    auto& update=doc.graphs[1];update.nodes.resize(1);update.links.clear();
    const std::string encoded="0,0,2,8,0,0,0,60,0;0.5,4,2,8,0,0,0,50,2@Reveal;2,0,2,4,0,0,0,60,1";
    std::vector<BlueprintCameraKey> keys;
    bool authored=blueprintCameraKeys(encoded,keys,error)&&doc.createVisualAsset("sequence",id,error)&&doc.setCameraSequenceKeys(id,keys,error);
    size_t gi=0,ni=0;authored=authored&&doc.placeCameraSequence("Screen",id,gi,ni,error)&&doc.setInputValue(gi,ni,"play","true",error)&&doc.setInputValue(gi,ni,"anchor","Cube",error)&&doc.addFunction("Reveal",error);
    const size_t f=doc.graphs.size()-1;
    authored=authored&&doc.addNode(f,"api:Save:Save::set:string,string",300,60,error)&&doc.connect(f,0,"then",1,"in",error)&&doc.setInputValue(f,1,"key","boss_reveal",error)&&doc.setInputValue(f,1,"value","yes",error);
    authored=authored&&doc.addNode(gi,"branch",500,60,error)&&doc.addNode(gi,"api:Save:Save::set:string,string",780,60,error)&&doc.connect(gi,ni,"then",2,"in",error)&&doc.connect(gi,ni,"finished",2,"condition",error)&&doc.connect(gi,2,"true",3,"in",error)&&doc.setInputValue(gi,3,"key","boss_finished",error)&&doc.setInputValue(gi,3,"value","yes",error);
    if(!authored||!compileBlueprintScreen(doc,source,manifest,error)){NX_ERROR("Sequencer compile: %s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["project/main/screen.json"]=manifest;r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(2);if(r.screens.failed()||!r.services.world){NX_EXPECT(false);return;}
    auto& world=*r.services.world;auto& space=world.space();auto cube=world.findNamed("Cube");
    auto* spatial=space.getSpatial(cube);NX_EXPECT(spatial!=nullptr);if(!spatial)return;
    NX_EXPECT(strcmp(r.save.get("boss_reveal","missing"),"missing")==0);
    spatial->place={2,1.5f,-3};r.step(2);
    Vec2 projected{};const auto tracked=space.cameraPlace();const bool visible=space.toScreen({2,1.5f,-3},projected);NX_INFO("Sequencer anchor: camera %.3f %.3f %.3f projected %.3f %.3f",tracked.x,tracked.y,tracked.z,projected.x,projected.y);NX_EXPECT(visible&&fabsf(projected.x-640)<1&&fabsf(projected.y-360)<1);
    r.step(40);NX_EXPECT(strcmp(r.save.get("boss_reveal","missing"),"yes")==0);
    r.save.set("boss_reveal","once");
    r.step(120);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("boss_reveal","missing"),"once")==0&&strcmp(r.save.get("boss_finished","missing"),"yes")==0);
    const auto end=space.cameraPlace();NX_INFO("Sequencer endpoint: %.3f %.3f %.3f",end.x,end.y,end.z);NX_EXPECT(fabsf(end.x-2)<0.01f&&fabsf(end.y-3.5f)<0.01f&&fabsf(end.z-1)<0.01f);
    r.save.set("boss_finished","once");r.step(60);NX_EXPECT(strcmp(r.save.get("boss_finished","missing"),"once")==0&&!r.screens.failed());
}

NX_TEST(nativeLinkedWidgetPageRunsWithoutSnapshotFile)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool authored=doc.createVisualAsset("widget",id,error)&&
        doc.appendVisualWidget(id,"label","Health",error)&&
        doc.appendVisualWidget(id,"progress","",error)&&
        doc.connectVisualWidget("Screen",id,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(authored);if(!authored)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Linked HUD\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed());
    if(!r.services.ui){NX_EXPECT(false);return;}
    const auto* label=r.services.ui->find("item-1");
    const auto* progress=r.services.ui->find("item-2");
    NX_EXPECT(label&&label->text=="Health");
    NX_EXPECT(progress&&progress->value==0.75f);
}

NX_TEST(nativeUpstreamBlueprintFactoriesAndAnimationArrayPinsCompile)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    // Compile, but do not execute a real network connection.
    const bool authored=doc.editVariableDeclaration("Screen","field music:Playlist@",error)&&
        doc.editVariableDeclaration("Screen","global socket:WebSocket@",error)&&
        doc.editVariableDeclaration("Screen","field names:array<string>",error)&&
        doc.editVariableDeclaration("Screen","field points:array<float>",error)&&
        doc.addNode(0,"create:playlist",0,0,error)&&doc.addVariableNode(0,"music",false,true,0,0,error)&&
        doc.connect(0,0,"then",1,"in",error)&&doc.connect(0,1,"then",2,"in",error)&&doc.connect(0,1,"result",2,"value",error)&&
        doc.addNode(0,"create:websocket",0,0,error)&&doc.setInputValue(0,3,"url","ws://127.0.0.1:9",error)&&
        doc.addVariableNode(0,"socket",true,true,0,0,error)&&doc.connect(0,2,"then",3,"in",error)&&doc.connect(0,3,"then",4,"in",error)&&doc.connect(0,3,"result",4,"value",error)&&
        doc.addNode(1,"spawn:box",0,0,error)&&doc.addVariableNode(1,"names",false,false,0,0,error)&&
        doc.addVariableNode(1,"points",false,false,0,0,error)&&
        doc.addNode(1,"api:Entity:animateBlend:Entity@,array<string>@,array<float>@,float",0,0,error)&&
        doc.connect(1,0,"then",1,"in",error)&&doc.connect(1,1,"then",4,"in",error)&&doc.connect(1,1,"result",4,"target",error)&&
        doc.connectCompatible(1,2,"value",4,"names",error)&&doc.connectCompatible(1,3,"value",4,"at",error);
    NX_EXPECT(authored&&compileBlueprint(doc,source,error));
    if(!source.empty())NX_EXPECT(compile(r.host,source.c_str()));
}

NX_TEST(nativeImportedUpstreamPlaylistGraphCompilesAndRuns)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    const char* script=R"AS(
class Example : Screen {
    Playlist@ music;
    void onEnter() {
        @music = Playlist();
        music.shuffle = true;
        if (music.shuffle) Save::set("playlist_ok","yes");
        music.stop();
        @music = null;
    }
}
)AS";
    BlueprintDocument doc;std::string error,source;
    const bool ok=importBlueprintScreen(script,doc,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Playlist graph\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("playlist_ok","missing"),"yes")==0);
}

NX_TEST(nativeLinkedActorsInstantiateIndependentEntities)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool ok=doc.createVisualAsset("actor",id,error)&&doc.setVisualActorShape(id,"sphere",error)&&
        doc.placeVisualActor("Screen",id,"1,2,3",error)&&doc.placeVisualActor("Screen",id,"4,5,6",error)&&
        compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Reusable actor\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(r.services.world!=nullptr);if(!r.services.world)return;
    unsigned first=0,second=0;
    auto& world=*r.services.world;
    world.eachEntity([&](u32 id,const World::Entity& e)
    {
        if(strcmp(e.name,"Root")!=0)return;
        const auto* spatial=world.space().getSpatial(id);if(!spatial)return;
        if(fabsf(spatial->place.x-1)<0.01f&&fabsf(spatial->place.y-2)<0.01f&&fabsf(spatial->place.z-3)<0.01f)++first;
        if(fabsf(spatial->place.x-4)<0.01f&&fabsf(spatial->place.y-5)<0.01f&&fabsf(spatial->place.z-6)<0.01f)++second;
    });
    NX_EXPECT(first==1&&second==1);
}

NX_TEST(nativeActorHierarchySpawnsAndDestroysChildren)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool ok=doc.createVisualAsset("actor",id,error)&&
        doc.appendVisualActorComponent(id,0,"box","0,1.5,0",error)&&
        doc.appendVisualActorComponent(id,1,"sphere","1,0,0",error)&&
        doc.placeVisualActor("Screen",id,"2,0,0",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Actor hierarchy\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    if(!r.services.world){NX_EXPECT(false);return;}
    auto& world=*r.services.world;
    const u32 root=world.findNamed("Root"),child=world.findNamed("Component1"),grandchild=world.findNamed("Component2");
    NX_EXPECT(root&&child&&grandchild&&world.parentOf(child)==root&&world.parentOf(grandchild)==child);
    const auto* spatial=world.space().getSpatial(child);
    NX_EXPECT(spatial&&fabsf(spatial->place.y-1.5f)<0.01f);
    world.destroyEntity(root);r.step(3);
    NX_EXPECT(!world.findNamed("Root")&&!world.findNamed("Component1")&&!world.findNamed("Component2"));
}

NX_TEST(nativeActorComponentsReceiveIndependentBlueprintBehaviours)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool ok=doc.createVisualAsset("actor",id,error)&&doc.addBehaviour("Movement",error)&&
        doc.appendVisualActorComponent(id,0,"sphere","0,1,0",error)&&
        doc.setVisualActorProperty(id,1,"behaviour","Movement",error)&&
        doc.setVisualActorProperty(id,1,"place","0,2,0",error)&&
        doc.placeVisualActor("Screen",id,"0,0,0",error)&&doc.placeVisualActor("Screen",id,"5,0,0",error)&&
        compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Actor behaviours\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    if(!r.services.world){NX_EXPECT(false);return;}
    auto& world=*r.services.world;
    std::vector<asIScriptObject*> attached;
    world.eachEntity([&](u32 id,const World::Entity& entity)
    {
        if(strcmp(entity.name,"Component1")!=0)return;
        if(auto* behaviour=world.behaviour(id))attached.push_back(behaviour);
        const auto* spatial=world.space().getSpatial(id);
        NX_EXPECT(spatial&&fabsf(spatial->place.y-2)<0.01f);
    });
    NX_EXPECT(attached.size()==2);
    if(attached.size()==2)NX_EXPECT(attached[0]!=attached[1]);
}

NX_TEST(nativeActorPhysicsAndInstanceOverridesRun)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool ok=doc.createVisualAsset("actor",id,error)&&
        doc.setVisualActorProperty(id,0,"collision","box:1,1,1",error)&&
        doc.setVisualActorProperty(id,0,"mass","2",error)&&
        doc.setVisualActorProperty(id,0,"gravity","0",error)&&
        doc.placeVisualActor("Screen",id,"0,0,0",error)&&doc.placeVisualActor("Screen",id,"5,0,0",error)&&
        doc.setInputValue(0,1,"instanceName","First",error)&&doc.setInputValue(0,1,"sizeOverride","2,2,2",error)&&
        doc.setVisualActorProperty(id,0,"size","3,3,3",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Actor overrides\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    if(!r.services.world){NX_EXPECT(false);return;}
    auto& world=*r.services.world;
    const auto first=world.findNamed("First"),second=world.findNamed("Root");
    NX_EXPECT(first&&second&&first!=second);
    const auto* one=world.space().getSpatial(first);const auto* two=world.space().getSpatial(second);
    NX_EXPECT(one&&two&&fabsf(one->size.x-2)<0.01f&&fabsf(two->size.x-3)<0.01f);
    const auto* body=world.space().getBody(first);const auto* collider=world.space().getCollider(first);
    NX_EXPECT(body&&fabsf(body->mass-2)<0.01f&&body->gravity==0);
    NX_EXPECT(collider&&collider->shape==Shape3::Box);
}

NX_TEST(nativeActorConvexCollisionRuns)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,id,source;
    const bool ok=doc.createVisualAsset("actor",id,error)&&
        doc.setVisualActorProperty(id,0,"convexCollision","convex:16,4",error)&&
        doc.setVisualActorProperty(id,0,"mass","1",error)&&
        doc.setVisualActorProperty(id,0,"gravity","1",error)&&
        doc.placeVisualActor("Screen",id,"0,3,0",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Native convex actor\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    if(!r.services.world){NX_EXPECT(false);return;}
    auto& world=*r.services.world;
    const auto actor=world.findNamed("Root");NX_EXPECT(actor);if(!actor)return;
    auto& space=world.space();space.setGround(0);space.m_showShapes=true;
    r.step(300);
    const auto* collider=space.getCollider(actor);
    NX_EXPECT(collider&&collider->shape==Shape3::Hull&&collider->hullPoints==16&&collider->hullPieces==4);
    NX_EXPECT(collider&&collider->hulls&&collider->hulls->pieces.count()>0);
    if(collider&&collider->hulls)
        for(const auto& piece:collider->hulls->pieces)NX_EXPECT(piece.points<=16);
    const auto* spatial=space.getSpatial(actor);
    NX_EXPECT(spatial&&fabsf(spatial->place.y-0.5f)<0.08f);
    NX_EXPECT(!r.screens.failed());
}

NX_TEST(nativeNestedWidgetDesignerCompilesIntoLiveRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    const bool ok=doc.createVisualAsset("widget",id,error)&&
        doc.appendVisualWidget(id,"column","",error)&&doc.appendVisualWidget(id,"label","Health",error,"item-1")&&
        doc.appendVisualWidget(id,"progress","",error,"item-1")&&doc.setVisualWidgetProperty(id,"item-3","width","320",error)&&
        doc.connectVisualWidget("Screen",id,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Nested UI\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    if(!r.services.ui){NX_EXPECT(false);return;}
    auto* container=r.services.ui->find("item-1");auto* label=r.services.ui->find("item-2");auto* progress=r.services.ui->find("item-3");
    NX_EXPECT(container&&label&&progress&&label->parent==container&&progress->parent==container&&progress->width==320);
    const char page[]="[{\"button\":\"Do not run\",\"click\":\"MissingHandler\",\"id\":\"design-only\"}]";
    Ui& view=*r.services.ui;
    NX_EXPECT(!view.loadPage(page,sizeof(page)-1,view.root(),nullptr));
    NX_EXPECT(!view.find("design-only"));
    NX_EXPECT(view.loadPage(page,sizeof(page)-1,view.root(),nullptr,"design test",true));
    const auto* design=view.find("design-only");
    NX_EXPECT(design&&design->events[static_cast<size_t>(UiEvent::Click)]==nullptr);
}

NX_TEST(nativeWidgetButtonEventGraphExecutesThroughReduxUi)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;size_t callback=0;
    const bool ok=doc.createVisualAsset("widget",id,error)&&doc.appendVisualWidget(id,"button","Play",error)&&
        doc.connectVisualWidget("Screen",id,error)&&doc.openVisualWidgetEvent("Screen",id,"item-1","click",callback,error)&&
        doc.addConnectedNode(callback,0,"then","api:Save:Save::set:string,string",260,60,error)&&
        doc.setInputValue(callback,1,"key","widget_clicked",error)&&doc.setInputValue(callback,1,"value","yes",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Widget event graph\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    if(!r.services.ui){NX_EXPECT(false);return;}
    auto* button=r.services.ui->find("item-1");
    NX_EXPECT(button);if(!button)return;
    r.services.ui->focus(button);
    r.press(Action::Accept);
    r.step(3);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("widget_clicked","missing"),"yes")==0);
}

NX_TEST(nativeStackAnchorsAdaptToAspectRatio)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    const bool ok=doc.createVisualAsset("widget",id,error)&&doc.appendVisualWidget(id,"stack","",error)&&
        doc.setVisualWidgetProperty(id,"item-1","grow","1",error)&&doc.appendVisualWidget(id,"label","HUD",error,"item-1")&&
        doc.setVisualWidgetProperty(id,"item-2","width","100",error)&&doc.setVisualWidgetProperty(id,"item-2","height","40",error)&&
        doc.setVisualWidgetProperty(id,"item-2","anchor","bottom-right",error)&&doc.setVisualWidgetProperty(id,"item-2","offset","-24,-24",error)&&
        doc.connectVisualWidget("Screen",id,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Anchored HUD\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    auto& view=*r.services.ui;auto* stack=view.find("item-1");auto* label=view.find("item-2");
    NX_EXPECT(stack&&label);if(!stack||!label)return;
    view.drawDesign(r.canvas,0,0,1280,720);
    const float wideX=label->x;
    NX_EXPECT(fabsf(label->x-(stack->w-stack->pad(2)-label->w-24))<0.01f);
    NX_EXPECT(fabsf(label->y-(stack->h-stack->pad(3)-label->h-24))<0.01f);
    view.drawDesign(r.canvas,0,0,960,720);
    NX_EXPECT(fabsf(wideX-label->x-320)<0.01f);
}

NX_TEST(originalXboxVideoModesFollowCableRegionAndDashboard)
{
    using nx::gpu::xboxModeAllowed;
    nx::gpu::XboxVideoState s; // NTSC, composite cable
    NX_EXPECT(xboxModeAllowed(s,640,480,false)&&!xboxModeAllowed(s,640,480,true)&&!xboxModeAllowed(s,1280,720,true));
    s.hdPack=true;s.allow720p=true;
    NX_EXPECT(xboxModeAllowed(s,1280,720,true)&&!xboxModeAllowed(s,1920,1080,false)&&!xboxModeAllowed(s,720,480,true));
    s.pal=true; // PAL at 50 Hz: no HD, 576 only
    NX_EXPECT(!xboxModeAllowed(s,1280,720,true)&&!xboxModeAllowed(s,640,480,false)&&xboxModeAllowed(s,640,576,false));
    s.pal60=true;
    NX_EXPECT(xboxModeAllowed(s,640,480,false)&&!xboxModeAllowed(s,640,576,false)&&!xboxModeAllowed(s,800,600,false));
    NX_EXPECT(nx::gpu::xboxRenderSizeAllowed(1024,576)&&nx::gpu::xboxRenderSizeAllowed(1152,648)&&nx::gpu::xboxRenderSizeAllowed(0,0)&&!nx::gpu::xboxRenderSizeAllowed(0,576)&&!nx::gpu::xboxRenderSizeAllowed(2048,576));
    NX_EXPECT(nx::gpu::xboxSmoothingAllowed(480,3)&&nx::gpu::xboxSmoothingAllowed(720,1)&&!nx::gpu::xboxSmoothingAllowed(720,2)&&!nx::gpu::xboxSmoothingAllowed(480,4));
}

NX_TEST(widgetScreenRulesParseAndMatchScreens)
{
    nx::ScreenRules r;std::string error;
    NX_EXPECT(nx::parseScreenRules("sd: width=200 visible=false; >=720: width=360 style=caption; fill",r,error));
    NX_EXPECT(r.fill&&r.rules.size()==2&&r.rules[0].set.size()==2);
    NX_EXPECT(nx::screenCondition("sd",640,480)&&!nx::screenCondition("sd",1280,720)&&nx::screenCondition(">=720",1280,720));
    NX_EXPECT(nx::screenCondition("4:3",640,480)&&nx::screenCondition("wide",1024,576)&&nx::screenCondition("<=480",640,480));
    NX_EXPECT(!nx::parseScreenRules("tiny: width=1",r,error)&&!nx::parseScreenRules("sd: colour=red",r,error)&&!nx::parseScreenRules("sd width=1",r,error)&&!nx::parseScreenRules("sd: width=wide",r,error));
}

NX_TEST(widgetScreenRulesChangeRuntimeWidgetsAndUndoThemselves)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    const bool ok=doc.createVisualAsset("widget",id,error)&&doc.appendVisualWidget(id,"button","HUD",error)&&
        doc.setVisualWidgetProperty(id,"item-1","width","300",error)&&
        doc.setVisualWidgetProperty(id,"item-1","screenRules","sd: width=200 visible=false; >=720: width=360",error)&&
        doc.connectVisualWidget("Screen",id,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    NX_EXPECT(!doc.setVisualWidgetProperty(id,"item-1","screenRules","sd: nonsense=1",error));
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Rules\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    auto* widget=r.services.ui->find("item-1");
    NX_EXPECT(widget!=nullptr);if(!widget)return;
    r.services.ui->applyScreenRules(640,480);NX_EXPECT(widget->width==200&&!widget->visible);
    r.services.ui->applyScreenRules(1280,720);NX_EXPECT(widget->width==360&&widget->visible);
    r.services.ui->applyScreenRules(800,600);NX_EXPECT(widget->width==300&&widget->visible);
}

NX_TEST(nativeLinkedThemeStylesReachRuntimeWidgets)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string page,theme,error,source;
    const bool ok=doc.createVisualAsset("widget",page,error)&&doc.appendVisualWidget(page,"button","Play",error)&&
        doc.createVisualAsset("theme",theme,error)&&doc.setVisualThemeProperty(theme,"button","normal","back","#123456",error)&&
        doc.setVisualThemeProperty(theme,"button","focused","radius","7",error)&&
        doc.setVisualThemeProperty(theme,"button","hovered","back","#FF0000",error)&&
        doc.setVisualThemeProperty(theme,"button","normal","minWidth","160",error)&&
        doc.setVisualThemeProperty(theme,"button","normal","minHeight","60",error)&&
        doc.setVisualThemeProperty(theme,"button","normal","align","right",error)&&doc.setVisualTheme(page,theme,error)&&
        doc.connectVisualWidget("Screen",page,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Themed UI\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    const auto* widget=r.services.ui->find("item-1");
    NX_EXPECT(widget&&widget->style);
    if(widget&&widget->style)
    {
        NX_EXPECT(fabsf(widget->style->looks[0].back.r-18.f/255.f)<0.001f);
        NX_EXPECT(widget->style->looks[static_cast<size_t>(UiState::Focused)].radius==7);
        NX_EXPECT(widget->style->minWidth==160&&widget->style->minHeight==60);
        NX_EXPECT(widget->style->align==Align::Right);
        r.device->beginFrame({});r.canvas.begin();
        r.services.ui->drawDesign(r.canvas,0,0,1280,720,"item-1",static_cast<int>(UiState::Hovered));
        r.canvas.end();r.device->endFrame();
        NX_EXPECT(widget->look.back.r==1.f&&widget->look.back.g==0.f);
    }
}

NX_TEST(nativeStretchAnchorsFillResponsiveStack)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    const bool ok=doc.createVisualAsset("widget",id,error)&&doc.appendVisualWidget(id,"stack","",error)&&
        doc.setVisualWidgetProperty(id,"item-1","grow","1",error)&&doc.appendVisualWidget(id,"label","HUD",error,"item-1")&&
        doc.setVisualWidgetProperty(id,"item-2","anchor","stretch-both",error)&&doc.setVisualWidgetProperty(id,"item-2","offset","20,30",error)&&
        doc.connectVisualWidget("Screen",id,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Stretch HUD\"}";r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}r.step(3);if(!r.services.ui){NX_EXPECT(false);return;}
    auto& view=*r.services.ui;auto* stack=view.find("item-1");auto* label=view.find("item-2");NX_EXPECT(stack&&label);if(!stack||!label)return;
    view.drawDesign(r.canvas,0,0,1280,720);const float wide=label->w;
    NX_EXPECT(fabsf(label->w-(stack->w-stack->pad(0)-stack->pad(2)-40))<0.01f);
    NX_EXPECT(fabsf(label->h-(stack->h-stack->pad(1)-stack->pad(3)-60))<0.01f);
    view.drawDesign(r.canvas,0,0,960,720);NX_EXPECT(fabsf(wide-label->w-320)<0.01f);
}

NX_TEST(nativeLinkedWidgetComponentsLoadWithIndependentIDs)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string page,child,error,source;
    const bool ok=doc.createVisualAsset("widget",page,error)&&doc.createVisualAsset("widget",child,error)&&
        doc.appendVisualWidget(child,"button","Reusable",error)&&doc.appendVisualWidget(page,"component",child,error)&&
        doc.appendVisualWidget(page,"component",child,error)&&doc.connectVisualWidget("Screen",page,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Components\"}";r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}r.step(3);NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    auto* first=r.services.ui->find("item-1/item-1");auto* second=r.services.ui->find("item-2/item-1");
    NX_EXPECT(first&&second&&first!=second);
}

NX_TEST(nativeActorCameraTracksParentAndRespectsManualCamera)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    NX_EXPECT(doc.createVisualAsset("actor",id,error)&&doc.appendVisualActorComponent(id,0,"camera","0,2,-5",error));
    NX_EXPECT(doc.setVisualActorProperty(id,1,"camera","75",error)&&doc.visualActorSource(id,source,error));
    JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
    World world(r.assets,r.host,"blueprint",64,32);auto& space=world.space();space.init(&r.solids,&r.audio);
    const u32 root=space.makeActor(tree.root(),"showcase/main",{3,4,5});NX_EXPECT(root);if(!root)return;
    const u32 camera=world.findNamed("Camera1");NX_EXPECT(camera&&world.parentOf(camera)==root);
    NX_EXPECT(space.getAppearance(camera)==nullptr);
    space.update(1.f/60);auto eye=space.cameraPlace();
    NX_EXPECT(fabsf(eye.x-3)<0.001f&&fabsf(eye.y-6)<0.001f&&fabsf(eye.z)<0.001f);
    space.getSpatial(root)->place={8,4,5};space.update(1.f/60);eye=space.cameraPlace();
    NX_EXPECT(fabsf(eye.x-8)<0.001f);
    space.setCamera({0,5,8},{0,0,0},60);space.update(1.f/60);eye=space.cameraPlace();
    NX_EXPECT(eye.x==0&&eye.y==5&&eye.z==8);
}

NX_TEST(nativeWidgetTimelineInterpolatesOnRenderer)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    const bool ok=doc.createVisualAsset("widget",id,error)&&doc.appendVisualWidget(id,"label","Animated",error)&&
        doc.setWidgetKey(id,"item-1","x","0",0,error)&&doc.setWidgetKey(id,"item-1","x","100",1,error)&&
        doc.setWidgetKey(id,"item-1","opacity","0",0,error)&&doc.setWidgetKey(id,"item-1","opacity","1",1,error)&&
        doc.connectVisualWidget("Screen",id,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Timeline\"}";r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}r.step(3);if(!r.services.ui){NX_EXPECT(false);return;}
    const auto* widget=r.services.ui->find("item-1");NX_EXPECT(widget);if(!widget)return;
    r.device->beginFrame({});r.canvas.begin();r.services.ui->drawDesign(r.canvas,0,0,1280,720,nullptr,-1,0.5f);r.canvas.end();r.device->endFrame();
    NX_EXPECT(fabsf(widget->animationValues[0]-50)<0.001f&&fabsf(widget->animationValues[3]-0.5f)<0.001f);
}

NX_TEST(nativePlacementViewportProjectsRayToWorldPlane)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    NX_EXPECT(doc.createVisualAsset("actor",id,error)&&doc.visualActorSource(id,source,error));
    JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
    World world(r.assets,r.host,"blueprint",64,0);auto& space=world.space();space.init(&r.solids);
    NX_EXPECT(space.makeActor(tree.root(),"showcase/main",{3,2,5}));
    space.setCamera({15,18,22},{0,0,0},55);
    r.device->beginFrame({});r.canvas.begin();space.draw(r.canvas,100,80,800,500);r.canvas.end();r.device->endFrame();
    Vec2 point;NX_EXPECT(space.toScreen({3,2,5},point));
    const auto ray=space.rayThrough(point),eye=space.cameraPlace();const float t=(2-eye.y)/ray.y;
    NX_EXPECT(t>0&&fabsf(eye.x+ray.x*t-3)<0.01f&&fabsf(eye.z+ray.z*t-5)<0.01f);
    NX_EXPECT(doc.placeVisualActor("Screen",id,"3,2,5",error));
}

NX_TEST(nativeActorCameraSelectionIsInstanceScoped)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    NX_EXPECT(doc.createVisualAsset("actor",id,error)&&doc.appendVisualActorComponent(id,0,"camera","0,2,-5",error));
    NX_EXPECT(doc.appendVisualActorComponent(id,0,"camera","0,8,-10",error)&&doc.visualActorSource(id,source,error));
    JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
    World world(r.assets,r.host,"blueprint",64,32);auto& space=world.space();space.init(&r.solids,&r.audio);
    const u32 a=space.makeActor(tree.root(),"showcase/main",{3,4,5}),b=space.makeActor(tree.root(),"showcase/main",{13,4,5});
    NX_EXPECT(a&&b);if(!a||!b)return;
    NX_EXPECT(space.activateActorCamera(a,"Camera1"));
    NX_EXPECT(fabsf(space.cameraPlace().x-3)<0.001f);
    NX_EXPECT(space.activateActorCamera(b,"Camera1"));
    NX_EXPECT(fabsf(space.cameraPlace().x-13)<0.001f);
    NX_EXPECT(!space.activateActorCamera(a,"")&&!space.activateActorCamera(a,"Missing"));
    NX_EXPECT(fabsf(space.cameraPlace().x-13)<0.001f);
    NX_EXPECT(space.activateActorCamera(a,"Camera2")&&fabsf(space.cameraPlace().y-12)<0.001f);
    world.destroyEntity(a);
    NX_EXPECT(!space.activateActorCamera(a,"Camera2"));
}

NX_TEST(nativeActorComponentLookupIsScopedAndRejectsAmbiguity)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    NX_EXPECT(doc.createVisualAsset("actor",id,error)&&doc.appendVisualActorComponent(id,0,"box","0,1,0",error));
    NX_EXPECT(doc.appendVisualActorComponent(id,1,"sphere","0,2,0",error)&&doc.visualActorSource(id,source,error));
    JsonTree tree;NX_EXPECT(tree.parse(source.data(),source.size()));
    World world(r.assets,r.host,"blueprint",64,32);auto& space=world.space();space.init(&r.solids,&r.audio);
    const u32 first=space.makeActor(tree.root(),"showcase/main",{0,0,0}),second=space.makeActor(tree.root(),"showcase/main",{10,0,0});
    NX_EXPECT(first&&second);if(!first||!second)return;
    const auto a=world.findComponent(first,"Component2"),b=world.findComponent(second,"Component2");
    NX_EXPECT(a&&b&&a!=b&&world.parentOf(world.parentOf(a))==first&&world.parentOf(world.parentOf(b))==second);
    NX_EXPECT(!world.findComponent(first,"Root")&&!world.findComponent(first,"Missing"));
    const auto duplicate=space.makeActor(tree.root(),"showcase/main",{0,0,0});NX_EXPECT(duplicate);if(!duplicate)return;
    world.setParent(duplicate,first);
    NX_EXPECT(!world.findComponent(first,"Component2"));
    world.destroyEntity(duplicate);
    NX_EXPECT(world.findComponent(first,"Component2")==a);
}

NX_TEST(nativeFlowControlsExecuteWithPersistentCounters)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=true;const size_t g=1;
    auto add=[&](const char* kind){ok=ok&&doc.addNode(g,kind,0,0,error);};
    auto wire=[&](size_t from,const char* output,size_t to,const char* input){ok=ok&&doc.connect(g,from,output,to,input,error);};
    auto input=[&](size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(g,n,pin,value,error);};
    auto ref=[&](size_t n,const char* value){ok=ok&&doc.setReference(g,n,value,error);};
    add("flow:do-once");add("var:get:int");add("add:int");add("var:set:int");
    add("flow:do-n");add("var:get:int");add("add:int");add("var:set:int");
    add("equal:int");add("equal:int");add("and:bool");add("branch");
    add("api:Save:Save::set:string,string");add("api:Save:Save::set:string,string");
    ref(2,"onceCount");ref(4,"onceCount");ref(6,"nCount");ref(8,"nCount");
    wire(0,"then",1,"in");wire(1,"body",4,"in");wire(2,"value",3,"a");input(3,"b","1");wire(3,"result",4,"value");
    wire(1,"then",5,"in");input(5,"count","3");wire(5,"body",8,"in");wire(6,"value",7,"a");input(7,"b","1");wire(7,"result",8,"value");
    wire(5,"then",12,"in");wire(2,"value",9,"a");input(9,"b","1");wire(6,"value",10,"a");input(10,"b","3");
    wire(9,"result",11,"a");wire(10,"result",11,"b");wire(11,"result",12,"condition");
    wire(12,"true",13,"in");wire(12,"false",14,"in");input(13,"key","flow");input(13,"value","ok");input(14,"key","flow");input(14,"value","bad");
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Flow authoring: %s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["project/main/screen.json"]="{\"title\":\"Flow controls\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(10);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("flow","missing"),"ok")==0);
}

NX_TEST(nativeActorQueryBindingsReleaseBorrowedEntityHandles)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    World world(r.assets,r.host,"blueprint",64,32);
    world.space().init(&r.solids,&r.audio);r.services.world=&world;
    const char* source=R"AS(
        void queryActor() {
            Entity@ actor=Space::spawn(Vec3(0,0,0));
            actor.name="QueryActor";
            for(uint i=0;i<32;i++) {
                Space::validEntity(actor);
                Space::actorComponent(actor,"missing");
                Space::activateActorCamera(actor,"missing");
            }
        }
    )AS";
    if(!compile(r.host,source)){NX_EXPECT(false);r.services.world=nullptr;return;}
    NX_EXPECT(r.host.call(r.host.find("blueprint","void queryActor()")));
    const auto id=world.findNamed("QueryActor");NX_EXPECT(id!=0);
    if(id)
    {
        auto* handle=world.ref(id);NX_EXPECT(handle!=nullptr);
        if(handle){NX_EXPECT(handle->refs==1);handle->release();}
    }
    r.host.discard("blueprint");r.host.collectAll();r.services.world=nullptr;
}

NX_TEST(nativeInheritedActorsAndComponentValidityThroughCompiledGraphs)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string base,child,error,source,bytes;
    bool ok=doc.createVisualAsset("actor",base,error)&&
        doc.appendVisualActorComponent(base,0,"box","0,1,0",error)&&
        doc.setVisualActorProperty(base,1,"name","Socket",error)&&
        doc.createVisualActorChild(base,child,error)&&
        doc.appendVisualActorComponent(child,1,"sphere","0,2,0",error)&&
        doc.setVisualActorProperty(child,2,"name","Sensor",error)&&
        doc.setVisualActorProperty(child,1,"place","0,3,0",error)&&
        doc.setVisualActorProperty(base,1,"size","2,2,2",error)&&
        doc.appendVisualActorComponent(base,0,"box","0,0,1",error)&&
        doc.placeVisualActor("Screen",child,"0,0,0",error)&&
        doc.placeVisualActor("Screen",child,"10,0,0",error)&&
        doc.setInputValue(0,1,"instanceName","First",error)&&
        doc.setInputValue(0,2,"instanceName","Second",error);
    auto add=[&](const char* kind){const auto n=doc.graphs[0].nodes.size();ok=ok&&doc.addNode(0,kind,0,0,error);return n;};
    auto wire=[&](size_t from,const char* output,size_t to,const char* input){ok=ok&&doc.connect(0,from,output,to,input,error);};
    auto input=[&](size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(0,n,pin,value,error);};
    auto lookup=[&](size_t actor,const char* name){const auto n=add("actor:component");wire(actor,"result",n,"actor");input(n,"component",name);return n;};
    auto valid=[&](size_t n){const auto check=add("actor:valid");wire(n,"result",check,"entity");return check;};
    auto gate=[&](size_t previous,size_t condition){const auto n=add("flow:gate");wire(previous,"then",n,"in");wire(condition,"result",n,"open");return n;};
    auto save=[&](size_t from,const char* pin,const char* key,const char* value){const auto n=add("api:Save:Save::set:string,string");wire(from,pin,n,"in");input(n,"key",key);input(n,"value",value);return n;};
    const auto socket=lookup(1,"Socket"),other=lookup(2,"Socket"),missing=lookup(1,"Missing");
    const auto captured=add("capture:Entity@");wire(2,"then",captured,"in");wire(socket,"result",captured,"value");
    const auto initial=gate(captured,valid(captured));save(initial,"body","component_live","yes");
    const auto absent=gate(initial,valid(missing));save(absent,"body","unexpected_missing","yes");
    const auto destroy=add("api:Entity:destroy:Entity@");wire(absent,"then",destroy,"in");wire(captured,"result",destroy,"target");
    const auto stale=gate(destroy,valid(captured));save(stale,"body","unexpected_stale","yes");
    const auto surviving=gate(stale,valid(other));save(surviving,"body","other_live","yes");
    save(surviving,"then","continued","yes");
    if(!ok||!doc.serialize(bytes,error)){NX_ERROR("Actor authoring: %s",error.c_str());NX_EXPECT(false);return;}
    BlueprintDocument copy;
    if(!copy.load(bytes.data(),bytes.size(),error)||!compileBlueprint(copy,source,error)){NX_ERROR("Actor compilation: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Inherited actors and validity\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(5);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("component_live","missing"),"yes")==0);
    NX_EXPECT(strcmp(r.save.get("unexpected_missing","missing"),"missing")==0);
    NX_EXPECT(strcmp(r.save.get("unexpected_stale","missing"),"missing")==0);
    NX_EXPECT(strcmp(r.save.get("other_live","missing"),"yes")==0&&strcmp(r.save.get("continued","missing"),"yes")==0);
    if(!r.services.world){NX_EXPECT(false);return;}
    auto& world=*r.services.world;
    const auto first=world.findNamed("First"),second=world.findNamed("Second");
    NX_EXPECT(first&&second&&!world.findComponent(first,"Socket")&&!world.findComponent(first,"Sensor"));
    const auto survivingSocket=world.findComponent(second,"Socket"),sensor=world.findComponent(second,"Sensor");
    NX_EXPECT(survivingSocket&&sensor&&world.parentOf(sensor)==survivingSocket);
    const auto* spatial=world.space().getSpatial(survivingSocket);
    NX_EXPECT(spatial&&fabsf(spatial->place.y-3)<0.01f&&fabsf(spatial->size.x-2)<0.01f);
}

NX_TEST(nativeFlowResetAndGateIsolationAcrossBehaviourInstances)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    bool ok=doc.createVisualAsset("actor",id,error)&&doc.addBehaviour("FlowTest",error)&&
        doc.setVisualActorProperty(id,0,"behaviour","FlowTest",error)&&
        doc.placeVisualActor("Screen",id,"0,0,0",error)&&doc.placeVisualActor("Screen",id,"10,0,0",error)&&
        doc.setInputValue(0,1,"instanceName","FlowFirst",error)&&doc.setInputValue(0,2,"instanceName","FlowSecond",error);
    size_t g=doc.graphs.size();
    for(size_t i=0;i<doc.graphs.size();++i)if(doc.graphs[i].owner=="behaviour:FlowTest"&&doc.graphs[i].name=="update"){g=i;break;}
    if(!ok||g==doc.graphs.size()){NX_ERROR("Behaviour authoring: %s",error.c_str());NX_EXPECT(false);return;}
    auto add=[&](const char* kind){const auto n=doc.graphs[g].nodes.size();ok=ok&&doc.addNode(g,kind,0,0,error);return n;};
    auto wire=[&](size_t from,const char* output,size_t to,const char* input){ok=ok&&doc.connect(g,from,output,to,input,error);};
    auto input=[&](size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(g,n,pin,value,error);};
    auto get=[&](const char* name){const auto n=add("var:get:int");ok=ok&&doc.setReference(g,n,name,error);return n;};
    auto increment=[&](size_t from,const char* output,const char* name)
    {
        const auto current=get(name),sum=add("add:int"),set=add("var:set:int");
        ok=ok&&doc.setReference(g,set,name,error);wire(current,"value",sum,"a");input(sum,"b","1");
        wire(sum,"result",set,"value");wire(from,output,set,"in");return set;
    };
    auto equals=[&](const char* field,const char* value){const auto current=get(field),eq=add("equal:int");wire(current,"value",eq,"a");input(eq,"b",value);return eq;};
    auto both=[&](size_t a,size_t b){const auto n=add("and:bool");wire(a,"result",n,"a");wire(b,"result",n,"b");return n;};
    const auto tick=increment(0,"then","tick");
    const auto reset=equals("tick","5");
    const auto once=add("flow:do-once");wire(tick,"then",once,"in");wire(reset,"result",once,"reset");increment(once,"body","onceCount");
    const auto n=add("flow:do-n");wire(once,"then",n,"in");input(n,"count","3");wire(reset,"result",n,"reset");increment(n,"body","nCount");
    const auto gate=add("flow:gate");wire(n,"then",gate,"in");wire(equals("tick","4"),"result",gate,"open");increment(gate,"body","gateCount");
    const auto flip=add("flow:flip-flop");wire(gate,"then",flip,"in");wire(reset,"result",flip,"reset");
    increment(flip,"a","flipA");increment(flip,"b","flipB");
    const auto multi=add("flow:multi-gate");wire(flip,"then",multi,"in");wire(reset,"result",multi,"reset");
    increment(multi,"first","multiFirst");increment(multi,"fourth","multiFourth");
    const auto seq=add("sequence");wire(multi,"then",seq,"in");
    const auto controlled=add("flow:controlled-gate");wire(seq,"first",controlled,"open");wire(seq,"second",controlled,"in");increment(controlled,"body","controlledCount");
    const auto seq2=add("sequence");wire(seq,"then",seq2,"in");wire(seq2,"first",controlled,"close");wire(seq2,"second",controlled,"toggle");
    const auto sw=add("flow:switch-int");wire(seq2,"then",sw,"in");input(sw,"value","9");increment(sw,"default","switchCount");
    const auto sample=add("branch");wire(sw,"then",sample,"in");wire(equals("tick","15"),"result",sample,"condition");
    const auto branch=add("branch");wire(sample,"true",branch,"in");
    const auto checks=both(both(both(equals("onceCount","2"),equals("nCount","6")),equals("gateCount","1")),
        both(both(equals("multiFirst","2"),equals("multiFourth","2")),both(both(equals("flipA","8"),equals("flipB","7")),
        both(equals("controlledCount","15"),equals("switchCount","15")))));
    wire(checks,"result",branch,"condition");
    const auto self=add("event:entity"),name=add("api:Entity:get_name:Entity@");wire(self,"value",name,"target");
    const auto good=add("api:Save:Save::set:string,string"),bad=add("api:Save:Save::set:string,string");
    wire(name,"result",good,"key");wire(name,"result",bad,"key");
    wire(branch,"true",good,"in");wire(branch,"false",bad,"in");input(good,"value","ok");input(bad,"value","bad");
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Behaviour flow authoring: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Flow instance isolation\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(20);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("FlowFirst","missing"),"ok")==0&&strcmp(r.save.get("FlowSecond","missing"),"ok")==0);
}

NX_TEST(nativeContextualEventsAndClassParentEditing)
{
    BlueprintDocument doc;doc.create();std::string error;size_t at=0;
    NX_EXPECT(doc.addBehaviour("Parent",error)&&doc.addBehaviour("Child",error));
    const auto original=doc.graphs.size();
    NX_EXPECT(doc.openOwnerEvent("behaviour:Child","onHit",at,error)&&doc.graphs.size()==original);
    NX_EXPECT(doc.graphs[at].name=="onHit");
    NX_EXPECT(!doc.openOwnerEvent("behaviour:Child","onEnter",at,error));
    NX_EXPECT(doc.openOwnerEvent("Screen","onLevelTouch",at,error)&&doc.graphs.size()==original+1);
    const auto eventIndex=at;
    NX_EXPECT(doc.openOwnerEvent("Screen","onLevelTouch",at,error)&&at==eventIndex&&doc.graphs.size()==original+1);
    NX_EXPECT(doc.setBehaviourParent("behaviour:Child","Parent",error));
    NX_EXPECT(doc.parentBehaviour("behaviour:Child")=="behaviour:Parent");
    NX_EXPECT(!doc.setBehaviourParent("behaviour:Parent","Child",error));
    NX_EXPECT(doc.parentBehaviour("behaviour:Parent").empty());
    NX_EXPECT(doc.undo()&&doc.parentBehaviour("behaviour:Child").empty());
    NX_EXPECT(doc.redo()&&doc.parentBehaviour("behaviour:Child")=="behaviour:Parent");
}
NX_TEST(nativeCreateInheritedFunctionOverride)
{
    BlueprintDocument doc;doc.create();std::string error,base,child,owner,bytes,source;size_t index=0;
    bool ok=doc.createVisualAsset("actor",base,error)&&doc.createVisualActorChild(base,child,error)&&doc.ensureActorBehaviour(base,owner,error)&&
        doc.addFunction("Compute",error,owner);
    if(!ok){NX_EXPECT(false);return;}
    const auto fn=doc.graphs.size()-1;
    ok=doc.editFunctionSignature(fn,"int(amount:int)",error)&&doc.addNode(fn,"return:function",300,60,error)&&
        doc.connect(fn,0,"then",1,"in",error)&&doc.connect(fn,0,"arg_amount",1,"value",error);
    if(!ok){NX_EXPECT(false);return;}
    const auto before=doc.revision();
    const auto choices=doc.availableFunctionOverrides(doc.actorBehaviour(child),child);
    NX_EXPECT(choices.size()==1&&choices[0]==fn);
    NX_EXPECT(!doc.createFunctionOverride(owner,child,"Missing",index,error)&&doc.revision()==before);
    if(!doc.createFunctionOverride(doc.actorBehaviour(child),child,"Compute",index,error))
    {NX_ERROR("Function override: %s",error.c_str());NX_EXPECT(false);return;}
    const auto derived=doc.actorBehaviour(child);
    NX_EXPECT(derived!=owner&&doc.parentBehaviour(derived)==owner&&doc.graphs[index].owner==derived);
    NX_EXPECT(doc.graphs[index].nodes.size()==3&&doc.graphs[index].nodes[1].kind=="call:parent"&&doc.graphs[index].links.size()==4);
    NX_EXPECT(doc.functionSignature(index)==doc.functionSignature(fn));
    NX_EXPECT(doc.availableFunctionOverrides(derived,child).empty());
    NX_EXPECT(doc.serialize(bytes,error)&&compileBlueprint(doc,source,error));
    NX_EXPECT(doc.undo()&&doc.actorBehaviour(child)==owner&&doc.availableFunctionOverrides(owner,child).size()==1);
    NX_EXPECT(doc.redo()&&doc.actorBehaviour(child)==derived&&doc.availableFunctionOverrides(derived,child).empty());
}
NX_TEST(nativeActorClassOverridesAndConstructionExecuteBeforeStart)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string base,child,parent,derived,error,source,bytes;
    bool ok=doc.createVisualAsset("actor",base,error)&&doc.createVisualActorChild(base,child,error)&&
        doc.ensureActorBehaviour(child,derived,error)&&doc.ensureActorBehaviour(base,parent,error)&&
        doc.editVariableDeclaration(parent,"field health:int=100",error)&&doc.setActorFieldExposed(parent,"health",true,error)&&
        doc.editVariableDeclaration(derived,"field health:int=75",error)&&
        doc.addFunction("Construction",error,parent)&&doc.addFunction("Record",error,parent)&&doc.addFunction("Record",error,derived)&&doc.addFunction("Construction",error,derived);
    if(!ok){NX_ERROR("Actor inheritance: %s",error.c_str());NX_EXPECT(false);return;}
    auto graph=[&](const std::string& owner,const char* label)
    {for(size_t i=0;i<doc.graphs.size();++i)if(doc.graphs[i].owner==owner&&doc.graphs[i].name==label)return i;return doc.graphs.size();};
    const auto setup=graph(parent,"Construction");
    ok=ok&&doc.addNode(setup,"call:function",0,0,error,"Record")&&doc.connect(setup,0,"then",1,"in",error);
    const auto childSetup=graph(derived,"Construction");
    ok=ok&&doc.addNode(childSetup,"call:parent",0,0,error)&&doc.connect(childSetup,0,"then",1,"in",error);
    for(const auto& owner:std::vector<std::string>{parent,derived})
    {
        const auto g=graph(owner,"Record");
        ok=ok&&doc.addNode(g,"var:get:int",0,0,error)&&doc.setReference(g,1,"health",error)&&
            doc.addNode(g,"equal:int",0,0,error)&&doc.connect(g,1,"value",2,"a",error)&&doc.setInputValue(g,2,"b",owner==parent?"100":"42",error)&&
            doc.addNode(g,"branch",0,0,error)&&doc.connect(g,0,"then",3,"in",error)&&doc.connect(g,2,"result",3,"condition",error)&&
            doc.addNode(g,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(g,3,"true",4,"in",error)&&
            doc.setInputValue(g,4,"key",owner==parent?"base_construction":"child_construction",error)&&doc.setInputValue(g,4,"value","ok",error);
    }
    ok=ok&&doc.placeVisualActor("Screen",base,"0,0,0",error)&&doc.placeVisualActor("Screen",child,"10,0,0",error)&&
        doc.addNode(0,"literal:int",0,0,error)&&doc.setLiteral(0,3,"42",error)&&doc.connect(0,3,"value",2,"spawn_health",error)&&doc.serialize(bytes,error);
    BlueprintDocument copy;
    if(!ok||!copy.load(bytes.data(),bytes.size(),error)||!compileBlueprint(copy,source,error)){NX_ERROR("Actor class compile: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Actor class construction\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(5);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("base_construction","missing"),"ok")==0&&strcmp(r.save.get("child_construction","missing"),"ok")==0);
}

NX_TEST(nativeDeferredTimeExecutesOnRealScreenUpdates)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=true;
    auto add=[&](const char* kind){const auto n=doc.graphs[0].nodes.size();ok=ok&&doc.addNode(0,kind,0,0,error);return n;};
    auto wire=[&](size_t from,const char* output,size_t to,const char* input){ok=ok&&doc.connect(0,from,output,to,input,error);};
    auto input=[&](size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(0,n,pin,value,error);};
    auto save=[&](size_t from,const char* port,const char* key){const auto n=add("api:Save:Save::set:string,string");wire(from,port,n,"in");input(n,"key",key);input(n,"value","yes");};
    const auto seq=add("sequence");wire(0,"then",seq,"in");
    const auto delay=add("time:delay");wire(seq,"first",delay,"in");input(delay,"seconds","0.1");save(delay,"completed","delay_done");
    const auto cancelled=add("time:delay");wire(seq,"second",cancelled,"in");input(cancelled,"seconds","0.05");save(cancelled,"completed","cancelled");
    const auto tail=add("sequence");wire(seq,"then",tail,"in");wire(tail,"first",cancelled,"cancel");
    const auto timer=add("time:timer");wire(tail,"second",timer,"in");input(timer,"seconds","0.05");input(timer,"loop","false");save(timer,"completed","timer_done");save(timer,"then","timer_started");
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Deferred time: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Deferred time\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(1);NX_EXPECT(strcmp(r.save.get("timer_started","missing"),"yes")==0);
    NX_EXPECT(strcmp(r.save.get("delay_done","missing"),"missing")==0);
    r.step(12);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("delay_done","missing"),"yes")==0&&strcmp(r.save.get("timer_done","missing"),"yes")==0);
    NX_EXPECT(strcmp(r.save.get("cancelled","missing"),"missing")==0);
}

NX_TEST(nativeDeferredActorInheritanceAndCallableEvents)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string base,child,parent,derived,error,source;
    bool ok=doc.createVisualAsset("actor",base,error)&&doc.createVisualActorChild(base,child,error)&&
        doc.ensureActorBehaviour(child,derived,error)&&doc.ensureActorBehaviour(base,parent,error)&&
        doc.addFunction("Later",error,derived);
    if(!ok){NX_ERROR("Deferred actors: %s",error.c_str());NX_EXPECT(false);return;}
    auto graph=[&](const std::string& owner,const char* label)
    {for(size_t i=0;i<doc.graphs.size();++i)if(doc.graphs[i].owner==owner&&doc.graphs[i].name==label)return i;return doc.graphs.size();};
    auto delayed=[&](size_t g,const char* key)
    {
        ok=ok&&doc.addNode(g,"time:delay",0,0,error)&&doc.connect(g,0,"then",1,"in",error)&&
            doc.setInputValue(g,1,"seconds","0.05",error)&&
            doc.addNode(g,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(g,1,"completed",2,"in",error)&&
            doc.setInputValue(g,2,"key",key,error)&&doc.setInputValue(g,2,"value","yes",error);
    };
    delayed(graph(parent,"start"),"parent_delayed");
    delayed(graph(derived,"Later"),"child_delayed");
    const auto g=graph(derived,"update");
    ok=ok&&doc.addNode(g,"flow:do-once",0,0,error)&&doc.connect(g,0,"then",1,"in",error)&&
        doc.addNode(g,"call:function",0,0,error,"Later")&&doc.connect(g,1,"body",2,"in",error)&&
        doc.placeVisualActor("Screen",child,"0,0,0",error);
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Deferred actor compile: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Deferred actors\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(15);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("parent_delayed","missing"),"yes")==0&&strcmp(r.save.get("child_delayed","missing"),"yes")==0);
}

NX_TEST(nativeDispatcherBindingAndActorCastExecution)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    bool ok=doc.addFunction("OnScore",error)&&doc.createVisualAsset("actor",id,error)&&
        doc.addBehaviour("Target",error)&&doc.setVisualActorProperty(id,0,"behaviour","Target",error)&&
        doc.placeVisualActor("Screen",id,"0,0,0",error);
    const auto* fn=doc.function("Screen","OnScore");if(!ok||!fn){NX_EXPECT(false);return;}
    const auto g=static_cast<size_t>(fn-doc.graphs.data());
    ok=doc.editFunctionSignature(g,"void(amount:string)",error)&&
        doc.addNode(g,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(g,0,"then",1,"in",error)&&
        doc.connect(g,0,"arg_amount",1,"value",error)&&doc.setInputValue(g,1,"key","dispatcher",error);
    auto add=[&](const char* kind,const char* ref=""){const auto n=doc.graphs[0].nodes.size();ok=ok&&doc.addNode(0,kind,0,0,error,ref);return n;};
    auto wire=[&](size_t from,const char* output,size_t to,const char* input){ok=ok&&doc.connect(0,from,output,to,input,error);};
    auto input=[&](size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(0,n,pin,value,error);};
    const auto event=add("call:event","OnScore");wire(1,"then",event,"in");input(event,"arg_amount","direct");
    const auto bind=add("dispatch:bind","OnScore");wire(event,"then",bind,"in");
    const auto send=add("dispatch:broadcast","OnScore");wire(bind,"then",send,"in");input(send,"arg_amount","bound");
    const auto unbind=add("dispatch:unbind","OnScore");wire(send,"then",unbind,"in");
    const auto ignored=add("dispatch:broadcast","OnScore");wire(unbind,"then",ignored,"in");input(ignored,"arg_amount","incorrect");
    const auto cast=add("actor:cast-class","Target");wire(ignored,"then",cast,"in");wire(1,"result",cast,"actor");
    const auto save=add("api:Save:Save::set:string,string");wire(cast,"success",save,"in");input(save,"key","cast");input(save,"value","yes");
    const auto missing=add("null:entity"),bad=add("actor:cast-class","Target");wire(cast,"then",bad,"in");wire(missing,"value",bad,"actor");
    const auto fail=add("api:Save:Save::set:string,string");wire(bad,"failure",fail,"in");input(fail,"key","null_cast");input(fail,"value","yes");
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Native dispatch and cast: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Dispatch and cast\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("dispatcher","missing"),"bound")==0);
    NX_EXPECT(strcmp(r.save.get("cast","missing"),"yes")==0&&strcmp(r.save.get("null_cast","missing"),"yes")==0);
}

NX_TEST(nativeTypedMapAndSetExecution)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.editVariableDeclaration("Screen","field scores:BP_MapInt",error)&&doc.editVariableDeclaration("Screen","field names:BP_SetString",error);
    auto add=[&](const char* kind){const auto n=doc.graphs[0].nodes.size();ok=ok&&doc.addNode(0,kind,0,0,error);return n;};
    auto wire=[&](size_t from,const char* output,size_t to,const char* input){ok=ok&&doc.connect(0,from,output,to,input,error);};
    auto input=[&](size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(0,n,pin,value,error);};
    const auto map=add("var:get:BP_MapInt"),set=add("var:get:BP_SetString");
    ok=ok&&doc.setReference(0,map,"scores",error)&&doc.setReference(0,set,"names",error);
    const auto put=add("collection:BP_MapInt:set");wire(0,"then",put,"in");wire(map,"value",put,"target");input(put,"key","player");input(put,"value","7");
    const auto replace=add("collection:BP_MapInt:set");wire(put,"then",replace,"in");wire(map,"value",replace,"target");input(replace,"key","player");input(replace,"value","42");
    const auto insert=add("collection:BP_SetString:add");wire(replace,"then",insert,"in");wire(set,"value",insert,"target");input(insert,"key","Alice");
    const auto duplicate=add("collection:BP_SetString:add");wire(insert,"then",duplicate,"in");wire(set,"value",duplicate,"target");input(duplicate,"key","Alice");
    const auto get=add("collection:BP_MapInt:get");wire(map,"value",get,"target");input(get,"key","player");input(get,"value","0");
    const auto eq=add("equal:int");wire(get,"result",eq,"a");input(eq,"b","42");
    const auto length=add("collection:BP_SetString:length");wire(set,"value",length,"target");
    const auto count=add("equal:uint");wire(length,"result",count,"a");input(count,"b","1");
    const auto both=add("and:bool");wire(eq,"result",both,"a");wire(count,"result",both,"b");
    const auto branch=add("branch");wire(duplicate,"then",branch,"in");wire(both,"result",branch,"condition");
    const auto save=add("api:Save:Save::set:string,string");wire(branch,"true",save,"in");input(save,"key","collections");input(save,"value","yes");
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Typed collections: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Collections\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("collections","missing"),"yes")==0);
}

NX_TEST(nativeSharedLibraryCalledFromBehaviour)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source,id;
    bool ok=doc.addFunction("Twice",error)&&doc.createVisualAsset("actor",id,error)&&doc.addBehaviour("Consumer",error)&&doc.setVisualActorProperty(id,0,"behaviour","Consumer",error)&&doc.placeVisualActor("Screen",id,"0,0,0",error);
    const auto* fn=doc.function("Screen","Twice");if(!ok||!fn){NX_EXPECT(false);return;}
    const auto g=static_cast<size_t>(fn-doc.graphs.data());
    ok=doc.editFunctionSignature(g,"int(amount:int)",error)&&doc.addNode(g,"add:int",0,0,error)&&doc.connect(g,0,"arg_amount",1,"a",error)&&doc.connect(g,0,"arg_amount",1,"b",error)&&
        doc.addNode(g,"return:function",0,0,error)&&doc.connect(g,0,"then",2,"in",error)&&doc.connect(g,1,"result",2,"value",error)&&doc.setSharedLibrary(g,true,error);
    size_t actor=0;for(size_t i=0;i<doc.graphs.size();++i)if(doc.graphs[i].owner=="behaviour:Consumer"&&doc.graphs[i].name=="start")actor=i;
    ok=ok&&doc.addNode(actor,"call:library",0,0,error,"Twice")&&doc.connect(actor,0,"then",1,"in",error)&&doc.setInputValue(actor,1,"arg_amount","21",error)&&
        doc.addNode(actor,"equal:int",0,0,error)&&doc.connect(actor,1,"result",2,"a",error)&&doc.setInputValue(actor,2,"b","42",error)&&
        doc.addNode(actor,"branch",0,0,error)&&doc.connect(actor,1,"then",3,"in",error)&&doc.connect(actor,2,"result",3,"condition",error)&&
        doc.addNode(actor,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(actor,3,"true",4,"in",error)&&doc.setInputValue(actor,4,"key","library",error)&&doc.setInputValue(actor,4,"value","yes",error);
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Shared library: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Shared library\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(5);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("library","missing"),"yes")==0);
}

NX_TEST(nativeCustomEnumAndStructRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addFunction("State",error);const auto en=doc.graphs.size()-1;
    ok=ok&&doc.editFunctionSignature(en,"enum(Idle, Running)",error)&&doc.addFunction("Stats",error);
    const auto st=doc.graphs.size()-1;ok=ok&&doc.editFunctionSignature(st,"struct(health:int, name:string)",error);
    auto add=[&](const char* kind,const char* ref=""){const auto n=doc.graphs[0].nodes.size();ok=ok&&doc.addNode(0,kind,0,0,error,ref);return n;};
    auto wire=[&](size_t from,const char* output,size_t to,const char* input){ok=ok&&doc.connect(0,from,output,to,input,error);};
    auto input=[&](size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(0,n,pin,value,error);};
    const auto a=add("data:enum-value","State"),b=add("data:enum-value","State");input(a,"member","Running");input(b,"member","Running");
    const auto eq=add("data:enum-equal","State");wire(a,"result",eq,"a");wire(b,"result",eq,"b");
    const auto make=add("data:make-struct","Stats");input(make,"health","42");input(make,"name","hero");
    const auto split=add("data:break-struct","Stats");wire(make,"result",split,"value");
    const auto check=add("equal:int");wire(split,"health",check,"a");input(check,"b","42");
    const auto both=add("and:bool");wire(eq,"result",both,"a");wire(check,"result",both,"b");
    const auto branch=add("branch");wire(0,"then",branch,"in");wire(both,"result",branch,"condition");
    const auto save=add("api:Save:Save::set:string,string");wire(branch,"true",save,"in");input(save,"key","custom_types");wire(split,"name",save,"value");
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Custom types: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Custom types\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("custom_types","missing"),"hero")==0);
}

NX_TEST(nativeCoroutineAndMultilistenerRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addFunction("Later",error);const auto co=doc.graphs.size()-1;
    ok=ok&&doc.editFunctionSignature(co,"coroutine()",error)&&doc.addNode(co,"async:wait",0,0,error)&&doc.connect(co,0,"then",1,"in",error)&&doc.setInputValue(co,1,"seconds","0.1",error)&&
        doc.addNode(co,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(co,1,"then",2,"in",error)&&doc.setInputValue(co,2,"key","coroutine",error)&&doc.setInputValue(co,2,"value","yes",error);
    for(const char* label:{"Signal","Receiver"})
    {
        ok=ok&&doc.addFunction(label,error);const auto g=doc.graphs.size()-1;
        ok=ok&&doc.editFunctionSignature(g,"event(message:string)",error)&&doc.addNode(g,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(g,0,"then",1,"in",error)&&doc.connect(g,0,"arg_message",1,"value",error)&&doc.setInputValue(g,1,"key",label,error);
    }
    auto add=[&](const char* kind,const char* ref){const auto n=doc.graphs[0].nodes.size();ok=ok&&doc.addNode(0,kind,0,0,error,ref);return n;};
    auto wire=[&](size_t from,size_t to){ok=ok&&doc.connect(0,from,"then",to,"in",error);};
    const auto launch=add("async:start","Later");wire(0,launch);
    const auto bind=add("dispatch:bind","Signal");wire(launch,bind);
    const auto listener=add("dispatch:bind-listener","Signal");wire(bind,listener);ok=ok&&doc.setInputValue(0,listener,"handler","Receiver",error);
    const auto broadcast=add("dispatch:broadcast","Signal");wire(listener,broadcast);ok=ok&&doc.setInputValue(0,broadcast,"arg_message","first",error);
    const auto unbind=add("dispatch:unbind-listener","Signal");wire(broadcast,unbind);ok=ok&&doc.setInputValue(0,unbind,"handler","Receiver",error);
    const auto again=add("dispatch:broadcast","Signal");wire(unbind,again);ok=ok&&doc.setInputValue(0,again,"arg_message","second",error);
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Coroutine/dispatcher: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Coroutine and listeners\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(1);NX_EXPECT(strcmp(r.save.get("coroutine","missing"),"missing")==0);
    r.step(20);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("coroutine","missing"),"yes")==0&&strcmp(r.save.get("Signal","missing"),"second")==0&&strcmp(r.save.get("Receiver","missing"),"first")==0);
}

NX_TEST(nativeTypedActorHandleRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    bool ok=doc.createVisualAsset("actor",id,error)&&doc.addBehaviour("Target",error)&&doc.setVisualActorProperty(id,0,"behaviour","Target",error)&&doc.placeVisualActor("Screen",id,"0,0,0",error);
    ok=ok&&doc.editVariableDeclaration("Screen","field target:BP_Behaviour_Target@",error);
    ok=ok&&doc.addNode(0,"actor:cast-class",0,0,error,"Target")&&doc.connect(0,1,"then",2,"in",error)&&doc.connect(0,1,"result",2,"actor",error);
    ok=ok&&doc.addVariableNode(0,"target",false,true,0,0,error)&&doc.connect(0,2,"success",3,"in",error)&&doc.connect(0,2,"typed",3,"value",error);
    ok=ok&&doc.addVariableNode(0,"target",false,false,0,0,error)&&doc.addNode(0,"actor:class-entity",0,0,error,"Target")&&doc.connect(0,4,"value",5,"target",error);
    ok=ok&&doc.addNode(0,"actor:valid",0,0,error)&&doc.connect(0,5,"result",6,"entity",error);
    ok=ok&&doc.addNode(0,"branch",0,0,error)&&doc.connect(0,2,"then",7,"in",error)&&doc.connect(0,6,"result",7,"condition",error);
    ok=ok&&doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,7,"true",8,"in",error)&&doc.setInputValue(0,8,"key","typed_actor",error)&&doc.setInputValue(0,8,"value","yes",error);
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Typed actor: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Typed actor\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("typed_actor","missing"),"yes")==0);
}

NX_TEST(nativeEnumSwitchAndNestedValueRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addFunction("State",error);const auto en=doc.graphs.size()-1;
    ok=ok&&doc.editFunctionSignature(en,"enum(Idle, Running)",error)&&doc.addFunction("Stats",error);const auto st=doc.graphs.size()-1;
    ok=ok&&doc.editFunctionSignature(st,"struct(state:BP_Data_State, health:int)",error)&&doc.editVariableDeclaration("Screen","field stats:BP_Data_Stats",error);
    ok=ok&&doc.addNode(0,"data:enum-value",0,0,error,"State")&&doc.setInputValue(0,1,"member","Running",error)&&
        doc.addNode(0,"data:make-struct",0,0,error,"Stats")&&doc.connect(0,1,"result",2,"state",error)&&doc.setInputValue(0,2,"health","42",error)&&
        doc.addVariableNode(0,"stats",false,true,0,0,error)&&doc.connect(0,0,"then",3,"in",error)&&doc.connect(0,2,"result",3,"value",error)&&
        doc.addVariableNode(0,"stats",false,false,0,0,error)&&doc.addNode(0,"data:break-struct",0,0,error,"Stats")&&doc.connect(0,4,"value",5,"value",error)&&
        doc.addNode(0,"data:enum-switch",0,0,error,"State")&&doc.connect(0,3,"then",6,"in",error)&&doc.connect(0,5,"state",6,"value",error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,6,"case_Running",7,"in",error)&&doc.setInputValue(0,7,"key","nested_enum",error)&&doc.setInputValue(0,7,"value","yes",error);
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Enum switch: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Enum switch\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("nested_enum","missing"),"yes")==0);
}

NX_TEST(nativeWorkerGraphRunsScriptAndPollsChannel)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source,bytes;
    bool ok=doc.editVariableDeclaration("Screen","field worker:Thread@",error)&&
        doc.editVariableDeclaration("Screen","field channel:Channel@",error);
    auto add=[&](size_t g,const char* kind){const auto n=doc.graphs[g].nodes.size();ok=ok&&doc.addNode(g,kind,0,0,error);return n;};
    auto variable=[&](size_t g,const char* name,bool setter){const auto n=doc.graphs[g].nodes.size();ok=ok&&doc.addVariableNode(g,name,false,setter,0,0,error);return n;};
    auto wire=[&](size_t g,size_t from,const char* output,size_t to,const char* input){ok=ok&&doc.connect(g,from,output,to,input,error);};
    auto input=[&](size_t g,size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(g,n,pin,value,error);};

    const auto channel=add(0,"api:Channel:Channel:string"),storeChannel=variable(0,"channel",true);
    input(0,channel,"name","bp_worker_result_test");wire(0,0,"then",channel,"in");
    wire(0,channel,"then",storeChannel,"in");wire(0,channel,"result",storeChannel,"value");
    const auto worker=add(0,"api:Thread:Thread:string"),storeWorker=variable(0,"worker",true);
    input(0,worker,"script","asset:worker.as");wire(0,storeChannel,"then",worker,"in");
    wire(0,worker,"then",storeWorker,"in");wire(0,worker,"result",storeWorker,"value");
    const auto getWorker=variable(0,"worker",false),start=add(0,"api:Thread:start:Thread@");
    wire(0,storeWorker,"then",start,"in");wire(0,getWorker,"value",start,"target");

    const auto getChannel=variable(1,"channel",false),pop=add(1,"api:Channel:pop:Channel@:string out");
    wire(1,0,"then",pop,"in");wire(1,getChannel,"value",pop,"target");
    const auto branch=add(1,"branch"),save=add(1,"api:Save:Save::set:string,string");
    wire(1,pop,"then",branch,"in");wire(1,pop,"result",branch,"condition");
    wire(1,branch,"true",save,"in");wire(1,pop,"value",save,"value");input(1,save,"key","bp_worker_result");
    BlueprintDocument copy;
    if(!ok||!doc.serialize(bytes,error)||!copy.load(bytes.data(),bytes.size(),error)||!compileBlueprint(copy,source,error))
    {NX_ERROR("Worker graph: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Worker graph\"}";
    r.platform.files["project/main/main.as"]=source;
    r.platform.files["project/main/asset/worker.as"]=R"(
        void main() {
            Channel@ result = Channel("bp_worker_result_test");
            int n = 7;
            result.push("" + (n * n));
        }
    )";
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    for(int i=0;i<3000&&!r.screens.failed()&&strcmp(r.save.get("bp_worker_result",""),"49")!=0;++i)
    {r.step();std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("bp_worker_result",""),"49")==0);
}

NX_TEST(nativeAudioSynthesisAndManipulationThroughExportedGraph)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.editVariableDeclaration("Screen","field voice:Voice",error)&&
        doc.editVariableDeclaration("Screen","field stream:AudioStream@",error)&&
        doc.editVariableDeclaration("Screen","field scratch:array<float>",error);
    auto add=[&](size_t g,const char* kind){const auto n=doc.graphs[g].nodes.size();ok=ok&&doc.addNode(g,kind,0,0,error);return n;};
    auto variable=[&](size_t g,const char* name,bool setter){const auto n=doc.graphs[g].nodes.size();ok=ok&&doc.addVariableNode(g,name,false,setter,0,0,error);return n;};
    auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){ok=ok&&doc.connectCompatible(g,a,out,b,in,error);};
    auto input=[&](size_t g,size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(g,n,pin,value,error);};
    const auto samples=add(0,"api:Samples:Samples:uint,uint,uint");
    input(0,samples,"frames","64");input(0,samples,"rate","8000");input(0,samples,"channels","2");wire(0,0,"then",samples,"in");
    const auto render=add(0,"audio:render-tone");wire(0,samples,"then",render,"in");wire(0,samples,"result",render,"samples");
    input(0,render,"frames","64");input(0,render,"shape","1");input(0,render,"frequency","1000");input(0,render,"endFrequency","1000");input(0,render,"gain","0.5");input(0,render,"attack","0");input(0,render,"release","0");
    const auto gain=add(0,"audio:gain");wire(0,render,"then",gain,"in");wire(0,samples,"result",gain,"samples");input(0,gain,"frames","64");input(0,gain,"gain","0.5");
    const auto reverse=add(0,"audio:reverse");wire(0,gain,"then",reverse,"in");wire(0,samples,"result",reverse,"samples");input(0,reverse,"frames","64");
    const auto normalize=add(0,"audio:normalize");wire(0,reverse,"then",normalize,"in");wire(0,samples,"result",normalize,"samples");input(0,normalize,"frames","64");input(0,normalize,"peak","0.75");
    const auto get=add(0,"api:Samples:get:Samples@,uint,uint");wire(0,normalize,"then",get,"in");wire(0,samples,"result",get,"target");input(0,get,"frame","0");input(0,get,"channel","1");
    const auto check=add(0,"less:float");wire(0,get,"result",check,"a");input(0,check,"b","-0.7");
    const auto branch=add(0,"branch");wire(0,get,"then",branch,"in");wire(0,check,"result",branch,"condition");
    const auto save=add(0,"api:Save:Save::set:string,string");wire(0,branch,"true",save,"in");input(0,save,"key","bp_audio_samples");input(0,save,"value","yes");
    const auto stream=add(0,"api:AudioStream:AudioStream:uint,uint,float");wire(0,branch,"then",stream,"in");input(0,stream,"rate","8000");input(0,stream,"channels","1");input(0,stream,"seconds","0.02");
    const auto store=variable(0,"stream",true);wire(0,stream,"then",store,"in");wire(0,stream,"result",store,"value");
    const auto scratch=variable(0,"scratch",false),fill=add(0,"audio:stream-tone");wire(0,store,"then",fill,"in");wire(0,stream,"result",fill,"stream");wire(0,scratch,"value",fill,"scratch");input(0,fill,"frames","512");input(0,fill,"frequency","1000");
    const auto eq=add(0,"equal:uint");wire(0,fill,"result",eq,"a");input(0,eq,"b","160");
    const auto ready=add(0,"branch");wire(0,fill,"then",ready,"in");wire(0,eq,"result",ready,"condition");
    const auto queued=add(0,"api:Save:Save::set:string,string");wire(0,ready,"true",queued,"in");input(0,queued,"key","bp_audio_stream");input(0,queued,"value","yes");
    const auto play=add(0,"api:AudioStream:play:AudioStream@,float,float");wire(0,ready,"then",play,"in");wire(0,stream,"result",play,"target");
    const auto keep=variable(0,"voice",true);wire(0,play,"then",keep,"in");wire(0,play,"result",keep,"value");
    const auto bus=add(0,"api:Audio:Audio::distortion:Bus,float,float");wire(0,keep,"then",bus,"in");input(0,bus,"bus","BusEffects");input(0,bus,"amount","0.1");
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Audio graph: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Audio graph\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("bp_audio_samples",""),"yes")==0);
    NX_EXPECT(strcmp(r.save.get("bp_audio_stream",""),"yes")==0);
    NX_EXPECT(r.audio.voicesInUse()==1);
}

NX_TEST(nativeUpstreamCurvesBatchesAndArchivesThroughGraphs)
{
    Rig r; NX_EXPECT(r.ok); if(!r.ok)return;
    BlueprintDocument doc; doc.create(); std::string error,source,bytes;
    bool ok=doc.editVariableDeclaration("Screen","field curve:Curve@",error)&&
        doc.editVariableDeclaration("Screen","field batch:Batch@",error)&&
        doc.editVariableDeclaration("Screen","field archive:Zip@",error)&&
        doc.editVariableDeclaration("Screen","field packed:Packed@",error);
    auto add=[&](size_t g,const char* kind){const auto n=doc.graphs[g].nodes.size();ok=ok&&doc.addNode(g,kind,0,0,error);return n;};
    auto var=[&](size_t g,const char* name,bool setter){const auto n=doc.graphs[g].nodes.size();ok=ok&&doc.addVariableNode(g,name,false,setter,0,0,error);return n;};
    auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){ok=ok&&doc.connectCompatible(g,a,out,b,in,error);};
    auto input=[&](size_t g,size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(g,n,pin,value,error);};
    const auto curve=add(0,"api:Curve:Curve:"),keepCurve=var(0,"curve",true);
    wire(0,0,"then",curve,"in");wire(0,curve,"then",keepCurve,"in");wire(0,curve,"result",keepCurve,"value");
    size_t tail=keepCurve;
    for(const char* point:{"0,0","100,0","100,100"})
    {
        const auto n=add(0,"api:Curve:add:Curve@,Vec2");
        wire(0,tail,"then",n,"in");wire(0,curve,"result",n,"target");input(0,n,"point",point);tail=n;
    }
    const auto at=add(0,"api:Curve:at:Curve@,float");wire(0,tail,"then",at,"in");wire(0,curve,"result",at,"target");input(0,at,"t","0.5");
    const auto length=add(0,"api:Vec2:length:Vec2");wire(0,at,"result",length,"target");
    const auto gt=add(0,"greater:float");wire(0,length,"result",gt,"a");input(0,gt,"b","70");
    const auto branch=add(0,"branch");wire(0,at,"then",branch,"in");wire(0,gt,"result",branch,"condition");
    const auto saveCurve=add(0,"api:Save:Save::set:string,string");wire(0,branch,"true",saveCurve,"in");input(0,saveCurve,"key","bp_curve");input(0,saveCurve,"value","yes");
    const auto batch=add(0,"api:Batch:Batch:"),keepBatch=var(0,"batch",true);
    wire(0,branch,"then",batch,"in");wire(0,batch,"then",keepBatch,"in");wire(0,batch,"result",keepBatch,"value");
    const auto sprite=add(0,"api:Batch:add:Batch@,float,float,float,float,Color,float");
    wire(0,keepBatch,"then",sprite,"in");wire(0,batch,"result",sprite,"target");input(0,sprite,"x","100");input(0,sprite,"y","100");input(0,sprite,"w","32");input(0,sprite,"h","32");
    const auto packed=add(0,"api:Packed:Packed:"),keepPacked=var(0,"packed",true);
    wire(0,sprite,"then",packed,"in");wire(0,packed,"then",keepPacked,"in");wire(0,packed,"result",keepPacked,"value");
    const auto write=add(0,"api:Packed:writeText:Packed@,string");wire(0,keepPacked,"then",write,"in");wire(0,packed,"result",write,"target");input(0,write,"text","Redux");
    const auto packedBytes=add(0,"api:Packed:get_bytes:Packed@");wire(0,packed,"result",packedBytes,"target");
    const auto zip=add(0,"api:Zip:Zip:"),keepZip=var(0,"archive",true);
    wire(0,write,"then",zip,"in");wire(0,zip,"then",keepZip,"in");wire(0,zip,"result",keepZip,"value");
    const auto put=add(0,"api:Zip:add:Zip@,string,string,int");wire(0,keepZip,"then",put,"in");wire(0,zip,"result",put,"target");wire(0,packedBytes,"result",put,"bytes");input(0,put,"name","packed.bin");
    const auto archiveBytes=add(0,"api:Zip:get_bytes:Zip@");wire(0,zip,"result",archiveBytes,"target");
    const auto reopen=add(0,"api:Zip:Zip:string");wire(0,put,"then",reopen,"in");wire(0,archiveBytes,"result",reopen,"file");
    const auto read=add(0,"api:Zip:read:Zip@,string");wire(0,reopen,"then",read,"in");wire(0,reopen,"result",read,"target");input(0,read,"name","packed.bin");
    const auto unpack=add(0,"api:Packed:Packed:string");wire(0,read,"then",unpack,"in");wire(0,read,"result",unpack,"bytes");
    const auto readText=add(0,"api:Packed:readText:Packed@");wire(0,unpack,"then",readText,"in");wire(0,unpack,"result",readText,"target");
    const auto save=add(0,"api:Save:Save::set:string,string");wire(0,readText,"then",save,"in");wire(0,readText,"result",save,"value");input(0,save,"key","bp_archive");
    const auto canvas=add(2,"event:canvas"),getBatch=var(2,"batch",false);
    const auto draw=add(2,"api:Canvas:batch:Canvas@,Batch@,float,float,Color");wire(2,0,"then",draw,"in");wire(2,canvas,"value",draw,"target");wire(2,getBatch,"value",draw,"batch");
    BlueprintDocument reopened;
    if(!ok||!doc.serialize(bytes,error)||!reopened.load(bytes.data(),bytes.size(),error)||!compileBlueprint(reopened,source,error))
    {NX_ERROR("Upstream graph: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Curves and archives\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("bp_curve",""),"yes")==0);
    NX_EXPECT(strcmp(r.save.get("bp_archive",""),"Redux")==0);
}

NX_TEST(nativePackedWideIntegerRoundTrip)
{
    Rig r; NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=true;
    auto add=[&](const char* kind){auto n=doc.graphs[0].nodes.size();ok=ok&&doc.addNode(0,kind,0,0,error);return n;};
    auto wire=[&](size_t a,const char* out,size_t b,const char* in){ok=ok&&doc.connect(0,a,out,b,in,error);};
    auto input=[&](size_t n,const char* pin,const char* value){ok=ok&&doc.setInputValue(0,n,pin,value,error);};
    const auto packed=add("api:Packed:Packed:");
    wire(0,"then",packed,"in");
    size_t tail=packed;
    const char* values[]={"-9223372036854775808","9007199254740993","9223372036854775807"};
    for(const char* v:values)
    {
        const auto write=add("api:Packed:writeI64:Packed@,int64");wire(tail,"then",write,"in");wire(packed,"result",write,"target");input(write,"value",v);tail=write;
    }
    const auto bytes=add("api:Packed:get_bytes:Packed@");wire(packed,"result",bytes,"target");
    const auto reopen=add("api:Packed:Packed:string");wire(tail,"then",reopen,"in");wire(bytes,"result",reopen,"bytes");tail=reopen;
    for(int i=0;i<3;++i)
    {
        const auto read=add("api:Packed:readI64:Packed@");wire(tail,"then",read,"in");wire(reopen,"result",read,"target");
        const auto equal=add("equal:int64");wire(read,"result",equal,"a");input(equal,"b",values[i]);
        const auto branch=add("branch");wire(read,"then",branch,"in");wire(equal,"result",branch,"condition");
        const auto save=add("api:Save:Save::set:string,string");wire(branch,"true",save,"in");
        input(save,"key",i==0?"wide_min":i==1?"wide_exact":"wide_max");input(save,"value","yes");tail=branch;
    }
    if(!ok||!compileBlueprint(doc,source,error)){NX_ERROR("Wide integer graph: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Wide integer pack\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());
    NX_EXPECT(strcmp(r.save.get("wide_min",""),"yes")==0);
    NX_EXPECT(strcmp(r.save.get("wide_exact",""),"yes")==0);
    NX_EXPECT(strcmp(r.save.get("wide_max",""),"yes")==0);
}

NX_TEST(nativeCubicCurveAuthoringRunsNativeCurve)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addNode(0,"curve:cubic",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.setCubicPoints(0,1,{"0,0","0,100","100,100","100,0"},error)&&
        doc.addNode(0,"api:Curve:at:Curve@,float",0,0,error)&&doc.connect(0,1,"then",2,"in",error)&&
        doc.connect(0,1,"result",2,"target",error)&&doc.setInputValue(0,2,"t","0.5",error)&&
        doc.addNode(0,"vec2:y",0,0,error)&&doc.connect(0,2,"result",3,"target",error)&&
        doc.addNode(0,"equal:float",0,0,error)&&doc.connect(0,3,"result",4,"a",error)&&doc.setInputValue(0,4,"b","75",error)&&
        doc.addNode(0,"branch",0,0,error)&&doc.connect(0,2,"then",5,"in",error)&&doc.connect(0,4,"result",5,"condition",error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.connect(0,5,"true",6,"in",error)&&
        doc.setInputValue(0,6,"key","curve_midpoint",error)&&doc.setInputValue(0,6,"value","yes",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("Cubic curve graph: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["project/main/screen.json"]="{\"title\":\"Cubic curve\"}";
    r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("curve_midpoint",""),"yes")==0);
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeSharedMediaImportAndPackage)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintDocument doc;doc.create();std::string error;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    std::vector<std::string> files;
    NX_EXPECT(blueprintListSharedAssets(r.platform,doc.assetRoot,files,error)&&files.empty());
    r.platform.files["own/avatar.png"]="picture payload";
    NX_EXPECT(blueprintImportAsset(r.platform,doc.assetRoot,"Screen","avatar.png",error,true));
    NX_EXPECT(blueprintListSharedAssets(r.platform,doc.assetRoot,files,error)&&files.size()==1&&files[0]=="picture/avatar.png");
    const auto global="own/"+doc.assetRoot+"/_global/picture/avatar.png";
    NX_EXPECT(r.platform.files[global]=="picture payload");
    r.platform.files["own/avatar.png"]="changed";
    NX_EXPECT(!blueprintImportAsset(r.platform,doc.assetRoot,"Screen","avatar.png",error,true));
    NX_EXPECT(r.platform.files[global]=="picture payload");
    NX_EXPECT(blueprintImportAsset(r.platform,doc.assetRoot,"Screen","avatar.png",error));
    NX_EXPECT(r.platform.files["own/"+doc.assetRoot+"/Screen/asset/picture/avatar.png"]=="changed");
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"shared-media.bp.zip",error));
    BlueprintDocument restored;
    NX_EXPECT(blueprintImportPackage(r.platform,"shared-media.bp.zip",restored,error));
    NX_EXPECT(r.platform.files["own/"+restored.assetRoot+"/_global/picture/avatar.png"]=="picture payload");
    NX_EXPECT(blueprintListSharedAssets(r.platform,restored.assetRoot,files,error)&&files.size()==1);
    std::string fresh;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,fresh,error));
    NX_EXPECT(blueprintCopySharedAssets(r.platform,restored.assetRoot,fresh,error));
    NX_EXPECT(r.platform.files["own/"+fresh+"/_global/picture/avatar.png"]=="picture payload");
}
NX_TEST(nativePortableProjectZipRoundTripAndCorruption)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintDocument doc;doc.create();std::string error,original,restored;
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    NX_EXPECT(blueprintEnsureAssetFolder(r.platform,doc.assetRoot,"Screen",error));
    const std::string payload("a\0b\xff",4),root=doc.assetRoot;
    r.platform.files["own/"+root+"/Screen/asset/model/mesh.glb"]=payload;
    NX_EXPECT(r.platform.createOwnFolder((root+"/_global").c_str()));
    r.platform.files["own/"+root+"/_global/shared.txt"]="shared";
    NX_EXPECT(doc.serialize(original,error));
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"portable.bp.zip",error));
    NX_EXPECT(!blueprintExportPackage(r.platform,doc,"portable.bp.zip",error));
    NX_EXPECT(!blueprintExportPackage(r.platform,doc,"../bad.bp.zip",error));
    BlueprintDocument copy;
    const bool ok=blueprintImportPackage(r.platform,"portable.bp.zip",copy,error);
    if(!ok)NX_ERROR("Package: %s",error.c_str());
    NX_EXPECT(ok);if(!ok)return;
    NX_EXPECT(copy.assetRoot!=root&&copy.dirty());
    NX_EXPECT(r.platform.files["own/"+copy.assetRoot+"/Screen/asset/model/mesh.glb"]==payload);
    NX_EXPECT(r.platform.files["own/"+copy.assetRoot+"/_global/shared.txt"]=="shared");
    NX_EXPECT(r.platform.files["own/"+root+"/Screen/asset/model/mesh.glb"]==payload);
    copy.assetRoot=root;NX_EXPECT(copy.serialize(restored,error)&&restored==original);
    auto damaged=r.platform.files["own/portable.bp.zip"];NX_EXPECT(damaged.size()>60);
    damaged[55]^=1;r.platform.files["own/damaged.bp.zip"]=damaged;
    NX_EXPECT(!blueprintImportPackage(r.platform,"damaged.bp.zip",copy,error));
    NX_EXPECT(copy.assetRoot==root);
}
#endif

NX_TEST(nativeAuthoredUiCentersAndPreservesDesignDimensions)
{
    const auto a=fitUiDesign(0,0,1920,1080,uiDesignSize(0));
    NX_EXPECT(fabsf(a.x-240)<0.01f&&a.y==0&&fabsf(a.localX(960)-320)<0.01f);
    const auto wide=fitUiDesign(0,0,1280,720,uiDesignSize(1));
    NX_EXPECT(fabsf(wide.x)<0.01f&&fabsf(wide.localX(640)-360)<0.01f);
    const auto raw=fitUiDesign(0,0,720,480,uiDesignSize(1),32.f/27.f);
    NX_EXPECT(raw.x==0&&raw.y==0&&raw.scaleX==1&&raw.scaleY==1);
    const auto guide=uiDesignGuide(960,540,1,1);
    NX_EXPECT(fabsf(guide.w-853.3333f)<0.01f&&fabsf(guide.x+guide.w*0.5f-960)<0.01f);
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    auto target=doc.target();target.resolution=3;
    const bool ok=doc.setTarget(target)&&doc.createVisualAsset("widget",id,error)&&
        doc.appendVisualWidget(id,"stack","",error)&&doc.setVisualWidgetProperty(id,"item-1","grow","1",error)&&
        doc.appendVisualWidget(id,"label","Centered",error,"item-1")&&
        doc.setVisualWidgetProperty(id,"item-2","width","100",error)&&doc.setVisualWidgetProperty(id,"item-2","height","40",error)&&
        doc.setVisualWidgetProperty(id,"item-2","anchor","center",error)&&
        doc.connectVisualWidget("Screen",id,error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok)return;
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Authored design\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    auto& view=*r.services.ui;
    auto* label=view.find("item-2");NX_EXPECT(label);if(!label)return;
    NX_EXPECT(view.root().w==1920&&view.root().h==1080);
    float runtimeX=0,runtimeY=0;view.place(*label,runtimeX,runtimeY);
    r.device->beginFrame({});r.canvas.begin();view.drawDesign(r.canvas,0,0,1920,1080);r.canvas.end();r.device->endFrame();
    float designX=0,designY=0;view.place(*label,designX,designY);
    NX_EXPECT(fabsf(runtimeX-designX)<0.01f&&fabsf(runtimeY-designY)<0.01f);
}

NX_TEST(nativeCompiledScriptIdentityTracksReloadAndDiscard)
{
    Rig r;NX_EXPECT(r.ok);
    const char* first="int answer(){return 1;}";
    const char* second="int answer(){return 2;}";
    NX_EXPECT(r.host.compile("identity","identity.as",first,strlen(first)));
    NX_EXPECT(scriptFingerprint(first,strlen(first))==r.host.compiledFingerprint("identity","identity.as"));
    NX_EXPECT(r.host.compile("identity","identity.as",second,strlen(second)));
    NX_EXPECT(scriptFingerprint(second,strlen(second))==r.host.compiledFingerprint("identity","identity.as"));
    NX_EXPECT(r.host.compile("identity","identity.as",second,strlen(second),scriptFingerprint(first,strlen(first))));
    NX_EXPECT(scriptFingerprint(first,strlen(first))==r.host.compiledFingerprint("identity","identity.as"));
    r.host.discard("identity");NX_EXPECT(!*r.host.compiledFingerprint("identity","identity.as"));
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeSegmentedHudTemplateRespondsToCapacityChanges)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;std::string error,source,bytes;
    if(!blueprintProjectTemplate("hud-health",doc,error)||!compileBlueprint(doc,source,error)||!doc.serialize(bytes,error))
    {NX_ERROR("Health HUD template: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& g:doc.graphs)NX_EXPECT(!g.comments.empty());
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Health HUD\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    auto& ui=*r.services.ui;
    auto* health=ui.find("healthGroup");auto* armour=ui.find("armourGroup");auto* shield=ui.find("shieldGroup");
    auto* input=ui.find("healthInput");auto* armourInput=ui.find("armourInput");auto* shieldInput=ui.find("shieldInput");
    auto* h0=ui.find("health0");auto* h1=ui.find("health1");auto* a0=ui.find("armour0");auto* a1=ui.find("armour1");
    NX_EXPECT(health&&armour&&shield&&input&&armourInput&&shieldInput&&h0&&h1&&a0&&a1);
    if(!health||!armour||!shield||!input||!armourInput||!shieldInput||!h0||!h1||!a0||!a1)return;
    const float before=health->w;
    auto change=[&](Widget& w,float value){w.value=value;ui.queue(w,UiEvent::Change);r.step(3);};
    change(*input,30);NX_EXPECT(!r.screens.failed()&&health->grow==150&&h0->value==1&&fabsf(h1->value-0.2f)<0.001f);
    NX_EXPECT(fabsf(health->w-before)<0.01f);
    change(*armourInput,40);NX_EXPECT(armour->visible&&armour->grow==40&&a0->grow==25&&a1->grow==15);
    NX_EXPECT(health->w>before);
    change(*armourInput,0);change(*shieldInput,0);
    NX_EXPECT(!armour->visible&&!shield->visible&&!a0->visible&&health->visible);
    change(*armourInput,75);NX_EXPECT(armour->visible&&a0->visible&&a0->grow==25);
    NX_EXPECT(!r.screens.failed());
    BlueprintDocument restored;NX_EXPECT(restored.load(bytes.data(),bytes.size(),error)&&compileBlueprint(restored,source,error));
}
#endif

NX_TEST(nativeRuntimeStackSlotAnchorMutation)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string id,error,source;
    bool ok=doc.createVisualAsset("widget",id,error)&&doc.appendVisualWidget(id,"stack","",error)&&
        doc.setVisualWidgetProperty(id,"item-1","grow","1",error)&&doc.appendVisualWidget(id,"label","Move me",error,"item-1")&&
        doc.setVisualWidgetProperty(id,"item-2","width","100",error)&&doc.setVisualWidgetProperty(id,"item-2","height","40",error)&&
        doc.connectVisualWidget("Screen",id,error);
    const size_t find=doc.graphs[0].nodes.size(),set=find+1,bad=find+2;
    ok=ok&&doc.addConnectedNode(0,find-1,"then","api:Ui:Ui::find:string",600,60,error)&&
        doc.setInputValue(0,find,"id","item-2",error)&&
        doc.addConnectedNode(0,find,"then","api:Widget:setAnchor:Widget@,string,float,float",950,60,error)&&
        doc.connect(0,find,"result",set,"target",error)&&doc.setInputValue(0,set,"anchor","bottom-right",error)&&
        doc.setInputValue(0,set,"x","-10",error)&&doc.setInputValue(0,set,"y","-20",error)&&
        doc.addConnectedNode(0,set,"then","api:Widget:setAnchor:Widget@,string,float,float",1300,60,error)&&
        doc.connect(0,find,"result",bad,"target",error)&&doc.setInputValue(0,bad,"anchor","bad-anchor",error)&&
        doc.setInputValue(0,bad,"x","0",error)&&doc.setInputValue(0,bad,"y","0",error)&&compileBlueprint(doc,source,error);
    NX_EXPECT(ok);if(!ok){NX_ERROR("Runtime Stack slot: %s",error.c_str());return;}
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Runtime slots\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    const auto* item=r.services.ui->find("item-2");NX_EXPECT(item&&item->anchor==8&&item->offsetX==-10&&item->offsetY==-20);
    if(item&&item->parent)NX_EXPECT(fabsf(item->x-(item->parent->w-item->parent->pad(2)-item->w-10))<0.01f);
}

NX_TEST(nativeStudioRenderPositionMovesWithoutReflow)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    const std::string page=R"UI([{"column":[{"button":"Move","id":"first","height":40,"translateX":120,"translateY":80},{"label":"Next","id":"next","height":20}],"id":"col","padding":0,"gap":5}])UI";
    NX_EXPECT(doc.replaceVisualAssets({{"widget-1","widget","Render position",page,{}}},error));
    if(!doc.connectVisualWidget("Screen","widget-1",error)||!compileBlueprint(doc,source,error)){NX_EXPECT(false);return;}
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Position test\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);if(!r.services.ui){NX_EXPECT(false);return;}
    auto& ui=*r.services.ui;
    auto* first=ui.find("first");auto* next=ui.find("next");NX_EXPECT(first&&next);if(!first||!next)return;
    float x=0,y=0;ui.place(*first,x,y);const float initialX=x,initialY=y,nextY=next->y;
    NX_EXPECT(first->translateX==120&&first->translateY==80);
    first->translateX+=25;first->translateY-=10;first->changed();r.step(2);
    ui.place(*first,x,y);NX_EXPECT(fabsf(x-initialX-25)<0.01f&&fabsf(y-initialY+10)<0.01f&&fabsf(next->y-nextY)<0.01f);
}

NX_TEST(nativeStudioVisibilityKeepsSlotUntilDisabled)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    const std::string page=R"UI([{"column":[{"row":[{"label":"Inside"}],"id":"first","height":40,"studioLayout":true},{"label":"Next","id":"next","height":20}],"id":"col","padding":0,"gap":5}])UI";
    NX_EXPECT(doc.replaceVisualAssets({{"widget-1","widget","Visibility test",page,{}}},error));
    if(!doc.connectVisualWidget("Screen","widget-1",error)||!compileBlueprint(doc,source,error))
    {NX_ERROR("Visibility test: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Visibility test\"}";
    r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(3);if(!r.services.ui){NX_EXPECT(false);return;}
    auto* first=r.services.ui->find("first");auto* next=r.services.ui->find("next");
    NX_EXPECT(first&&next);if(!first||!next)return;
    const float before=next->y, originalHeight=first->h;
    first->visible=false;first->changed();r.step(2);
    NX_EXPECT(!first->paints()&&first->participatesInLayout()&&fabsf(next->y-before)<0.01f&&fabsf(first->h-originalHeight)<0.01f);
    first->enabled=false;first->changed();r.step(2);
    NX_EXPECT(!first->paints()&&!first->participatesInLayout()&&next->y<before&&first->h==0);
    first->enabled=true;first->visible=true;first->changed();r.step(2);
    NX_EXPECT(first->paints()&&fabsf(next->y-before)<0.01f);
}

NX_TEST(nativeExplicitGridSpanLayout)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    const std::string page=R"GRID([{"grid":[{"label":"wide","id":"wide","gridSlot":[0,0,1,2]},{"label":"tall","id":"tall","gridSlot":[0,2,2,1]},{"label":"auto","id":"auto"},{"label":"capped","id":"capped","gridSlot":[2,0,1,1],"maxHeight":20}],"id":"grid","columns":3,"rowHeight":40,"gap":4,"width":308,"padding":0}])GRID";
    NX_EXPECT(doc.replaceVisualAssets({{"widget-1","widget","Grid test",page,{}}},error));
    if(!doc.connectVisualWidget("Screen","widget-1",error)||!compileBlueprint(doc,source,error))
    {NX_ERROR("Grid: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Grid\"}";r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}r.step(3);
    NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    const auto* wide=r.services.ui->find("wide");const auto* tall=r.services.ui->find("tall");
    const auto* automatic=r.services.ui->find("auto");const auto* capped=r.services.ui->find("capped");
    NX_EXPECT(wide&&tall&&automatic&&capped);if(!wide||!tall||!automatic||!capped)return;
    NX_EXPECT(fabsf(wide->w-204)<0.1f&&fabsf(tall->x-208)<0.1f);
    NX_EXPECT(fabsf(tall->h-84)<0.1f&&fabsf(automatic->y-44)<0.1f&&fabsf(automatic->x)<0.1f);
    NX_EXPECT(capped->h<=20.01f&&fabsf(capped->y-88)<0.1f);
}

NX_TEST(nativeSizeBoxConstrainsChild)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    const std::string page=R"BOX([{"sizeBox":[{"label":"Sized","id":"child"}],"id":"box","width":200,"height":80,"maxWidth":120,"maxHeight":50}])BOX";
    NX_EXPECT(doc.replaceVisualAssets({{"widget-1","widget","Size Box test",page,{}}},error));
    if(!doc.connectVisualWidget("Screen","widget-1",error)||!compileBlueprint(doc,source,error))
    {NX_ERROR("Size Box: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Size Box\"}";r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}r.step(3);
    NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    auto* box=r.services.ui->find("box");const auto* child=r.services.ui->find("child");
    NX_EXPECT(box&&child);if(!box||!child)return;
    NX_EXPECT(box->sizeBox&&box->children.count()==1&&fabsf(box->w-120)<0.01f&&fabsf(box->h-50)<0.01f);
    NX_EXPECT(fabsf(child->w-120)<0.01f&&fabsf(child->h-50)<0.01f);
    NX_EXPECT(box->add(WidgetKind::Label,"")==nullptr);
}

NX_TEST(nativeWidgetNavigationAndAnimationPlayback)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    const std::string page=R"NAV([{"button":"One","id":"one","navDown":"three","animation":{"duration":1,"autoPlay":false,"x":[[0,0],[1,100]]}},{"button":"Two","id":"two"},{"button":"Three","id":"three","navUp":"@stop"}])NAV";
    NX_EXPECT(doc.replaceVisualAssets({{"widget-1","widget","Navigation test",page,{}}},error));
    if(!doc.connectVisualWidget("Screen","widget-1",error)||!compileBlueprint(doc,source,error))
    {NX_ERROR("Navigation: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Navigation\"}";r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}r.step(4);
    NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    auto& ui=*r.services.ui;auto* one=ui.find("one");auto* two=ui.find("two");auto* three=ui.find("three");
    NX_EXPECT(one&&two&&three);if(!one||!two||!three)return;
    ui.focus(one);r.press(Action::Down);NX_EXPECT(ui.focused()==three);
    r.press(Action::Up);NX_EXPECT(ui.focused()==three);
    NX_EXPECT(three->setNavigation("up","one"));r.press(Action::Up);NX_EXPECT(ui.focused()==one);
    three->enabled=false;r.press(Action::Down);NX_EXPECT(ui.focused()==two);
    NX_EXPECT(one->animationTime==0&&one->animationDirection==0);
    NX_EXPECT(one->controlAnimation("forward",true));r.step(15);const float mid=one->animationTime;
    NX_EXPECT(mid>0&&mid<1&&one->animationValues[0]>0);
    NX_EXPECT(one->controlAnimation("pause",false));r.step(10);NX_EXPECT(one->animationTime==mid);
    NX_EXPECT(one->controlAnimation("reverse",false));r.step(120);NX_EXPECT(one->animationTime==0&&one->animationDirection==0);
    NX_EXPECT(one->controlAnimation("reverse",true));r.step(4);NX_EXPECT(one->animationTime>0&&one->animationTime<1);
    NX_EXPECT(one->controlAnimation("stop",false));r.step();NX_EXPECT(one->animationTime==0&&one->animationValues[0]==0);
    NX_EXPECT(!one->controlAnimation("bad",false)&&!one->setNavigation("bad","two"));
}

NX_TEST(nativeScaleBoxGeometryAndInteraction)
{
    NX_EXPECT(fitUiChild(200,100,100,100,UiScaleMode::Fit)==1);
    NX_EXPECT(fitUiChild(200,200,100,100,UiScaleMode::Fit)==2);
    NX_EXPECT(fitUiChild(200,200,100,100,UiScaleMode::DownOnly)==1);
    NX_EXPECT(fitUiChild(0,100,100,100,UiScaleMode::Fit)==0);
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    BlueprintDocument doc;doc.create();std::string error,source;
    const std::string page=R"SCALE([{"scaleBox":[{"slider":0,"id":"slider","width":400,"height":100,"low":0,"high":1,"step":0}],"id":"box","width":200,"height":100},{"scaleBox":[{"button":"Nested","id":"nested","width":100,"height":40}],"id":"second","width":200,"height":80,"scaleMode":"down-only"}])SCALE";
    NX_EXPECT(doc.replaceVisualAssets({{"widget-1","widget","Scale Box test",page,{}}},error));
    if(!doc.connectVisualWidget("Screen","widget-1",error)||!compileBlueprint(doc,source,error))
    {NX_ERROR("Scale Box: %s",error.c_str());NX_EXPECT(false);return;}
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Scale Box\"}";r.platform.files["showcase/main/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}r.step(4);
    NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
    auto& ui=*r.services.ui;auto* box=ui.find("box");auto* slider=ui.find("slider");auto* second=ui.find("second");auto* nested=ui.find("nested");
    NX_EXPECT(box&&slider&&second&&nested);if(!box||!slider||!second||!nested)return;
    NX_EXPECT(fabsf(box->childScale-0.5f)<0.001f&&fabsf(slider->visualScale()-0.5f)<0.001f);
    NX_EXPECT(fabsf(second->childScale-1)<0.001f&&second->setScaleMode("fit"));
    r.step(2);NX_EXPECT(fabsf(nested->visualScale()-2)<0.001f);
    float x=0,y=0;ui.place(*slider,x,y);
    NX_EXPECT(fabsf(slider->w*slider->visualScale()-200)<0.1f);
    float bx=0,by=0;ui.place(*box,bx,by);NX_EXPECT(fabsf(x-bx)<0.1f&&fabsf(y-by-25)<0.1f);
    NX_EXPECT(!box->setScaleMode("bad")&&!slider->setScaleMode("fit"));
    NX_EXPECT(box->add(WidgetKind::Label,"")==nullptr);
    ui.focus(slider);r.press(Action::Down);NX_EXPECT(ui.focused()==nested);
}

NX_TEST(runtimeLiveSourceRestartsScreenWithoutChangingDisk)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.services.development=true;
    const std::string oldCode="class LiveTest : Screen { void onEnter(){ Save::set(\"live_result\",\"original\"); } }";
    const std::string newCode="class LiveTest : Screen { void onEnter(){ Save::set(\"live_result\",\"updated\"); } }";
    r.platform.files["showcase/main/screen.json"]="{\"title\":\"Live Test\"}";
    r.platform.files["showcase/main/main.as"]=oldCode;
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(4);
    const auto oldHash=scriptFingerprint(oldCode.data(),oldCode.size()),newHash=scriptFingerprint(newCode.data(),newCode.size());
    NX_EXPECT(r.screens.liveFingerprint()==oldHash);
    NX_EXPECT(strcmp(r.save.get("live_result","missing"),"original")==0);
    std::string error;
    NX_EXPECT(!r.screens.applyLiveSource("main","0000000000000000",newCode,error));
    NX_EXPECT(!r.screens.applyLiveSource("main",oldHash,"invalid script !!",error));
    NX_EXPECT(!r.screens.failed()&&r.screens.liveFingerprint()==oldHash);
    NX_EXPECT(r.screens.applyLiveSource("main",oldHash,newCode,error));
    r.step(4);
    NX_EXPECT(!r.screens.failed()&&r.screens.liveFingerprint()==newHash);
    NX_EXPECT(strcmp(r.save.get("live_result","missing"),"updated")==0);
    NX_EXPECT(r.platform.files["showcase/main/main.as"]==oldCode);
    r.screens.shutdown();
    if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
    r.step(4);
    NX_EXPECT(r.screens.liveFingerprint()==oldHash);
    NX_EXPECT(strcmp(r.save.get("live_result","missing"),"original")==0);
}

NX_TEST(debuggerRejectsMalformedNumericIdentifiers)
{
    JsonValue value;u32 result=123;
    NX_EXPECT(!debuggerUnsigned(nullptr,result)&&result==123);
    value.setText("42");NX_EXPECT(!debuggerUnsigned(&value,result)&&result==123);
    value.setFlag(true);NX_EXPECT(!debuggerUnsigned(&value,result)&&result==123);
    value.setNumber(-1);NX_EXPECT(!debuggerUnsigned(&value,result)&&result==123);
    value.setNumber(1.5);NX_EXPECT(!debuggerUnsigned(&value,result)&&result==123);
    value.setNumber(4294967296.0);NX_EXPECT(!debuggerUnsigned(&value,result)&&result==123);
    value.setNumber(4294967295.0);NX_EXPECT(debuggerUnsigned(&value,result)&&result==0xffffffffu);
    value.setNumber(0);NX_EXPECT(debuggerUnsigned(&value,result)&&result==0);
    value.setNumber(42);NX_EXPECT(debuggerUnsigned(&value,result)&&result==42);
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(debuggerBooleanConditionsReadOnlyActualVmLocals)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    ScriptDebugger debugger;bool matched=false;
    NX_EXPECT(debugger.startLocalTrace(r.host,[](void* user,const char*,int,u32,asIScriptContext* context)
    {
        if(breakpointConditionMatches(context,"ready")&&breakpointConditionMatches(context,"!blocked")&&
            !breakpointConditionMatches(context,"!ready")&&!breakpointConditionMatches(context,"missing")&&
            !breakpointConditionMatches(context,"!missing")&&!breakpointConditionMatches(context,"amount")&&
            !breakpointConditionMatches(context,"ready()"))*static_cast<bool*>(user)=true;
    },&matched));
    NX_EXPECT(compile(r.host,"bool blocked=false; void check(){ bool ready=true; int amount=2;\n Save::set(\"condition\",ready ? \"yes\" : \"no\");\n }"));
    NX_EXPECT(r.host.call(r.host.find("blueprint","void check()"))&&matched);
    debugger.stopLocalTrace();
}
#endif

NX_TEST(studioRemotePadPreservesPhysicalControllersAndExpires)
{
    StudioPadPulse pulse;InputState state;
    state.pads[0].connected=true;state.pads[0].buttons=1u<<static_cast<unsigned>(Button::B);
    NX_EXPECT(!pulse.start(studioPadCount,1));
    NX_EXPECT(pulse.start(4,1)&&!pulse.start(5,1.01));
    NX_EXPECT(pulse.apply(state,1.05)&&state.pads[0].down(Button::B)&&state.pads[1].down(Button::A));
    InputState neutral;NX_EXPECT(pulse.apply(neutral,1.2)&&neutral.pads[0].connected&&!neutral.pads[0].buttons);
    InputState all;for(auto& p:all.pads)p.connected=true;
    NX_EXPECT(!pulse.apply(all,1.3));
    InputState expired;NX_EXPECT(!pulse.apply(expired,3.1)&&!expired.pads[0].connected);
    NX_EXPECT(pulse.start(12,3.1)&&pulse.apply(expired,3.11)&&expired.pads[0].leftY==1);
    pulse.clear();NX_EXPECT(!pulse.active(3.12));
}

NX_TEST(nativeDesignerAndRuntimeAgreeAtAllXboxResolutions)
{
    for(unsigned resolution=0;resolution<uiDesignResolutionCount;++resolution)
    {
        const auto size=uiDesignSize(resolution);
        Rig r(64*1024*1024,size.width,size.height);NX_EXPECT(r.ok);if(!r.ok)return;
        BlueprintDocument doc;doc.create();std::string id,error,source,page;
        auto target=doc.target();target.resolution=resolution;
        const bool ok=doc.setTarget(target)&&doc.createVisualAsset("widget",id,error)&&
            doc.appendVisualWidget(id,"stack","",error)&&doc.setVisualWidgetProperty(id,"item-1","grow","1",error)&&
            doc.appendVisualWidget(id,"button","Centered",error,"item-1")&&
            doc.setVisualWidgetProperty(id,"item-2","width","100",error)&&doc.setVisualWidgetProperty(id,"item-2","height","40",error)&&
            doc.setVisualWidgetProperty(id,"item-2","anchor","center",error)&&
            doc.appendVisualWidget(id,"button","Other",error,"item-1")&&
            doc.setVisualWidgetProperty(id,"item-3","width","100",error)&&doc.setVisualWidgetProperty(id,"item-3","height","40",error)&&
            doc.setVisualWidgetProperty(id,"item-3","anchor","top-left",error)&&
            doc.visualWidgetPage(id,page,error)&&doc.connectVisualWidget("Screen",id,error)&&compileBlueprint(doc,source,error);
        NX_EXPECT(ok);if(!ok)return;
        r.platform.files["showcase/main/screen.json"]="{\"title\":\"Resolution test\"}";
        r.platform.files["showcase/main/main.as"]=source;
        if(!r.screens.init(r.services,"showcase","main")){NX_EXPECT(false);return;}
        r.step(4);NX_EXPECT(!r.screens.failed());if(!r.services.ui)return;
        auto& runtime=*r.services.ui;auto* center=runtime.find("item-2");auto* other=runtime.find("item-3");
        NX_EXPECT(center&&other);if(!center||!other)return;
        NX_EXPECT(runtime.root().w==static_cast<float>(size.width)&&runtime.root().h==static_cast<float>(size.height));
        float x=0,y=0;runtime.place(*center,x,y);
        {
            Ui design(r.canvas,r.assets,r.audio,r.input,r.host,r.platform,"showcase/main");
            NX_EXPECT(design.loadPage(page.data(),page.size(),design.root(),nullptr,"designer",true));
            r.device->beginFrame({});r.canvas.begin();design.drawDesign(r.canvas,0,0,static_cast<float>(size.width),static_cast<float>(size.height));r.canvas.end();r.device->endFrame();
            const auto* item=design.find("item-2");NX_EXPECT(item);if(!item)return;
            float dx=0,dy=0;design.place(*item,dx,dy);
            NX_EXPECT(fabsf(dx-x)<0.01f&&fabsf(dy-y)<0.01f&&fabsf(item->w-center->w)<0.01f&&fabsf(item->h-center->h)<0.01f);
        }
        runtime.focus(other);r.step();
        r.platform.state.hasMouse=true;r.platform.state.mouseX=static_cast<float>(size.width)*0.5f;r.platform.state.mouseY=static_cast<float>(size.height)*0.5f;r.step(2);
        NX_EXPECT(runtime.focused()==center);
    }
}


#include <fstream>

NX_TEST(beta31BouncingSphereEditableProject)
{
    std::ifstream file(NX_BP_BOUNCE_PROJECT,std::ios::binary|std::ios::ate);
    NX_EXPECT(file.good());if(!file)return;
    const auto size=static_cast<std::streamoff>(file.tellg());NX_EXPECT(size>0&&size<1024*1024);if(size<=0||size>=1024*1024)return;
    std::string bytes(static_cast<size_t>(size),'\0');file.seekg(0);file.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    NX_EXPECT(file.good());if(!file)return;
    BlueprintDocument doc, reopened; std::string error, saved, source;
    if (!doc.load(bytes.data(),bytes.size(),error) || !doc.serialize(saved,error) ||
        !reopened.load(saved.data(),saved.size(),error) || !compileBlueprint(reopened,source,error))
    { NX_ERROR("Bouncing Sphere project: %s",error.c_str()); NX_EXPECT(false); return; }
    
#ifdef NX_DESKTOP_BLUEPRINT
    BlueprintDocument starter;std::string starterSource;
    NX_EXPECT(blueprintProjectTemplate("bouncing-sphere",starter,error)&&compileBlueprint(starter,starterSource,error));
    NX_EXPECT(starterSource.find("Height mark 3")!=std::string::npos&&starterSource.find(".length()")!=std::string::npos);
    if(!starterSource.empty())source=starterSource;
#endif
    Rig r; NX_EXPECT(r.ok); if (!r.ok) return;
    r.platform.files["project/main/screen.json"]="{\"title\":\"Bouncing Sphere\"}";
    r.platform.files["project/main/main.as"]=source;
    if (!r.screens.init(r.services,"project","main")) { NX_EXPECT(false); return; }
    r.step(1); NX_EXPECT(!r.screens.failed());
    if (!r.services.world) { NX_EXPECT(false); return; }
    auto& world=*r.services.world;
    auto ball=world.findNamed("Ball"),floor=world.findNamed("Floor");
    NX_EXPECT(ball && floor); if (!ball || !floor) return;
    const auto* body=world.space().getBody(ball);
    const auto* collider=world.space().getCollider(ball);
    const auto* floorCollider=world.space().getCollider(floor);
    NX_EXPECT(body && collider && floorCollider); if (!body || !collider || !floorCollider) return;
    NX_EXPECT(collider->shape==Shape3::Sphere && floorCollider->shape==Shape3::Box);
    NX_EXPECT(fabsf(body->bounce-0.88f)<0.001f && fabsf(body->gravity-1)<0.001f);
    const Vec3 camera=world.space().cameraPlace();
    NX_EXPECT(fabsf(camera.x-6)<0.01f && fabsf(camera.y-4.2f)<0.01f && fabsf(camera.z-8)<0.01f);
    float low=100,highAfter=0; bool fell=false,bounced=false;
    for (int i=0;i<300;++i)
    {
        r.step();
        if (r.screens.failed()) {NX_EXPECT(false);return;}
        const auto* spatial=world.space().getSpatial(ball);
        const auto* moving=world.space().getBody(ball);
        if (!spatial || !moving) {NX_EXPECT(false);return;}
        const float y=spatial->place.y;
        if (y<low) low=y;
        if (moving->velocity.y < -1) fell=true;
        if (fell && moving->velocity.y > 1) bounced=true;
        if (bounced && y>highAfter) highAfter=y;
        if (i%15==0) NX_INFO("Bounce frame %d: y=%.3f vy=%.3f",i+1,y,moving->velocity.y);
    }
    NX_INFO("Bounce summary: minimum y=%.3f, rebound apex=%.3f",low,highAfter);
    NX_EXPECT(fell && bounced && low>0.2f && low<0.8f && highAfter>1.5f);
#ifdef NX_DESKTOP_BLUEPRINT
    r.platform.state.keys[static_cast<size_t>(Key::Space)]=true;r.step(1);
    r.platform.state.keys[static_cast<size_t>(Key::Space)]=false;r.step(1);
    NX_EXPECT(!r.screens.failed()&&world.space().getSpatial(ball)->place.y>3.3f);
#endif
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeReduxTilesTemplateUsesRealShowcaseFiles)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    BlueprintDocument doc,reopened;std::string error,bytes,code;
    if(!blueprintProjectTemplate("redux-tiles",doc,error)||!doc.serialize(bytes,error)||!reopened.load(bytes.data(),bytes.size(),error)||!compileBlueprint(reopened,code,error))
    {NX_ERROR("Redux Tiles template: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(reopened.function("Screen","placeOf")&&code.find("Scene::setTile")!=std::string::npos&&code.find("Scene::draw")!=std::string::npos);
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error));
    if(!blueprintStageTemplateMedia(r.platform,doc.assetRoot,"redux-tiles",error)){NX_ERROR("Tiles assets: %s",error.c_str());NX_EXPECT(false);return;}
    const auto prefix="own/"+doc.assetRoot+"/Screen/asset/";
    for(const char* name:{"scene.json","terrain.png","reference/tiles-original.as","reference/screen-original.json"})
    {NX_EXPECT(r.platform.files.count(prefix+name)&&!r.platform.files[prefix+name].empty());}
    FileData original,scene;NX_EXPECT(r.platform.readFile("showcase/tiles/main.as",original,MemTag::General));
    const std::string originalSource(reinterpret_cast<const char*>(original.data),original.size);
    NX_EXPECT(originalSource==r.platform.files[prefix+"reference/tiles-original.as"]);
    NX_EXPECT(r.platform.readFile("showcase/tiles/asset/scene.json",scene,MemTag::General));
    NX_EXPECT(std::string(reinterpret_cast<const char*>(scene.data),scene.size)==r.platform.files[prefix+"scene.json"]);
    // Use native runtime files, not a replacement renderer. Exercise both actual
    // original code and generated code against the same original map and texture.
    BlueprintDocument direct,roundTrip;std::string directCode;
    if(!importBlueprintScreen(originalSource,direct,error)||!direct.serialize(bytes,error)||
        !roundTrip.load(bytes.data(),bytes.size(),error)||!compileBlueprint(roundTrip,directCode,error))
    {NX_ERROR("Original Tiles import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& script:std::vector<std::string>{originalSource,code,directCode})
    {
        Rig playback;NX_EXPECT(playback.ok);if(!playback.ok)return;
        playback.platform.files["project/main/screen.json"]="{\"title\":\"Redux Tiles\"}";
        playback.platform.files["project/main/main.as"]=script;
        playback.platform.files["project/main/asset/scene.json"]=r.platform.files[prefix+"scene.json"];
        playback.platform.files["project/main/asset/terrain.png"]=r.platform.files[prefix+"terrain.png"];
        if(!playback.screens.init(playback.services,"project","main")){NX_EXPECT(false);return;}
        playback.step(5);NX_EXPECT(!playback.screens.failed());
        playback.platform.state.keys[static_cast<size_t>(Key::Right)]=true;
        playback.step(12);playback.platform.state.keys[static_cast<size_t>(Key::Right)]=false;
        playback.platform.state.keys[static_cast<size_t>(Key::Enter)]=true;
        playback.step(3);playback.platform.state.keys[static_cast<size_t>(Key::Enter)]=false;
        playback.step(3);NX_EXPECT(!playback.screens.failed());
        auto* world=playback.screens.liveWorld();
        if(!world){NX_EXPECT(false);return;}
        NX_EXPECT(world->tileAt({388,344})==2); // (11,10), after one right press
        for(unsigned i=0;i<24;++i)
        {
            playback.platform.state.keys[static_cast<size_t>(Key::Left)]=true;
            playback.step();playback.platform.state.keys[static_cast<size_t>(Key::Left)]=false;
            playback.step();
        }
        playback.platform.state.keys[static_cast<size_t>(Key::Enter)]=true;
        playback.step();
        NX_EXPECT(world->tileAt({36,344})==2); // clamped at the left edge
    }
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeNamedReduxColorsCompileAndDraw)
{
    BlueprintDocument doc;std::string error,generated;
    const auto* original=R"(class Example : Screen {void draw(Canvas@ c){
        c.rect(0,0,10,10,White);c.rect(10,0,10,10,Black);c.rect(20,0,10,10,Red);
        c.rect(30,0,10,10,Orange);c.rect(40,0,10,10,Yellow);c.rect(50,0,10,10,Green);
        c.rect(60,0,10,10,Blue);c.rect(70,0,10,10,Purple);c.rect(80,0,10,10,Gray);
    }})";
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Named colour runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& script:std::vector<std::string>{original,generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Named colours\"}";
        r.platform.files["project/main/main.as"]=script;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(3);NX_EXPECT(!r.screens.failed());
    }
}

NX_TEST(nativeReduxSelectEvaluatesOnlyChosenBranch)
{
    const auto* original=R"(class Demo : Screen {
        float t=0, speed=120, offset=-30;
        uint index=0;
        int divisor=0;
        void onEnter(){
            int selected=true ? 7 : 5/divisor;
            int other=false ? 5/divisor : 8;
            string label=selected==7 && other==8 && speed==120.0f && offset==-30.0f && index==uint(0) ? "yes" : "no";
            Save::set("select",label);
        }
        void draw(Canvas@ c){c.rect(0,0,1,1,index==uint(0) ? White : Black);}
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Select runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& script:std::vector<std::string>{original,generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Select values\"}";
        r.platform.files["project/main/main.as"]=script;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("select","missing"),"yes")==0);
    }
}

NX_TEST(nativeReduxConstructionDefaultsRunBeforeOnEnter)
{
    const auto* original=R"(class Demo : Screen {
        Font@ font=Assets::font("engine:freesans.sfn",22);
        array<string> names={"one","two"};
        array<float> history(120);
        array<uint> counts={1,2,3};
        void onEnter(){
            if(history.length()==uint(120)&&counts[2]==uint(3)) Save::set("defaults",names[1]);
        }
        void draw(Canvas@ c){c.text(font,"Construction",0,0,White);}
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Construction runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& script:std::vector<std::string>{original,generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Construction defaults\"}";
        r.platform.files["project/main/main.as"]=script;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("defaults","missing"),"two")==0);
    }
}

NX_TEST(nativeReduxLiveLoopsAndNestedExpressionsPreserveRuntimeState)
{
    const auto* original=R"(class Record {int x,y;}
    class Demo : Screen {
        Record record;
        int limit=3, score=0, calls=0;
        array<uint> counts={1,2,3};
        uint sum=0;
        int next(){calls++;return calls;}
        string label(int x){return x==4 ? "ok" : "wrong";}
        void onEnter(){
            for(int i=0;i<limit;++i){score++;limit--;}
            for(uint j=0;j<counts.length();++j){sum+=counts[j];}
            int chosen=true ? next() : next();
            int nested=next()+next();
            record.x=chosen;
            record.y=record.x+nested;
            Save::set("nested",label(next()));
            if(score==2&&sum==uint(6)&&record.x==1&&record.y==6&&calls==4) Save::set("state","ok");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Live loop runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& script:std::vector<std::string>{original,generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Live loops\"}";
        r.platform.files["project/main/main.as"]=script;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("nested","missing"),"ok")==0&&strcmp(r.save.get("state","missing"),"ok")==0);
    }
}

NX_TEST(nativeReduxCustomObjectReferenceIdentityAndArrays)
{
    const auto* original=R"(class Particle {int life=2; Particle@ next; string name="spark";}
    class Demo : Screen {
        array<Particle> particles(3);
        array<Particle@> refs;
        Particle@ retained;
        void onEnter(){
            Particle@ p=Particle();
            p.life=7;
            refs.insertLast(p);
            @retained=p;
            @p=null;
            particles[1].life=9;
            @retained.next=refs[0];
            int life=refs[0].life;
            if(life==7&&particles[1].life==9&&particles[0].life==2) Save::set("objects","ok");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Object runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& script:std::vector<std::string>{original,generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Object arrays\"}";
        r.platform.files["project/main/main.as"]=script;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("objects","missing"),"ok")==0);
    }
}

NX_TEST(nativeReduxCustomConstructorsMethodsAndIndependentInstances)
{
    const auto* original=R"(class Enemy {
        int hp;
        Enemy(int start){hp=start;}
        void hit(int amount){hp=hp-amount;}
        int remaining(){return hp;}
    }
    class Demo : Screen {
        Enemy@ first;
        Enemy@ second;
        void onEnter(){
            @first=Enemy(10);
            @second=Enemy(20);
            first.hit(3);
            second.hit(1);
            int a=first.remaining();
            int b=second.remaining();
            if(a==7&&b==19) Save::set("enemy","ok");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Object method runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto& script:std::vector<std::string>{original,generated})
    {
        Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
        r.platform.files["project/main/screen.json"]="{\"title\":\"Object constructors\"}";
        r.platform.files["project/main/main.as"]=script;
        if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
        r.step(3);NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("enemy","missing"),"ok")==0);
    }
}

NX_TEST(nativeReviewedForestConstructionRuntime)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    FileData raw;std::string preview;
    if(!r.platform.readFile("showcase/forest/main.as",raw,MemTag::General)||!raw.size||
       !studioForestPreviewSource(std::string(reinterpret_cast<const char*>(raw.data),raw.size),true,preview))
    {NX_EXPECT(false);return;}
    World world(r.assets,r.host,"forest-preview-test",1024,0);
    world.space().init(&r.solids);r.services.world=&world;
    snprintf(r.services.folder,sizeof(r.services.folder),"%s","showcase/forest");
    r.services.random=2463534242u;
    if(!r.host.compile("forest-preview-test","forest-preview.as",preview.data(),preview.size()))
    {NX_EXPECT(false);r.services.world=nullptr;return;}
    auto* type=r.host.findType("forest-preview-test","ForestScreen");
    auto* object=type?r.host.create(type):nullptr;
    if(object)
    {
        NX_EXPECT(r.host.callMethod(object,type->GetMethodByDecl("void onEnter()")));
        NX_EXPECT(world.count()==500&&world.space().hasLand());
        r.host.release(object);
    }
    else NX_EXPECT(false);
    r.host.discard("forest-preview-test");r.services.world=nullptr;
}

NX_TEST(nativeReduxForestReferenceMatchesOriginal)
{
    Rig files;files.platform.workspaceFiles=true;
    BlueprintDocument doc,reopened;std::string original,expanded,error,bytes,generated;bool adapted=false;
    if(!blueprintReferenceDocument(files.platform,"forest",doc,original,expanded,adapted,error)||
        !doc.serialize(bytes,error)||!reopened.load(bytes.data(),bytes.size(),error)||!compileBlueprint(reopened,generated,error))
    {NX_ERROR("Forest import: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(!adapted);
    NX_EXPECT(blueprintCreateAssetRoot(files.platform,doc.assetRoot,error)&&
              blueprintStageReferenceMedia(files.platform,doc.assetRoot,"forest",error));
    struct Tree {Vec3 place,size;Quat turn;std::string model;};
    for(const unsigned count:{500u,2000u})
    {
        std::vector<Tree> baseline;std::vector<Vec3> cameras;u32 afterRandom=0;
        for(const bool converted:{false,true})
        {
            Rig rig;
            rig.platform.platformName=count==500?"Original Xbox":"Windows";
            rig.services.random=2463534242u;
            rig.platform.files["showcase/forest/screen.json"]="{\"title\":\"Forest\"}";
            rig.platform.files["showcase/forest/main.as"]=converted?generated:original;
            if(!rig.screens.init(rig.services,"showcase","forest")){NX_EXPECT(false);return;}
            rig.step(2);
            auto* world=rig.screens.liveWorld();
            if(!world||rig.screens.failed()||world->count()!=count)
            {NX_ERROR("Forest playback expected %u trees, got %u",count,world?world->count():0u);NX_EXPECT(false);return;}
            auto& space=world->space();size_t i=0;bool matches=true;
            world->eachEntity([&](u32 id,const World::Entity&)
            {
                const auto* loc=space.getSpatial(id);const auto* look=space.getAppearance(id);
                if(!loc||!look||!look->model){matches=false;return;}
                if(!converted)baseline.push_back({loc->place,loc->size,loc->turn,look->model->path});
                else if(i>=baseline.size())matches=false;
                else
                {
                    const auto& tree=baseline[i];
                    matches=matches&&(tree.place-loc->place).length()<0.0001f&&(tree.size-loc->size).length()<0.0001f&&
                        tree.turn.x==loc->turn.x&&tree.turn.y==loc->turn.y&&tree.turn.z==loc->turn.z&&tree.turn.w==loc->turn.w&&
                        tree.model==look->model->path;
                }
                ++i;
            });
            NX_EXPECT(matches&&i==count&&space.hasLand());
            if(converted)NX_EXPECT(rig.services.random==afterRandom);
            else afterRandom=rig.services.random;
            for(const auto key:{Key::Right,Key::Enter,Key::Up})
            {
                rig.platform.state.keys[static_cast<size_t>(key)]=true;rig.step(3);
                rig.platform.state.keys[static_cast<size_t>(key)]=false;rig.step();
                const size_t index=key==Key::Right?0u:key==Key::Enter?1u:2u;
                if(converted)NX_EXPECT((cameras[index]-space.cameraPlace()).length()<0.0001f);
                else cameras.push_back(space.cameraPlace());
            }
            NX_EXPECT(!rig.screens.failed());
        }
    }
}

NX_TEST(nativeReduxMeltReferenceModes)
{
    Rig files;files.platform.workspaceFiles=true;
    BlueprintDocument doc,reopened;std::string original,expanded,error,bytes;bool adapted=false;
    if(!blueprintReferenceDocument(files.platform,"melt",doc,original,expanded,adapted,error)||
        !doc.serialize(bytes,error)||!reopened.load(bytes.data(),bytes.size(),error))
    {NX_ERROR("Melt import: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(!adapted);
    std::string generated;
    NX_EXPECT(compileBlueprint(reopened,generated,error));
    NX_EXPECT(blueprintCreateAssetRoot(files.platform,doc.assetRoot,error)&&
        blueprintStageReferenceMedia(files.platform,doc.assetRoot,"melt",error));
    std::vector<gpu::Field> expectedFields;std::vector<Vec3> expectedCameras;
    for(const auto& script:{original,generated})
    {
        Rig rig;
        rig.platform.files["project/main/screen.json"]="{\"title\":\"Melt\"}";
        rig.platform.files["project/main/main.as"]=script;
        if(!rig.screens.init(rig.services,"project","main")){NX_EXPECT(false);return;}
        size_t mode=0;
        for(const unsigned expected:{10u,16u,4u,10u})
        {
            rig.step(2);
            auto* world=rig.screens.liveWorld();
            if(rig.screens.failed()||!world){NX_EXPECT(false);return;}
            auto& space=world->space();
            const auto& field=space.field();
            NX_EXPECT(field.count==expected);
            if(expectedFields.size()==mode)
            {
                expectedFields.push_back(field);expectedCameras.push_back(space.cameraPlace());
            }
            else
            {
                const auto& baseline=expectedFields[mode];
                NX_EXPECT(baseline.count==field.count&&baseline.shine==field.shine&&
                          baseline.reflection==field.reflection&&baseline.repeat==field.repeat);
                for(unsigned i=0;i<baseline.count&&i<field.count;++i)
                {
                    const auto& x=baseline.shapes[i];const auto& y=field.shapes[i];
                    NX_EXPECT(x.kind==y.kind&&x.operation==y.operation&&x.soft==y.soft&&x.turn==y.turn);
                    NX_EXPECT((x.place-y.place).length()<0.0001f&&(x.size-y.size).length()<0.0001f);
                    NX_EXPECT(x.color.r==y.color.r&&x.color.g==y.color.g&&x.color.b==y.color.b&&x.color.a==y.color.a);
                }
                NX_EXPECT((expectedCameras[mode]-space.cameraPlace()).length()<0.0001f);
            }
            ++mode;
            rig.platform.state.keys[static_cast<size_t>(Key::Enter)]=true;rig.step();
            rig.platform.state.keys[static_cast<size_t>(Key::Enter)]=false;rig.step();
        }
    }
}

NX_TEST(nativeReduxPermanentReferenceCatalogueAudit)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.workspaceFiles=true;
    r.platform.files["audit/main/screen.json"]="{\"title\":\"Audit host\"}";
    r.platform.files["audit/main/main.as"]="class AuditHost : Screen {}";
    if(!r.screens.init(r.services,"audit","main")){NX_EXPECT(false);return;}
    r.step(3);r.screens.setDevelopmentPaused(true);
    const auto entries=blueprintReferenceCatalogue(r.platform);
    NX_EXPECT(entries.size()==121);
    size_t direct=0,adaptations=0,blocked=0;
    for(const auto& entry:entries)
    {
        BlueprintDocument candidate;std::string original,expanded,error;bool adapted=false;
        std::string bundled;
        NX_EXPECT(blueprintReferenceSource(r.platform,entry.id,bundled,error)&&!bundled.empty());
        if(!blueprintReferenceDocument(r.platform,entry.id,candidate,original,expanded,adapted,error))
        {++blocked;NX_INFO("REFERENCE AUDIT %s | blocked | %s",entry.id.c_str(),error.c_str());continue;}
        std::vector<BlueprintScreenOutput> generated;
        NX_EXPECT(original==bundled);
        if(!compileBlueprintProject(candidate,generated,error)||!r.screens.validateBlueprintSource(expanded,error))
        {++blocked;NX_INFO("REFERENCE AUDIT %s | compile blocked | %s",entry.id.c_str(),error.c_str());continue;}
        bool valid=true;for(const auto& screen:generated)if(!r.screens.validateBlueprintSource(screen.source,error)){valid=false;break;}
        if(!valid){++blocked;NX_INFO("REFERENCE AUDIT %s | generated compile blocked | %s",entry.id.c_str(),error.c_str());continue;}
        if(adapted)++adaptations;else ++direct;
        NX_INFO("REFERENCE AUDIT %s | %s | %u graphs",entry.id.c_str(),adapted?"adapted":"direct",static_cast<unsigned>(candidate.graphs.size()));
    }
    NX_INFO("REFERENCE AUDIT TOTAL direct=%u adapted=%u blocked=%u",static_cast<unsigned>(direct),static_cast<unsigned>(adaptations),static_cast<unsigned>(blocked));
    NX_EXPECT(direct+adaptations+blocked==entries.size());
    BlueprintDocument tiles;std::string original,expanded,error;bool adapted=false;
    if(!blueprintReferenceDocument(r.platform,"tiles",tiles,original,expanded,adapted,error)||!blueprintCreateAssetRoot(r.platform,tiles.assetRoot,error)||!blueprintStageReferenceMedia(r.platform,tiles.assetRoot,"tiles",error))
    {NX_ERROR("Permanent Tiles reference: %s",error.c_str());NX_EXPECT(false);return;}
    const auto path="own/"+tiles.assetRoot+"/Screen/asset/";
    NX_EXPECT(r.platform.files[path+"studio-reference/original.as"]==original);
    NX_EXPECT(r.platform.files.count(path+"terrain.png")==1);
    NX_EXPECT(r.platform.files.count("own/"+tiles.assetRoot+"/_global/model/robot.glb")==1);
    std::string before,after;NX_EXPECT(tiles.serialize(before,error));
    NX_EXPECT(!blueprintReferenceDocument(r.platform,"../tiles",tiles,original,expanded,adapted,error));
    NX_EXPECT(tiles.serialize(after,error)&&before==after);
}
#endif

NX_TEST(blueprintSceneActorSetEditsPreserveExecutionAndUndo)
{
    BlueprintDocument doc;doc.create();std::string error,actor,source;
    if(!doc.createPlacedPrimitive("Screen","box","1,2,3",actor,error)||!doc.placeVisualActor("Screen",actor,"4,5,6",error)){NX_EXPECT(false);return;}
    const std::vector<std::string> ids={doc.graphs[0].nodes[1].id,doc.graphs[0].nodes[2].id};
    std::vector<std::string> copies;
    NX_EXPECT(doc.editVisualActorPlacement("Screen",ids[0],"sizeOverride","2,3,4",error));
    NX_EXPECT(doc.editSceneActorSet("Screen",ids,true,copies,error)&&copies.size()==2&&doc.graphs[0].nodes.size()==5);
    NX_EXPECT(compileBlueprint(doc,source,error));
    NX_EXPECT(doc.undo()&&doc.graphs[0].nodes.size()==3);
    NX_EXPECT(doc.redo()&&doc.graphs[0].nodes.size()==5);
    NX_EXPECT(doc.editSceneActorSet("Screen",ids,false,copies,error)&&doc.graphs[0].nodes.size()==3&&doc.graphs[0].links.size()==2);
    NX_EXPECT(compileBlueprint(doc,source,error));
    NX_EXPECT(doc.undo()&&doc.graphs[0].nodes.size()==5);
    for(const char* kind:{"light","camera","trigger"})NX_EXPECT(doc.createPlacedPrimitive("Screen",kind,"0,1,0",actor,error));
    NX_EXPECT(compileBlueprint(doc,source,error));
}

NX_TEST(nativeImportedQuaternionRotationMatchesOriginal)
{
    const std::string original=R"(Quat globalTurn = Quat();
    class RotationDemo : Screen {
        Quat base = Quat(0,0,0,1);
        Quat turn(const Quat &in start, const Quat &in finish) {
            return start.slerp(finish,0.5f).normalized();
        }
        void onEnter() {
            Quat yaw=Quat(Vec3(0,90,0));
            Quat axis=Quat(Vec3(0,1,0),90);
            Quat combined=yaw*axis.inverse();
            Quat half=turn(base,yaw);
            globalTurn=half;
            Vec3 rotated=yaw*Vec3(0,0,1);
            float x=rotated.x;
            float angle=globalTurn.angleTo(yaw);
            float originalAngle=combined.angleTo(Quat());
            if(x*x>0.99f && angle>44.9f && angle<45.1f && originalAngle<0.1f)
                Save::set("quaternion","ok");
        }
    })";
    BlueprintDocument doc;std::string error,generated;
    if(!importBlueprintScreen(original,doc,error)||!compileBlueprint(doc,generated,error))
    {NX_ERROR("Quaternion runtime import: %s",error.c_str());NX_EXPECT(false);return;}
    for(const auto* code:std::vector<const std::string*>{&original,&generated})
    {
        Rig rig;NX_EXPECT(rig.ok);if(!rig.ok)return;
        rig.platform.files["showcase/imported/screen.json"]="{\"title\":\"Quaternion import\"}";
        rig.platform.files["showcase/imported/main.as"]=*code;
        if(!rig.screens.init(rig.services,"showcase","imported")){NX_EXPECT(false);return;}
        rig.step(3);NX_EXPECT(!rig.screens.failed()&&strcmp(rig.save.get("quaternion",""),"ok")==0);
    }
}

NX_TEST(nativeTerrainRegionBufferCallbackRuntime)
{
    BlueprintDocument doc;doc.create();std::string error,source,bytes;
    bool ok=doc.addFunction("FillRegion",error)&&doc.setFunctionSignature(6,{{"x","float"},{"z","float"},{"spacing","float"},{"across","uint"},{"heights","array<float>@"},{"colors","array<Color>@"}},"void",error);
    ok=ok&&doc.addNode(6,"multiply:uint",0,0,error)&&doc.connect(6,0,"arg_across",1,"a",error)&&doc.connect(6,0,"arg_across",1,"b",error)&&
        doc.addNode(6,"flow:for-uint",0,0,error)&&doc.connect(6,0,"then",2,"in",error)&&doc.connect(6,1,"result",2,"limit",error)&&
        doc.addNode(6,"terrain:write-height",0,0,error)&&doc.connect(6,2,"body",3,"in",error)&&doc.connect(6,0,"arg_heights",3,"target",error)&&
        doc.connect(6,2,"index",3,"index",error)&&doc.setInputValue(6,3,"value","7",error)&&
        doc.addNode(6,"terrain:write-color",0,0,error)&&doc.connect(6,3,"then",4,"in",error)&&doc.connect(6,0,"arg_colors",4,"target",error)&&
        doc.connect(6,2,"index",4,"index",error)&&doc.setInputValue(6,4,"value","1,0,0,1",error)&&
        doc.addNode(0,"space:sourced-region",0,0,error)&&doc.setInputValue(0,1,"colors","true",error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(2,"render:space",0,0,error)&&doc.connect(2,0,"then",1,"in",error);
    if(!ok||!doc.serialize(bytes,error)||!compileBlueprint(doc,source,error))
    {NX_ERROR("Region callback: %s",error.c_str());NX_EXPECT(false);return;}
    Rig rig;NX_EXPECT(rig.ok);if(!rig.ok)return;
    rig.platform.files["project/main/screen.json"]="{\"title\":\"Region callback\"}";
    rig.platform.files["project/main/main.as"]=source;
    if(!rig.screens.init(rig.services,"project","main")){NX_EXPECT(false);return;}
    rig.step(1);NX_EXPECT(!rig.screens.failed()&&rig.services.world);if(rig.screens.failed()||!rig.services.world)return;
    auto& space=rig.services.world->space();
    for(int frame=1;frame<30;++frame){space.setCamera({0,10,10},{0,0,0},60);rig.step(1);}
    NX_EXPECT(!rig.screens.failed()&&space.hasLand()&&space.regions()>=2);
    NX_EXPECT(fabsf(space.heightAt(-40,6)-7.f)<0.01f&&fabsf(space.heightAt(20,6)-7.f)<0.01f);
    const auto west=space.groundColor(-40,6),east=space.groundColor(20,6);
    NX_EXPECT(west.r>0.99f&&west.g<0.01f&&east.r>0.99f&&east.b<0.01f);

    // Edit only the isolated editor document; gameplay must remain unchanged.
    NX_EXPECT(doc.appendTerrainBrush(0,1,1,0,0,8,3,"",error));
    NX_EXPECT(doc.appendTerrainBrush(0,1,3,0,0,8,1,"0,1,0,1",error));
    // Exercise the actual editor path while a separate gameplay world is alive.
    auto* gameplay=rig.services.world;
    World* preview=create<World>(MemTag::Scene,rig.assets,rig.host,"region-editor",64,0);
    ScriptHost* moduleHost=nullptr;
    NX_EXPECT(preview!=nullptr);
    if(!preview)return;
    preview->space().init(&rig.solids);
    const bool started=startStudioTerrainPreview(rig.services,*preview,doc,0,1,moduleHost,error);
    if(!started)NX_ERROR("Isolated region preview: %s",error.c_str());
    NX_EXPECT(started&&rig.services.world==gameplay);
    if(started)
    {
        auto& isolated=preview->space();
        for(unsigned frame=0;frame<30;++frame)isolated.streamEditorLand({0,0,0});
        NX_EXPECT(isolated.regions()>=2&&fabsf(isolated.heightAt(-40,6)-7.f)<0.01f);
        const auto tint=isolated.groundColor(-40,6);
        NX_EXPECT(tint.r>0.99f&&tint.g<0.01f&&tint.b<0.01f);
        NX_EXPECT(isolated.heightAt(0,0)>9.9f&&isolated.groundColor(0,0).g>0.9f);
        isolated.streamEditorLand({2048,0,2048});
        NX_EXPECT(fabsf(isolated.heightAt(2048,2048)-7.f)<0.01f);
        isolated.streamEditorLand({0,0,0});
        NX_EXPECT(isolated.heightAt(0,0)>9.9f);
        NX_EXPECT(fabsf(space.heightAt(0,0)-7.f)<0.01f);
    }
    releaseStudioPlacementWorld(preview,moduleHost);
    NX_EXPECT(!preview&&!moduleHost&&rig.services.world==gameplay);
    NX_EXPECT(!rig.host.findType(studioTerrainPreviewModule,"BP_NativeScreen"));
    NX_EXPECT(space.hasLand()&&fabsf(space.heightAt(-40,6)-7.f)<0.01f);
}

NX_TEST(nativeIsolatedTerrainPreviewRuntime)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.addFunction("Height",error)&&doc.setFunctionSignature(6,{{"x","float"},{"z","float"}},"float",error)&&
        doc.addNode(6,"return:function",0,0,error)&&doc.connect(6,0,"then",1,"in",error)&&doc.setInputValue(6,1,"value","7",error)&&
        doc.addNode(0,"space:sourced-land",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(0,"spawn:box",0,0,error)&&doc.setInputValue(0,2,"name","Must not spawn",error)&&doc.connect(0,1,"then",2,"in",error);
    if(!ok||!compileBlueprintTerrainPreview(doc,0,1,source,error)){NX_ERROR("Isolated terrain: %s",error.c_str());NX_EXPECT(false);return;}
    Rig rig;NX_EXPECT(rig.ok);if(!rig.ok)return;
    rig.platform.files["project/main/screen.json"]="{\"title\":\"Isolated terrain\"}";
    rig.platform.files["project/main/main.as"]=source;
    if(!rig.screens.init(rig.services,"project","main")){NX_EXPECT(false);return;}
    rig.step(1);NX_EXPECT(!rig.screens.failed()&&rig.services.world);if(rig.screens.failed()||!rig.services.world)return;
    auto& world=*rig.services.world;auto& space=world.space();
    NX_EXPECT(space.hasLand()&&fabsf(space.heightAt(13,7)-7.f)<0.01f);
    NX_EXPECT(!world.findNamed("Must not spawn"));
}

NX_TEST(nativeStudioTerrainPreviewLifetime)
{
    BlueprintDocument doc;doc.create();std::string error;
    const bool ok=doc.addFunction("Height",error)&&doc.setFunctionSignature(6,{{"x","float"},{"z","float"}},"float",error)&&
        doc.addNode(6,"return:function",0,0,error)&&doc.connect(6,0,"then",1,"in",error)&&doc.setInputValue(6,1,"value","7",error)&&
        doc.addNode(0,"space:sourced-land",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&
        doc.addNode(0,"spawn:box",0,0,error)&&doc.setInputValue(0,2,"name","Must not spawn",error)&&doc.connect(0,1,"then",2,"in",error);
    if(!ok||!doc.appendTerrainStroke(0,1,1,{{0,0},{4,0}},8,2,"",error)){NX_ERROR("Terrain preview lifetime: %s",error.c_str());NX_EXPECT(false);return;}
    Rig rig;NX_EXPECT(rig.ok);if(!rig.ok)return;
    World gameplay(rig.assets,rig.host,"terrain-gameplay",32,0);
    gameplay.space().init(&rig.solids);rig.services.world=&gameplay;
    for(unsigned pass=0;pass<2;++pass)
    {
        NX_EXPECT(doc.setInputValue(6,1,"value",pass?"11":"7",error));
        World* preview=create<World>(MemTag::Scene,rig.assets,rig.host,"terrain-editor",64,0);
        ScriptHost* moduleHost=nullptr;
        NX_EXPECT(preview!=nullptr);
        if(!preview)break;
        preview->space().init(&rig.solids);
        const bool started=startStudioTerrainPreview(rig.services,*preview,doc,0,1,moduleHost,error);
        if(!started)NX_ERROR("Terrain preview initialization: %s",error.c_str());
        NX_EXPECT(started&&rig.services.world==&gameplay&&moduleHost==&rig.host);
        if(started)
        {
            auto& space=preview->space();
            space.streamEditorLand({0,0,0});NX_EXPECT(space.regions()>0);
            NX_EXPECT(fabsf(space.heightAt(13,7)-(pass?11.f:7.f))<0.01f);
            NX_EXPECT(space.heightAt(0,0)>(pass?12.9f:8.9f));
            space.streamEditorLand({2048,0,2048});
            NX_EXPECT(fabsf(space.heightAt(2048,2048)-(pass?11.f:7.f))<0.01f);
            NX_EXPECT(!preview->findNamed("Must not spawn")&&!gameplay.space().hasLand());
        }
        releaseStudioPlacementWorld(preview,moduleHost);
        NX_EXPECT(!preview&&!moduleHost&&!rig.host.findType(studioTerrainPreviewModule,"BP_NativeScreen"));
    }
    rig.services.world=nullptr;
}

NX_TEST(nativeSeededStreamTerrainBrushAndPicking)
{
    BlueprintDocument doc;doc.create();std::string error,source;
    bool ok=doc.addNode(0,"api:Space:Space::endlessLand:uint,float,float,float,uint",0,0,error)&&doc.connect(0,0,"then",1,"in",error)&&doc.setInputValue(0,1,"seed","12",error)&&doc.setInputValue(0,1,"spacing","2",error)&&doc.setInputValue(0,1,"height","0",error)&&doc.setInputValue(0,1,"roughness","0",error)&&doc.setInputValue(0,1,"reach","2",error)&&doc.appendTerrainBrush(0,1,1,0,0,8,3,"",error)&&doc.addNode(2,"render:space",0,0,error)&&doc.connect(2,0,"then",1,"in",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("Streamed terrain brush: %s",error.c_str());NX_EXPECT(false);return;}
    Rig rig;NX_EXPECT(rig.ok);if(!rig.ok)return;
    rig.platform.files["project/main/screen.json"]="{\"title\":\"Streamed brush\"}";rig.platform.files["project/main/main.as"]=source;
    if(!rig.screens.init(rig.services,"project","main")){NX_EXPECT(false);return;}
    rig.step(1);if(rig.screens.failed()||!rig.services.world){NX_EXPECT(false);return;}
    auto& space=rig.services.world->space();
    space.streamEditorLand({0,0,0});NX_EXPECT(space.streaming()&&space.regions()>0);
    const float raised=space.heightAt(0,0);NX_EXPECT(raised>2.9f);
    Vec3 hit;NX_EXPECT(space.pickEditorLand({0,20,0},{0,-1,0},100,hit)&&fabsf(hit.y-raised)<0.01f);
    NX_EXPECT(!space.pickEditorLand({0,20,0},{0,1,0},100,hit));
    space.streamEditorLand({2048,0,2048});space.streamEditorLand({0,0,0});
    NX_EXPECT(fabsf(space.heightAt(0,0)-raised)<0.01f);
}

NX_TEST(nativeEverydayMathAndTextNodesCompileInTheRealScriptEngine)
{
    size_t checked=0;
    for(const auto& spec:blueprintCatalogue())
    {
        const bool everyday=spec.id=="debug:print"||
            (spec.id.rfind("math:",0)==0&&spec.id!="math:orbit-position")||
            (spec.id.rfind("string:",0)==0&&spec.id!="string:format-int");
        if(!everyday)continue;
        ++checked;
        BlueprintDocument doc;doc.create();std::string error,source;
        bool ok=doc.addNode(0,spec.id,0,0,error);
        if(spec.pure)ok=ok&&doc.addNode(0,"var:set:"+spec.result,0,0,error)&&
            doc.connect(0,0,"then",2,"in",error)&&doc.connect(0,1,"result",2,"value",error);
        else ok=ok&&doc.connect(0,0,"then",1,"in",error);
        for(const auto& pin:spec.inputs)
        {
            if(pin.type=="exec")continue;
            const bool defaulted=std::any_of(spec.defaults.begin(),spec.defaults.end(),[&](const auto& d){return d.name==pin.name;});
            if(!defaulted)ok=ok&&doc.setInputValue(0,1,pin.name,pin.type=="string"?"12":"2",error);
        }
        ok=ok&&compileBlueprint(doc,source,error);
        Rig r;
        ok=ok&&r.ok&&compile(r.host,source.c_str());
        if(!ok)NX_ERROR("Node %s: %s\n%s",spec.id.c_str(),error.c_str(),source.c_str());
        NX_EXPECT(ok);
    }
    NX_EXPECT(checked==22);
}

NX_TEST(nativeEverydayMathAndTextNodesRun)
{
    // Square root of 16, turned into text, saved from On Enter.
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.addNode(0,"math:sqrt",0,0,error)&&doc.addNode(0,"cast:float:double",0,0,error)&&
        doc.addNode(0,"string:from-float",0,0,error)&&doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&
        doc.setInputValue(0,1,"a","16",error)&&doc.connect(0,1,"result",2,"a",error)&&
        doc.connect(0,2,"result",3,"value",error)&&doc.connect(0,0,"then",4,"in",error)&&
        doc.setInputValue(0,4,"key","root",error)&&doc.connect(0,3,"result",4,"value",error)&&
        compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/maths/screen.json"]="{\"title\":\"Maths\"}";
    r.platform.files["showcase/maths/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","maths")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("root","missing"),"4.00")==0);
}

NX_TEST(nativeAiNodesChooseByPriorityAndRespectCooldown)
{
    // On Enter: a target ahead is in view, so the second choice runs its cooldown, which saves "chase".
    BlueprintDocument doc;doc.create();std::string error,source;
    const bool ok=doc.addNode(0,"flow:priority",0,0,error)&&doc.addNode(0,"flow:cooldown",0,0,error)&&
        doc.addNode(0,"api:Save:Save::set:string,string",0,0,error)&&doc.addNode(0,"ai:in-view-cone",0,0,error)&&
        doc.connect(0,0,"then",1,"in",error)&&doc.connect(0,1,"second",2,"in",error)&&
        doc.connect(0,2,"body",3,"in",error)&&doc.connect(0,4,"result",1,"second",error)&&
        doc.setInputValue(0,2,"dt","0.5",error)&&doc.setInputValue(0,3,"key","ai",error)&&
        doc.setInputValue(0,3,"value","chase",error)&&compileBlueprint(doc,source,error);
    if(!ok){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;
    r.platform.files["showcase/ai/screen.json"]="{\"title\":\"AI\"}";
    r.platform.files["showcase/ai/main.as"]=source;
    if(!r.screens.init(r.services,"showcase","ai")){NX_EXPECT(false);return;}
    r.step(3);
    NX_EXPECT(!r.screens.failed()&&strcmp(r.save.get("ai","missing"),"chase")==0);
}

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(starterTemplatesRaiseNoXboxWarnings)
{
    for(const char* id:{"blank","first-person","third-person","cinematic","flight","rolling-ball","hud-health",
        "bouncing-sphere","redux-tiles","digger","lighting-lab","physics-playground","terrain-lab"})
    {
        BlueprintDocument doc;std::string error;
        const bool made=blueprintProjectTemplate(id,doc,error);
        NX_EXPECT(made);
        if(!made){NX_ERROR("%s: %s",id,error.c_str());continue;}
        for(const auto& finding:xboxCheckDocument(doc))
        {
            NX_ERROR("%s: %s",id,finding.text().c_str());
            NX_EXPECT(finding.severity==XboxFinding::Note);
        }
    }
}
#endif

#ifdef NX_DESKTOP_BLUEPRINT
NX_TEST(nativeMeterHudLabPlatesChangeBothBars)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
    BlueprintDocument doc;std::string error,source,bytes;
    if(!blueprintProjectTemplate("hud-lab",doc,error)||!compileBlueprint(doc,source,error)||!doc.serialize(bytes,error))
    {NX_ERROR("Meter HUD Lab: %s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error)&&blueprintStageTemplateMedia(r.platform,doc.assetRoot,"hud-lab",error));
    r.platform.files["project/main/screen.json"]="{\"title\":\"Meters\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(60);NX_EXPECT(!r.screens.failed()&&r.services.ui&&r.services.world);if(!r.services.ui||!r.services.world)return;
    auto* health=r.services.ui->find("healthBar");auto* stamina=r.services.ui->find("staminaBar");auto* ring=r.services.ui->find("staminaRing");
    NX_EXPECT(health&&stamina&&ring&&health->meter&&health->meter->hasTrail&&health->meter->hasLow&&ring->meter&&ring->meter->mode==UiMeter::Fill::Radial);
    if(!health||!stamina||!ring)return;
    auto& space=r.services.world->space();const auto hero=r.services.world->findNamed("Player");
    const auto stand=[&](float x,float z){auto* at=space.getSpatial(hero);if(at)at->place=Vec3(x,0.2f,z);r.step(10);};
    NX_EXPECT(health->value==1&&stamina->value==1);
    stand(0,-3.5f);NX_EXPECT(health->value==0.75f&&stamina->value==1);
    r.step(30);NX_EXPECT(health->value==0.75f); // standing still counts once
    stand(2.2f,-3.5f);NX_EXPECT(health->value==0.75f&&stamina->value==0.75f&&ring->value==0.75f);
    stand(-1.4f,3);NX_EXPECT(fabsf(health->value-0.65f)<0.001f&&fabsf(stamina->value-0.65f)<0.001f);
    stand(1.4f,3);NX_EXPECT(health->value==1&&stamina->value==1); // held at 100 percent
    BlueprintDocument restored;
    NX_EXPECT(blueprintExportPackage(r.platform,doc,"meters.bp.zip",error)&&blueprintImportPackage(r.platform,"meters.bp.zip",restored,error));
    NX_EXPECT(!r.screens.failed());
}
NX_TEST(nativeWidgetsFollowVariablesAndCanBeFetched)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
    BlueprintDocument doc;std::string error,source;
    if(!blueprintProjectTemplate("hud-lab",doc,error)){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    std::string page;for(const auto& g:doc.graphs)for(const auto& n:g.nodes)if(n.kind=="ui:load-asset")for(const auto& v:n.values)if(v.pin=="id")page=v.value;
    NX_EXPECT(doc.setVisualWidgetProperty(page,"staminaRing","bindTo","health",error));
    NX_EXPECT(doc.setVisualWidgetProperty(page,"staminaRing","bindMax","200",error));
    NX_EXPECT(!doc.setVisualWidgetProperty(page,"staminaRing","bindMax","0",error));
    for(auto& g:doc.graphs)if(g.name=="UpdateMeters")g.links.clear(); // the lab's own meter code would overwrite the ring
    size_t update=0;while(update<doc.graphs.size()&&doc.graphs[update].name!="update")++update;
    NX_EXPECT(update<doc.graphs.size()&&doc.addNode(update,"ui:widget",900,900,error));
    NX_EXPECT(doc.setInputValue(update,doc.graphs[update].nodes.size()-1,"id","healthBar",error));
    if(!compileBlueprint(doc,source,error)){NX_ERROR("%s",error.c_str());NX_EXPECT(false);return;}
    NX_EXPECT(source.find("bp_bind_widgets();")!=std::string::npos&&source.find("float(bp_var_health) / float(200")!=std::string::npos);
    NX_EXPECT(blueprintCreateAssetRoot(r.platform,doc.assetRoot,error)&&blueprintStageTemplateMedia(r.platform,doc.assetRoot,"hud-lab",error));
    r.platform.files["project/main/screen.json"]="{\"title\":\"Meters\"}";r.platform.files["project/main/main.as"]=source;
    if(!r.screens.init(r.services,"project","main")){NX_EXPECT(false);return;}
    r.step(60);NX_EXPECT(!r.screens.failed()&&r.services.ui);if(r.screens.failed()||!r.services.ui)return;
    const auto* ring=r.services.ui->find("staminaRing");
    NX_EXPECT(ring&&fabsf(ring->value-0.5f)<0.001f); // health is 100 of 200
    // A name the screen doesn't have is said plainly instead of compiling.
    NX_EXPECT(doc.setVisualWidgetProperty(page,"staminaRing","bindTo","mana",error));
    NX_EXPECT(!compileBlueprint(doc,source,error)&&error.find("mana")!=std::string::npos);
}
NX_TEST(nativeWidgetsCopyBetweenPagesAndKeepFreeNames)
{
    BlueprintDocument doc;std::string error,first,second,snippet,created;
    NX_EXPECT(doc.createVisualAsset("widget",first,error)&&doc.createVisualAsset("widget",second,error));
    const std::string piece=R"([{"id":"menu","column":[{"id":"go","button":"Go","click":"bp_fn_x","navDown":"stop"},{"id":"stop","button":"Stop"}]}])";
    NX_EXPECT(doc.pasteVisualWidget(first,"",piece,false,created,error)&&created=="menu");
    NX_EXPECT(doc.visualAsset(first)->source.find("bp_fn_x")==std::string::npos);
    NX_EXPECT(doc.pasteVisualWidget(first,"",piece,false,created,error)&&created=="menu-2");
    NX_EXPECT(doc.visualAsset(first)->source.find("\"stop-2\"")!=std::string::npos);
    NX_EXPECT(doc.copyVisualWidget(first,"go",snippet,error)&&doc.pasteVisualWidget(second,"",snippet,false,created,error)&&created=="go");
    // Onto a button means beside it, not inside it.
    NX_EXPECT(doc.pasteVisualWidget(second,"go",snippet,false,created,error)&&created=="go-2");
    NX_EXPECT(!doc.pasteVisualWidget(second,"",std::string(),false,created,error)&&!error.empty());
}
#endif

NX_TEST(nativeWidgetsHaveFontSettingsAndImportTrueType)
{
    Rig r;NX_EXPECT(r.ok);if(!r.ok)return;r.platform.workspaceFiles=true;
    BlueprintDocument doc;std::string error,page,created;
    NX_EXPECT(doc.createVisualAsset("widget",page,error));
    NX_EXPECT(doc.pasteVisualWidget(page,"",R"([{"id":"title","label":"Title"},{"id":"bar","progress":1}])",false,created,error));
    const std::pair<const char*,const char*> set[]={{"fontSize","40"},{"bold","true"},{"italic","true"},{"underline","true"},{"fontQuality","crisp"},{"renderSize","96"},{"supersample","4"},
        {"shadowColor","#00000080"},{"shadowX","-3"},{"shadowY","5"},{"outlineColor","#ff0000ff"},{"outlineWidth","2"},{"fontFile","engine:freesans.sfn"}};
    for(const auto& one:set)NX_EXPECT(doc.setVisualWidgetProperty(page,"title",one.first,one.second,error));
    NX_EXPECT(!doc.setVisualWidgetProperty(page,"title","fontSize","900",error));
    NX_EXPECT(!doc.setVisualWidgetProperty(page,"title","fontQuality","blurry",error));
    NX_EXPECT(!doc.setVisualWidgetProperty(page,"title","fontFile","title.ttf",error));
    NX_EXPECT(!doc.setVisualWidgetProperty(page,"title","supersample","8",error));
    NX_EXPECT(!doc.setVisualWidgetProperty(page,"bar","bold","true",error));
    std::string resolved;NX_EXPECT(doc.visualWidgetPage(page,resolved,error));
    NX_EXPECT(resolved.find("\"shadowX\"")!=std::string::npos&&resolved.find("\"bold\"")!=std::string::npos);
#ifdef NX_STUDIO_FONT_IMPORT
    NX_EXPECT(blueprintAssetImportPath("title.ttf")=="font/title.sfn");
    r.platform.files["own/junk.ttf"]="not a font at all";
    std::string root;NX_EXPECT(blueprintCreateAssetRoot(r.platform,root,error));
    NX_EXPECT(!blueprintImportAsset(r.platform,root,"Screen","junk.ttf",error)&&!error.empty());
    NX_EXPECT(r.platform.files.count("own/"+root+"/Screen/asset/font/junk.sfn")==0);
    // A real font, where the machine has one to hand.
    if(FILE* real=fopen("/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf","rb"))
    {
        std::string bytes;char block[4096];for(size_t n;(n=fread(block,1,sizeof(block),real))>0;)bytes.append(block,n);fclose(real);
        r.platform.files["own/serif.ttf"]=bytes;
        NX_EXPECT(blueprintImportAsset(r.platform,root,"Screen","serif.ttf",error));
        const auto made=r.platform.files["own/"+root+"/Screen/asset/font/serif.sfn"];
        FontData font{};FontImage image;
        NX_EXPECT(!made.empty()&&renderFont(reinterpret_cast<const u8*>(made.data()),made.size(),32,font,image,3));
    }
#endif
}
