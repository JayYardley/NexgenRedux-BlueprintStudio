#include "tools/blueprint/native_import.h"
#include "tools/blueprint/native_compile.h"
#include "base/json_value.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <utility>
#include <unordered_map>
#include <unordered_set>

namespace nx
{
    namespace
    {
        enum class Kind { End, Name, Number, String, Symbol };
        struct Token { Kind kind; std::string text; size_t line; };
        bool alpha(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';}
        bool digit(char c){return c>='0'&&c<='9';}
        bool lex(const std::string& source,std::vector<Token>& tokens,std::string& error)
        {
            size_t i=0,line=1;
            auto fail=[&](const char* why){error="Source line "+std::to_string(line)+": "+why;return false;};
            if(source.empty()||source.size()>512*1024||source.find('\0')!=std::string::npos)return fail("Empty, oversized or binary source.");
            if(source.rfind("\xef\xbb\xbf",0)==0)i=3;
            while(i<source.size())
            {
                if(tokens.size()>=8192)return fail("Import token limit exceeded.");
                const char c=source[i];const size_t start=i,atLine=line;
                if(c==' '||c=='\t'||c=='\r'||c=='\n'){++i;if(c=='\n')++line;continue;}
                if(source.compare(i,2,"//")==0){while(i<source.size()&&source[i]!='\n')++i;continue;}
                if(source.compare(i,2,"/*")==0)
                {
                    i+=2;
                    while(i<source.size()&&source.compare(i,2,"*/")!=0){if(source[i++]=='\n')++line;}
                    if(i>=source.size())return fail("Unclosed comment.");
                    i+=2;continue;
                }
                if(alpha(c))
                {
                    ++i;while(i<source.size()&&(alpha(source[i])||digit(source[i])))++i;
                    tokens.push_back({Kind::Name,source.substr(start,i-start),atLine});continue;
                }
                if(digit(c)||(c=='.'&&i+1<source.size()&&digit(source[i+1])))
                {
                    while(i<source.size()&&digit(source[i]))++i;
                    if(i<source.size()&&source[i]=='.'){++i;while(i<source.size()&&digit(source[i]))++i;}
                    if(i<source.size()&&(source[i]=='e'||source[i]=='E'))
                    {
                        ++i;if(i<source.size()&&(source[i]=='+'||source[i]=='-'))++i;
                        while(i<source.size()&&digit(source[i]))++i;
                    }
                    if(i<source.size()&&(source[i]=='f'||source[i]=='F'||source[i]=='u'||source[i]=='U'))++i;
                    tokens.push_back({Kind::Number,source.substr(start,i-start),atLine});continue;
                }
                if(c=='"')
                {
                    ++i;std::string value;
                    while(i<source.size()&&source[i]!='"')
                    {
                        char ch=source[i++];
                        if(ch=='\\')
                        {
                            if(i>=source.size())return fail("Unclosed string.");
                            ch=source[i++];
                            switch(ch){case 'n':ch='\n';break;case 'r':ch='\r';break;case 't':ch='\t';break;
                                case '\\':case '"':break;default:return fail("Unsupported string escape.");}
                        }
                        else if(static_cast<unsigned char>(ch)<32)return fail("Multiline/control-character string is unsupported.");
                        value+=ch;if(value.size()>4096)return fail("String is too long.");
                    }
                    if(i>=source.size())return fail("Unclosed string.");
                    ++i;tokens.push_back({Kind::String,std::move(value),atLine});continue;
                }
                const auto two=source.substr(i,2);
                if(two=="::"||two=="=="||two=="!="||two=="<="||two==">="||two=="&&"||two=="||"||two=="+="||two=="-="||two=="*="||two=="/="||two=="%="||two=="++"||two=="--")
                {tokens.push_back({Kind::Symbol,two,atLine});i+=2;continue;}
                if(std::string("{}[]();:?,.=@+-*/%<>!&").find(c)!=std::string::npos)
                {tokens.push_back({Kind::Symbol,std::string(1,c),atLine});++i;continue;}
                return fail("Unsupported character or directive; source was not converted.");
            }
            tokens.push_back({Kind::End,"",line});return true;
        }

        struct Value
        {
            std::string type, literal, pin;
            size_t node=static_cast<size_t>(-1);
        };
        struct Flow { size_t node=0; std::string pin="then"; };
        struct Parser
        {
            BlueprintDocument doc;
            const std::vector<Token>& tokens;
            std::string& error;
            size_t at=0,graph=0;
            unsigned nesting=0;
            std::unordered_map<std::string,std::string> fields;
            std::unordered_set<std::string> methods;
            std::string eventArg,eventType;
            std::unordered_map<std::string,Value> locals;
            std::unordered_set<std::string> freeFunctions{};
            bool inFreeFunction=false;
            std::unordered_map<std::string,std::string> globals{};
            std::string currentObject{};
            Flow* sampleFlow=nullptr;
            bool sampled=false;
            // Only lift a single, unconditional RNG call across plain values and constructors.
            // Multiple effectful arguments must retain AngelScript's argument evaluation order.
            template<class Parse> bool sampledExpression(Flow& flow,Parse parse)
            {
                const auto start=at;
                sampleFlow=&flow;sampled=false;
                const bool ok=parse();
                sampleFlow=nullptr;
                if(!ok||!sampled)return ok;
                bool conditional=false;
                for(size_t i=start;i<at;++i)
                {
                    const auto& token=tokens[i];
                    if(token.kind==Kind::Symbol)
                    {
                        if(token.text=="?"||token.text=="&&"||token.text=="||")conditional=true;
                        if(token.text=="["||token.text=="/"||token.text=="%"||token.text=="."||token.text=="::")
                            return fail("Cannot move a random draw across an indexed or potentially failing expression.");
                    }
                    if(token.kind==Kind::Name&&i+1<at&&tokens[i+1].text=="(")
                    {
                        if(token.text=="random"&&!conditional)continue;
                        if(token.text=="Vec2"||token.text=="Vec3"||token.text=="Color")continue;
                        return fail("Random draw requires an unconditional expression with no competing calls.");
                    }
                }
                return true;
            }
            const Token& peek()const{return tokens[at];}
            bool is(const char* s)const{return peek().kind!=Kind::String&&peek().kind!=Kind::End&&peek().text==s;}
            bool take(const char* s){if(!is(s))return false;++at;return true;}
            bool fail(const std::string& why)
            {if(error.empty())error="Source line "+std::to_string(peek().line)+": "+why;return false;}
            bool expect(const char* s){return take(s)||fail(std::string("Expected '")+s+"'.");}
            bool name(std::string& out)
            {
                if(peek().kind!=Kind::Name||peek().text.size()>64)return fail("Expected an identifier.");
                out=peek().text;++at;return true;
            }
            static bool supportedHandle(const std::string& type)
            {return type=="Entity@"||type=="Playlist@"||type=="WebSocket@"||type=="Widget@"||type=="Thread@"||type=="Channel@"||type=="Samples@"||type=="AudioStream@"||type=="Sound@"||type=="Curve@"||type=="Batch@"||type=="Packed@"||type=="Zip@"||type=="Font@"||type=="Texture@"||type=="Model@"||(type.ends_with("@")&&!blueprintObjectTypeName(type).empty());}
            static bool compatible(const std::string& from,const std::string& to)
            {
                return from==to||(!blueprintArrayElement(from).empty()&&to==from+"@")||(!from.ends_with("@")&&!blueprintObjectTypeName(from).empty()&&to==from+"@")||
                    (from=="null"&&supportedHandle(to));
            }
            static int conversionRank(const Value& value,const std::string& to)
            {
                if(compatible(value.type,to))return 0;
                if(!blueprintSpec("cast:"+value.type+":"+to))return -1;
                if(blueprintLosslessConversion(value.type,to))return 1;
                if(value.node!=static_cast<size_t>(-1)||(value.type!="int"&&value.type!="uint"&&value.type!="float"&&value.type!="double"))return -1;
                char* end=nullptr;double n=std::strtod(value.literal.c_str(),&end);
                if(value.literal.empty()||end!=value.literal.c_str()+value.literal.size()||!std::isfinite(n))return -1;
                if(value.type=="float")n=static_cast<float>(n);
                if(to=="float"&&std::abs(n)<=3.402823466e38&&static_cast<double>(static_cast<float>(n))==n)return 2;
                if(to=="uint"&&value.type=="int"&&n>=0&&n<=2147483647.0)return 2;
                return -1;
            }
            static std::string nullKind(const std::string& type)
            {
                if(type=="Entity@")return "null:entity";
                if(type=="Playlist@")return "null:playlist";
                if(type=="WebSocket@")return "null:websocket";
                if(type=="Widget@")return "null:widget";
                if(type=="Thread@")return "null:thread";
                if(type=="Channel@")return "null:channel";
                if(type=="Samples@")return "null:samples";
                if(type=="AudioStream@")return "null:audiostream";
                if(type=="Sound@")return "null:sound";
                if(type=="Curve@")return "null:curve";
                if(type=="Batch@")return "null:batch";
                if(type=="Packed@")return "null:packed";
                if(type=="Zip@")return "null:zip";
                if(type=="Font@")return "null:font";
                if(type=="Model@")return "null:model";
                if(type=="Texture@")return "null:texture";
                return "";
            }
            bool declaredType(std::string& type)
            {
                if(!name(type))return false;
                if(type=="array")
                {
                    std::string element;if(!expect("<")||!name(element))return false;
                    if(doc.dataType(element)||element==currentObject)element="BP_Data_"+element;
                    if(take("@"))element+="@";
                    if(!expect(">"))return false;
                    type="array<"+element+">";
                }
                else if(take("[")){if(!expect("]"))return false;type="array<"+type+">";}
                if(doc.dataType(type)||type==currentObject)type="BP_Data_"+type;
                if(take("@"))type+="@";
                return true;
            }
            bool parameter(BlueprintPin& pin)
            {
                pin.constRef=take("const");
                if(!declaredType(pin.type))return false;
                if(pin.constRef)
                {
                    if(!expect("&")||!expect("in"))return false;
                    const auto element=blueprintArrayElement(pin.type);
                    const auto& value=element.empty()?pin.type:element;
                    if(value!="string"&&value!="Vec2"&&value!="Vec3"&&value!="Color"&&value!="Quat"&&value!="int"&&value!="uint"&&
                        value!="int64"&&value!="uint64"&&value!="float"&&value!="double"&&value!="bool")
                        return fail("Unsupported read-only reference parameter type.");
                }
                else if(is("&"))return fail("Writable or non-const reference parameters are not supported.");
                return name(pin.name);
            }
            bool readOnlyParameter(const std::string& name)const
            {
                const auto& params=doc.graphs[graph].parameters;
                return std::any_of(params.begin(),params.end(),[&](const BlueprintPin& p){return p.constRef&&p.name==name;});
            }
            bool add(const std::string& kind,size_t& index,const std::string& ref="")
            {
                auto& g=doc.graphs[graph];index=g.nodes.size();
                if(index>=256||!blueprintSpec(kind))return fail("Unsupported node or import graph size limit.");
                const auto* spec=blueprintSpec(kind);
                const bool exec=std::any_of(spec->inputs.begin(),spec->inputs.end(),[](const BlueprintPin& p){return p.type=="exec";});
                g.nodes.push_back({"import"+std::to_string(index),kind,ref,exec?360.f:24.f,60.f+static_cast<float>(index)*126.f});
                return true;
            }
            bool bind(size_t node,const std::string& pin,const Value& v)
            {
                auto& g=doc.graphs[graph];BlueprintNodeSpec spec;
                if(!doc.nodeSpec(g,g.nodes[node],spec))return fail("Unknown imported node.");
                const auto found=std::find_if(spec.inputs.begin(),spec.inputs.end(),[&](const BlueprintPin& p){return p.name==pin;});
                if(found==spec.inputs.end())return fail("Unknown imported pin.");
                const int rank=conversionRank(v,found->type);
                if(rank<0)return fail("Unsafe implicit conversion: "+v.type+" to "+found->type+".");
                if(rank>0)
                {
                    size_t cast;if(!add("cast:"+v.type+":"+found->type,cast)||!bind(cast,"a",v))return false;
                    g.links.push_back({cast,node,"result",pin});return true;
                }
                if(v.type=="null")
                {
                    size_t n;const auto object=blueprintObjectTypeName(found->type);
                    if(!object.empty()){if(!add("data:null-object",n,object))return false;g.links.push_back({n,node,"result",pin});}
                    else {if(!add(nullKind(found->type),n))return false;g.links.push_back({n,node,"value",pin});}
                    return true;
                }
                if(v.node==static_cast<size_t>(-1))g.nodes[node].values.push_back({pin,v.literal});
                else g.links.push_back({v.node,node,v.pin,pin});
                return true;
            }
            void chain(Flow& flow,size_t node)
            {doc.graphs[graph].links.push_back({flow.node,node,flow.pin,"in"});flow={node,"then"};}
            static std::string variableNode(const std::string& type,bool global,bool setter)
            {
                const std::string ordinary=std::string(global?"global:":"var:")+(setter?"set:":"get:")+type;
                if(blueprintSpec(ordinary))return ordinary;
                return std::string(global?"typed:global:":"typed:field:")+(setter?"set":"get");
            }
            bool objectSelf(Value& v)
            {
                if(currentObject.empty())return fail("This object is only available inside its method.");
                size_t n;if(!add("data:object-self",n,currentObject))return false;
                v={"BP_Data_"+currentObject+"@","","result",n};return true;
            }
            bool field(const std::string& id,Value& v,bool instanceOnly=false)
            {
                if(!instanceOnly)
                {
                    if(id==eventArg&&!eventArg.empty())
                    {
                        size_t n;if(!add(eventType=="float"?"event:delta":eventType=="Entity@"?"event:other":"event:canvas",n))return false;
                        v={eventType,"","value",n};return true;
                    }
                    const auto local=locals.find(id);if(local!=locals.end()){v=local->second;return true;}
                    const auto& g=doc.graphs[graph];
                    for(const auto& p:g.parameters)if(p.name==id){v={p.type,"","arg_"+p.name,0};return true;}
                }
                if(!inFreeFunction&&doc.graphs[graph].owner.rfind("behaviour:",0)==0&&id=="entity")
                {
                    size_t n;if(!add("event:entity",n))return false;
                    v={"Entity@","","value",n};return true;
                }
                const auto found=fields.find(id);
                if(found==fields.end())
                {
                    const auto global=globals.find(id);
                    if(instanceOnly||global==globals.end())return fail("Unknown field or unsupported expression: "+id+".");
                    size_t n;if(!add(variableNode(global->second,true,false),n,id))return false;
                    v={global->second,"","value",n};return true;
                }
                if(!currentObject.empty())
                {Value self;if(!objectSelf(self))return false;return objectRead(self,id,v);}
                size_t n;if(!add(variableNode(found->second,false,false),n,id))return false;
                v={found->second,"","value",n};return true;
            }
            bool numeric(Value& v)
            {
                auto s=peek().text;++at;
                std::string type="int";
                if(s.ends_with("f")||s.ends_with("F")){type="float";s.pop_back();}
                else if(s.ends_with("u")||s.ends_with("U"))return fail("Unsigned literal suffix is not supported by Redux AngelScript; use uint(value).");
                else if(s.find_first_of(".eE")!=std::string::npos)type="double";
                if((type=="int"||type=="uint")&&(s.find_first_not_of("0123456789")!=std::string::npos||s.empty()||(s.size()>1&&s[0]=='0')))
                    return fail("Only ordinary decimal integer literals are supported.");
                // A floating suffix is meaningful in AngelScript; the compiler emits the same explicit type.
                v={type,s,"",static_cast<size_t>(-1)};return true;
            }
            bool qualified(std::string& id)
            {
                while(take("::"))
                {std::string part;if(!name(part))return false;id+="::"+part;}
                return true;
            }
            static std::string propertyName(const BlueprintNodeSpec& spec)
            {
                auto s=spec.call;const auto sep=s.rfind("::");const size_t pos=sep==std::string::npos?0:sep+2;
                if(s.size()<pos+4)return "";
                s.erase(pos,4);return s;
            }
            bool api(const std::string& id,const std::vector<Value>& args,const Value* target,bool pure,const std::string& property,Value& result,Flow* flow)
            {
                const BlueprintNodeSpec* selected=nullptr;int best=0;bool ambiguous=false;
                for(const auto& spec:blueprintCatalogue())
                {
                    if((spec.id.rfind("api:",0)!=0&&spec.id!="create:playlist"&&spec.id!="create:websocket"&&spec.id!="space:terrain-height"&&spec.id!="space:drawn-at"&&spec.id!="string:format-int"&&!spec.id.starts_with("vec3:")&&!spec.id.starts_with("quat:")&&spec.id!="vec2:x"&&spec.id!="vec2:y"&&!spec.id.starts_with("math:")&&!spec.id.starts_with("string:")&&spec.id!="debug:print")||spec.member!=(target!=nullptr)||spec.property!=property||spec.hasOut||spec.pure!=pure)continue;
                    if((property.empty()?spec.call:propertyName(spec))!=id)continue;
                    // Never guess an overload or silently introduce a numeric/handle conversion.
                    if(!pure&&spec.result!="void"&&!blueprintSpec("capture:"+spec.result))continue;
                    if(pure&&(spec.result.empty()||spec.result=="void"))continue;
                    if(target)
                    {
                        const auto t=std::find_if(spec.inputs.begin(),spec.inputs.end(),[](const BlueprintPin& p){return p.name=="target";});
                        if(t==spec.inputs.end()||t->type!=target->type)continue;
                    }
                    if(args.size()>spec.arguments.size())continue;
                    bool match=true;int score=0;
                    for(size_t i=0;i<spec.arguments.size();++i)
                    {
                        const auto& arg=spec.arguments[i];
                        if(arg.name!="in"){match=false;break;}
                        if(i>=args.size())
                        {
                            if(std::none_of(spec.defaults.begin(),spec.defaults.end(),[&](const BlueprintPin& p){return p.name==arg.type;})){match=false;break;}
                            continue;
                        }
                        const auto pin=std::find_if(spec.inputs.begin(),spec.inputs.end(),[&](const BlueprintPin& p){return p.name==arg.type;});
                        if(pin==spec.inputs.end()){match=false;break;}
                        const int rank=conversionRank(args[i],pin->type);if(rank<0){match=false;break;}score+=rank;
                    }
                    if(!match)continue;
                    // Prefer the exact arity to a defaulted overload, including
                    // the old paragraph signature retained for saved graphs.
                    score=score*100+static_cast<int>(spec.arguments.size()-args.size());
                    if(!selected||score<best){selected=&spec;best=score;ambiguous=false;}
                    else if(score==best)ambiguous=true;
                }
                if(ambiguous)return fail("Ambiguous API overload: "+id+".");
                if(!selected)return fail("No supported type-safe "+std::string(pure?"value":"action")+" API signature for "+id+".");
                size_t node;if(!add(selected->id,node))return false;
                if(target&&!bind(node,"target",*target))return false;
                for(size_t i=0;i<args.size();++i)if(!bind(node,selected->arguments[i].type,args[i]))return false;
                if(flow)chain(*flow,node);
                result={selected->result,"","result",node};return true;
            }
            bool arguments(std::vector<Value>& values)
            {
                if(!expect("("))return false;
                if(take(")"))return true;
                do
                {
                    if(values.size()>=16)return fail("Argument limit exceeded.");
                    Value v;if(!expression(v))return false;values.push_back(std::move(v));
                }while(take(","));
                return expect(")");
            }
            bool arrayIndex(Value& index)
            {
                if(!expression(index)||!expect("]"))return false;
                if(index.type=="uint")return true;
                if(index.type!="int")return fail("Array index requires int or uint.");
                size_t n;if(!add("cast:int:uint",n)||!bind(n,"a",index))return false;
                index={"uint","","result",n};return true;
            }
            bool arrayNode(const std::string& op,const std::string& element,size_t& n)
            {
                const auto object=blueprintObjectTypeName(element);
                return object.empty()?add("array:"+op+":"+element,n):add("data:array-"+op+(element.ends_with("@")?"-refs":""),n,object);
            }
            bool arrayMethod(const std::string& method,const Value& target,const std::vector<Value>& args,Value& result,Flow* flow)
            {
                const auto element=blueprintArrayElement(target.type);if(element.empty())return fail("Unsupported array type.");
                std::string op,pin;
                if(!flow&&method=="length"&&args.empty())op="length";
                else if(flow&&method=="insertLast"&&args.size()==1){op="append";pin="value";}
                else if(flow&&method=="removeAt"&&args.size()==1){op="remove";pin="index";}
                else if(flow&&method=="resize"&&args.size()==1){op="resize";pin="size";}
                else return fail("Unsupported array method or argument count: "+method+".");
                size_t n;if(!arrayNode(op,element,n)||!bind(n,"target",target))return false;
                if(!pin.empty())
                {
                    Value arg=args.front();
                    if((pin=="size"||pin=="index")&&arg.type=="int")
                    {
                        size_t cast;if(!add("cast:int:uint",cast)||!bind(cast,"a",arg))return false;arg={"uint","","result",cast};
                    }
                    if(!bind(n,pin,arg))return false;
                }
                if(flow)chain(*flow,n);
                result={op=="length"?"uint":"void","","result",n};return true;
            }
            bool objectCall(const Value& receiver,const std::string& member,const std::vector<Value>& args,Value& result,Flow* flow)
            {
                const auto* method=doc.objectMethod(blueprintObjectTypeName(receiver.type),member);
                if(!method||member=="constructor"||args.size()!=method->parameters.size()||(!flow&&method->returnType=="void"))
                    return fail("Unknown or incompatible object method: "+member+".");
                size_t n;if(!add(flow?"data:method-call":"data:method-value",n,method->name)||!bind(n,"target",receiver))return false;
                for(size_t i=0;i<args.size();++i)if(!bind(n,"arg_"+method->parameters[i].name,args[i]))return false;
                if(flow)chain(*flow,n);
                result={method->returnType,"","result",n};return true;
            }
            bool objectRead(const Value& target,const std::string& member,Value& v)
            {
                const auto object=blueprintObjectTypeName(target.type);const auto* decl=doc.dataType(object);
                if(!decl||decl->dataRole!="struct")return fail("Unknown custom object.");
                const auto field=std::find_if(decl->parameters.begin(),decl->parameters.end(),[&](const BlueprintPin& p){return p.name==member;});
                if(field==decl->parameters.end())return fail("Unknown object member: "+member+".");
                size_t n;if(!add("data:read-object",n,object)||!bind(n,"value",target))return false;
                v={field->type,"",member,n};return true;
            }
            bool objectWrite(const Value& target,const std::string& member,const Value& v,bool handleAssignment,Flow& flow)
            {
                const auto object=blueprintObjectTypeName(target.type);const auto* decl=doc.dataType(object);
                if(!decl||decl->dataRole!="struct")return fail("Unknown custom object.");
                const auto field=std::find_if(decl->parameters.begin(),decl->parameters.end(),[&](const BlueprintPin& p){return p.name==member;});
                if(field==decl->parameters.end()||handleAssignment!=supportedHandle(field->type))return fail("Unknown member or incorrect handle assignment: "+member+".");
                size_t n;if(!add("data:write-object",n,object)||!bind(n,"target",target)||!bind(n,"member_"+member,v))return false;
                chain(flow,n);return true;
            }
            bool primary(Value& v)
            {
                if(take("("))return expression(v)&&expect(")");
                if(peek().kind==Kind::String){v={"string",peek().text,"",static_cast<size_t>(-1)};++at;return true;}
                if(peek().kind==Kind::Number)return numeric(v);
                if(is("true")||is("false")){v={"bool",peek().text,"",static_cast<size_t>(-1)};++at;return true;}
                if(take("null")){v={"null","","",static_cast<size_t>(-1)};return true;}
                std::string id;if(!name(id)||!qualified(id))return false;
                const bool instanceOnly=id=="this";
                if(instanceOnly&&inFreeFunction)return fail("Standalone functions cannot use this.");
                if(instanceOnly&&(!expect(".")||!name(id)))return false;
                if(take("["))
                {
                    Value target,index;if(!field(id,target,instanceOnly)||!arrayIndex(index))return false;
                    const auto element=blueprintArrayElement(target.type);if(element.empty())return fail("Indexing requires a supported array field.");
                    size_t n;if(!arrayNode("get",element,n)||!bind(n,"target",target)||!bind(n,"index",index))return false;
                    v={element,"","result",n};
                    if(take("."))
                    {
                        std::string member;if(!name(member))return false;
                        Value receiver=v;
                        if(is("(")){std::vector<Value> args;if(!arguments(args))return false;
                            if(!blueprintObjectTypeName(receiver.type).empty())return objectCall(receiver,member,args,v,nullptr);
                            return api(member,args,&receiver,true,"",v,nullptr);}
                        if(!blueprintObjectTypeName(receiver.type).empty())return objectRead(receiver,member,v);
                        return api(member,{},&receiver,true,"get",v,nullptr);
                    }
                    return true;
                }
                if(take("."))
                {
                    Value target;
                    if(id.find("::")!=std::string::npos)
                    {
                        if(!api(id,{},nullptr,true,"get",target,nullptr))return false;
                    }
                    else if(!field(id,target,instanceOnly))return false;
                    if(!name(id))return false;
                    std::vector<Value> args;
                    if(is("("))
                    {
                        if(!arguments(args))return false;
                        if(!blueprintArrayElement(target.type).empty())return arrayMethod(id,target,args,v,nullptr);
                        if(!blueprintObjectTypeName(target.type).empty())return objectCall(target,id,args,v,nullptr);
                        return api(id,args,&target,true,"",v,nullptr);
                    }
                    if(!blueprintObjectTypeName(target.type).empty())return objectRead(target,id,v);
                    return api(id,args,&target,true,"get",v,nullptr);
                }
                if(is("("))
                {
                    if(!currentObject.empty()&&doc.objectMethod(currentObject,id))
                    {
                        Value self;std::vector<Value> args;if(!objectSelf(self)||!arguments(args))return false;
                        return objectCall(self,id,args,v,nullptr);
                    }
                    if(doc.function(doc.graphs[graph].owner,id))
                    {
                        std::vector<Value> args;if(!arguments(args))return false;
                        return expressionCall(id,args,v,instanceOnly);
                    }
                    if(instanceOnly)return fail("Unknown instance value method.");
                    if((id=="int64"||id=="uint64")&&is("("))
                    {
                        const size_t start=at+1;const bool neg=tokens[start].text=="-";const size_t number=start+(neg?1:0);
                        if(number+1<tokens.size()&&tokens[number].kind==Kind::Number&&tokens[number].text.find_first_not_of("0123456789")==std::string::npos&&tokens[number+1].text==")")
                        {v={id,(neg?"-":"")+tokens[number].text,"",static_cast<size_t>(-1)};at=number+2;return true;}
                    }
                    std::vector<Value> args;if(!arguments(args))return false;
                    if(const auto* decl=doc.dataType(id);decl&&decl->dataRole=="struct")
                    {
                        const auto* ctor=doc.objectMethod(id,"constructor");
                        if(args.size()!=(ctor?ctor->parameters.size():0u))return fail("Constructor argument count mismatch.");
                        size_t n;if(!add("data:new-object",n,id))return false;
                        for(size_t i=0;i<args.size();++i)if(!bind(n,"arg_"+ctor->parameters[i].name,args[i]))return false;
                        v={"BP_Data_"+id+"@","","result",n};return true;
                    }
                    if(id=="int"||id=="uint"||id=="int64"||id=="uint64"||id=="float"||id=="double")
                    {
                        if(args.size()!=1)return fail("Expected one numeric conversion argument.");
                        if(args[0].type==id){v=args[0];return true;}
                        size_t n;if(!add("cast:"+args[0].type+":"+id,n)||!bind(n,"a",args[0]))return false;
                        v={id,"","result",n};return true;
                    }
                    if(id=="Quat"&&(args.size()==1||args.size()==2))
                        return api(id,args,nullptr,true,"",v,nullptr);
                    if(id=="Vec2"||id=="Vec3"||id=="Color"||id=="Quat")
                    {
                        const auto kind="make:"+id;const auto* spec=blueprintSpec(kind);
                        if((id=="Vec2"||id=="Vec3")&&args.empty()&&spec)
                            args.resize(spec->inputs.size(),Value{"float","0","",static_cast<size_t>(-1)});
                        if(id=="Quat"&&args.empty())
                        {
                            args.resize(4,Value{"float","0","",static_cast<size_t>(-1)});
                            args[3].literal="1";
                        }
                        if(id=="Color"&&args.size()==3)args.push_back({"float","1","",static_cast<size_t>(-1)});
                        if(!spec||args.size()!=spec->inputs.size())return fail("Constructor requires all typed components.");
                        size_t n;if(!add(kind,n))return false;
                        for(size_t i=0;i<args.size();++i)if(!bind(n,spec->inputs[i].name,args[i]))return false;
                        v={id,"","result",n};return true;
                    }
                    if(id=="random"&&sampleFlow)
                    {
                        if(sampled)return fail("Multiple random draws in one expression need explicit evaluation order.");
                        sampled=true;
                        return api(id,args,nullptr,false,"",v,sampleFlow);
                    }
                    // The Redux scalar min/max functions have a single float signature.
                    // Materialize native integer promotion, including its float rounding.
                    if((id=="min"||id=="max")&&args.size()==2)
                    {
                        for(auto& arg:args)if(arg.type=="int")
                        {
                            size_t cast;
                            if(!add("cast:int:float",cast)||!bind(cast,"a",arg))return false;
                            arg={"float","","result",cast};
                        }
                    }
                    return api(id,args,nullptr,true,"",v,nullptr);
                }
                if(id.find("::")!=std::string::npos)return api(id,{},nullptr,true,"get",v,nullptr);
                // Recognize native colour constants and reference-derived enum tokens without guessing
                // a type or overriding a user-declared symbol of the same name.
                if(!instanceOnly&&!locals.count(id)&&!fields.count(id)&&!globals.count(id)&&id!=eventArg&&
                    std::none_of(doc.graphs[graph].parameters.begin(),doc.graphs[graph].parameters.end(),[&](const BlueprintPin& p){return p.name==id;}))
                {
                    const auto colorKind="constant:color:"+id;
                    if(blueprintSpec(colorKind))
                    {
                        size_t n;if(!add(colorKind,n))return false;
                        v={"Color","","result",n};return true;
                    }
                    const auto type=blueprintEnumType(id);
                    if(!type.empty()){v={type,id,"",static_cast<size_t>(-1)};return true;}
                }
                return field(id,v,instanceOnly);
            }
            // Consume further typed read-only member operations on an expression result.
            // Do not lift an action call or turn a mutable lvalue chain into a copy.
            bool postfix(Value& v)
            {
                unsigned count=0;
                while(take("."))
                {
                    if(++count>16)return fail("Member chain limit exceeded.");
                    std::string member;if(!name(member))return false;
                    Value receiver=v;
                    if(is("("))
                    {
                        std::vector<Value> args;if(!arguments(args))return false;
                        if(!blueprintArrayElement(receiver.type).empty())
                        {if(!arrayMethod(member,receiver,args,v,nullptr))return false;}
                        else if(!blueprintObjectTypeName(receiver.type).empty())
                        {if(!objectCall(receiver,member,args,v,nullptr))return false;}
                        else if(!api(member,args,&receiver,true,"",v,nullptr))return false;
                    }
                    else if(!blueprintObjectTypeName(receiver.type).empty())
                    {if(!objectRead(receiver,member,v))return false;}
                    else if(!api(member,{},&receiver,true,"get",v,nullptr))return false;
                }
                return true;
            }
            struct Depth {unsigned& n;explicit Depth(unsigned& d):n(d){++n;}~Depth(){--n;}};
            bool unary(Value& v)
            {
                Depth d(nesting);if(nesting>64)return fail("Expression nesting limit exceeded.");
                const bool neg=take("-"),notOp=!neg&&take("!");
                if(!neg&&!notOp)return primary(v)&&postfix(v);
                if(neg&&peek().kind==Kind::Number)
                {
                    if(!numeric(v))return false;
                    v.literal="-"+v.literal;
                    return true;
                }
                Value a;if(!unary(a))return false;
                const std::string kind=notOp?"not:bool":"negate:"+a.type;
                const auto* spec=blueprintSpec(kind);
                if(!spec||spec->inputs[0].type!=a.type)return fail("Unsupported unary operator.");
                size_t n;if(!add(kind,n)||!bind(n,"a",a))return false;
                v={spec->result,"","result",n};return true;
            }
            static int precedence(const std::string& s)
            {
                if(s=="||")return 1;
                if(s=="&&")return 2;
                if(s=="=="||s=="!=")return 3;
                if(s=="<"||s==">"||s=="<="||s==">=")return 4;
                if(s=="+"||s=="-")return 5;
                if(s=="*"||s=="/"||s=="%")return 6;
                return 0;
            }
            bool expression(Value& v,int minimum=1)
            {
                if(!unary(v))return false;
                while(peek().kind==Kind::Symbol&&precedence(peek().text)>=minimum)
                {
                    const auto op=peek().text;const int p=precedence(op);++at;
                    Value b;if(!expression(b,p+1))return false;
                    std::string operandType=v.type;
                    const bool quatVector=v.type=="Quat"&&b.type=="Vec3"&&op=="*";
                    if(v.type!=b.type&&!quatVector&&!((v.type=="Vec3"||v.type=="Vec2")&&(op=="*"||op=="/")&&conversionRank(b,"float")>=0))
                    {
                        // Match native promotion when the integer literal fits exactly.
                        const Value& integer=v.type=="int"?v:b;
                        const auto& other=v.type=="int"?b:v;
                        if(integer.type!="int"||(other.type!="float"&&other.type!="uint")||
                            integer.node!=static_cast<size_t>(-1)||conversionRank(integer,other.type)<0)
                            return fail("Mixed-type operators need explicit conversions.");
                        operandType=other.type;
                    }
                    const std::unordered_map<std::string,std::string> kinds={{"+","add"},{"-","subtract"},{"*","multiply"},{"/","divide"},{"%","mod"},{"==","equal"},{"!=","not_equal"},{"<","less"},{"<=","less_equal"},{">","greater"},{">=","greater_equal"},{"&&","and"},{"||","or"}};
                    const auto kind=quatVector?std::string("quat:rotate-vector"):kinds.at(op)+":"+operandType;const auto* spec=blueprintSpec(kind);
                    size_t n;if(!spec)return fail("Unsupported typed operator.");
                    if(!add(kind,n)||!bind(n,"a",v)||!bind(n,"b",b))return false;
                    v={spec->result,"","result",n};
                }
                // Conditional values bind more weakly than binary operators and are
                // right-associative. Do not hoist effectful calls from either branch.
                if(minimum==1&&take("?"))
                {
                    Depth guard(nesting);if(nesting>64)return fail("Expression nesting limit exceeded.");
                    Value yes,no;
                    if(v.type!="bool")return fail("Select condition must be bool.");
                    if(!expression(yes)||!expect(":")||!expression(no))return false;
                    if(yes.type!=no.type)return fail("Select branches require matching types; use explicit conversions.");
                    const auto kind="select:"+yes.type;
                    if(!blueprintSpec(kind))return fail("Unsupported Select value type: "+yes.type+".");
                    size_t n;if(!add(kind,n)||!bind(n,"condition",v)||!bind(n,"true",yes)||!bind(n,"false",no))return false;
                    v={yes.type,"","result",n};
                }
                return true;
            }
            bool functionCall(const std::string& id,const std::vector<Value>& args,Flow& flow,Value& result,bool instanceOnly=false)
            {
                const bool standalone=doc.graphs[graph].owner=="Screen"&&freeFunctions.count(id)!=0;
                if(!currentObject.empty()||(inFreeFunction&&!standalone)||(instanceOnly&&(inFreeFunction||standalone)))
                    return fail("Function call crosses unsupported standalone/instance scope: "+id+".");
                const auto* fn=doc.function(doc.graphs[graph].owner,id);
                if(!fn||args.size()!=fn->parameters.size())return fail("Unsupported function arguments: "+id+".");
                size_t n;if(!add("call:function",n,id))return false;
                for(size_t i=0;i<args.size();++i)if(!bind(n,"arg_"+fn->parameters[i].name,args[i]))return false;
                chain(flow,n);result={fn->returnType,"","result",n};return true;
            }
            bool expressionCall(const std::string& id,const std::vector<Value>& args,Value& result,bool instanceOnly)
            {
                const bool standalone=doc.graphs[graph].owner=="Screen"&&freeFunctions.count(id)!=0;
                if(!currentObject.empty()||(inFreeFunction&&!standalone)||(instanceOnly&&(inFreeFunction||standalone)))
                    return fail("Function call crosses unsupported standalone/instance scope: "+id+".");
                const auto* fn=doc.function(doc.graphs[graph].owner,id);
                if(!fn||fn->returnType=="void"||args.size()!=fn->parameters.size())
                    return fail("Nested call requires a value-returning function with matching arguments: "+id+".");
                size_t n;if(!add("call:expression",n,id))return false;
                for(size_t i=0;i<args.size();++i)if(!bind(n,"arg_"+fn->parameters[i].name,args[i]))return false;
                result={fn->returnType,"","result",n};return true;
            }
            bool completeCall(size_t open)const
            {
                unsigned depth=0;
                for(size_t i=open;i<tokens.size();++i)
                {
                    const auto& token=tokens[i];if(token.kind!=Kind::Symbol)continue;
                    if(token.text=="(")++depth;
                    else if(token.text==")")
                    {
                        if(!depth)return false;
                        if(--depth==0)return i+1<tokens.size()&&tokens[i+1].kind==Kind::Symbol&&
                            (tokens[i+1].text==";"||tokens[i+1].text==",");
                    }
                }
                return false;
            }
            bool directValue(Value& result,Flow& flow)
            {
                size_t methodAt=at;
                if(is("this")&&at+3<tokens.size()&&tokens[at+1].text==".")methodAt=at+2;
                if(currentObject.empty()&&tokens[methodAt].kind==Kind::Name&&methodAt+1<tokens.size()&&tokens[methodAt+1].text=="("&&completeCall(methodAt+1)&&doc.function(doc.graphs[graph].owner,tokens[methodAt].text))
                {
                    const bool instanceOnly=methodAt!=at;
                    const auto id=tokens[methodAt].text;at=methodAt+1;
                    std::vector<Value> args;
                    return arguments(args)&&functionCall(id,args,flow,result,instanceOnly);
                }
                // Direct action calls must be hoisted only when they are the complete value expression.
                // Leave pure or mixed-classification overload sets to the ordinary expression parser.
                if(peek().kind==Kind::Name)
                {
                    size_t scan=at+1;std::string id=peek().text;
                    while(scan+1<tokens.size()&&tokens[scan].text=="::"&&tokens[scan+1].kind==Kind::Name)
                    {id+="::"+tokens[scan+1].text;scan+=2;}
                    if(scan<tokens.size()&&tokens[scan].text=="("&&completeCall(scan)&&!doc.function(doc.graphs[graph].owner,id)&&!doc.dataType(id))
                    {
                        bool action=false,pure=false;
                        for(const auto& spec:blueprintCatalogue())if(!spec.member&&spec.call==id&&spec.property.empty())
                        {if(spec.pure)pure=true;else action=true;}
                        if(action&&!pure)
                        {
                            at=scan;std::vector<Value> args;
                            if(!arguments(args)||!api(id,args,nullptr,false,"",result,&flow))return false;
                            if(result.type=="void")return fail("Void action cannot supply a value.");
                            return true;
                        }
                    }
                }
                // A complete member action returning a value must execute once at
                // its original statement, never become a reevaluated pure expression.
                size_t receiver=at;const bool explicitThis=is("this");
                if(explicitThis&&at+2<tokens.size()&&tokens[at+1].text==".")receiver=at+2;
                if(receiver+3<tokens.size()&&tokens[receiver].kind==Kind::Name&&tokens[receiver+1].text=="."&&tokens[receiver+2].kind==Kind::Name&&tokens[receiver+3].text=="("&&completeCall(receiver+3))
                {
                    const std::string object=tokens[receiver].text,method=tokens[receiver+2].text;
                    std::string type;
                    if(!explicitThis&&locals.count(object))type=locals.at(object).type;
                    else if(fields.count(object))type=fields.at(object);
                    else if(!explicitThis&&globals.count(object))type=globals.at(object);
                    bool action=false,pure=false;
                    for(const auto& spec:blueprintCatalogue())
                    {
                        if(!spec.member||spec.call!=method||!spec.property.empty()||spec.hasOut)continue;
                        if(std::none_of(spec.inputs.begin(),spec.inputs.end(),[&](const BlueprintPin& p){return p.name=="target"&&p.type==type;}))continue;
                        if(spec.pure)pure=true;else if(spec.result!="void")action=true;
                    }
                    if(action&&!pure)
                    {
                        Value target;if(!field(object,target,explicitThis))return false;
                        at=receiver+3;std::vector<Value> args;
                        return arguments(args)&&api(method,args,&target,false,"",result,&flow);
                    }
                }
                return sampledExpression(flow,[&]{return expression(result);});
            }
            struct LocalScope
            {
                std::unordered_map<std::string,Value>& live;
                std::unordered_map<std::string,Value> outer;
                ~LocalScope(){live.swap(outer);}
            };
            // A single controlled statement has the same isolated scope as a braced body.
            bool body(Flow flow,unsigned depth,bool& returned)
            {
                if(depth>32)return fail("Statement nesting limit exceeded.");
                if(is("{"))return block(flow,depth,&returned);
                LocalScope scope{locals,locals};
                returned=false;
                return statement(flow,depth,returned);
            }
            // Parsing the entire controlled statement before testing for else binds it to
            // the nearest unmatched if, including when the source has no braces.
            bool conditional(Flow& flow,unsigned depth,bool& terminal)
            {
                if(depth>=32)return fail("Statement nesting limit exceeded.");
                Value condition;if(!expect("(")||!expression(condition)||!expect(")"))return false;
                size_t branch;if(!add("branch",branch)||!bind(branch,"condition",condition))return false;
                chain(flow,branch);
                bool yes=false,no=false;
                if(!body({branch,"true"},depth+1,yes))return false;
                if(take("else")&&!body({branch,"false"},depth+1,no))return false;
                terminal=yes&&no;
                return true;
            }
            bool block(Flow flow,unsigned depth,bool* returned=nullptr,Flow* continuation=nullptr)
            {
                LocalScope scope{locals,locals};
                bool terminal=false;
                if(depth>32||!expect("{"))return fail("Statement nesting limit or missing block.");
                while(!take("}"))
                {
                    if(peek().kind==Kind::End)return fail("Unclosed method.");
                    if(terminal)return fail("Statements after an unconditional return cannot be imported.");
                    if(!statement(flow,depth,terminal))return false;
                }
                if(returned)*returned=terminal;
                if(continuation)*continuation=flow;
                return true;
            }
            bool statement(Flow& flow,unsigned depth,bool& terminal)
            {
                if(take(";"))return true;
                if(is("{"))return block(flow,depth+1,&terminal,&flow);
                if(take("return"))
                {
                    const auto& g=doc.graphs[graph];
                    if(g.kind!="function")return fail("Early returns from lifecycle methods are not supported.");
                    Value result;
                    if(g.returnType!="void"&&!directValue(result,flow))return false;
                    if(!expect(";"))return false;
                    size_t n;if(!add("return:function",n))return false;
                    if(g.returnType!="void"&&!bind(n,"value",result))return false;
                    chain(flow,n);terminal=true;return true;
                }
                if(take("for"))
                {
                    std::string type,index,condition,increment;
                    if(!expect("(")||!name(type)||(type!="int"&&type!="uint")||!name(index)||!expect("=")||!expect("0")||
                        !expect(";")||!name(condition)||condition!=index)
                        return fail("Use a zero-based int or uint loop.");
                    const bool inclusive=take("<=");
                    if(!inclusive&&!expect("<"))return false;
                    const bool constant=type=="int"&&peek().kind==Kind::Number&&at+1<tokens.size()&&tokens[at+1].text==";";
                    Value limit;std::string kind,pin;
                    if(constant)
                    {
                        const auto number=peek().text;
                        if(number.empty()||number.size()>5||number.find_first_not_of("0123456789")!=std::string::npos||
                            (number.size()>1&&number[0]=='0'))return fail("Invalid decimal loop limit.");
                        unsigned count=0;for(char ch:number)count=count*10+static_cast<unsigned>(ch-'0');
                        if(inclusive)++count;
                        if(count>10000)return fail("Loop limit exceeds the native Repeat maximum of 10000.");
                        ++at;kind="repeat";pin="count";limit={"int",std::to_string(count),"",static_cast<size_t>(-1)};
                    }
                    else
                    {
                        if(inclusive)return fail("Live-bound loops currently support <, not <=.");
                        if(!expression(limit))return false;
                        kind="flow:for-"+type;pin="limit";
                    }
                    if(!expect(";"))return false;
                    if(take("++")){if(!name(increment))return false;}
                    else if(!name(increment)||!expect("++"))return false;
                    if(increment!=index||!expect(")"))return fail("Loop increment must advance its own index.");
                    const auto& params=doc.graphs[graph].parameters;
                    if(locals.count(index)||fields.count(index)||globals.count(index)||index==eventArg||
                        std::any_of(params.begin(),params.end(),[&](const BlueprintPin& p){return p.name==index;}))
                        return fail("Loop index shadowing is not supported.");
                    size_t n;if(!add(kind,n)||!bind(n,pin,limit))return false;
                    chain(flow,n);locals.emplace(index,Value{type,"","index",n});
                    bool bodyReturned=false;
                    if(!body({n,"body"},depth+1,bodyReturned))return false;
                    locals.erase(index);return true;
                }
                if(take("if"))
                {
                    if(!conditional(flow,depth,terminal))return false;
                    return true;
                }
                std::string prefix;
                if(is("++")||is("--")){prefix=peek().text;++at;}
                const bool handleAssignment=take("@");
                std::string id;if(!name(id)||!qualified(id))return false;
                const bool instanceOnly=id=="this";
                if(instanceOnly&&inFreeFunction)return fail("Standalone functions cannot use this.");
                if(instanceOnly&&(!expect(".")||!name(id)))return false;
                if(!prefix.empty()&&(handleAssignment||id.find("::")!=std::string::npos||!is(";")))
                    return fail("Prefix increment requires a standalone plain local or field.");
                // A local declaration creates an execution-ordered capture, not an instance field.
                if(!instanceOnly&&doc.dataType(id)&&is("@"))id="BP_Data_"+id;
                if(!instanceOnly&&supportedHandle(id+"@")&&take("@"))id+="@";
                if(!instanceOnly&&!handleAssignment&&(blueprintSpec("capture:"+id)||(id.ends_with("@")&&!blueprintObjectTypeName(id).empty()))&&peek().kind==Kind::Name)
                {
                    const auto type=id;
                    // Capture each initializer before evaluating the next declarator.
                    do
                    {
                        std::string local;if(!name(local))return false;
                        const auto& params=doc.graphs[graph].parameters;
                        if(locals.count(local)||fields.count(local)||local==eventArg||
                            std::any_of(params.begin(),params.end(),[&](const BlueprintPin& p){return p.name==local;}))
                            return fail("Local shadowing is not supported: "+local+".");
                        Value v;if(!expect("=")||!directValue(v,flow))return false;
                        size_t n;const auto object=blueprintObjectTypeName(type);
                        if(object.empty()){if(!add("capture:"+type,n,local))return false;}
                        else {if(!add("data:capture-object",n,object))return false;doc.graphs[graph].nodes[n].displayName="Capture "+local;}
                        if(!bind(n,"value",v))return false;
                        chain(flow,n);locals.emplace(local,Value{type,"","result",n});
                    }while(take(","));
                    return expect(";");
                }
                if(take("["))
                {
                    if(!prefix.empty())return fail("Unsupported array assignment.");
                    if(!instanceOnly&&readOnlyParameter(id))return fail("Cannot mutate a read-only reference parameter.");
                    Value array,index,v;if(!field(id,array,instanceOnly)||!arrayIndex(index))return false;
                    const auto element=blueprintArrayElement(array.type);
                    if(element.empty())return fail("Unsupported array element type.");
                    if(take("."))
                    {
                        size_t n;if(!arrayNode("get",element,n)||!bind(n,"target",array)||!bind(n,"index",index))return false;
                        Value receiver{element,"","result",n};std::string member;if(!name(member))return false;
                        if(take("="))
                        {
                            if(!expression(v)||!expect(";"))return false;
                            if(!blueprintObjectTypeName(element).empty())return objectWrite(receiver,member,v,handleAssignment,flow);
                            if(handleAssignment)return fail("Unsupported handle property assignment.");
                            Value unused;return api(member,{v},&receiver,false,"set",unused,&flow);
                        }
                        if(handleAssignment)return fail("Unexpected handle assignment.");
                        std::vector<Value> args;if(!arguments(args)||!expect(";"))return false;
                        Value unused;if(!blueprintObjectTypeName(element).empty())return objectCall(receiver,member,args,unused,&flow);
                        return api(member,args,&receiver,false,"",unused,&flow);
                    }
                    if(handleAssignment!=supportedHandle(element)||!expect("=")||!expression(v)||!expect(";"))return fail("Array assignment must match element handle semantics.");
                    size_t n;if(!arrayNode("set",element,n)||!bind(n,"target",array)||!bind(n,"index",index)||!bind(n,"value",v))return false;
                    chain(flow,n);return true;
                }
                const auto receiverName=id;
                if(!instanceOnly&&readOnlyParameter(receiverName))return fail("Cannot write or invoke an action on a read-only reference parameter.");
                Value target;const Value* member=nullptr;
                if(take(".")){if(!field(id,target,instanceOnly)||!name(id))return false;member=&target;}
                const bool increment=!prefix.empty()||is("++")||is("--");
                const bool compound=is("+=")||is("-=")||is("*=")||is("/=")||is("%=");
                if(member&&target.type=="Vec3"&&(is("=")||is("+="))&&
                   (id=="x"||id=="y"||id=="z")&&fields.count(receiverName)&&
                   (instanceOnly||(!locals.count(receiverName)&&receiverName!=eventArg&&
                    std::none_of(doc.graphs[graph].parameters.begin(),doc.graphs[graph].parameters.end(),
                        [&](const BlueprintPin& p){return p.name==receiverName;})))&&currentObject.empty()&&!inFreeFunction)
                {
                    const bool addComponent=take("+=");
                    if(!addComponent&&!expect("="))return false;
                    const auto firstRhs=doc.graphs[graph].nodes.size();
                    Value rhs;if(!expression(rhs)||!expect(";"))return false;
                    for(size_t i=firstRhs;i<doc.graphs[graph].nodes.size();++i)
                    {
                        const auto& kind=doc.graphs[graph].nodes[i].kind;
                        if(kind=="call:expression"||kind.starts_with("data:"))
                            return fail("A vector component update cannot reorder an effectful right-hand side.");
                    }
                    size_t vector;if(!add("make:Vec3",vector))return false;
                    for(const char* axis:{"x","y","z"})
                    {
                        Value part=rhs;
                        if(id!=axis||addComponent)
                        {
                            size_t read;
                            if(!add(std::string("vec3:")+axis,read)||!bind(read,"target",target))return false;
                            part={"float","","result",read};
                            if(id==axis)
                            {
                                size_t sum;if(!add("add:float",sum)||!bind(sum,"a",part)||!bind(sum,"b",rhs))return false;
                                part={"float","","result",sum};
                            }
                        }
                        if(!bind(vector,axis,part))return false;
                    }
                    size_t store;if(!add(variableNode("Vec3",false,true),store,receiverName)||
                        !bind(store,"value",Value{"Vec3","","result",vector}))return false;
                    chain(flow,store);return true;
                }
                if(is("=")||increment||compound)
                {
                    const auto op=prefix.empty()?peek().text:prefix;
                    if(prefix.empty())++at;
                    Value v;
                    if(increment||compound)
                    {
                        // Compound operations are supported only for plain locals/fields. Do not
                        // move an effectful getter or receiver across a native action call.
                        if(member||id.find("::")!=std::string::npos||handleAssignment)
                            return fail("Compound property or handle assignment is not supported.");
                        Value before;if(!field(id,before,instanceOnly))return false;
                        if(increment)
                        {
                            if(before.type!="int"&&before.type!="uint"&&before.type!="int64"&&before.type!="uint64"&&before.type!="float"&&before.type!="double")
                                return fail("Increment requires a numeric local or field.");
                            v={before.type,"1","",static_cast<size_t>(-1)};
                        }
                        else if(!expression(v))return false;
                        const char* operation=op[0]=='+'?"add":op[0]=='-'?"subtract":op[0]=='*'?"multiply":op[0]=='/'?"divide":"mod";
                        const auto kind=std::string(operation)+":"+before.type;
                        const auto* spec=blueprintSpec(kind);
                        const bool vectorScale=(before.type=="Vec2"||before.type=="Vec3")&&operation==std::string("multiply")&&conversionRank(v,"float")>=0;
                        // Native vector bindings implement +=, -= and *=, but not /=.
                        if(before.type=="Quat"||!spec||(!vectorScale&&v.type!=before.type)||spec->result!=before.type)return fail("Unsupported compound assignment types.");
                        size_t n;if(!add(kind,n)||!bind(n,"a",before)||!bind(n,"b",v))return false;
                        v={spec->result,"","result",n};
                    }
                    else if(!directValue(v,flow))return false;
                    if(!expect(";"))return false;
                    if(!member&&id.find("::")==std::string::npos)
                    {
                        const auto local=locals.find(id);
                        if(!instanceOnly&&local!=locals.end())
                        {
                            const auto& ref=local->second;
                            if(ref.pin=="index")return fail("The imported loop index cannot be reassigned.");
                            if(handleAssignment!=supportedHandle(ref.type))return fail("Handle reassignment requires explicit @; scalar assignment must not use @.");
                            size_t n;const auto object=blueprintObjectTypeName(ref.type);
                            if(!(object.empty()?add("local:set:"+ref.type,n):add("data:assign-object",n,object))||!bind(n,"local",Value{"local:"+ref.type,"","local",ref.node})||!bind(n,"value",v))return false;
                            chain(flow,n);return true;
                        }
                        const auto found=fields.find(id);
                        const auto& params=doc.graphs[graph].parameters;
                        if(!instanceOnly&&(id==eventArg||std::any_of(params.begin(),params.end(),[&](const BlueprintPin& p){return p.name==id;})))
                            return fail("Assignment to method parameters is unsupported.");
                        const auto global=globals.find(id);
                        if(found==fields.end()&&(instanceOnly||global==globals.end()))return fail("Assignment requires a declared field or module variable.");
                        const auto type=found==fields.end()?global->second:found->second;
                        if(type=="uint"&&v.type=="int"&&v.node!=static_cast<size_t>(-1))
                        {
                            const auto& selection=doc.graphs[graph].nodes[v.node];
                            if(selection.kind=="select:int")
                            {
                                // Preserve the native result type of the conditional. Only
                                // promote it when both possible results are nonnegative literals.
                                unsigned safeBranches=0;
                                for(const auto& input:selection.values)
                                    if((input.pin=="true"||input.pin=="false")&&
                                        conversionRank(Value{"int",input.value,""},"uint")>=0)++safeBranches;
                                if(safeBranches==2)
                                {
                                    size_t cast;
                                    if(!add("cast:int:uint",cast)||!bind(cast,"a",v))return false;
                                    v={"uint","","result",cast};
                                }
                            }
                        }
                        // A numeric field assignment in the original script truncates a float
                        // result to int. Keep that conversion explicit in the editable graph.
                        if(type=="int"&&v.type=="float"&&v.node!=static_cast<size_t>(-1))
                        {
                            size_t cast;
                            if(!add("cast:float:int",cast)||!bind(cast,"a",v))return false;
                            v={"int","","result",cast};
                        }
                        if(handleAssignment!=supportedHandle(type))return fail("Handle reassignment requires explicit @; scalar assignment must not use @.");
                        if(!currentObject.empty()&&found!=fields.end())
                        {Value self;if(!objectSelf(self))return false;return objectWrite(self,id,v,handleAssignment,flow);}
                        size_t n;if(!add(variableNode(type,found==fields.end(),true),n,id)||!bind(n,"value",v))return false;
                        chain(flow,n);
                    }
                    else
                    {
                        if(member&&!blueprintObjectTypeName(member->type).empty())
                        {if(!objectWrite(*member,id,v,handleAssignment,flow))return false;}
                        else {if(handleAssignment)return fail("Handle property assignment is not supported.");Value unused;if(!api(id,{v},member,false,"set",unused,&flow))return false;}
                    }
                    return true;
                }
                if(handleAssignment)return fail("Expected explicit handle reassignment.");
                if(member&&member->type=="Entity@"&&id=="add")
                {
                    std::string behaviour;
                    if(!expect("(")||!name(behaviour))return false;
                    const auto names=doc.behaviours();
                    if(std::find(names.begin(),names.end(),behaviour)==names.end())return fail("Expected a declared Behaviour constructor.");
                    if(!expect("(")||!expect(")")||!expect(")")||!expect(";"))return false;
                    size_t n;if(!add("attach:direct",n,behaviour)||!bind(n,"target",*member))return false;
                    chain(flow,n);return true;
                }
                std::vector<Value> args;Value unused;
                if(!sampledExpression(flow,[&]{return arguments(args);})||!expect(";"))return false;
                if(member&&!blueprintArrayElement(member->type).empty())return arrayMethod(id,*member,args,unused,&flow);
                if(member&&!blueprintObjectTypeName(member->type).empty())return objectCall(*member,id,args,unused,&flow);
                if(!member&&!currentObject.empty()&&doc.objectMethod(currentObject,id))
                {Value self;if(!objectSelf(self))return false;return objectCall(self,id,args,unused,&flow);}
                if(!member&&doc.function(doc.graphs[graph].owner,id))
                {if(!functionCall(id,args,flow,unused,instanceOnly))return false;}
                else
                {
                    if(instanceOnly&&!member)return fail("Unknown instance method: "+id+".");
                    if(!api(id,args,member,false,"",unused,&flow))return false;
                }
                return true;
            }
            bool arrayDefault(const std::string& type,std::string& value)
            {
                const auto element=blueprintArrayElement(type);
                if(take("("))
                {
                    if(peek().kind!=Kind::Number)return fail("Array size must be a decimal integer.");
                    Value n;if(!numeric(n)||n.type!="int"||!expect(")"))return false;
                    value="size:"+n.literal;
                }
                else
                {
                    if(!expect("{"))return false;
                    JsonValue list;list.setArray();
                    if(!is("}"))do
                    {
                        if(list.count()>=256)return fail("Array initializer exceeds 256 items.");
                        const bool negative=take("-");
                        Value item;
                        if(peek().kind==Kind::Number){if(!numeric(item))return false;}
                        else if(!negative&&peek().kind==Kind::String){item.type="string";item.literal=peek().text;++at;}
                        else if(!negative&&(is("true")||is("false"))){item.type="bool";item.literal=peek().text;++at;}
                        else return fail("Array initializers require supported literal elements.");
                        if(negative){if(item.type=="uint"||element=="uint")return fail("Negative unsigned array element.");item.literal="-"+item.literal;}
                        if(item.type!=element&&conversionRank(item,element)<0)return fail("Unsafe array element conversion.");
                        if(item.type!=element&&item.type=="int"&&(std::strtod(item.literal.c_str(),nullptr)<-2147483648.0||std::strtod(item.literal.c_str(),nullptr)>2147483647.0))
                            return fail("Array integer literal outside int range.");
                        auto* entry=list.add();if(!entry)return false;entry->setText(item.literal);
                    }while(take(","));
                    if(!expect("}"))return false;
                    value=list.write(true);
                }
                return blueprintFieldDefaultValid(type,value)||fail("Invalid or oversized array default.");
            }
            bool componentDefault(const std::string& type,std::string& value)
            {
                if(!expect("("))return false;
                if(type=="Quat"&&take(")")){value="0,0,0,1";return true;}
                do
                {
                    const bool negative=take("-");
                    Value component;
                    if(peek().kind!=Kind::Number||!numeric(component))return fail("Expected a literal constructor component.");
                    if(negative)component.literal="-"+component.literal;
                    if(conversionRank(component,"float")<0)return fail("Constructor component requires an exact float value.");
                    if(!value.empty())value+=",";
                    value+=component.literal;
                }while(take(","));
                if(type=="Color"&&std::count(value.begin(),value.end(),',')==2)value+=",1";
                return (expect(")")&&blueprintFieldDefaultValid(type,value))||fail("Invalid constructor components.");
            }
            bool assetDefault(const std::string& type,std::string& value)
            {
                const std::string factory=type=="Font@"?"font":type=="Texture@"?"texture":type=="Model@"?"model":"sound";
                if(!expect("Assets")||!expect("::")||!expect(factory.c_str())||!expect("(")||peek().kind!=Kind::String)
                    return fail("Asset default requires the matching native Assets factory and a literal path.");
                value=peek().text;++at;
                if(type=="Font@")
                {
                    if(!expect(",")||peek().kind!=Kind::Number)return fail("Font default requires a literal pixel size.");
                    Value n;if(!numeric(n)||n.type!="int")return false;
                    value+="|"+n.literal;
                }
                return (expect(")")&&blueprintFieldDefaultValid(type,value))||fail("Invalid asset default path or size.");
            }
            bool parse()
            {
                doc.create();
                // Register all declarations before converting any body, including forward calls.
                struct Method {size_t graph,body,end;std::string arg,type;bool standalone;};
                std::vector<Method> bodies;
                std::unordered_map<std::string,std::unordered_map<std::string,std::string>> classFields;
                std::unordered_set<std::string> classNames;
                auto declaration=[&](bool standalone,const std::string& owner)
                {
                    auto& declaredFields=classFields[owner];
                    const bool behaviour=owner.rfind("behaviour:",0)==0;
                    std::string type,id;if(!declaredType(type)||!name(id))return false;
                    const bool componentType=type=="Vec2"||type=="Vec3"||type=="Color"||type=="Quat";
                    // A numeric first argument distinguishes a constructor initializer from a method signature.
                    if(is(";")||is("=")||is(",")||(is("(")&&(!blueprintArrayElement(type).empty()||
                        (componentType&&(tokens[at+1].kind==Kind::Number||tokens[at+1].text=="-")))))
                    {
                        auto& declarations=standalone?globals:declaredFields;
                        do
                        {
                        if(!blueprintVariableType(type)||(behaviour&&id=="entity")||!declarations.emplace(id,type).second)return fail("Only unique supported primitive or array declarations are supported.");
                        BlueprintDocument::Field field{id,type,"",false};
                        if(!blueprintArrayElement(type).empty()&&(is("=")||is("(")))
                        {
                            take("=");field.initialized=true;
                            if(!arrayDefault(type,field.value))return false;
                        }
                        else if(componentType&&(is("(")||(is("=")&&tokens[at+1].text==type)))
                        {
                            if(take("=")&&!expect(type.c_str()))return false;
                            field.initialized=true;
                            if(!componentDefault(type,field.value))return false;
                        }
                        else if(blueprintAssetDefaultType(type)&&take("="))
                        {
                            field.initialized=true;
                            if(!assetDefault(type,field.value))return false;
                        }
                        else if(take("="))
                        {
                            field.initialized=true;
                            const bool explicitUint=(type=="uint"||type=="int64"||type=="uint64")&&take(type.c_str());
                            if(explicitUint&&!expect("("))return false;
                            const bool negative=take("-");Value v;
                            if(peek().kind==Kind::Number){if(!numeric(v))return false;}
                            else if(explicitUint)return fail("Expected an unsigned decimal literal.");
                            else if(!negative&&peek().kind==Kind::String){v.type="string";v.literal=peek().text;++at;}
                            else if(!negative&&(is("true")||is("false"))){v.type="bool";v.literal=peek().text;++at;}
                            else return fail("Field initializer must be a supported typed literal.");
                            if(explicitUint){if(v.type!="int"||(negative&&type!="int64")||!expect(")"))return fail("Expected an explicitly typed decimal integer.");v.type=type;}
                            if(negative&&(type=="uint"||type=="uint64"||type=="bool"||type=="string"))return fail("Invalid negative field initializer.");
                            if(negative)v.literal="-"+v.literal;
                            if(v.type!=type)
                            {
                                // Accept the ordinary integer defaults used by native screens.
                                // Keep the original declared type and reject rounded or out-of-range values.
                                if(v.type!="int"||(type!="float"&&type!="uint")||
                                    v.literal.size()>11||conversionRank(v,type)<0)
                                    return fail("Field initializer requires an exact literal type.");
                                const double number=std::strtod(v.literal.c_str(),nullptr);
                                if(number< -2147483648.0||number>2147483647.0)return fail("Field initializer integer outside int range.");
                            }
                            field.value=v.literal;
                        }
                        const auto entry=std::find_if(doc.graphs.begin(),doc.graphs.end(),[&](const auto& g){return g.owner==owner&&g.name==(behaviour?"start":"onEnter");});
                        if(entry==doc.graphs.end())return fail("Missing variable declaration owner.");
                        auto& stored=standalone?entry->globals:entry->fields;
                        if(stored.size()>=256)return fail("Variable declaration limit exceeded.");
                        stored.push_back(std::move(field));
                        if(!take(","))break;
                        if(!name(id))return false;
                        }while(true);
                        return expect(";");
                    }
                    if(!methods.insert(owner+"/"+id).second)return fail("Overloaded or duplicate method "+id+".");
                    const auto found=std::find_if(doc.graphs.begin(),doc.graphs.end(),[&](const BlueprintDocument::Graph& g){return g.owner==owner&&g.name==id;});
                    const bool event=found!=doc.graphs.end();
                    if(standalone&&event)return fail("Standalone functions cannot use a lifecycle event name.");
                    if(standalone)freeFunctions.insert(id);
                    const size_t methodGraph=event?static_cast<size_t>(found-doc.graphs.begin()):doc.graphs.size();
                    if(!expect("("))return false;
                    std::string arg,argType;
                    if(event)
                    {
                        if(type!="void")return fail("Lifecycle methods must return void.");
                        if(id=="update"||id=="draw")
                        {
                            if(!expect(id=="update"?"float":"Canvas"))return false;
                            if(id=="draw"&&!expect("@"))return false;
                            if(!name(arg))return false;
                            argType=id=="update"?"float":"Canvas@";
                        }
                        else if(behaviour&&(id=="onHit"||id=="onLeave"))
                        {
                            if(!expect("Entity")||!expect("@")||!name(arg)||arg=="entity")return fail("Expected collision partner Entity@ parameter.");
                            argType="Entity@";
                        }
                    }
                    else
                    {
                        // Preserve only types supported by the native function signature model.
                        const auto supported=[](const std::string& t)
                        {return blueprintLiteralType(t)||t=="Vec2"||t=="Vec3"||t=="Color"||t=="Quat"||supportedHandle(t)||!blueprintObjectTypeName(t).empty();};
                        if(type!="void"&&!supported(type))return fail("Unsupported function return type.");
                        std::vector<BlueprintPin> parameters;
                        if(!is(")"))
                        {
                            do
                            {
                                BlueprintPin p;
                                if(parameters.size()>=8||!parameter(p)||(!p.constRef&&!supported(p.type)))
                                    return fail("Unsupported function parameter.");
                                if(std::any_of(parameters.begin(),parameters.end(),[&](const BlueprintPin& q){return q.name==p.name;}))
                                    return fail("Duplicate function parameter.");
                                parameters.push_back(std::move(p));
                            }while(take(","));
                        }
                        if(!doc.addFunction(id,error,owner))return false;
                        auto& g=doc.graphs[methodGraph];g.parameters=std::move(parameters);g.returnType=type;
                    }
                    if(!expect(")")||!is("{"))return fail("Expected method body.");
                    const size_t body=at;unsigned braces=0;
                    do
                    {
                        if(peek().kind==Kind::End)return fail("Unclosed method.");
                        if(is("{"))++braces;
                        if(is("}"))--braces;
                        ++at;
                    }while(braces);
                    bodies.push_back({methodGraph,body,at,arg,argType,standalone});
                    return true;
                };
                bool sawScreen=false;
                while(peek().kind!=Kind::End)
                {
                    if(take("class"))
                    {
                        std::string className,base;
                        if(!name(className)||!classNames.insert(className).second)return fail("Duplicate or invalid class name.");
                        if(take("{"))
                        {
                            currentObject=className;
                            const size_t declarationIndex=doc.graphs.size();
                            if(!doc.addFunction(className,error))return fail("Invalid custom class name.");
                            doc.graphs[declarationIndex].dataRole="struct";
                            std::vector<BlueprintPin> members;
                            std::vector<BlueprintDocument::Field> defaults;
                            while(!take("}"))
                            {
                                std::string type,member;if(!declaredType(type))return false;
                                const bool ctor=type=="BP_Data_"+className&&is("(");
                                if(ctor){member="constructor";type="void";}
                                else if(!name(member))return false;
                                if(is("("))
                                {
                                    if(!ctor&&member=="constructor")return fail("Reserved object method name.");
                                    const auto methodName=className+"_"+member;
                                    if(doc.objectMethod(className,member)||!doc.addFunction(methodName,error))
                                        return fail("Overloaded or duplicate object method.");
                                    const size_t gi=doc.graphs.size()-1;
                                    auto& method=doc.graphs[gi];method.objectType=className;method.objectMethod=member;method.returnType=type;
                                    if(!expect("("))return false;
                                    if(!is(")"))do
                                    {
                                        BlueprintPin p;
                                        if(method.parameters.size()>=8||!parameter(p))return fail("Invalid object method parameter.");
                                        method.parameters.push_back(std::move(p));
                                    }while(take(","));
                                    if(!expect(")")||!is("{"))return fail("Expected object method body.");
                                    const auto start=at;unsigned braces=0;
                                    do
                                    {
                                        if(peek().kind==Kind::End)return fail("Unclosed object method.");
                                        if(is("{"))++braces;
                                        if(is("}"))--braces;
                                        ++at;
                                    }while(braces);
                                    bodies.push_back({gi,start,at,"","",false});
                                    continue;
                                }
                                if(!blueprintLiteralType(type)&&type!="Vec2"&&type!="Vec3"&&type!="Color"&&!supportedHandle(type)&&blueprintObjectTypeName(type).empty())
                                    return fail("Unsupported custom object member type.");
                                do
                                {
                                    if(members.size()>=32||std::any_of(members.begin(),members.end(),[&](const BlueprintPin& p){return p.name==member;}))
                                        return fail("Custom object requires up to 32 unique members.");
                                    members.push_back({member,type});
                                    if(take("="))
                                    {
                                        BlueprintDocument::Field field{member,type,"",true};
                                        const bool neg=take("-");Value item;
                                        if(peek().kind==Kind::Number){if(!numeric(item))return false;}
                                        else if(!neg&&peek().kind==Kind::String){item.type="string";item.literal=peek().text;++at;}
                                        else if(!neg&&(is("true")||is("false"))){item.type="bool";item.literal=peek().text;++at;}
                                        else return fail("Unsupported object member initializer.");
                                        if(neg)item.literal="-"+item.literal;
                                        if(conversionRank(item,type)<0||!blueprintFieldDefaultValid(type,item.literal))return fail("Invalid member default.");
                                        field.value=item.literal;defaults.push_back(std::move(field));
                                    }
                                    if(!take(","))break;
                                    if(!name(member))return false;
                                }while(true);
                                if(!expect(";"))return false;
                            }
                            if(members.empty())return fail("Custom object requires at least one member.");
                            auto& declarationGraph=doc.graphs[declarationIndex];declarationGraph.parameters=std::move(members);declarationGraph.fields=std::move(defaults);
                            currentObject.clear();
                            take(";");continue;
                        }
                        if(!expect(":")||!name(base)||!expect("{"))return false;
                        std::string owner;
                        if(base=="Screen")
                        {
                            if(sawScreen)return fail("Only one Screen class is supported.");
                            owner="Screen";doc.name=className;sawScreen=true;
                        }
                        else if(base=="Behaviour")
                        {
                            if(!doc.addBehaviour(className,error))return false;
                            owner="behaviour:"+className;
                        }
                        else return fail("Only Screen and Behaviour classes are supported.");
                        while(!take("}"))if(!declaration(false,owner))return false;
                        take(";");
                    }
                    else if(!declaration(true,"Screen"))return false;
                }
                if(!sawScreen)return fail("Expected one Screen class.");
                if(!globals.empty())for(auto& g:doc.graphs)if(g.owner.rfind("behaviour:",0)==0&&g.name=="start")g.moduleOwner="Screen";
                for(const auto& id:freeFunctions)if(globals.count(id))return fail("Function and global variable have the same name: "+id+".");
                for(const auto& id:freeFunctions)if(classFields["Screen"].count(id))return fail("Standalone function and Screen field have the same name: "+id+".");
                for(const auto& method:bodies)
                {
                    graph=method.graph;at=method.body;eventArg=method.arg;eventType=method.type;locals.clear();
                    inFreeFunction=method.standalone;
                    // A standalone function has no implicit instance state. Lower it to an
                    // owner-local function graph only when its entire body is convertible.
                    currentObject=doc.graphs[graph].objectType;
                    fields=inFreeFunction?std::unordered_map<std::string,std::string>{}:classFields[doc.graphs[graph].owner];
                    if(!currentObject.empty())
                    {
                        fields.clear();const auto* decl=doc.dataType(currentObject);
                        if(!decl)return fail("Missing object declaration.");
                        for(const auto& p:decl->parameters)fields.emplace(p.name,p.type);
                    }
                    const bool ok=block({},0)&&at==method.end;
                    if(!ok)return fail("Method body could not be converted completely.");
                }
                return true;
            }
        };
        void layoutImportedGraphs(BlueprintDocument& doc)
        {
            for(auto& g:doc.graphs)
            {
                const size_t count=g.nodes.size();
                std::vector<bool> exec(count,false);
                std::vector<size_t> group(count,0),column(count,0);
                std::vector<float> height(count,72.f);
                size_t groups=0;
                for(size_t i=0;i<count;++i)
                {
                    BlueprintNodeSpec spec;
                    if(!doc.nodeSpec(g,g.nodes[i],spec))continue;
                    exec[i]=g.nodes[i].kind=="entry"||std::any_of(spec.inputs.begin(),spec.inputs.end(),
                        [](const BlueprintPin& p){return p.type=="exec";});
                    if(exec[i])group[i]=groups++;
                    height[i]=std::max(72.f,46.f+22.f*static_cast<float>(std::max(spec.inputs.size(),spec.outputs.size())));
                }
                if(!groups)continue;
                // Imported value nodes precede their consumers. Walk backwards to put
                // dependencies in columns left of their first execution consumer.
                for(size_t i=count;i-- >0;)
                {
                    if(exec[i])continue;
                    size_t first=groups,rank=1;
                    for(const auto& link:g.links)if(link.from==i&&link.to<count)
                    {
                        first=std::min(first,group[link.to]);
                        rank=std::max(rank,column[link.to]+1);
                    }
                    group[i]=first==groups?0:first;
                    column[i]=rank;
                }
                float y=60.f;
                for(size_t row=0;row<groups;++row)
                {
                    std::vector<float> offsets(count+1,0.f);
                    float tallest=0.f;
                    for(size_t i=0;i<count;++i)if(group[i]==row)
                    {
                        const size_t col=std::min(column[i],count);
                        g.nodes[i].x=360.f-252.f*static_cast<float>(col);
                        g.nodes[i].y=y+offsets[col];
                        offsets[col]+=height[i]+36.f;
                        tallest=std::max(tallest,offsets[col]);
                    }
                    y+=std::max(108.f,tallest);
                }
            }
        }
    }
    namespace
    {
        bool attachment(const BlueprintDocument::Node& n)
        {return n.kind=="attach:direct"||n.kind=="attach:behaviour"||n.kind=="level:attach";}
        bool sameIndependentBehaviour(const BlueprintDocument& a,const BlueprintDocument& b,const std::string& owner)
        {
            std::vector<const BlueprintDocument::Graph*> left,right;
            for(const auto& g:a.graphs)if(g.owner==owner)left.push_back(&g);
            for(const auto& g:b.graphs)if(g.owner==owner)right.push_back(&g);
            if(left.size()!=right.size()||left.empty())return false;
            for(const auto* x:left)
            {
                const auto found=std::find_if(right.begin(),right.end(),[&](const auto* g){return g->name==x->name;});
                if(found==right.end())return false;
                const auto& y=**found;
                if(x->kind!=y.kind||x->inlineMacro!=y.inlineMacro||x->returnType!=y.returnType||x->parameters.size()!=y.parameters.size()||
                    x->nodes.size()!=y.nodes.size()||x->links.size()!=y.links.size()||x->fields.size()!=y.fields.size())return false;
                for(size_t i=0;i<x->fields.size();++i)
                {
                    const auto& f=x->fields[i];const auto& h=y.fields[i];
                    if(f.name!=h.name||f.type!=h.type||f.initialized!=h.initialized||f.value!=h.value)return false;
                }
                for(size_t i=0;i<x->parameters.size();++i)
                    if(x->parameters[i].name!=y.parameters[i].name||x->parameters[i].type!=y.parameters[i].type||x->parameters[i].constRef!=y.parameters[i].constRef)return false;
                for(size_t i=0;i<x->nodes.size();++i)
                {
                    const auto& n=x->nodes[i];const auto& m=y.nodes[i];
                    // Do not deduplicate classes with dependencies on other Behaviours.
                    if(attachment(n)||attachment(m)||n.kind!=m.kind||n.ref!=m.ref||n.watch!=m.watch||n.values.size()!=m.values.size())return false;
                    for(size_t j=0;j<n.values.size();++j)
                        if(n.values[j].pin!=m.values[j].pin||n.values[j].value!=m.values[j].value)return false;
                }
                for(size_t i=0;i<x->links.size();++i)
                {
                    const auto& l=x->links[i];const auto& r=y.links[i];
                    if(l.from!=r.from||l.to!=r.to||l.output!=r.output||l.input!=r.input)return false;
                }
            }
            return true;
        }
    }
    bool mergeImportedBlueprintScreen(BlueprintDocument& project,BlueprintDocument screen,const std::string& owner,std::string& error)
    {
        BlueprintDocument probe;
        const auto existingScreens=project.screens();
        if(!probe.addScreen(owner,error)||std::find(existingScreens.begin(),existingScreens.end(),owner)!=existingScreens.end()||
            screen.screens()!=std::vector<std::string>{"Screen"})
        {error="Invalid or duplicate imported screen: "+owner;return false;}
        std::string verified;
        if(!screen.serialize(verified,error))return false;
        const auto existing=project.behaviours(),incoming=screen.behaviours();
        std::unordered_set<std::string> used(existing.begin(),existing.end()),skip;
        used.insert(incoming.begin(),incoming.end());
        std::unordered_map<std::string,std::string> names;
        for(const auto& name:incoming)
        {
            names[name]=name;
            if(std::find(existing.begin(),existing.end(),name)==existing.end())continue;
            if(project.moduleForOwner("behaviour:"+name).empty()&&screen.moduleForOwner("behaviour:"+name).empty()&&sameIndependentBehaviour(project,screen,"behaviour:"+name)){skip.insert(name);continue;}
            std::string prefix=owner;
            std::replace(prefix.begin(),prefix.end(),'-','_');
            for(unsigned suffix=1;;++suffix)
            {
                const auto ending="_"+std::to_string(suffix);
                const auto renamed=(prefix+"_"+name).substr(0,64-ending.size())+ending;
                if(used.insert(renamed).second){names[name]=renamed;break;}
            }
        }
        std::vector<BlueprintDocument::Graph> additions;
        for(auto& g:screen.graphs)
        {
            if(g.owner=="Screen")g.owner=owner;
            else
            {
                const auto old=g.owner.substr(10);
                if(skip.count(old))continue;
                g.owner="behaviour:"+names.at(old);
                if(!g.moduleOwner.empty())g.moduleOwner=owner;
            }
            for(auto& n:g.nodes)if(attachment(n))n.ref=names.at(n.ref);
            additions.push_back(std::move(g));
        }
        if(project.graphs.size()+additions.size()>64){error="Project exceeds 64 graph limit.";return false;}
        for(auto& g:additions)project.graphs.push_back(std::move(g));
        error.clear();return true;
    }
    bool resolveBlueprintIncludes(const std::string& source,const std::string& label,const BlueprintIncludeReader& read,std::string& expanded,std::string& error)
    {
        constexpr size_t limit=512*1024;
        std::unordered_set<std::string> active,done;
        std::string result;
        size_t total=0;
        auto portable=[](const std::string& name)
        {
            size_t start=name.rfind("asset:",0)==0?6:(name.rfind("global:",0)==0||name.rfind("shared:",0)==0||name.rfind("engine:",0)==0)?7:0;
            if(!start||name.size()>100||!name.ends_with(".as"))return false;
            while(start<name.size())
            {
                const auto slash=name.find('/',start);
                const auto part=name.substr(start,slash==std::string::npos?slash:slash-start);
                if(!blueprintAssetName(part,slash!=std::string::npos))return false;
                if(slash==std::string::npos)return true;
                start=slash+1;
            }
            return false;
        };
        std::function<bool(const std::string&,const std::string&,unsigned)> visit;
        visit=[&](const std::string& code,const std::string& file,unsigned depth)
        {
            if(depth>5||code.empty()||code.size()>limit-total||code.find('\0')!=std::string::npos)
            {error=file+": empty, binary, oversized or too-deep include tree.";return false;}
            total+=code.size();
            std::string body=code;
            if(body.rfind("\xef\xbb\xbf",0)==0)body.replace(0,3,"   ");
            size_t line=1;
            for(size_t at=0;at<body.size();++line)
            {
                const auto next=body.find('\n',at);
                const auto end=next==std::string::npos?body.size():next;
                size_t i=at;while(i<end&&(body[i]==' '||body[i]=='\t'))++i;
                if(i<end&&body[i]=='#')
                {
                    auto fail=[&](const std::string& why){error=file+":"+std::to_string(line)+": "+why;return false;};
                    if(body.compare(i,8,"#include")!=0||i+8>=end||(body[i+8]!=' '&&body[i+8]!='\t'))return fail("Unsupported preprocessor directive.");
                    i+=8;while(i<end&&(body[i]==' '||body[i]=='\t'))++i;
                    if(i>=end||body[i]!='"')return fail("Expected quoted include path.");
                    const auto close=body.find('"',++i);
                    if(close==std::string::npos||close>=end)return fail("Unclosed include path.");
                    const auto name=body.substr(i,close-i);
                    i=close+1;while(i<end&&(body[i]==' '||body[i]=='\t'||body[i]=='\r'))++i;
                    if(i<end&&body.compare(i,2,"//")!=0)return fail("Unexpected text after include.");
                    if(!portable(name))return fail("Include must be a portable asset:, shared: or engine: .as path: "+name);
                    if(active.count(name))return fail("Cyclic include: "+name);
                    if(!done.count(name))
                    {
                        if(done.size()+active.size()>=32)return fail("Include file count limit exceeded.");
                        std::string dependency;
                        if(!read||!read(name,dependency))return fail("Missing include: "+name);
                        active.insert(name);
                        if(!visit(dependency,name,depth+1))return false;
                        active.erase(name);done.insert(name);
                    }
                    std::fill(body.begin()+static_cast<std::ptrdiff_t>(at),body.begin()+static_cast<std::ptrdiff_t>(end),' ');
                }
                at=next==std::string::npos?body.size():next+1;
            }
            if(body.size()+1>limit-result.size()){error=file+": expanded source exceeds import limit.";return false;}
            result+=body;result+='\n';return true;
        };
        if(!visit(source,label,0))return false;
        expanded.swap(result);error.clear();return true;
    }
    bool importBlueprintScreen(const std::string& source,BlueprintDocument& document,std::string& error)
    {
        error.clear();std::vector<Token> tokens;
        if(!lex(source,tokens,error))return false;
        Parser parser{{},tokens,error,0,0,0,{},{},{},{},{}};
        if(!parser.parse())
        {
            if(error.empty())error="Source conversion failed.";
            if(error.rfind("Source line ",0)!=0)error="Source line "+std::to_string(parser.peek().line)+": "+error;
            return false;
        }
        layoutImportedGraphs(parser.doc);
        std::string json,generated;
        if(!parser.doc.serialize(json,error)||!compileBlueprint(parser.doc,generated,error))
        {error="Imported graph cannot be represented safely: "+error;return false;}
        BlueprintDocument candidate;
        if(!candidate.load(json.data(),json.size(),error))return false;
        candidate.markRecovered();document=std::move(candidate);error.clear();return true;
    }
}
