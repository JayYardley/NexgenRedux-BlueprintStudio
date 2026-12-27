#include "tools/blueprint/native_compile.h"
#include "tools/blueprint/studio_script_objects.h"
#include "base/json_value.h"
#include <algorithm>
#include <cstdio>
#include <utility>

namespace nx
{
    namespace
    {
        using Graph=BlueprintDocument::Graph;
        using Link=BlueprintDocument::Link;
        std::string quote(const std::string& value)
        {
            std::string result="\"";
            for(char c:value)
            {
                switch(c){case '\\':result+="\\\\";break;case '"':result+="\\\"";break;
                    case '\n':result+="\\n";break;case '\r':result+="\\r";break;case '\t':result+="\\t";break;
                    default:result+=c;break;}
            }
            return result+"\"";
        }
        bool deferredTime(const std::string& kind)
        {return kind=="time:delay"||kind=="time:retrigger-delay"||kind=="time:timer";}
        std::string deferredKey(size_t graph,size_t node)
        {return "bp_deferred_"+std::to_string(graph)+"_"+std::to_string(node);}
        std::string deferredTick(const std::string& owner)
        {return owner.rfind("behaviour:",0)==0?"bp_tick_deferred_"+owner.substr(10):"bp_tick_deferred";}
        bool hasDeferred(const BlueprintDocument& document,const std::string& owner)
        {
            for(const auto& g:document.graphs)if(g.owner==owner)
                for(const auto& n:g.nodes)if(deferredTime(n.kind))return true;
            return false;
        }
        // Only stateless mathematical functions are evaluated while native terrain
        // is being streamed or sampled. No entity/world mutation, recursion,
        // graph state, timer or IO can re-enter the land generator.
        bool terrainFunction(const BlueprintDocument& doc,const Graph& graph,const std::string& name,const std::string& type,std::string& why)
        {
            const auto* f=doc.function(graph.owner,name);
            if(!f||f->owner!=graph.owner||f->returnType!=type||f->parameters.size()!=2||
                f->parameters[0].type!="float"||f->parameters[1].type!="float"||
                f->parameters[0].constRef||f->parameters[1].constRef||f->sharedLibrary||f->inlineMacro||
                f->collapsed||!f->widgetAsset.empty()||!f->dataRole.empty()||!f->objectType.empty())
            {why="Terrain requires a local "+type+" function with two float parameters (world X, Z): "+name;return false;}
            for(const auto& n:f->nodes)
            {
                if(n.kind=="entry"||n.kind=="return:function"||n.kind=="branch"||n.kind=="sequence")continue;
                const auto* spec=blueprintSpec(n.kind);
                if(spec&&spec->pure&&(!spec->operation.empty()||n.kind.rfind("literal:",0)==0||
                    n.kind.rfind("constant:",0)==0||n.kind.rfind("make:",0)==0||n.kind.rfind("select:",0)==0||
                    n.kind.rfind("math:",0)==0||n.kind.rfind("api:Maths:",0)==0||n.kind.rfind("api:Color:",0)==0))continue;
                why="Terrain function "+name+" must be stateless math; unsupported node: "+n.kind;return false;
            }
            return true;
        }
        bool terrainRegionFunction(const BlueprintDocument& doc,const Graph& graph,const std::string& name,std::string& why)
        {
            const auto* f=doc.function(graph.owner,name);
            const char* types[]={"float","float","float","uint","array<float>@","array<Color>@"};
            if(!f||f->owner!=graph.owner||f->returnType!="void"||f->parameters.size()!=6||
                f->sharedLibrary||f->inlineMacro||f->collapsed||!f->widgetAsset.empty()||!f->dataRole.empty()||!f->objectType.empty())
            {why="Terrain region requires a local void(float,float,float,uint,array<float>@,array<Color>@) function: "+name;return false;}
            for(size_t i=0;i<6;++i)if(f->parameters[i].type!=types[i]||f->parameters[i].constRef)
            {why="Terrain region has an incompatible parameter type: "+name;return false;}
            for(size_t i=0;i<f->nodes.size();++i)
            {
                const auto& n=f->nodes[i];
                if(n.kind=="entry"||n.kind=="return:function"||n.kind=="branch"||n.kind=="sequence"||n.kind=="flow:for-uint")continue;
                if(n.kind=="terrain:read-height"||n.kind=="terrain:write-height"||n.kind=="terrain:read-color"||n.kind=="terrain:write-color")
                {
                    const auto pin="arg_"+f->parameters[n.kind.ends_with("height")?4u:5u].name;
                    if(std::any_of(f->links.begin(),f->links.end(),[&](const Link& l){return l.to==i&&l.input=="target"&&l.from==0&&l.output==pin;}))continue;
                    why="Region sample nodes must use their corresponding entry buffer.";return false;
                }
                const auto* spec=blueprintSpec(n.kind);
                if(spec&&spec->pure&&(!spec->operation.empty()||n.kind.starts_with("literal:")||n.kind.starts_with("constant:")||
                    n.kind.starts_with("make:")||n.kind.starts_with("select:")||n.kind.starts_with("math:")||
                    n.kind.starts_with("api:Maths:")||n.kind.starts_with("api:Color:")))continue;
                why="Terrain region callback must use only bounded samples and math; unsupported node: "+n.kind;return false;
            }
            return true;
        }
        std::string terrainInput(const BlueprintDocument::Node& node,const std::string& pin,const std::string& fallback)
        {
            for(const auto& v:node.values)if(v.pin==pin)return v.value;
            return fallback;
        }
        std::string terrainKey(size_t graph,size_t node)
        {return "bp_land_fill_"+std::to_string(graph)+"_"+std::to_string(node);}
        struct ByteSpan { size_t begin,end; BlueprintLocation location; };
        struct Emitter
        {
            const BlueprintDocument& document;
            const Graph& graph;
            std::string& source;
            std::string& error;
            std::vector<bool> emitted,available;
            size_t graphIndex;
            BlueprintLocation* location;
            std::vector<ByteSpan>& spans;
            size_t budget=8192;
            bool resuming=false;
            BlueprintBakeExport* offline=nullptr;
            void mark(size_t start,size_t node)
            {
                if(source.size()>start)spans.push_back({start,source.size(),{graphIndex,node}});
            }
            bool fail(size_t node,const std::string& why)
            {
                if(location)*location={graphIndex,node};
                error=graph.name+" / "+(node<graph.nodes.size()?graph.nodes[node].id:"?")+": "+why;
                return false;
            }
            const Link* incoming(size_t node,const std::string& input)const
            {
                const auto found=std::find_if(graph.links.begin(),graph.links.end(),[&](const Link& l){return l.to==node&&l.input==input;});
                return found==graph.links.end()?nullptr:&*found;
            }
            bool literalValue(size_t node,const std::string& type,const std::string& value,std::string& result)
            {
                if(type=="string")
                {
                    for(unsigned char c:value)if(c<32&&c!='\n'&&c!='\r'&&c!='\t')return fail(node,"Unsupported control character in string.");
                    result=quote(value);
                }
                else if(type=="bool"||blueprintEnumValue(type,value))result=value;
                else if(type=="int"||type=="uint"||type=="int64"||type=="uint64")
                {
                    const bool negative=!value.empty()&&value.front()=='-';
                    size_t at=negative?1:0;
                    while(at+1<value.size()&&value[at]=='0')++at;
                    const auto digits=value.substr(at);
                    // AngelScript may infer signed literals differently at the 32-bit boundary.
                    if(type=="int64"&&negative&&digits=="9223372036854775808")result="(-int64(9223372036854775807)-int64(1))";
                    else result=type+"("+(negative&&digits!="0"?"-":"")+digits+")";
                }
                else if(!blueprintInputComponentLabels(type).empty())
                {
                    std::vector<std::string> components;
                    if(!blueprintInputComponents(type,value,components))return fail(node,"Invalid component value.");
                    result=type+"(";
                    for(size_t i=0;i<components.size();++i){if(i)result+=", ";result+="float("+components[i]+")";}
                    result+=")";
                }
                else result=type+"("+value+")";
                return true;
            }
            bool fieldValue(const std::string& type,const std::string& raw,std::string& result)
            {
                if(!blueprintAssetDefaultType(type)&&blueprintArrayElement(type).empty())
                    return literalValue(0,type,raw,result);
                std::vector<std::string> parts;
                if(!blueprintFieldDefaultParts(type,raw,parts))return fail(0,"Invalid typed field initializer.");
                if(blueprintAssetDefaultType(type))
                {
                    result=std::string("Assets::")+(type=="Font@"?"font":type=="Texture@"?"texture":type=="Model@"?"model":"sound")+"("+quote(parts[0]);
                    if(type=="Font@")result+=", uint("+parts[1]+")";
                    result+=")";return true;
                }
                if(raw.rfind("size:",0)==0){result=type+"(uint("+parts[0]+"))";return true;}
                result="{";
                const auto element=blueprintArrayElement(type);
                for(size_t i=0;i<parts.size();++i)
                {
                    std::string item;if(!literalValue(0,element,parts[i],item))return false;
                    if(i)result+=", ";
                    result+=item;
                }
                result+="}";return true;
            }
            bool value(size_t node,const std::string& pin,std::string& result,unsigned depth)
            {
                const auto* wire=incoming(node,pin);
                if(!wire)
                {
                    const auto& n=graph.nodes[node];
                    BlueprintNodeSpec spec;
                    if(document.nodeSpec(graph,n,spec))
                    {
                        for(const auto& v:n.values)if(v.pin==pin)
                            for(const auto& p:spec.inputs)if(p.name==pin)return literalValue(node,p.type,v.value,result);
                        for(const auto& d:spec.defaults)if(d.name==pin){result=d.type;return true;}
                    }
                    return fail(node,"Connect input "+pin+".");
                }
                if(!expression(wire->from,wire->output,result,depth+1))return false;
                if(result.size()>65536)return fail(node,"Expression too large.");
                return true;
            }
            bool api(size_t node,const BlueprintNodeSpec& spec,std::string& result,unsigned depth)
            {
                std::string target,args;
                if(spec.member)
                {
                    std::string v;if(!value(node,"target",v,depth))return false;
                    target="("+v+").";
                }
                for(const auto& arg:spec.arguments)
                {
                    std::string v;
                    if(arg.name=="out")v="bp_out_"+std::to_string(node)+"_"+arg.type;
                    else if(!value(node,arg.type,v,depth))return false;
                    if(!args.empty())args+=", ";
                    args+=v;
                    if(args.size()>65536)return fail(node,"Expression too large.");
                }
                const auto sep=spec.call.rfind("::");
                const auto name=spec.member&&sep!=std::string::npos?spec.call.substr(sep+2):spec.call;
                if(spec.property=="get"||spec.property=="set")
                {
                    const auto offset=name.rfind("::");const auto start=offset==std::string::npos?0:offset+2;
                    if(name.size()<start+5)return fail(node,"Malformed property metadata.");
                    result=target+name.substr(0,start)+name.substr(start+4);
                    if(spec.property=="set")
                    {
                        result=(spec.inputs.back().type.ends_with("@")?"@":"")+result+" = "+args;
                    }
                }
                else result=target+name+"("+args+")";
                return true;
            }
            bool expression(size_t node,const std::string& pin,std::string& result,unsigned depth)
            {
                if(node>=graph.nodes.size()||depth>64||budget==0)return fail(node,"Expression depth or complexity limit.");
                --budget;
                const auto& n=graph.nodes[node];
                const auto* spec=blueprintSpec(n.kind);
                if(!spec)return fail(node,"Unknown node.");
                if(n.kind=="entry"&&graph.kind=="function"&&pin.rfind("arg_",0)==0)
                {
                    if(resuming)return fail(node,"Deferred continuations cannot read original function parameters; store them in instance fields first.");
                    for(const auto& p:graph.parameters)if(pin=="arg_"+p.name){result="bp_arg_"+p.name;return true;}
                }
                if(n.kind.rfind("capture:",0)==0&&pin=="result")
                {
                    if(!available[node])return fail(node,"Captured value used before execution or outside its branch.");
                    result="bp_local_"+n.ref+"_"+std::to_string(node);return true;
                }
                if(n.kind=="call:expression"&&pin=="result")
                {
                    const auto* target=document.function(graph.owner,n.ref);
                    if(!target||target->returnType=="void"||target->inlineMacro||target->sharedLibrary||target->collapsed||!target->dataRole.empty())
                        return fail(node,"Select a value-returning local function.");
                    std::string args;
                    for(const auto& p:target->parameters)
                    {
                        std::string arg;if(!value(node,"arg_"+p.name,arg,depth))return false;
                        if(!args.empty())args+=", ";
                        args+=arg;
                    }
                    // Keep the call in the original expression. The VM decides argument
                    // evaluation order and short-circuits unselected branches.
                    result="bp_fn_"+target->name+"("+args+")";return true;
                }
                if((n.kind=="call:function"||n.kind=="call:library"||n.kind=="call:parent")&&pin=="result")
                {
                    if(!available[node])return fail(node,"Function result used before execution or outside its branch.");
                    result="bp_value_"+std::to_string(node);return true;
                }
                if(n.kind=="ui:widget"&&pin=="widget")
                {
                    std::string id;if(!value(node,"id",id,depth))return false;
                    result="Ui::find("+id+")";return true;
                }
                // Only catalogue-backed names reach this branch; preserve the engine symbol.
                if(n.kind=="ui:element"&&pin=="result")
                {
                    std::string instance,id;
                    if(!value(node,"instance",instance,depth)||!value(node,"id",id,depth))return false;
                    result="bp_widget_element("+instance+", "+id+")";return true;
                }
                if(n.kind.rfind("constant:color:",0)==0&&pin=="result")
                {result=n.kind.substr(sizeof("constant:color:")-1);return true;}
                if(n.kind.rfind("literal:",0)==0&&pin=="value")
                {
                    return literalValue(node,n.kind.substr(8),n.ref,result);
                }
                if(n.kind=="camera:sequence")
                {
                    if(!available[node]||(pin!="active"&&pin!="finished"&&pin!="elapsed"&&pin!="found"))return fail(node,"Sequence outputs require execution first.");
                    result="bp_seq_"+pin+"_"+std::to_string(node);return true;
                }
                if(n.kind=="time:timeline"||n.kind=="camera:orbit-timed")
                {
                    if(!available[node])return fail(node,"Timeline output must be used after its execution in Update.");
                    if(pin=="found"&&n.kind=="camera:orbit-timed"){result="bp_orbit_found_"+std::to_string(node);return true;}
                    if(pin!="progress"&&pin!="elapsed"&&pin!="finished")return fail(node,"Unknown Timeline output.");
                    result="bp_timeline_"+pin+"_"+std::to_string(node);return true;
                }
                // Emit a conditional expression rather than an eager helper call.
                // Only the selected input is evaluated by the native script runtime.
                if(n.kind.rfind("select:",0)==0&&pin=="result")
                {
                    std::string condition,yes,no;
                    if(!value(node,"condition",condition,depth)||!value(node,"true",yes,depth)||!value(node,"false",no,depth))return false;
                    result="(("+condition+") ? ("+yes+") : ("+no+"))";return true;
                }
                if(n.kind=="math:orbit-position"&&pin=="result")
                {
                    std::string center,radius,height,turns;
                    if(!value(node,"center",center,depth)||!value(node,"radius",radius,depth)||!value(node,"height",height,depth)||!value(node,"turns",turns,depth))return false;
                    const auto phase="(("+turns+") == floor("+turns+") ? float(0) : ("+turns+") * float(6.283185307179586))";
                    result="(("+center+") + Vec3(sin("+phase+") * ("+radius+"), "+height+", cos("+phase+") * ("+radius+")))";return true;
                }
                if((n.kind=="data:method-call"||n.kind=="data:method-value")&&pin=="result")
                {
                    if(n.kind=="data:method-call")
                    {
                        if(!available[node])return fail(node,"Method result used before execution.");
                        result="bp_value_"+std::to_string(node);return true;
                    }
                    const auto* method=document.objectMethodGraph(n.ref);
                    if(!method)return fail(node,"Unknown object method.");
                    std::string target;if(!value(node,"target",target,depth))return false;
                    result="("+target+").bp_method_"+method->objectMethod+"(";
                    for(size_t i=0;i<method->parameters.size();++i)
                    {std::string arg;if(!value(node,"arg_"+method->parameters[i].name,arg,depth))return false;if(i)result+=", ";result+=arg;}
                    result+=")";return true;
                }
                if(n.kind.rfind("data:",0)==0)
                {
                    const auto* decl=document.dataType(n.ref);if(!decl)return fail(node,"Unknown custom type.");
                    const auto type="BP_Data_"+decl->name;
                    if(n.kind=="data:enum-value")
                    {
                        if(incoming(node,"member"))return fail(node,"Enum member must be a constant name.");
                        const auto at=std::find_if(n.values.begin(),n.values.end(),[](const BlueprintDocument::InputValue& v){return v.pin=="member";});
                        if(decl->parameters.empty())return fail(node,"Empty enum declaration.");
                        const auto member=at==n.values.end()?decl->parameters.front().name:at->value;
                        if(std::none_of(decl->parameters.begin(),decl->parameters.end(),[&](const BlueprintPin& p){return p.name==member;}))return fail(node,"Enter a declared enum member name.");
                        result=type+"::bp_"+member;return true;
                    }
                    if(n.kind=="data:enum-equal")
                    {
                        std::string a,b;if(!value(node,"a",a,depth)||!value(node,"b",b,depth))return false;
                        result="("+a+" == "+b+")";return true;
                    }
                    if(n.kind=="data:enum-index")
                    {
                        std::string v;if(!value(node,"value",v,depth))return false;result="int("+v+")";return true;
                    }
                    if(n.kind=="data:object-self"){result="this";return true;}
                    if(n.kind=="data:new-object")
                    {
                        result=type+"(";
                        if(const auto* ctor=document.objectMethod(n.ref,"constructor"))for(size_t i=0;i<ctor->parameters.size();++i)
                        {std::string arg;if(!value(node,"arg_"+ctor->parameters[i].name,arg,depth))return false;if(i)result+=", ";result+=arg;}
                        result+=")";return true;
                    }
                    if(n.kind=="data:null-object"){result="null";return true;}
                    if(n.kind=="data:capture-object"&&pin=="result")
                    {
                        if(!available[node])return fail(node,"Object reference used before capture or outside its scope.");
                        result="bp_object_local_"+std::to_string(node);return true;
                    }
                    if(n.kind.rfind("data:array-",0)==0&&pin=="result")
                    {
                        std::string target;if(!value(node,"target",target,depth))return false;
                        if(n.kind.rfind("data:array-length",0)==0){result="("+target+").length()";return true;}
                        if(n.kind.rfind("data:array-get",0)==0){std::string index;if(!value(node,"index",index,depth))return false;result="("+target+")["+index+"]";return true;}
                    }
                    if(n.kind=="data:make-struct")
                    {
                        result=type+"(";for(size_t i=0;i<decl->parameters.size();++i)
                        {std::string v;if(!value(node,decl->parameters[i].name,v,depth))return false;if(i)result+=", ";result+=v;}
                        result+=")";return true;
                    }
                    if(n.kind=="data:break-struct"||n.kind=="data:read-object")
                    {
                        std::string v;if(!value(node,"value",v,depth))return false;
                        result="("+v+").bp_"+pin;return true;
                    }
                }
                if(n.kind=="actor:is-class"&&pin=="result")
                {
                    std::string actor;if(!value(node,"actor",actor,depth))return false;
                    result="bp_is_class_"+n.ref+"("+actor+")";return true;
                }
                if(n.kind=="actor:class-entity"&&pin=="result")
                {
                    std::string target;if(!value(node,"target",target,depth))return false;
                    result="bp_class_entity_"+n.ref+"("+target+")";return true;
                }
                if(n.kind.rfind("typed:",0)==0&&pin=="value"&&n.kind.ends_with(":get"))
                {result=std::string(n.kind.rfind("typed:global:",0)==0?"bp_global_":"bp_var_")+n.ref;return true;}
                if(n.kind=="actor:cast-class"&&(pin=="result"||pin=="typed"))
                {
                    if(!available[node])return fail(node,"Cast result is only available in the success branch or after the cast.");
                    result=std::string(pin=="typed"?"bp_typed_":"bp_value_")+std::to_string(node);return true;
                }
                if((n.kind=="spawn:box"||n.kind=="spawn:plane"||n.kind=="actor:spawn-asset")&&pin=="result")
                {
                    if(!available[node])return fail(node,"Spawn result used before execution or outside its branch.");
                    result="bp_value_"+std::to_string(node);return true;
                }
                if(n.kind=="actor:same"&&pin=="result"){std::string a,b;if(!value(node,"a",a,depth)||!value(node,"b",b,depth))return false;result="("+a+" is "+b+")";return true;}
                if(!spec->operation.empty()&&pin=="result")
                {
                    std::string a,b;
                    if(!value(node,"a",a,depth))return false;
                    if(spec->operation=="cast"){result=spec->result+"("+a+")";return true;}
                    if(spec->inputs.size()==1){result="("+spec->operation+a+")";return true;}
                    if(!value(node,"b",b,depth))return false;
                    result="("+a+" "+spec->operation+" "+b+")";return true;
                }
                if(n.kind.rfind("null:",0)==0&&pin=="value"){result="null";return true;}
                if(n.kind=="event:delta"&&graph.name=="update"&&pin=="value"){result="dt";return true;}
                if(n.kind=="event:canvas"&&graph.name=="draw"&&pin=="value"){result="canvas";return true;}
                if(n.kind=="event:entity"&&pin=="value"){result="entity";return true;}
                if(n.kind=="event:other"&&pin=="value"){result="other";return true;}
                if(n.kind=="event:levelName"&&pin=="value"){result="bp_event_name";return true;}
                if(n.kind=="event:levelWho"&&pin=="value"){result="bp_event_who";return true;}
                if(n.kind=="event:levelWhat"&&pin=="value"){result="bp_event_what";return true;}
                if((n.kind=="level:attach"||n.kind=="attach:behaviour")&&pin=="result")
                {
                    if(!available[node])return fail(node,"Attachment result used before execution.");
                    result="bp_value_"+std::to_string(node);return true;
                }
                if(n.kind.rfind("make:",0)==0&&pin=="result")
                {
                    result=n.kind.substr(5)+"(";bool first=true;
                    for(const auto& p:spec->inputs)
                    {
                        std::string v;if(!value(node,p.name,v,depth))return false;
                        if(!first)result+=", ";
                        first=false;result+=v;
                    }
                    result+=")";return true;
                }
                if(n.kind.rfind("array:",0)==0&&pin=="result")
                {
                    std::string target;if(!value(node,"target",target,depth))return false;
                    if(n.kind.rfind("array:length:",0)==0){result="("+target+").length()";return true;}
                    if(n.kind.rfind("array:get:",0)==0){std::string index;if(!value(node,"index",index,depth))return false;result="("+target+")["+index+"]";return true;}
                }
                if(n.kind.rfind("global:get:",0)==0&&pin=="value"){result="bp_global_"+n.ref;return true;}
                if(n.kind.rfind("var:get:",0)==0&&pin=="value"){result="bp_var_"+n.ref;return true;}
                if(n.kind.rfind("flow:foreach:",0)==0&&(pin=="index"||pin=="element"))
                {
                    if(!available[node])return fail(node,"For Each values are only available in the loop body.");
                    result=std::string(pin=="index"?"bp_index_":"bp_element_")+std::to_string(node);return true;
                }
                if((n.kind=="repeat"||n.kind=="flow:for-int"||n.kind=="flow:for-uint")&&pin=="index")
                {
                    if(!available[node])return fail(node,"Loop index is only available in its body.");
                    result="bp_index_"+std::to_string(node);return true;
                }
                if(!spec->call.empty()&&spec->pure&&pin=="result")
                    return api(node,*spec,result,depth);
                if(!spec->call.empty()&&!spec->pure&&pin=="result"&&spec->result!="void")
                {
                    if(!available[node])return fail(node,"Action result used before execution or outside its branch.");
                    result="bp_value_"+std::to_string(node);return true;
                }
                if(spec->hasOut&&pin!="then")
                {
                    if(!available[node])return fail(node,"Action output used before execution or outside its branch.");
                    for(const auto& p:spec->outputs)if(p.name==pin){result="bp_out_"+std::to_string(node)+"_"+pin;return true;}
                }
                return fail(node,"This output is not supported by the native compiler yet.");
            }
            bool returns(size_t node,const std::string& pin,unsigned depth) const
            {
                if(depth>128)return false;
                const auto found=std::find_if(graph.links.begin(),graph.links.end(),[&](const Link& l){return l.from==node&&l.output==pin;});
                if(found==graph.links.end())return false;
                const auto to=found->to;const auto& kind=graph.nodes[to].kind;
                if(kind=="flow:controlled-gate"||deferredTime(kind))return false;
                if(kind=="return:function")return true;
                if(kind=="branch"&&returns(to,"true",depth+1)&&returns(to,"false",depth+1))return true;
                if(kind=="sequence"&&(returns(to,"first",depth+1)||returns(to,"second",depth+1)))return true;
                return returns(to,"then",depth+1);
            }
            bool flow(size_t node,std::string pin,unsigned indent,unsigned depth)
            {
                // Linear execution chains must not accumulate native stack frames.
                // Keep the existing depth budget and recurse only into nested scopes.
                for(;;)
                {
                const auto found=std::find_if(graph.links.begin(),graph.links.end(),[&](const Link& l){return l.from==node&&l.output==pin;});
                if(found==graph.links.end())return true;
                const auto to=found->to;
                if(to>=graph.nodes.size()||depth>128||budget==0)return fail(to,"Execution cycle or complexity limit.");
                const bool gateCommand=graph.nodes[to].kind=="flow:controlled-gate"&&found->input!="in";
                const bool cancelTime=deferredTime(graph.nodes[to].kind)&&found->input=="cancel";
                if(!gateCommand&&!cancelTime&&emitted[to])return fail(to,"Execution cycle or complexity limit.");
                --budget;if(!gateCommand&&!cancelTime)emitted[to]=true;
                const auto& n=graph.nodes[to];const auto* spec=blueprintSpec(n.kind);
                const std::string pad(indent*4,' ');
                const size_t start=source.size();
                if(n.kind=="time:cancel-all")
                {
                    if(graph.inlineMacro)return fail(to,"Timer cancellation is not supported in inline macros.");
                    for(auto owner=graph.owner;!owner.empty();owner=document.parentBehaviour(owner))
                        for(size_t gi=0;gi<document.graphs.size();++gi)
                        {
                            const auto& g=document.graphs[gi];if(g.owner!=owner)continue;
                            for(size_t ni=0;ni<g.nodes.size();++ni)if(deferredTime(g.nodes[ni].kind))
                                source+=pad+deferredKey(gi,ni)+"_active = false;\n";
                        }
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(deferredTime(n.kind))
                {
                    const auto key=deferredKey(graphIndex,to);
                    if(cancelTime){source+=pad+key+"_active = false;\n";mark(start,to);return true;}
                    const bool actor=graph.owner.rfind("behaviour:",0)==0;
                    if(graph.inlineMacro||graph.returnType!="void"||graph.name=="Construction"||
                        (graph.kind=="event"&&graph.name!="update"&&graph.name!=(actor?"start":"onEnter")))
                        return fail(to,"Deferred time requires Start, On Enter, Update or a callable void graph.");
                    std::string seconds,loop="false";
                    if(!value(to,"seconds",seconds,0)||(n.kind=="time:timer"&&!value(to,"loop",loop,0)))return false;
                    if(n.kind=="time:delay")source+=pad+"if (!"+key+"_active)\n"+pad+"{\n";
                    const auto p=n.kind=="time:delay"?pad+"    ":pad;
                    source+=p+key+"_period = max(float(0.000001), "+seconds+");\n";
                    source+=p+key+"_remaining = "+key+"_period;\n";
                    source+=p+key+"_loop = "+loop+";\n"+p+key+"_active = true;\n";
                    if(n.kind=="time:delay")source+=pad+"}\n";
                    mark(start,to);
                    if(n.kind!="time:timer")return true;
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="space:sourced-region")
                {
                    if(graph.owner.rfind("behaviour:",0)==0||graph.name!="onEnter"||!graph.widgetAsset.empty())
                        return fail(to,"Sourced region belongs to the screen On Enter graph.");
                    if(incoming(to,"regionFunction")||incoming(to,"colors"))return fail(to,"Region function and color-buffer option must be constant.");
                    std::string why,spacing,reach;
                    if(!terrainRegionFunction(document,graph,terrainInput(n,"regionFunction","FillRegion"),why))return fail(to,why);
                    if(!value(to,"spacing",spacing,0)||!value(to,"reach",reach,0))return false;
                    source+=pad+"Space::endlessLand(LandRegion(this."+terrainKey(graphIndex,to)+"), "+spacing+", "+reach+");\n";
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="space:sourced-land")
                {
                    if(graph.owner.rfind("behaviour:",0)==0||graph.name!="onEnter"||!graph.widgetAsset.empty())
                        return fail(to,"Sourced terrain belongs to the screen On Enter graph.");
                    if(incoming(to,"heightFunction")||incoming(to,"colorFunction"))return fail(to,"Terrain function names must be constant references.");
                    const auto height=terrainInput(n,"heightFunction","Height"),color=terrainInput(n,"colorFunction","");
                    std::string why,spacing,reach;
                    if(!terrainFunction(document,graph,height,"float",why)||(!color.empty()&&!terrainFunction(document,graph,color,"Color",why)))return fail(to,why);
                    if(!value(to,"spacing",spacing,0)||!value(to,"reach",reach,0))return false;
                    source+=pad+"Space::endlessLand(LandRegion(this."+terrainKey(graphIndex,to)+"), "+spacing+", "+reach+");\n";
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="camera:sequence")
                {
                    if(incoming(to,"keys")||incoming(to,"asset"))return fail(to,"Camera sequence keys and asset must be constant references.");
                    std::string raw="0,0,2,8,0,1,0,60,0;3,5,3,5,0,1,0,50,0;6,0,2,4,0,1,0,60,0";
                    for(const auto& v:n.values)if(v.pin=="keys")raw=v.value;
                    std::string asset;for(const auto& v:n.values)if(v.pin=="asset")asset=v.value;
                    std::vector<BlueprintCameraKey> keys;std::string why;if(!(asset.empty()?blueprintCameraKeys(raw,keys,why):document.cameraSequenceKeys(asset,keys,why)))return fail(to,why);
                    std::string play,stop,dt,anchor;if(!value(to,"play",play,0)||!value(to,"stop",stop,0)||!value(to,"dt",dt,0)||!value(to,"anchor",anchor,0))return false;
                    for(const auto& key:keys)if(!key.event.empty()){const auto* target=document.function(graph.owner,key.event);if(!target||target->owner!=graph.owner||target->inlineMacro||target->sharedLibrary||!target->parameters.empty()||target->returnType!="void"||!target->dataRole.empty()||target->name=="Construction")return fail(to,"Sequence event requires a local void function with no parameters: "+key.event);}
                    const auto id=std::to_string(to),state="bp_seq_state_"+std::to_string(graphIndex)+"_"+id;
                    const auto active="bp_seq_active_"+id,finished="bp_seq_finished_"+id,elapsed="bp_seq_elapsed_"+id;
                    const auto num=[](float f){char value[48];std::snprintf(value,sizeof(value),"%.9g",static_cast<double>(f));return "float("+std::string(value)+")";};
                    const auto vec=[&](const float* v){return "Vec3("+num(v[0])+", "+num(v[1])+", "+num(v[2])+")";};
                    source+=pad+"bool bp_seq_play_"+id+" = "+play+";\n"+pad+"if (bp_seq_play_"+id+" && !"+state+"_held) { "+state+"_running = true; "+state+"_time = 0; "+state+"_previous = -1; }\n";
                    source+=pad+state+"_held = bp_seq_play_"+id+";\n"+pad+"if ("+stop+") "+state+"_running = false;\n";
                    const auto foundAnchor="bp_seq_found_"+id,anchorName="bp_seq_anchor_name_"+id,target="bp_seq_anchor_"+id,offset="bp_seq_offset_"+id;
                    source+=pad+"string "+anchorName+" = "+anchor+";\n"+pad+"Entity@ "+target+" = Scene::find("+anchorName+");\n"+pad+"bool "+foundAnchor+" = "+anchorName+" == \"\" || ("+target+" !is null && "+target+".alive);\n"+pad+"if (!"+foundAnchor+") "+state+"_running = false;\n"+pad+"Vec3 "+offset+" = ("+target+" !is null && "+target+".alive) ? "+target+".worldPlace : Vec3(0, 0, 0);\n";
                    source+=pad+"bool "+active+" = "+state+"_running;\n"+pad+"bool "+finished+" = false;\n"+pad+"float "+elapsed+" = "+state+"_time;\n";
                    source+=pad+"if ("+active+")\n"+pad+"{\n"+pad+"    "+elapsed+" = min("+state+"_time, "+num(keys.back().time)+");\n";
                    for(size_t i=1;i<keys.size();++i)
                    {
                        const auto& a=keys[i-1];const auto& b=keys[i];const auto f="bp_seq_mix_"+id;
                        source+=pad+"    "+(i==1?"if (":"else if (")+elapsed+" < "+num(b.time)+")\n"+pad+"    {\n";
                        source+=pad+"        float "+f+" = "+(b.cut?std::string("float(0)"):"clamp(("+elapsed+" - "+num(a.time)+") / "+num(b.time-a.time)+", float(0), float(1))")+";\n";
                        if(b.smooth)source+=pad+"        "+f+" = "+f+" * "+f+" * (float(3) - float(2) * "+f+");\n";
                        source+=pad+"        Space::camera("+offset+" + "+vec(a.from)+" + ("+vec(b.from)+" - "+vec(a.from)+") * "+f+", "+offset+" + "+vec(a.to)+" + ("+vec(b.to)+" - "+vec(a.to)+") * "+f+", "+num(a.fov)+" + ("+num(b.fov-a.fov)+") * "+f+");\n"+pad+"    }\n";
                    }
                    const auto& last=keys.back();source+=pad+"    else Space::camera("+offset+" + "+vec(last.from)+", "+offset+" + "+vec(last.to)+", "+num(last.fov)+");\n";
                    for(const auto& key:keys)if(!key.event.empty())source+=pad+"    if ("+state+"_previous < "+num(key.time)+" && "+elapsed+" >= "+num(key.time)+") bp_fn_"+key.event+"();\n";
                    source+=pad+"    "+state+"_previous = "+elapsed+";\n";
                    source+=pad+"    "+finished+" = "+elapsed+" >= "+num(last.time)+";\n"+pad+"    "+state+"_running = !"+finished+";\n"+pad+"    "+state+"_time = min("+num(last.time)+", "+elapsed+" + max(float(0), "+dt+"));\n"+pad+"}\n";
                    available[to]=true;mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="time:timeline"||n.kind=="camera:orbit-timed")
                {
                    std::string delta,duration,loop,reset;
                    if(!value(to,"dt",delta,0)||!value(to,"duration",duration,0)||!value(to,"loop",loop,0)||!value(to,"reset",reset,0))return false;
                    const auto suffix=std::to_string(to),state="bp_timeline_state_"+std::to_string(graphIndex)+"_"+suffix;
                    const auto period="bp_timeline_period_"+suffix,cycle="bp_timeline_loop_"+suffix,elapsed="bp_timeline_elapsed_"+suffix,progress="bp_timeline_progress_"+suffix,finished="bp_timeline_finished_"+suffix;
                    source+=pad+"float "+period+" = max(float(0), "+duration+");\n"+pad+"bool "+cycle+" = "+loop+";\n";
                    source+=pad+"if ("+reset+") "+state+" = 0;\n";
                    source+=pad+"float "+elapsed+" = min("+state+", "+period+");\n";
                    source+=pad+"if ("+cycle+" && "+period+" > 0) "+elapsed+" = "+state+" - floor("+state+" / "+period+") * "+period+";\n";
                    source+=pad+"float "+progress+" = "+period+" > 0 ? clamp("+elapsed+" / "+period+", float(0), float(1)) : float(1);\n";
                    source+=pad+"bool "+finished+" = "+period+" <= 0 || (!"+cycle+" && "+elapsed+" >= "+period+");\n";
                    source+=pad+state+" = "+elapsed+" + max(float(0), "+delta+");\n";
                    source+=pad+"if (!"+cycle+" || "+period+" <= 0) "+state+" = min("+state+", "+period+");\n";
                    if(n.kind=="camera:orbit-timed")
                    {
                        std::string entityName,radius,height,turns,angle;
                        if(!value(to,"name",entityName,0)||!value(to,"radius",radius,0)||!value(to,"height",height,0)||!value(to,"turns",turns,0)||!value(to,"angle",angle,0))return false;
                        const auto target="bp_orbit_target_"+suffix,foundTarget="bp_orbit_found_"+suffix,center="bp_orbit_center_"+suffix,phase="bp_orbit_phase_"+suffix,distance="bp_orbit_radius_"+suffix,rotation="bp_orbit_turns_"+suffix;
                        source+=pad+"Entity@ "+target+" = Scene::find("+entityName+");\n"+pad+"bool "+foundTarget+" = "+target+" !is null && "+target+".alive;\n";
                        source+=pad+"if ("+foundTarget+")\n"+pad+"{\n"+pad+"    Vec3 "+center+" = "+target+".place;\n";
                        source+=pad+"    float "+rotation+" = "+progress+" * ("+turns+");\n"+pad+"    float "+phase+" = ("+rotation+" - floor("+rotation+")) * float(6.283185307179586);\n";
                        source+=pad+"    float "+distance+" = max(float(0.001), abs("+radius+"));\n";
                        source+=pad+"    Space::camera("+center+" + Vec3(sin("+phase+") * "+distance+", "+height+", cos("+phase+") * "+distance+"), "+center+", "+angle+");\n"+pad+"}\n";
                    }
                    available[to]=true;mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="ui:load-asset")
                {
                    if(incoming(to,"id"))return fail(to,"A linked widget ID must be a constant asset reference.");
                    const auto it=std::find_if(n.values.begin(),n.values.end(),[](const BlueprintDocument::InputValue& v){return v.pin=="id";});
                    std::string page,json,why;
                    if(it==n.values.end()||!document.visualWidgetForOwner(it->value,graph.owner,page,why))
                        return fail(to,why.empty()?"Select a linked widget page.":why);
                    std::string theme;
                    if(!document.visualWidgetTheme(it->value,theme,why))return fail(to,why);
                    if(!theme.empty())
                    {
                        if(!literalValue(to,"string",theme,json))return false;
                        source+=pad+"Ui::loadThemeSource("+json+");\n";
                    }
                    // Carry the authoring coordinate system into the native runtime.
                    page="{\"designResolution\":"+std::to_string(document.target().resolution)+",\"page\":"+page+"}";
                    if(!literalValue(to,"string",page,json))return false;
                    source+=pad+"Ui::loadPage("+json+");\n";
                    if(source.size()>1024*1024)return fail(to,"Generated source exceeds the size limit.");
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="actor:spawn-asset")
                {
                    for(const char* overridePin:{"id","instanceName","rotationOverride","sizeOverride","collisionOverride"})
                        if(incoming(to,overridePin))return fail(to,"Linked actor IDs and instance overrides must be constant authoring values.");
                    const auto it=std::find_if(n.values.begin(),n.values.end(),[](const BlueprintDocument::InputValue& v){return v.pin=="id";});
                    std::string json,why,sourceJson,place;
                    if(it==n.values.end()||!document.visualActorInstance(it->value,graph.owner,n.values,json,why))
                        return fail(to,why.empty()?"Select a linked actor asset.":why);
                    if(!document.bakeActorLightmap(graph,to,json,why,offline))return fail(to,why);
                    if(!literalValue(to,"string",json,sourceJson)||!value(to,"place",place,0))return false;
                    const auto actor="bp_value_"+std::to_string(to);
                    source+=pad+"Entity@ "+actor+" = Space::makeActor(Json("+sourceJson+"), "+place+");\n";
                    const auto owner=document.actorBehaviour(it->value);
                    const auto fields=document.actorSpawnFields(it->value);
                    const auto* construction=document.function(owner,"Construction");
                    if(!owner.empty()&&(!fields.empty()||construction))
                    {
                        const auto instance="bp_actor_behaviour_"+std::to_string(to),type="BP_Behaviour_"+owner.substr(10);
                        source+=pad+"if (Space::validEntity("+actor+"))\n"+pad+"{\n";
                        source+=pad+"    "+type+"@ "+instance+" = cast<"+type+">("+actor+".behaviour);\n";
                        source+=pad+"    if ("+instance+" !is null)\n"+pad+"    {\n";
                        for(const auto& field:fields)
                        {
                            const auto spawnPin="spawn_"+field.name;
                            if(!incoming(to,spawnPin)&&std::none_of(n.values.begin(),n.values.end(),[&](const BlueprintDocument::InputValue& v){return v.pin==spawnPin;}))continue;
                            std::string expr;if(!value(to,spawnPin,expr,0))return false;
                            source+=pad+"        "+instance+".bp_var_"+field.name+" = "+expr+";\n";
                        }
                        if(construction)source+=pad+"        "+instance+".bp_fn_Construction();\n";
                        source+=pad+"    }\n"+pad+"}\n";
                    }
                    available[to]=true;mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="render:space")
                {source+=pad+"Space::draw(canvas);\n";mark(start,to);node=to;pin="then";++depth;continue;}
                if(n.kind=="spawn:box"||n.kind=="spawn:plane")
                {
                    std::string place,size,color,entityName;
                    if(!value(to,"place",place,0)||!value(to,"size",size,0)||!value(to,"color",color,0)||!value(to,"name",entityName,0))return false;
                    const auto result="bp_value_"+std::to_string(to);
                    source+=pad+"Entity@ "+result+" = Space::spawn("+place+");\n"+pad+result+".name = "+entityName+";\n"+pad+result+".size = "+size+";\n"+pad+result+".shape("+(n.kind=="spawn:box"?"SolidBox":"SolidPlane")+", "+color+");\n";
                    available[to]=true;mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="branch")
                {
                    std::string condition;
                    if(!value(to,"condition",condition,0))return false;
                    const auto outer=available;
                    source+=pad+"if ("+condition+")\n"+pad+"{\n";mark(start,to);
                    if(!flow(to,"true",indent+1,depth+1))return false;
                    available=outer;
                    source+=pad+"}\n"+pad+"else\n"+pad+"{\n";
                    if(!flow(to,"false",indent+1,depth+1))return false;
                    available=outer;
                    source+=pad+"}\n";
                    if(returns(to,"true",0)&&returns(to,"false",0))
                    {
                        if(std::any_of(graph.links.begin(),graph.links.end(),[&](const Link& l){return l.from==to&&l.output=="then";}))
                            return fail(to,"Branch continuation is unreachable: both paths return.");
                        return true;
                    }
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind.rfind("local:set:",0)==0)
                {
                    const auto* local=incoming(to,"local");
                    if(!local||local->output!="local"||graph.nodes[local->from].kind!="capture:"+n.kind.substr(10))
                        return fail(to,"Connect a matching Capture local reference.");
                    if(!available[local->from])return fail(to,"Local assignment before declaration or outside its scope.");
                    std::string v;if(!value(to,"value",v,0))return false;
                    const auto& declaration=graph.nodes[local->from];
                    source+=pad+(n.kind.ends_with("@")?"@":"")+"bp_local_"+declaration.ref+"_"+std::to_string(local->from)+" = "+v+";\n";
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind.rfind("capture:",0)==0)
                {
                    std::string v;if(!value(to,"value",v,0))return false;
                    source+=pad+n.kind.substr(8)+" bp_local_"+n.ref+"_"+std::to_string(to)+" = "+v+";\n";
                    available[to]=true;mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="data:capture-object")
                {
                    std::string v;if(!value(to,"value",v,0))return false;
                    source+=pad+"BP_Data_"+n.ref+"@ bp_object_local_"+std::to_string(to)+" = "+v+";\n";
                    available[to]=true;mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="data:assign-object")
                {
                    const auto* local=incoming(to,"local");
                    if(!local||local->output!="local"||graph.nodes[local->from].kind!="data:capture-object"||
                        graph.nodes[local->from].ref!=n.ref||!available[local->from])return fail(to,"Connect a matching in-scope captured object reference.");
                    std::string v;if(!value(to,"value",v,0))return false;
                    source+=pad+"@bp_object_local_"+std::to_string(local->from)+" = "+v+";\n";
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind.rfind("data:array-",0)==0)
                {
                    std::string target,index,v;if(!value(to,"target",target,0))return false;
                    const auto member="("+target+")";std::string statement;
                    if(n.kind.rfind("data:array-set",0)==0)
                    {if(!value(to,"index",index,0)||!value(to,"value",v,0))return false;statement=std::string(n.kind.ends_with("-refs")?"@":"")+member+"["+index+"] = "+v;}
                    else if(n.kind.rfind("data:array-append",0)==0){if(!value(to,"value",v,0))return false;statement=member+".insertLast("+v+")";}
                    else if(n.kind.rfind("data:array-remove",0)==0){if(!value(to,"index",index,0))return false;statement=member+".removeAt("+index+")";}
                    else if(n.kind.rfind("data:array-resize",0)==0){if(!value(to,"size",v,0))return false;statement=member+".resize("+v+")";}
                    else if(n.kind.rfind("data:array-clear",0)==0)statement=member+".resize(0)";
                    else return fail(to,"Unsupported object array action.");
                    source+=pad+statement+";\n";mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind.rfind("array:",0)==0)
                {
                    std::string target,index,v;if(!value(to,"target",target,0))return false;
                    const auto member="("+target+")";std::string statement;
                    if(n.kind.rfind("array:set:",0)==0){if(!value(to,"index",index,0)||!value(to,"value",v,0))return false;statement=std::string(n.kind.ends_with("@")?"@":"")+member+"["+index+"] = "+v;}
                    else if(n.kind.rfind("array:append:",0)==0){if(!value(to,"value",v,0))return false;statement=member+".insertLast("+v+")";}
                    else if(n.kind.rfind("array:remove:",0)==0){if(!value(to,"index",index,0))return false;statement=member+".removeAt("+index+")";}
                    else if(n.kind.rfind("array:resize:",0)==0){if(!value(to,"size",v,0))return false;statement=member+".resize("+v+")";}
                    else if(n.kind.rfind("array:clear:",0)==0)statement=member+".resize(0)";
                    else return fail(to,"Unsupported array action.");
                    source+=pad+statement+";\n";mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind.rfind("typed:",0)==0&&n.kind.ends_with(":set"))
                {
                    BlueprintNodeSpec resolved;if(!document.nodeSpec(graph,n,resolved))return fail(to,"Invalid typed field.");
                    std::string v;if(!value(to,"value",v,0))return false;
                    source+=pad+(resolved.inputs.back().type.ends_with("@")?"@":"")+std::string(n.kind.rfind("typed:global:",0)==0?"bp_global_":"bp_var_")+n.ref+" = "+v+";\n";
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind.rfind("global:set:",0)==0)
                {
                    std::string v;if(!value(to,"value",v,0))return false;
                    source+=pad+(n.kind.ends_with("@")?"@":"")+"bp_global_"+n.ref+" = "+v+";\n";mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind.rfind("var:set:",0)==0)
                {
                    std::string v;if(!value(to,"value",v,0))return false;
                    source+=pad+(n.kind.ends_with("@")?"@":"")+"bp_var_"+n.ref+" = "+v+";\n";mark(start,to);
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="attach:direct")
                {
                    std::string entity;if(!value(to,"target",entity,0))return false;
                    source+=pad+"("+entity+").add(BP_Behaviour_"+n.ref+"());\n";
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="level:attach"||n.kind=="attach:behaviour")
                {
                    std::string entity;
                    if(n.kind=="level:attach")
                    {
                        std::string name;if(!value(to,"name",name,0))return false;
                        entity="bp_level.find("+name+")";
                    }
                    else if(!value(to,"target",entity,0))return false;
                    const auto suffix=std::to_string(to);
                    // Evaluate the entity expression once, then guard both null and destroyed entities.
                    source+=pad+"Entity@ bp_attach_"+suffix+" = "+entity+";\n";
                    source+=pad+"bool bp_value_"+suffix+" = bp_attach_"+suffix+" !is null && bp_attach_"+suffix+".alive;\n";
                    source+=pad+"if (bp_value_"+suffix+") bp_attach_"+suffix+".add(BP_Behaviour_"+n.ref+"());\n";
                    available[to]=true;mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="actor:cast-class")
                {
                    std::string actor;if(!value(to,"actor",actor,0))return false;
                    const auto v="bp_value_"+std::to_string(to);
                    source+=pad+"Entity@ "+v+" = "+actor+";\n";
                    const auto typed="bp_typed_"+std::to_string(to);
                    source+=pad+"BP_Behaviour_"+n.ref+"@ "+typed+" = null;\n";
                    source+=pad+"if (Space::validEntity("+v+")) @"+typed+" = cast<BP_Behaviour_"+n.ref+">("+v+".behaviour);\n";
                    source+=pad+"if ("+typed+" !is null)\n"+pad+"{\n";mark(start,to);
                    const auto outer=available;available[to]=true;
                    if(!flow(to,"success",indent+1,depth+1))return false;
                    available=outer;source+=pad+"}\n"+pad+"else\n"+pad+"{\n"+pad+"    @"+v+" = null;\n";
                    if(!flow(to,"failure",indent+1,depth+1))return false;
                    available=outer;available[to]=true;source+=pad+"}\n";
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="async:wait"||n.kind=="async:next")
                {
                    if(graph.dataRole!="coroutine")return fail(to,"Wait nodes require a coroutine.");
                    if(n.kind=="async:next")source+=pad+"nextUpdate();\n";
                    else {std::string seconds;if(!value(to,"seconds",seconds,0))return false;source+=pad+"wait(max(float(0), "+seconds+"));\n";}
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="async:start")
                {
                    const auto* target=document.function(graph.owner,n.ref);
                    if(!target||target->dataRole!="coroutine")return fail(to,"Select a coroutine graph.");
                    source+=pad+"::start(Coroutine(this.bp_fn_"+n.ref+"));\n";
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="dispatch:bind-listener"||n.kind=="dispatch:unbind-listener")
                {
                    if(graph.inlineMacro||incoming(to,"handler"))return fail(to,"Select a constant listener name in a callable graph.");
                    const auto it=std::find_if(n.values.begin(),n.values.end(),[](const BlueprintDocument::InputValue& v){return v.pin=="handler";});
                    const auto listeners=document.dispatcherListeners(graph.owner,n.ref);
                    if(it==n.values.end()||std::none_of(listeners.begin(),listeners.end(),[&](const Graph* g){return g->name==it->value;}))
                        return fail(to,"Select a local void handler with the same parameter types as the dispatcher.");
                    source+=pad+"bp_listener_"+std::to_string(n.ref.size())+"_"+n.ref+"_"+it->value+(n.kind=="dispatch:bind-listener"?" = true;\n":" = false;\n");
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="dispatch:bind"||n.kind=="dispatch:unbind")
                {
                    if(graph.inlineMacro)return fail(to,"Dispatcher binding requires a callable graph.");
                    source+=pad+"bp_bound_"+n.ref+(n.kind=="dispatch:bind"?" = true;\n":" = false;\n");
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="data:method-call")
                {
                    const auto* method=document.objectMethodGraph(n.ref);
                    if(!method||method->objectMethod=="constructor")return fail(to,"Unknown object method.");
                    std::string target;if(!value(to,"target",target,0))return false;
                    std::string call="("+target+").bp_method_"+method->objectMethod+"(";
                    for(size_t i=0;i<method->parameters.size();++i)
                    {std::string arg;if(!value(to,"arg_"+method->parameters[i].name,arg,0))return false;if(i)call+=", ";call+=arg;}
                    call+=")";
                    if(method->returnType=="void")source+=pad+call+";\n";
                    else {source+=pad+method->returnType+" bp_value_"+std::to_string(to)+" = "+call+";\n";available[to]=true;}
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="data:write-struct"||n.kind=="data:write-object")
                {
                    const auto* decl=document.dataType(n.ref);
                    const auto* wire=incoming(to,"target");
                    if(!decl||!wire)return fail(to,"Connect a structure field or module variable.");
                    const auto& targetNode=graph.nodes[wire->from];
                    if(n.kind=="data:write-struct"&&targetNode.kind!="typed:field:get"&&targetNode.kind!="typed:global:get")
                        return fail(to,"Set structure members requires a stored variable, not a temporary object.");
                    std::string target;if(!value(to,"target",target,0))return false;
                    size_t writes=0;
                    for(const auto& p:decl->parameters)
                    {
                        const auto pinName="member_"+p.name;
                        if(!incoming(to,pinName)&&std::none_of(n.values.begin(),n.values.end(),[&](const BlueprintDocument::InputValue& v){return v.pin==pinName;}))continue;
                        std::string member;if(!value(to,pinName,member,0))return false;
                        source+=pad+(p.type.ends_with("@")?"@":"")+"("+target+").bp_"+p.name+" = "+member+";\n";++writes;
                    }
                    if(!writes)return fail(to,"Connect or enter at least one member value.");
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(blueprintInvokesFunction(n.kind)||n.kind=="call:parent")
                {
                    const auto* target=n.kind=="call:library"?document.libraryFunction(n.ref):n.kind=="call:parent"?document.function(document.parentBehaviour(graph.owner),graph.name):document.function(graph.owner,n.ref);
                    if(!target)return fail(to,"Missing function.");
                    if(target->inlineMacro)
                    {
                        if(depth>96||source.size()>1024*1024)return fail(to,"Inline macro expansion limit.");
                        source+=pad+"{ // inline macro "+n.ref+"\n";
                        // Evaluate each parameter once, before shadowing caller argument names.
                        for(size_t i=0;i<target->parameters.size();++i)
                        {
                            const auto& p=target->parameters[i];std::string v;if(!value(to,"arg_"+p.name,v,0))return false;
                            source+=pad+"    "+p.type+" bp_macro_arg_"+std::to_string(i)+" = "+v+";\n";
                        }
                        for(size_t i=0;i<target->parameters.size();++i)
                        {
                            const auto& p=target->parameters[i];source+=pad+"    "+p.type+" bp_arg_"+p.name+" = bp_macro_arg_"+std::to_string(i)+";\n";
                        }
                        mark(start,to);
                        const auto entry=std::find_if(target->nodes.begin(),target->nodes.end(),[](const BlueprintDocument::Node& item){return item.kind=="entry";});
                        if(entry==target->nodes.end())return fail(to,"Missing macro entry.");
                        Emitter inner{document,*target,source,error,std::vector<bool>(target->nodes.size(),false),std::vector<bool>(target->nodes.size(),false),static_cast<size_t>(target-document.graphs.data()),location,spans,budget};
                        if(!inner.flow(static_cast<size_t>(entry-target->nodes.begin()),"then",indent+1,depth+1))return false;
                        budget=inner.budget;source+=pad+"}\n";
                        if(source.size()>1024*1024)return fail(to,"Inline macro generated source exceeds limit.");
                        node=to;pin="then";++depth;continue;
                    }
                    std::string args;
                    for(const auto& p:target->parameters)
                    {
                        std::string v;if(!value(to,"arg_"+p.name,v,0))return false;
                        if(!args.empty())args+=", ";
                        args+=v;
                    }
                    const auto call=(n.kind=="call:parent"?"BP_Behaviour_"+target->owner.substr(10)+"::":"")+(target->sharedLibrary?"bp_lib_":"bp_fn_")+target->name+"("+args+")";
                    if(n.kind=="dispatch:broadcast")
                    {
                        if(graph.inlineMacro)return fail(to,"Dispatcher broadcast requires a callable graph.");
                        if(document.dispatcherListeners(target->owner,n.ref).empty())source+=pad+"if (bp_bound_"+n.ref+") "+call+";\n";
                        else source+=pad+"bp_broadcast_"+n.ref+"("+args+");\n";
                    }
                    else if(target->returnType=="void")source+=pad+call+";\n";
                    else
                    {
                        source+=pad+target->returnType+" bp_value_"+std::to_string(to)+" = "+call+";\n";available[to]=true;
                    }
                    mark(start,to);node=to;pin="then";++depth;continue;
                }
                if(n.kind=="return:function")
                {
                    std::string v;
                    if(graph.returnType!="void"&&!value(to,"value",v,0))return false;
                    source+=pad+(v.empty()?"return;":"return "+v+";")+"\n";mark(start,to);return true;
                }
                if(n.kind=="flow:controlled-gate")
                {
                    if(graph.inlineMacro)return fail(to,"Stateful gates are not supported in inline macros.");
                    const auto state="bp_flow_state_"+std::to_string(graphIndex)+"_"+std::to_string(to);
                    if(gateCommand)
                    {
                        if(found->input=="open")source+=pad+state+" = 1;\n";
                        else if(found->input=="close")source+=pad+state+" = 0;\n";
                        else if(found->input=="toggle")source+=pad+state+" = 1 - "+state+";\n";
                        else return fail(to,"Unknown gate command.");
                        mark(start,to);return true;
                    }
                    const auto outer=available;
                    source+=pad+"if ("+state+" != 0)\n"+pad+"{\n";mark(start,to);
                    if(!flow(to,"body",indent+1,depth+1))return false;
                    available=outer;source+=pad+"}\n";return true;
                }
                if(n.kind=="data:enum-switch")
                {
                    const auto* decl=document.dataType(n.ref);std::string v;if(!decl||!value(to,"value",v,0))return false;
                    const auto type="BP_Data_"+decl->name,choice="bp_enum_choice_"+std::to_string(to);
                    source+=pad+type+" "+choice+" = "+v+";\n";
                    const auto outer=available;
                    for(size_t i=0;i<decl->parameters.size();++i)
                    {
                        const auto& member=decl->parameters[i].name;
                        source+=pad+(i?"else if (":"if (")+choice+" == "+type+"::bp_"+member+")\n"+pad+"{\n";
                        if(i==0)mark(start,to);
                        if(!flow(to,"case_"+member,indent+1,depth+1))return false;
                        available=outer;source+=pad+"}\n";
                    }
                    source+=pad+"else\n"+pad+"{\n";if(!flow(to,"default",indent+1,depth+1))return false;
                    available=outer;source+=pad+"}\n";node=to;pin="then";++depth;continue;
                }
                if(n.kind=="flow:flip-flop"||n.kind=="flow:multi-gate"||n.kind=="flow:switch-int")
                {
                    const bool flip=n.kind=="flow:flip-flop",multi=n.kind=="flow:multi-gate";
                    const auto suffix=std::to_string(to),state="bp_flow_state_"+std::to_string(graphIndex)+"_"+suffix,choice="bp_choice_"+suffix;
                    if(flip||multi)
                    {
                        if(graph.inlineMacro)return fail(to,"Stateful flow nodes are not supported in inline macros.");
                        std::string reset,loop;
                        if(!value(to,"reset",reset,0)||(multi&&!value(to,"loop",loop,0)))return false;
                        source+=pad+"if ("+reset+") "+state+" = 0;\n";
                        if(multi)source+=pad+"if ("+state+" >= 4 && ("+loop+")) "+state+" = 0;\n";
                        source+=pad+"int "+choice+" = "+state+";\n";
                        source+=pad+(flip?state+" = 1 - "+state+";\n":"if ("+state+" < 4) ++"+state+";\n");
                    }
                    else
                    {
                        std::string v;if(!value(to,"value",v,0))return false;
                        source+=pad+"int "+choice+" = "+v+";\n";
                    }
                    const auto outer=available;
                    const std::vector<std::string> ports=flip?std::vector<std::string>{"a","b"}:std::vector<std::string>{"first","second","third","fourth"};
                    for(size_t i=0;i<ports.size();++i)
                    {
                        std::string key=std::to_string(i);
                        if(!flip&&!multi&&!value(to,"case"+key,key,0))return false;
                        source+=pad+(i?"else if (":"if (")+choice+" == ("+key+"))\n"+pad+"{\n";
                        if(i==0)mark(start,to);
                        if(!flow(to,ports[i],indent+1,depth+1))return false;
                        available=outer;source+=pad+"}\n";
                    }
                    if(!flip&&!multi)
                    {
                        source+=pad+"else\n"+pad+"{\n";
                        if(!flow(to,"default",indent+1,depth+1))return false;
                        available=outer;source+=pad+"}\n";
                    }
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="flow:priority")
                {
                    std::string first,second,third;
                    if(!value(to,"first",first,0)||!value(to,"second",second,0)||!value(to,"third",third,0))return false;
                    const auto outer=available;
                    const std::pair<const char*,std::string> choices[]={{"first",first},{"second",second},{"third",third},{"otherwise",""}};
                    bool started=false;
                    for(const auto& choice:choices)
                    {
                        source+=pad+(choice.second.empty()?std::string("else"):(started?"else if (":"if (")+choice.second+")")+"\n"+pad+"{\n";
                        if(!started)mark(start,to);
                        started=true;
                        if(!flow(to,choice.first,indent+1,depth+1))return false;
                        available=outer;source+=pad+"}\n";
                    }
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="flow:cooldown")
                {
                    if(graph.inlineMacro)return fail(to,"Stateful flow nodes belong in events or functions, not inline macros.");
                    std::string dt,seconds,reset;
                    if(!value(to,"dt",dt,0)||!value(to,"seconds",seconds,0)||!value(to,"reset",reset,0))return false;
                    const auto state="bp_flow_state_"+std::to_string(graphIndex)+"_"+std::to_string(to);
                    const auto outer=available;
                    source+=pad+"if ("+reset+") "+state+" = 0;\n";
                    source+=pad+"if ("+state+" > 0) "+state+" -= ("+dt+");\n";
                    source+=pad+"if ("+state+" <= 0)\n"+pad+"{\n"+pad+"    "+state+" = ("+seconds+");\n";
                    mark(start,to);
                    if(!flow(to,"body",indent+1,depth+1))return false;
                    available=outer;source+=pad+"}\n";
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind.rfind("flow:foreach:",0)==0)
                {
                    std::string target;if(!value(to,"target",target,0))return false;
                    const auto element=n.kind.substr(13),suffix=std::to_string(to),array="bp_each_array_"+suffix,index="bp_index_"+suffix,limit="bp_each_limit_"+suffix;
                    const auto outer=available;
                    source+=pad+"{\n"+pad+"    array<"+element+">@ "+array+" = "+target+";\n";
                    source+=pad+"    if ("+array+" !is null)\n"+pad+"    {\n";
                    source+=pad+"        uint "+limit+" = "+array+".length();\n";
                    source+=pad+"        if ("+limit+" > 10000) "+limit+" = 10000;\n";
                    source+=pad+"        for (uint "+index+" = 0; "+index+" < "+limit+" && "+index+" < "+array+".length(); ++"+index+")\n"+pad+"        {\n";
                    source+=pad+"            "+element+" bp_element_"+suffix+" = "+array+"["+index+"];\n";
                    mark(start,to);available[to]=true;
                    if(!flow(to,"body",indent+3,depth+1))return false;
                    available=outer;source+=pad+"        }\n"+pad+"    }\n"+pad+"}\n";
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="flow:do-once"||n.kind=="flow:do-n"||n.kind=="flow:gate")
                {
                    const auto outer=available;
                    if(n.kind=="flow:gate")
                    {
                        std::string open;if(!value(to,"open",open,0))return false;
                        source+=pad+"if ("+open+")\n";
                    }
                    else
                    {
                        if(graph.inlineMacro)return fail(to,"Stateful flow nodes belong in events or functions, not inline macros.");
                        std::string reset,count="1";
                        if(!value(to,"reset",reset,0)||(n.kind=="flow:do-n"&&!value(to,"count",count,0)))return false;
                        const auto state="bp_flow_state_"+std::to_string(graphIndex)+"_"+std::to_string(to);
                        source+=pad+"if ("+reset+") "+state+" = 0;\n";
                        source+=pad+"if ("+state+" < 10000 && "+state+" < ("+count+"))\n";
                    }
                    source+=pad+"{\n";
                    if(n.kind!="flow:gate")
                        source+=pad+"    ++bp_flow_state_"+std::to_string(graphIndex)+"_"+std::to_string(to)+";\n";
                    mark(start,to);
                    if(!flow(to,"body",indent+1,depth+1))return false;
                    available=outer;source+=pad+"}\n";
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="sequence")
                {
                    // First and second execute in order, in separate scopes.
                    const auto outer=available;
                    bool terminated=false;
                    for(const char* output:{"first","second","then"})
                    {
                        if(terminated)
                        {
                            if(std::any_of(graph.links.begin(),graph.links.end(),[&](const Link& l){return l.from==to&&l.output==output;}))
                                return fail(to,"Sequence continuation is unreachable after return.");
                            continue;
                        }
                        if(std::string(output)=="then")break;
                        source+=pad+"{\n";
                        if(!flow(to,output,indent+1,depth+1))return false;
                        source+=pad+"}\n";available=outer;terminated=returns(to,output,0);
                    }
                    if(terminated)return true;
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="flow:for-int"||n.kind=="flow:for-uint")
                {
                    std::string limit;if(!value(to,"limit",limit,0))return false;
                    const auto index="bp_index_"+std::to_string(to);
                    const std::string type=n.kind=="flow:for-int"?"int":"uint";
                    const auto outer=available;
                    // Reevaluate the bound on every condition, as the source loop did.
                    // Never silently clamp a live-bound loop; VM statement limits still apply.
                    bool region=false;
                    for(const auto& ownerGraph:document.graphs)if(ownerGraph.owner==graph.owner)
                        for(const auto& site:ownerGraph.nodes)if(site.kind=="space:sourced-region"&&terrainInput(site,"regionFunction","FillRegion")==graph.name)region=true;
                    const auto bound=region&&graph.parameters.size()==6&&type=="uint"?
                        " && "+index+" < bp_arg_"+graph.parameters[3].name+" * bp_arg_"+graph.parameters[3].name:std::string();
                    source+=pad+"for ("+type+" "+index+" = 0; "+index+" < "+limit+bound+"; ++"+index+")\n"+pad+"{\n";
                    mark(start,to);available[to]=true;
                    if(!flow(to,"body",indent+1,depth+1))return false;
                    available=outer;source+=pad+"}\n";
                    node=to;pin="then";++depth;continue;
                }
                if(n.kind=="repeat")
                {
                    std::string count;if(!value(to,"count",count,0))return false;
                    const auto suffix=std::to_string(to),index="bp_index_"+suffix,limit="bp_limit_"+suffix;
                    const auto outer=available;
                    source+=pad+"{\n"+pad+"    int "+limit+" = "+count+";\n"+
                        pad+"    if ("+limit+" > 10000) "+limit+" = 10000;\n"+
                        pad+"    for (int "+index+" = 0; "+index+" < "+limit+"; ++"+index+")\n"+pad+"    {\n";
                    mark(start,to);available[to]=true;
                    if(!flow(to,"body",indent+2,depth+1))return false;
                    available=outer;source+=pad+"    }\n"+pad+"}\n";
                    node=to;pin="then";++depth;continue;
                }
                if(!spec||spec->call.empty()||spec->pure||spec->result.empty())
                    return fail(to,"This execution node is not supported by the native compiler yet.");
                std::string statement;
                if(!api(to,*spec,statement,0))return false;
                if(spec->hasOut)for(const auto& p:spec->outputs)if(p.name!="then"&&p.name!="result")
                    source+=pad+p.type+" bp_out_"+std::to_string(to)+"_"+p.name+";\n";
                if(spec->result!="void")
                {
                    source+=pad+spec->result+" bp_value_"+std::to_string(to)+" = "+statement+";\n";
                    available[to]=true;
                }
                else source+=pad+statement+";\n";
                if(spec->hasOut)available[to]=true;
                mark(start,to);
                if(source.size()>1024*1024)return fail(to,"Generated source exceeds the size limit.");
                node=to;pin="then";++depth;continue;
                }
            }
        };
    }
    bool compileBlueprintOwner(const BlueprintDocument& document,const std::string& owner,std::string& source,std::string& error,BlueprintLocation* location,BlueprintSourceMap* map,BlueprintBakeExport* offline)
    {
        if(location)*location={};
        std::vector<ByteSpan> spans;
        // Validate the public graph model before reading any endpoints.
        std::string checked;
        if(!document.serialize(checked,error))return false;
        std::string result;
        // Widget instance lookup is bounded by the native hierarchy budget.
        // Qualified component IDs are relative to the explicit instance root.
        bool widgetLookup=false;
        for(const auto& g:document.graphs)for(const auto& n:g.nodes)if(n.kind=="ui:element")widgetLookup=true;
        if(widgetLookup)result+=R"BP_WIDGET(Widget@ bp_widget_element_walk(Widget@ root, const string &in target, uint depth)
{
    if (root is null || depth > 32) return null;
    if (root.id == target) return root;
    for (uint i = 0; i < root.children; ++i)
    {
        Widget@ found = bp_widget_element_walk(root.child(i), target, depth + 1);
        if (found !is null) return found;
    }
    return null;
}
Widget@ bp_widget_element(Widget@ instance, const string &in id)
{
    if (instance is null || id == "") return null;
    Widget@ found = bp_widget_element_walk(instance, instance.id + "/" + id, 0);
    if (found !is null) return found;
    return bp_widget_element_walk(instance, id, 0);
}
)BP_WIDGET";
        std::vector<BlueprintPin> vars;
        const auto owners=document.screens();
        if(std::find(owners.begin(),owners.end(),owner)==owners.end()){error="Unknown screen "+owner;return false;}
        // Generate shared native behaviour classes in each screen module, before the Screen.
        bool usesLevel=false,touch=false,agent=false;
        for(const auto& graph:document.graphs)if(graph.owner==owner)
        {
            touch=touch||graph.name=="onLevelTouch";agent=agent||graph.name=="onLevelAgent";
            for(const auto& node:graph.nodes)if(node.kind.rfind("level:",0)==0)usesLevel=true;
        }
        usesLevel=usesLevel||touch||agent;
        // The Level helper calls delegates while iterating its own arrays. Do not permit rebuilding,
        // clearing or recursively updating it on that stack, including via reusable functions.
        std::vector<size_t> work;std::vector<bool> checkedGraphs(document.graphs.size(),false);
        for(size_t i=0;i<document.graphs.size();++i)
            if(document.graphs[i].owner==owner&&(document.graphs[i].name=="onLevelTouch"||document.graphs[i].name=="onLevelAgent"))work.push_back(i);
        while(!work.empty())
        {
            const auto i=work.back();work.pop_back();if(checkedGraphs[i])continue;checkedGraphs[i]=true;
            const auto& graph=document.graphs[i];
            for(size_t n=0;n<graph.nodes.size();++n)
            {
                const auto& node=graph.nodes[n];
                if(node.kind=="level:load"||node.kind=="level:clear"||node.kind=="level:update")
                {
                    if(location)*location={i,n};
                    error=graph.name+": Level callbacks cannot load, clear or update the level recursively. Set a variable and handle it after Update native level.";
                    return false;
                }
                if(blueprintInvokesFunction(node.kind))
                    for(size_t j=0;j<document.graphs.size();++j)
                        if(document.graphs[j].owner==owner&&document.graphs[j].kind=="function"&&document.graphs[j].name==node.ref)work.push_back(j);
            }
        }
        if(agent)
        {
            std::fill(checkedGraphs.begin(),checkedGraphs.end(),false);
            for(size_t i=0;i<document.graphs.size();++i)
                if(document.graphs[i].owner==owner&&document.graphs[i].name=="onLevelAgent")work.push_back(i);
            while(!work.empty())
            {
                const auto i=work.back();work.pop_back();
                if(checkedGraphs[i])continue;
                checkedGraphs[i]=true;
                const auto& graph=document.graphs[i];
                for(size_t n=0;n<graph.nodes.size();++n)
                {
                    const auto& node=graph.nodes[n];
                    if(node.kind=="level:show"||node.kind=="level:hide")
                    {
                        if(location)*location={i,n};
                        error=graph.name+": Agent callbacks cannot change Level visibility during Crowd.update. Request it after Update native level.";
                        return false;
                    }
                    if(blueprintInvokesFunction(node.kind))
                        for(size_t j=0;j<document.graphs.size();++j)
                            if(document.graphs[j].owner==owner&&document.graphs[j].kind=="function"&&document.graphs[j].name==node.ref)work.push_back(j);
                }
            }
        }
        if(usesLevel)result+="#include \"engine:scene.as\"\n\n";
        // Typed bounded collections compile to ordinary AngelScript classes using
        // the existing native array add-on. Only emit classes the project uses.
        for(const std::string collection:{"Map","Set"})for(const std::string element:{"Int","String"})
        {
            const bool isMap=collection=="Map";
            const std::string type="BP_"+collection+element,scalar=element=="Int"?"int":"string",key=isMap?"string":scalar;
            bool used=false;
            for(const auto& g:document.graphs)
            {
                for(const auto& f:g.fields)if(f.type==type)used=true;
                for(const auto& f:g.globals)if(f.type==type)used=true;
                for(const auto& n:g.nodes)if(n.kind=="var:get:"+type||n.kind=="global:get:"+type||n.kind.rfind("collection:"+type+":",0)==0)used=true;
            }
            if(!used)continue;
            result+="class "+type+"\n{\n    private array<"+key+"> keys;\n";
            if(isMap)result+="    private array<"+scalar+"> values;\n";
            result+="    private int bp_find("+key+" key) { for (uint i = 0; i < keys.length(); ++i) if (keys[i] == key) return int(i); return -1; }\n";
            result+="    uint bp_length() { return keys.length(); }\n    bool bp_contains("+key+" key) { return bp_find(key) >= 0; }\n";
            result+="    void bp_clear() { keys.resize(0);"+std::string(isMap?" values.resize(0);":"")+" }\n";
            result+="    bool bp_remove("+key+" key) { int at = bp_find(key); if (at < 0) return false; keys.removeAt(uint(at));"+std::string(isMap?" values.removeAt(uint(at));":"")+" return true; }\n";
            if(isMap)
            {
                result+="    "+scalar+" bp_get(string key, "+scalar+" fallback) { int at = bp_find(key); if (at < 0) return fallback; return values[uint(at)]; }\n";
                result+="    bool bp_set(string key, "+scalar+" value) { int at = bp_find(key); if (at >= 0) { values[uint(at)] = value; return true; } if (keys.length() >= 4096) return false; keys.insertLast(key); values.insertLast(value); return true; }\n";
            }
            else result+="    bool bp_add("+key+" key) { if (bp_find(key) >= 0 || keys.length() >= 4096) return false; keys.insertLast(key); return true; }\n";
            result+="}\n";
        }
        for(const auto& f:document.moduleGlobals(owner))
        {
            result+=f.type+" bp_global_"+f.name;
            if(f.initialized)
            {
                std::string literal;
                Emitter e{document,document.graphs.front(),result,error,{}, {},0,location,spans};
                if(!e.fieldValue(f.type,f.value,literal))return false;
                result+=" = "+literal;
            }
            result+=";\n";
        }
        for(const auto& g:document.graphs)if(g.dataRole=="enum"||g.dataRole=="struct")
        {
            const auto type="BP_Data_"+g.name;
            if(g.dataRole=="enum")
            {
                result+="enum "+type+" { ";
                for(size_t i=0;i<g.parameters.size();++i){if(i)result+=", ";result+="bp_"+g.parameters[i].name+" = "+std::to_string(i);}
                result+=" }\n";
            }
            else
            {
                result+="class "+type+"\n{\n";
                std::string args,body;
                for(const auto& p:g.parameters)
                {
                    result+="    "+p.type+" bp_"+p.name;
                    const auto field=std::find_if(g.fields.begin(),g.fields.end(),[&](const BlueprintDocument::Field& f){return f.name==p.name&&f.initialized;});
                    if(field!=g.fields.end())
                    {
                        Emitter e{document,g,result,error,{}, {},static_cast<size_t>(&g-document.graphs.data()),location,spans};
                        std::string initial;if(!e.fieldValue(p.type,field->value,initial))return false;result+=" = "+initial;
                    }
                    result+=";\n";
                    if(!args.empty())args+=", ";
                    args+=p.type+" value_"+p.name;
                    body+="        "+std::string(p.type.ends_with("@")?"@":"")+"bp_"+p.name+" = value_"+p.name+";\n";
                }
                if(!document.objectMethod(g.name,"constructor"))
                    result+="    "+type+"() {}\n    "+type+"("+args+")\n    {\n"+body+"    }\n";
                for(size_t gi=0;gi<document.graphs.size();++gi)
                {
                    const auto& method=document.graphs[gi];if(method.objectType!=g.name)continue;
                    const auto entry=std::find_if(method.nodes.begin(),method.nodes.end(),[](const BlueprintDocument::Node& n){return n.kind=="entry";});
                    if(entry==method.nodes.end()){error="Missing object method entry.";return false;}
                    const auto index=static_cast<size_t>(entry-method.nodes.begin());
                    std::string signature;for(const auto& p:method.parameters){if(!signature.empty())signature+=", ";signature+=(p.constRef?"const "+p.type+" &in":p.type)+" bp_arg_"+p.name;}
                    const auto start=result.size();
                    result+="    "+(method.objectMethod=="constructor"?type:method.returnType+" bp_method_"+method.objectMethod)+"("+signature+")\n    {\n";
                    spans.push_back({start,result.size(),{gi,index}});
                    Emitter e{document,method,result,error,std::vector<bool>(method.nodes.size(),false),std::vector<bool>(method.nodes.size(),false),gi,location,spans};
                    if(method.returnType!="void"&&!e.returns(index,"then",0))return e.fail(index,"Not every object method path returns a value.");
                    if(!e.flow(index,"then",2,0))return false;
                    result+="    }\n";
                }
                result+="}\n";
            }
        }
        for(size_t gi=0;gi<document.graphs.size();++gi)
        {
            const auto& g=document.graphs[gi];if(!g.sharedLibrary)continue;
            const auto entry=std::find_if(g.nodes.begin(),g.nodes.end(),[](const BlueprintDocument::Node& n){return n.kind=="entry";});
            if(entry==g.nodes.end()){error="Missing library entry.";return false;}
            const auto index=static_cast<size_t>(entry-g.nodes.begin());
            std::string scratch;std::vector<ByteSpan> ignored;
            if(g.inlineMacro)
            {
                Emitter e{document,g,scratch,error,std::vector<bool>(g.nodes.size(),false),std::vector<bool>(g.nodes.size(),false),gi,location,ignored};
                if(!e.flow(index,"then",1,0))return false;
                continue;
            }
            std::string signature;for(const auto& p:g.parameters){if(!signature.empty())signature+=", ";signature+=(p.constRef?"const "+p.type+" &in":p.type)+" bp_arg_"+p.name;}
            const auto start=result.size();result+=g.returnType+" bp_lib_"+g.name+"("+signature+")\n{\n";
            spans.push_back({start,result.size(),{gi,index}});
            Emitter e{document,g,result,error,std::vector<bool>(g.nodes.size(),false),std::vector<bool>(g.nodes.size(),false),gi,location,spans};
            if(g.returnType!="void"&&!e.returns(index,"then",0))return e.fail(index,"Not every library execution path returns a value.");
            if(!e.flow(index,"then",1,0))return false;
            result+="}\n";
        }
        if(!document.validateIndependentWidgets(error))return false;
        const auto widgetOwners=document.widgetGraphAssets();
        const auto isWidgetScript=[&](size_t i){return !document.widgetScriptClass(widgetOwners[i]).empty();};
        for(const auto& asset:document.visualAssets())if(asset.independentScript)
        {
            result+="class "+document.widgetScriptClass(asset.id)+"\n{\n";
            for(size_t gi=0;gi<document.graphs.size();++gi)
            {
                const auto& g=document.graphs[gi];if(g.owner!=owner||widgetOwners[gi]!=asset.id)continue;
                for(size_t ni=0;ni<g.nodes.size();++ni)
                {
                    const auto& kind=g.nodes[ni].kind;
                    if(kind=="flow:do-once"||kind=="flow:do-n"||kind=="flow:flip-flop"||kind=="flow:multi-gate"||kind=="flow:controlled-gate")
                        result+="    int bp_flow_state_"+std::to_string(gi)+"_"+std::to_string(ni)+" = 0;\n";
                    else if(kind=="flow:cooldown")
                        result+="    float bp_flow_state_"+std::to_string(gi)+"_"+std::to_string(ni)+" = 0;\n";
                }
                const auto entry=std::find_if(g.nodes.begin(),g.nodes.end(),[](const BlueprintDocument::Node& node){return node.kind=="entry";});
                if(entry==g.nodes.end()){error="Missing widget graph entry.";return false;}
                const auto index=static_cast<size_t>(entry-g.nodes.begin());
                std::string signature;
                for(const auto& p:g.parameters){if(!signature.empty())signature+=", ";signature+=(p.constRef?"const "+p.type+" &in":p.type)+" bp_arg_"+p.name;}
                const auto start=result.size();result+="    "+g.returnType+" bp_fn_"+g.name+"("+signature+")\n    {\n";
                spans.push_back({start,result.size(),{gi,index}});
                Emitter e{document,g,result,error,std::vector<bool>(g.nodes.size(),false),std::vector<bool>(g.nodes.size(),false),gi,location,spans};
                if(g.returnType!="void"&&!e.returns(index,"then",0))return e.fail(index,"Not every widget execution path returns a value.");
                if(!e.flow(index,"then",2,0))return false;
                result+="    }\n";
            }
            result+="}\n";
        }
        std::vector<std::string> classes;
        for(const auto& name:document.behaviours())
        {
            const auto classOwner="behaviour:"+name;
            const auto scope=document.moduleForOwner(classOwner);
            if(scope.empty()||scope==owner)classes.push_back(classOwner);
        }
        const auto depth=[&](const std::string& value){unsigned n=0;for(auto at=document.parentBehaviour(value);!at.empty()&&n<16;at=document.parentBehaviour(at))++n;return n;};
        std::stable_sort(classes.begin(),classes.end(),[&](const std::string& a,const std::string& b){return depth(a)<depth(b);});
        classes.push_back(owner);
        for(const auto& classOwner:classes)
        {
        const bool behaviour=classOwner!=owner;
        const auto parent=document.parentBehaviour(classOwner);
        result+=behaviour?"class BP_Behaviour_"+classOwner.substr(10)+" : "+(parent.empty()?"Behaviour":"BP_Behaviour_"+parent.substr(10))+"\n{\n":"class BP_NativeScreen : Screen\n{\n";
        if(!behaviour&&usesLevel)result+="    Level bp_level;\n";
        // Each callable void graph can be used as an instance-local named signal.
        // Fields live on the declaring class, so inherited handlers share the binding.
        for(const auto& g:document.graphs)
            if(g.owner==classOwner&&g.kind=="function"&&!g.sharedLibrary&&g.dataRole!="enum"&&g.dataRole!="struct"&&g.returnType=="void"&&!g.inlineMacro&&
                !document.function(parent,g.name))
                result+="    bool bp_bound_"+g.name+" = false;\n";
        for(const auto& g:document.graphs)if(g.owner==classOwner&&g.kind=="function")
        {
            const auto listeners=document.dispatcherListeners(classOwner,g.name);if(listeners.empty()||document.function(classOwner,g.name)!=&g||document.function(parent,g.name))continue;
            const auto key="bp_listener_"+std::to_string(g.name.size())+"_"+g.name+"_";
            for(const auto* handler:listeners)result+="    bool "+key+handler->name+" = false;\n";
            std::string signature,args;
            for(const auto& p:g.parameters){if(!args.empty()){args+=", ";signature+=", ";}args+="bp_arg_"+p.name;signature+=(p.constRef?"const "+p.type+" &in":p.type)+" bp_arg_"+p.name;}
            result+="    void bp_broadcast_"+g.name+"("+signature+")\n    {\n";
            result+="        bool bp_primary = bp_bound_"+g.name+";\n";
            for(size_t i=0;i<listeners.size();++i)result+="        bool bp_snapshot_"+std::to_string(i)+" = "+key+listeners[i]->name+";\n";
            result+="        if (bp_primary) bp_fn_"+g.name+"("+args+");\n";
            for(size_t i=0;i<listeners.size();++i)result+="        if (bp_snapshot_"+std::to_string(i)+") bp_fn_"+listeners[i]->name+"("+args+");\n";
            result+="    }\n";
        }
        if(!document.variables(vars,error,classOwner))return false;
        std::vector<BlueprintPin> inherited;
        if(!parent.empty()&&!document.variables(inherited,error,parent))return false;
        // Source declaration order matters when native asset calls run during construction.
        std::vector<std::string> declaredOrder;
        for(const auto& g:document.graphs)if(g.owner==classOwner&&g.dataRole!="struct")
            for(const auto& field:g.fields)declaredOrder.push_back(field.name);
        std::stable_sort(vars.begin(),vars.end(),[&](const BlueprintPin& a,const BlueprintPin& b)
        {return std::find(declaredOrder.begin(),declaredOrder.end(),a.name)<std::find(declaredOrder.begin(),declaredOrder.end(),b.name);});
        std::string initializers;
        for(const auto& v:vars)
        {
            if(std::any_of(inherited.begin(),inherited.end(),[&](const BlueprintPin& p){return p.name==v.name;}))
            {
                for(const auto& g:document.graphs)if(g.owner==classOwner&&g.dataRole!="struct")for(const auto& field:g.fields)if(field.name==v.name&&field.initialized)
                {
                    std::string literal;Emitter e{document,g,result,error,{}, {},0,location,spans};
                    if(!e.fieldValue(field.type,field.value,literal))return false;
                    if(!blueprintArrayElement(field.type).empty()&&field.value.rfind("size:",0)!=0)literal=field.type+"("+literal+")";
                    initializers+="        "+std::string(field.type.ends_with("@")?"@":"")+"bp_var_"+field.name+" = "+literal+";\n";
                }
                continue;
            }
            result+="    "+v.type+" bp_var_"+v.name;
            for(const auto& g:document.graphs)if(g.owner==classOwner&&g.dataRole!="struct")for(const auto& f:g.fields)
                if(f.name==v.name&&f.initialized)
                {
                    std::string literal;
                    // Reuse the node literal emitter for precisely the same type and escaping rules.
                    Emitter e{document,g,result,error,{}, {},0,location,spans};
                    if(!e.fieldValue(f.type,f.value,literal))return false;
                    result+=" = "+literal;
                }
            result+=";\n";
        }
        if(!initializers.empty())result+="    BP_Behaviour_"+classOwner.substr(10)+"()\n    {\n"+initializers+"    }\n";
        // Widgets set to follow a variable in the designer: one method, run at the start of every update.
        std::string bindings;
        if(!behaviour)
        {
            std::vector<std::string> pages;
            for(const auto& g:document.graphs)if(g.owner==classOwner)for(const auto& n:g.nodes)if(n.kind=="ui:load-asset")
                for(const auto& v:n.values)if(v.pin=="id"&&std::find(pages.begin(),pages.end(),v.value)==pages.end())pages.push_back(v.value);
            for(const auto& page:pages)
            {
                std::string json,why;if(!document.visualWidgetForOwner(page,classOwner,json,why))continue;
                JsonTree tree;if(!tree.parse(json.data(),json.size()))continue;
                const auto walk=[&](auto&& self,JsonTree::Value item)->bool
                {
                    if(item.isObject()&&item["bindTo"].isString()&&*item["bindTo"].text())
                    {
                        const std::string name=item["bindTo"].text(),id=item["id"].text();
                        const auto found=std::find_if(vars.begin(),vars.end(),[&](const BlueprintPin& p){return p.name==name;});
                        const bool meter=item["progress"].exists();
                        if(id.empty()){error="A widget that follows "+name+" needs an ID.";return false;}
                        if(found==vars.end()){error=id+" follows "+name+", but this screen has no variable with that name.";return false;}
                        const bool number=found->type=="float"||found->type=="double"||found->type=="int"||found->type=="uint";
                        if(meter?!number:!(number||found->type=="bool"||found->type=="string"))
                        {error=id+" can't follow "+name+": "+(meter?"a bar needs a number.":"text needs a number, true/false or a string.");return false;}
                        std::string quoted="\"";for(const char ch:id){if(ch=='"'||ch=='\\')quoted+='\\';quoted+=ch;}quoted+="\"";
                        bindings+="        {\n            Widget@ bound = Ui::find("+quoted+");\n            if (bound !is null) ";
                        if(meter)
                        {
                            const double full=item["bindMax"].exists()?static_cast<double>(item["bindMax"].number()):1.0;
                            bindings+="bound.value = float(bp_var_"+name+") / float("+std::to_string(full>0?full:1.0)+");\n";
                        }
                        else bindings+="bound.text = \"\" + bp_var_"+name+";\n";
                        bindings+="        }\n";
                    }
                    if(item.isObject()||item.isArray())for(auto child=item.first();child.exists();child=child.next())if(!self(self,child))return false;
                    return true;
                };
                if(!walk(walk,tree.root()))return false;
            }
            if(!bindings.empty())result+="    void bp_bind_widgets()\n    {\n"+bindings+"    }\n";
        }
        std::vector<std::pair<size_t,size_t>> deferred;
        // Each Timeline belongs to one screen/Behaviour instance and one Update node.
        for(size_t gi=0;gi<document.graphs.size();++gi)
        {
            const auto& g=document.graphs[gi];if(g.owner!=classOwner||isWidgetScript(gi))continue;
            for(size_t ni=0;ni<g.nodes.size();++ni)
            {
                const auto& kind=g.nodes[ni].kind;
                if(deferredTime(kind))
                {
                    deferred.emplace_back(gi,ni);
                    const auto key=deferredKey(gi,ni);
                    result+="    bool "+key+"_active = false;\n    bool "+key+"_loop = false;\n    float "+key+"_period = 0;\n    float "+key+"_remaining = 0;\n";
                }
                else if(kind=="space:sourced-region")
                {
                    const auto& n=g.nodes[ni];
                    if(std::none_of(g.links.begin(),g.links.end(),[&](const Link& l){return l.to==ni&&l.input=="in";}))continue;
                    const auto region=terrainInput(n,"regionFunction","FillRegion"),colors=terrainInput(n,"colors","false");
                    std::string why;
                    if(!terrainRegionFunction(document,g,region,why)||(colors!="true"&&colors!="false"))
                    {error=g.name+": "+(why.empty()?"Invalid region color-buffer option.":why);if(location)*location={gi,ni};return false;}
                    result+="    void "+terrainKey(gi,ni)+"(float x, float z, float spacing, uint across, array<float>@ heights, array<Color>@ colors)\n    {\n";
                    if(colors=="true")result+="        colors.resize(heights.length());\n        for (uint i = 0; i < colors.length(); ++i) colors[i] = Color(1,1,1,1);\n";
                    result+="        bp_fn_"+region+"(x, z, spacing, across, heights, colors);\n    }\n";
                }
                else if(kind=="space:sourced-land")
                {
                    const auto& n=g.nodes[ni];
                    if(std::none_of(g.links.begin(),g.links.end(),[&](const Link& l){return l.to==ni&&l.input=="in";}))continue;
                    const auto height=terrainInput(n,"heightFunction","Height"),color=terrainInput(n,"colorFunction","");
                    std::string why;
                    if(!terrainFunction(document,g,height,"float",why)||(!color.empty()&&!terrainFunction(document,g,color,"Color",why)))
                    {error=g.name+": "+why;if(location)*location={gi,ni};return false;}
                    result+="    void "+terrainKey(gi,ni)+"(float x, float z, float spacing, uint across, array<float>@ heights, array<Color>@ colors)\n    {\n";
                    if(!color.empty())result+="        colors.resize(heights.length());\n";
                    result+="        for (uint j = 0; j < across; ++j)\n        {\n            for (uint i = 0; i < across; ++i)\n            {\n                uint at = j * across + i;\n                float px = x + float(i) * spacing, pz = z + float(j) * spacing;\n                float h = bp_fn_"+height+"(px, pz);\n                heights[at] = h == h ? clamp(h, -100000.0f, 100000.0f) : 0.0f;\n";
                    if(!color.empty())result+="                Color tint = bp_fn_"+color+"(px, pz);\n                colors[at] = Color(tint.r == tint.r ? clamp(tint.r, 0.0f, 1.0f) : 0.0f, tint.g == tint.g ? clamp(tint.g, 0.0f, 1.0f) : 0.0f, tint.b == tint.b ? clamp(tint.b, 0.0f, 1.0f) : 0.0f, tint.a == tint.a ? clamp(tint.a, 0.0f, 1.0f) : 1.0f);\n";
                    result+="            }\n        }\n    }\n";
                }
                else if(kind=="camera:sequence")
                {const auto state="bp_seq_state_"+std::to_string(gi)+"_"+std::to_string(ni);result+="    float "+state+"_time = 0;\n    float "+state+"_previous = -1;\n    bool "+state+"_held = false;\n    bool "+state+"_running = false;\n";}
                else if(kind=="time:timeline"||kind=="camera:orbit-timed")
                    result+="    float bp_timeline_state_"+std::to_string(gi)+"_"+std::to_string(ni)+" = 0;\n";
                else if(kind=="flow:do-once"||kind=="flow:do-n"||kind=="flow:flip-flop"||kind=="flow:multi-gate"||kind=="flow:controlled-gate")
                    result+="    int bp_flow_state_"+std::to_string(gi)+"_"+std::to_string(ni)+" = 0;\n";
                else if(kind=="flow:cooldown")
                    result+="    float bp_flow_state_"+std::to_string(gi)+"_"+std::to_string(ni)+" = 0;\n";
            }
        }
        std::vector<std::string> ticking;
        for(auto at=classOwner;!at.empty();at=document.parentBehaviour(at))
            if(hasDeferred(document,at))ticking.push_back(at);
        std::reverse(ticking.begin(),ticking.end());
        for(size_t graphIndex=0;graphIndex<document.graphs.size();++graphIndex)
        {
            const auto& graph=document.graphs[graphIndex];
            if(graph.owner!=classOwner||graph.sharedLibrary||!graph.objectType.empty()||graph.dataRole=="enum"||graph.dataRole=="struct"||isWidgetScript(graphIndex))continue;
            const bool inheritedEmpty=!parent.empty()&&graph.kind=="event"&&graph.nodes.size()==1;
            const bool timerWrapper=inheritedEmpty&&graph.name=="update"&&!deferred.empty();
            if(inheritedEmpty&&!timerWrapper)continue;
            if(graph.inlineMacro)
            {
                // Validate even unused macro bodies, without emitting a callable method.
                std::string scratch;std::vector<ByteSpan> ignored;
                const auto entry=std::find_if(graph.nodes.begin(),graph.nodes.end(),[](const BlueprintDocument::Node& item){return item.kind=="entry";});
                if(entry==graph.nodes.end()){error="Missing macro entry.";return false;}
                Emitter validation{document,graph,scratch,error,std::vector<bool>(graph.nodes.size(),false),std::vector<bool>(graph.nodes.size(),false),graphIndex,location,ignored};
                if(!validation.flow(static_cast<size_t>(entry-graph.nodes.begin()),"then",2,0))return false;
                continue;
            }
            const auto entry=std::find_if(graph.nodes.begin(),graph.nodes.end(),[](const BlueprintDocument::Node& n){return n.kind=="entry";});
            if(entry==graph.nodes.end()){error="Missing event entry.";return false;}
            const auto index=static_cast<size_t>(entry-graph.nodes.begin());
            std::string signature=graph.kind=="function"?"":graph.name=="update"?"float dt":graph.name=="draw"?"Canvas@ canvas":
                (graph.name=="onHit"||graph.name=="onLeave")?"Entity@ other":
                graph.name=="onLevelTouch"?"const string &in bp_event_name, Entity@ bp_event_who":
                graph.name=="onLevelAgent"?"const string &in bp_event_name, const string &in bp_event_what":"";
            if(graph.kind=="function")for(const auto& p:graph.parameters)
            {
                if(!signature.empty())signature+=", ";
                signature+=(p.constRef?"const "+p.type+" &in":p.type)+" bp_arg_"+p.name;
            }
            const size_t start=result.size();
            result+="    "+(graph.kind=="function"?graph.returnType:"void")+" "+(graph.kind=="function"?"bp_fn_"+graph.name:graph.name)+"("+signature+")\n    {\n";
            if(!behaviour&&graph.name=="onEnter")
            {
                const auto& light=graph.sceneLighting;
                if(!light.valid()){error="Invalid scene lighting configuration.";return false;}
                if(light.mode!="inherit")
                {
                    const auto n=[](float v){return std::to_string(v)+"f";};
                    const bool enhanced=light.mode=="enhanced"||light.mode=="automatic";
                    const bool automatic=light.mode=="automatic";
                    result+="        Space::sun(Vec3(0.4f, 0.8f, 0.45f), Color("+n(0.9f*light.sun)+", "+n(0.86f*light.sun)+", "+n(0.78f*light.sun)+", 1));\n";
                    result+="        Space::ambient(Color("+n(0.38f*light.ambient)+", "+n(0.44f*light.ambient)+", "+n(0.55f*light.ambient)+", 1), Color("+n(0.2f*light.ambient)+", "+n(0.19f*light.ambient)+", "+n(0.17f*light.ambient)+", 1));\n";
                    result+="        Space::shadows("+n(light.shadows)+", "+n(light.shadowDistance)+");\n";
                    result+=std::string("        Space::rayTracing = ")+(automatic?"Space::canTrace":"false")+";\n";
                    if(automatic)result+="        Space::rayReflections = true;\n";
                    const std::string raster=automatic?"(Space::canTrace ? 0.0f : "+n(light.reflections)+")":n(enhanced?light.reflections:0.f);
                    const std::string ao=automatic?"(Space::canTrace ? 0.0f : "+n(light.ao)+")":n(enhanced?light.ao:0.f);
                    result+="        Space::reflections("+raster+");\n        Space::occlusion("+ao+", "+n(light.aoRadius)+");\n";
                    result+="        Space::autoExposure("+n(enhanced?light.exposure:0.f)+", "+n(light.exposureRange)+", 2.0f);\n";
                }
                if(!graph.sky.empty())
                {
                    result+="        Space::skySetup(\"";
                    for(const char c:graph.sky){if(c=='"'||c=='\\')result+='\\';if(static_cast<unsigned char>(c)>=32)result+=c;}
                    result+="\");\n";
                }
                if(touch)result+="        @bp_level.onTouch = LevelTouch(this.onLevelTouch);\n";
                if(agent)result+="        @bp_level.onAgent = LevelAgent(this.onLevelAgent);\n";
            }
            if(graph.kind=="event"&&graph.name=="update"&&!bindings.empty())result+="        bp_bind_widgets();\n";
            if(graph.kind=="event"&&graph.name=="update")
            {
                if(timerWrapper)
                {
                    result+="        BP_Behaviour_"+parent.substr(10)+"::update(dt);\n";
                    result+="        if (entity is null || !entity.alive) return;\n";
                    result+="        "+deferredTick(classOwner)+"(dt);\n";
                }
                else for(const auto& at:ticking)
                {
                    result+="        "+deferredTick(at)+"(dt);\n";
                    if(behaviour)result+="        if (entity is null || !entity.alive) return;\n";
                }
            }
            // Break the Level -> delegate -> Screen reference cycle on exit.
            if(!behaviour&&graph.name=="onExit")
            {
                if(touch)result+="        @bp_level.onTouch = null;\n";
                if(agent)result+="        @bp_level.onAgent = null;\n";
                for(const auto& item:deferred)result+="        "+deferredKey(item.first,item.second)+"_active = false;\n";
            }
            spans.push_back({start,result.size(),{graphIndex,index}});
            Emitter e{document,graph,result,error,std::vector<bool>(graph.nodes.size(),false),std::vector<bool>(graph.nodes.size(),false),graphIndex,location,spans};
            if(!behaviour&&graph.name=="onEnter")e.offline=offline;
            if(graph.returnType!="void"&&!e.returns(index,"then",0))return e.fail(index,"Not every execution path returns a value.");
            if(!e.flow(index,"then",2,0))return false;
            result+="    }\n";
            if(result.size()>1024*1024){error="Generated source exceeds the size limit.";return false;}
        }
        if(!deferred.empty())
        {
            result+="    void "+deferredTick(classOwner)+"(float dt)\n    {\n";
            // Snapshot/decrement first so a callback cannot make a new timer fire in the same tick.
            for(const auto& item:deferred)
            {
                const auto key=deferredKey(item.first,item.second);
                result+="        bool "+key+"_due = false;\n";
                result+="        if ("+key+"_active) { "+key+"_remaining -= max(float(0), dt); "+key+"_due = "+key+"_remaining <= 0; }\n";
            }
            for(const auto& item:deferred)
            {
                const auto key=deferredKey(item.first,item.second);
                result+="        if ("+key+"_due && "+key+"_active && "+key+"_remaining <= 0)\n        {\n";
                result+="            "+key+"_active = "+key+"_loop;\n";
                result+="            "+key+"_remaining = "+key+"_period;\n";
                result+="            "+key+"_resume(dt);\n";
                if(behaviour)result+="            if (entity is null || !entity.alive) return;\n";
                result+="        }\n";
            }
            result+="    }\n";
            for(const auto& item:deferred)
            {
                const auto& g=document.graphs[item.first];
                result+="    void "+deferredKey(item.first,item.second)+"_resume(float dt)\n    {\n";
                Emitter e{document,g,result,error,std::vector<bool>(g.nodes.size(),false),std::vector<bool>(g.nodes.size(),false),item.first,location,spans};
                e.resuming=true;
                if(!e.flow(item.second,"completed",2,0))return false;
                result+="    }\n";
                if(result.size()>1024*1024){error="Generated source exceeds the size limit.";return false;}
            }
        }
        result+="}\n";
        }
        for(const auto& className:classes)if(className!=owner)
        {
            const auto type=className.substr(10);
            bool used=false,entityUsed=false;for(const auto& g:document.graphs)for(const auto& n:g.nodes)
            {
                if(n.kind=="actor:is-class"&&n.ref==type)used=true;
                if(n.kind=="actor:class-entity"&&n.ref==type)entityUsed=true;
            }
            if(entityUsed)result+="Entity@ bp_class_entity_"+type+"(BP_Behaviour_"+type+"@ target)\n{\n    if (target is null || !Space::validEntity(target.entity)) return null;\n    return target.entity;\n}\n";
            if(!used)continue;
            result+="bool bp_is_class_"+type+"(Entity@ actor)\n{\n";
            result+="    return Space::validEntity(actor) && cast<BP_Behaviour_"+type+">(actor.behaviour) !is null;\n}\n";
        }

        // These helpers use stock Redux script APIs, so the exported game needs no editor
        // runtime. Only modules with synthesis nodes receive them. Limit work per call;
        // callers advance their phase/range on successive updates.
        bool usesRotation=false,usesAddCopy=false,usesSetCopy=false,usesRegionSamples=false,usesAnimationBlend=false,usesThreeAnimationBlend=false,usesBlendSpace=false,usesAnimationState=false,usesNamedAnimationState=false,usesMorphCurve=false,usesMorphPhase=false,usesViewCone=false;
        bool usesQuatRotation=false,usesQuatAddCopy=false,usesQuatSetCopy=false;
        for(const auto& graph:document.graphs)for(const auto& node:graph.nodes)
        {
            usesRotation|=node.kind=="effect:rotation";
            usesAnimationBlend|=node.kind=="animation:blend-two";
            usesThreeAnimationBlend|=node.kind=="animation:blend-three";
            usesBlendSpace|=node.kind=="animation:blend-space"||node.kind=="animation:blend-valid";
            usesAnimationState|=node.kind=="animation:state-two";
            usesNamedAnimationState|=node.kind=="animation:state-named";
            usesMorphCurve|=node.kind=="animation:morph-curve";
            usesMorphPhase|=node.kind=="animation:morph-phase";
            usesRegionSamples|=node.kind.starts_with("terrain:");
            usesViewCone|=node.kind=="ai:in-view-cone";
            usesAddCopy|=node.kind=="space:add-copy";
            usesSetCopy|=node.kind=="space:set-copy";
            usesQuatRotation|=node.kind=="effect:rotation-quat";
            usesQuatAddCopy|=node.kind=="space:add-copy-quat";
            usesQuatSetCopy|=node.kind=="space:set-copy-quat";
        }
        if(usesAnimationBlend)result+=R"BP_ANIMATION(
bool bp_animation_blend_two(Entity@ actor, string clipA, string clipB, float weight, float change)
{
    if (actor is null || !actor.alive || clipA == clipB || clipA == "" || clipB == "") return false;
    array<string> names = {clipA, clipB};
    array<float> points = {0.0f, 1.0f};
    if (!actor.animateBlend(names, points, change == change ? clamp(change,0.0f,10.0f) : 0.0f)) return false;
    actor.blendBy = weight == weight ? clamp(weight,0.0f,1.0f) : 0.0f;
    return true;
}
)BP_ANIMATION";
        if(usesThreeAnimationBlend)result+=R"BP_BLEND_THREE(
bool bp_animation_blend_three(Entity@ actor, string clipA, string middle, string clipB, float weight, float change)
{
    if (actor is null || !actor.alive || clipA == "" || middle == "" || clipB == "" ||
        clipA == middle || clipA == clipB || middle == clipB) return false;
    array<string> names = {clipA, middle, clipB};
    array<float> points = {0.0f, 0.5f, 1.0f};
    if (!actor.animateBlend(names, points, change == change ? clamp(change,0.0f,10.0f) : 0.0f)) return false;
    actor.blendBy = weight == weight ? clamp(weight,0.0f,1.0f) : 0.0f;
    return true;
}
)BP_BLEND_THREE";
        if(usesBlendSpace)result+=R"BP_BLEND_SPACE(
bool bp_animation_blend_valid(array<string>@ names, array<float>@ points)
{
    if (names is null || points is null) return false;
    uint count = names.length();
    if (count < 2 || count > 8 || points.length() != count) return false;
    for (uint i = 0; i < count; ++i)
    {
        if (names[i] == "" || points[i] != points[i] || points[i] < 0.0f || points[i] > 1.0f) return false;
        if (i > 0 && points[i] <= points[i-1]) return false;
        for (uint j = 0; j < i; ++j) if (names[i] == names[j]) return false;
    }
    return true;
}
bool bp_animation_blend_space(Entity@ actor, array<string>@ names, array<float>@ points, float weight, float change)
{
    if (actor is null || !actor.alive || !bp_animation_blend_valid(names, points)) return false;
    if (!actor.animateBlend(names, points, change == change ? clamp(change,0.0f,10.0f) : 0.0f)) return false;
    actor.blendBy = weight == weight ? clamp(weight,points[0],points[points.length()-1]) : points[0];
    return true;
}
)BP_BLEND_SPACE";
        if(usesAnimationState)result+=R"BP_ANIM_STATE(
int bp_animation_state_two(Entity@ actor, string clipA, string clipB, bool stateB, int applied, bool loop, float change)
{
    if (actor is null || !actor.alive || clipA == "" || clipB == "" || clipA == clipB) return applied;
    int desired = stateB ? 1 : 0;
    if (desired == applied) return applied;
    if (!actor.animate(stateB ? clipB : clipA, loop, change == change ? clamp(change,0.0f,10.0f) : 0.0f)) return applied;
    return desired;
}
)BP_ANIM_STATE";
        if(usesNamedAnimationState)result+=R"BP_NAMED_STATE(
string bp_animation_state_named(Entity@ actor, string desired, string applied, bool loop, float change)
{
    if (desired == "" || desired == applied || actor is null || !actor.alive) return applied;
    if (!actor.animate(desired, loop, change == change ? clamp(change,0.0f,10.0f) : 0.0f)) return applied;
    return desired;
}
)BP_NAMED_STATE";
        if(usesMorphPhase)result+=R"BP_MORPH_PHASE(
float bp_morph_phase(float phase, float dt, float duration, bool playing, bool loop)
{
    if (!playing || dt != dt || dt <= 0.0f || dt > 3600.0f ||
        duration != duration || duration < 0.001f || duration > 3600.0f ||
        phase != phase || phase < 0.0f || phase > 1.0f) return phase;
    float next=phase+dt/duration;
    return loop ? next-floor(next) : min(next,1.0f);
}
)BP_MORPH_PHASE";
        if(usesMorphCurve)result+=R"BP_MORPH(
float bp_morph_curve_sample(array<Vec2>@ keys, float phase)
{
    if (keys is null || phase != phase || phase < -3.402823e38f || phase > 3.402823e38f) return -1.0f;
    uint count = keys.length();
    if (count < 2 || count > 64 || keys[0].x != 0.0f || keys[count-1].x != 1.0f) return -1.0f;
    for (uint i=0; i<count; ++i)
    {
        Vec2 k = keys[i];
        if (k.x != k.x || k.y != k.y || k.x < 0.0f || k.x > 1.0f || k.y < 0.0f || k.y > 1.0f) return -1.0f;
        if (i > 0 && k.x <= keys[i-1].x) return -1.0f;
    }
    phase=clamp(phase,0.0f,1.0f);
    for (uint i=1; i<count; ++i)
    {
        Vec2 a=keys[i-1], b=keys[i];
        if (phase <= b.x) return a.y+(b.y-a.y)*((phase-a.x)/(b.x-a.x));
    }
    return keys[count-1].y;
}
bool bp_animation_morph_curve(Entity@ actor, string name, array<Vec2>@ keys, float phase, bool enabled)
{
    if (actor is null || !actor.alive || name == "") return false;
    if (!enabled) { actor.unmorph(name); return true; }
    float weight=bp_morph_curve_sample(keys,phase);
    return weight >= 0.0f && actor.morph(name,weight);
}
)BP_MORPH";
        if(usesRegionSamples)result+=R"BP_REGION(
void bp_terrain_write_height(array<float>@ target, uint index, float value)
{
    if (target !is null && index < target.length())
        target[index] = value == value ? clamp(value, -100000.0f, 100000.0f) : 0.0f;
}
void bp_terrain_write_color(array<Color>@ target, uint index, Color value)
{
    if (target !is null && index < target.length())
        target[index] = Color(value.r == value.r ? clamp(value.r,0.0f,1.0f) : 0.0f,
            value.g == value.g ? clamp(value.g,0.0f,1.0f) : 0.0f,
            value.b == value.b ? clamp(value.b,0.0f,1.0f) : 0.0f,
            value.a == value.a ? clamp(value.a,0.0f,1.0f) : 1.0f);
}
float bp_terrain_read_height(array<float>@ target, uint index)
{
    if (target is null || index >= target.length()) return 0;
    return target[index];
}
Color bp_terrain_read_color(array<Color>@ target, uint index)
{
    if (target is null || index >= target.length()) return Color(1,1,1,1);
    return target[index];
}
)BP_REGION";
        if(usesRotation)result+=R"BP_ROTATION(
void bp_effect_rotation(Effect@ effect, uint index, Vec3 angles)
{
    // Three aligned float4 rows must fit within the 32 native values.
    if (effect !is null && index <= 20 && index % 4 == 0)
        effect.set(index, Quat(angles));
}
)BP_ROTATION";
        if(usesViewCone)result+=R"BP_CONE(
bool bp_in_view_cone(Vec3 from, Vec3 forward, Vec3 target, float range, float halfAngle)
{
    const Vec3 to = target - from;
    const float distance = to.length();
    if (distance > range) return false;
    if (distance <= 0.0001f) return true;
    return to.normalized().dot(forward.normalized()) >= cos(halfAngle * 0.01745329f);
}
)BP_CONE";
        if(usesAddCopy)result+=R"BP_COPIES(
int bp_add_copy(Entity@ actor, Vec3 place, Vec3 angles, Vec3 size, Color tint)
{
    if (actor is null || !actor.alive) return -1;
    return actor.addCopy(place, Quat(angles), size, tint);
}
)BP_COPIES";
        if(usesSetCopy)result+=R"BP_COPIES(
void bp_set_copy(Entity@ actor, uint index, Vec3 place, Vec3 angles, Vec3 size, Color tint)
{
    if (actor !is null && actor.alive) actor.setCopy(index, place, Quat(angles), size, tint);
}
)BP_COPIES";
        if(usesQuatRotation)result+=R"BP_QUAT(
void bp_effect_rotation_quat(Effect@ effect, uint index, Quat rotation)
{
    if (effect !is null && index <= 20 && index % 4 == 0)
        effect.set(index, rotation.normalized());
}
)BP_QUAT";
        if(usesQuatAddCopy)result+=R"BP_QUAT(
int bp_add_copy_quat(Entity@ actor, Vec3 place, Quat rotation, Vec3 size, Color tint)
{
    if (actor is null || !actor.alive) return -1;
    return actor.addCopy(place, rotation.normalized(), size, tint);
}
)BP_QUAT";
        if(usesQuatSetCopy)result+=R"BP_QUAT(
void bp_set_copy_quat(Entity@ actor, uint index, Vec3 place, Quat rotation, Vec3 size, Color tint)
{
    if (actor !is null && actor.alive) actor.setCopy(index, place, rotation.normalized(), size, tint);
}
)BP_QUAT";
        bool usesCubic=false;
        for(const auto& graph:document.graphs)for(const auto& node:graph.nodes)
            if(node.kind=="curve:cubic")usesCubic=true;
        if(usesCubic)result+="\nCurve@ bp_curve_cubic(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3)\n{\n    Curve@ c = Curve();\n    c.add(p0); c.add(p1); c.add(p2); c.add(p3);\n    return c;\n}\n";
        bool usesPlayer=false;
        for(const auto& graph:document.graphs)for(const auto& node:graph.nodes)
            if(node.kind.rfind("player:",0)==0)usesPlayer=true;
        if(usesPlayer)result+=R"BP_PLAYER(
// First-person math helpers, adapted from Redux's Blocks demonstration.
// All gameplay state belongs to the graph; these functions have no side effects.
float bp_player_yaw(float yaw, Vec2 mouse, Vec2 pad, float dt, float mouseSensitivity, float padSpeed)
{
    float next = yaw + mouse.x * mouseSensitivity + pad.x * padSpeed * dt;
    return next - floor(next / 360.0f) * 360.0f;
}
float bp_player_pitch(float pitch, Vec2 mouse, Vec2 pad, float dt, float mouseSensitivity, float padSpeed)
{
    return clamp(pitch - mouse.y * mouseSensitivity + pad.y * padSpeed * dt, -85, 85);
}
Vec3 bp_player_motion(Vec3 motion, Vec2 move, float yaw, float dt, bool grounded, bool jump,
    float speed, float jumpSpeed, float groundGrip, float airGrip)
{
    float a = yaw * 0.0174532925f;
    float magnitude = sqrt(move.x * move.x + move.y * move.y);
    if (magnitude > 1) move = move / magnitude;
    Vec3 ahead(sin(a), 0, -cos(a)), side(cos(a), 0, sin(a));
    Vec3 wanted = (ahead * -move.y + side * move.x) * max(0.0f, speed);
    float grip = clamp((grounded ? groundGrip : airGrip) * dt, 0, 1);
    motion.x += (wanted.x - motion.x) * grip;
    motion.z += (wanted.z - motion.z) * grip;
    if (grounded && jump) motion.y = max(0.0f, jumpSpeed);
    return motion;
}
Vec3 bp_player_launch_motion(Vec3 motion, Vec3 velocity) { return motion + velocity; }
Vec3 bp_player_eye(Vec3 feet, float height) { return feet + Vec3(0, height, 0); }
Vec3 bp_player_target(Vec3 eye, float yaw, float pitch)
{
    float a = yaw * 0.0174532925f, p = pitch * 0.0174532925f;
    return eye + Vec3(sin(a) * cos(p), sin(p), -cos(a) * cos(p));
}
Vec3 bp_player_chase_camera(Vec3 pivot, float yaw, float pitch, float distance)
{
    float a = yaw * 0.0174532925f, p = pitch * 0.0174532925f;
    return pivot - Vec3(sin(a) * cos(p), sin(p), -cos(a) * cos(p)) * max(0.25f, distance);
}
Vec3 bp_player_flight_position(Vec3 place, Vec2 move, float yaw, float pitch, float speed, float dt)
{
    float a = yaw * 0.0174532925f, p = pitch * 0.0174532925f;
    float magnitude = sqrt(move.x * move.x + move.y * move.y);
    if (magnitude > 1) move = move / magnitude;
    Vec3 ahead(sin(a) * cos(p), sin(p), -cos(a) * cos(p)), side(cos(a), 0, sin(a));
    Vec3 next = place + (ahead * -move.y + side * move.x) * max(0.0f, speed) * clamp(dt, 0, 0.1f);
    next.y = max(0.5f, next.y);
    return next;
}
Vec3 bp_player_ball_impulse(Vec2 move, float strength, float dt)
{
    float magnitude = sqrt(move.x * move.x + move.y * move.y);
    if (magnitude > 1) move = move / magnitude;
    return Vec3(move.x, 0, move.y) * max(0.0f, strength) * clamp(dt, 0, 0.1f);
}
Vec3 bp_player_angles(float yaw, float modelYawOffset) { return Vec3(0, modelYawOffset - yaw, 0); }
)BP_PLAYER";
        bool usesAudio=false;
        for(const auto& graph:document.graphs)for(const auto& node:graph.nodes)
            if(node.kind.rfind("audio:",0)==0)usesAudio=true;
        if(usesAudio)result+=R"BP_AUDIO(

float bp_audio_phase(float phase)
{
    if (!(phase >= -1000000 && phase <= 1000000)) return 0;
    return phase - floor(phase);
}
float bp_audio_limit(float value, float low, float high)
{
    return !(value >= low) ? low : (value > high ? high : value);
}
float bp_audio_wave(float phase, uint shape)
{
    float p = bp_audio_phase(phase);
    if (shape == 1) return p < 0.5f ? 1.0f : -1.0f;
    if (shape == 2) return 2.0f * p - 1.0f;
    if (shape == 3) return 1.0f - 4.0f * abs(p - 0.5f);
    return sin(p * 6.283185307f);
}
uint bp_audio_count(uint total, uint start, uint requested)
{
    if (start >= total) return 0;
    uint count = total - start;
    if (requested < count) count = requested;
    return count > 4096 ? uint(4096) : count;
}
uint bp_audio_render(Samples@ s, uint start, uint frames, float phase, uint shape,
    float frequency, float endFrequency, float gain, float attack, float release, float &out nextPhase)
{
    nextPhase = bp_audio_phase(phase);
    if (s is null) return 0;
    uint count = bp_audio_count(s.frames, start, frames);
    if (count == 0) return 0;
    float rate = float(s.rate);
    frequency = bp_audio_limit(frequency, 0, rate * 0.5f);
    endFrequency = bp_audio_limit(endFrequency, 0, rate * 0.5f);
    gain = bp_audio_limit(gain, 0, 1);
    attack = bp_audio_limit(attack, 0, s.seconds);
    release = bp_audio_limit(release, 0, s.seconds);
    float p = nextPhase;
    float last = s.frames > 1 ? float(s.frames - 1) : 1.0f;
    for (uint i = 0; i < count; ++i)
    {
        float at = float(start + i);
        float envelope = 1;
        if (attack > 0) envelope = min(envelope, at / (attack * rate));
        if (release > 0) envelope = min(envelope, (last - at) / (release * rate));
        s.set(start + i, bp_audio_wave(p, shape) * gain * envelope);
        p = bp_audio_phase(p + (frequency + (endFrequency - frequency) * at / last) / rate);
    }
    nextPhase = p;
    return count;
}
uint bp_audio_stream(AudioStream@ s, array<float>@ scratch, uint frames,
    float phase, uint shape, float frequency, float gain, float &out nextPhase)
{
    nextPhase = bp_audio_phase(phase);
    if (s is null || scratch is null) return 0;
    uint count = bp_audio_count(s.room, 0, frames);
    if (count == 0) return 0;
    uint channels = s.channels;
    float step = bp_audio_limit(frequency, 0, float(s.rate) * 0.5f) / float(s.rate);
    gain = bp_audio_limit(gain, 0, 1);
    scratch.resize(count * channels);
    float p = nextPhase;
    for (uint i = 0; i < count; ++i)
    {
        float v = bp_audio_wave(p, shape) * gain;
        scratch[i * channels] = v;
        if (channels == 2) scratch[i * channels + 1] = v;
        p = bp_audio_phase(p + step);
    }
    uint accepted = s.write(scratch);
    nextPhase = accepted == count ? p : bp_audio_phase(nextPhase + step * float(accepted));
    return accepted;
}
// Renders one channel independently. Start is absolute within Samples, so block boundaries
// do not reset the sweep or ADSR. No extra runtime allocation.
uint bp_audio_render_channel(Samples@ s, uint start, uint frames, uint channel, uint shape,
    float frequency, float endFrequency, float gain, float attack, float decay, float sustain, float release)
{
    if (s is null || channel >= s.channels) return 0;
    uint count = bp_audio_count(s.frames, start, frames);
    if (count == 0) return 0;
    float rate = float(s.rate);
    frequency = bp_audio_limit(frequency, 0, rate * 0.5f);
    endFrequency = bp_audio_limit(endFrequency, 0, rate * 0.5f);
    gain = bp_audio_limit(gain, 0, 1);
    attack = bp_audio_limit(attack, 0, 0.33f);
    decay = bp_audio_limit(decay, 0, 0.33f);
    sustain = bp_audio_limit(sustain, 0, 1);
    release = bp_audio_limit(release, 0, 0.33f);
    float last = s.frames > 1 ? float(s.frames - 1) : 1.0f;
    for (uint i = 0; i < count; ++i)
    {
        uint frame = start + i;
        float at = float(frame), progress = at / last;
        float envelope = sustain;
        if (attack > 0 && progress < attack) envelope = progress / attack;
        else if (decay > 0 && progress < attack + decay) envelope = 1 - (1 - sustain) * (progress - attack) / decay;
        else if (release > 0 && progress > 1 - release) envelope = sustain * (1 - progress) / release;
        float ramp = min(1.0f, min(at, last - at) / (rate * 0.003f));
        float phase = (frequency * at + (endFrequency - frequency) * at * (at - 1) / (2 * last)) / rate;
        float sample = bp_audio_wave(phase, shape) * gain * envelope * ramp;
        if (s.channels == 1) s.set(frame, sample);
        else if (channel == 0) s.set(frame, sample, s.get(frame, 1));
        else s.set(frame, s.get(frame, 0), sample);
    }
    return count;
}
uint bp_audio_stream_stereo(AudioStream@ s, array<float>@ scratch, uint frames, float phase, float rightPhase,
    uint shape, uint rightShape, float frequency, float rightFrequency, float gain, float rightGain,
    float &out nextPhase, float &out nextRightPhase)
{
    nextPhase = bp_audio_phase(phase); nextRightPhase = bp_audio_phase(rightPhase);
    if (s is null || scratch is null) return 0;
    uint count = bp_audio_count(s.room, 0, frames);
    if (count == 0) return 0;
    uint channels = s.channels;
    float rate = float(s.rate);
    float step = bp_audio_limit(frequency, 0, rate * 0.5f) / rate;
    float rightStep = bp_audio_limit(rightFrequency, 0, rate * 0.5f) / rate;
    gain = bp_audio_limit(gain, 0, 1); rightGain = bp_audio_limit(rightGain, 0, 1);
    scratch.resize(count * channels);
    float p = nextPhase, q = nextRightPhase;
    for (uint i = 0; i < count; ++i)
    {
        scratch[i * channels] = bp_audio_wave(p, shape) * gain;
        if (channels == 2) scratch[i * channels + 1] = bp_audio_wave(q, rightShape) * rightGain;
        p = bp_audio_phase(p + step); q = bp_audio_phase(q + rightStep);
    }
    uint accepted = s.write(scratch);
    nextPhase = accepted == count ? p : bp_audio_phase(nextPhase + step * float(accepted));
    nextRightPhase = accepted == count ? q : bp_audio_phase(nextRightPhase + rightStep * float(accepted));
    return accepted;
}
void bp_audio_write(Samples@ s, uint frame, float left, float right)
{
    if (s.channels == 1) s.set(frame, left);
    else s.set(frame, left, right);
}
uint bp_audio_gain(Samples@ s, uint start, uint frames, float gain)
{
    if (s is null) return 0;
    uint count = bp_audio_count(s.frames, start, frames);
    gain = bp_audio_limit(gain, -16, 16);
    for (uint i = 0; i < count; ++i)
    {
        uint at = start + i;
        bp_audio_write(s, at, s.get(at, 0) * gain, s.get(at, 1) * gain);
    }
    return count;
}
uint bp_audio_reverse(Samples@ s, uint start, uint frames)
{
    if (s is null || start >= s.frames || frames > 4096 || frames > s.frames - start) return 0;
    for (uint i = 0; i < frames / 2; ++i)
    {
        uint a = start + i, b = start + frames - i - 1;
        float left = s.get(a, 0), right = s.get(a, 1);
        bp_audio_write(s, a, s.get(b, 0), s.get(b, 1));
        bp_audio_write(s, b, left, right);
    }
    return frames;
}
uint bp_audio_normalize(Samples@ s, uint start, uint frames, float peak)
{
    if (s is null || start >= s.frames || frames > 4096 || frames > s.frames - start) return 0;
    float found = 0;
    for (uint i = 0; i < frames; ++i)
    {
        found = max(found, abs(s.get(start + i, 0)));
        if (s.channels == 2) found = max(found, abs(s.get(start + i, 1)));
    }
    if (found > 0)
    {
        float gain = bp_audio_limit(peak, 0, 1) / found;
        for (uint i = 0; i < frames; ++i)
        {
            uint at = start + i;
            bp_audio_write(s, at, s.get(at, 0) * gain, s.get(at, 1) * gain);
        }
    }
    return frames;
}
)BP_AUDIO";
        if(map)
        {
            BlueprintSourceMap lines;lines.reserve(spans.size());size_t cursor=0,line=1;
            for(const auto& span:spans)
            {
                while(cursor<span.begin){if(result[cursor]=='\n')++line;++cursor;}
                const size_t first=line;
                while(cursor<span.end){if(result[cursor]=='\n')++line;++cursor;}
                lines.push_back({first,line-1,span.location});
            }
            map->swap(lines);
        }
        source.swap(result);error.clear();return true;
    }
    bool compileBlueprint(const BlueprintDocument& document,std::string& source,std::string& error,BlueprintLocation* location,BlueprintSourceMap* map)
    {
        const auto owners=document.screens();
        if(owners.size()!=1){error="Choose a screen or compile the complete project.";if(location)*location={};return false;}
        return compileBlueprintOwner(document,owners.front(),source,error,location,map);
    }
    bool compileBlueprintTerrainPreview(const BlueprintDocument& document,size_t graphIndex,size_t nodeIndex,std::string& source,std::string& error)
    {
        if(graphIndex>=document.graphs.size()||nodeIndex>=document.graphs[graphIndex].nodes.size())
        {error="Select a terrain generator.";return false;}
        const auto& graph=document.graphs[graphIndex];
        const auto& node=graph.nodes[nodeIndex];
        const bool region=node.kind=="space:sourced-region";
        if((!region&&node.kind!="space:sourced-land")||graph.kind!="event"||graph.name!="onEnter"||
            !graph.widgetAsset.empty()||graph.owner.starts_with("behaviour:")||!studioScriptEntryChain(graph)[nodeIndex])
        {error="Preview requires a direct screen On Enter terrain callback.";return false;}
        size_t generators=0;
        for(const auto& g:document.graphs)if(g.owner==graph.owner)
            for(const auto& n:g.nodes)if(studioSeededTerrain(n.kind)||n.kind=="space:sourced-land"||n.kind=="space:sourced-region")++generators;
        if(generators!=1){error="Preview requires a unique terrain generator.";return false;}
        if(std::any_of(graph.links.begin(),graph.links.end(),[&](const Link& l){return l.to==nodeIndex&&l.input!="in";}))
        {error="Preview requires literal terrain inputs; use Play for wired inputs.";return false;}
        float spacing=0,reach=0;
        if(!studioScriptNumber(terrainInput(node,"spacing","2"),spacing)||spacing<0.25f||spacing>100.f||
            !studioScriptNumber(terrainInput(node,"reach","2"),reach)||reach<1.f||reach>12.f||std::floor(reach)!=reach)
        {error="Terrain preview spacing or reach is outside the supported range.";return false;}
        // Reuse the production callback validator and compiler, but start from
        // a fresh screen: no project fields, lifecycle actions, assets or behaviours.
        BlueprintDocument preview;preview.create();
        const auto copyFunction=[&](const std::string& name,const std::string& type)
        {
            if(!(region?terrainRegionFunction(document,graph,name,error):terrainFunction(document,graph,name,type,error)))return false;
            auto function=*document.function(graph.owner,name);
            function.owner="Screen";function.fields.clear();function.globals.clear();function.moduleOwner.clear();function.parentBehaviour.clear();
            preview.graphs.push_back(std::move(function));return true;
        };
        if(region)
        {
            if(!copyFunction(terrainInput(node,"regionFunction","FillRegion"),"void"))return false;
        }
        else
        {
            if(!copyFunction(terrainInput(node,"heightFunction","Height"),"float"))return false;
            const auto color=terrainInput(node,"colorFunction","");
            if(!color.empty()&&!copyFunction(color,"Color"))return false;
        }
        if(!preview.addNode(0,node.kind,0,0,error)||!preview.connect(0,0,"then",1,"in",error))return false;
        for(const auto& value:node.values)
            if(!preview.setInputValue(0,1,value.pin,value.value,error))return false;
        if(!preview.setInputValue(0,1,"reach",std::to_string(static_cast<unsigned>(std::min(reach,3.f))),error))return false;
        return compileBlueprint(preview,source,error);
    }
    std::string blueprintPausedPinLocal(const BlueprintDocument& doc,size_t graphIndex,size_t nodeIndex,const std::string& pin)
    {
        if(graphIndex>=doc.graphs.size()||nodeIndex>=doc.graphs[graphIndex].nodes.size()||pin=="then"||pin=="in")return {};
        // Inline macros reuse local node indices in the caller. Until the
        // compiler emits lexical-scope identities, suppress graph values there.
        for(const auto& graph:doc.graphs)if(graph.inlineMacro)return {};
        const auto& graph=doc.graphs[graphIndex];const auto& n=graph.nodes[nodeIndex];
        const auto suffix=std::to_string(nodeIndex);
        const auto* spec=blueprintSpec(n.kind);
        if(!spec)return {};
        if(n.kind=="entry"&&graph.kind=="function")
        {
            for(const auto& p:graph.parameters)if(pin=="arg_"+p.name)return "bp_arg_"+p.name;
            return {};
        }
        if(n.kind=="data:capture-object"&&pin=="result")return "bp_object_local_"+suffix;
        if(n.kind.rfind("capture:",0)==0&&pin=="result")return "bp_local_"+n.ref+"_"+suffix;
        if((n.kind=="repeat"||n.kind=="flow:for-int"||n.kind=="flow:for-uint")&&pin=="index")return "bp_index_"+suffix;
        if(n.kind.rfind("flow:foreach:",0)==0&&(pin=="index"||pin=="element"))return "bp_"+pin+"_"+suffix;
        if(n.kind=="actor:cast-class"&&(pin=="typed"||pin=="result"))return std::string(pin=="typed"?"bp_typed_":"bp_value_")+suffix;
        if(n.kind=="camera:sequence"&&(pin=="active"||pin=="finished"||pin=="elapsed"||pin=="found"))return "bp_seq_"+pin+"_"+suffix;
        if(n.kind=="time:timeline"||n.kind=="camera:orbit-timed")
        {
            if(pin=="found"&&n.kind=="camera:orbit-timed")return "bp_orbit_found_"+suffix;
            if(pin=="progress"||pin=="elapsed"||pin=="finished")return "bp_timeline_"+pin+"_"+suffix;
        }
        if(pin=="result"&&(n.kind=="data:method-call"||n.kind=="call:function"||n.kind=="call:library"||n.kind=="call:parent"||n.kind=="spawn:box"||n.kind=="spawn:plane"||n.kind=="actor:spawn-asset"||n.kind=="level:attach"||n.kind=="attach:behaviour"||
            (!spec->pure&&!spec->call.empty()&&!spec->result.empty()&&spec->result!="void")))return "bp_value_"+suffix;
        if(spec->hasOut&&pin!="result"&&pin!="then")for(const auto& p:spec->outputs)if(p.name==pin)return "bp_out_"+suffix+"_"+pin;
        return {};
    }

    BlueprintLocation blueprintSourceLocation(const BlueprintSourceMap& map,size_t line)
    {
        const auto found=std::lower_bound(map.begin(),map.end(),line,[](const BlueprintSourceSpan& span,size_t target){return span.lastLine<target;});
        return found!=map.end()&&line>=found->firstLine?found->location:BlueprintLocation{};
    }
    size_t blueprintErrorLine(const std::string& error,const std::string& section)
    {
        const auto at=error.find(section+":");
        if(at==std::string::npos)return 0;
        size_t i=at+section.size()+1,line=0,start=i;
        while(i<error.size()&&error[i]>='0'&&error[i]<='9')
        {
            if(line>1000000)return 0;
            line=line*10+static_cast<size_t>(error[i++]-'0');
        }
        return i>start&&i<error.size()&&error[i]==':'?line:0;
    }
    static bool manifestFor(const std::string& name,std::string& manifest,std::string& error)
    {
        JsonValue info;
        auto* title=info.put("title");if(!title){error="Cannot allocate screen manifest.";return false;}
        title->setText(name);
        auto* category=info.put("category");if(!category){error="Cannot allocate screen manifest.";return false;}
        category->setText("Blueprints");
        auto* description=info.put("description");if(!description){error="Cannot allocate screen manifest.";return false;}
        description->setText("Generated by native Blueprint Studio");
        auto json=info.write(false);manifest.swap(json);error.clear();return true;
    }
    static bool manifestForOwner(const BlueprintDocument& document,const std::string& owner,const std::string& fallback,std::string& manifest,std::string& error)
    {
        if(const auto* original=document.screenManifest(owner)){manifest=*original;error.clear();return true;}
        return manifestFor(fallback,manifest,error);
    }
    bool compileBlueprintScreen(const BlueprintDocument& document,std::string& source,std::string& manifest,std::string& error,BlueprintLocation* location,BlueprintSourceMap* map)
    {
        std::string code,json;BlueprintSourceMap lines;
        if(!compileBlueprint(document,code,error,location,map?&lines:nullptr)||!manifestForOwner(document,document.screens().front(),document.name,json,error))return false;
        source.swap(code);manifest.swap(json);if(map)map->swap(lines);return true;
    }
    bool compileBlueprintProject(const BlueprintDocument& document,std::vector<BlueprintScreenOutput>& output,std::string& error,BlueprintLocation* location,BlueprintBakeExport* offline)
    {
        std::vector<BlueprintScreenOutput> result;
        const auto owners=document.screens();
        // Validate structure before inspecting graph endpoints or compiling individual screens.
        std::string checked;if(location)*location={};
        if(!document.serialize(checked,error))return false;
        for(size_t g=0;g<document.graphs.size();++g)
        {
            const auto& graph=document.graphs[g];
            for(size_t n=0;n<graph.nodes.size();++n)
            {
                const auto& node=graph.nodes[n];
                if(node.kind!="api:Screens:Screens::push:string"&&node.kind!="api:Screens:Screens::replace:string")continue;
                const auto wire=std::find_if(graph.links.begin(),graph.links.end(),[&](const BlueprintDocument::Link& l){return l.to==n&&l.input=="id";});
                const std::string* target=nullptr;
                if(wire!=graph.links.end())
                {
                    const auto& from=graph.nodes[wire->from];
                    if(from.kind=="literal:string")target=&from.ref;
                }
                else for(const auto& v:node.values)if(v.pin=="id")target=&v.value;
                if(target&&std::find(owners.begin(),owners.end(),*target)==owners.end())
                {
                    if(location)*location={g,n};
                    error=graph.owner+"/"+graph.name+": Unknown project screen "+*target;return false;
                }
            }
        }
        for(const auto& owner:owners)
        {
            BlueprintScreenOutput screen;screen.id=owner;
            if(!compileBlueprintOwner(document,owner,screen.source,error,location,&screen.map,offline)||
                !manifestForOwner(document,owner,owner=="Screen"?document.name:document.name+" - "+owner,screen.manifest,error))return false;
            result.push_back(std::move(screen));
        }
        if(result.empty()){error="No screens.";return false;}
        output.swap(result);return true;
    }
}
