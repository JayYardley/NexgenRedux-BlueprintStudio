#include "studio_models_embedded.h"
#ifdef NX_STUDIO_FONT_IMPORT
#include "tools/blueprint/font_import.h"
#endif
#include "tools/blueprint/native_assets.h"
#include "tools/blueprint/native_compile.h"
#include "tools/blueprint/native_import.h"
#include "platform/platform.h"
#include "base/json_tree.h"
#include "base/json_value.h"
#include "assets/decode.h"
#include "assets/bitmap_font.h"
#include "formats/formats.h"
#include "audio/audio.h"
#include "audio/decoder.h"
#include <limits>
#include <unordered_set>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <ctime>

namespace nx
{
#include "tools/blueprint/hud_textures.inc"
    namespace
    {
        constexpr size_t kMaxFiles=4096,kMaxFile=64*1024*1024,kMaxTotal=256*1024*1024;
#include "tools/blueprint/studio_reference_catalog.inc"
        bool referenceId(const std::string& id)
        {
            for(const char* known:studioReferenceIds)if(id==known)return true;
            return false;
        }
        // A scoped owner for native engine handles. No additional standard-library
        // dependencies; all early exits still return allocations to the native pool.
        template<class T,void (*Release)(T*)> class AudioOwner
        {
            T* m_value;
        public:
            explicit AudioOwner(T* value):m_value(value){}
            ~AudioOwner(){if(m_value)Release(m_value);}
            AudioOwner(const AudioOwner&)=delete;
            AudioOwner& operator=(const AudioOwner&)=delete;
            T* get()const{return m_value;}
            T* operator->()const{return m_value;}
            T& operator*()const{return *m_value;}
            explicit operator bool()const{return m_value!=nullptr;}
        };
        // Nine significant decimal digits round-trip binary32. Construct the
        // decimal directly, so neither C++ streams nor the C locale are needed.
        std::string audioFloatText(float value)
        {
            if(value==0)return "0";
            const bool negative=value<0;
            double scaled=std::abs(static_cast<double>(value));int exponent=0;
            while(scaled>=10){scaled/=10;++exponent;}
            while(scaled<1){scaled*=10;--exponent;}
            unsigned mantissa=static_cast<unsigned>(std::round(scaled*100000000.0));
            if(mantissa==1000000000u){mantissa=100000000u;++exponent;}
            std::string digits=std::to_string(mantissa);
            while(digits.size()>1&&digits.back()=='0')digits.pop_back();
            std::string result=negative?"-":"";
            const int point=exponent+1;
            if(point>0&&point<=9)
            {
                const auto pos=static_cast<size_t>(point);
                if(pos>=digits.size())result+=digits+std::string(pos-digits.size(),'0');
                else result+=digits.substr(0,pos)+"."+digits.substr(pos);
            }
            else if(point<=0&&point>=-5)result+="0."+std::string(static_cast<size_t>(-point),'0')+digits;
            else
            {
                result+=digits.substr(0,1);
                if(digits.size()>1)result+="."+digits.substr(1);
                result+="e"+std::to_string(exponent);
            }
            return result;
        }
        bool folderId(const std::string& s)
        {return s=="Screen"||blueprintAssetName(s,true);}
        bool directoryRoot(const std::string& s)
        {return blueprintAssetRoot(s)||(s.rfind("bp-",0)==0&&s.size()<=32&&s.size()>3&&s.find_first_not_of("0123456789-",3)==std::string::npos);}
        bool ensure(Platform& p,const std::string& path)
        {return p.createOwnFolder(path.c_str())||p.fileTime(("own/"+path).c_str())!=0;}
        bool children(Platform& p,const std::string& path,bool folders,std::vector<std::string>& names)
        {
            struct Context {std::vector<std::string>& names;bool overflow=false;} ctx{names};
            p.list(path.c_str(),folders,[](const char* name,void* user)
            {
                auto& c=*static_cast<Context*>(user);
                if(c.names.size()>=kMaxFiles)c.overflow=true;
                else c.names.emplace_back(name);
            },&ctx);
            std::sort(names.begin(),names.end());names.erase(std::unique(names.begin(),names.end()),names.end());
            return !ctx.overflow;
        }
        bool collect(Platform& p,const std::string& base,const std::string& rel,unsigned depth,size_t& directories,std::vector<std::string>& result,std::string& error,bool skipCookReadme=false)
        {
            if(depth>4||rel.size()>80||++directories>1024){error="Asset folder count, nesting or path limit exceeded.";return false;}
            std::vector<std::string> files,folders;
            const auto path=base+(rel.empty()?"":"/"+rel);
            if(!children(p,path,false,files)||!children(p,path,true,folders)){error="Too many assets.";return false;}
            for(const auto& file:files)
            {
                if(skipCookReadme&&rel.empty()&&file=="README.md")continue;
                if(!blueprintAssetName(file)||result.size()>=kMaxFiles){error="Invalid or excessive asset names in "+path;return false;}
                const auto relative=rel.empty()?file:rel+"/"+file;
                if(relative.size()>90){error="Asset path is too long: "+relative;return false;}
                result.push_back(relative);
            }
            for(const auto& folder:folders)
            {
                if(!blueprintAssetName(folder,true)){error="Invalid asset folder: "+folder;return false;}
                if(!collect(p,base,rel.empty()?folder:rel+"/"+folder,depth+1,directories,result,error))return false;
            }
            return true;
        }
        bool copy(Platform& p,const std::string& from,const std::string& to,size_t& total,std::string& error)
        {
            if(p.fileTime(to.c_str())){error="Asset already exists: "+to;return false;}
            FileData data;
            if(!p.readFile(from.c_str(),data,MemTag::General)||data.size>kMaxFile||data.size>kMaxTotal-total)
            {error="Cannot read asset or asset size limit exceeded: "+from;return false;}
            total+=data.size;
            if(!p.writeFile(to.c_str(),data.data,data.size)){error="Cannot write "+to;return false;}
            FileData check;
            if(!p.readFile(to.c_str(),check,MemTag::General)||check.size!=data.size||std::memcmp(check.data,data.data,data.size)!=0)
            {error="Asset copy verification failed: "+to;return false;}
            return true;
        }
        bool copyShared(Platform& p,const std::string& source,const std::string& destination,const std::vector<std::string>& files,size_t& total,std::string& error)
        {
            if(files.empty())return true;
            const auto dest=destination+"/_global";
            const auto base="own/"+source+(p.fileTime(("own/"+source+"/shared").c_str())?"/shared/":"/_global/");
            if(!ensure(p,dest)){error="Cannot create shared asset directory.";return false;}
            for(const auto& file:files)
            {
                for(size_t at=file.find('/');at!=std::string::npos;at=file.find('/',at+1))
                    if(!ensure(p,dest+"/"+file.substr(0,at))){error="Cannot create shared asset subfolder.";return false;}
                if(!copy(p,base+file,"own/"+dest+"/"+file,total,error))return false;
            }
            return true;
        }
    }
    static bool dryToneWave(const BlueprintTone& t,std::string& wav,std::string& error)
    {
        const auto between=[](float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
        if(t.wave>4||(t.rate!=11025&&t.rate!=22050&&t.rate!=44100&&t.rate!=48000)||
            !between(t.seconds,0.05f,4.f)||!between(t.frequency,20,4000)||!between(t.endFrequency,20,4000)||
            !between(t.amplitude,0,1)||!between(t.attack,0,0.33f)||!between(t.decay,0,0.33f)||
            !between(t.sustain,0,1)||!between(t.release,0,0.33f))
        {error="Invalid tone settings.";return false;}
        const unsigned frames=static_cast<unsigned>(std::round(t.seconds*t.rate));
        std::string result;
        result.reserve(44+frames*2);
        const auto u16le=[&](unsigned v){result+=static_cast<char>(v&255);result+=static_cast<char>((v>>8)&255);};
        const auto u32le=[&](unsigned v){u16le(v);u16le(v>>16);};
        result+="RIFF";u32le(36+frames*2);result+="WAVEfmt ";u32le(16);
        u16le(1);u16le(1);u32le(t.rate);u32le(t.rate*2);u16le(2);u16le(16);
        result+="data";u32le(frames*2);
        constexpr double tau=6.2831853071795864769;
        double phase=0;unsigned rng=0x18374651u;
        for(unsigned i=0;i<frames;++i)
        {
            const float time=static_cast<float>(i)/static_cast<float>(frames-1);
            float envelope=t.sustain;
            if(t.attack>0&&time<t.attack)envelope=time/t.attack;
            else if(t.decay>0&&time<t.attack+t.decay)
                envelope=1-(1-t.sustain)*(time-t.attack)/t.decay;
            else if(t.release>0&&time>1-t.release)envelope=t.sustain*(1-time)/t.release;
            // Even zero attack/release settings get a short de-click ramp.
            const float ramp=std::min(1.f,std::min(static_cast<float>(i),static_cast<float>(frames-1-i))/(t.rate*0.003f));
            float sample=0;
            switch(t.wave)
            {
                case 0: sample=static_cast<float>(std::sin(tau*phase));break;
                case 1: sample=static_cast<float>(1-4*std::abs(phase-0.5));break;
                case 2: sample=static_cast<float>(2*phase-1);break;
                case 3: sample=phase<0.5?1.f:-1.f;break;
                case 4: rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
                    sample=static_cast<float>(rng>>8)/8388607.5f-1.f;break;
            }
            const int value=static_cast<int>(std::round(std::clamp(sample*envelope*ramp*t.amplitude,-1.f,1.f)*32767));
            u16le(static_cast<unsigned>(value));
            phase+=(t.frequency+(t.endFrequency-t.frequency)*time)/t.rate;
            phase-=std::floor(phase);
        }
        wav.swap(result);error.clear();return true;
    }
    namespace
    {
        struct ToneField {const char* name;float BlueprintTone::*field;float lo,hi;};
        constexpr ToneField toneFields[]={
            {"seconds",&BlueprintTone::seconds,0.05f,4},{"frequency",&BlueprintTone::frequency,20,4000},
            {"endFrequency",&BlueprintTone::endFrequency,20,4000},{"amplitude",&BlueprintTone::amplitude,0,1},
            {"attack",&BlueprintTone::attack,0,0.33f},{"decay",&BlueprintTone::decay,0,0.33f},
            {"sustain",&BlueprintTone::sustain,0,1},{"release",&BlueprintTone::release,0,0.33f},
            {"tail",&BlueprintTone::tail,0,2}
        };
        constexpr ToneField rightFields[]={
            {"rightFrequency",&BlueprintTone::rightFrequency,20,4000},{"rightEndFrequency",&BlueprintTone::rightEndFrequency,20,4000},
            {"rightAmplitude",&BlueprintTone::rightAmplitude,0,1},{"rightAttack",&BlueprintTone::rightAttack,0,0.33f},
            {"rightDecay",&BlueprintTone::rightDecay,0,0.33f},{"rightSustain",&BlueprintTone::rightSustain,0,1},{"rightRelease",&BlueprintTone::rightRelease,0,0.33f}
        };
        bool toneValid(const BlueprintTone& t,std::string& error)
        {
            const auto valid=[](double v,double lo,double hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
            if(t.wave>4||t.rightWave>4||(t.channels!=1&&t.channels!=2)||
                (t.rate!=11025&&t.rate!=22050&&t.rate!=44100&&t.rate!=48000))
            {error="Invalid waveform, channel count or sample rate.";return false;}
            for(const auto& f:toneFields)if(!valid(t.*f.field,f.lo,f.hi))
            {error="Invalid tone parameter: "+std::string(f.name);return false;}
            for(const auto& f:rightFields)if(!valid(t.*f.field,f.lo,f.hi))
            {error="Invalid right oscillator parameter: "+std::string(f.name);return false;}
            for(const auto& f:blueprintEffectControls)if(!valid(t.effects.*f.field,f.lo,f.hi))
            {error="Invalid effect parameter: "+std::string(f.name);return false;}
            return true;
        }
        bool newToneAsset(Platform& p,const std::string& root,const std::string& screen,const std::string& suffix,
            const std::string& bytes,std::string& relative,std::string& error)
        {
            if(!blueprintAssetRoot(root)){error="Invalid project asset root.";return false;}
            if(!blueprintEnsureAssetFolder(p,root,screen,error))return false;
            const auto folder=root+"/"+screen+"/asset/sound";
            if(!ensure(p,folder)){error="Cannot create sound folder.";return false;}
            for(unsigned i=1;i<=4096;++i)
            {
                const auto name="synth-"+std::to_string(i)+suffix,path="own/"+folder+"/"+name;
                if(p.fileTime(path.c_str()))continue;
                if(!p.writeFile(path.c_str(),bytes.data(),bytes.size())){error="Cannot write audio asset.";return false;}
                FileData check;
                if(!p.readFile(path.c_str(),check,MemTag::General)||check.size!=bytes.size()||
                    std::memcmp(check.data,bytes.data(),bytes.size())!=0)
                {error="Audio asset verification failed.";return false;}
                relative="sound/"+name;error.clear();return true;
            }
            error="No unused audio asset name.";return false;
        }
    }
    std::vector<u8> blueprintGlyphStarter()
    {
        std::vector<u8> rows(95*8,0);
        constexpr char chars[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ!?.,:-+/_()=";
        constexpr const char* shapes[]={"0e11191513110e","0406040404040e","0e11100804021f","0f10080e10100f","080c0a091f0808","1f010f1010110e","0e010f1111110e","1f100804020202","0e11110e11110e","0e1111111e100e","0e11111f111111","1e11111e11111e","0e11010101110e","1e11111111111e","1f01010f01011f","1f01010f010101","0e11011d11110e","1111111f111111","0e04040404040e","1c080808090906","11110907091111","0101010101011f","111b1515111111","11131519111111","0e11111111110e","1e11111e010101","0e11111115190e","1e11111e091111","0e11010e10110e","1f040404040404","1111111111110e","11111111110a04","11111115151b11","11110a040a1111","11110a04040404","1f10080402011f","04040404040004","0e111008040004","00000000000004","00000000000402","00040000040000","0000001f000000","0004041f040400","10100804020101","0000000000001f","08040202020408","02040808080402","00001f001f0000"};
        const auto hex=[](char ch){return static_cast<unsigned>(ch<='9'?ch-'0':ch-'a'+10);};
        for(size_t i=0;i<sizeof(chars)-1;++i)
        {
            const unsigned code=static_cast<unsigned char>(chars[i]);
            for(size_t y=0;y<7;++y)
            {
                const auto v=static_cast<u8>((hex(shapes[i][y*2])*16+hex(shapes[i][y*2+1]))<<1);
                rows[(code-32)*8+y]=v;
                if(code>='A'&&code<='Z')rows[(code+32-32)*8+y]=v;
            }
        }
        return rows;
    }
    bool blueprintSaveGlyphFont(Platform& p,const std::string& root,const std::vector<u8>& rows,
        std::string& relative,std::string& error)
    {
        if(rows.size()!=95*8||!blueprintAssetRoot(root)||!p.fileTime(("own/"+root).c_str()))
        {error="Invalid glyph draft or missing project asset root.";return false;}
        if(std::none_of(rows.begin()+8,rows.end(),[](u8 row){return row!=0;}))
        {error="Draw at least one printable glyph.";return false;}
        if(!ensure(p,root+"/_global")||!ensure(p,root+"/_global/font"))
        {error="Cannot create project font folder.";return false;}
        constexpr u32 width=256,height=64;
        std::vector<u8> rgba(width*height*4,0);
        for(unsigned i=0;i<95;++i)for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x)
        {
            const auto at=((1+(i/16)*10+y)*width+1+(i%16)*10+x)*4;
            rgba[at]=rgba[at+1]=rgba[at+2]=255;
            rgba[at+3]=(rows[i*8+y]&(1u<<x))?255:0;
        }
        size_t pngSize=0;AudioOwner<u8,freeImage> png(encodePng(rgba.data(),width,height,pngSize));
        if(!png||!pngSize){error="Cannot encode glyph atlas.";return false;}
        const auto folder="own/"+root+"/_global/font/";
        for(unsigned n=1;n<=4096;++n)
        {
            const auto stem="glyph-"+std::to_string(n),atlas=stem+".png",descriptor=stem+".fnt";
            const auto imagePath=folder+atlas,fontPath=folder+descriptor;
            if(p.fileTime(imagePath.c_str())||p.fileTime(fontPath.c_str()))continue;
            std::string bytes="info face=\"Studio pixel font\" size=8\ncommon lineHeight=10 base=8 scaleW=256 scaleH=64 pages=1 packed=0\npage id=0 file=\""+atlas+"\"\nchars count=95\n";
            for(unsigned i=0;i<95;++i)
                bytes+="char id="+std::to_string(i+32)+" x="+std::to_string(1+(i%16)*10)+" y="+std::to_string(1+(i/16)*10)+
                    " width="+(i==0?std::string("0"):std::string("8"))+" height="+(i==0?std::string("0"):std::string("8"))+
                    " xoffset=0 yoffset=0 xadvance="+(i==0?std::string("4"):std::string("9"))+" page=0 chnl=15\n";
            const auto verified=[&](const std::string& path,const void* data,size_t size)
            {
                if(!p.writeFile(path.c_str(),data,size))return false;
                FileData check;return p.readFile(path.c_str(),check,MemTag::General)&&check.size==size&&std::memcmp(check.data,data,size)==0;
            };
            // Publish the descriptor last; a failed atlas is never advertised as a font.
            if(!verified(imagePath,png.get(),pngSize)||!verified(fontPath,bytes.data(),bytes.size()))
            {error="Cannot write and verify font assets.";return false;}
            relative="font/"+descriptor;error.clear();return true;
        }
        error="No unused pixel font name.";return false;
    }
    bool blueprintSfxPreset(unsigned index,BlueprintTone& tone)
    {
        struct Preset {unsigned wave;float start,end,seconds,gain,lowPass;};
        constexpr Preset presets[]={
            {3,260,720,0.18f,0.60f,20000},{3,420,70,0.35f,0.65f,1800},
            {4,110,40,0.18f,0.75f,400},{4,120,70,0.07f,0.50f,2200},
            {1,180,120,0.05f,0.50f,20000},{0,880,880,0.05f,0.60f,20000},
            {3,660,990,0.09f,0.50f,20000},{0,300,900,0.08f,0.65f,20000}};
        if(index>=sizeof(presets)/sizeof(presets[0]))return false;
        const auto& v=presets[index];BlueprintTone t;
        t.rate=22050;t.wave=v.wave;t.frequency=v.start;t.endFrequency=v.end;t.seconds=v.seconds;t.amplitude=v.gain;
        t.attack=0.025f;t.decay=0.33f;t.sustain=0.15f;t.release=0.33f;t.tail=0;t.effects.lowPass=v.lowPass;
        tone=t;return true;
    }
    // Input is interleaved stereo at the original mix rate, in signed PCM units.
    static bool renderAudio(const BlueprintTone& t,std::vector<float>& stereo,std::string& wav,std::string& error)
    {
        BusEffects processor;processor.set(t.effects,0);
        const auto& fx=t.effects;
        // Isolated copies: never change the live mixer's bus or its effect state.
        AudioOwner<ReverbMemory,destroyReverbMemory> reverb(fx.reverb>0?createReverbMemory():nullptr);
        AudioOwner<EchoMemory,destroyEchoMemory> echo(fx.echo>0?createEchoMemory():nullptr);
        AudioOwner<WaverMemory,destroyWaverMemory> waver((fx.chorus>0||fx.flanger>0)?createWaverMemory():nullptr);
        if((fx.reverb>0&&!reverb)||(fx.echo>0&&!echo)||((fx.chorus>0||fx.flanger>0)&&!waver))
        {error="Not enough memory for audio effects.";return false;}
        processor.giveReverb(reverb.get());processor.giveEcho(echo.get());processor.giveWaver(waver.get());

        const unsigned inputFrames=static_cast<unsigned>(stereo.size()/2);
        const unsigned tailFrames=(fx.reverb>0||fx.echo>0||fx.chorus>0||fx.flanger>0)?
            static_cast<unsigned>(std::round(t.tail*kMixRate)):0;
        const unsigned total=inputFrames+tailFrames;
        stereo.resize(static_cast<size_t>(total)*2,0);
        for(unsigned at=0;at<total;at+=256)
            processor.process(stereo.data()+2*at,std::min(256u,total-at));
        const unsigned frames=static_cast<unsigned>(std::round(static_cast<double>(total)*t.rate/kMixRate));
        const unsigned payload=frames*2*t.channels;
        std::string result;result.reserve(44+payload);
        const auto le16=[&](unsigned v){result+=static_cast<char>(v&255);result+=static_cast<char>((v>>8)&255);};
        const auto le32=[&](unsigned v){le16(v);le16(v>>16);};
        result+="RIFF";le32(36+payload);result+="WAVEfmt ";le32(16);
        le16(1);le16(t.channels);le32(t.rate);le32(t.rate*2*t.channels);le16(2*t.channels);le16(16);
        result+="data";le32(payload);
        // The native effect unit runs at 48 kHz. Average the covered source
        // sample intervals when reducing rate; no claim of studio-grade resampling.
        const double stride=static_cast<double>(kMixRate)/t.rate;
        for(unsigned i=0;i<frames;++i)
        {
            const double start=i*stride,end=std::min(static_cast<double>(total),(i+1)*stride);
            float sums[2]={};
            for(unsigned j=static_cast<unsigned>(start);j<total&&j<end;++j)
            {
                const float weight=static_cast<float>(std::min(end,static_cast<double>(j+1))-std::max(start,static_cast<double>(j)));
                sums[0]+=stereo[2*j]*weight;sums[1]+=stereo[2*j+1]*weight;
            }
            const float scale=static_cast<float>(1.0/std::max(0.001,end-start))*
                std::min(1.f,static_cast<float>(frames-1-i)/(t.rate*0.01f));
            for(unsigned ch=0;ch<t.channels;++ch)
            {
                float v=(t.channels==1?(sums[0]+sums[1])*0.5f:sums[ch])*scale;
                if(!std::isfinite(v)){error="Non-finite audio effect result.";return false;}
                le16(static_cast<unsigned>(static_cast<int>(std::round(std::clamp(v,-32767.f,32767.f)))));
            }
        }
        wav.swap(result);error.clear();return true;

    }
    bool blueprintToneWave(const BlueprintTone& t,std::string& wav,std::string& error)
    {
        if(!toneValid(t,error))return false;
        BusEffects processor;processor.set(t.effects,0);
        if(!processor.busy()&&t.channels==1)return dryToneWave(t,wav,error);
        BlueprintTone dry=t;dry.rate=kMixRate;
        std::string pcm;
        if(!dryToneWave(dry,pcm,error))return false;
        std::string rightPcm;
        if(t.channels==2&&t.independentStereo)
        {
            dry.wave=t.rightWave;dry.frequency=t.rightFrequency;dry.endFrequency=t.rightEndFrequency;
            dry.amplitude=t.rightAmplitude;dry.attack=t.rightAttack;dry.decay=t.rightDecay;
            dry.sustain=t.rightSustain;dry.release=t.rightRelease;
            if(!dryToneWave(dry,rightPcm,error)||rightPcm.size()!=pcm.size())return false;
        }
        const unsigned inputFrames=static_cast<unsigned>((pcm.size()-44)/2);
        std::vector<float> stereo(static_cast<size_t>(inputFrames)*2);
        for(unsigned i=0;i<inputFrames;++i)
        {
            const unsigned v=static_cast<unsigned char>(pcm[44+2*i])|
                (static_cast<unsigned>(static_cast<unsigned char>(pcm[45+2*i]))<<8);
            stereo[2*i]=stereo[2*i+1]=static_cast<float>(v>=32768?static_cast<int>(v)-65536:static_cast<int>(v));
            if(!rightPcm.empty())
            {
                const unsigned rv=static_cast<unsigned char>(rightPcm[44+2*i])|
                    (static_cast<unsigned>(static_cast<unsigned char>(rightPcm[45+2*i]))<<8);
                stereo[2*i+1]=static_cast<float>(rv>=32768?static_cast<int>(rv)-65536:static_cast<int>(rv));
            }
        }
        return renderAudio(t,stereo,wav,error);
    }
    bool blueprintAudioGraph(const BlueprintTone& tone,bool stream,BlueprintDocument& document,std::string& error)
    {
        if(!toneValid(tone,error))return false;
        const bool independent=tone.channels==2&&tone.independentStereo;
        if(tone.wave==4||(independent&&tone.rightWave==4))
        {error="Graph templates support sine, triangle, saw and square; bake noise as WAV.";return false;}
        BlueprintDocument candidate;candidate.create();
        candidate.name=stream?"Streaming oscillator":"Sample synthesis";
        bool ok=true;
        const auto add=[&](size_t g,const char* kind,float x,float y)
        {const auto n=candidate.graphs[g].nodes.size();ok=ok&&candidate.addNode(g,kind,x,y,error);return n;};
        const auto variable=[&](size_t g,const char* name,bool setter,float x,float y)
        {const auto n=candidate.graphs[g].nodes.size();ok=ok&&candidate.addVariableNode(g,name,false,setter,x,y,error);return n;};
        const auto wire=[&](size_t g,size_t from,const char* out,size_t to,const char* in)
        {ok=ok&&candidate.connect(g,from,out,to,in,error);};
        const auto input=[&](size_t g,size_t n,const char* pin,const std::string& value)
        {ok=ok&&candidate.setInputValue(g,n,pin,value,error);};
        const auto number=[](float v){return audioFloatText(v);};
        constexpr unsigned shapes[]={0,3,2,1}; // editor's wave order differs from the script helper.
        if(stream)
        {
            ok=candidate.editVariableDeclaration("Screen","field stream:AudioStream@",error)&&
                candidate.editVariableDeclaration("Screen","field scratch:array<float>",error)&&
                candidate.editVariableDeclaration("Screen","field phase:float=0",error)&&
                candidate.editVariableDeclaration("Screen","field rightPhase:float=0",error);
            const auto create=add(0,"api:AudioStream:AudioStream:uint,uint,float",300,60);
            const auto keep=variable(0,"stream",true,680,60);
            const auto play=add(0,"api:AudioStream:play:AudioStream@,float,float",1080,60);
            input(0,create,"rate",std::to_string(tone.rate));input(0,create,"channels",std::to_string(tone.channels));input(0,create,"seconds","0.12");
            wire(0,0,"then",create,"in");wire(0,create,"then",keep,"in");wire(0,create,"result",keep,"value");
            wire(0,keep,"then",play,"in");wire(0,create,"result",play,"target");
            const auto handle=variable(1,"stream",false,24,200),scratch=variable(1,"scratch",false,24,300);
            const auto phase=variable(1,"phase",false,24,400),right=variable(1,"rightPhase",false,24,500);
            const auto fill=add(1,"audio:stream-stereo",420,60);
            wire(1,0,"then",fill,"in");wire(1,handle,"value",fill,"stream");wire(1,scratch,"value",fill,"scratch");
            wire(1,phase,"value",fill,"phase");wire(1,right,"value",fill,"rightPhase");
            input(1,fill,"shape",std::to_string(shapes[tone.wave]));
            input(1,fill,"rightShape",std::to_string(shapes[independent?tone.rightWave:tone.wave]));
            input(1,fill,"frequency",number(tone.frequency));input(1,fill,"rightFrequency",number(independent?tone.rightFrequency:tone.frequency));
            input(1,fill,"gain",number(tone.amplitude));input(1,fill,"rightGain",number(independent?tone.rightAmplitude:tone.amplitude));
            const auto savePhase=variable(1,"phase",true,960,60),saveRight=variable(1,"rightPhase",true,1270,60);
            wire(1,fill,"then",savePhase,"in");wire(1,fill,"nextPhase",savePhase,"value");
            wire(1,savePhase,"then",saveRight,"in");wire(1,fill,"nextRightPhase",saveRight,"value");
        }
        else
        {
            const unsigned frames=static_cast<unsigned>(std::round(tone.seconds*tone.rate));
            const auto samples=add(0,"api:Samples:Samples:uint,uint,uint",300,60);
            input(0,samples,"frames",std::to_string(frames));input(0,samples,"rate",std::to_string(tone.rate));
            input(0,samples,"channels",std::to_string(tone.channels));wire(0,0,"then",samples,"in");
            const auto repeat=add(0,"repeat",700,60);input(0,repeat,"count",std::to_string((frames+4095)/4096));
            wire(0,samples,"then",repeat,"in");
            const auto cast=add(0,"cast:int:uint",700,260),offset=add(0,"multiply:uint",1000,260);
            wire(0,repeat,"index",cast,"a");wire(0,cast,"result",offset,"a");input(0,offset,"b","4096");
            size_t previous=repeat;
            for(unsigned ch=0;ch<tone.channels;++ch)
            {
                const bool right=ch==1&&independent;
                const auto render=add(0,"audio:render-channel",1400.f+static_cast<float>(ch)*530.f,60);
                wire(0,previous,previous==repeat?"body":"then",render,"in");wire(0,samples,"result",render,"samples");wire(0,offset,"result",render,"start");
                input(0,render,"channel",std::to_string(ch));input(0,render,"shape",std::to_string(shapes[right?tone.rightWave:tone.wave]));
                input(0,render,"frequency",number(right?tone.rightFrequency:tone.frequency));input(0,render,"endFrequency",number(right?tone.rightEndFrequency:tone.endFrequency));
                input(0,render,"gain",number(right?tone.rightAmplitude:tone.amplitude));input(0,render,"attack",number(right?tone.rightAttack:tone.attack));
                input(0,render,"decay",number(right?tone.rightDecay:tone.decay));input(0,render,"sustain",number(right?tone.rightSustain:tone.sustain));input(0,render,"release",number(right?tone.rightRelease:tone.release));
                previous=render;
            }
            const auto play=add(0,"api:Samples:play:Samples@,float,float,float,bool",1400,480);
            wire(0,repeat,"then",play,"in");wire(0,samples,"result",play,"target");
        }
        std::string script;
        if(!ok||!compileBlueprint(candidate,script,error))return false;
        document=std::move(candidate);error.clear();return true;
    }
    static bool buildProjectTemplate(const std::string& id,BlueprintDocument& document,std::string& error)
    {
        BlueprintDocument candidate;candidate.create();
        if(id=="blank"){document=std::move(candidate);error.clear();return true;}
        if(id=="digger")
        {
            static constexpr char script[]=
#include "tools/blueprint/redux_digger.inc"
            ;
            if(!importBlueprintScreen(script,candidate,error))return false;
            candidate.name="Digger (editable adaptation)";
            for(size_t i=0;i<candidate.graphs.size();++i)
            {
                const auto& graph=candidate.graphs[i];std::vector<size_t> nodes;
                for(size_t n=0;n<graph.nodes.size();++n)nodes.push_back(n);
                if(!nodes.empty()&&!candidate.addComment(i,nodes,"DIGGER | "+graph.name,error))return false;
            }
            document=std::move(candidate);return true;
        }
        if(id=="redux-tiles")
        {
            static constexpr char script[]=
#include "tools/blueprint/redux_tiles.inc"
            ;
            if(!importBlueprintScreen(script,candidate,error))return false;
            candidate.name="Redux Tiles (editable)";
            const char* notes[]={"START | Loads the tilemap and fonts.","PAINT | D-pad moves the brush and paints tiles.","DRAW | Map, brush outline and button hints."};
            for(size_t i=0;i<candidate.graphs.size();++i)
            {
                const auto& g=candidate.graphs[i];const char* note=g.name=="onEnter"?notes[0]:g.name=="update"?notes[1]:g.name=="draw"?notes[2]:g.name=="placeOf"?"HELPER | Tile position to world position.":nullptr;
                if(!note)continue;
                std::vector<size_t> nodes;for(size_t n=0;n<g.nodes.size();++n)nodes.push_back(n);
                if(!candidate.addComment(i,nodes,note,error))return false;
            }
            document=std::move(candidate);return true;
        }
        if(id=="bouncing-sphere")
        {
            static constexpr char project[]=
#include "tools/blueprint/bouncing_sphere.inc"
            ;
            if(!candidate.load(project,sizeof(project)-1,error))return false;
            // Preserve the historical fixture; extend only the new starter.
            bool ok=candidate.editVariableDeclaration("Screen","field ball:Entity@",error);
            const auto add=[&](size_t g,const char* kind,float x,float y)
            {const auto n=candidate.graphs[g].nodes.size();if(ok)ok=candidate.addNode(g,kind,x,y,error);return n;};
            const auto val=[&](size_t g,size_t n,const char* pin,const char* value){if(ok)ok=candidate.setInputValue(g,n,pin,value,error);};
            const auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){if(ok)ok=candidate.connect(g,a,out,b,in,error);};
            const auto chain=[&](size_t g,size_t a,size_t b){wire(g,a,"then",b,"in");};
            const auto variable=[&](size_t g,const char* name,bool set,float x,float y)
            {const auto n=candidate.graphs[g].nodes.size();if(ok)ok=candidate.addVariableNode(g,name,false,set,x,y,error);return n;};
            size_t tail=candidate.graphs[0].nodes.size()-1;
            const auto keepBall=variable(0,"ball",true,2120,60);
            chain(0,tail,keepBall);wire(0,2,"result",keepBall,"value");tail=keepBall;
            const auto sky=add(0,"api:Space:Space::sky:Color,Color",2480,60);
            chain(0,tail,sky);val(0,sky,"top","0.04,0.06,0.17,1");val(0,sky,"horizon","0.66,0.34,0.34,1");tail=sky;
            struct Accent{const char* name;const char* place;const char* size;const char* color;};
            constexpr Accent accents[]={
                {"Laboratory plinth","0,-0.65,0","8.4,0.3,8.4","0.11,0.18,0.25,1"},
                {"North edge","0,0.03,-3.8","7.6,0.04,0.12","0.12,0.75,0.9,1"},
                {"South edge","0,0.03,3.8","7.6,0.04,0.12","0.12,0.75,0.9,1"},
                {"West edge","-3.8,0.03,0","0.12,0.04,7.6","0.12,0.75,0.9,1"},
                {"East edge","3.8,0.03,0","0.12,0.04,7.6","0.12,0.75,0.9,1"},
                {"Drop pad","0,0.025,0","2.5,0.04,2.5","0.19,0.4,0.52,1"},
                {"Back measuring column","-2,2,-2","0.16,4,0.16","0.52,0.66,0.77,1"},
                {"Height mark 1","-1.72,1,-2","0.55,0.04,0.16","0.96,0.65,0.2,1"},
                {"Height mark 2","-1.72,2,-2","0.55,0.04,0.16","0.96,0.65,0.2,1"},
                {"Height mark 3","-1.72,3,-2","0.55,0.04,0.16","0.96,0.65,0.2,1"}};
            for(size_t i=0;i<sizeof(accents)/sizeof(accents[0]);++i)
            {
                const auto box=add(0,"spawn:box",2840+float(i)*360,60);
                chain(0,tail,box);tail=box;val(0,box,"name",accents[i].name);val(0,box,"place",accents[i].place);val(0,box,"size",accents[i].size);val(0,box,"color",accents[i].color);
            }
            // Reset without replacing the native body; the historic default
            // drop remains identical when no controls are pressed.
            const auto ball=variable(1,"ball",false,24,250),accept=add(1,"api:Input:Input::pressed:string",340,250),branch=add(1,"branch",340,60),reset=add(1,"api:Entity:set_place:Entity@,Vec3",700,60),stop=add(1,"api:Entity:set_motion:Entity@,Vec3",1060,60);
            val(1,accept,"action","accept");chain(1,0,branch);wire(1,accept,"result",branch,"condition");
            wire(1,branch,"true",reset,"in");wire(1,ball,"value",reset,"target");val(1,reset,"value","0,3.5,0");
            chain(1,reset,stop);wire(1,ball,"value",stop,"target");val(1,stop,"value","0,0,0");
            const auto alternate=add(1,"api:Input:Input::pressed:string",340,460),launch=add(1,"branch",1420,60),impulse=add(1,"api:Entity:push:Entity@,Vec3",1780,60);
            val(1,alternate,"action","alternate");wire(1,branch,"then",launch,"in");wire(1,alternate,"result",launch,"condition");
            wire(1,launch,"true",impulse,"in");wire(1,ball,"value",impulse,"target");val(1,impulse,"impulse","0,4,0");
            const auto canvas=add(2,"event:canvas",24,250),design=add(2,"api:Canvas:design:Canvas@,float,float",340,260);
            // The original draw entry already links to render:space. Insert
            // the virtual-canvas setup after rendering, before the HUD.
            chain(2,1,design);wire(2,canvas,"value",design,"target");val(2,design,"width","1280");val(2,design,"height","720");
            const auto readBall=variable(2,"ball",false,24,460),motion=add(2,"api:Entity:get_motion:Entity@",340,460),speed=add(2,"vec3:length",700,460),place=add(2,"api:Entity:get_place:Entity@",340,660),height=add(2,"vec3:y",700,660);
            wire(2,readBall,"value",motion,"target");wire(2,motion,"result",speed,"target");wire(2,readBall,"value",place,"target");wire(2,place,"result",height,"target");
            const auto font=add(2,"api:Assets:Assets::font:string,uint",700,60);chain(2,design,font);val(2,font,"name","engine:freesans.sfn");val(2,font,"size","22");
            size_t drawTail=font;
            const auto text=[&](const char* label,const char* x,const char* y)
            {
                const auto n=add(2,"api:Canvas:text:Canvas@,Font@,string,float,float,Color,Align",1060+float(candidate.graphs[2].nodes.size())*50,60);
                chain(2,drawTail,n);drawTail=n;wire(2,canvas,"value",n,"target");wire(2,font,"result",n,"font");val(2,n,"text",label);val(2,n,"x",x);val(2,n,"y",y);val(2,n,"color","0.92,0.96,1,1");return n;
            };
            text("BOUNCE LAB | Accept: reset drop / Alternate: upward impulse","28","24");
            text("HEIGHT (0-6 m)","28","62");text("SPEED (0-12 m/s)","28","112");
            const auto bar=[&](size_t sample,const char* upper,const char* y,const char* color,float nodeY)
            {
                const auto scale=add(2,"multiply:float",1060,nodeY),clamp=add(2,"api:Maths:clamp:float,float,float",1420,nodeY);
                wire(2,sample,"result",scale,"a");val(2,scale,"b",upper);wire(2,scale,"result",clamp,"value");val(2,clamp,"low","0");val(2,clamp,"high","240");
                const auto bg=add(2,"api:Canvas:rect:Canvas@,float,float,float,float,Color",1780,nodeY),fg=add(2,"api:Canvas:rect:Canvas@,float,float,float,float,Color",2140,nodeY);
                for(size_t n:{bg,fg}){chain(2,drawTail,n);drawTail=n;wire(2,canvas,"value",n,"target");val(2,n,"x","28");val(2,n,"y",y);val(2,n,"w","240");val(2,n,"h","12");val(2,n,"color",n==bg?"0.15,0.22,0.3,0.9":color);}
                wire(2,clamp,"result",fg,"w");
            };
            bar(height,"40","90","0.15,0.8,0.9,1",460);bar(speed,"20","140","1,0.65,0.2,1",660);
            for(size_t g=0;g<candidate.graphs.size()&&ok;++g)
            {
                std::vector<size_t> members;for(size_t n=0;n<candidate.graphs[g].nodes.size();++n)members.push_back(n);
                ok=candidate.addComment(g,members,g==0?"LAB | Spawn the original physics bodies and visual measurement rig.":g==1?"CONTROLS | Reset the drop or apply an upward impulse.":g==2?"TELEMETRY | Measure native position and velocity; display height and speed magnitude.":"LIFECYCLE | Native screen handles suspension and teardown.",error);
            }
            if(!ok)return false;
            std::string code,bytes;
            if(!compileBlueprint(candidate,code,error)||!candidate.serialize(bytes,error))return false;
            BlueprintDocument checked;if(!checked.load(bytes.data(),bytes.size(),error))return false;
            document=std::move(checked);return true;
        }
        if(id=="hud-health")
        {
            candidate.name="Segmented Health HUD";
            // The demo uses ordinary widget assets, callbacks and graph nodes.
            // Fixed pool: six health, four armour, four shield segments.
            std::string page=R"HUD([{"column":[{"label":"SEGMENTED HEALTH HUD","style":"heading","id":"title"},{"label":"Permanent health / temporary armour / shield","style":"small","id":"subtitle"},{"row":[)HUD";
            const char* groups[]={"health","armour","shield"};
            const char* styles[]={"healthSegment","armourSegment","shieldSegment"};
            const int counts[]={6,4,4},initial[]={150,75,50};
            for(unsigned g=0;g<3;++g)
            {
                if(g)page+=",";
                page+="{\"row\":[";
                for(int i=0;i<counts[g];++i)
                {
                    if(i)page+=",";
                    const int amount=std::max(0,std::min(25,initial[g]-i*25));
                    page+="{\"progress\":1,\"id\":\""+std::string(groups[g])+std::to_string(i)+
                        "\",\"style\":\""+styles[g]+"\",\"height\":18,\"grow\":"+std::to_string(amount)+
                        ",\"visible\":"+(amount?"true":"false")+"}";
                }
                page+="],\"id\":\""+std::string(groups[g])+"Group\",\"style\":\"plain\",\"padding\":0,\"gap\":2,\"height\":18,\"grow\":"+std::to_string(initial[g])+"}";
            }
            page+=R"HUD(],"style":"plain","id":"meter","padding":0,"gap":2,"height":20,"align":"center"},{"label":"Base health (capacity stays 150)","style":"small"},{"slider":150,"id":"healthInput","low":0,"high":150,"step":5,"height":48,"change":"bp_fn_HealthChanged"},{"label":"Temporary armour (capacity follows value)","style":"small"},{"slider":75,"id":"armourInput","low":0,"high":100,"step":5,"height":48,"change":"bp_fn_ArmourChanged"},{"label":"Temporary shield (capacity follows value)","style":"small"},{"slider":50,"id":"shieldInput","low":0,"high":100,"step":5,"height":48,"change":"bp_fn_ShieldChanged"},{"label":"Move the sliders with mouse or gamepad. Empty armour/shield frees space for base health.","wrap":true,"style":"small"}],"id":"hud","padding":20,"gap":8,"align":"stretch","grow":1}])HUD";
            const std::string theme=R"HUD({"styles":{"healthSegment":{"base":"plain","line":"#EEF2F7","track":"#303944","minWidth":0,"minHeight":0},"armourSegment":{"base":"plain","line":"#E9B849","track":"#523D19","minWidth":0,"minHeight":0},"shieldSegment":{"base":"plain","line":"#58B8E9","track":"#1B3C51","minWidth":0,"minHeight":0}}})HUD";
            if(!candidate.replaceVisualAssets({{"theme-1","theme","HUD colours",theme,{}},{"widget-2","widget","Segmented HUD",page,{"theme-1"}}},error)||
                !candidate.connectVisualWidget("Screen","widget-2",error))return false;
            bool ok=true;
            const auto add=[&](size_t g,const char* kind,float x,float y,const char* target="")
            {if(!ok)return size_t(0);const auto n=candidate.graphs[g].nodes.size();ok=candidate.addNode(g,kind,x,y,error,target);return n;};
            const auto val=[&](size_t g,size_t n,const char* pin,const std::string& value){if(ok)ok=candidate.setInputValue(g,n,pin,value,error);};
            const auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){if(ok)ok=candidate.connect(g,a,out,b,in,error);};
            const auto chain=[&](size_t g,size_t a,size_t b){wire(g,a,"then",b,"in");};
            const auto note=[&](size_t g,const char* title)
            {if(!ok)return;std::vector<size_t> nodes;for(size_t n=0;n<candidate.graphs[g].nodes.size();++n)nodes.push_back(n);ok=candidate.addComment(g,nodes,title,error);};
            const auto helper=[&](const char* name,bool temporary)
            {
                const size_t g=candidate.graphs.size();
                ok=ok&&candidate.addFunction(name,error)&&candidate.setFunctionSignature(g,{{"segment","Widget@"},{"amount","float"}},"void",error);
                if(!ok)return g;
                if(temporary)
                {
                    const auto weight=add(g,"api:Widget:set_grow:Widget@,float",320,60);
                    const auto visible=add(g,"api:Widget:set_visible:Widget@,bool",650,60);
                    const auto positive=add(g,"greater:float",320,280);
                    wire(g,0,"arg_amount",positive,"a");val(g,positive,"b","0");
                    chain(g,0,weight);chain(g,weight,visible);
                    wire(g,0,"arg_segment",weight,"target");wire(g,0,"arg_amount",weight,"value");
                    wire(g,0,"arg_segment",visible,"target");wire(g,positive,"result",visible,"value");
                    note(g,"TEMPORARY SLOT | Fills what is left. Hidden when empty.");
                }
                else
                {
                    const auto fraction=add(g,"divide:float",320,260);
                    const auto set=add(g,"api:Widget:set_value:Widget@,float",650,60);
                    wire(g,0,"arg_amount",fraction,"a");val(g,fraction,"b","25");
                    chain(g,0,set);wire(g,0,"arg_segment",set,"target");wire(g,fraction,"result",set,"value");
                    note(g,"PERMANENT SLOT | Health 0 to 25 becomes 0 to 1.");
                }
                return g;
            };
            helper("SetBaseSegment",false);helper("SetTemporarySegment",true);
            const char* callbacks[]={"HealthChanged","ArmourChanged","ShieldChanged"};
            for(unsigned group=0;group<3&&ok;++group)
            {
                size_t g=0;while(g<candidate.graphs.size()&&candidate.graphs[g].name!=callbacks[group])++g;
                if(g==candidate.graphs.size()){error="Missing HUD callback.";return false;}
                const auto amount=add(g,"api:Widget:get_value:Widget@",300,300);
                wire(g,0,"arg_widget",amount,"target");size_t tail=0;
                float x=600;
                if(group)
                {
                    const auto find=add(g,"api:Ui:Ui::find:string",x,60);val(g,find,"id",std::string(groups[group])+"Group");chain(g,tail,find);
                    const auto grow=add(g,"api:Widget:set_grow:Widget@,float",x+300,60);
                    const auto visible=add(g,"api:Widget:set_visible:Widget@,bool",x+600,60);
                    const auto positive=add(g,"greater:float",x+300,300);
                    wire(g,amount,"result",positive,"a");val(g,positive,"b","0");
                    chain(g,find,grow);chain(g,grow,visible);wire(g,find,"result",grow,"target");
                    wire(g,amount,"result",grow,"value");wire(g,find,"result",visible,"target");wire(g,positive,"result",visible,"value");
                    tail=visible;x+=930;
                }
                for(int i=0;i<counts[group]&&ok;++i,x+=660)
                {
                    const auto find=add(g,"api:Ui:Ui::find:string",x,60);
                    val(g,find,"id",std::string(groups[group])+std::to_string(i));chain(g,tail,find);
                    const auto sub=add(g,"subtract:float",x,300);
                    wire(g,amount,"result",sub,"a");val(g,sub,"b",std::to_string(i*25));
                    const auto clamp=add(g,"api:Maths:clamp:float,float,float",x+300,300);
                    wire(g,sub,"result",clamp,"value");val(g,clamp,"low","0");val(g,clamp,"high","25");
                    const auto call=add(g,"call:function",x+330,60,group?"SetTemporarySegment":"SetBaseSegment");
                    chain(g,find,call);wire(g,find,"result",call,"arg_segment");wire(g,clamp,"result",call,"arg_amount");tail=call;
                }
                note(g,group?"CAPACITY CHANGED | Resize this group by remaining HP. Each segment gets clamp(capacity - index*25, 0, 25); a partial last segment has proportional width.":"HEALTH CHANGED | Each of six 25-HP slots receives its clamped remaining HP. The 150-HP group keeps its original Fill weight.");
            }
            for(size_t g=0;g<6&&ok;++g)note(g,g==0?"LOAD | The authored HUD and shared theme are instantiated once.":g==2?"DRAW | Native UI draws the linked page in its authored coordinate system.":"LIFECYCLE | No per-frame polling; slider Change callbacks drive the meter.");
            if(!ok)return false;
            std::string source,bytes;if(!compileBlueprint(candidate,source,error)||!candidate.serialize(bytes,error))return false;
            BlueprintDocument checked;if(!checked.load(bytes.data(),bytes.size(),error))return false;document=std::move(checked);error.clear();return true;
        }
        if(id=="physics-playground")
        {
            candidate.name="Physics Playground";
            bool ok=candidate.editVariableDeclaration("Screen","field pendulum:Entity@",error)&&
                candidate.editVariableDeclaration("Screen","field springWeight:Entity@",error)&&
                candidate.editVariableDeclaration("Screen","field hingedDoor:Entity@",error);
            const auto fn=[&](const char* title){const auto g=candidate.graphs.size();ok=ok&&candidate.addFunction(title,error);return g;};
            const auto build=fn("BuildWorkshop"),controls=fn("ApplyImpulses"),hud=fn("DrawHUD"),visual=fn("VisualizeConstraints"),link=fn("DrawLink");
            ok=ok&&candidate.setFunctionSignature(link,{{"anchor","Vec3",true},{"endpoint","Vec3",true},{"tint","Color",true}},"void",error);
            ok=ok&&candidate.setFunctionSignature(hud,{{"surface","Canvas@"}},"void",error);
            const auto add=[&](size_t g,const char* kind,float x,float y,const char* target="")
            {const auto n=candidate.graphs[g].nodes.size();if(ok)ok=candidate.addNode(g,kind,x,y,error,target);return n;};
            const auto variable=[&](size_t g,const char* variableName,bool set,float x,float y)
            {const auto n=candidate.graphs[g].nodes.size();if(ok)ok=candidate.addVariableNode(g,variableName,false,set,x,y,error);return n;};
            const auto val=[&](size_t g,size_t n,const char* pin,const char* value){if(ok)ok=candidate.setInputValue(g,n,pin,value,error);};
            const auto wire=[&](size_t g,size_t from,const char* out,size_t to,const char* in){if(ok)ok=candidate.connect(g,from,out,to,in,error);};
            const auto chain=[&](size_t g,size_t from,size_t to){wire(g,from,"then",to,"in");};
            const auto note=[&](size_t g,const char* label)
            {if(!ok)return;std::vector<size_t> members;for(size_t n=0;n<candidate.graphs[g].nodes.size();++n)members.push_back(n);ok=candidate.addComment(g,members,label,error);};
            const auto start=add(0,"call:function",340,60,"BuildWorkshop");chain(0,0,start);
            const auto tick=add(1,"call:function",340,60,"ApplyImpulses"),show=add(1,"call:function",700,60,"VisualizeConstraints");chain(1,0,tick);chain(1,tick,show);
            const auto canvas=add(2,"event:canvas",24,260),design=add(2,"api:Canvas:design:Canvas@,float,float",340,60),render=add(2,"render:space",700,60),draw=add(2,"call:function",1060,60,"DrawHUD");
            chain(2,0,design);wire(2,canvas,"value",design,"target");val(2,design,"width","1280");val(2,design,"height","720");chain(2,design,render);chain(2,render,draw);wire(2,canvas,"value",draw,"arg_surface");
            const auto ground=add(build,"api:Space:Space::ground:float",340,60),floor=add(build,"spawn:plane",700,60),sky=add(build,"api:Space:Space::sky:Color,Color",1060,60),sun=add(build,"api:Space:Space::sun:Vec3,Color",1420,60),camera=add(build,"api:Space:Space::camera:Vec3,Vec3,float",1780,60);
            chain(build,0,ground);val(build,ground,"height","0");chain(build,ground,floor);val(build,floor,"name","Workshop floor");val(build,floor,"size","24,1,18");val(build,floor,"color","0.19,0.25,0.31,1");
            chain(build,floor,sky);val(build,sky,"top","0.09,0.18,0.32,1");val(build,sky,"horizon","0.48,0.66,0.78,1");
            chain(build,sky,sun);val(build,sun,"direction","0.5,0.75,0.35");val(build,sun,"color","1,0.94,0.85,1");
            chain(build,sun,camera);val(build,camera,"from","0,6,17");val(build,camera,"to","0,2.7,0");val(build,camera,"angle","55");
            struct RigPart{const char* name;const char* at;const char* size;const char* color;};
            constexpr RigPart frames[]={
                {"Rope stand","-5.8,2.7,0","0.22,5.4,0.22","0.43,0.55,0.64,1"},
                {"Rope beam","-4.4,5.2,0","3,0.25,0.3","0.43,0.55,0.64,1"},
                {"Spring stand","-1.8,2.7,0","0.22,5.4,0.22","0.43,0.55,0.64,1"},
                {"Spring beam","-0.4,5.2,0","3,0.25,0.3","0.43,0.55,0.64,1"},
                {"Hinge stand","3,2.4,0","0.25,4.8,0.25","0.43,0.55,0.64,1"},
                {"Rope station","-4,0.035,0","3.6,0.05,4","0.12,0.36,0.48,1"},
                {"Spring station","0,0.035,0","3.6,0.05,4","0.36,0.24,0.12,1"},
                {"Hinge station","4.6,0.035,0","3.6,0.05,4","0.29,0.18,0.43,1"}};
            size_t tail=camera;
            for(size_t n=0;n<sizeof(frames)/sizeof(frames[0]);++n)
            {
                const auto part=add(build,"spawn:box",340+float(n%4)*360,360+float(n/4)*250);
                chain(build,tail,part);val(build,part,"name",frames[n].name);val(build,part,"place",frames[n].at);val(build,part,"size",frames[n].size);val(build,part,"color",frames[n].color);tail=part;
            }
            struct BodyPart{const char* name;const char* fieldName;const char* at;const char* size;const char* color;};
            constexpr BodyPart bodies[]={
                {"Rope bob","pendulum","-4,2.5,0","0.9,0.9,0.9","0.14,0.72,0.92,1"},
                {"Spring weight","springWeight","0,3,0","0.9,0.9,0.9","0.95,0.58,0.18,1"},
                {"Hinged door","hingedDoor","4,2.1,0","1.8,3.5,0.32","0.57,0.34,0.83,1"}};
            for(size_t n=0;n<sizeof(bodies)/sizeof(bodies[0]);++n)
            {
                const float row=950+float(n)*420;
                const auto body=add(build,"spawn:box",340,row),collider=add(build,"api:Entity:cube:Entity@,Vec3,uint,uint",700,row),mass=add(build,"api:Entity:set_mass:Entity@,float",1060,row),keep=variable(build,bodies[n].fieldName,true,1420,row);
                chain(build,tail,body);val(build,body,"name",bodies[n].name);val(build,body,"place",bodies[n].at);val(build,body,"size",bodies[n].size);val(build,body,"color",bodies[n].color);
                chain(build,body,collider);wire(build,body,"result",collider,"target");val(build,collider,"size","1,1,1");
                chain(build,collider,mass);wire(build,body,"result",mass,"target");val(build,mass,"value",n==2?"5":"1");
                chain(build,mass,keep);wire(build,body,"result",keep,"value");
                const auto worldAnchor=add(build,"null:entity",1780,row+200);
                const auto joint=add(build,n==0?"api:Space:Space::rope:Entity@,Entity@,Vec3,Vec3,float":n==1?"api:Space:Space::spring:Entity@,Entity@,Vec3,Vec3,float,float,float":"api:Space:Space::hinge:Entity@,Entity@,Vec3,Vec3,float,float",2140,row);
                chain(build,keep,joint);wire(build,body,"result",joint,"a");wire(build,worldAnchor,"value",joint,"b");
                if(n==0){val(build,joint,"atA","-4,2.5,0");val(build,joint,"atB","-4,5,0");val(build,joint,"length","2.5");}
                else if(n==1){val(build,joint,"atA","0,3,0");val(build,joint,"atB","0,5,0");val(build,joint,"stiffness","40");val(build,joint,"damping","2");val(build,joint,"length","2");}
                else {val(build,joint,"at","3.1,2.1,0");val(build,joint,"axis","0,1,0");val(build,joint,"low","-80");val(build,joint,"high","80");}
                tail=joint;
            }
            const auto kick=[&](const char* action,const char* target,const char* amount,size_t prior,float x)
            {
                const auto input=add(controls,"api:Input:Input::pressed:string",x,250),branch=add(controls,"branch",x,60),body=variable(controls,target,false,x,480),push=add(controls,"api:Entity:push:Entity@,Vec3",x+360,60);
                val(controls,input,"action",action);wire(controls,input,"result",branch,"condition");
                if(prior==0)chain(controls,0,branch);else wire(controls,prior,"then",branch,"in");
                wire(controls,branch,"true",push,"in");wire(controls,body,"value",push,"target");val(controls,push,"impulse",amount);return branch;
            };
            const auto ropeKick=kick("accept","pendulum","3,0,0",0,340),springKick=kick("alternate","springWeight","0,-5,0",ropeKick,1060);
            const auto doorInput=add(controls,"api:Input:Input::pressed:string",1780,260),doorBranch=add(controls,"branch",1780,60),doorBody=variable(controls,"hingedDoor",false,1780,480),doorPlace=add(controls,"api:Entity:get_place:Entity@",2140,480),doorPush=add(controls,"api:Entity:push:Entity@,Vec3,Vec3",2500,60);
            val(controls,doorInput,"action","right");wire(controls,springKick,"then",doorBranch,"in");wire(controls,doorInput,"result",doorBranch,"condition");wire(controls,doorBranch,"true",doorPush,"in");wire(controls,doorBody,"value",doorPush,"target");wire(controls,doorBody,"value",doorPlace,"target");wire(controls,doorPlace,"result",doorPush,"at");val(controls,doorPush,"impulse","0,0,8");
            const auto font=add(hud,"api:Assets:Assets::font:string,uint",340,60);chain(hud,0,font);val(hud,font,"name","engine:freesans.sfn");val(hud,font,"size","23");
            const auto label=add(hud,"api:Canvas:text:Canvas@,Font@,string,float,float,Color,Align",700,60);
            chain(hud,font,label);wire(hud,font,"result",label,"font");wire(hud,0,"arg_surface",label,"target");val(hud,label,"x","24");val(hud,label,"y","20");val(hud,label,"text","PHYSICS WORKSHOP | Accept: rope / Alternate: spring / Right: hinge");val(hud,label,"color","1,1,1,1");
            const auto ropeBody=variable(hud,"pendulum",false,24,270),motion=add(hud,"api:Entity:get_motion:Entity@",340,270),speed=add(hud,"vec3:length",700,270),scaled=add(hud,"multiply:float",1060,270),bound=add(hud,"api:Maths:clamp:float,float,float",1420,270),meter=add(hud,"api:Canvas:rect:Canvas@,float,float,float,float,Color",1060,60);
            wire(hud,ropeBody,"value",motion,"target");wire(hud,motion,"result",speed,"target");wire(hud,speed,"result",scaled,"a");val(hud,scaled,"b","40");wire(hud,scaled,"result",bound,"value");val(hud,bound,"low","0");val(hud,bound,"high","240");
            chain(hud,label,meter);wire(hud,0,"arg_surface",meter,"target");val(hud,meter,"x","24");val(hud,meter,"y","60");val(hud,meter,"h","12");wire(hud,bound,"result",meter,"w");val(hud,meter,"color","0.15,0.8,0.95,1");
            const auto line=add(link,"api:Space:Space::debugLine:Vec3,Vec3,Color",340,60);
            chain(link,0,line);wire(link,0,"arg_anchor",line,"from");wire(link,0,"arg_endpoint",line,"to");wire(link,0,"arg_tint",line,"color");
            size_t lineTail=0;
            struct LinkView{const char* fieldName;const char* anchor;const char* tint;};
            constexpr LinkView links[]={{"pendulum","-4,5,0","0.14,0.72,0.92,1"},{"springWeight","0,5,0","0.95,0.58,0.18,1"},{"hingedDoor","3.1,2.1,0","0.57,0.34,0.83,1"}};
            for(size_t n=0;n<sizeof(links)/sizeof(links[0]);++n)
            {
                const float x=340+float(n)*720;
                const auto body=variable(visual,links[n].fieldName,false,x,290),place=add(visual,"api:Entity:get_place:Entity@",x+360,290),drawLink=add(visual,"call:function",x,60,"DrawLink");
                wire(visual,body,"value",place,"target");chain(visual,lineTail,drawLink);lineTail=drawLink;
                val(visual,drawLink,"arg_anchor",links[n].anchor);wire(visual,place,"result",drawLink,"arg_endpoint");val(visual,drawLink,"arg_tint",links[n].tint);
            }
            const auto axis=add(visual,"call:function",2500,60,"DrawLink");chain(visual,lineTail,axis);val(visual,axis,"arg_anchor","3.1,0.5,0");val(visual,axis,"arg_endpoint","3.1,4.5,0");val(visual,axis,"arg_tint","0.6,0.48,0.94,1");
            note(visual,"GUIDES | Draws the rope, spring and hinge live.");
            note(link,"LINK | Reusable: draws one line in the world.");
            note(0,"START | Builds the workshop.");note(1,"UPDATE | Pushes bodies from input, draws the guides.");note(2,"DRAW | World and speed readout.");
            for(size_t g:{size_t(3),size_t(4),size_t(5)})note(g,"LIFECYCLE | Native screen owns its entities.");
            note(build,"WORKSHOP | A rope, a spring and a hinge to play with.");
            note(controls,"CONTROLS | Buttons push the bodies.");note(hud,"READOUT | Speed of the rope weight.");
            if(!ok)return false;
            std::string source,bytes;if(!compileBlueprint(candidate,source,error)||!candidate.serialize(bytes,error))return false;
            BlueprintDocument checked;if(!checked.load(bytes.data(),bytes.size(),error))return false;
            document=std::move(checked);error.clear();return true;
        }
        if(id=="terrain-lab")
        {
            candidate.name="Terrain Lab";
            bool ok=candidate.addFunction("Height",error)&&candidate.setFunctionSignature(6,{{"x","float"},{"z","float"}},"float",error)&&
                candidate.addFunction("Biome",error)&&candidate.setFunctionSignature(7,{{"x","float"},{"z","float"}},"Color",error);
            const auto add=[&](size_t g,const char* kind,float x,float y,const char* target="")
            {const auto n=candidate.graphs[g].nodes.size();if(ok)ok=candidate.addNode(g,kind,x,y,error,target);return n;};
            const auto val=[&](size_t g,size_t n,const char* pin,const char* v){if(ok)ok=candidate.setInputValue(g,n,pin,v,error);};
            const auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){if(ok)ok=candidate.connect(g,a,out,b,in,error);};
            const auto chain=[&](size_t g,size_t a,size_t b){wire(g,a,"then",b,"in");};
            const auto note=[&](size_t g,const char* text)
            {if(!ok)return;std::vector<size_t> nodes;for(size_t n=0;n<candidate.graphs[g].nodes.size();++n)nodes.push_back(n);ok=candidate.addComment(g,nodes,text,error);};
            // Continuous world-space waves: adjacent regions agree on every shared sample.
            const auto xs=add(6,"multiply:float",340,60),zs=add(6,"multiply:float",340,260),xwave=add(6,"math:sin",700,60),zwave=add(6,"math:cos",700,260);
            wire(6,0,"arg_x",xs,"a");val(6,xs,"b","0.045");wire(6,0,"arg_z",zs,"a");val(6,zs,"b","0.055");
            wire(6,xs,"result",xwave,"a");wire(6,zs,"result",zwave,"a");
            const auto xamp=add(6,"multiply:float",1060,60),zamp=add(6,"multiply:float",1060,260),sum=add(6,"add:float",1420,60),ret=add(6,"return:function",1780,60);
            wire(6,xwave,"result",xamp,"a");val(6,xamp,"b","6");wire(6,zwave,"result",zamp,"a");val(6,zamp,"b","4");
            wire(6,xamp,"result",sum,"a");wire(6,zamp,"result",sum,"b");chain(6,0,ret);wire(6,sum,"result",ret,"value");
            // An independent biome graph deliberately does not call Height: callback graphs are stateless.
            const auto bz=add(7,"multiply:float",340,60),wave=add(7,"math:sin",700,60),compare=add(7,"greater:float",1060,60),color=add(7,"select:Color",1420,60),bret=add(7,"return:function",1780,60);
            wire(7,0,"arg_z",bz,"a");val(7,bz,"b","0.035");wire(7,bz,"result",wave,"a");wire(7,wave,"result",compare,"a");val(7,compare,"b","0");
            wire(7,compare,"result",color,"condition");val(7,color,"true","0.28,0.48,0.24,1");val(7,color,"false","0.53,0.42,0.27,1");chain(7,0,bret);wire(7,color,"result",bret,"value");
            const auto terrain=add(0,"space:sourced-land",340,60),sky=add(0,"api:Space:Space::sky:Color,Color",700,60),sun=add(0,"api:Space:Space::sun:Vec3,Color",1060,60),far=add(0,"api:Space:Space::farthest:float",1420,60),lod=add(0,"api:Space:Space::set_copyDetail:bool",1780,60);
            chain(0,0,terrain);val(0,terrain,"heightFunction","Height");val(0,terrain,"colorFunction","Biome");val(0,terrain,"spacing","2");val(0,terrain,"reach","2");
            chain(0,terrain,sky);val(0,sky,"top","0.16,0.3,0.55,1");val(0,sky,"horizon","0.96,0.68,0.46,1");chain(0,sky,sun);val(0,sun,"direction","0.65,0.42,0.3");val(0,sun,"color","1,0.82,0.6,1");
            chain(0,sun,far);val(0,far,"distance","200");chain(0,far,lod);val(0,lod,"value","true");
            const auto root=add(0,"spawn:box",2140,60),loop=add(0,"flow:for-uint",2500,60);
            chain(0,lod,root);val(0,root,"name","Boulder instances");val(0,root,"place","0,0,0");val(0,root,"size","1,1,1");val(0,root,"color","0.59,0.56,0.48,1");
            const auto treeLoad=add(0,"api:Assets:Assets::model:string",2140,240),tree=add(0,"api:Entity:model:Entity@,Model@",2500,240);
            chain(0,root,treeLoad);val(0,treeLoad,"name","shared:model/studio-tree.glb");chain(0,treeLoad,tree);wire(0,root,"result",tree,"target");wire(0,treeLoad,"result",tree,"model");
            chain(0,tree,loop);val(0,loop,"limit","144");
            const auto col=add(0,"mod:uint",2500,340),row=add(0,"divide:uint",2500,540),cx=add(0,"cast:uint:float",2860,340),cz=add(0,"cast:uint:float",2860,540);
            wire(0,loop,"index",col,"a");val(0,col,"b","12");wire(0,loop,"index",row,"a");val(0,row,"b","12");wire(0,col,"result",cx,"a");wire(0,row,"result",cz,"a");
            const auto dx=add(0,"multiply:float",3220,340),dz=add(0,"multiply:float",3220,540),x=add(0,"subtract:float",3580,340),z=add(0,"subtract:float",3580,540);
            wire(0,cx,"result",dx,"a");val(0,dx,"b","8");wire(0,cz,"result",dz,"a");val(0,dz,"b","8");wire(0,dx,"result",x,"a");val(0,x,"b","44");wire(0,dz,"result",z,"a");val(0,z,"b","44");
            const auto sample=add(0,"call:function",2860,60,"Height"),lift=add(0,"add:float",3940,340),position=add(0,"make:Vec3",4300,340),copy=add(0,"space:add-copy",4660,60);
            wire(0,loop,"body",sample,"in");wire(0,x,"result",sample,"arg_x");wire(0,z,"result",sample,"arg_z");
            wire(0,sample,"result",lift,"a");val(0,lift,"b","1.8");wire(0,x,"result",position,"x");wire(0,lift,"result",position,"y");wire(0,z,"result",position,"z");
            chain(0,sample,copy);wire(0,root,"result",copy,"actor");wire(0,position,"result",copy,"place");val(0,copy,"angles","0,35,0");val(0,copy,"size","2.3,2.6,2.3");val(0,copy,"tint","1,1,1,1");
            const auto camera=add(0,"api:Space:Space::camera:Vec3,Vec3,float",2860,860);chain(0,loop,camera);val(0,camera,"from","75,43,75");val(0,camera,"to","0,0,0");val(0,camera,"angle","60");
            const auto old=add(1,"api:Space:Space::get_copyDetail:",24,260),pressed=add(1,"api:Input:Input::pressed:string",24,460),invert=add(1,"not:bool",340,260),choose=add(1,"select:bool",700,260),set=add(1,"api:Space:Space::set_copyDetail:bool",700,60),orbit=add(1,"camera:orbit-timed",1060,60);
            val(1,pressed,"action","alternate");wire(1,old,"result",invert,"a");wire(1,pressed,"result",choose,"condition");wire(1,invert,"result",choose,"true");wire(1,old,"result",choose,"false");chain(1,0,set);wire(1,choose,"result",set,"value");
            chain(1,set,orbit);val(1,orbit,"name","Boulder instances");val(1,orbit,"radius","92");val(1,orbit,"height","42");val(1,orbit,"duration","36");val(1,orbit,"turns","1");val(1,orbit,"loop","true");
            const auto canvas=add(2,"event:canvas",24,260),design=add(2,"api:Canvas:design:Canvas@,float,float",340,60),render=add(2,"render:space",700,60),font=add(2,"api:Assets:Assets::font:string,uint",1060,60),label=add(2,"api:Canvas:text:Canvas@,Font@,string,float,float,Color,Align",1420,60);
            chain(2,0,design);wire(2,canvas,"value",design,"target");val(2,design,"width","1280");val(2,design,"height","720");chain(2,design,render);chain(2,render,font);val(2,font,"name","engine:freesans.sfn");val(2,font,"size","24");
            chain(2,font,label);wire(2,canvas,"value",label,"target");wire(2,font,"result",label,"font");val(2,label,"text","TERRAIN LAB | 144 pine tree copies | Alternate: copy LOD");val(2,label,"x","24");val(2,label,"y","24");val(2,label,"color","1,1,1,1");
            const auto active=add(2,"api:Space:Space::get_copyDetail:",24,460),status=add(2,"select:string",340,460),statusLabel=add(2,"api:Canvas:text:Canvas@,Font@,string,float,float,Color,Align",1780,60);
            wire(2,active,"result",status,"condition");val(2,status,"true","PER-COPY LOD ON");val(2,status,"false","PER-COPY LOD OFF");chain(2,label,statusLabel);wire(2,canvas,"value",statusLabel,"target");wire(2,font,"result",statusLabel,"font");wire(2,status,"result",statusLabel,"text");val(2,statusLabel,"x","24");val(2,statusLabel,"y","55");val(2,statusLabel,"color","0.55,0.95,0.85,1");
            note(0,"START | Builds the terrain and scatters props.");note(1,"UPDATE | Orbits the camera, toggles level of detail.");note(2,"DRAW | Shows which detail level is on.");
            note(6,"HEIGHT | Shapes the hills. Change the waves.");note(7,"COLOUR | Picks the ground colour.");
            for(size_t g:{size_t(3),size_t(4),size_t(5)})note(g,"LIFECYCLE | The native screen owns the generator and instances.");
            if(!ok)return false;
            std::string source,bytes;if(!compileBlueprint(candidate,source,error)||!candidate.serialize(bytes,error))return false;
            BlueprintDocument checked;if(!checked.load(bytes.data(),bytes.size(),error))return false;
            document=std::move(checked);error.clear();return true;
        }
        if(id=="lighting-lab")
        {
            candidate.name="Lighting Lab";
            bool ok=candidate.editVariableDeclaration("Screen","field lamp:Entity@",error)&&
                candidate.editVariableDeclaration("Screen","field elapsed:float=0",error)&&
                candidate.editVariableDeclaration("Screen","field night:bool=false",error)&&
                candidate.editVariableDeclaration("Screen","field reflections:bool=true",error);
            const auto fn=[&](const char* title)
            {const auto g=candidate.graphs.size();ok=ok&&candidate.addFunction(title,error);return g;};
            const auto gallery=fn("BuildGallery"),lighting=fn("UpdateLighting"),hud=fn("DrawHUD");
            ok=ok&&candidate.setFunctionSignature(lighting,{{"dt","float"}},"void",error)&&candidate.setFunctionSignature(hud,{{"surface","Canvas@"}},"void",error);
            const auto add=[&](size_t g,const char* kind,float x,float y,const char* target="")
            {const auto n=candidate.graphs[g].nodes.size();if(ok)ok=candidate.addNode(g,kind,x,y,error,target);return n;};
            const auto variable=[&](size_t g,const char* variableName,bool set,float x,float y)
            {const auto n=candidate.graphs[g].nodes.size();if(ok)ok=candidate.addVariableNode(g,variableName,false,set,x,y,error);return n;};
            const auto val=[&](size_t g,size_t n,const char* pin,const char* value){if(ok)ok=candidate.setInputValue(g,n,pin,value,error);};
            const auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){if(ok)ok=candidate.connect(g,a,out,b,in,error);};
            const auto chain=[&](size_t g,size_t a,size_t b){wire(g,a,"then",b,"in");};
            const auto note=[&](size_t g,const char* label)
            {if(!ok)return;std::vector<size_t> members;for(size_t n=0;n<candidate.graphs[g].nodes.size();++n)members.push_back(n);ok=candidate.addComment(g,members,label,error);};
            const auto build=add(0,"call:function",340,60,"BuildGallery");chain(0,0,build);
            const auto tick=add(1,"call:function",340,60,"UpdateLighting"),delta=add(1,"event:delta",24,250);
            chain(1,0,tick);wire(1,delta,"value",tick,"arg_dt");
            const auto canvas=add(2,"event:canvas",24,250),design=add(2,"api:Canvas:design:Canvas@,float,float",340,60),render=add(2,"render:space",700,60),draw=add(2,"call:function",1060,60,"DrawHUD");
            chain(2,0,design);wire(2,canvas,"value",design,"target");val(2,design,"width","1280");val(2,design,"height","720");chain(2,design,render);chain(2,render,draw);wire(2,canvas,"value",draw,"arg_surface");
            const auto floor=add(gallery,"spawn:plane",340,60),floorMaterial=add(gallery,"api:Entity:material:Entity@,float,float",700,60),shadows=add(gallery,"api:Space:Space::shadows:float,float",1060,60);
            chain(gallery,0,floor);val(gallery,floor,"name","Gallery floor");val(gallery,floor,"size","30,1,30");val(gallery,floor,"color","0.23,0.29,0.36,1");
            chain(gallery,floor,floorMaterial);wire(gallery,floor,"result",floorMaterial,"target");val(gallery,floorMaterial,"metal","0.18");val(gallery,floorMaterial,"rough","0.46");
            chain(gallery,floorMaterial,shadows);val(gallery,shadows,"strength","0.8");val(gallery,shadows,"distance","24");
            struct Sample{const char* name;const char* at;const char* color;const char* metal;const char* rough;const char* solid;};
            constexpr Sample samples[]={
                {"Polished steel","-4,1.3,-2","0.8,0.86,0.92,1","1","0.12","SolidSphere"},
                {"Brushed steel","0,1.3,-2","0.8,0.86,0.92,1","1","0.6","SolidSphere"},
                {"Matte ceramic","4,1.3,-2","0.8,0.86,0.92,1","0","0.82","SolidSphere"},
                {"Polished gold","-4,1.3,2","0.95,0.6,0.16,1","1","0.18","SolidSphere"},
                {"Painted alloy","0,1.3,2","0.15,0.55,0.8,1","0.2","0.35","SolidSphere"},
                {"Rough copper","4,1.3,2","0.85,0.31,0.18,1","0.85","0.76","SolidSphere"}};
            size_t tail=shadows;
            for(size_t n=0;n<sizeof(samples)/sizeof(samples[0]);++n)
            {
                const auto pedestal=add(gallery,"spawn:box",340,360+float(n)*300),entity=add(gallery,"api:Space:Space::spawn:Vec3",700,360+float(n)*300),name=add(gallery,"api:Entity:set_name:Entity@,string",1060,360+float(n)*300),shape=add(gallery,"api:Entity:shape:Entity@,Solid,Color",1420,360+float(n)*300),material=add(gallery,"api:Entity:material:Entity@,float,float",1780,360+float(n)*300);
                chain(gallery,tail,pedestal);val(gallery,pedestal,"name",(std::string(samples[n].name)+" base").c_str());val(gallery,pedestal,"place",n<3?(n==0?"-4,0.25,-2":n==1?"0,0.25,-2":"4,0.25,-2"):(n==3?"-4,0.25,2":n==4?"0,0.25,2":"4,0.25,2"));
                val(gallery,pedestal,"size","2.6,0.5,2.6");val(gallery,pedestal,"color","0.12,0.18,0.24,1");
                chain(gallery,pedestal,entity);val(gallery,entity,"place",samples[n].at);
                chain(gallery,entity,name);wire(gallery,entity,"result",name,"target");val(gallery,name,"value",samples[n].name);
                chain(gallery,name,shape);wire(gallery,entity,"result",shape,"target");val(gallery,shape,"solid",samples[n].solid);val(gallery,shape,"color",samples[n].color);
                chain(gallery,shape,material);wire(gallery,entity,"result",material,"target");val(gallery,material,"metal",samples[n].metal);val(gallery,material,"rough",samples[n].rough);tail=material;
            }
            const auto lamp=add(gallery,"spawn:box",340,2200),keep=variable(gallery,"lamp",true,700,2200),light=add(gallery,"api:Entity:light:Entity@,Color,float,bool",1060,2200),glow=add(gallery,"api:Entity:set_glowing:Entity@,float",1420,2200);
            chain(gallery,tail,lamp);val(gallery,lamp,"name","Orbiting key light");val(gallery,lamp,"place","0,3,5");val(gallery,lamp,"size","0.24,0.24,0.24");val(gallery,lamp,"color","1,0.8,0.44,1");
            chain(gallery,lamp,keep);wire(gallery,lamp,"result",keep,"value");chain(gallery,keep,light);wire(gallery,lamp,"result",light,"target");val(gallery,light,"color","1,0.8,0.44,1");val(gallery,light,"range","10");val(gallery,light,"shadows","true");
            chain(gallery,light,glow);wire(gallery,lamp,"result",glow,"target");val(gallery,glow,"value","0.8");
            const auto fill=add(gallery,"spawn:box",1780,2200),fillLight=add(gallery,"api:Entity:light:Entity@,Color,float,bool",2140,2200);
            chain(gallery,glow,fill);val(gallery,fill,"name","Cool fill light");val(gallery,fill,"place","-5,4,-4");val(gallery,fill,"size","0.24,0.24,0.24");val(gallery,fill,"color","0.2,0.55,1,1");chain(gallery,fill,fillLight);wire(gallery,fill,"result",fillLight,"target");val(gallery,fillLight,"color","0.2,0.55,1,1");val(gallery,fillLight,"range","12");val(gallery,fillLight,"shadows","false");
            const auto elapsed=variable(lighting,"elapsed",false,24,260),sum=add(lighting,"add:float",340,260),setTime=variable(lighting,"elapsed",true,340,60);
            wire(lighting,elapsed,"value",sum,"a");wire(lighting,0,"arg_dt",sum,"b");chain(lighting,0,setTime);wire(lighting,sum,"result",setTime,"value");
            const auto toggle=[&](const char* variableName,const char* action,size_t prior,float x)
            {
                const auto old=variable(lighting,variableName,false,x,260),input=add(lighting,"api:Input:Input::pressed:string",x,460),inverse=add(lighting,"not:bool",x+360,260),choice=add(lighting,"select:bool",x+720,260),store=variable(lighting,variableName,true,x+720,60);
                val(lighting,input,"action",action);wire(lighting,old,"value",inverse,"a");wire(lighting,input,"result",choice,"condition");wire(lighting,inverse,"result",choice,"true");wire(lighting,old,"value",choice,"false");chain(lighting,prior,store);wire(lighting,choice,"result",store,"value");return store;
            };
            const auto toggleNight=toggle("night","accept",setTime,700),toggleReflection=toggle("reflections","alternate",toggleNight,1780);
            const auto night=variable(lighting,"night",false,24,720),reflection=variable(lighting,"reflections",false,24,940);
            const auto tint=[&](const char* day,const char* dark,float x,float y)
            {const auto n=add(lighting,"select:Color",x,y);wire(lighting,night,"value",n,"condition");val(lighting,n,"true",dark);val(lighting,n,"false",day);return n;};
            const auto skyTop=tint("0.22,0.43,0.72,1","0.015,0.025,0.07,1",340,720),horizon=tint("0.65,0.79,0.9,1","0.055,0.08,0.14,1",700,720),sky=add(lighting,"api:Space:Space::sky:Color,Color",2860,60);
            chain(lighting,toggleReflection,sky);wire(lighting,skyTop,"result",sky,"top");wire(lighting,horizon,"result",sky,"horizon");
            const auto sunlight=tint("1,0.93,0.82,1","0.12,0.17,0.3,1",1060,720),sun=add(lighting,"api:Space:Space::sun:Vec3,Color",3220,60);
            chain(lighting,sky,sun);wire(lighting,sunlight,"result",sun,"color");val(lighting,sun,"direction","0.5,0.75,0.35");
            const auto ambSky=tint("0.48,0.57,0.7,1","0.09,0.12,0.2,1",1420,720),ambGround=tint("0.27,0.29,0.34,1","0.04,0.05,0.08,1",1780,720),ambient=add(lighting,"api:Space:Space::ambient:Color,Color",3580,60);
            chain(lighting,sun,ambient);wire(lighting,ambSky,"result",ambient,"sky");wire(lighting,ambGround,"result",ambient,"ground");
            const auto strength=add(lighting,"select:float",340,940),reflections=add(lighting,"api:Space:Space::reflections:float,float",3940,60);
            wire(lighting,reflection,"value",strength,"condition");val(lighting,strength,"true","0.75");val(lighting,strength,"false","0");chain(lighting,ambient,reflections);wire(lighting,strength,"result",reflections,"strength");
            const auto turns=add(lighting,"multiply:float",700,940),orbit=add(lighting,"math:orbit-position",1060,940),lampRef=variable(lighting,"lamp",false,1420,940),move=add(lighting,"api:Entity:set_place:Entity@,Vec3",4300,60);
            wire(lighting,elapsed,"value",turns,"a");val(lighting,turns,"b","0.12");wire(lighting,turns,"result",orbit,"turns");val(lighting,orbit,"center","0,0,0");val(lighting,orbit,"radius","5");val(lighting,orbit,"height","3");
            chain(lighting,reflections,move);wire(lighting,orbit,"result",move,"value");wire(lighting,lampRef,"value",move,"target");
            const auto camera=add(lighting,"api:Space:Space::camera:Vec3,Vec3,float",4660,60);chain(lighting,move,camera);val(lighting,camera,"from","9,7,12");val(lighting,camera,"to","0,1,0");val(lighting,camera,"angle","55");
            const auto font=add(hud,"api:Assets:Assets::font:string,uint",340,60),label=add(hud,"api:Canvas:text:Canvas@,Font@,string,float,float,Color,Align",700,60);
            chain(hud,0,font);val(hud,font,"name","engine:freesans.sfn");val(hud,font,"size","24");
            chain(hud,font,label);wire(hud,0,"arg_surface",label,"target");wire(hud,font,"result",label,"font");val(hud,label,"x","26");val(hud,label,"y","20");val(hud,label,"text","LIGHTING LAB | Accept: day/night  /  Alternate: reflections");val(hud,label,"color","1,1,1,1");
            const auto statusNight=variable(hud,"night",false,24,260),statusReflection=variable(hud,"reflections",false,24,460),dayText=add(hud,"select:string",340,260),reflectionText=add(hud,"select:string",340,460),status=add(hud,"add:string",700,260),drawStatus=add(hud,"api:Canvas:text:Canvas@,Font@,string,float,float,Color,Align",1060,60);
            wire(hud,statusNight,"value",dayText,"condition");val(hud,dayText,"true","NIGHT  |  ");val(hud,dayText,"false","DAY  |  ");wire(hud,statusReflection,"value",reflectionText,"condition");val(hud,reflectionText,"true","REFLECTIONS ON");val(hud,reflectionText,"false","REFLECTIONS OFF");
            wire(hud,dayText,"result",status,"a");wire(hud,reflectionText,"result",status,"b");chain(hud,label,drawStatus);wire(hud,0,"arg_surface",drawStatus,"target");wire(hud,font,"result",drawStatus,"font");wire(hud,status,"result",drawStatus,"text");val(hud,drawStatus,"x","26");val(hud,drawStatus,"y","54");val(hud,drawStatus,"color","0.3,0.85,0.95,1");
            note(0,"START | Builds the gallery.");note(1,"UPDATE | Lighting controls and moving key light.");note(2,"DRAW | World and status text.");
            for(size_t g:{size_t(3),size_t(4),size_t(5)})note(g,"LIFECYCLE | Native screen owns its world and resources.");
            note(gallery,"GALLERY | Six materials on pedestals, two lights.");
            note(lighting,"LIGHTING | A: day or night. X: reflections.");
            note(hud,"HUD | Shows day or night and reflections.");
            if(!ok)return false;
            std::string source,bytes;
            if(!compileBlueprint(candidate,source,error)||!candidate.serialize(bytes,error))return false;
            BlueprintDocument checked;if(!checked.load(bytes.data(),bytes.size(),error))return false;
            document=std::move(checked);error.clear();return true;
        }
        if(id=="cinematic")
        {
            candidate.name="Cinematic Showcase";std::string sequence;
            const auto add=[&](size_t g,const char* kind,float x,float y){return candidate.addNode(g,kind,x,y,error);};
            const auto val=[&](size_t g,size_t node,const char* pin,const char* text){return candidate.setInputValue(g,node,pin,text,error);};
            const auto chain=[&](size_t g,size_t from,size_t to){return candidate.connect(g,from,"then",to,"in",error);};
            bool ok=add(0,"spawn:plane",320,60)&&val(0,1,"name","Stage floor")&&val(0,1,"size","30,1,30")&&chain(0,0,1)&&
                add(0,"spawn:box",660,60)&&val(0,2,"name","Boss")&&val(0,2,"place","0,0.3,0")&&val(0,2,"size","1.75,1.75,1.75")&&val(0,2,"color","0.85,0.18,0.12,1")&&chain(0,1,2)&&
                add(0,"api:Space:Space::sky:Color,Color",1020,60)&&val(0,3,"top","0.04,0.06,0.17,1")&&val(0,3,"horizon","0.6,0.3,0.3,1")&&chain(0,2,3)&&
                add(0,"api:Space:Space::sun:Vec3,Color",1380,60)&&val(0,4,"direction","0.5,0.75,0.35")&&val(0,4,"color","1,0.95,0.85,1")&&chain(0,3,4)&&candidate.createVisualAsset("sequence",sequence,error)&&candidate.renameVisualAsset(sequence,"Boss Introduction",error);
            std::vector<BlueprintCameraKey> keys;
            ok=ok&&blueprintCameraKeys("0,0,3,10,0,1.2,0,65,0;2,5,3,5,0,1.3,0,55,2@RevealBoss;4,0,2.2,4,0,1.6,0,45,1;6,0,3,8,0,1.3,0,60,2",keys,error)&&candidate.setCameraSequenceKeys(sequence,keys,error);
            size_t graph=0,node=0;
            ok=ok&&candidate.placeCameraSequence("Screen",sequence,graph,node,error)&&val(graph,node,"play","true")&&val(graph,node,"anchor","Boss")&&
                add(2,"render:space",340,60)&&chain(2,0,1)&&candidate.addFunction("RevealBoss",error);
            if(!ok)return false;
            ok=candidate.editVariableDeclaration("Screen","field boss:Entity@",error);
            const auto wire=[&](size_t g,size_t a,const char* out,size_t b,const char* in){return candidate.connect(g,a,out,b,in,error);};
            size_t last=candidate.graphs[0].nodes.size()-1;
            const auto keep=candidate.graphs[0].nodes.size();
            ok=ok&&candidate.addVariableNode(0,"boss",false,true,1760,60,error)&&chain(0,last,keep)&&wire(0,2,"result",keep,"value");last=keep;
            struct SetPiece{const char* name;const char* place;const char* size;const char* color;const char* model;};
            constexpr SetPiece setPieces[]={
                {"Boss dais","0,0.15,0","5,0.3,5","0.23,0.26,0.34,1",nullptr},
                {"Backdrop","0,1.3,-6","1,1,1","1,1,1,1","studio-container-red"},
                {"Left pillar","-5,2,-3","1,1,1","1,1,1,1","studio-lamp"},
                {"Right pillar","5,2,-3","1,1,1","1,1,1,1","studio-lamp"},
                {"Left stage light","-4,3,-1","0.3,0.3,0.3","0.3,0.6,0.95,1",nullptr},
                {"Right stage light","4,3,-1","0.3,0.3,0.3","0.95,0.3,0.18,1",nullptr},
                {"Backdrop left","-6.2,1.3,-6","1,1,1","1,1,1,1","studio-container-blue"},
                {"Backdrop right","6.2,1.3,-6","1,1,1","1,1,1,1","studio-container-blue"},
                {"Backdrop top","0,3.9,-6","1,1,1","1,1,1,1","studio-container-blue"},
                {"Skyline left","-13,9,-24","1,1,1","1,1,1,1","studio-tower"},
                {"Skyline right","12,9,-27","1,1,1","1,1,1,1","studio-tower"}};
            const auto dress=[&](size_t after,size_t target,const char* asset,float x,float y)->size_t
            {
                const auto load=candidate.graphs[0].nodes.size();
                if(!add(0,"api:Assets:Assets::model:string",x,y)||!val(0,load,"name",(std::string("shared:model/")+asset+".glb").c_str())||!chain(0,after,load))return 0;
                const auto give=candidate.graphs[0].nodes.size();
                if(!add(0,"api:Entity:model:Entity@,Model@",x+360,y)||!chain(0,load,give)||!wire(0,target,"result",give,"target")||!wire(0,load,"result",give,"model"))return 0;
                return give;
            };
            if(ok){last=dress(last,2,"studio-enemy",2120,420);ok=last!=0;}
            for(size_t i=0;i<sizeof(setPieces)/sizeof(setPieces[0])&&ok;++i)
            {
                const auto box=candidate.graphs[0].nodes.size();
                ok=add(0,"spawn:box",2120+float(i)*740,60)&&chain(0,last,box)&&val(0,box,"name",setPieces[i].name)&&val(0,box,"place",setPieces[i].place)&&val(0,box,"size",setPieces[i].size)&&val(0,box,"color",setPieces[i].color);last=box;
                if(setPieces[i].model&&ok){last=dress(last,box,setPieces[i].model,2120+float(i)*740,620);ok=last!=0;}
                if((i==4||i==5)&&ok)
                {
                    const auto light=candidate.graphs[0].nodes.size();
                    ok=add(0,"api:Entity:light:Entity@,Color,float,bool",2480+float(i)*740,60)&&chain(0,last,light)&&wire(0,box,"result",light,"target")&&val(0,light,"color",setPieces[i].color)&&val(0,light,"range","9")&&val(0,light,"shadows","false");last=light;
                }
            }
            const size_t reveal=candidate.graphs.size()-1;
            const auto bossRef=candidate.graphs[reveal].nodes.size();
            ok=ok&&candidate.addVariableNode(reveal,"boss",false,false,24,240,error);
            const auto paint=candidate.graphs[reveal].nodes.size();
            ok=ok&&add(reveal,"api:Entity:set_color:Entity@,Color",340,60)&&chain(reveal,0,paint)&&wire(reveal,bossRef,"value",paint,"target")&&val(reveal,paint,"value","1,0.54,0.12,1");
            const auto material=candidate.graphs[reveal].nodes.size();
            ok=ok&&add(reveal,"api:Entity:material:Entity@,float,float",700,60)&&chain(reveal,paint,material)&&wire(reveal,bossRef,"value",material,"target")&&val(reveal,material,"metal","0.65")&&val(reveal,material,"rough","0.28");
            const auto glow=candidate.graphs[reveal].nodes.size();
            ok=ok&&add(reveal,"api:Entity:set_glowing:Entity@,float",1060,60)&&chain(reveal,material,glow)&&wire(reveal,bossRef,"value",glow,"target")&&val(reveal,glow,"value","0.35");
            if(!ok)return false;
            const char* notes[]={"STAGE | Dais, pillars, lights and the robot.","CINEMATIC | Plays the sequence. Edit it in Sequencer.","DRAW | Shows the scene through the cinematic camera.","SUSPEND | Scene is paused.","RESUME | Scene carries on.","EXIT | Cleans up.","REVEAL EVENT | At two seconds, change the boss color, metal/roughness and glow through native entity properties."};
            for(size_t g=0;g<candidate.graphs.size();++g){std::vector<size_t> members;for(size_t i=0;i<candidate.graphs[g].nodes.size();++i)members.push_back(i);if(!candidate.addComment(g,members,notes[g],error))return false;}
            std::string source,bytes;if(!compileBlueprint(candidate,source,error)||!candidate.serialize(bytes,error))return false;
            BlueprintDocument checked;if(!checked.load(bytes.data(),bytes.size(),error))return false;document=std::move(checked);error.clear();return true;
        }
        if(id=="flight"||id=="rolling-ball")
        {
            const bool flight=id=="flight";
            candidate.name=flight?"Flight":"Rolling Ball";
            bool ok=true;
            const auto field=[&](const char* declaration){if(ok)ok=candidate.editVariableDeclaration("Screen",declaration,error);};
            field("field hero:Entity@");
            field(flight?"field speed:float=8":"field driveStrength:float=18");
            field("field cameraDistance:float=7");field("field checkpoint:float=0");field("field elapsed:float=0");
            if(flight){field("field yaw:float=0");field("field pitch:float=0");}
            const auto fn=[&](const char* name,bool delta=false)
            {
                const auto g=candidate.graphs.size();ok=ok&&candidate.addFunction(name,error);
                if(delta)ok=ok&&candidate.setFunctionSignature(g,{{"dt","float"}},"void",error);
                return g;
            };
            const auto arena=fn("BuildCourse"),spawn=fn("SpawnPlayer"),drive=fn(flight?"Fly":"DriveBall",true),camera=fn("FollowCamera"),course=fn("UpdateCourse",true),reset=fn("ResetCourse"),courseHUD=fn("DrawCourseHUD");
            ok=ok&&candidate.setFunctionSignature(courseHUD,{{"surface","Canvas@"}},"void",error);
            const auto add=[&](size_t g,const char* kind,float x,float y,const char* target="")
            {if(!ok)return size_t(0);const auto n=candidate.graphs[g].nodes.size();ok=candidate.addNode(g,kind,x,y,error,target);return n;};
            const auto var=[&](size_t g,const char* name,bool set,float x,float y)
            {if(!ok)return size_t(0);const auto n=candidate.graphs[g].nodes.size();ok=candidate.addVariableNode(g,name,false,set,x,y,error);return n;};
            const auto wire=[&](size_t g,size_t from,const char* out,size_t to,const char* in){if(ok)ok=candidate.connect(g,from,out,to,in,error);};
            const auto val=[&](size_t g,size_t n,const char* pin,const char* value){if(ok)ok=candidate.setInputValue(g,n,pin,value,error);};
            const auto chain=[&](size_t g,size_t from,size_t to){wire(g,from,"then",to,"in");};
            const auto note=[&](size_t g,const char* text)
            {if(!ok)return;std::vector<size_t> members;for(size_t n=0;n<candidate.graphs[g].nodes.size();++n)members.push_back(n);ok=candidate.addComment(g,members,text,error);};
            const auto build=add(0,"call:function",340,60,"BuildCourse"),player=add(0,"call:function",700,60,"SpawnPlayer");
            chain(0,0,build);chain(0,build,player);note(0,"START | Builds the course and spawns the player.");
            const auto tick=add(1,"call:function",340,60,flight?"Fly":"DriveBall"),view=add(1,"call:function",1060,60,"FollowCamera"),dt=add(1,"event:delta",30,270);
            chain(1,0,tick);const auto progress=add(1,"call:function",700,60,"UpdateCourse");chain(1,tick,progress);chain(1,progress,view);wire(1,dt,"value",tick,"arg_dt");wire(1,dt,"value",progress,"arg_dt");
            note(1,"UPDATE | Input, movement, camera.");
            const auto canvas=add(2,"event:canvas",24,240),design=add(2,"api:Canvas:design:Canvas@,float,float",340,60),render=add(2,"render:space",700,60),hudCall=add(2,"call:function",1060,60,"DrawCourseHUD");
            chain(2,0,design);wire(2,canvas,"value",design,"target");val(2,design,"width","1280");val(2,design,"height","720");chain(2,design,render);const auto bloom=add(2,"api:Canvas:bloom:Canvas@,float,float,float",880,220);chain(2,render,bloom);wire(2,canvas,"value",bloom,"target");
            val(2,bloom,"strength","0.55");val(2,bloom,"threshold","0.72");chain(2,bloom,hudCall);wire(2,canvas,"value",hudCall,"arg_surface");
            note(2,"DRAW | World and checkpoint HUD.");
            for(size_t g:{size_t(3),size_t(4),size_t(5)})
            {
                if(flight){const auto lock=add(g,"api:Input:Input::lockMouse:bool",340,60);val(g,lock,"locked",g==4?"true":"false");chain(g,0,lock);}
                note(g,g==3?"SUSPEND | The screen stops receiving updates.":g==4?"RESUME | Continue the screen lifecycle.":"EXIT | Native screen teardown releases the entities.");
            }
            const auto ground=add(arena,"api:Space:Space::ground:float",340,60),floor=add(arena,"spawn:plane",700,60),sky=add(arena,"api:Space:Space::sky:Color,Color",1060,60),sun=add(arena,"api:Space:Space::sun:Vec3,Color",1420,60);
            chain(arena,0,ground);val(arena,ground,"height","0");chain(arena,ground,floor);val(arena,floor,"name","Course floor");val(arena,floor,"size","80,1,80");val(arena,floor,"color","0.2,0.22,0.3,1");
            chain(arena,floor,sky);val(arena,sky,"top","0.05,0.08,0.2,1");val(arena,sky,"horizon","0.93,0.5,0.32,1");
            chain(arena,sky,sun);val(arena,sun,"direction","0.55,0.5,0.45");val(arena,sun,"color","1,0.76,0.56,1");
            const auto haze=add(arena,"api:Space:Space::fog:Color,float,float",1780,60);chain(arena,sun,haze);
            val(arena,haze,"color","0.5,0.32,0.36,1");val(arena,haze,"start","28");val(arena,haze,"end","120");
            struct Marker{const char* name;const char* place;const char* size;const char* color;bool solid;const char* model;};
            const Marker markers[]={
                {"Left gate","-3,2,-8","0.7,4,0.7","0.13,0.68,0.83,1",true,"shared:model/studio-gate-post.glb"},
                {"Right gate","3,2,-8","0.7,4,0.7","0.13,0.68,0.83,1",true,"shared:model/studio-gate-post.glb"},
                {"Gate header",flight?"0,5.5,-8":"0,4.2,-8","6.7,0.4,0.7","0.13,0.68,0.83,1",true,"shared:model/studio-gate-header.glb"},
                {"Slalom left","-2,1,-15","2,2,2","0.92,0.51,0.18,1",true,"shared:model/studio-slalom.glb"},
                {"Slalom right","2,1,-22","2,2,2","0.92,0.51,0.18,1",true,"shared:model/studio-slalom.glb"},
                {"Finish","0,0.25,-30","7,0.5,2","0.21,0.76,0.46,1",true,"shared:model/studio-finish.glb"},
                {"Runway left","-4,0.035,-12","0.16,0.05,30","0.73,0.82,0.89,1",false,nullptr},
                {"Runway right","4,0.035,-12","0.16,0.05,30","0.73,0.82,0.89,1",false,nullptr},
                {"Start pad","0,0.03,0","6,0.04,3","0.17,0.32,0.42,1",false,nullptr},
                {"Centre stripe 1","0,0.04,-4","0.18,0.06,2","0.85,0.86,0.68,1",false,nullptr},
                {"Centre stripe 2","0,0.04,-12","0.18,0.06,2","0.85,0.86,0.68,1",false,nullptr},
                {"Centre stripe 3","0,0.04,-20","0.18,0.06,2","0.85,0.86,0.68,1",false,nullptr},
                {"Course left rail","-5,0.35,-20","0.45,0.7,22","0.24,0.36,0.43,1",true,"shared:model/studio-rail.glb"},
                {"Course right rail","5,0.35,-20","0.45,0.7,22","0.24,0.36,0.43,1",true,"shared:model/studio-rail.glb"},
                {"Second gate left","-3,3,-25","0.7,6,0.7","0.13,0.68,0.83,1",true,"shared:model/studio-gate-post-tall.glb"},
                {"Second gate right","3,3,-25","0.7,6,0.7","0.13,0.68,0.83,1",true,"shared:model/studio-gate-post-tall.glb"},
                {"Second gate header","0,6.2,-25","6.7,0.4,0.7","0.13,0.68,0.83,1",true,"shared:model/studio-gate-header.glb"},
                {"West service block","-11,1.5,-10","5,3,8","0.31,0.43,0.5,1",true,"shared:model/studio-hangar.glb"},
                {"East service block","11,1.5,-18","5,3,8","0.31,0.43,0.5,1",true,"shared:model/studio-hangar.glb"},
                {"Control tower","10,5,-30","2.5,10,2.5","0.28,0.39,0.47,1",true,"shared:model/studio-control-tower.glb"},
                {"Control tower cap","10,10.2,-30","4,0.4,4","0.18,0.65,0.75,1",true,"shared:model/studio-tower-cap.glb"},
                {"Finish left","-3.5,1.5,-30","0.5,3,0.5","0.21,0.76,0.46,1",true,"shared:model/studio-finish-post.glb"},
                {"Finish right","3.5,1.5,-30","0.5,3,0.5","0.21,0.76,0.46,1",true,"shared:model/studio-finish-post.glb"},
                {"Finish header",flight?"0,6,-30":"0,3.2,-30","7.5,0.4,0.5","0.21,0.76,0.46,1",true,"shared:model/studio-finish-header.glb"}};
            size_t last=haze;
            for(size_t i=0;i<sizeof(markers)/sizeof(markers[0]);++i)
            {
                const auto box=add(arena,"spawn:box",340+float(i%3)*1220,320+float(i/3)*380);
                chain(arena,last,box);val(arena,box,"name",markers[i].name);val(arena,box,"place",markers[i].place);val(arena,box,"size",markers[i].model?"1,1,1":markers[i].size);val(arena,box,"color",markers[i].color);last=box;
                if(markers[i].model)
                {
                    const auto load=add(arena,"api:Assets:Assets::model:string",340+float(i%3)*1220,460+float(i/3)*380),
                        give=add(arena,"api:Entity:model:Entity@,Model@",1420+float(i%3)*1220,460+float(i/3)*380);
                    val(arena,load,"name",markers[i].model);chain(arena,last,load);chain(arena,load,give);
                    wire(arena,box,"result",give,"target");wire(arena,load,"result",give,"model");last=give;
                }
                if(!flight&&markers[i].solid)
                {
                    const auto col=add(arena,"api:Entity:cube:Entity@,Vec3,uint,uint",700+float(i%3)*1220,320+float(i/3)*380);
                    chain(arena,last,col);wire(arena,box,"result",col,"target");val(arena,col,"size",markers[i].model?markers[i].size:"1,1,1");last=col;
                    const auto wall=add(arena,"api:Entity:set_wall:Entity@,bool",1060+float(i%3)*1220,320+float(i/3)*380);
                    chain(arena,last,wall);wire(arena,box,"result",wall,"target");val(arena,wall,"value","true");last=wall;
                }
            }
            constexpr const char* skyline[]={"-26,9,-48","-8,9,-56","12,9,-52","28,9,-42","-30,9,-14","31,9,-20"};
            for(size_t i=0;i<sizeof(skyline)/sizeof(skyline[0]);++i)
            {
                const float x=340+float(i)*1100;
                const auto made=add(arena,"api:Space:Space::spawn:Vec3",x,3400),load=add(arena,"api:Assets:Assets::model:string",x,3560),give=add(arena,"api:Entity:model:Entity@,Model@",x+360,3400);
                chain(arena,last,made);val(arena,made,"place",skyline[i]);chain(arena,made,load);val(arena,load,"name","shared:model/studio-tower.glb");
                chain(arena,load,give);wire(arena,made,"result",give,"target");wire(arena,load,"result",give,"model");last=give;
            }
            note(arena,flight?"COURSE | Airfield with visual gates, runway markings and service buildings. Arcade flight has no aircraft collisions.":"COURSE | Native ground, colliding rails, gates and slalom obstacles. Markings do not collide.");
            const auto entity=add(spawn,"api:Space:Space::spawn:Vec3",340,60),keep=var(spawn,"hero",true,700,60),name=add(spawn,"api:Entity:set_name:Entity@,string",1060,60),size=add(spawn,"api:Entity:set_size:Entity@,Vec3",1420,60),shape=add(spawn,"api:Entity:shape:Entity@,Solid,Color",340,340);
            chain(spawn,0,entity);val(spawn,entity,"place",flight?"0,4,0":"0,1,0");chain(spawn,entity,keep);wire(spawn,entity,"result",keep,"value");
            chain(spawn,keep,name);wire(spawn,entity,"result",name,"target");val(spawn,name,"value",flight?"Aircraft":"Player Ball");
            chain(spawn,name,size);wire(spawn,entity,"result",size,"target");val(spawn,size,"value","1,1,1");
            chain(spawn,size,shape);wire(spawn,entity,"result",shape,"target");val(spawn,shape,"solid",flight?"SolidBox":"SolidSphere");val(spawn,shape,"color","0.15,0.65,0.95,1");
            if(flight)
            {
                const auto hullLoad=add(spawn,"api:Assets:Assets::model:string",1780,60),hull=add(spawn,"api:Entity:model:Entity@,Model@",2140,60);
                chain(spawn,shape,hullLoad);val(spawn,hullLoad,"name","shared:model/studio-jet.glb");chain(spawn,hullLoad,hull);
                wire(spawn,entity,"result",hull,"target");wire(spawn,hullLoad,"result",hull,"model");
                struct Part{const char* name;const char* place;const char* model;const char* color;};
                constexpr Part parts[]={
                    {"Main wing","0,0,0","studio-jet-wing","0.19,0.55,0.68,1"},
                    {"Tail wing","0,0,0.83","studio-jet-tail","0.19,0.55,0.68,1"},
                    {"Tail fin","0,0.32,0.84","studio-jet-fin","0.93,0.56,0.19,1"},
                    {"Cockpit","0,0.26,-0.42","studio-jet-cockpit","0.12,0.23,0.33,1"}};
                size_t tail=hull;
                for(size_t i=0;i<sizeof(parts)/sizeof(parts[0]);++i)
                {
                    const auto part=add(spawn,"spawn:box",700+float(i)*740,340),attach=add(spawn,"api:Entity:attach:Entity@,Entity@",1060+float(i)*740,340);
                    chain(spawn,tail,part);val(spawn,part,"name",parts[i].name);val(spawn,part,"place",parts[i].place);val(spawn,part,"size","1,1,1");val(spawn,part,"color",parts[i].color);
                    const auto load=add(spawn,"api:Assets:Assets::model:string",700+float(i)*740,520),give=add(spawn,"api:Entity:model:Entity@,Model@",1060+float(i)*740,520);
                    chain(spawn,part,load);val(spawn,load,"name",(std::string("shared:model/")+parts[i].model+".glb").c_str());chain(spawn,load,give);
                    wire(spawn,part,"result",give,"target");wire(spawn,load,"result",give,"model");
                    chain(spawn,give,attach);wire(spawn,part,"result",attach,"target");wire(spawn,entity,"result",attach,"parent");tail=attach;
                }
                const auto lock=add(spawn,"api:Input:Input::lockMouse:bool",3660,340);chain(spawn,tail,lock);val(spawn,lock,"locked","true");
            }
            else
            {
                const auto collider=add(spawn,"api:Entity:sphere:Entity@,float,uint,uint",700,340),mass=add(spawn,"api:Entity:set_mass:Entity@,float",1060,340);
                chain(spawn,shape,collider);wire(spawn,entity,"result",collider,"target");val(spawn,collider,"radius","0.5");chain(spawn,collider,mass);wire(spawn,entity,"result",mass,"target");val(spawn,mass,"value","1");
                const auto bounce=add(spawn,"api:Entity:set_bounce:Entity@,float",1420,340);chain(spawn,mass,bounce);wire(spawn,entity,"result",bounce,"target");val(spawn,bounce,"value","0.62");
            }
            note(spawn,flight?"AIRCRAFT | A jet built from a fuselage, wing, tail, fin and canopy model, each its own entity. No rigid body; flight is directly controlled.":"BALL | Native sphere appearance and 0.5 m sphere collider; 1 kg mass and 0.62 bounce enable gravity and collision response.");
            const auto hero=var(drive,"hero",false,30,240),move=add(drive,"api:Input:Input::get_move:",30,420);
            if(flight)
            {
                const auto mouse=add(drive,"api:Input:Input::get_mouseMove:",30,600),pad=add(drive,"api:Input:Input::padRight:uint",30,760),yaw=var(drive,"yaw",false,340,240),pitch=var(drive,"pitch",false,340,420);
                val(drive,pad,"pad","0");
                const auto y=add(drive,"player:yaw",700,240),p=add(drive,"player:pitch",700,580),setY=var(drive,"yaw",true,1100,60),setP=var(drive,"pitch",true,1450,60);
                for(size_t n:{y,p}){wire(drive,mouse,"result",n,"mouse");wire(drive,pad,"result",n,"pad");wire(drive,0,"arg_dt",n,"dt");}
                wire(drive,yaw,"value",y,"yaw");wire(drive,pitch,"value",p,"pitch");
                chain(drive,0,setY);wire(drive,y,"result",setY,"value");chain(drive,setY,setP);wire(drive,p,"result",setP,"value");
                const auto place=add(drive,"api:Entity:get_place:Entity@",340,780),speed=var(drive,"speed",false,340,950),next=add(drive,"player:flight-position",1150,420),set=add(drive,"api:Entity:set_place:Entity@,Vec3",1810,60);
                wire(drive,hero,"value",place,"target");wire(drive,place,"result",next,"place");wire(drive,move,"result",next,"move");wire(drive,yaw,"value",next,"yaw");wire(drive,pitch,"value",next,"pitch");const auto boost=add(drive,"api:Input:Input::held:string",340,1130),fastSpeed=add(drive,"multiply:float",700,1130),chosenSpeed=add(drive,"select:float",1080,1130);val(drive,boost,"action","fire");wire(drive,speed,"value",fastSpeed,"a");val(drive,fastSpeed,"b","1.8");wire(drive,boost,"result",chosenSpeed,"condition");wire(drive,fastSpeed,"result",chosenSpeed,"true");wire(drive,speed,"value",chosenSpeed,"false");wire(drive,chosenSpeed,"result",next,"speed");wire(drive,0,"arg_dt",next,"dt");
                chain(drive,setP,set);wire(drive,hero,"value",set,"target");wire(drive,next,"result",set,"value");
                const auto angles=add(drive,"player:angles",1500,420),face=add(drive,"api:Entity:set_angles:Entity@,Vec3",2180,60);wire(drive,yaw,"value",angles,"yaw");chain(drive,set,face);wire(drive,hero,"value",face,"target");wire(drive,angles,"result",face,"value");
            }
            else
            {
                const auto force=var(drive,"driveStrength",false,30,590),impulse=add(drive,"player:ball-impulse",380,240),push=add(drive,"api:Entity:push:Entity@,Vec3",780,60);
                wire(drive,move,"result",impulse,"move");wire(drive,force,"value",impulse,"strength");wire(drive,0,"arg_dt",impulse,"dt");chain(drive,0,push);wire(drive,hero,"value",push,"target");wire(drive,impulse,"result",push,"impulse");
                const auto grounded=add(drive,"api:Entity:get_onGround:Entity@",30,800),jumpInput=add(drive,"api:Input:Input::pressed:string",380,800),both=add(drive,"and:bool",740,800),jumpBranch=add(drive,"branch",1140,60),jumpPush=add(drive,"api:Entity:push:Entity@,Vec3",1500,60);
                wire(drive,hero,"value",grounded,"target");val(drive,jumpInput,"action","accept");wire(drive,grounded,"result",both,"a");wire(drive,jumpInput,"result",both,"b");chain(drive,push,jumpBranch);wire(drive,both,"result",jumpBranch,"condition");wire(drive,jumpBranch,"true",jumpPush,"in");wire(drive,hero,"value",jumpPush,"target");val(drive,jumpPush,"impulse","0,4.5,0");
            }
            note(drive,flight?"FLY | WASD / left stick moves along the yaw and pitch heading; mouse / right stick steers. Forward movement climbs or descends with pitch. Altitude is clamped above the floor.":"DRIVE | WASD / left stick applies a horizontal impulse scaled by delta time. Native rigid-body physics handles inertia, gravity and obstacle collisions.");
            const auto ch=var(camera,"hero",false,30,240),target=add(camera,"api:Entity:get_place:Entity@",340,240),dist=var(camera,"cameraDistance",false,340,440),offset=add(camera,"player:chase-camera",700,240),cam=add(camera,"api:Space:Space::camera:Vec3,Vec3,float",1100,60);
            wire(camera,ch,"value",target,"target");wire(camera,target,"result",offset,"pivot");wire(camera,dist,"value",offset,"distance");
            if(flight){const auto yaw=var(camera,"yaw",false,30,420);wire(camera,yaw,"value",offset,"yaw");}else val(camera,offset,"yaw","0");
            val(camera,offset,"pitch","-25");chain(camera,0,cam);wire(camera,offset,"result",cam,"from");wire(camera,target,"result",cam,"to");val(camera,cam,"angle","65");
            note(camera,"CAMERA | Follows behind. Change cameraDistance.");
            const auto courseHero=var(course,"hero",false,24,220),coursePlace=add(course,"api:Entity:get_place:Entity@",340,220);
            wire(course,courseHero,"value",coursePlace,"target");
            const auto x=add(course,"vec3:x",700,220),y=add(course,"vec3:y",700,400),z=add(course,"vec3:z",700,580);
            for(size_t axis:{x,y,z})wire(course,coursePlace,"result",axis,"target");
            const auto cp=var(course,"checkpoint",false,24,800),active=add(course,"less:float",340,800);
            wire(course,cp,"value",active,"a");val(course,active,"b","3");
            const auto time=var(course,"elapsed",false,24,1000),plus=add(course,"add:float",340,1000),keepTime=add(course,"select:float",700,1000),setTime=var(course,"elapsed",true,340,60);
            wire(course,time,"value",plus,"a");wire(course,0,"arg_dt",plus,"b");wire(course,active,"result",keepTime,"condition");wire(course,plus,"result",keepTime,"true");wire(course,time,"value",keepTime,"false");chain(course,0,setTime);wire(course,keepTime,"result",setTime,"value");
            const auto first=add(course,"equal:float",1060,800),second=add(course,"equal:float",1060,980),z2=add(course,"select:float",1420,800),centreZ=add(course,"select:float",1780,800);
            wire(course,cp,"value",first,"a");val(course,first,"b","0");wire(course,cp,"value",second,"a");val(course,second,"b","1");
            wire(course,second,"result",z2,"condition");val(course,z2,"true","-25");val(course,z2,"false","-30");
            wire(course,first,"result",centreZ,"condition");val(course,centreZ,"true","-8");wire(course,z2,"result",centreZ,"false");
            const auto deltaZ=add(course,"subtract:float",2140,580);wire(course,z,"result",deltaZ,"a");wire(course,centreZ,"result",deltaZ,"b");
            const auto window=[&](size_t source,const char* lo,const char* hi,float posX,float posY)
            {
                const auto low=add(course,"greater_equal:float",posX,posY),high=add(course,"less_equal:float",posX,posY+180),both=add(course,"and:bool",posX+350,posY);
                wire(course,source,"result",low,"a");val(course,low,"b",lo);wire(course,source,"result",high,"a");val(course,high,"b",hi);wire(course,low,"result",both,"a");wire(course,high,"result",both,"b");return both;
            };
            const auto xOK=window(x,"-2.2","2.2",1060,220),yOK=window(y,flight?"1.2":"0.1",flight?"4.8":"2.4",1780,220),zOK=window(deltaZ,"-1","1",2500,580);
            const auto xy=add(course,"and:bool",2860,220),xyz=add(course,"and:bool",3220,220),eligible=add(course,"and:bool",3580,220),gate=add(course,"branch",1060,60);
            wire(course,xOK,"result",xy,"a");wire(course,yOK,"result",xy,"b");wire(course,xy,"result",xyz,"a");wire(course,zOK,"result",xyz,"b");wire(course,xyz,"result",eligible,"a");wire(course,active,"result",eligible,"b");
            chain(course,setTime,gate);wire(course,eligible,"result",gate,"condition");
            const auto nextCP=add(course,"add:float",3940,220),setCP=var(course,"checkpoint",true,1420,60),rumble=add(course,"api:Input:Input::rumble:float,float,int",1780,60);
            wire(course,cp,"value",nextCP,"a");val(course,nextCP,"b","1");wire(course,gate,"true",setCP,"in");wire(course,nextCP,"result",setCP,"value");chain(course,setCP,rumble);val(course,rumble,"strength","0.4");val(course,rumble,"seconds","0.12");
            const auto resetInput=add(course,"api:Input:Input::pressed:string",2140,1000),resetBranch=add(course,"branch",2140,60),resetCall=add(course,"call:function",2500,60,"ResetCourse");
            val(course,resetInput,"action","alternate");wire(course,gate,"then",resetBranch,"in");wire(course,resetInput,"result",resetBranch,"condition");wire(course,resetBranch,"true",resetCall,"in");
            note(course,"COURSE | Three gates in order, then the timer stops.");
            const auto resetHero=var(reset,"hero",false,24,220),resetPos=add(reset,"api:Entity:set_place:Entity@,Vec3",340,60);
            chain(reset,0,resetPos);wire(reset,resetHero,"value",resetPos,"target");val(reset,resetPos,"value",flight?"0,4,0":"0,1,0");
            size_t resetTail=resetPos;
            if(flight)
            {
                const auto resetYaw=var(reset,"yaw",true,1060,60),resetPitch=var(reset,"pitch",true,1420,60);
                chain(reset,resetTail,resetYaw);val(reset,resetYaw,"value","0");chain(reset,resetYaw,resetPitch);val(reset,resetPitch,"value","0");resetTail=resetPitch;
            }
            else{const auto clearMotion=add(reset,"api:Entity:set_motion:Entity@,Vec3",700,60);chain(reset,resetTail,clearMotion);wire(reset,resetHero,"value",clearMotion,"target");val(reset,clearMotion,"value","0,0,0");resetTail=clearMotion;}
            const auto resetCP=var(reset,"checkpoint",true,1780,60),resetTime=var(reset,"elapsed",true,2140,60);
            chain(reset,resetTail,resetCP);val(reset,resetCP,"value","0");chain(reset,resetCP,resetTime);val(reset,resetTime,"value","0");
            note(reset,"RESET | Back to the start.");
            const auto hudCP=var(courseHUD,"checkpoint",false,24,220),hudTime=var(courseHUD,"elapsed",false,24,420);
            const auto rect=[&](size_t prev,float posX,const char* left,const char* top,const char* width,const char* height,const char* color)
            {
                const auto n=add(courseHUD,"api:Canvas:rect:Canvas@,float,float,float,float,Color",posX,60);
                chain(courseHUD,prev,n);wire(courseHUD,0,"arg_surface",n,"target");val(courseHUD,n,"x",left);val(courseHUD,n,"y",top);val(courseHUD,n,"w",width);val(courseHUD,n,"h",height);val(courseHUD,n,"color",color);return n;
            };
            size_t hudTail=rect(0,340,"470","26","340","64","0.05,0.09,0.15,0.85");
            for(size_t i=0;i<3;++i)
            {
                const auto passed=add(courseHUD,"greater:float",340+float(i)*720,260),color=add(courseHUD,"select:Color",700+float(i)*720,260);
                wire(courseHUD,hudCP,"value",passed,"a");val(courseHUD,passed,"b",std::to_string(i).c_str());
                wire(courseHUD,passed,"result",color,"condition");val(courseHUD,color,"true","0.2,0.95,0.55,1");val(courseHUD,color,"false","0.28,0.44,0.52,1");
                hudTail=rect(hudTail,700+float(i)*720,std::to_string(490+i*102).c_str(),"40","94","22","1,1,1,1");wire(courseHUD,color,"result",hudTail,"color");
            }
            const auto scaled=add(courseHUD,"multiply:float",2500,260),clamp=add(courseHUD,"api:Maths:clamp:float,float,float",2860,260);
            wire(courseHUD,hudTime,"value",scaled,"a");val(courseHUD,scaled,"b","5");wire(courseHUD,scaled,"result",clamp,"value");val(courseHUD,clamp,"low","0");val(courseHUD,clamp,"high","300");
            hudTail=rect(hudTail,2860,"490","70","300","6","0.18,0.23,0.29,1");hudTail=rect(hudTail,3220,"490","70","0","6","0.9,0.65,0.2,1");wire(courseHUD,clamp,"result",hudTail,"w");
            note(courseHUD,"HUD | Gates passed and time.");
            if(!ok)return false;
            std::string source,bytes;
            if(!compileBlueprint(candidate,source,error)||!candidate.serialize(bytes,error))return false;
            BlueprintDocument checked;if(!checked.load(bytes.data(),bytes.size(),error))return false;
            document=std::move(checked);error.clear();return true;
        }
        const bool third=id=="third-person",lab=id=="hud-lab";
        if(id!="first-person"&&!third&&!lab){error="Unknown project template.";return false;}
        candidate.name=lab?"Meter HUD Lab":third?"Third Person":"First Person";
        bool ok=true;
        const auto field=[&](const char* command){if(ok&&!candidate.editVariableDeclaration("Screen",command,error)){ok=false;error=std::string(command)+": "+error;}};
        field("field hero:Entity@");field("field yaw:float=0");field("field pitch:float=0");
        field("field walkSpeed:float=4.6");field("field jumpSpeed:float=6.4");field("field eyeHeight:float=1.55");
        field("field mouseSensitivity:float=0.2");field("field gamepadYawSpeed:float=130");field("field gamepadPitchSpeed:float=100");
        field("field groundGrip:float=14");field("field airGrip:float=4");field("field weapon:Entity@");field("field muzzle:Entity@");field("field aimFov:float=48");field("field hipFov:float=72");field("field shotRange:float=60");field("field rounds:float=8");field("field cooldown:float=0");field("field reloadTime:float=1.4");field("field shotInterval:float=0.2");field("field hitFlash:float=0");if(third){field("field cameraDistance:float=5");field("field modelYawOffset:float=180");}
        const auto fn=[&](const char* name,bool delta=false)
        {
            const auto index=candidate.graphs.size();
            ok=ok&&candidate.addFunction(name,error);
            if(delta)ok=ok&&candidate.setFunctionSignature(index,{{"dt","float"}},"void",error);
            return index;
        };
        const auto arena=fn("BuildArena"),spawn=fn("SpawnCharacter"),look=fn("UpdateLook",true),
            movement=fn("UpdateMovement",true),camera=fn("UpdateCamera"),hud=fn("DrawHUD"),obstacle=fn("AddObstacle"),weapon=fn("UpdateWeapon"),weaponState=fn("UpdateWeaponState",true);
        ok=ok&&candidate.setFunctionSignature(hud,{{"surface","Canvas@"}},"void",error)&&
            candidate.setFunctionSignature(obstacle,{{"name","string"},{"place","Vec3"},{"size","Vec3"},{"color","Color"}},"void",error);
        // Each function owns one compact, documented task. World-space layout leaves
        // room for variable-width titles and both left and right pin columns.
        const auto add=[&](size_t g,const char* kind,float x,float y,const char* target="")
        {if(!ok)return size_t(0);const auto n=candidate.graphs[g].nodes.size();ok=candidate.addNode(g,kind,x,y,error,target);if(!ok)error+=std::string(" kind=")+kind;return n;};
        const auto variable=[&](size_t g,const char* name,bool setter,float x,float y)
        {if(!ok)return size_t(0);const auto n=candidate.graphs[g].nodes.size();ok=candidate.addVariableNode(g,name,false,setter,x,y,error);return n;};
        const auto wire=[&](size_t g,size_t from,const char* out,size_t to,const char* in)
        {if(ok)ok=candidate.connect(g,from,out,to,in,error);};
        const auto value=[&](size_t g,size_t n,const char* pin,const char* text)
        {if(ok)ok=candidate.setInputValue(g,n,pin,text,error);};
        const auto chain=[&](size_t g,size_t from,size_t to){wire(g,from,"then",to,"in");};
        const auto note=[&](size_t g,const char* description)
        {
            if(!ok)return;
            std::vector<size_t> members;
            for(size_t i=0;i<candidate.graphs[g].nodes.size();++i)members.push_back(i);
            ok=candidate.addComment(g,members,description,error);
        };
        const auto build=add(0,"call:function",320,60,"BuildArena"),player=add(0,"call:function",650,60,"SpawnCharacter");
        chain(0,0,build);chain(0,build,player);

        const auto inputLook=add(1,"call:function",340,60,"UpdateLook"),move=add(1,"call:function",680,60,"UpdateMovement"),
            view=add(1,"call:function",1020,60,"UpdateCamera"),dt=add(1,"event:delta",24,250);
        chain(1,0,inputLook);chain(1,inputLook,move);chain(1,move,view);
        wire(1,dt,"value",inputLook,"arg_dt");wire(1,dt,"value",move,"arg_dt");
        const auto armState=add(1,"call:function",1360,60,"UpdateWeaponState"),arm=add(1,"call:function",1720,60,"UpdateWeapon");chain(1,view,armState);chain(1,armState,arm);wire(1,dt,"value",armState,"arg_dt");
        note(1,"FRAME UPDATE | Look, move, aim the camera, run the weapon. Every frame.");
        const auto canvasPin=add(2,"event:canvas",24,240),design=add(2,"api:Canvas:design:Canvas@,float,float",340,60),
            draw=add(2,"render:space",700,60),overlay=add(2,"call:function",1040,60,"DrawHUD");
        chain(2,0,design);wire(2,canvasPin,"value",design,"target");value(2,design,"width","1280");value(2,design,"height","720");
        const auto bloom=add(2,"api:Canvas:bloom:Canvas@,float,float,float",870,200);
        chain(2,design,draw);chain(2,draw,bloom);wire(2,canvasPin,"value",bloom,"target");value(2,bloom,"strength","0.55");value(2,bloom,"threshold","0.72");
        chain(2,bloom,overlay);wire(2,canvasPin,"value",overlay,"arg_surface");
        note(2,"RENDER | Draws the level, adds bloom, then the HUD on top.");
        for(size_t g:{size_t(3),size_t(4),size_t(5)})
        {
            const auto lock=add(g,"api:Input:Input::lockMouse:bool",360,60);
            value(g,lock,"locked",g==4?"true":"false");chain(g,0,lock);
            note(g,g==4?"RESUME | Recapture mouse for first-person controls after the engine menu closes.":"RELEASE MOUSE | Restore normal pointer behavior while the game is suspended or exiting.");
        }
        const auto ground=add(arena,"api:Space:Space::ground:float",340,60);
        value(arena,ground,"height","0");chain(arena,0,ground);
        const auto sky=add(arena,"api:Space:Space::sky:Color,Color",680,60);chain(arena,ground,sky);
        value(arena,sky,"top","0.05,0.08,0.19,1");value(arena,sky,"horizon","0.93,0.5,0.3,1");
        const auto ambient=add(arena,"api:Space:Space::ambient:Color,Color",1080,60);chain(arena,sky,ambient);value(arena,ambient,"sky","0.48,0.55,0.76,1");value(arena,ambient,"ground","0.32,0.26,0.26,1");
        const auto sun=add(arena,"api:Space:Space::sun:Vec3,Color",1480,60);chain(arena,ambient,sun);
        value(arena,sun,"direction","0.55,0.5,0.45");value(arena,sun,"color","1,0.76,0.54,1");
        const auto haze=add(arena,"api:Space:Space::fog:Color,float,float",1880,60);chain(arena,sun,haze);
        value(arena,haze,"color","0.5,0.32,0.34,1");value(arena,haze,"start","24");value(arena,haze,"end","95");
        const auto shade=add(arena,"api:Space:Space::shadows:float,float",2280,60);chain(arena,haze,shade);
        value(arena,shade,"strength","0.65");value(arena,shade,"distance","40");
        // Each prop is a model with a box collider of the same size. Names used by the weapon stay stable.
        struct Marker{const char* name;const char* place;const char* body;};
        #define NX_PROP(model,cube) "\"model\":\"shared:model/studio-" model ".glb\",\"cube\":[" cube "],\"wall\":true"
        #define NX_ENEMY "\"model\":\"shared:model/studio-enemy.glb\",\"animate\":\"idle\",\"cube\":[0.7,1.8,0.5],\"colliderAt\":[0,0.9,0],\"wall\":true"
        #define NX_BLOCK(size) "\"shape\":\"box\",\"size\":[" size "],\"color\":[0.27,0.31,0.39,1],\"cube\":[1,1,1],\"wall\":true"
        #define NX_LAMP NX_PROP("lamp","0.7,4,0.7") ",\"light\":[1,0.72,0.42,1],\"range\":9"
        #define NX_TOWER "\"model\":\"shared:model/studio-tower.glb\""
        const Marker markers[]={
            {"Orange marker","0,0.8,-7",NX_PROP("crate","1.6,1.6,1.6")},
            {"Blue marker","-7,1.3,-12",NX_PROP("container-blue","6,2.6,2.4")},
            {"Green marker","7,1.3,-12",NX_PROP("container-red","6,2.6,2.4")},
            {"North wall","0,1.6,-20",NX_PROP("wall","40,3.2,1")},
            {"South wall","0,1.6,20",NX_PROP("wall","40,3.2,1")},
            {"West wall","-20,1.6,0",NX_PROP("wall-side","1,3.2,40")},
            {"East wall","20,1.6,0",NX_PROP("wall-side","1,3.2,40")},
            {"West gallery","-11,0.35,-5",NX_BLOCK("8,0.7,10")},
            {"East gallery","11,0.35,-5",NX_BLOCK("8,0.7,10")},
            {"West cover","-8,1.25,-5",NX_PROP("barrier-side","0.7,1.1,2.4")},
            {"East cover","8,1.25,-5",NX_PROP("barrier-side","0.7,1.1,2.4")},
            {"Range target A","-3,0,-9",NX_ENEMY},
            {"Range target B","3,0,-9",NX_ENEMY},
            {"Enemy sentry","-11,0.7,-8",NX_ENEMY},
            {"Range backdrop","0,1.3,-17",NX_PROP("container-red","6,2.6,2.4")},
            {"Range header","0,3.9,-17",NX_PROP("container-blue","6,2.6,2.4")},
            {"Gate left","-4,2,5",NX_LAMP},
            {"Gate right","4,2,5",NX_LAMP},
            {"Crate east","11,1.5,-3",NX_PROP("crate","1.6,1.6,1.6")},
            {"Crate west","-12,0.8,6",NX_PROP("crate","1.6,1.6,1.6")},
            {"Cover south","8,0.55,8",NX_PROP("barrier","2.4,1.1,0.7")},
            {"Traversal step 1",third?"-5,0.2,9":"-6,0.2,9",NX_BLOCK("3,0.4,2")},
            {"Traversal step 2","-5,0.5,11",NX_BLOCK("3,1,2")},
            {"Traversal platform","-5,0.8,14",NX_BLOCK("4,1.6,4")},
            {"West light column","-16,2,-14",NX_LAMP},
            {"East light column","16,2,-14",NX_LAMP},
            {"Skyline A","-28,9,-32",NX_TOWER},
            {"Skyline B","-9,9,-38",NX_TOWER},
            {"Skyline C","13,9,-34",NX_TOWER},
            {"Skyline D","31,9,-22",NX_TOWER},
            {"Skyline E","-32,9,10",NX_TOWER},
            {"Skyline F","33,9,9",NX_TOWER}};
        #undef NX_PROP
        #undef NX_ENEMY
        #undef NX_BLOCK
        #undef NX_LAMP
        #undef NX_TOWER
        constexpr size_t markerCount=sizeof(markers)/sizeof(markers[0]);
        if(ok)
        {
            std::vector<BlueprintDocument::VisualAsset> assets;
            assets.push_back({"actor-1","actor","Arena floor","{\"entities\":[{\"name\":\"Arena floor\",\"model\":\"shared:model/studio-floor.glb\"}]}",{}});
            for(size_t i=0;i<markerCount;++i)
            {
                const auto& marker=markers[i];
                const auto json=std::string("{\"entities\":[{\"name\":\"")+marker.name+"\","+marker.body+"}]}";
                assets.push_back({"actor-"+std::to_string(i+2),"actor",marker.name,json,{}});
            }
            ok=candidate.replaceVisualAssets(assets,error);
        }
        // The level is built by one small function per kind of thing, so each graph stays readable.
        struct Area{const char* function;const char* about;};
        constexpr Area areas[]={
            {"BuildYard","YARD | Floor, walls and lamps: the edges of the play space."},
            {"BuildCover","COVER | Containers, crates, barriers and raised galleries."},
            {"BuildTargets","TARGETS | The soldiers and crate you can shoot. Names matter to UpdateWeapon."},
            {"BuildTraversal","JUMPING | Two steps up to a platform."},
            {"BuildSkyline","SKYLINE | Distant towers, for looks only."}};
        const auto areaOf=[](const std::string& name)->size_t
        {
            const auto has=[&](const char* word){return name.find(word)!=std::string::npos;};
            if(has("wall")||has("Gate")||has("light column"))return 0;
            if(has("Range target")||has("Enemy")||has("Orange marker"))return 2;
            if(has("Traversal"))return 3;
            if(has("Skyline"))return 4;
            return 1;
        };
        size_t tail=player;
        for(size_t area=0;area<sizeof(areas)/sizeof(areas[0])&&ok;++area)
        {
            const auto builder=fn(areas[area].function);
            const auto call=add(0,"call:function",static_cast<float>(area%3)*340,260+static_cast<float>(area/3)*180,areas[area].function);
            chain(0,tail,call);tail=call;
            size_t last=0,placed=0;
            for(size_t i=0;i<markerCount+1&&ok;++i)
            {
                if((i?areaOf(markers[i-1].name):size_t(0))!=area)continue;
                const auto actor=add(builder,"actor:spawn-asset",380+static_cast<float>(placed%4)*440,60+static_cast<float>(placed/4)*300);
                chain(builder,last,actor);last=actor;++placed;
                value(builder,actor,"id",("actor-"+std::to_string(i+1)).c_str());value(builder,actor,"place",i?markers[i-1].place:"0,0,0");
            }
            note(builder,areas[area].about);
        }
        note(0,"START | Sky, player, then the level area by area.");
        note(arena,"SKY | Ground, sunset sky, sun, haze and shadows.");
        const auto box=add(obstacle,"spawn:box",380,60),collider=add(obstacle,"api:Entity:cube:Entity@,Vec3,uint,uint",820,60);
        chain(obstacle,0,box);chain(obstacle,box,collider);
        for(const char* pin:{"name","place","size","color"})
        {
            const auto arg=std::string("arg_")+pin;
            wire(obstacle,0,arg.c_str(),box,pin);
        }
        wire(obstacle,box,"result",collider,"target");value(obstacle,collider,"size","1,1,1");
        const auto wall=add(obstacle,"api:Entity:set_wall:Entity@,bool",1260,60);chain(obstacle,collider,wall);wire(obstacle,box,"result",wall,"target");value(obstacle,wall,"value","true");
        note(obstacle,"OBSTACLE | Reusable: makes a solid box. Call it for your own walls.");
        const auto entity=add(spawn,"api:Space:Space::spawn:Vec3",340,60);
        value(spawn,entity,"place","0,0.2,0");chain(spawn,0,entity);
        const auto keep=variable(spawn,"hero",true,680,60);chain(spawn,entity,keep);wire(spawn,entity,"result",keep,"value");
        const auto name=add(spawn,"api:Entity:set_name:Entity@,string",1020,60);
        chain(spawn,keep,name);wire(spawn,entity,"result",name,"target");value(spawn,name,"value","Player");
        const auto capsule=add(spawn,"api:Entity:capsule:Entity@,float,float,uint,uint",1380,60);
        chain(spawn,name,capsule);wire(spawn,entity,"result",capsule,"target");value(spawn,capsule,"radius","0.35");value(spawn,capsule,"height","1.7");value(spawn,capsule,"group","1");
        const auto offset=add(spawn,"api:Entity:set_colliderAt:Entity@,Vec3",340,330);
        chain(spawn,capsule,offset);wire(spawn,entity,"result",offset,"target");value(spawn,offset,"value","0,0.85,0");
        const auto walker=add(spawn,"api:Entity:set_walker:Entity@,bool",700,330);
        chain(spawn,offset,walker);wire(spawn,entity,"result",walker,"target");value(spawn,walker,"value","true");
        const auto mass=add(spawn,"api:Entity:set_mass:Entity@,float",1060,330);
        chain(spawn,walker,mass);wire(spawn,entity,"result",mass,"target");value(spawn,mass,"value","60");
        const auto model=add(spawn,"api:Assets:Assets::model:string",340,590);
        chain(spawn,mass,model);value(spawn,model,"name",third?"shared:model/studio-soldier.glb":"shared:model/studio-body.glb");
        const auto apply=add(spawn,"api:Entity:model:Entity@,Model@",740,590);
        chain(spawn,model,apply);wire(spawn,entity,"result",apply,"target");wire(spawn,model,"result",apply,"model");
        size_t finishModel=apply;
        if(third){const auto surfaces=add(spawn,"api:Entity:set_twoSided:Entity@,bool",1100,590);chain(spawn,apply,surfaces);wire(spawn,entity,"result",surfaces,"target");value(spawn,surfaces,"value","true");finishModel=surfaces;}
        // A weapon and its muzzle flash: entities the weapon graph places each frame.
        const auto prop=[&](const char* variableName,const char* label,const char* asset,float y,size_t after)
        {
            const auto made=add(spawn,"api:Space:Space::spawn:Vec3",1460,y),keep=variable(spawn,variableName,true,1820,y),
                name=add(spawn,"api:Entity:set_name:Entity@,string",2180,y),load=add(spawn,"api:Assets:Assets::model:string",2540,y),
                give=add(spawn,"api:Entity:model:Entity@,Model@",2900,y);
            chain(spawn,after,made);value(spawn,made,"place","0,-10,0");chain(spawn,made,keep);wire(spawn,made,"result",keep,"value");
            chain(spawn,keep,name);wire(spawn,made,"result",name,"target");value(spawn,name,"value",label);
            chain(spawn,name,load);value(spawn,load,"name",asset);chain(spawn,load,give);
            wire(spawn,made,"result",give,"target");wire(spawn,load,"result",give,"model");
            return give;
        };
        const auto keepGun=prop("weapon","Training blaster",third?"shared:model/studio-rifle.glb":"shared:model/studio-viewmodel.glb",590,finishModel);
        const auto keepFlash=prop("muzzle","Muzzle flash","shared:model/studio-flash.glb",850,keepGun);
        const auto lock=add(spawn,"api:Input:Input::lockMouse:bool",2180,590);chain(spawn,keepFlash,lock);value(spawn,lock,"locked","true");
        note(spawn,"PLAYER | Body, collision, model and weapon. Keyboard and pad.");
        const auto mouse=add(look,"api:Input:Input::get_mouseMove:",24,300),pad=add(look,"api:Input:Input::padRight:uint",24,460);
        value(look,pad,"pad","0");
        const auto yaw=variable(look,"yaw",false,300,300),pitch=variable(look,"pitch",false,300,460);
        const auto sense=variable(look,"mouseSensitivity",false,300,620),ys=variable(look,"gamepadYawSpeed",false,300,780),
            ps=variable(look,"gamepadPitchSpeed",false,300,940);
        const auto turnYaw=add(look,"player:yaw",640,270),turnPitch=add(look,"player:pitch",640,640);
        for(size_t turn:{turnYaw,turnPitch})
        {
            wire(look,mouse,"result",turn,"mouse");wire(look,pad,"result",turn,"pad");
            wire(look,0,"arg_dt",turn,"dt");wire(look,sense,"value",turn,"mouseSensitivity");
        }
        wire(look,yaw,"value",turnYaw,"yaw");wire(look,ys,"value",turnYaw,"padSpeed");
        wire(look,pitch,"value",turnPitch,"pitch");wire(look,ps,"value",turnPitch,"padSpeed");
        const auto setYaw=variable(look,"yaw",true,1120,60),setPitch=variable(look,"pitch",true,1480,60);
        chain(look,0,setYaw);chain(look,setYaw,setPitch);wire(look,turnYaw,"result",setYaw,"value");wire(look,turnPitch,"result",setPitch,"value");
        note(look,"LOOK | Mouse or right stick turns. Speeds are variables.");
        const auto hero=variable(movement,"hero",false,24,240),motion=add(movement,"api:Entity:get_motion:Entity@",340,240),
            onGround=add(movement,"api:Entity:get_onGround:Entity@",340,390),stick=add(movement,"api:Input:Input::get_move:",340,540),
            jump=add(movement,"api:Input:Input::pressed:string",340,690),heading=variable(movement,"yaw",false,24,390);
        wire(movement,hero,"value",motion,"target");wire(movement,hero,"value",onGround,"target");value(movement,jump,"action","accept");
        const auto speed=variable(movement,"walkSpeed",false,24,540),jumpSpeed=variable(movement,"jumpSpeed",false,24,690),
            grip=variable(movement,"groundGrip",false,24,840),air=variable(movement,"airGrip",false,340,840);
        const auto calculate=add(movement,"player:motion",750,250),set=add(movement,"api:Entity:set_motion:Entity@,Vec3",1260,60);
        wire(movement,motion,"result",calculate,"motion");wire(movement,stick,"result",calculate,"move");wire(movement,heading,"value",calculate,"yaw");
        wire(movement,0,"arg_dt",calculate,"dt");wire(movement,onGround,"result",calculate,"grounded");wire(movement,jump,"result",calculate,"jump");
        wire(movement,speed,"value",calculate,"speed");wire(movement,jumpSpeed,"value",calculate,"jumpSpeed");
        wire(movement,grip,"value",calculate,"groundGrip");wire(movement,air,"value",calculate,"airGrip");
        chain(movement,0,set);wire(movement,hero,"value",set,"target");wire(movement,calculate,"result",set,"value");
        if(third)
        {
            const auto x=add(movement,"vec2:x",800,620),y=add(movement,"vec2:y",800,760),xx=add(movement,"multiply:float",1100,620),
                yy=add(movement,"multiply:float",1100,760),pace=add(movement,"add:float",1400,620),moving=add(movement,"greater:float",1700,420),
                clip=add(movement,"select:string",2040,420),play=add(movement,"api:Entity:animate:Entity@,string,bool,float",2380,60);
            wire(movement,stick,"result",x,"target");wire(movement,stick,"result",y,"target");
            wire(movement,x,"result",xx,"a");wire(movement,x,"result",xx,"b");wire(movement,y,"result",yy,"a");wire(movement,y,"result",yy,"b");
            wire(movement,xx,"result",pace,"a");wire(movement,yy,"result",pace,"b");
            wire(movement,pace,"result",moving,"a");value(movement,moving,"b","0.04");wire(movement,moving,"result",clip,"condition");
            value(movement,clip,"true","run");value(movement,clip,"false","idle");
            chain(movement,set,play);wire(movement,hero,"value",play,"target");wire(movement,clip,"result",play,"name");
            value(movement,play,"loop","true");value(movement,play,"change","0.2");
        }
        note(movement,"MOVE | WASD or left stick, Space or A to jump. Tune walkSpeed, jumpSpeed.");
        const auto ch=variable(camera,"hero",false,24,240),feet=add(camera,"api:Entity:get_place:Entity@",340,240),
            cy=variable(camera,"yaw",false,24,410),cp=variable(camera,"pitch",false,24,570),height=variable(camera,"eyeHeight",false,340,410);
        const auto eye=add(camera,"player:eye",700,240),target=add(camera,"player:target",1080,240),
            angles=add(camera,"player:angles",700,510),face=add(camera,"api:Entity:set_angles:Entity@,Vec3",340,60),
            cam=add(camera,"api:Space:Space::camera:Vec3,Vec3,float",1480,60);
        wire(camera,ch,"value",feet,"target");wire(camera,feet,"result",eye,"feet");wire(camera,height,"value",eye,"height");
        wire(camera,eye,"result",target,"eye");wire(camera,cy,"value",target,"yaw");wire(camera,cp,"value",target,"pitch");
        wire(camera,cy,"value",angles,"yaw");if(third){const auto modelHeading=variable(camera,"modelYawOffset",false,340,730);wire(camera,modelHeading,"value",angles,"modelYawOffset");}wire(camera,angles,"result",face,"value");wire(camera,ch,"value",face,"target");
        chain(camera,0,face);chain(camera,face,cam);if(third){const auto chase=add(camera,"player:chase-camera",1080,550),distance=variable(camera,"cameraDistance",false,700,730);wire(camera,eye,"result",chase,"pivot");wire(camera,cy,"value",chase,"yaw");wire(camera,cp,"value",chase,"pitch");wire(camera,distance,"value",chase,"distance");wire(camera,chase,"result",cam,"from");wire(camera,eye,"result",cam,"to");}else{wire(camera,eye,"result",cam,"from");wire(camera,target,"result",cam,"to");}const auto aim=add(camera,"api:Input:Input::held:string",24,900),aimFov=variable(camera,"aimFov",false,340,900),hipFov=variable(camera,"hipFov",false,340,1080),fov=add(camera,"select:float",700,900);value(camera,aim,"action","alternate");wire(camera,aim,"result",fov,"condition");wire(camera,aimFov,"value",fov,"true");wire(camera,hipFov,"value",fov,"false");wire(camera,fov,"result",cam,"angle");
        note(camera,third?"CAMERA | Follows behind. Change cameraDistance to frame it.":"CAMERA | At eye height. Change eyeHeight or hipFov.");
        const auto horizontal=add(hud,"api:Canvas:line:Canvas@,float,float,float,float,float,Color",360,60),
            vertical=add(hud,"api:Canvas:line:Canvas@,float,float,float,float,float,Color",830,60);
        chain(hud,0,horizontal);chain(hud,horizontal,vertical);
        for(size_t line:{horizontal,vertical})
        {
            wire(hud,0,"arg_surface",line,"target");value(hud,line,"thickness","2");
            value(hud,line,"color","1,1,1,0.9");
            value(hud,line,"x1",line==horizontal?"632":"640");value(hud,line,"x2",line==horizontal?"648":"640");
            value(hud,line,"y1",line==horizontal?"360":"352");value(hud,line,"y2",line==horizontal?"360":"368");
        }
        const auto flash=variable(hud,"hitFlash",false,24,300),flashing=add(hud,"greater:float",340,300),reticleColor=add(hud,"select:Color",700,300);
        wire(hud,flash,"value",flashing,"a");value(hud,flashing,"b","0");wire(hud,flashing,"result",reticleColor,"condition");value(hud,reticleColor,"true","0.15,1,0.4,1");value(hud,reticleColor,"false","1,1,1,0.9");
        wire(hud,reticleColor,"result",horizontal,"color");wire(hud,reticleColor,"result",vertical,"color");
        const auto ammo=variable(hud,"rounds",false,24,540);size_t hudTail=vertical;
        for(size_t i=0;i<8;++i)
        {
            const auto loaded=add(hud,"greater:float",340+float(i)*700,540),tint=add(hud,"select:Color",700+float(i)*700,540),segment=add(hud,"api:Canvas:rect:Canvas@,float,float,float,float,Color",1300+float(i)*700,60);
            wire(hud,ammo,"value",loaded,"a");value(hud,loaded,"b",std::to_string(i).c_str());wire(hud,loaded,"result",tint,"condition");value(hud,tint,"true","0.2,0.8,0.95,1");value(hud,tint,"false","0.12,0.18,0.23,0.8");
            chain(hud,hudTail,segment);hudTail=segment;wire(hud,0,"arg_surface",segment,"target");value(hud,segment,"x",std::to_string(974+i*30).c_str());value(hud,segment,"y","640");value(hud,segment,"w","24");value(hud,segment,"h","22");wire(hud,tint,"result",segment,"color");
        }
        note(hud,"HUD | Crosshair and ammo bar.");
        const auto decay=[&](const char* name,size_t prev,float px)
        {
            const auto old=variable(weaponState,name,false,24,220+px/4),subtract=add(weaponState,"subtract:float",px,260),clamp=add(weaponState,"api:Maths:clamp:float,float,float",px+350,260),store=variable(weaponState,name,true,px+700,60);
            wire(weaponState,old,"value",subtract,"a");wire(weaponState,0,"arg_dt",subtract,"b");wire(weaponState,subtract,"result",clamp,"value");value(weaponState,clamp,"low","0");value(weaponState,clamp,"high","60");
            chain(weaponState,prev,store);wire(weaponState,clamp,"result",store,"value");return store;
        };
        const auto decayCooldown=decay("cooldown",0,340),decayFlash=decay("hitFlash",decayCooldown,1420);
        const auto stateRounds=variable(weaponState,"rounds",false,24,760),stateCooldown=variable(weaponState,"cooldown",false,24,920),empty=add(weaponState,"less_equal:float",340,760),ready=add(weaponState,"less_equal:float",340,920),reloading=add(weaponState,"and:bool",700,760),reloadBranch=add(weaponState,"branch",2500,60),refill=variable(weaponState,"rounds",true,2860,60);
        wire(weaponState,stateRounds,"value",empty,"a");value(weaponState,empty,"b","0");wire(weaponState,stateCooldown,"value",ready,"a");value(weaponState,ready,"b","0");
        wire(weaponState,empty,"result",reloading,"a");wire(weaponState,ready,"result",reloading,"b");chain(weaponState,decayFlash,reloadBranch);wire(weaponState,reloading,"result",reloadBranch,"condition");wire(weaponState,reloadBranch,"true",refill,"in");value(weaponState,refill,"value","8");
        note(weaponState,"MAGAZINE | Decrease shot/reload and hit-flash timers by delta time. Refill eight rounds when the empty magazine reload timer finishes.");
        // Shared editable training blaster. Use native camera-aligned picking and
        // change only range targets, not scenery or arbitrary actors.
        const auto shooter=variable(weapon,"hero",false,24,260),gunRef=variable(weapon,"weapon",false,24,440);
        const auto feetAt=add(weapon,"api:Entity:get_place:Entity@",340,260),eyeH=variable(weapon,"eyeHeight",false,24,620),
            weaponYaw=variable(weapon,"yaw",false,24,800),elevation=variable(weapon,"pitch",false,24,980);
        const auto eyeAt=add(weapon,"player:eye",700,260),direction=add(weapon,"player:target",700,520),
            rightYaw=add(weapon,"add:float",340,800),right=add(weapon,"player:target",700,850);
        wire(weapon,shooter,"value",feetAt,"target");wire(weapon,feetAt,"result",eyeAt,"feet");wire(weapon,eyeH,"value",eyeAt,"height");
        value(weapon,direction,"eye","0,0,0");wire(weapon,weaponYaw,"value",direction,"yaw");wire(weapon,elevation,"value",direction,"pitch");
        wire(weapon,weaponYaw,"value",rightYaw,"a");value(weapon,rightYaw,"b","90");value(weapon,right,"eye","0,0,0");wire(weapon,rightYaw,"result",right,"yaw");value(weapon,right,"pitch","0");
        const auto forwardOffset=add(weapon,"multiply:Vec3",1080,520),sideOffset=add(weapon,"multiply:Vec3",1080,850);
        wire(weapon,direction,"result",forwardOffset,"a");
        const auto kickTime=variable(weapon,"cooldown",false,340,1700),kickLimit=add(weapon,"api:Maths:clamp:float,float,float",700,1700),kick=add(weapon,"multiply:float",1080,1700),push=add(weapon,"add:float",1450,1700);
        wire(weapon,kickTime,"value",kickLimit,"value");value(weapon,kickLimit,"low","0");value(weapon,kickLimit,"high","0.2");
        wire(weapon,kickLimit,"result",kick,"a");value(weapon,kick,"b","-0.35");wire(weapon,kick,"result",push,"a");value(weapon,push,"b",third?"0.35":"0");
        wire(weapon,push,"result",forwardOffset,"b");
        wire(weapon,right,"result",sideOffset,"a");value(weapon,sideOffset,"b",third?"0.52":"0");
        const auto offset1=add(weapon,"add:Vec3",1450,260),offset2=add(weapon,"add:Vec3",1810,260),offset3=add(weapon,"add:Vec3",2170,260);
        wire(weapon,eyeAt,"result",offset1,"a");wire(weapon,forwardOffset,"result",offset1,"b");
        wire(weapon,offset1,"result",offset2,"a");wire(weapon,sideOffset,"result",offset2,"b");
        wire(weapon,offset2,"result",offset3,"a");
        const auto magazine=variable(weapon,"rounds",false,340,1880),spent=add(weapon,"less_equal:float",700,1880),dip=add(weapon,"select:Vec3",1450,1880);
        wire(weapon,magazine,"value",spent,"a");value(weapon,spent,"b","0");wire(weapon,spent,"result",dip,"condition");
        value(weapon,dip,"true",third?"0,-0.75,0":"0,-0.22,0");value(weapon,dip,"false",third?"0,-0.45,0":"0,0,0");
        wire(weapon,dip,"result",offset3,"b");
        const auto position=add(weapon,"api:Entity:set_place:Entity@,Vec3",2550,60),orient=add(weapon,"api:Entity:face:Entity@,Vec3,float",2910,60);
        chain(weapon,0,position);wire(weapon,gunRef,"value",position,"target");wire(weapon,offset3,"result",position,"value");
        chain(weapon,position,orient);wire(weapon,gunRef,"value",orient,"target");wire(weapon,direction,"result",orient,"direction");
        const auto flashRef=variable(weapon,"muzzle",false,2550,2100),flashPlace=add(weapon,"api:Entity:set_place:Entity@,Vec3",2910,2100),
            flashFace=add(weapon,"api:Entity:face:Entity@,Vec3,float",3270,2100),since=variable(weapon,"cooldown",false,2550,2300),
            interval=variable(weapon,"shotInterval",false,2550,2460),age=add(weapon,"subtract:float",2910,2300),fresh=add(weapon,"greater:float",3270,2300),
            early=add(weapon,"less_equal:float",3270,2460),lit=add(weapon,"and:bool",3630,2300),size=add(weapon,"select:Vec3",3990,2300),
            show=add(weapon,"api:Entity:set_size:Entity@,Vec3",4350,2100);
        chain(weapon,orient,flashPlace);wire(weapon,flashRef,"value",flashPlace,"target");wire(weapon,offset3,"result",flashPlace,"value");
        chain(weapon,flashPlace,flashFace);wire(weapon,flashRef,"value",flashFace,"target");wire(weapon,direction,"result",flashFace,"direction");
        // Lit for the first 0.11 s of the shot interval; the long reload timer never lights it.
        wire(weapon,interval,"value",age,"a");value(weapon,age,"b","0.11");wire(weapon,since,"value",fresh,"a");wire(weapon,age,"result",fresh,"b");
        wire(weapon,since,"value",early,"a");wire(weapon,interval,"value",early,"b");wire(weapon,fresh,"result",lit,"a");wire(weapon,early,"result",lit,"b");
        wire(weapon,lit,"result",size,"condition");value(weapon,size,"true",third?"0.001,0.001,0.001":"1,1,1");value(weapon,size,"false","0.001,0.001,0.001");
        chain(weapon,flashFace,show);wire(weapon,flashRef,"value",show,"target");wire(weapon,size,"result",show,"value");
        const auto mouseFire=add(weapon,"api:Input:Input::mouseDown:uint",2550,440),padFire=add(weapon,"api:Input:Input::padTriggers:uint",2550,900),trigger=add(weapon,"vec2:y",2910,900),triggerDown=add(weapon,"greater:float",3270,900),keyFire=add(weapon,"api:Input:Input::key:string",2550,1100),inputEither=add(weapon,"or:bool",3630,900),inputAny=add(weapon,"or:bool",3990,900);
        value(weapon,mouseFire,"button","0");value(weapon,padFire,"pad","0");wire(weapon,padFire,"result",trigger,"target");wire(weapon,trigger,"result",triggerDown,"a");value(weapon,triggerDown,"b","0.4");value(weapon,keyFire,"name","F");
        wire(weapon,mouseFire,"result",inputEither,"a");wire(weapon,triggerDown,"result",inputEither,"b");wire(weapon,inputEither,"result",inputAny,"a");wire(weapon,keyFire,"result",inputAny,"b");
        const auto shotCooldown=variable(weapon,"cooldown",false,2550,1300),shotRounds=variable(weapon,"rounds",false,2550,1480),canFire=add(weapon,"less_equal:float",2910,1300),loaded=add(weapon,"greater:float",2910,1480),available=add(weapon,"and:bool",3270,1300),wantsShot=add(weapon,"and:bool",4350,900),fire=add(weapon,"branch",3270,60);
        wire(weapon,shotCooldown,"value",canFire,"a");value(weapon,canFire,"b","0");wire(weapon,shotRounds,"value",loaded,"a");value(weapon,loaded,"b","0");wire(weapon,canFire,"result",available,"a");wire(weapon,loaded,"result",available,"b");wire(weapon,available,"result",wantsShot,"a");wire(weapon,inputAny,"result",wantsShot,"b");chain(weapon,show,fire);wire(weapon,wantsShot,"result",fire,"condition");
        const auto subtractRound=add(weapon,"subtract:float",3630,1300),consume=variable(weapon,"rounds",true,3630,60),noRounds=add(weapon,"less_equal:float",3990,1300),reloadDelay=variable(weapon,"reloadTime",false,3630,1480),shotDelay=variable(weapon,"shotInterval",false,3990,1480),delay=add(weapon,"select:float",4350,1300),setDelay=variable(weapon,"cooldown",true,3990,60);
        wire(weapon,shotRounds,"value",subtractRound,"a");value(weapon,subtractRound,"b","1");wire(weapon,fire,"true",consume,"in");wire(weapon,subtractRound,"result",consume,"value");
        wire(weapon,shotRounds,"value",noRounds,"a");value(weapon,noRounds,"b","0");wire(weapon,noRounds,"result",delay,"condition");wire(weapon,reloadDelay,"value",delay,"true");wire(weapon,shotDelay,"value",delay,"false");chain(weapon,consume,setDelay);wire(weapon,delay,"result",setDelay,"value");
        size_t origin=eyeAt;
        if(third)
        {
            const auto distance=variable(weapon,"cameraDistance",false,340,1180);
            origin=add(weapon,"player:chase-camera",1080,1180);
            wire(weapon,eyeAt,"result",origin,"pivot");wire(weapon,weaponYaw,"value",origin,"yaw");wire(weapon,elevation,"value",origin,"pitch");wire(weapon,distance,"value",origin,"distance");
        }
        const auto range=variable(weapon,"shotRange",false,1810,650),ray=add(weapon,"multiply:Vec3",2170,650),end=add(weapon,"add:Vec3",2550,650);
        wire(weapon,direction,"result",ray,"a");wire(weapon,range,"value",ray,"b");wire(weapon,origin,"result",end,"a");wire(weapon,ray,"result",end,"b");
        const auto pick=add(weapon,"api:Space:Space::pick:Vec3,Vec3,uint,Entity@:Vec3 out",4350,60);
        chain(weapon,setDelay,pick);wire(weapon,origin,"result",pick,"from");wire(weapon,end,"result",pick,"to");wire(weapon,shooter,"value",pick,"except");
        const auto valid=add(weapon,"actor:valid",3630,400),hit=add(weapon,"branch",4070,60);
        wire(weapon,pick,"result",valid,"entity");chain(weapon,pick,hit);wire(weapon,valid,"result",hit,"condition");
        const auto hitName=add(weapon,"api:Entity:get_name:Entity@",4070,400),eqA=add(weapon,"equal:string",4450,400),eqB=add(weapon,"equal:string",4450,620),eqC=add(weapon,"equal:string",4450,840),either=add(weapon,"or:bool",4820,400),any=add(weapon,"or:bool",5180,400);
        wire(weapon,pick,"result",hitName,"target");
        for(size_t eq:{eqA,eqB,eqC})wire(weapon,hitName,"result",eq,"a");
        value(weapon,eqA,"b","Range target A");value(weapon,eqB,"b","Range target B");value(weapon,eqC,"b","Orange marker");
        const auto eqD=add(weapon,"equal:string",4450,1060),anyTarget=add(weapon,"or:bool",5350,620);
        wire(weapon,hitName,"result",eqD,"a");value(weapon,eqD,"b","Enemy sentry");wire(weapon,any,"result",anyTarget,"a");wire(weapon,eqD,"result",anyTarget,"b");
        wire(weapon,eqA,"result",either,"a");wire(weapon,eqB,"result",either,"b");wire(weapon,either,"result",any,"a");wire(weapon,eqC,"result",any,"b");
        const auto targetHit=add(weapon,"branch",5520,60),paint=add(weapon,"api:Entity:set_color:Entity@,Color",5880,60);
        wire(weapon,hit,"true",targetHit,"in");wire(weapon,anyTarget,"result",targetHit,"condition");
        wire(weapon,targetHit,"true",paint,"in");wire(weapon,pick,"result",paint,"target");value(weapon,paint,"value","0.12,0.9,0.42,1");
        const auto markFlash=variable(weapon,"hitFlash",true,6240,60),haptic=add(weapon,"api:Input:Input::rumble:float,float,int",6600,60);// Soldiers fall over when hit; the crate stays put.
        const auto soldierHit=add(weapon,"or:bool",5520,900),enemy=add(weapon,"or:bool",5520,1060),pose=add(weapon,"select:Vec3",5880,900),
            fall=add(weapon,"api:Entity:set_angles:Entity@,Vec3",6240,420);
        wire(weapon,either,"result",soldierHit,"a");wire(weapon,eqD,"result",soldierHit,"b");
        wire(weapon,soldierHit,"result",enemy,"a");value(weapon,enemy,"b","false");
        wire(weapon,enemy,"result",pose,"condition");value(weapon,pose,"true","-84,0,0");value(weapon,pose,"false","0,0,0");
        chain(weapon,paint,fall);wire(weapon,pick,"result",fall,"target");wire(weapon,pose,"result",fall,"value");chain(weapon,fall,markFlash);value(weapon,markFlash,"value","0.18");chain(weapon,markFlash,haptic);value(weapon,haptic,"strength","0.35");value(weapon,haptic,"seconds","0.1");
        note(weapon,"WEAPON | Click, F or right trigger. Tune shotInterval, reloadTime.");
        if(!ok)return false;
        std::string source,bytes;
        if(lab&&ok)
        {
            field("field health:float=100");field("field stamina:float=100");field("field onPlate:int=-1");
            const auto plates=fn("BuildPlates"),step=fn("StepOnPlate"),update=fn("UpdatePlates"),meters=fn("UpdateMeters");
            ok=ok&&candidate.setFunctionSignature(step,{{"id","int"},{"centre","Vec3"},{"healthChange","float"},{"staminaChange","float"}},"void",error);
            struct Plate{const char* name;const char* place;const char* color;const char* health;const char* stamina;};
            const Plate list[]={{"Health down","0,0.04,-3.5","0.55,0.05,0.08,1","-25","0"},{"Health up","-2.2,0.04,-3.5","1,0.35,0.45,1","25","0"},
                {"Stamina down","2.2,0.04,-3.5","0.5,0.36,0.04,1","0","-25"},{"Stamina up","4.4,0.04,-3.5","0.5,0.95,0.3,1","0","25"},
                {"Both down","-1.4,0.04,3","0.25,0.1,0.35,1","-10","-10"},{"Both up","1.4,0.04,3","0.2,0.8,0.95,1","50","50"}};
            size_t made=0,walked=0;
            for(int i=0;i<6&&ok;++i)
            {
                const auto box=add(plates,"spawn:box",380.f+440.f*static_cast<float>(i%3),60.f+360.f*static_cast<float>(i/3));
                chain(plates,made,box);made=box;
                value(plates,box,"name",list[i].name);value(plates,box,"place",list[i].place);value(plates,box,"size","1.7,0.08,1.7");value(plates,box,"color",list[i].color);
                const auto on=add(update,"call:function",340.f+440.f*static_cast<float>(i%3),60.f+360.f*static_cast<float>(i/3),"StepOnPlate");
                chain(update,walked,on);walked=on;
                value(update,on,"arg_id",std::to_string(i).c_str());value(update,on,"arg_centre",list[i].place);
                value(update,on,"arg_healthChange",list[i].health);value(update,on,"arg_staminaChange",list[i].stamina);
            }
            note(plates,"PLATES | Six pads on the floor. Move or recolour them here.");
            note(update,"CHECK EVERY PLATE | Position, then percent added to health and to stamina.");
            // One plate: it acts once as you step on, and again only after you step off.
            const auto who=variable(step,"hero",false,24,260),feet=add(step,"api:Entity:get_place:Entity@",340,260),
                far=add(step,"vec3:distance",680,260),near=add(step,"less:float",1000,260),inside=add(step,"branch",340,60);
            wire(step,who,"value",feet,"target");wire(step,feet,"result",far,"target");wire(step,0,"arg_centre",far,"other");
            wire(step,far,"result",near,"a");value(step,near,"b","1.05");chain(step,0,inside);wire(step,near,"result",inside,"condition");
            const auto last=variable(step,"onPlate",false,24,460),same=add(step,"equal:int",340,460),fresh=add(step,"branch",680,60);
            wire(step,last,"value",same,"a");wire(step,0,"arg_id",same,"b");
            wire(step,inside,"true",fresh,"in");wire(step,same,"result",fresh,"condition");
            const auto mark=variable(step,"onPlate",true,1020,60);wire(step,fresh,"false",mark,"in");wire(step,0,"arg_id",mark,"value");
            size_t tailNode=mark;float x=1360;
            for(const char* stat:{"health","stamina"})
            {
                const auto now=variable(step,stat,false,x,460),sum=add(step,"add:float",x+320,460),
                    held=add(step,"api:Maths:clamp:float,float,float",x+640,460),set=variable(step,stat,true,x+640,60);
                wire(step,now,"value",sum,"a");wire(step,0,(std::string("arg_")+stat+"Change").c_str(),sum,"b");
                wire(step,sum,"result",held,"value");value(step,held,"low","0");value(step,held,"high","100");
                chain(step,tailNode,set);tailNode=set;wire(step,held,"result",set,"value");x+=1280;
            }
            const auto left=add(step,"branch",680,760),again=add(step,"equal:int",340,760),was=variable(step,"onPlate",false,24,760),clear=variable(step,"onPlate",true,1020,760);
            wire(step,inside,"false",left,"in");wire(step,was,"value",again,"a");wire(step,0,"arg_id",again,"b");wire(step,again,"result",left,"condition");
            wire(step,left,"true",clear,"in");value(step,clear,"value","-1");
            note(step,"ONE PLATE | Stepping on applies the change once, kept between 0 and 100 percent.");
            size_t shown=0;float y=60;
            for(const auto& bar:{std::pair<const char*,const char*>{"healthBar","health"},{"staminaBar","stamina"},{"staminaRing","stamina"}})
            {
                const auto find=add(meters,"api:Ui:Ui::find:string",360,y),now=variable(meters,bar.second,false,24,y+300),
                    part=add(meters,"divide:float",340,y+300),set=add(meters,"api:Widget:set_value:Widget@,float",760,y);
                value(meters,find,"id",bar.first);wire(meters,now,"value",part,"a");value(meters,part,"b","100");
                chain(meters,shown,find);chain(meters,find,set);shown=set;wire(meters,find,"result",set,"target");wire(meters,part,"result",set,"value");y+=480;
            }
            note(meters,"METERS | Show each amount on its picture bar. Add your own bar by copying a row.");
            const auto build=add(0,"call:function",1020,620,"BuildPlates");chain(0,tail,build);tail=build;
            const auto check=add(1,"call:function",2080,60,"UpdatePlates"),show=add(1,"call:function",2440,60,"UpdateMeters");chain(1,arm,check);chain(1,check,show);
            const std::string bar=",\"backImage\":\"asset:bar_back.png\",\"frameImage\":\"asset:bar_frame.png\",\"shineImage\":\"asset:bar_shine.png\",\"width\":220,\"height\":20,\"self\":\"start\"";
            const std::string page="[{\"column\":[{\"space\":0,\"grow\":1},"
                "{\"label\":\"HEALTH\",\"style\":\"small\",\"id\":\"healthTitle\"},"
                "{\"progress\":1,\"id\":\"healthBar\",\"fillImage\":\"asset:health_fill.png\",\"trailColor\":\"#FFE9A8\",\"lowColor\":\"#FF6060\",\"lowAt\":0.3"+bar+"},"
                "{\"label\":\"STAMINA\",\"style\":\"small\",\"id\":\"staminaTitle\"},"
                "{\"progress\":1,\"id\":\"staminaBar\",\"fillImage\":\"asset:stamina_fill.png\",\"trailColor\":\"#FFFFFF\",\"segments\":4,\"shineBlend\":\"add\",\"shineSpeed\":0.5"+bar+"},"
                "{\"progress\":1,\"id\":\"staminaRing\",\"fillImage\":\"asset:ring_fill.png\",\"backImage\":\"asset:ring_back.png\",\"fillMode\":\"radial\",\"width\":44,\"height\":44,\"self\":\"start\"}"
                "],\"id\":\"hud\",\"style\":\"plain\",\"padding\":18,\"gap\":3,\"grow\":1}]";
            ok=ok&&candidate.replaceVisualAssets([&]{auto all=candidate.visualAssets();
                all.push_back({"theme-90","theme","HUD colours","{\"styles\":{\"small\":{\"text\":\"#FFFFFF\"}}}",{}});
                all.push_back({"widget-91","widget","Meter HUD",page,{"theme-90"}});return all;}(),error)&&
                candidate.connectVisualWidget("Screen","widget-91",error);
        }
        if(!ok){error="Meter HUD Lab: "+error;return false;}
        if(!compileBlueprint(candidate,source,error)||!candidate.serialize(bytes,error))return false;
        BlueprintDocument checked;
        if(!checked.load(bytes.data(),bytes.size(),error))return false;
        document=std::move(checked);error.clear();return true;
    }
    std::vector<BlueprintReferenceEntry> blueprintReferenceCatalogue(Platform& p)
    {
        std::vector<BlueprintReferenceEntry> result;
        for(const char* id:studioReferenceIds)
        {
            BlueprintReferenceEntry entry{id,id,"",""};
            FileData data;JsonTree tree;
            if(p.readFile(("showcase/"+entry.id+"/screen.json").c_str(),data,MemTag::General)&&data.size<=64*1024&&tree.parse(reinterpret_cast<const char*>(data.data),data.size))
            {
                const auto root=tree.root();
                if(root["title"].isString()&&*root["title"].text())entry.title=root["title"].text();
                if(root["description"].isString())entry.description=root["description"].text();
                if(root["category"].isString())entry.category=root["category"].text();
            }
            result.push_back(std::move(entry));
        }
        return result;
    }
    bool blueprintReferenceSource(Platform& p,const std::string& id,std::string& source,std::string& error)
    {
        if(!referenceId(id)){error="Unknown permanent Redux reference.";return false;}
        FileData data;
        if(!p.readFile(("showcase/"+id+"/main.as").c_str(),data,MemTag::General)||!data.size||data.size>512*1024)
        {error="Bundled reference source is missing or oversized.";return false;}
        source.assign(reinterpret_cast<const char*>(data.data),data.size);
        error.clear();return true;
    }
    namespace
    {
        // Folds a long left-to-right graph into rows, so a starter opens readable instead of as one thin strip.
        void wrapWideGraph(BlueprintDocument& document,BlueprintDocument::Graph& graph)
        {
            constexpr float kRow=1100.f,kGap=140.f;
            const size_t count=graph.nodes.size();
            if(count<2||graph.comments.size()>1||(!graph.comments.empty()&&graph.comments.front().width>0))return;
            float left=graph.nodes.front().x,right=left;
            for(const auto& n:graph.nodes){left=std::min(left,n.x);right=std::max(right,n.x);}
            if(right-left<=kRow*1.5f)return;
            const auto tall=[&](size_t i)
            {
                BlueprintNodeSpec spec;size_t pins=4;
                if(document.nodeSpec(graph,graph.nodes[i],spec))pins=std::max(spec.inputs.size(),spec.outputs.size());
                return std::max(72.f,46.f+22.f*static_cast<float>(pins));
            };
            // A plain chain of steps reads best as a tidy two-column page, values under the step that uses them.
            {
                const size_t none=count;
                std::vector<size_t> next(count,none),steps;std::vector<bool> exec(count,false),follows(count,false);
                bool linear=true;
                for(const auto& l:graph.links)if(l.input=="in")
                {
                    if(next[l.from]!=none||follows[l.to])linear=false;
                    next[l.from]=l.to;follows[l.to]=true;exec[l.from]=exec[l.to]=true;
                }
                for(size_t i=0;i<count;++i)if(exec[i]&&!follows[i])for(size_t at=i;at!=none&&steps.size()<=count;at=next[at])steps.push_back(at);
                const size_t values=static_cast<size_t>(std::count(exec.begin(),exec.end(),false));
                if(linear&&steps.size()>=4&&steps.size()+values==count&&values<=steps.size())
                {
                    std::vector<bool> placed=exec;
                    const float x=left;float y=graph.nodes[steps.front()].y;
                    for(size_t at=0;at<steps.size();at+=2)
                    {
                        float lowest=y;
                        for(size_t column=0;column<2&&at+column<steps.size();++column)
                        {
                            const size_t step=steps[at+column];
                            auto& node=graph.nodes[step];node.x=x+static_cast<float>(column)*600.f;node.y=y;
                            float below=y+tall(step)+30.f;
                            for(const auto& l:graph.links)if(l.to==step&&!placed[l.from])
                            {placed[l.from]=true;graph.nodes[l.from].x=node.x;graph.nodes[l.from].y=below;below+=tall(l.from)+30.f;}
                            lowest=std::max(lowest,below);
                        }
                        y=lowest+70.f;
                    }
                    // Values that only feed other values sit at the foot of the page.
                    for(size_t i=0;i<count;++i)if(!placed[i]){graph.nodes[i].x=x;graph.nodes[i].y=y;y+=tall(i)+30.f;}
                    for(auto& l:graph.links)l.route.clear();
                    return;
                }
            }
            std::vector<size_t> row(count);std::vector<bool> runs(count,false);
            for(size_t i=0;i<count;++i)row[i]=static_cast<size_t>((graph.nodes[i].x-left)/kRow);
            for(const auto& l:graph.links)if(l.input=="in")runs[l.from]=runs[l.to]=true;
            // A value node stays on the row of whatever it feeds.
            for(size_t pass=0;pass<4;++pass)for(const auto& l:graph.links)if(!runs[l.from])row[l.from]=row[l.to];
            const size_t rows=*std::max_element(row.begin(),row.end())+1;
            std::vector<float> top(rows,1000000.f),bottom(rows,-1000000.f),shift(rows,0.f);
            for(size_t i=0;i<count;++i)
            {
                BlueprintNodeSpec spec;size_t pins=4;
                if(document.nodeSpec(graph,graph.nodes[i],spec))pins=std::max(spec.inputs.size(),spec.outputs.size());
                top[row[i]]=std::min(top[row[i]],graph.nodes[i].y);
                bottom[row[i]]=std::max(bottom[row[i]],graph.nodes[i].y+std::max(72.f,46.f+22.f*static_cast<float>(pins)));
            }
            float next=top[0]<bottom[0]?top[0]:0.f;
            for(size_t r=0;r<rows;++r)if(top[r]<=bottom[r]){shift[r]=next-top[r];next+=bottom[r]-top[r]+kGap;}
            for(size_t i=0;i<count;++i){graph.nodes[i].x-=static_cast<float>(row[i])*kRow;graph.nodes[i].y+=shift[row[i]];}
            for(auto& l:graph.links)l.route.clear();
        }
    }
    bool blueprintProjectTemplate(const std::string& id,BlueprintDocument& document,std::string& error)
    {
        if(!buildProjectTemplate(id,document,error))return false;
        for(auto& graph:document.graphs)wrapWideGraph(document,graph);
        return true;
    }

    bool blueprintReferenceDocument(Platform& p,const std::string& id,BlueprintDocument& document,std::string& original,std::string& expanded,bool& adapted,std::string& error)
    {
        std::string source,resolved;
        if(!blueprintReferenceSource(p,id,source,error))return false;
        const auto base="showcase/"+id+"/";
        FileData manifest;
        if(!p.readFile((base+"screen.json").c_str(),manifest,MemTag::General)||!manifest.size||manifest.size>64*1024)
        {error="Bundled screen manifest is missing or oversized.";return false;}
        if(!resolveBlueprintIncludes(source,id+"/main.as",[&](const std::string& name,std::string& bytes)
        {
            const auto path=name.rfind("asset:",0)==0?base+"asset/"+name.substr(6):name.rfind("engine:",0)==0?"engine/"+name.substr(7):"showcase/shared/"+name.substr(7);
            FileData file;
            if(!p.readFile(path.c_str(),file,MemTag::General)||!file.size||file.size>512*1024)return false;
            bytes.assign(reinterpret_cast<const char*>(file.data),file.size);return true;
        },resolved,error))return false;
        BlueprintDocument candidate;
        if(!importBlueprintScreen(resolved,candidate,error))return false;
        if(!candidate.importScreenManifest("Screen",std::string(reinterpret_cast<const char*>(manifest.data),manifest.size),error))return false;
        candidate.name="Redux "+id;
        candidate.markRecovered();document=std::move(candidate);original=std::move(source);expanded=std::move(resolved);adapted=false;error.clear();return true;
    }
    bool blueprintStageReferenceMedia(Platform& p,const std::string& root,const std::string& id,std::string& error)
    {
        if(!referenceId(id)||!blueprintAssetRoot(root)){error="Invalid reference media request.";return false;}
        const auto local=id+"/asset/",shared=std::string("shared/");
        const auto localDest=root+"/Screen/asset",sharedDest=root+"/_global";
        if(!blueprintEnsureAssetFolder(p,root,"Screen",error)||!ensure(p,sharedDest)||!ensure(p,localDest+"/studio-reference"))
        {error="Cannot create private reference media folders.";return false;}
        size_t total=0;
        for(const char* entry:studioReferenceMedia)
        {
            const std::string path=entry;
            const bool isShared=path.rfind(shared,0)==0;
            if(!isShared&&path.rfind(local,0)!=0)continue;
            const auto relative=path.substr(isShared?shared.size():local.size());
            const auto dest=isShared?sharedDest:localDest;
            size_t at=0;
            while(at<relative.size())
            {
                const auto slash=relative.find('/',at);
                if(!blueprintAssetName(relative.substr(at,slash==std::string::npos?slash:slash-at),slash!=std::string::npos))
                {error="Native asset name requires portable-path support: "+path;return false;}
                if(slash==std::string::npos)break;
                if(!ensure(p,dest+"/"+relative.substr(0,slash))){error="Cannot create reference asset folder.";return false;}
                at=slash+1;
            }
            if(!copy(p,"showcase/"+path,"own/"+dest+"/"+relative,total,error))return false;
        }
        return copy(p,"showcase/"+id+"/main.as","own/"+localDest+"/studio-reference/original.as",total,error)&&
            copy(p,"showcase/"+id+"/screen.json","own/"+localDest+"/studio-reference/screen-original.json",total,error);
    }
    bool blueprintStageTemplateMedia(Platform& p,const std::string& root,const std::string& id,std::string& error)
    {
        if(id=="blank"||id=="hud-health"||id=="bouncing-sphere"||id=="digger"||id=="lighting-lab"||id=="physics-playground"){error.clear();return true;}
        if(id=="redux-tiles")
        {
            if(!blueprintAssetRoot(root)||!ensure(p,root+"/Screen")||!ensure(p,root+"/Screen/asset")||!ensure(p,root+"/Screen/asset/reference"))
            {error="Cannot create Redux Tiles asset folders.";return false;}
            size_t total=0;const auto dest="own/"+root+"/Screen/asset/";
            return copy(p,"showcase/tiles/asset/scene.json",dest+"scene.json",total,error)&&
                copy(p,"showcase/tiles/asset/terrain.png",dest+"terrain.png",total,error)&&
                copy(p,"showcase/tiles/main.as",dest+"reference/tiles-original.as",total,error)&&
                copy(p,"showcase/tiles/screen.json",dest+"reference/screen-original.json",total,error);
        }
        // Name prefixes of the built-in models each template uses.
        const char* wanted=id=="first-person"||id=="third-person"||id=="hud-lab"?"viewmodel flash rifle soldier body enemy crate barrier container floor wall lamp tower":
            id=="flight"?"jet gate finish rail tower control hangar slalom":id=="rolling-ball"?"gate finish rail tower control hangar slalom":
            id=="cinematic"?"enemy container lamp tower":id=="terrain-lab"?"tree":nullptr;
        if(!wanted||!blueprintAssetRoot(root)){error="Invalid template media request.";return false;}
        if(!ensure(p,root+"/_global")||!ensure(p,root+"/_global/model"))
        {error="Cannot create template model folder.";return false;}
        if(id=="hud-lab")
        {
            const auto folder=root+"/Screen/asset";
            if(!ensure(p,root+"/Screen")||!ensure(p,folder)){error="Cannot create the HUD picture folder.";return false;}
            for(const auto& picture:hudTextures)
            {
                const auto dest="own/"+folder+"/"+picture.name;
                if(p.fileTime(dest.c_str())||!p.writeFile(dest.c_str(),picture.bytes,picture.size))
                {error=std::string("Cannot write HUD picture ")+picture.name;return false;}
            }
        }
        const std::string needs=std::string(" ")+wanted+" ";
        for(const auto& model:studioModels)
        {
            // "studio-gate-post.glb" belongs to the group "gate".
            const std::string name=model.name,group=name.substr(7,name.find_first_of("-.",7)-7);
            if(needs.find(" "+group+" ")==std::string::npos)continue;
            const auto dest="own/"+root+"/_global/model/"+model.name;
            if(p.fileTime(dest.c_str())||!p.writeFile(dest.c_str(),model.bytes,model.size))
            {error=std::string("Cannot write template model ")+model.name;return false;}
        }
        return true;
    }
    bool blueprintAudioAsset(const std::string& relative)
    {
        if(relative.empty()||relative.size()>90)return false;
        size_t at=0;unsigned depth=0;
        for(;;)
        {
            const auto slash=relative.find('/',at);
            if(!blueprintAssetName(relative.substr(at,slash==std::string::npos?slash:slash-at),slash!=std::string::npos))return false;
            if(slash==std::string::npos)break;
            if(++depth>4)return false;
            at=slash+1;
        }
        return relative.ends_with(".wav")||relative.ends_with(".ogg")||relative.ends_with(".adpcm");
    }
    bool blueprintLoadAudioClip(Platform& p,const std::string& root,const std::string& screen,
        const std::string& relative,BlueprintAudioClip& clip,std::string& error)
    {
        if(!blueprintAssetRoot(root)||!folderId(screen)||!blueprintAudioAsset(relative))
        {error="Invalid audio asset path.";return false;}
        FileData file;
        if(!p.readFile(("own/"+root+"/"+screen+"/asset/"+relative).c_str(),file,MemTag::General)||!file.size||file.size>8*1024*1024)
        {error="Cannot read audio asset (8 MiB file limit).";return false;}
        AudioOwner<SoundData,freeSound> sound(loadSound(file.data,file.size));
        if(!sound||sound->kind==SoundKind::Stream||sound->rate<8000||sound->rate>48000||sound->channels<1||sound->channels>2)
        {error="Use a native WAV, Ogg or cooked ADPCM clip at 8-48 kHz.";return false;}
        u32 frames=0;
        const size_t limit=static_cast<size_t>(sound->rate)*12*sound->channels*sizeof(i16);
        i16* pcm=decodeAllBytes(*sound,frames,limit);
        if(!pcm||!frames){memFree(pcm);error="Cannot decode audio or clip exceeds 12 seconds.";return false;}
        BlueprintAudioClip candidate;
        candidate.rate=sound->rate;candidate.channels=sound->channels;
        candidate.pcm.assign(pcm,pcm+static_cast<size_t>(frames)*sound->channels);memFree(pcm);
        clip=std::move(candidate);error.clear();return true;
    }
    bool blueprintEditAudioClip(const BlueprintAudioClip& clip,const BlueprintClipEdit& edit,
        const BlueprintTone& output,std::string& wav,std::string& error)
    {
        if(!toneValid(output,error))return false;
        const auto valid=[](float v,float lo,float hi){return std::isfinite(v)&&v>=lo&&v<=hi;};
        if(clip.channels<1||clip.channels>2||clip.rate<8000||clip.rate>48000||
            clip.pcm.empty()||clip.pcm.size()%clip.channels||
            clip.pcm.size()/clip.channels>static_cast<size_t>(clip.rate)*12||
            !valid(edit.start,0,1)||!valid(edit.end,0,1)||edit.start>=edit.end||
            !valid(edit.gain,0,2)||!valid(edit.fadeIn,0,1)||!valid(edit.fadeOut,0,1))
        {error="Invalid clip or edit range.";return false;}
        const auto n=static_cast<unsigned>(clip.pcm.size()/clip.channels);
        const auto start=std::min(n-1,static_cast<unsigned>(std::round(static_cast<double>(edit.start)*n)));
        const auto end=std::min(n,std::max(start+1,static_cast<unsigned>(std::round(static_cast<double>(edit.end)*n))));
        const unsigned count=end-start;
        float peak=0;
        if(edit.normalize)for(unsigned i=start;i<end;++i)for(unsigned ch=0;ch<clip.channels;++ch)
            peak=std::max(peak,std::abs(static_cast<float>(clip.pcm[i*clip.channels+ch])));
        const float gain=edit.gain*(edit.normalize&&peak>0?32767.f/peak:1.f);
        const unsigned frames=std::max(1u,static_cast<unsigned>(std::round(static_cast<double>(count)*kMixRate/clip.rate)));
        std::vector<float> stereo(static_cast<size_t>(frames)*2);
        const auto get=[&](unsigned frame,unsigned channel)
        {
            const unsigned source=edit.reverse?end-1-frame:start+frame;
            return static_cast<float>(clip.pcm[source*clip.channels+std::min(channel,clip.channels-1)]);
        };
        for(unsigned i=0;i<frames;++i)
        {
            const double pos=std::min(static_cast<double>(count-1),static_cast<double>(i)*clip.rate/kMixRate);
            const auto lo=static_cast<unsigned>(pos),hi=std::min(count-1,lo+1);
            const float frac=static_cast<float>(pos-lo);
            const float progress=frames>1?static_cast<float>(i)/(frames-1):0;
            const float envelope=std::min(edit.fadeIn>0?std::min(1.f,progress/edit.fadeIn):1.f,
                edit.fadeOut>0?std::min(1.f,(1-progress)/edit.fadeOut):1.f);
            for(unsigned ch=0;ch<2;++ch)
                stereo[2*i+ch]=(get(lo,ch)+(get(hi,ch)-get(lo,ch))*frac)*envelope*gain;
        }
        return renderAudio(output,stereo,wav,error);
    }
    bool blueprintSaveEditedAudio(Platform& p,const std::string& root,const std::string& screen,
        const BlueprintAudioClip& clip,const BlueprintClipEdit& edit,const BlueprintTone& output,
        std::string& relative,std::string& error)
    {
        std::string wav;
        return blueprintEditAudioClip(clip,edit,output,wav,error)&&newToneAsset(p,root,screen,"-edited.wav",wav,relative,error);
    }
    static std::string tonePresetJson(const BlueprintTone& tone)
    {
        // All keys are fixed literals. Write enough significant digits to
        // recover the identical float, even under a non-English desktop locale.
        std::string json="{\"version\":2,\"wave\":"+std::to_string(tone.wave)+",\"rate\":"+std::to_string(tone.rate)+
            ",\"channels\":"+std::to_string(tone.channels)+",\"independentStereo\":"+(tone.independentStereo?"true":"false")+
            ",\"rightWave\":"+std::to_string(tone.rightWave);
        for(const auto& f:rightFields)json+=",\""+std::string(f.name)+"\":"+audioFloatText(tone.*f.field);
        for(const auto& f:toneFields)json+=",\""+std::string(f.name)+"\":"+audioFloatText(tone.*f.field);
        json+=",\"effects\":{";
        bool first=true;
        for(const auto& f:blueprintEffectControls)
        {
            if(!first)json+=',';
            first=false;json+="\""+std::string(f.name)+"\":"+audioFloatText(tone.effects.*f.field);
        }
        json+="}}\n";
        return json;
    }

    bool blueprintSaveTonePreset(Platform& p,const std::string& root,const std::string& screen,
        const BlueprintTone& tone,std::string& relative,std::string& error)
    {
        return toneValid(tone,error)&&newToneAsset(p,root,screen,".bptone.json",tonePresetJson(tone),relative,error);
    }
    static bool readTonePreset(JsonTree::Value obj,BlueprintTone& tone,std::string& error)
    {
        if(!obj["version"].isNumber()||(obj["version"].exact()!=1&&obj["version"].exact()!=2))
        {error="Unsupported audio preset version.";return false;}
        BlueprintTone candidate;
        const auto number=[](JsonTree::Value v,double lo,double hi,double& out)
        {if(!v.isNumber()||!std::isfinite(v.exact())||v.exact()<lo||v.exact()>hi)return false;out=v.exact();return true;};
        double value=0;
        const auto integer=[&](const char* name,unsigned lo,unsigned hi,unsigned& out)
        {if(!number(obj[name],lo,hi,value)||std::floor(value)!=value)return false;out=static_cast<unsigned>(value);return true;};
        if(!integer("wave",0,4,candidate.wave)||!integer("rate",11025,48000,candidate.rate)||
            !integer("channels",1,2,candidate.channels))
        {error="Invalid audio preset format.";return false;}
        for(const auto& f:toneFields)
        {
            // A stored decimal can differ by the last float bit at the bound.
            if(!number(obj[f.name],f.lo-0.000001,f.hi+0.000001,value))
            {error="Invalid preset parameter: "+std::string(f.name);return false;}
            candidate.*f.field=std::clamp(static_cast<float>(value),f.lo,f.hi);
        }
        if(obj["version"].exact()==2)
        {
            if(obj["independentStereo"].type()!=JsonTree::Type::Bool||!integer("rightWave",0,4,candidate.rightWave))
            {error="Invalid stereo preset.";return false;}
            candidate.independentStereo=obj["independentStereo"].flag();
            for(const auto& f:rightFields)
            {
                if(!number(obj[f.name],f.lo-0.000001,f.hi+0.000001,value))
                {error="Invalid right oscillator parameter: "+std::string(f.name);return false;}
                candidate.*f.field=std::clamp(static_cast<float>(value),f.lo,f.hi);
            }
        }
        for(const auto& f:blueprintEffectControls)
        {
            if(!number(obj["effects"][f.name],f.lo-0.000001,f.hi+0.000001,value))
            {error="Invalid preset effect: "+std::string(f.name);return false;}
            candidate.effects.*f.field=std::clamp(static_cast<float>(value),f.lo,f.hi);
        }
        if(!toneValid(candidate,error))return false;
        tone=candidate;error.clear();return true;
    }
    static bool readPresetFile(Platform& p,const std::string& root,const std::string& screen,
        const std::string& relative,const char* suffix,JsonTree& json,std::string& error)
    {
        if(!blueprintAssetRoot(root)||!folderId(screen)||relative.rfind("sound/",0)!=0||
            !relative.ends_with(suffix)||!blueprintAssetName(relative.substr(6)))
        {error="Invalid audio preset path.";return false;}
        FileData file;
        if(!p.readFile(("own/"+root+"/"+screen+"/asset/"+relative).c_str(),file,MemTag::General)||
            !file.size||file.size>16384||!json.parse(reinterpret_cast<const char*>(file.data),file.size)||!json.root().isObject())
        {error="Cannot read audio preset.";return false;}
        return true;
    }
    bool blueprintLoadTonePreset(Platform& p,const std::string& root,const std::string& screen,
        const std::string& relative,BlueprintTone& tone,std::string& error)
    {
        JsonTree json;
        return readPresetFile(p,root,screen,relative,".bptone.json",json,error)&&readTonePreset(json.root(),tone,error);
    }
    namespace
    {
        struct ClipField{const char* name;float BlueprintClipEdit::*field;float lo,hi;};
        constexpr ClipField clipFields[]={{"start",&BlueprintClipEdit::start,0,1},{"end",&BlueprintClipEdit::end,0,1},
            {"gain",&BlueprintClipEdit::gain,0,2},{"fadeIn",&BlueprintClipEdit::fadeIn,0,1},{"fadeOut",&BlueprintClipEdit::fadeOut,0,1}};
        unsigned clipFingerprint(const BlueprintAudioClip& clip)
        {
            unsigned hash=2166136261u;
            const auto byte=[&](unsigned v){hash=(hash^(v&255))*16777619u;};
            for(unsigned v:{clip.rate,clip.channels})for(unsigned i=0;i<4;++i)byte(v>>(8*i));
            for(auto sample:clip.pcm){const unsigned v=static_cast<unsigned>(sample);byte(v);byte(v>>8);}
            return hash;
        }
    }
    bool blueprintSaveClipPreset(Platform& p,const std::string& root,const std::string& screen,
        const std::string& source,const BlueprintAudioClip& clip,const BlueprintClipEdit& edit,
        const BlueprintTone& output,std::string& relative,std::string& error)
    {
        BlueprintAudioClip current;
        if(!blueprintLoadAudioClip(p,root,screen,source,current,error))return false;
        if(current.rate!=clip.rate||current.channels!=clip.channels||current.pcm!=clip.pcm)
        {error="The source audio changed; reopen it before saving edits.";return false;}
        std::string validated;
        if(!blueprintEditAudioClip(clip,edit,output,validated,error))return false;
        std::string json="{\"version\":1,\"source\":\""+source+"\",\"fingerprint\":"+std::to_string(clipFingerprint(clip))+
            ",\"reverse\":"+(edit.reverse?"true":"false")+",\"normalize\":"+(edit.normalize?"true":"false");
        for(const auto& f:clipFields)json+=",\""+std::string(f.name)+"\":"+audioFloatText(edit.*f.field);
        json+=",\"output\":"+tonePresetJson(output)+"}\n";
        return newToneAsset(p,root,screen,".bpclip.json",json,relative,error);
    }
    bool blueprintLoadClipPreset(Platform& p,const std::string& root,const std::string& screen,
        const std::string& relative,std::string& source,BlueprintAudioClip& clip,BlueprintClipEdit& edit,
        BlueprintTone& output,std::string& error)
    {
        JsonTree json;
        if(!readPresetFile(p,root,screen,relative,".bpclip.json",json,error))return false;
        const auto obj=json.root();
        if(!obj["version"].isNumber()||obj["version"].exact()!=1||!obj["source"].isString()||
            !obj["fingerprint"].isNumber()||obj["reverse"].type()!=JsonTree::Type::Bool||obj["normalize"].type()!=JsonTree::Type::Bool)
        {error="Invalid clip preset format.";return false;}
        BlueprintClipEdit candidate;BlueprintTone settings;BlueprintAudioClip decoded;
        candidate.reverse=obj["reverse"].flag();candidate.normalize=obj["normalize"].flag();
        for(const auto& f:clipFields)
        {
            const auto v=obj[f.name];
            if(!v.isNumber()||!std::isfinite(v.exact())||v.exact()<f.lo||v.exact()>f.hi)
            {error="Invalid clip preset parameter.";return false;}
            candidate.*f.field=static_cast<float>(v.exact());
        }
        const std::string path=obj["source"].text();
        if(!readTonePreset(obj["output"],settings,error)||!blueprintLoadAudioClip(p,root,screen,path,decoded,error))return false;
        if(obj["fingerprint"].exact()!=clipFingerprint(decoded))
        {error="The clip preset's source audio changed.";return false;}
        std::string validated;
        if(!blueprintEditAudioClip(decoded,candidate,settings,validated,error))return false;
        source=path;clip=std::move(decoded);edit=candidate;output=settings;error.clear();return true;
    }
    bool blueprintSaveTone(Platform& p,const std::string& root,const std::string& screen,
        const BlueprintTone& tone,std::string& relative,std::string& error)
    {
        std::string wav;
        return blueprintToneWave(tone,wav,error)&&newToneAsset(p,root,screen,".wav",wav,relative,error);
    }
    bool blueprintCreateAssetRoot(Platform& p,std::string& root,std::string& error)
    {
        static unsigned sequence=0;
        for(unsigned i=0;i<100;++i)
        {
            const auto candidate="bpa-"+std::to_string(static_cast<long long>(std::time(nullptr)))+"-"+std::to_string(++sequence);
            if(blueprintAssetRoot(candidate)&&p.createOwnFolder(candidate.c_str())){root=candidate;error.clear();return true;}
        }
        error="Cannot create project asset directory.";return false;
    }
    bool blueprintEnsureAssetFolder(Platform& p,const std::string& root,const std::string& screen,std::string& error)
    {
        if(!directoryRoot(root)||!folderId(screen)||!p.fileTime(("own/"+root).c_str()))
        {error="Invalid or missing project asset root.";return false;}
        if(!ensure(p,root+"/"+screen)||!ensure(p,root+"/"+screen+"/asset"))
        {error="Cannot create screen asset directory.";return false;}
        error.clear();return true;
    }
    bool blueprintListAssets(Platform& p,const std::string& root,const std::string& screen,std::vector<std::string>& files,std::string& error)
    {
        if(root.empty()){files.clear();error.clear();return true;}
        if(!blueprintAssetRoot(root)||!folderId(screen)||!p.fileTime(("own/"+root).c_str()))
        {error="Missing or invalid project asset root.";return false;}
        std::vector<std::string> result;size_t directories=0;
        if(!collect(p,"own/"+root+"/"+screen+"/asset","",0,directories,result,error))return false;
        std::sort(result.begin(),result.end());files.swap(result);error.clear();return true;
    }
    bool blueprintCopyAssets(Platform& p,const std::string& source,const std::string& destination,const std::string& screen,std::string& error)
    {
        std::vector<std::string> files;
        if(!blueprintListAssets(p,source,screen,files,error))return false;
        if(files.empty())return true;
        if(source==destination){error="Source and destination asset folders must differ.";return false;}
        if(!blueprintEnsureAssetFolder(p,destination,screen,error))return false;
        const auto dest=destination+"/"+screen+"/asset",base="own/"+source+"/"+screen+"/asset/";
        size_t total=0;
        for(const auto& file:files)
        {
            for(size_t at=file.find('/');at!=std::string::npos;at=file.find('/',at+1))
                if(!ensure(p,dest+"/"+file.substr(0,at))){error="Cannot create asset subfolder.";return false;}
            if(!copy(p,base+file,"own/"+dest+"/"+file,total,error))return false;
        }
        error.clear();return true;
    }
    bool blueprintPrepareSceneEditor(Platform& p,const std::string& root,const std::string& screen,std::string& error)
    {
        if(!blueprintAssetRoot(root)||!blueprintEnsureAssetFolder(p,root,screen,error))return false;
        const auto base="own/"+root+"/"+screen+"/asset/";
        const auto manifest=base+"scenes.json";
        const auto readScene=[&](const std::string& file)
        {
            FileData data;JsonTree tree;
            if(!p.readFile((base+file).c_str(),data,MemTag::General)||data.size>1024*1024||
                !tree.parse(reinterpret_cast<const char*>(data.data),data.size)||!tree.root().isObject())
            {error="Scene JSON is missing, too large or invalid: "+file;return false;}
            return true;
        };
        if(p.fileTime(manifest.c_str()))
        {
            FileData data;JsonTree tree;
            if(!p.readFile(manifest.c_str(),data,MemTag::General)||data.size>1024*1024||
                !tree.parse(reinterpret_cast<const char*>(data.data),data.size)||!tree.root().isObject())
            {error="Invalid native scenes.json. Existing assets were not changed.";return false;}
            auto scenes=tree.root()["scenes"];
            if(!scenes.isArray()||!scenes.count()||scenes.count()>12){error="Invalid native scene list.";return false;}
            std::vector<std::string> seen;
            for(auto s=scenes.first();s.exists();s=s.next())
            {
                const std::string name=s["file"].text();
                const bool valid=name=="scene"||(name.size()>5&&name.size()<=11&&name.rfind("scene",0)==0&&name.find_first_not_of("0123456789",5)==std::string::npos);
                if(!valid||std::find(seen.begin(),seen.end(),name)!=seen.end()||!s["name"].isString())
                {error="Invalid or duplicate native scene entry.";return false;}
                seen.push_back(name);
                if(!readScene(name+".json"))return false;
            }
            error.clear();return true;
        }
        // Preserve an imported scene.json. A new screen starts empty, not with the showcase village.
        if(p.fileTime((base+"scene.json").c_str()))
        {
            if(!readScene("scene.json"))return false;
        }
        else
        {
            const std::string blank="{\"ground\":1,\"hour\":0,\"entities\":[]}";
            if(!p.writeFile((base+"scene.json").c_str(),blank.data(),blank.size())||!readScene("scene.json"))
            {error="Cannot create initial scene.";return false;}
        }
        const std::string list="{\"last\":0,\"scenes\":[{\"name\":\"Scene\",\"file\":\"scene\"}]}";
        if(!p.writeFile(manifest.c_str(),list.data(),list.size()))
        {error="Cannot create native scene list.";return false;}
        FileData check;
        if(!p.readFile(manifest.c_str(),check,MemTag::General)||check.size!=list.size()||std::memcmp(check.data,list.data(),list.size())!=0)
        {error="Could not verify native scene list.";return false;}
        error.clear();return true;
    }
    bool blueprintScenePreview(Platform& p,const std::string& root,const std::string& screen,std::string& json,unsigned& omitted,std::string& error)
    {
        json="[]";omitted=0;error.clear();
        if(!blueprintAssetRoot(root)||!folderId(screen)){error="Invalid scene preview path.";return false;}
        const auto base="own/"+root+"/"+screen+"/asset/";
        std::string name="scene";
        FileData manifest;
        if(p.readFile((base+"scenes.json").c_str(),manifest,MemTag::General))
        {
            JsonTree tree;
            if(manifest.size>1024*1024||!tree.parse(reinterpret_cast<const char*>(manifest.data),manifest.size))
            {error="Invalid scene preview manifest.";return false;}
            const auto scenes=tree.root()["scenes"],last=tree.root()["last"];
            const double index=last.isNumber()?last.exact():0;
            if(!scenes.isArray()||!scenes.count()||scenes.count()>12||!std::isfinite(index)||index<0||index>=scenes.count()||std::floor(index)!=index)
            {error="Invalid selected native scene.";return false;}
            name=scenes[static_cast<u32>(index)]["file"].text();
            if(name!="scene"&&!(name.size()>5&&name.size()<=11&&name.rfind("scene",0)==0&&name.find_first_not_of("0123456789",5)==std::string::npos))
            {error="Unsafe native scene filename.";return false;}
        }
        FileData file;
        if(!p.readFile((base+name+".json").c_str(),file,MemTag::General))return true;
        JsonTree tree;
        if(file.size>1024*1024||!tree.parse(reinterpret_cast<const char*>(file.data),file.size)||!tree.root().isObject())
        {error="Invalid native scene preview.";return false;}
        const auto entities=tree.root()["entities"];
        if(!entities.exists())return true;
        if(!entities.isArray()){error="Native scene entities are invalid.";return false;}
        JsonValue out;out.setArray();
        for(u32 i=0;i<entities.count();++i)
        {
            const auto entity=entities[i];
            if(i>=512||!entity.isObject()||(!entity["model"].isString()&&!entity["shape"].isString()&&!entity["sprite"].isString())){++omitted;continue;}
            // Explicit allowlist: no behaviour, cameras, sounds, physics, scripts,
            // triggers, emitters or arbitrary asset-loading callbacks.
            JsonValue safe;
            for(auto field=entity.first();field.exists();field=field.next())
            {
                const std::string key=field.key();
                if(key!="place"&&key!="angles"&&key!="size"&&key!="model"&&key!="skin"&&key!="sprite"&&key!="shape"&&key!="color"&&key!="shine"&&key!="glowing"&&key!="twoSided"&&key!="shadow"&&key!="views"&&key!="frames")continue;
                if(auto* value=safe.put(key))value->read(field);
            }
            if(auto* entry=out.add())entry->setCopy(safe);
        }
        json=out.write(true);return true;
    }
    std::string blueprintAssetImportPath(const std::string& file)
    {
        if(!blueprintAssetName(file))return "";
        const auto ext=file.substr(file.find_last_of('.')==std::string::npos?file.size():file.find_last_of('.'));
        if(ext==".fnt"||ext==".sfn")return "font/"+file;
#ifdef NX_STUDIO_FONT_IMPORT
        for(const char* type:{".ttf",".otf",".woff",".woff2"})
            if(ext==type)return "font/"+file.substr(0,file.size()-ext.size())+".sfn";
#endif
        for(const char* type:{".obj",".glb",".gltf",".stl",".ply",".fbx",".dae"})
            if(ext==type)return "model/"+file;
        for(const char* type:{".png",".jpg",".jpeg",".tga",".bmp",".dds"})
            if(ext==type)return "picture/"+file;
        for(const char* type:{".wav",".ogg",".adpcm",".mp3",".flac"})
            if(ext==type)return "sound/"+file;
        return file;
    }
    bool blueprintImportProjectFolderName(const std::string& folder)
    {
        if(!blueprintAssetName(folder,true))return false;
        if(folder.size()>8&&folder.rfind("project-",0)==0)return true;
        if(folder.rfind("bp-",0)!=0||folder.size()>32)return false;
        const auto stamp=folder.substr(3);
        const auto separator=stamp.find('-');
        return separator!=std::string::npos&&separator>0&&separator+1<stamp.size()&&
            stamp.substr(0,separator).find_first_not_of("0123456789")==std::string::npos&&
            stamp.substr(separator+1).find_first_not_of("0123456789")==std::string::npos;
    }
    bool blueprintResolveImportLayout(Platform& p,const std::string& folder,std::string& sourceRoot,
        std::string& title,std::string& home,std::string& error)
    {
        if(!blueprintImportProjectFolderName(folder)){error="Invalid native project folder.";return false;}
        std::string resolved=folder;
        std::string chosenTitle=folder.rfind("project-",0)==0?folder.substr(8):folder;
        std::string chosenHome;
        const auto base="own/"+folder;
        const auto nested=base+"/media/game.json",flat=base+"/game.json";
        const bool hasNested=p.fileTime(nested.c_str())!=0,hasFlat=p.fileTime(flat.c_str())!=0;
        if(hasNested&&hasFlat){error="Ambiguous native project: two game manifests.";return false;}
        if(hasNested||hasFlat)
        {
            FileData data;
            JsonTree json;
            const auto& file=hasNested?nested:flat;
            if(!p.readFile(file.c_str(),data,MemTag::General)||!data.size||data.size>64*1024||
                !json.parse(reinterpret_cast<const char*>(data.data),data.size)||!json.root().isObject())
            {error="Invalid game.json.";return false;}
            const auto game=json.root();
            if(!game["folder"].isString()||!game["home"].isString()||!game["title"].isString())
            {error="game.json requires title, folder and home.";return false;}
            const std::string gameFolder=game["folder"].text();
            chosenHome=game["home"].text();
            if(!blueprintAssetName(gameFolder,true)||gameFolder=="engine"||gameFolder=="shared"||gameFolder=="_global"||
                !folderId(chosenHome)||chosenHome=="shared"||chosenHome=="_global")
            {error="Invalid game.json folder or home.";return false;}
            const std::string nativeTitle=game["title"].text();
            if(nativeTitle.empty()){error="game.json title is empty.";return false;}
            // The native display title may include characters not supported by
            // Studio's managed filenames. Retain the safe staged name in that case.
            std::string managed;
            if(blueprintManagedName(nativeTitle,managed))chosenTitle=nativeTitle;
            if(hasNested)resolved=folder+"/media/"+gameFolder;
        }
        const auto root="own/"+resolved;
        if(p.fileTime((root+"/shared").c_str())&&p.fileTime((root+"/_global").c_str()))
        {error="Ambiguous native project: both shared and _global exist.";return false;}
        sourceRoot=std::move(resolved);title=std::move(chosenTitle);home=std::move(chosenHome);
        error.clear();return true;
    }
    bool blueprintListSharedAssets(Platform& p,const std::string& root,std::vector<std::string>& files,std::string& error)
    {
        if(!blueprintAssetRoot(root)||!p.fileTime(("own/"+root).c_str()))
        {error="Missing or invalid project asset root.";return false;}
        std::vector<std::string> result;size_t directories=0;
        const auto base="own/"+root+"/_global";
        if(p.fileTime(base.c_str())&&!collect(p,base,"",0,directories,result,error))return false;
        std::sort(result.begin(),result.end());files.swap(result);error.clear();return true;
    }
    bool blueprintCopySharedAssets(Platform& p,const std::string& source,const std::string& destination,std::string& error)
    {
        if(source.empty()){error.clear();return true;}
        if(!blueprintAssetRoot(source)||!directoryRoot(destination)||source==destination||
            !p.fileTime(("own/"+source).c_str())||!p.fileTime(("own/"+destination).c_str()))
        {error="Invalid shared asset copy roots.";return false;}
        const auto base="own/"+source+"/_global";
        if(!p.fileTime(base.c_str())){error.clear();return true;}
        std::vector<std::string> files;size_t directories=0,total=0;
        if(!collect(p,base,"",0,directories,files,error)||!copyShared(p,source,destination,files,total,error))return false;
        error.clear();return true;
    }
    bool blueprintImportFolderAssets(Platform& p,const std::string& folder,const std::vector<std::string>& screens,std::string& root,std::string& error)
    {
        if(screens.empty()||screens.size()>10)
        {error="Invalid native project folder.";return false;}
        std::string sourceRoot,title,home;
        if(!blueprintResolveImportLayout(p,folder,sourceRoot,title,home,error))return false;
        std::vector<std::vector<std::string>> collected(screens.size());
        size_t directories=0,totalFiles=0;
        for(size_t i=0;i<screens.size();++i)
        {
            if(!folderId(screens[i])){error="Invalid screen asset folder.";return false;}
            const auto base="own/"+sourceRoot+"/"+screens[i]+"/asset";
            if(!p.fileTime(base.c_str()))continue;
            if(!collect(p,base,"",0,directories,collected[i],error))return false;
            totalFiles+=collected[i].size();
            if(totalFiles>kMaxFiles){error="Project asset count limit exceeded.";return false;}
        }
        std::vector<std::string> shared;
        const auto sharedBase="own/"+sourceRoot+(p.fileTime(("own/"+sourceRoot+"/shared").c_str())?"/shared":"/_global");
        if(p.fileTime(sharedBase.c_str())&&!collect(p,sharedBase,"",0,directories,shared,error,sourceRoot!=folder))return false;
        if(shared.size()>kMaxFiles-totalFiles){error="Project asset count limit exceeded.";return false;}
        std::string fresh;
        if(!blueprintCreateAssetRoot(p,fresh,error))return false;
        size_t total=0;
        if(!copyShared(p,sourceRoot,fresh,shared,total,error))return false;
        for(size_t i=0;i<screens.size();++i)
        {
            if(!blueprintEnsureAssetFolder(p,fresh,screens[i],error))return false;
            const auto dest=fresh+"/"+screens[i]+"/asset",base="own/"+sourceRoot+"/"+screens[i]+"/asset/";
            for(const auto& file:collected[i])
            {
                for(size_t at=file.find('/');at!=std::string::npos;at=file.find('/',at+1))
                    if(!ensure(p,dest+"/"+file.substr(0,at))){error="Cannot create imported asset subfolder.";return false;}
                if(!copy(p,base+file,"own/"+dest+"/"+file,total,error))return false;
            }
        }
        root=std::move(fresh);error.clear();return true;
    }

    bool blueprintImportSourceAssets(Platform& p,const std::string& sourceFile,std::string& root,std::string& error)
    {
        if(!sourceFile.ends_with(".as")||sourceFile.find_first_of("/\\:")!=std::string::npos)
        {error="Invalid standalone source filename.";return false;}
        const auto stem=sourceFile.substr(0,sourceFile.size()-3);
        if(!blueprintAssetName(stem,true)){root.clear();error.clear();return true;}
        const auto base="own/"+stem+"/asset";
        if(!p.fileTime(base.c_str())){root.clear();error.clear();return true;}
        std::vector<std::string> files;size_t directories=0;
        if(!collect(p,base,"",0,directories,files,error))return false;
        if(files.empty()){root.clear();error.clear();return true;}
        std::string fresh;
        if(!blueprintCreateAssetRoot(p,fresh,error)||!blueprintEnsureAssetFolder(p,fresh,"Screen",error))return false;
        const auto dest=fresh+"/Screen/asset";
        size_t total=0;
        for(const auto& file:files)
        {
            for(size_t at=file.find('/');at!=std::string::npos;at=file.find('/',at+1))
                if(!ensure(p,dest+"/"+file.substr(0,at))){error="Cannot create imported asset folder.";return false;}
            if(!copy(p,base+"/"+file,"own/"+dest+"/"+file,total,error))return false;
        }
        root=std::move(fresh);error.clear();return true;
    }
    bool blueprintImportAsset(Platform& p,const std::string& root,const std::string& screen,const std::string& file,std::string& error,bool shared)
    {
        if(!blueprintAssetName(file)){error="Use a lowercase portable asset filename (letters, digits, _, -, .).";return false;}
        if(!blueprintAssetRoot(root)){error="Invalid project asset root.";return false;}
        if(shared)
        {
            if(!p.fileTime(("own/"+root).c_str())||!ensure(p,root+"/_global"))
            {error="Cannot create shared project asset directory.";return false;}
        }
        else if(!blueprintEnsureAssetFolder(p,root,screen,error))return false;
        const auto relative=blueprintAssetImportPath(file),dest=shared?root+"/_global/":root+"/"+screen+"/asset/";
        const auto slash=relative.find('/');
        if(slash!=std::string::npos&&!ensure(p,dest+relative.substr(0,slash)))
        {error="Cannot create native asset type folder.";return false;}
        size_t total=0;
#ifdef NX_STUDIO_FONT_IMPORT
        if(file.ends_with(".ttf")||file.ends_with(".otf")||file.ends_with(".woff")||file.ends_with(".woff2"))
        {
            const auto target="own/"+dest+relative;
            if(p.fileTime(target.c_str())){error="Asset already exists: "+target;return false;}
            return blueprintConvertFont(p,"own/"+file,target,error);
        }
#endif
        if(file.ends_with(".fnt"))
        {
            // Use the same descriptor parser and texture formats as the runtime.
            // Keep the atlas beside its descriptor, not in the generic picture folder.
            const auto target="own/"+dest+relative;
            if(p.fileTime(target.c_str())){error="Asset already exists: "+target;return false;}
            FileData descriptor;
            if(!p.readFile(("own/"+file).c_str(),descriptor,MemTag::General)||!descriptor.size||descriptor.size>1024*1024)
            {error="Cannot read bitmap font descriptor (maximum 1 MiB).";return false;}
            const std::string text(reinterpret_cast<const char*>(descriptor.data),descriptor.size);
            FontData font{};char page[96]={};u32 w=0,h=0;
            if(!parseBitmapFont(text.c_str(),text.size(),font,page,sizeof(page),w,h)||
                !blueprintAssetName(page)||std::string(page)==file||!w||!h||w>2048||h>2048)
            {error="Unsupported bitmap font: use a single-page text BMFont with a portable atlas name and size up to 2048.";return false;}
            const auto sourcePage="own/"+std::string(page),targetPage="own/"+dest+"font/"+page;
            FileData staged,existing;
            const bool hasStaged=p.readFile(sourcePage.c_str(),staged,MemTag::General);
            const bool hasExisting=p.readFile(targetPage.c_str(),existing,MemTag::General);
            if(!hasStaged&&!hasExisting)
            {error="Missing bitmap font atlas: "+std::string(page)+". Drop the atlas and descriptor together, or stage the atlas first.";return false;}
            if(hasStaged&&hasExisting&&(staged.size!=existing.size||std::memcmp(staged.data,existing.data,staged.size)!=0))
            {error="A different bitmap font atlas already exists: "+std::string(page);return false;}
            const auto& image=hasStaged?staged:existing;
            if(!image.size||image.size>kMaxFile)
            {error="Invalid bitmap font atlas size.";return false;}
            u32 iw=0,ih=0;gpu::TextureData cooked;
            if(readCookedTexture(image.data,image.size,cooked)){iw=cooked.width;ih=cooked.height;}
            else if(imageSize(image.data,image.size,iw,ih)&&iw==w&&ih==h)
            {
                auto* pixels=decodeImage(image.data,image.size,iw,ih);
                if(!pixels){error="Cannot decode bitmap font atlas.";return false;}
                freeImage(pixels);
            }
            if(iw!=w||ih!=h)
            {error="Bitmap font atlas dimensions do not match the descriptor.";return false;}
            // Publish the descriptor last so a failed copy never advertises a missing atlas.
            if(!hasExisting&&!copy(p,sourcePage,targetPage,total,error))return false;
            return copy(p,"own/"+file,target,total,error);
        }
        return copy(p,"own/"+file,"own/"+dest+relative,total,error);
    }

    namespace
    {
        // Standard stored ZIP entries. No encryption, data descriptors, ZIP64,
        // compressed data, links or directory records are accepted by this package reader.
        constexpr size_t packageLimit=kMaxTotal+4*1024*1024;
        struct PackageEntry {std::string name;size_t offset=0,size=0;u32 crc=0;};
        void put16(std::string& s,u32 v){s+=static_cast<char>(v&255);s+=static_cast<char>((v>>8)&255);}
        void put32(std::string& s,u32 v){put16(s,v);put16(s,v>>16);}
        u32 get16(const u8* p){return static_cast<u32>(p[0])|(static_cast<u32>(p[1])<<8);}
        u32 get32(const u8* p){return get16(p)|(get16(p+2)<<16);}
        bool range(size_t at,size_t count,size_t limit){return at<=limit&&count<=limit-at;}
        bool relativeAsset(const std::string& path)
        {
            if(path.empty()||path.size()>90)return false;
            size_t start=0;unsigned depth=0;
            for(;;)
            {
                const auto slash=path.find('/',start);
                if(!blueprintAssetName(path.substr(start,slash==std::string::npos?slash:slash-start),slash!=std::string::npos))return false;
                if(slash==std::string::npos)return true;
                if(++depth>4)return false;
                start=slash+1;
            }
        }
        bool packageAsset(const std::string& name,const std::vector<std::string>& screens)
        {
            if(name.rfind("assets/_global/",0)==0)return relativeAsset(name.substr(15));
            for(const auto& screen:screens)
            {
                const auto prefix="assets/"+screen+"/asset/";
                if(name.rfind(prefix,0)==0)return relativeAsset(name.substr(prefix.size()));
            }
            return false;
        }
        bool appendPackage(std::string& zip,std::vector<PackageEntry>& entries,const std::string& name,const void* bytes,size_t size,std::string& error)
        {
            if(size>kMaxFile||entries.size()>=kMaxFiles+1||!range(zip.size(),size+30+name.size(),packageLimit))
            {error="Project package size or file limit exceeded.";return false;}
            const auto crc=crc32Of(static_cast<const u8*>(bytes),size);
            entries.push_back({name,zip.size(),size,crc});
            put32(zip,0x04034b50);put16(zip,20);put16(zip,0);put16(zip,0);put16(zip,0);put16(zip,33);
            put32(zip,crc);put32(zip,static_cast<u32>(size));put32(zip,static_cast<u32>(size));
            put16(zip,static_cast<u32>(name.size()));put16(zip,0);zip+=name;
            if(size)zip.append(static_cast<const char*>(bytes),size);
            return true;
        }
        bool finishPackage(std::string& zip,const std::vector<PackageEntry>& entries)
        {
            const size_t central=zip.size();
            for(const auto& e:entries)
            {
                if(!range(zip.size(),46+e.name.size(),packageLimit))return false;
                put32(zip,0x02014b50);put16(zip,20);put16(zip,20);put16(zip,0);put16(zip,0);put16(zip,0);put16(zip,33);
                put32(zip,e.crc);put32(zip,static_cast<u32>(e.size));put32(zip,static_cast<u32>(e.size));
                put16(zip,static_cast<u32>(e.name.size()));put16(zip,0);put16(zip,0);put16(zip,0);put16(zip,0);put32(zip,0);
                put32(zip,static_cast<u32>(e.offset));zip+=e.name;
            }
            if(!range(zip.size(),22,packageLimit))return false;
            const auto directorySize=static_cast<u32>(zip.size()-central);
            put32(zip,0x06054b50);put16(zip,0);put16(zip,0);
            put16(zip,static_cast<u32>(entries.size()));put16(zip,static_cast<u32>(entries.size()));
            put32(zip,directorySize);put32(zip,static_cast<u32>(central));put16(zip,0);return true;
        }
        bool readPackage(const FileData& data,std::vector<PackageEntry>& entries,std::string& error)
        {
            const auto fail=[&](){error="Invalid, unsupported or damaged project ZIP (stored entries only).";return false;};
            const auto* bytes=static_cast<const u8*>(data.data);const size_t n=data.size;
            if(n<22||n>packageLimit)return fail();
            const size_t end=n-22;const auto* footer=bytes+end;
            if(get32(footer)!=0x06054b50||get16(footer+4)||get16(footer+6)||get16(footer+20))return fail();
            const size_t count=get16(footer+10),central=get32(footer+16);
            if(count==0||count>kMaxFiles+1||get16(footer+8)!=count||!range(central,get32(footer+12),end)||central+get32(footer+12)!=end)return fail();
            size_t at=central,nextLocal=0,total=0;std::unordered_set<std::string> names;
            for(size_t i=0;i<count;++i)
            {
                if(!range(at,46,end))return fail();
                const auto* e=bytes+at;
                const size_t length=get16(e+28),size=get32(e+24),local=get32(e+42);
                const u32 crc=get32(e+16);
                if(get32(e)!=0x02014b50||get16(e+8)||get16(e+10)||get16(e+30)||get16(e+32)||get16(e+34)||
                    get32(e+38)||get32(e+20)!=size||size>kMaxFile||length==0||length>128||!range(at+46,length,end)||local!=nextLocal||
                    !range(local,30,central)||!range(local+30,length,central))return fail();
                const auto* h=bytes+local;
                if(get32(h)!=0x04034b50||get16(h+6)||get16(h+8)||get16(h+28)||get16(h+26)!=length||
                    get32(h+14)!=crc||get32(h+18)!=size||get32(h+22)!=size||std::memcmp(h+30,e+46,length)!=0)return fail();
                const size_t payload=local+30+length;
                if(!range(payload,size,central)||size>kMaxTotal-total||crc32Of(bytes+payload,size)!=crc)return fail();
                std::string name(reinterpret_cast<const char*>(e+46),length);
                if(!names.insert(name).second)return fail();
                entries.push_back({std::move(name),payload,size,crc});
                total+=size;nextLocal=payload+size;at+=46+length;
            }
            if(at!=end||nextLocal!=central)return fail();
            return true;
        }
    }
    bool blueprintPackageName(const std::string& file)
    {
        if(!file.ends_with(".bp.zip")||file.size()>100||file.size()<=7)return false;
        const auto stem=file.substr(0,file.size()-7);
        std::string ignored;
        return blueprintManagedName(stem,ignored);
    }
    bool blueprintExportPackage(Platform& p,const BlueprintDocument& doc,const std::string& file,std::string& error)
    {
        const auto target="own/"+file;
        if(!blueprintPackageName(file)||p.fileTime(target.c_str())){error="Invalid package filename or package already exists.";return false;}
        std::string graph;
        if(!doc.serialize(graph,error))return false;
        BlueprintDocument portable;
        if(!portable.load(graph.data(),graph.size(),error))return false;
        portable.assetRoot.clear();
        if(!portable.serialize(graph,error))return false;
        std::string zip;std::vector<PackageEntry> entries;
        if(!appendPackage(zip,entries,"project.bp.json",graph.data(),graph.size(),error))return false;
        size_t total=graph.size(),directories=0;
        if(!doc.assetRoot.empty())
        {
            if(!blueprintAssetRoot(doc.assetRoot)||!p.fileTime(("own/"+doc.assetRoot).c_str()))
            {error="Project asset directory is missing.";return false;}
            std::vector<std::string> scopes={"_global"};
            for(const auto& screen:doc.screens())scopes.push_back(screen+"/asset");
            for(const auto& scope:scopes)
            {
                const auto base="own/"+doc.assetRoot+"/"+scope;
                if(!p.fileTime(base.c_str()))continue;
                std::vector<std::string> files;
                if(!collect(p,base,"",0,directories,files,error))return false;
                for(const auto& name:files)
                {
                    FileData data;
                    if(!p.readFile((base+"/"+name).c_str(),data,MemTag::General)||data.size>kMaxFile||data.size>kMaxTotal-total)
                    {error="Cannot read package asset or size limit exceeded: "+name;return false;}
                    total+=data.size;
                    if(!appendPackage(zip,entries,"assets/"+scope+"/"+name,data.data,data.size,error))return false;
                }
            }
        }
        if(!finishPackage(zip,entries)){error="Project ZIP exceeds package limit.";return false;}
        if(!p.writeFile(target.c_str(),zip.data(),zip.size())){error="Cannot write project package.";return false;}
        FileData check;
        if(!p.readFile(target.c_str(),check,MemTag::General)||check.size!=zip.size()||std::memcmp(check.data,zip.data(),zip.size())!=0)
        {error="Package write verification failed.";return false;}
        error.clear();return true;
    }
    bool blueprintImportPackage(Platform& p,const std::string& file,BlueprintDocument& document,std::string& error)
    {
        if(!blueprintPackageName(file)){error="Choose a .bp.zip project package.";return false;}
        FileData data;
        if(!p.readFile(("own/"+file).c_str(),data,MemTag::General)){error="Cannot read project package.";return false;}
        std::vector<PackageEntry> entries;
        if(!readPackage(data,entries,error))return false;
        const auto graph=std::find_if(entries.begin(),entries.end(),[](const PackageEntry& e){return e.name=="project.bp.json";});
        if(graph==entries.end()){error="Package has no project.bp.json.";return false;}
        const auto* bytes=reinterpret_cast<const char*>(data.data);
        BlueprintDocument candidate;
        if(!candidate.load(bytes+graph->offset,graph->size,error))return false;
        if(!candidate.assetRoot.empty()){error="Package graph must not refer to an external asset root.";return false;}
        const auto screens=candidate.screens();
        // Validate every member before creating a directory or writing files.
        for(const auto& e:entries)if(e.name!="project.bp.json"&&!packageAsset(e.name,screens))
        {error="Invalid package asset path: "+e.name;return false;}
        if(entries.size()>1)
        {
            std::string fresh;
            if(!blueprintCreateAssetRoot(p,fresh,error))return false;
            for(const auto& screen:screens)if(!blueprintEnsureAssetFolder(p,fresh,screen,error))return false;
            for(const auto& e:entries)
            {
                if(e.name=="project.bp.json")continue;
                const auto rel=e.name.substr(7),dest=fresh+"/"+rel;
                for(size_t at=rel.find('/');at!=std::string::npos;at=rel.find('/',at+1))
                    if(!ensure(p,fresh+"/"+rel.substr(0,at))){error="Cannot create package folder.";return false;}
                const auto target="own/"+dest;
                if(p.fileTime(target.c_str())||!p.writeFile(target.c_str(),bytes+e.offset,e.size))
                {error="Cannot restore package asset: "+rel;return false;}
                FileData check;
                if(!p.readFile(target.c_str(),check,MemTag::General)||check.size!=e.size||(e.size&&std::memcmp(check.data,bytes+e.offset,e.size)!=0))
                {error="Package asset verification failed: "+rel;return false;}
            }
            candidate.assetRoot=std::move(fresh);
        }
        candidate.markRecovered();document=std::move(candidate);error.clear();return true;
    }
}
