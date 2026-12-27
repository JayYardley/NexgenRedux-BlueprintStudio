#include "ui/text_look.h"
#include "ui/screen_rules.h"
#include "ui/meter.h"
#include "tools/blueprint/native_document.h"
#include "scene/sky.h"
#include "tools/blueprint/pose_graph_asset.h"
#include "tools/blueprint/pose_state_machine.h"
#include "tools/blueprint/studio_script_objects.h"
#include "script/breakpoint_condition.h"
#include "ui/grid_slot.h"
#include "ui/navigation_rule.h"
#include "ui/scale_box.h"
#include "base/json_tree.h"
#include "base/baked_geometry.h"
#include "base/baked_indirect.h"
#include "base/baked_shadow.h"
#include "base/json_value.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace nx
{
    namespace
    {
        struct Row {const char* id;const char* title;const char* category;const char* inputs;const char* outputs;
            const char* call="";const char* property="";const char* member="";const char* pure="";const char* result="";const char* hasOut="";const char* arguments="";const char* defaults="";};
        struct EnumRow {const char* type;const char* value;};
        constexpr EnumRow enumRows[]={
#include "tools/blueprint/native_enums.inc"
        };
        constexpr Row rows[]={
            {"entry","Event entry","Flow","","then:exec"},
            {"branch","Branch","Flow","in:exec|condition:bool","true:exec|false:exec|then:exec"},
            {"literal:string","String","Values","","value:string"},
            {"literal:bool","Boolean","Values","","value:bool"},
            {"literal:int","Integer","Values","","value:int"},
            {"literal:float","Float","Values","","value:float"},
            {"literal:uint","Unsigned integer","Values","","value:uint"},
            {"literal:int64","Integer (64-bit)","Values","","value:int64"},
            {"literal:uint64","Unsigned integer (64-bit)","Values","","value:uint64"},
            {"literal:double","Double","Values","","value:double"},
            {"make:Vec2","Make Vec2","Values","x:float|y:float","result:Vec2"},
            {"curve:cubic","Create cubic Bezier curve","Curve / Visual","in:exec|p0:Vec2|p1:Vec2|p2:Vec2|p3:Vec2","then:exec|result:Curve@","bp_curve_cubic","","","","Curve@","","in:p0|in:p1|in:p2|in:p3","p0:Vec2(140,480)|p1:Vec2(400,40)|p2:Vec2(880,40)|p3:Vec2(1140,480)"},
            {"vec2:x","Get X (Vec2)","Math / Vector","target:Vec2","result:float","get_x","get","member","pure","float"},
            {"vec2:y","Get Y (Vec2)","Math / Vector","target:Vec2","result:float","get_y","get","member","pure","float"},
            {"vec3:x","Get X (Vec3)","Math / Vector","target:Vec3","result:float","get_x","get","member","pure","float"},
            {"vec3:y","Get Y (Vec3)","Math / Vector","target:Vec3","result:float","get_y","get","member","pure","float"},
            {"vec3:z","Get Z (Vec3)","Math / Vector","target:Vec3","result:float","get_z","get","member","pure","float"},
            {"vec3:length","Length (Vec3)","Math / Vector","target:Vec3","result:float","length","","member","pure","float","","",""},
            {"vec3:lengthSquared","Length squared (Vec3)","Math / Vector","target:Vec3","result:float","lengthSquared","","member","pure","float","","",""},
            {"vec3:normalized","Normalize (Vec3)","Math / Vector","target:Vec3","result:Vec3","normalized","","member","pure","Vec3","","",""},
            {"vec3:dot","Dot product (Vec3)","Math / Vector","target:Vec3|other:Vec3","result:float","dot","","member","pure","float","","in:other",""},
            {"vec3:cross","Cross product (Vec3)","Math / Vector","target:Vec3|other:Vec3","result:Vec3","cross","","member","pure","Vec3","","in:other",""},
            {"vec3:distance","Distance (Vec3)","Math / Vector","target:Vec3|other:Vec3","result:float","distance","","member","pure","float","","in:other",""},
            {"vec3:lerp","Interpolate (Vec3)","Math / Vector","target:Vec3|to:Vec3|t:float","result:Vec3","lerp","","member","pure","Vec3","","in:to|in:t",""},
            {"vec3:moveTowards","Move towards (Vec3)","Math / Vector","target:Vec3|to:Vec3|most:float","result:Vec3","moveTowards","","member","pure","Vec3","","in:to|in:most",""},
            {"vec3:reflect","Reflect (Vec3)","Math / Vector","target:Vec3|normal:Vec3","result:Vec3","reflect","","member","pure","Vec3","","in:normal",""},
            {"make:Vec3","Make Vec3","Values","x:float|y:float|z:float","result:Vec3"},
            {"make:Quat","Make Quaternion (XYZW)","Math / Quaternion","x:float|y:float|z:float|w:float","result:Quat","","","","pure","Quat","","","x:float(0)|y:float(0)|z:float(0)|w:float(1)"},
            {"quat:from-euler","Quaternion from Euler degrees","Math / Quaternion","angles:Vec3","result:Quat","Quat","","","pure","Quat","","in:angles","angles:Vec3()"},
            {"quat:axis-angle","Quaternion from axis and degrees","Math / Quaternion","axis:Vec3|degrees:float","result:Quat","Quat","","","pure","Quat","","in:axis|in:degrees","axis:Vec3(0,1,0)|degrees:float(0)"},
            {"quat:normalized","Normalize quaternion","Math / Quaternion","target:Quat","result:Quat","normalized","","member","pure","Quat"},
            {"quat:inverse","Inverse quaternion","Math / Quaternion","target:Quat","result:Quat","inverse","","member","pure","Quat"},
            {"quat:slerp","Spherical quaternion interpolation","Math / Quaternion","target:Quat|to:Quat|t:float","result:Quat","slerp","","member","pure","Quat","","in:to|in:t","t:float(0.5)"},
            {"quat:angles","Quaternion to Euler degrees","Math / Quaternion","target:Quat","result:Vec3","angles","","member","pure","Vec3"},
            {"quat:forward","Quaternion forward vector","Math / Quaternion","target:Quat","result:Vec3","forward","","member","pure","Vec3"},
            {"quat:up","Quaternion up vector","Math / Quaternion","target:Quat","result:Vec3","up","","member","pure","Vec3"},
            {"quat:right","Quaternion right vector","Math / Quaternion","target:Quat","result:Vec3","right","","member","pure","Vec3"},
            {"quat:angle-to","Angle between quaternions","Math / Quaternion","target:Quat|other:Quat","result:float","angleTo","","member","pure","float","","in:other"},
            {"pose-state:parameter","Set animation parameter","Animation / State Machine","in:exec|target:Entity@|parameter:uint|value:float","then:exec|result:bool","poseParameter","","member","","bool","","in:parameter|in:value","parameter:uint(0)|value:float(0)"},
            {"pose-state:parameter-name","Set named animation parameter","Animation / State Machine","in:exec|target:Entity@|name:string|value:float","then:exec|result:bool","poseParameterNamed","","member","","bool","","in:name|in:value","value:float(0)"},
            {"pose-state:restart-clip","Restart animation clip player","Animation / State Machine","in:exec|target:Entity@|nodeId:string","then:exec|result:bool","restartPoseClip","","member","","bool","","in:nodeId",""},
            {"pose-state:ik-target","Set animation IK target","Animation / State Machine","in:exec|target:Entity@|nodeId:string|goal:Vec3|pole:Vec3","then:exec|result:bool","poseIKTarget","","member","","bool","","in:nodeId|in:goal|in:pole","goal:Vec3(1,0,0)|pole:Vec3(0,1,0)"},
            {"pose-state:ik-world-target","Set animation IK world target","Animation / State Machine","in:exec|target:Entity@|nodeId:string|goal:Vec3|pole:Vec3","then:exec|result:bool","poseIKWorldTarget","","member","","bool","","in:nodeId|in:goal|in:pole","goal:Vec3(1,0,0)|pole:Vec3(0,1,0)"},
            {"pose-state:ik-ground","Probe animation IK ground","Animation / State Machine","in:exec|target:Entity@|nodeId:string|center:Vec3|pole:Vec3|above:float|below:float|offset:float|minUp:float|groups:uint","then:exec|result:bool","poseIKGround","","member","","bool","","in:nodeId|in:center|in:pole|in:above|in:below|in:offset|in:minUp|in:groups","center:Vec3(0,0,0)|pole:Vec3(0,0,1)|above:float(0.5)|below:float(1)|offset:float(0.05)|minUp:float(0.5)|groups:uint(65535)"},
            {"pose-state:ik-auto-ground","Plant animation IK foot","Animation / State Machine","in:exec|target:Entity@|nodeId:string|contact:bool|above:float|below:float|offset:float|minUp:float|groups:uint","then:exec|result:bool","poseIKAutoGround","","member","","bool","","in:nodeId|in:contact|in:above|in:below|in:offset|in:minUp|in:groups","contact:bool(true)|above:float(0.5)|below:float(1)|offset:float(0.05)|minUp:float(0.5)|groups:uint(65535)"},
            {"pose-state:ik-lock-ground","Lock animation IK foot","Animation / State Machine","in:exec|target:Entity@|nodeId:string|contact:bool|above:float|below:float|offset:float|minUp:float|groups:uint|maxDrift:float|seconds:float|blendSeconds:float","then:exec|result:bool","poseIKLockGround","","member","","bool","","in:nodeId|in:contact|in:above|in:below|in:offset|in:minUp|in:groups|in:maxDrift|in:seconds|in:blendSeconds","contact:bool(true)|above:float(0.5)|below:float(1)|offset:float(0.05)|minUp:float(0.5)|groups:uint(65535)|maxDrift:float(0.5)|seconds:float(0.016667)|blendSeconds:float(0.1)"},
            {"pose-state:ik-pelvis","Compensate animation IK pelvis","Animation / State Machine","in:exec|target:Entity@|bone:string|maxDrop:float|seconds:float|response:float","then:exec|result:bool","posePelvis","","member","","bool","","in:bone|in:maxDrop|in:seconds|in:response","bone:string(Pelvis)|maxDrop:float(0.3)|seconds:float(0.016667)|response:float(0.1)"},
            {"pose-state:ik-align","Align animation IK foot to ground","Animation / State Machine","in:exec|target:Entity@|nodeId:string|soleAxis:Vec3|influence:float|maxAngle:float","then:exec|result:bool","poseIKAlignment","","member","","bool","","in:nodeId|in:soleAxis|in:influence|in:maxAngle","soleAxis:Vec3(0,1,0)|influence:float(1)|maxAngle:float(45)"},
            {"pose-state:ik-smoothing","Smooth animation IK ground","Animation / State Machine","in:exec|target:Entity@|nodeId:string|heightResponse:float|normalResponse:float|maxLag:float","then:exec|result:bool","poseIKGroundSmoothing","","member","","bool","","in:nodeId|in:heightResponse|in:normalResponse|in:maxLag","heightResponse:float(0.1)|normalResponse:float(0.1)|maxLag:float(0.1)"},
            {"pose-state:ik-auto-contact","Detect and lock animation IK foot","Animation / State Machine","in:exec|target:Entity@|nodeId:string|enabled:bool|above:float|below:float|offset:float|minUp:float|groups:uint|maxDrift:float|seconds:float|blendSeconds:float|plantClearance:float|releaseClearance:float","then:exec|result:bool","poseIKAutoContact","","member","","bool","","in:nodeId|in:enabled|in:above|in:below|in:offset|in:minUp|in:groups|in:maxDrift|in:seconds|in:blendSeconds|in:plantClearance|in:releaseClearance","enabled:bool(true)|above:float(0.5)|below:float(1)|offset:float(0.05)|minUp:float(0.5)|groups:uint(65535)|maxDrift:float(0.5)|seconds:float(0.016667)|blendSeconds:float(0.1)|plantClearance:float(0.08)|releaseClearance:float(0.18)"},
            {"pose-state:request","Request animation state","Animation / State Machine","in:exec|target:Entity@|state:string","then:exec|result:bool","requestPoseState","","member","","bool","","in:state",""},
            {"pose-state:active","Get active animation state","Animation / State Machine","target:Entity@","result:string","get_poseState","get","member","pure","string"},
            {"pose-state:phase","Get animation state phase","Animation / State Machine","target:Entity@","result:float","get_posePhase","get","member","pure","float"},
            {"pose-state:transitioning","Is animation crossfading","Animation / State Machine","target:Entity@","result:bool","get_poseTransitioning","get","member","pure","bool"},
            {"make:Color","Make Color","Values","r:float|g:float|b:float|a:float","result:Color"},
            {"constant:color:White","White (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"constant:color:Black","Black (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"constant:color:Red","Red (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"constant:color:Orange","Orange (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"constant:color:Yellow","Yellow (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"constant:color:Green","Green (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"constant:color:Blue","Blue (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"constant:color:Purple","Purple (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"constant:color:Gray","Gray (Color)","Values / Colors","","result:Color","","","","pure","Color"},
            {"audio:wave","Oscillator (phase in cycles)","Audio / Synthesis","phase:float|shape:uint","result:float","bp_audio_wave","","","pure","float","","in:phase|in:shape","phase:float(0)|shape:uint(0)"},
            {"audio:render-tone","Render tone / pitch sweep block","Audio / Synthesis","in:exec|samples:Samples@|start:uint|frames:uint|phase:float|shape:uint|frequency:float|endFrequency:float|gain:float|attack:float|release:float","then:exec|nextPhase:float|result:uint","bp_audio_render","","","","uint","out","in:samples|in:start|in:frames|in:phase|in:shape|in:frequency|in:endFrequency|in:gain|in:attack|in:release|out:nextPhase","start:uint(0)|frames:uint(4096)|phase:float(0)|shape:uint(0)|frequency:float(440)|endFrequency:float(440)|gain:float(0.5)|attack:float(0.01)|release:float(0.05)"},
            {"audio:stream-tone","Fill stream oscillator block","Audio / Synthesis","in:exec|stream:AudioStream@|scratch:array<float>@|frames:uint|phase:float|shape:uint|frequency:float|gain:float","then:exec|nextPhase:float|result:uint","bp_audio_stream","","","","uint","out","in:stream|in:scratch|in:frames|in:phase|in:shape|in:frequency|in:gain|out:nextPhase","frames:uint(2048)|phase:float(0)|shape:uint(0)|frequency:float(440)|gain:float(0.5)"},
            {"audio:render-channel","Render oscillator channel / ADSR block","Audio / Synthesis","in:exec|samples:Samples@|start:uint|frames:uint|channel:uint|shape:uint|frequency:float|endFrequency:float|gain:float|attack:float|decay:float|sustain:float|release:float","then:exec|result:uint","bp_audio_render_channel","","","","uint","","in:samples|in:start|in:frames|in:channel|in:shape|in:frequency|in:endFrequency|in:gain|in:attack|in:decay|in:sustain|in:release","start:uint(0)|frames:uint(4096)|channel:uint(0)|shape:uint(0)|frequency:float(440)|endFrequency:float(440)|gain:float(0.5)|attack:float(0.04)|decay:float(0.15)|sustain:float(0.65)|release:float(0.25)"},
            {"audio:stream-stereo","Fill stream / dual oscillator block","Audio / Synthesis","in:exec|stream:AudioStream@|scratch:array<float>@|frames:uint|phase:float|rightPhase:float|shape:uint|rightShape:uint|frequency:float|rightFrequency:float|gain:float|rightGain:float","then:exec|nextPhase:float|nextRightPhase:float|result:uint","bp_audio_stream_stereo","","","","uint","out","in:stream|in:scratch|in:frames|in:phase|in:rightPhase|in:shape|in:rightShape|in:frequency|in:rightFrequency|in:gain|in:rightGain|out:nextPhase|out:nextRightPhase","frames:uint(4096)|phase:float(0)|rightPhase:float(0)|shape:uint(0)|rightShape:uint(0)|frequency:float(440)|rightFrequency:float(440)|gain:float(0.5)|rightGain:float(0.5)"},
            {"audio:gain","Apply sample gain block","Audio / Synthesis","in:exec|samples:Samples@|start:uint|frames:uint|gain:float","then:exec|result:uint","bp_audio_gain","","","","uint","","in:samples|in:start|in:frames|in:gain","start:uint(0)|frames:uint(4096)|gain:float(1)"},
            {"audio:reverse","Reverse sample region (max 4096 frames)","Audio / Synthesis","in:exec|samples:Samples@|start:uint|frames:uint","then:exec|result:uint","bp_audio_reverse","","","","uint","","in:samples|in:start|in:frames","start:uint(0)|frames:uint(4096)"},
            {"audio:normalize","Normalize sample region (max 4096 frames)","Audio / Synthesis","in:exec|samples:Samples@|start:uint|frames:uint|peak:float","then:exec|result:uint","bp_audio_normalize","","","","uint","","in:samples|in:start|in:frames|in:peak","start:uint(0)|frames:uint(4096)|peak:float(0.9)"},
            {"string:format-int","Format integer","String","value:int64|options:string|width:uint","result:string","formatInt","","","pure","string","","in:value|in:options|in:width","options:\"\"|width:uint(0)"},
            {"space:drawn-at","Drawn at detail level","Space / Rendering","level:uint","result:uint","Space::drawnAt","","","pure","uint","","in:level"},
            {"space:terrain-height","Terrain height at X/Z","Space / Terrain","x:float|z:float","result:float","Space::height","","","pure","float","","in:x|in:z"},
            {"space:sourced-land","Endless terrain from functions","Space / Terrain","in:exec|heightFunction:string|colorFunction:string|spacing:float|reach:uint","then:exec","","","","","void","","","heightFunction:\"Height\"|colorFunction:\"\"|spacing:float(2)|reach:uint(2)"},
            {"space:sourced-region","Endless terrain from region callback","Space / Terrain","in:exec|regionFunction:string|colors:bool|spacing:float|reach:uint","then:exec","","","","","void","","","regionFunction:\"FillRegion\"|colors:false|spacing:float(2)|reach:uint(2)"},
            {"terrain:write-height","Write region height sample","Space / Terrain","in:exec|target:array<float>@|index:uint|value:float","then:exec","bp_terrain_write_height","","","","void","","in:target|in:index|in:value","index:uint(0)|value:float(0)"},
            {"terrain:write-color","Write region color sample","Space / Terrain","in:exec|target:array<Color>@|index:uint|value:Color","then:exec","bp_terrain_write_color","","","","void","","in:target|in:index|in:value","index:uint(0)|value:White"},
            {"terrain:read-height","Read region height sample","Space / Terrain","target:array<float>@|index:uint","result:float","bp_terrain_read_height","","","pure","float","","in:target|in:index","index:uint(0)"},
            {"terrain:read-color","Read region color sample","Space / Terrain","target:array<Color>@|index:uint","result:Color","bp_terrain_read_color","","","pure","Color","","in:target|in:index","index:uint(0)"},
            {"animation:blend-two","Play two-clip animation blend","Animation / Model","in:exec|actor:Entity@|clipA:string|clipB:string|weight:float|change:float","then:exec|result:bool","bp_animation_blend_two","","","","bool","","in:actor|in:clipA|in:clipB|in:weight|in:change","weight:float(0.5)|change:float(0.25)"},
            {"animation:blend-three","Play three-clip animation blend","Animation / Model","in:exec|actor:Entity@|clipA:string|middle:string|clipB:string|weight:float|change:float","then:exec|result:bool","bp_animation_blend_three","","","","bool","","in:actor|in:clipA|in:middle|in:clipB|in:weight|in:change","weight:float(0.5)|change:float(0.25)"},
            {"animation:blend-valid","Validate 1D blend points","Animation / Model","names:array<string>@|points:array<float>@","result:bool","bp_animation_blend_valid","","","pure","bool","","in:names|in:points",""},
            {"animation:blend-space","Play 1D animation blend space","Animation / Model","in:exec|actor:Entity@|names:array<string>@|points:array<float>@|weight:float|change:float","then:exec|result:bool","bp_animation_blend_space","","","","bool","","in:actor|in:names|in:points|in:weight|in:change","weight:float(0.5)|change:float(0.25)"},
            {"animation:morph-phase","Advance morph curve phase","Animation / Model","phase:float|dt:float|duration:float|playing:bool|loop:bool","result:float","bp_morph_phase","","","pure","float","","in:phase|in:dt|in:duration|in:playing|in:loop","phase:float(0)|dt:float(0)|duration:float(1)|playing:true|loop:true"},
            {"animation:morph-curve","Apply morph weight curve","Animation / Model","in:exec|actor:Entity@|name:string|keys:array<Vec2>@|phase:float|enabled:bool","then:exec|result:bool","bp_animation_morph_curve","","","","bool","","in:actor|in:name|in:keys|in:phase|in:enabled","phase:float(0)|enabled:true"},
            {"animation:state-two","Apply two-state animation transition","Animation / Model","in:exec|actor:Entity@|clipA:string|clipB:string|stateB:bool|applied:int|loop:bool|change:float","then:exec|result:int","bp_animation_state_two","","","","int","","in:actor|in:clipA|in:clipB|in:stateB|in:applied|in:loop|in:change","stateB:false|applied:int(-1)|loop:true|change:float(0.25)"},
            {"animation:state-named","Apply named animation state","Animation / Model","in:exec|actor:Entity@|desired:string|applied:string|loop:bool|change:float","then:exec|result:string","bp_animation_state_named","","","","string","","in:actor|in:desired|in:applied|in:loop|in:change","applied:\"\"|loop:true|change:float(0.25)"},
            {"effect:rotation","Set shader rotation (degrees)","Space / Rendering","in:exec|effect:Effect@|index:uint|angles:Vec3","then:exec","bp_effect_rotation","","","","void","","in:effect|in:index|in:angles","index:uint(0)|angles:Vec3()"},
            {"effect:rotation-quat","Set shader quaternion rotation","Space / Rendering","in:exec|effect:Effect@|index:uint|rotation:Quat","then:exec","bp_effect_rotation_quat","","","","void","","in:effect|in:index|in:rotation","index:uint(0)|rotation:Quat()"},
            {"space:add-copy","Add mesh copy (Euler degrees)","Space / Instancing","in:exec|actor:Entity@|place:Vec3|angles:Vec3|size:Vec3|tint:Color","then:exec|result:int","bp_add_copy","","","","int","","in:actor|in:place|in:angles|in:size|in:tint","place:Vec3()|angles:Vec3()|size:Vec3(1,1,1)|tint:White"},
            {"space:add-copy-quat","Add mesh copy (quaternion)","Space / Instancing","in:exec|actor:Entity@|place:Vec3|rotation:Quat|size:Vec3|tint:Color","then:exec|result:int","bp_add_copy_quat","","","","int","","in:actor|in:place|in:rotation|in:size|in:tint","place:Vec3()|rotation:Quat()|size:Vec3(1,1,1)|tint:White"},
            {"space:set-copy","Update mesh copy (Euler degrees)","Space / Instancing","in:exec|actor:Entity@|index:uint|place:Vec3|angles:Vec3|size:Vec3|tint:Color","then:exec","bp_set_copy","","","","void","","in:actor|in:index|in:place|in:angles|in:size|in:tint","index:uint(0)|place:Vec3()|angles:Vec3()|size:Vec3(1,1,1)|tint:White"},
            {"space:set-copy-quat","Update mesh copy (quaternion)","Space / Instancing","in:exec|actor:Entity@|index:uint|place:Vec3|rotation:Quat|size:Vec3|tint:Color","then:exec","bp_set_copy_quat","","","","void","","in:actor|in:index|in:place|in:rotation|in:size|in:tint","index:uint(0)|place:Vec3()|rotation:Quat()|size:Vec3(1,1,1)|tint:White"},
            {"math:sin","Sine (radians)","Math","a:float","result:float","sin","","","pure","float","","in:a"},
            {"math:cos","Cosine (radians)","Math","a:float","result:float","cos","","","pure","float","","in:a"},
            {"math:abs","Absolute value","Math","a:float","result:float","abs","","","pure","float","","in:a"},
            {"math:sqrt","Square root","Math","a:float","result:float","sqrt","","","pure","float","","in:a"},
            {"math:floor","Floor (round down)","Math","a:float","result:float","floor","","","pure","float","","in:a"},
            {"math:ceil","Ceiling (round up)","Math","a:float","result:float","ceil","","","pure","float","","in:a"},
            {"math:fraction","Fraction (after the point)","Math","a:float","result:float","fraction","","","pure","float","","in:a"},
            {"math:tan","Tangent (radians)","Math","a:float","result:float","tan","","","pure","float","","in:a"},
            {"math:asin","Arc sine (radians)","Math","a:float","result:float","asin","","","pure","float","","in:a"},
            {"math:acos","Arc cosine (radians)","Math","a:float","result:float","acos","","","pure","float","","in:a"},
            {"math:atan","Arc tangent (radians)","Math","a:float","result:float","atan","","","pure","float","","in:a"},
            {"math:log","Natural logarithm","Math","a:float","result:float","log","","","pure","float","","in:a"},
            {"math:log10","Base 10 logarithm","Math","a:float","result:float","log10","","","pure","float","","in:a"},
            {"math:pow","Power","Math","base:float|exponent:float","result:float","pow","","","pure","float","","in:base|in:exponent","base:float(0)|exponent:float(2)"},
            {"math:atan2","Angle of (y, x) (radians)","Math","y:float|x:float","result:float","atan2","","","pure","float","","in:y|in:x","y:float(0)|x:float(1)"},
            {"debug:print","Print to log","Debug","in:exec|text:string","then:exec","print","","","","void","","in:text","text:\"\""},
            {"string:from-float","Number to text","String","value:double|options:string|width:uint|precision:uint","result:string","formatFloat","","","pure","string","","in:value|in:options|in:width|in:precision","options:\"\"|width:uint(0)|precision:uint(2)"},
            {"string:length","Text length","String","target:string","result:uint","length","","member","pure","uint","",""},
            {"string:substring","Part of text","String","target:string|start:uint|count:int","result:string","substr","","member","pure","string","","in:start|in:count","start:uint(0)|count:-1"},
            {"string:find","Find in text (-1 if missing)","String","target:string|find:string|start:uint","result:int","findFirst","","member","pure","int","","in:find|in:start","start:uint(0)"},
            {"string:to-int","Text to whole number","String","text:string","result:int64","parseInt","","","pure","int64","","in:text"},
            {"string:to-float","Text to number","String","text:string","result:double","parseFloat","","","pure","double","","in:text"},
            {"time:delay","Delay","Time / Async","in:exec|cancel:exec|seconds:float","completed:exec","","","","","void","","","seconds:float(1)"},
            {"time:retrigger-delay","Retriggerable Delay","Time / Async","in:exec|cancel:exec|seconds:float","completed:exec","","","","","void","","","seconds:float(1)"},
            {"time:cancel-all","Cancel all pending timers","Time / Async","in:exec","then:exec"},
            {"time:timer","Set Timer","Time / Async","in:exec|cancel:exec|seconds:float|loop:bool","completed:exec|then:exec","","","","","void","","","seconds:float(1)|loop:true"},
            {"time:timeline","Timeline (0 to 1)","Time / Animation","in:exec|dt:float|duration:float|loop:bool|reset:bool","then:exec|progress:float|elapsed:float|finished:bool","","","","","void","","","dt:dt|duration:float(1)|loop:false|reset:false"},
            {"player:yaw","Accumulate look yaw","Actors / Character","yaw:float|mouse:Vec2|pad:Vec2|dt:float|mouseSensitivity:float|padSpeed:float","result:float","bp_player_yaw","","","pure","float","","in:yaw|in:mouse|in:pad|in:dt|in:mouseSensitivity|in:padSpeed","mouseSensitivity:float(0.2)|padSpeed:float(130)"},
            {"player:pitch","Accumulate clamped look pitch","Actors / Character","pitch:float|mouse:Vec2|pad:Vec2|dt:float|mouseSensitivity:float|padSpeed:float","result:float","bp_player_pitch","","","pure","float","","in:pitch|in:mouse|in:pad|in:dt|in:mouseSensitivity|in:padSpeed","mouseSensitivity:float(0.2)|padSpeed:float(100)"},
            {"player:motion","Camera-relative walker motion","Actors / Character","motion:Vec3|move:Vec2|yaw:float|dt:float|grounded:bool|jump:bool|speed:float|jumpSpeed:float|groundGrip:float|airGrip:float","result:Vec3","bp_player_motion","","","pure","Vec3","","in:motion|in:move|in:yaw|in:dt|in:grounded|in:jump|in:speed|in:jumpSpeed|in:groundGrip|in:airGrip","speed:float(4.6)|jumpSpeed:float(6.4)|groundGrip:float(14)|airGrip:float(4)"},
            {"player:eye","Eye position above feet","Actors / Character","feet:Vec3|height:float","result:Vec3","bp_player_eye","","","pure","Vec3","","in:feet|in:height","height:float(1.55)"},
            {"player:target","Look target from yaw and pitch","Actors / Character","eye:Vec3|yaw:float|pitch:float","result:Vec3","bp_player_target","","","pure","Vec3","","in:eye|in:yaw|in:pitch",""},
            {"player:chase-camera","Third person camera offset","Actors / Character","pivot:Vec3|yaw:float|pitch:float|distance:float","result:Vec3","bp_player_chase_camera","","","pure","Vec3","","in:pivot|in:yaw|in:pitch|in:distance","distance:float(5)"},
            {"player:flight-position","Flight position from input","Actors / Character","place:Vec3|move:Vec2|yaw:float|pitch:float|speed:float|dt:float","result:Vec3","bp_player_flight_position","","","pure","Vec3","","in:place|in:move|in:yaw|in:pitch|in:speed|in:dt","speed:float(8)"},
            {"player:ball-impulse","Rolling ball drive impulse","Actors / Character","move:Vec2|strength:float|dt:float","result:Vec3","bp_player_ball_impulse","","","pure","Vec3","","in:move|in:strength|in:dt","strength:float(18)"},
            {"player:angles","Character facing from yaw","Actors / Character","yaw:float|modelYawOffset:float","result:Vec3","bp_player_angles","","","pure","Vec3","","in:yaw|in:modelYawOffset","modelYawOffset:float(0)"},
            {"camera:orbit-timed","Orbit camera around entity (timed)","Space / Camera","in:exec|name:string|radius:float|height:float|duration:float|turns:float|angle:float|loop:bool|reset:bool|dt:float","then:exec|progress:float|elapsed:float|finished:bool|found:bool","","","","","void","","","name:\"Target\"|radius:float(6)|height:float(2)|duration:float(8)|turns:float(1)|angle:float(60)|loop:false|reset:false|dt:dt"},
            {"camera:sequence","Camera Sequence (Sequencer)","Space / Camera","in:exec|play:bool|stop:bool|dt:float|anchor:string|asset:string|keys:string","then:exec|active:bool|finished:bool|elapsed:float|found:bool","","","","","void","","","play:false|stop:false|dt:dt|anchor:\"\"|asset:\"\"|keys:\"0,0,2,8,0,1,0,60,0;3,5,3,5,0,1,0,50,0;6,0,2,4,0,1,0,60,0\""},
            {"camera:activate-actor","Activate actor camera","Space / Camera","in:exec|actor:Entity@|component:string","then:exec|result:bool","Space::activateActorCamera","","","","bool","","in:actor|in:component","component:\"\""},
            {"actor:component","Get actor component","Space / Blueprint Classes","actor:Entity@|component:string","result:Entity@","Space::actorComponent","","","pure","Entity@","","in:actor|in:component"},
            {"actor:same","Equal (Entity)","Actors / References","a:Entity@|b:Entity@","result:bool","","","","pure","bool"},
            {"player:launch-motion","Add launch velocity","Actors / Character","motion:Vec3|velocity:Vec3","result:Vec3","bp_player_launch_motion","","","pure","Vec3","","in:motion|in:velocity"},
            {"actor:valid","Is valid entity","Space / Blueprint Classes","entity:Entity@","result:bool","Space::validEntity","","","pure","bool","","in:entity"},
            {"render:space","Render 3D scene","Space / Rendering","in:exec","then:exec"},
            {"ui:widget","Get widget","Ui / Designer","id:string","widget:Widget@","","","","pure","Widget@"},
            {"ui:load-asset","Load linked widget page","Ui / Designer","in:exec|id:string","then:exec"},
            {"ui:element","Get designer element in instance","Ui / Designer","instance:Widget@|id:string","result:Widget@","","","","pure","Widget@"},
            {"actor:spawn-asset","Spawn linked actor","Space / Blueprint Classes","in:exec|id:string|place:Vec3|instanceName:string|rotationOverride:string|sizeOverride:string|collisionOverride:string","then:exec|result:Entity@","","","","","Entity@","","","place:Vec3(0, 0, 0)|instanceName:\"\"|rotationOverride:\"\"|sizeOverride:\"\"|collisionOverride:\"\""},
            {"math:orbit-position","Orbit position (turns)","Math / Camera","center:Vec3|radius:float|height:float|turns:float","result:Vec3","","","","pure","Vec3","","","center:Vec3(0, 0, 0)|radius:float(6)|height:float(2)|turns:float(0)"},
            {"spawn:box","Spawn 3D box","Space / Primitives","in:exec|name:string|place:Vec3|size:Vec3|color:Color","then:exec|result:Entity@","","","","","Entity@","","","name:\"Box\"|place:Vec3(0, 0.5, 0)|size:Vec3(1, 1, 1)|color:Color(0.92, 0.35, 0.12, 1)"},
            {"spawn:plane","Spawn 3D floor plane","Space / Primitives","in:exec|name:string|place:Vec3|size:Vec3|color:Color","then:exec|result:Entity@","","","","","Entity@","","","name:\"Floor\"|place:Vec3(0, 0, 0)|size:Vec3(20, 1, 20)|color:Color(0.4, 0.46, 0.52, 1)"},
            {"event:delta","Delta time","Events","","value:float"},
            {"event:canvas","Canvas","Events","","value:Canvas@"},
            {"event:entity","Owning entity","Events","","value:Entity@"},
            {"event:other","Collision partner","Events","","value:Entity@"},
            {"event:levelName","Level event name","Events","","value:string"},
            {"event:levelWho","Trigger visitor","Events","","value:Entity@"},
            {"event:levelWhat","Agent event","Events","","value:string"},
            {"level:attach","Attach behaviour to named level entity","Level","in:exec|name:string","then:exec|result:bool"},
            {"attach:behaviour","Attach behaviour","Behaviours","in:exec|target:Entity@","then:exec|result:bool"},
            {"attach:direct","Attach behaviour (direct)","Behaviours","in:exec|target:Entity@","then:exec"},
            {"global:get:bool","Get bool global","Module variables","","value:bool"},
            {"global:set:bool","Set bool global","Module variables","in:exec|value:bool","then:exec"},
            {"global:get:int","Get int global","Module variables","","value:int"},
            {"global:set:int","Set int global","Module variables","in:exec|value:int","then:exec"},
            {"global:get:uint","Get uint global","Module variables","","value:uint"},
            {"global:set:uint","Set uint global","Module variables","in:exec|value:uint","then:exec"},
            {"global:get:int64","Get int64 global","Module variables","","value:int64"},
            {"global:set:int64","Set int64 global","Module variables","in:exec|value:int64","then:exec"},
            {"global:get:uint64","Get uint64 global","Module variables","","value:uint64"},
            {"global:set:uint64","Set uint64 global","Module variables","in:exec|value:uint64","then:exec"},
            {"global:get:float","Get float global","Module variables","","value:float"},
            {"global:set:float","Set float global","Module variables","in:exec|value:float","then:exec"},
            {"global:get:double","Get double global","Module variables","","value:double"},
            {"global:set:double","Set double global","Module variables","in:exec|value:double","then:exec"},
            {"global:get:string","Get string global","Module variables","","value:string"},
            {"global:set:string","Set string global","Module variables","in:exec|value:string","then:exec"},
            {"global:get:Quat","Get quaternion global","Module variables","","value:Quat"},
            {"global:set:Quat","Set quaternion global","Module variables","in:exec|value:Quat","then:exec"},
            {"var:get:bool","Get bool variable","Variables","","value:bool"},
            {"var:set:bool","Set bool variable","Variables","in:exec|value:bool","then:exec"},
            {"var:get:int","Get int variable","Variables","","value:int"},
            {"var:set:int","Set int variable","Variables","in:exec|value:int","then:exec"},
            {"var:get:uint","Get uint variable","Variables","","value:uint"},
            {"var:set:uint","Set uint variable","Variables","in:exec|value:uint","then:exec"},
            {"var:get:int64","Get int64 variable","Variables","","value:int64"},
            {"var:set:int64","Set int64 variable","Variables","in:exec|value:int64","then:exec"},
            {"var:get:uint64","Get uint64 variable","Variables","","value:uint64"},
            {"var:set:uint64","Set uint64 variable","Variables","in:exec|value:uint64","then:exec"},
            {"var:get:float","Get float variable","Variables","","value:float"},
            {"var:set:float","Set float variable","Variables","in:exec|value:float","then:exec"},
            {"var:get:double","Get double variable","Variables","","value:double"},
            {"var:set:double","Set double variable","Variables","in:exec|value:double","then:exec"},
            {"var:get:string","Get string variable","Variables","","value:string"},
            {"var:set:string","Set string variable","Variables","in:exec|value:string","then:exec"},
            {"var:get:Vec2","Get Vec2 variable","Variables","","value:Vec2"},
            {"var:set:Vec2","Set Vec2 variable","Variables","in:exec|value:Vec2","then:exec"},
            {"var:get:Vec3","Get Vec3 variable","Variables","","value:Vec3"},
            {"var:set:Vec3","Set Vec3 variable","Variables","in:exec|value:Vec3","then:exec"},
            {"var:get:Color","Get Color variable","Variables","","value:Color"},
            {"var:set:Color","Set Color variable","Variables","in:exec|value:Color","then:exec"},
            {"var:get:Quat","Get quaternion variable","Variables","","value:Quat"},
            {"var:set:Quat","Set quaternion variable","Variables","in:exec|value:Quat","then:exec"},
            {"create:pixels","Create pixels","Pixels","in:exec|width:uint|height:uint","then:exec|result:Pixels@","Pixels","","","","Pixels@","","in:width|in:height"},
            {"create:random","Create seeded random","Random","in:exec|seed:uint","then:exec|result:Random@","Random","","","","Random@","","in:seed"},
            {"create:playlist","Create music playlist","Playlist","in:exec","then:exec|result:Playlist@","Playlist","","","","Playlist@"},
            {"create:websocket","Connect WebSocket","WebSocket","in:exec|url:string","then:exec|result:WebSocket@","WebSocket","","","","WebSocket@","","in:url"},
            {"null:entity","No entity (null)","Values","","value:Entity@"},
            {"null:playlist","No playlist (null)","Values","","value:Playlist@"},
            {"null:websocket","No WebSocket (null)","Values","","value:WebSocket@"},
            {"null:widget","No widget (null)","Values","","value:Widget@"},
            {"null:thread","No Thread (null)","Values","","value:Thread@"},
            {"null:channel","No Channel (null)","Values","","value:Channel@"},
            {"null:samples","No Samples (null)","Values","","value:Samples@"},
            {"null:audiostream","No AudioStream (null)","Values","","value:AudioStream@"},
            {"null:sound","No Sound (null)","Values","","value:Sound@"},
            {"null:curve","No Curve (null)","Values","","value:Curve@"},
            {"null:batch","No Batch (null)","Values","","value:Batch@"},
            {"null:packed","No Packed (null)","Values","","value:Packed@"},
            {"null:zip","No Zip (null)","Values","","value:Zip@"},
            {"null:font","No Font (null)","Values","","value:Font@"},
            {"null:model","No Model (null)","Values","","value:Model@"},
            {"null:texture","No Texture (null)","Values","","value:Texture@"},
            {"var:get:Playlist@","Get Playlist@ variable","Variables","","value:Playlist@"},
            {"var:set:Playlist@","Set Playlist@ variable","Variables","in:exec|value:Playlist@","then:exec"},
            {"global:get:Playlist@","Get Playlist@ global","Module variables","","value:Playlist@"},
            {"global:set:Playlist@","Set Playlist@ global","Module variables","in:exec|value:Playlist@","then:exec"},
            {"var:get:WebSocket@","Get WebSocket@ variable","Variables","","value:WebSocket@"},
            {"var:set:WebSocket@","Set WebSocket@ variable","Variables","in:exec|value:WebSocket@","then:exec"},
            {"global:get:WebSocket@","Get WebSocket@ global","Module variables","","value:WebSocket@"},
            {"global:set:WebSocket@","Set WebSocket@ global","Module variables","in:exec|value:WebSocket@","then:exec"},
            {"var:get:Widget@","Get Widget@ variable","Variables","","value:Widget@"},
            {"var:set:Widget@","Set Widget@ variable","Variables","in:exec|value:Widget@","then:exec"},
            {"global:get:Widget@","Get Widget@ global","Module variables","","value:Widget@"},
            {"global:set:Widget@","Set Widget@ global","Module variables","in:exec|value:Widget@","then:exec"},
            {"var:get:Entity@","Get Entity@ variable","Variables","","value:Entity@"},
            {"var:set:Entity@","Set Entity@ variable","Variables","in:exec|value:Entity@","then:exec"},
            {"sequence","Sequence","Flow","in:exec","first:exec|second:exec|then:exec"},
            {"flow:do-once","Do Once","Flow","in:exec|reset:bool","body:exec|then:exec","","","","","void","","","reset:false"},
            {"flow:do-n","Do N","Flow","in:exec|count:int|reset:bool","body:exec|then:exec","","","","","void","","","count:1|reset:false"},
            {"flow:gate","Gate (condition)","Flow","in:exec|open:bool","body:exec|then:exec","","","","","void","","","open:true"},
            {"flow:flip-flop","Flip Flop","Flow","in:exec|reset:bool","a:exec|b:exec|then:exec","","","","","void","","","reset:false"},
            {"flow:multi-gate","MultiGate (4 outputs)","Flow","in:exec|reset:bool|loop:bool","first:exec|second:exec|third:exec|fourth:exec|then:exec","","","","","void","","","reset:false|loop:false"},
            {"flow:priority","Priority Selector (first true wins)","Flow / AI","in:exec|first:bool|second:bool|third:bool","first:exec|second:exec|third:exec|otherwise:exec|then:exec","","","","","void","","","first:false|second:false|third:false"},
            {"flow:cooldown","Cooldown (seconds)","Flow / AI","in:exec|dt:float|seconds:float|reset:bool","body:exec|then:exec","","","","","void","","","seconds:float(1)|reset:false"},
            {"ai:in-view-cone","Is in view cone (no wall check)","Math / AI","from:Vec3|forward:Vec3|target:Vec3|range:float|halfAngle:float","result:bool","bp_in_view_cone","","","pure","bool","","in:from|in:forward|in:target|in:range|in:halfAngle","from:Vec3(0, 0, 0)|forward:Vec3(0, 0, 1)|target:Vec3(0, 0, 0)|range:float(10)|halfAngle:float(45)"},
            {"flow:controlled-gate","Gate (Open / Close / Toggle)","Flow","in:exec|open:exec|close:exec|toggle:exec","body:exec"},
            {"flow:switch-int","Switch on int (4 cases)","Flow","in:exec|value:int|case0:int|case1:int|case2:int|case3:int","first:exec|second:exec|third:exec|fourth:exec|default:exec|then:exec","","","","","void","","","case0:0|case1:1|case2:2|case3:3"},
            {"call:function","Call function","Functions","in:exec","then:exec"},
            {"call:expression","Evaluate function (each use)","Functions","","","", "", "", "pure"},
            {"data:enum-value","Enum value","Custom types","","result:int"},
            {"data:enum-equal","Enum equal","Custom types","","result:bool"},
            {"data:enum-switch","Switch on enum","Custom types","in:exec","then:exec"},
            {"data:enum-index","Enum to int","Custom types","","result:int"},
            {"data:make-struct","Make structure","Custom types","",""},
            {"data:break-struct","Break structure","Custom types","",""},
            {"data:write-struct","Set structure members","Custom types","in:exec","then:exec"},
            {"data:new-object","New object (each evaluation)","Custom types / Objects","",""},
            {"data:object-self","This object","Custom types / Objects","",""},
            {"data:method-call","Call object method","Custom types / Objects","in:exec","then:exec"},
            {"data:method-value","Evaluate object method (each use)","Custom types / Objects","",""},
            {"data:null-object","Null object reference","Custom types / Objects","",""},
            {"data:read-object","Read object members","Custom types / Objects","",""},
            {"data:write-object","Set object members","Custom types / Objects","in:exec","then:exec"},
            {"data:capture-object","Capture object reference","Custom types / Objects","in:exec","then:exec"},
            {"data:assign-object","Assign object reference","Custom types / Objects","in:exec","then:exec"},
            {"call:library","Call shared library","Functions / Libraries","in:exec","then:exec"},
            {"call:event","Call custom event","Events","in:exec","then:exec"},
            {"async:start","Start coroutine","Time / Async","in:exec","then:exec"},
            {"async:wait","Wait in coroutine","Time / Async","in:exec|seconds:float","then:exec","","","","","void","","","seconds:float(1)"},
            {"async:next","Next update (coroutine)","Time / Async","in:exec","then:exec"},
            {"dispatch:bind-listener","Bind dispatcher listener","Events / Dispatchers","in:exec|handler:string","then:exec"},
            {"dispatch:unbind-listener","Unbind dispatcher listener","Events / Dispatchers","in:exec|handler:string","then:exec"},
            {"dispatch:bind","Bind event dispatcher","Events / Dispatchers","in:exec","then:exec"},
            {"dispatch:unbind","Unbind event dispatcher","Events / Dispatchers","in:exec","then:exec"},
            {"dispatch:broadcast","Broadcast event dispatcher","Events / Dispatchers","in:exec","then:exec"},
            {"actor:is-class","Is actor class","Space / Blueprint Classes","actor:Entity@","result:bool","","","","pure","bool"},
            {"actor:class-entity","Get entity from class reference","Space / Blueprint Classes","","result:Entity@"},
            {"typed:field:get","Get typed field","Variables","",""},
            {"typed:field:set","Set typed field","Variables","in:exec","then:exec"},
            {"typed:global:get","Get typed global","Module variables","",""},
            {"typed:global:set","Set typed global","Module variables","in:exec","then:exec"},
            {"actor:cast-class","Cast actor to class","Space / Blueprint Classes","in:exec|actor:Entity@","success:exec|failure:exec|then:exec|result:Entity@"},
            {"call:parent","Call parent function","Functions","in:exec","then:exec"},
            {"return:function","Return","Functions","in:exec",""},
            {"repeat","Repeat (bounded)","Flow","in:exec|count:int","body:exec|then:exec|index:int"},
            {"flow:for-int","For loop (int, live bound)","Flow","in:exec|limit:int","body:exec|then:exec|index:int"},
            {"flow:for-uint","For loop (uint, live bound)","Flow","in:exec|limit:uint","body:exec|then:exec|index:uint"},
            // The installed engine:scene.as helper (ordinary AngelScript, not a second scene runtime).
            {"level:load","Load native level","Level","in:exec|file:string","then:exec|result:bool","bp_level.load","","","","bool","","in:file"},
            {"level:clear","Clear level","Level","in:exec","then:exec","bp_level.clear","","","","void"},
            {"level:update","Update native level","Level","in:exec|dt:float|who:Entity@|shot:bool|shotAt:Vec3","then:exec|result:string","bp_level.update","","","","string","","in:dt|in:who|in:shot|in:shotAt","who:null|shot:false|shotAt:Vec3()"},
            {"level:drawHud","Draw level HUD","Level","in:exec|canvas:Canvas@","then:exec","bp_level.drawHud","","","","void","","in:canvas"},
            {"level:find","Find named level entity","Level","name:string","result:Entity@","bp_level.find","","","1","Entity@","","in:name"},
            {"level:show","Show level entity","Level","in:exec|name:string|seconds:float|how:string","then:exec","bp_level.show","","","","void","","in:name|in:seconds|in:how","seconds:0.6f|how:\"\""},
            {"level:hide","Hide level entity","Level","in:exec|name:string|seconds:float","then:exec","bp_level.hide","","","","void","","in:name|in:seconds","seconds:0.4f"},
            {"level:switchOn","Switch level trigger","Level","in:exec|name:string|on:bool","then:exec","bp_level.switchOn","","","","void","","in:name|in:on"},
            {"level:isOn","Level trigger enabled","Level","name:string","result:bool","bp_level.isOn","","","1","bool","","in:name"},
            {"level:arrival","Find level arrival","Level","in:exec|name:string","then:exec|result:bool|place:Vec3|turned:float","bp_level.arrival","","","","bool","1","in:name|out:place|out:turned"},
            {"level:set:number","Set HUD number","Level","in:exec|name:string|value:float","then:exec","bp_level.set","","","","void","","in:name|in:value"},
            {"level:set:text","Set HUD text","Level","in:exec|name:string|value:string","then:exec","bp_level.set","","","","void","","in:name|in:value"},
            {"level:number","Get HUD number","Level","name:string","result:float","bp_level.number","","","1","float","","in:name"},
            {"level:text","Get HUD text","Level","name:string","result:string","bp_level.text","","","1","string","","in:name"},
            {"level:say","Show level message","Level","in:exec|text:string|seconds:float","then:exec","bp_level.say","","","","void","","in:text|in:seconds","seconds:3"},
#include "tools/blueprint/native_catalog.inc"
        };
        std::vector<BlueprintPin> parsePins(const std::string& text)
        {
            std::vector<BlueprintPin> result;
            for(size_t start=0;start<text.size();)
            {
                const size_t sep=text.find(':',start),end=text.find('|',start);
                if(sep==std::string::npos||(end!=std::string::npos&&sep>end))break;
                result.push_back({text.substr(start,sep-start),text.substr(sep+1,end==std::string::npos?end:end-sep-1)});
                if(end==std::string::npos)break;
                start=end+1;
            }
            return result;
        }
        const BlueprintPin* findPin(const std::vector<BlueprintPin>& pins,const std::string& name)
        {
            const auto p=std::find_if(pins.begin(),pins.end(),[&](const BlueprintPin& x){return x.name==name;});
            return p==pins.end()?nullptr:&*p;
        }
        constexpr size_t kMaxNodes=1024,kMaxLinks=4096,kMaxGraphs=64,kHistory=48;
        bool coordinate(float v){return std::isfinite(v)&&std::abs(v)<=1000000;}
        bool lifecycle(const std::string& name)
        {return name=="onEnter"||name=="update"||name=="draw"||name=="onSuspend"||name=="onResume"||name=="onExit"||name=="onLevelTouch"||name=="onLevelAgent";}
        bool globalKind(const std::string& kind){return kind.rfind("global:get:",0)==0||kind.rfind("global:set:",0)==0;}
        bool variableKind(const std::string& kind){return kind.rfind("var:get:",0)==0||kind.rfind("var:set:",0)==0;}
        bool identifier(const std::string& s)
        {
            if(s.empty()||s.size()>64)return false;
            for(size_t i=0;i<s.size();++i){const char c=s[i];if(!(c=='_'||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(i&&c>='0'&&c<='9')))return false;}
            return true;
        }
        bool screenId(const std::string& s)
        {
            if(s=="Screen")return true; // Initial screen, retained for native v2 drafts.
            if(s.empty()||s.size()>40||s=="screen"||s.front()<'a'||s.front()>'z')return false;
            return blueprintAssetName(s,true);
        }
        std::string scoped(const std::string& owner,const std::string& name){return owner+"/"+name;}
        bool behaviourOwner(const std::string& owner){return owner.rfind("behaviour:",0)==0&&identifier(owner.substr(10));}
        bool behaviourEvent(const std::string& name)
        {return name=="start"||name=="update"||name=="onHit"||name=="onLeave"||name=="onGone";}
        bool ownerEvent(const std::string& owner,const std::string& name)
        {return behaviourOwner(owner)?behaviourEvent(name):lifecycle(name);}
        bool context(const std::string& event,const std::string& kind,const std::string& owner)
        {
            const bool behaviour=behaviourOwner(owner);
            if(kind=="camera:sequence")return !behaviour&&event=="update";
            if(kind=="space:sourced-land"||kind=="space:sourced-region")return !behaviour&&event=="onEnter";
            if(kind=="time:delay"||kind=="time:retrigger-delay"||kind=="time:timer")return event=="update"||(behaviour?event=="start":event=="onEnter")||(!ownerEvent(owner,event)&&event!="Construction");
            return ((kind!="time:timeline"&&kind!="camera:orbit-timed")||event=="update")&&(kind!="render:space"||(!behaviour&&event=="draw"))&&(kind!="ui:load-asset"||(!behaviour&&event=="onEnter"))&&(kind!="event:delta"||event=="update")&&(kind!="event:canvas"||(!behaviour&&event=="draw"))&&
                (kind!="event:entity"||behaviour)&&(kind!="event:other"||(behaviour&&(event=="onHit"||event=="onLeave")))&&
                (kind!="event:levelName"||(!behaviour&&(event=="onLevelTouch"||event=="onLevelAgent")))&&
                (kind!="event:levelWho"||(!behaviour&&event=="onLevelTouch"))&&
                (kind!="event:levelWhat"||(!behaviour&&event=="onLevelAgent"))&&
                (kind!="attach:behaviour"||!behaviour)&&(!behaviour||kind.rfind("level:",0)!=0);
        }
        bool customTypeName(const std::string& type){return !blueprintObjectTypeName(type).empty();}
        bool customArrayType(const std::string& type){return !blueprintObjectTypeName(blueprintArrayElement(type)).empty();}
        bool classTypeName(const std::string& type){return type.size()>14&&type.rfind("BP_Behaviour_",0)==0&&type.back()=='@'&&identifier(type.substr(13,type.size()-14));}
        bool typedVariable(const std::string& kind){return kind.rfind("typed:",0)==0;}
        bool typedGlobal(const std::string& kind){return kind.rfind("typed:global:",0)==0;}
        bool typeNode(const std::string& kind){return kind.rfind("data:",0)==0;}
        bool listenerNode(const std::string& kind){return kind=="dispatch:bind-listener"||kind=="dispatch:unbind-listener";}
        bool signatureType(const std::string& type)
        {return blueprintLiteralType(type)||type=="Vec2"||type=="Vec3"||type=="Color"||type=="Quat"||type=="Entity@"||type=="Playlist@"||type=="WebSocket@"||type=="Widget@"||type=="Thread@"||type=="Channel@"||type=="Samples@"||type=="AudioStream@"||type=="Voice"||type=="Sound@"||type=="Curve@"||type=="Batch@"||type=="Packed@"||type=="Zip@"||type=="Font@"||type=="Texture@"||type=="Model@"||type=="Canvas@"||customTypeName(type)||classTypeName(type);}
        bool constReferenceType(const std::string& type)
        {
            // Limit this first ABI pass to native value types and arrays of values.
            const auto element=blueprintArrayElement(type);
            const auto& value=element.empty()?type:element;
            return value=="string"||value=="Vec2"||value=="Vec3"||value=="Color"||value=="Quat"||
                value=="int"||value=="uint"||value=="int64"||value=="uint64"||value=="float"||value=="double"||value=="bool";
        }
        bool validSignature(const std::vector<BlueprintPin>& parameters,const std::string& result,size_t limit=8)
        {
            if(parameters.size()>limit||(result!="void"&&!signatureType(result)))return false;
            std::unordered_set<std::string> names;
            for(const auto& p:parameters)if(!identifier(p.name)||!(p.constRef?constReferenceType(p.type):(signatureType(p.type)||p.type=="array<float>@"||p.type=="array<Color>@"))||!names.insert(p.name).second)return false;
            return true;
        }
        bool validText(JsonTree::Value v){return v.isString()&&v.text()[0]&&std::strlen(v.text())<=512;}
        bool literal(const std::string& kind,const std::string& value)
        {
            if(kind=="literal:string")return value.size()<=4096&&value.find('\0')==std::string::npos;
            if(kind=="literal:bool")return value=="true"||value=="false";
            if(kind.rfind("literal:",0)!=0||value.empty()||value.size()>64)return false;
            // Compare decimal magnitudes as text. This is exact even on targets
            // where double cannot distinguish adjacent 64-bit integers.
            if(kind=="literal:int64"||kind=="literal:uint64")
            {
                const bool negative=value.front()=='-';
                if(negative&&kind=="literal:uint64")return false;
                const size_t start=negative?1:0;
                if(start==value.size()||value.find_first_not_of("0123456789",start)!=std::string::npos)return false;
                const auto nonzero=value.find_first_not_of('0',start);
                const auto digits=nonzero==std::string::npos?std::string("0"):value.substr(nonzero);
                const std::string limit=kind=="literal:uint64"?"18446744073709551615":negative?"9223372036854775808":"9223372036854775807";
                return digits.size()<limit.size()||(digits.size()==limit.size()&&digits<=limit);
            }
            if(value.find_first_not_of("0123456789.eE+-")!=std::string::npos)return false;
            char* end=nullptr;const double n=std::strtod(value.c_str(),&end);
            if(end!=value.c_str()+value.size()||!std::isfinite(n))return false;
            if(kind=="literal:int"||kind=="literal:uint")
            {
                if(value.find_first_of(".eE+")!=std::string::npos||std::floor(n)!=n)return false;
                return kind=="literal:int"?n>=-2147483648.0&&n<=2147483647.0:n>=0&&n<=4294967295.0;
            }
            return kind=="literal:double"||(kind=="literal:float"&&std::abs(n)<=3.402823466e38);
        }
        bool inputLiteral(const std::string& type,const std::string& value)
        {
            if(!blueprintEnumChoices(type).empty())return blueprintEnumValue(type,value);
            if(blueprintLiteralType(type))return literal("literal:"+type,value);
            std::vector<std::string> components;return blueprintInputComponents(type,value,components);
        }
        // A declared array object can be passed to an API handle pin without copying it.
        bool arrayBorrow(const std::string& from,const std::string& to)
        {return !blueprintArrayElement(from).empty()&&to==from+"@";}
        bool validWire(const BlueprintDocument& doc,const BlueprintDocument::Graph& g,size_t from,const std::string& output,size_t to,const std::string& input,std::string& error)
        {
            if(from>=g.nodes.size()||to>=g.nodes.size()||from==to){error="Choose two different nodes.";return false;}
            BlueprintNodeSpec a,b;
            if(!doc.nodeSpec(g,g.nodes[from],a)||!doc.nodeSpec(g,g.nodes[to],b)){error="Unknown node or function.";return false;}
            const auto* out=findPin(a.outputs,output);const auto* in=findPin(b.inputs,input);
            if(!out||!in||(out->type!=in->type&&!arrayBorrow(out->type,in->type)&&!doc.classAssignable(out->type,in->type))){error="Pins must have matching types and opposite directions.";return false;}
            if((g.nodes[to].kind=="data:enum-value"&&input=="member")||(listenerNode(g.nodes[to].kind)&&input=="handler")){error="Select a declaration name in the input inspector; this pin is not a runtime expression.";return false;}
            for(const auto& l:g.links)
            {
                if(l.to==to&&l.input==input){error="Input already connected. Disconnect it first.";return false;}
                if(out->type=="exec"&&l.from==from&&l.output==output){error="Execution output already connected.";return false;}
            }
            // Until loop nodes have explicit semantics, forbid implicit cycles. Use a linear adjacency scan.
            std::vector<std::vector<size_t>> next(g.nodes.size());
            for(const auto& l:g.links)next[l.from].push_back(l.to);
            std::vector<bool> seen(g.nodes.size(),false);std::vector<size_t> stack{to};seen[to]=true;
            while(!stack.empty())
            {
                const auto n=stack.back();stack.pop_back();
                if(n==from){error="This connection creates a cycle.";return false;}
                for(const auto child:next[n])if(!seen[child]){seen[child]=true;stack.push_back(child);}
            }
            return true;
        }
        bool text(JsonValue& j,const char* key,const std::string& value){auto* v=j.put(key);if(!v)return false;v->setText(value);return true;}
        bool number(JsonValue& j,const char* key,double value){auto* v=j.put(key);if(!v)return false;v->setNumber(value);return true;}
    }
    bool blueprintLiteralType(const std::string& type)
    {return type=="bool"||type=="int"||type=="uint"||type=="int64"||type=="uint64"||type=="float"||type=="double"||type=="string";}
    std::vector<std::string> blueprintInputComponentLabels(const std::string& type)
    {
        if(type=="Vec2")return {"X","Y"};
        if(type=="Vec3")return {"X","Y","Z"};
        if(type=="Color")return {"R","G","B","A"};
        if(type=="Quat")return {"X","Y","Z","W"};
        return {};
    }
    std::vector<std::string> blueprintEnumChoices(const std::string& type)
    {
        std::vector<std::string> result;
        for(const auto& row:enumRows)if(type==row.type)result.emplace_back(row.value);
        return result;
    }
    bool blueprintEnumValue(const std::string& type,const std::string& value)
    {
        for(const auto& row:enumRows)if(type==row.type&&value==row.value)return true;
        return false;
    }
    std::string blueprintEnumType(const std::string& value)
    {
        std::string type;
        for(const auto& row:enumRows)if(value==row.value)
        {
            if(!type.empty()&&type!=row.type)return "";
            type=row.type;
        }
        return type;
    }
    bool blueprintInputLiteralType(const std::string& type){return blueprintLiteralType(type)||!blueprintEnumChoices(type).empty()||!blueprintInputComponentLabels(type).empty();}
    bool blueprintCameraKeys(const std::string& text,std::vector<BlueprintCameraKey>& keys,std::string& error)
    {
        std::vector<BlueprintCameraKey> result;
        if(text.empty()||text.size()>8192){error="Sequence requires 2 to 64 camera keys.";return false;}
        size_t at=0;
        while(at<text.size())
        {
            const auto end=text.find(';',at);auto row=text.substr(at,end==std::string::npos?end:end-at);std::string event;const auto marker=row.find('@');if(marker!=std::string::npos){event=row.substr(marker+1);row.erase(marker);if(!identifier(event)||event.size()>64){error="Event key requires a valid Blueprint function name.";return false;}}float v[9]{};size_t pos=0;
            for(unsigned i=0;i<9;++i)
            {
                const auto comma=row.find(',',pos);if((i==8)!=(comma==std::string::npos)){error="Each key requires time, position XYZ, target XYZ, FOV and interpolation (0 linear, 1 cut, 2 eased).";return false;}
                const auto part=row.substr(pos,comma==std::string::npos?comma:comma-pos);char* tail=nullptr;const auto number=std::strtof(part.c_str(),&tail);
                if(part.empty()||tail!=part.c_str()+part.size()||!std::isfinite(number)||std::abs(number)>1000000.f){error="Invalid camera key number.";return false;}
                v[i]=number;pos=comma==std::string::npos?row.size():comma+1;
            }
            if((result.empty()?v[0]!=0:v[0]<=result.back().time)||v[0]>3600||v[7]<1||v[7]>179||(v[8]!=0&&v[8]!=1&&v[8]!=2)||result.size()>=64){error="Keys must start at zero, increase strictly, have FOV 1–179 and valid cut flags.";return false;}
            if(v[1]==v[4]&&v[2]==v[5]&&v[3]==v[6]){error="Camera position and target must differ.";return false;}
            BlueprintCameraKey key;key.time=v[0];for(unsigned i=0;i<3;++i){key.from[i]=v[1+i];key.to[i]=v[4+i];}key.fov=v[7];key.cut=v[8]==1;key.smooth=v[8]==2;key.event=event;result.push_back(key);
            if(end==std::string::npos)break;
            at=end+1;if(at==text.size()){error="Empty camera key.";return false;}
        }
        if(result.size()<2){error="Sequence requires at least two keys.";return false;}
        keys=std::move(result);error.clear();return true;
    }
    std::string blueprintCameraKeyText(const std::vector<BlueprintCameraKey>& keys)
    {
        std::string result;const auto add=[&](float f){char value[48];std::snprintf(value,sizeof(value),"%.9g",static_cast<double>(f));if(!result.empty()&&result.back()!=';')result+=",";result+=value;};
        for(const auto& k:keys){if(!result.empty())result+=";";add(k.time);for(float f:k.from)add(f);for(float f:k.to)add(f);add(k.fov);add(k.cut?1.f:k.smooth?2.f:0.f);if(!k.event.empty())result+="@"+k.event;}
        return result;
    }
    BlueprintCameraKey blueprintCameraSample(const std::vector<BlueprintCameraKey>& keys,float time)
    {
        if(keys.empty())return {};
        if(time<=keys.front().time)return keys.front();
        for(size_t i=1;i<keys.size();++i)if(time<keys[i].time)
        {
            const auto& a=keys[i-1];const auto& b=keys[i];auto out=a;out.time=time;
            float f=b.cut?0.f:(time-a.time)/(b.time-a.time);if(b.smooth)f=f*f*(3.f-2.f*f);
            for(unsigned j=0;j<3;++j){out.from[j]=a.from[j]+(b.from[j]-a.from[j])*f;out.to[j]=a.to[j]+(b.to[j]-a.to[j])*f;}out.fov=a.fov+(b.fov-a.fov)*f;return out;
        }
        return keys.back();
    }
    bool blueprintInputComponents(const std::string& type,const std::string& value,std::vector<std::string>& components)
    {
        const auto labels=blueprintInputComponentLabels(type);
        if(type=="Color"){unsigned rgb;if(blueprintParseRGB(value,rgb)){components={std::to_string(static_cast<float>((rgb>>16)&255u)/255.f),std::to_string(static_cast<float>((rgb>>8)&255u)/255.f),std::to_string(static_cast<float>(rgb&255u)/255.f),"1"};return true;}}
        if(labels.empty()||value.size()>270)return false;
        std::vector<std::string> result;
        size_t start=0;
        for(size_t i=0;i<labels.size();++i)
        {
            const auto comma=value.find(',',start);
            if((i+1==labels.size())!=(comma==std::string::npos))return false;
            auto part=value.substr(start,comma==std::string::npos?comma:comma-start);
            const auto first=part.find_first_not_of(" \t"),last=part.find_last_not_of(" \t");
            if(first==std::string::npos)return false;
            part=part.substr(first,last-first+1);
            if(!literal("literal:float",part))return false;
            result.push_back(std::move(part));
            if(comma!=std::string::npos)start=comma+1;
        }
        components.swap(result);return true;
    }
    std::string blueprintObjectTypeName(const std::string& type)
    {
        if(type.rfind("BP_Data_",0)!=0)return {};
        const auto name=type.substr(8,type.size()-8-(type.ends_with("@")?1u:0u));
        return identifier(name)?name:std::string{};
    }
    std::string blueprintArrayElement(const std::string& type)
    {
        if(type.size()<8||type.rfind("array<",0)!=0||!type.ends_with(">"))return "";
        const auto element=type.substr(6,type.size()-7);
        return element=="int"||element=="uint"||element=="float"||element=="bool"||element=="string"||element=="Vec2"||element=="Color"||
            element=="Entity@"||element=="Texture@"||element=="Model@"||element=="Sound@"||element=="Font@"||element=="Widget@"||customTypeName(element)?element:"";
    }
    bool blueprintAssetDefaultType(const std::string& type)
    {return type=="Font@"||type=="Texture@"||type=="Model@"||type=="Sound@";}
    bool blueprintFieldDefaultType(const std::string& type)
    {return blueprintInputLiteralType(type)||blueprintAssetDefaultType(type)||!blueprintArrayElement(type).empty();}
    bool blueprintFieldDefaultParts(const std::string& type,const std::string& value,std::vector<std::string>& parts)
    {
        std::vector<std::string> result;
        if(blueprintAssetDefaultType(type))
        {
            const auto bar=value.find('|');
            if((type=="Font@")!=(bar!=std::string::npos))return false;
            const auto path=value.substr(0,bar);
            size_t at=path.rfind("asset:",0)==0?6u:(path.rfind("global:",0)==0||path.rfind("shared:",0)==0||path.rfind("engine:",0)==0)?7u:0u;
            if(!at||at>=path.size()||path.size()>240)return false;
            while(at<path.size())
            {
                const auto slash=path.find('/',at);
                if(!blueprintAssetName(path.substr(at,slash==std::string::npos?slash:slash-at),slash!=std::string::npos))return false;
                if(slash==std::string::npos)break;
                at=slash+1;if(at==path.size())return false;
            }
            result.push_back(path);
            if(type=="Font@")
            {
                const auto size=value.substr(bar+1);
                if(!literal("literal:uint",size)||std::strtoul(size.c_str(),nullptr,10)==0||std::strtoul(size.c_str(),nullptr,10)>4096)return false;
                result.push_back(size);
            }
        }
        else
        {
            const auto element=blueprintArrayElement(type);
            if(element.empty()||value.size()>4096)return false;
            if(value.rfind("size:",0)==0)
            {
                const auto size=value.substr(5);
                if(!literal("literal:uint",size)||std::strtoul(size.c_str(),nullptr,10)>4096)return false;
                result.push_back(size);
            }
            else
            {
                JsonTree tree;
                if(!tree.parse(value.data(),value.size())||!tree.root().isArray()||tree.root().count()>256)return false;
                for(auto item=tree.root().first();item.exists();item=item.next())
                {
                    std::string part;
                    if(item.isString())part=item.text();
                    else if(item.type()==JsonTree::Type::Bool&&element=="bool")part=item.flag()?"true":"false";
                    else if(item.isNumber()&&(element=="int"||element=="uint"||element=="float"))
                    {
                        char number[64];std::snprintf(number,sizeof(number),"%.17g",item.exact());part=number;
                    }
                    else return false;
                    if(!inputLiteral(element,part)||std::any_of(part.begin(),part.end(),[](unsigned char ch){return ch<32&&ch!='\n'&&ch!='\r'&&ch!='\t';}))return false;
                    result.push_back(std::move(part));
                }
            }
        }
        parts.swap(result);return true;
    }
    bool blueprintFieldDefaultValid(const std::string& type,const std::string& value)
    {
        if(blueprintAssetDefaultType(type)||!blueprintArrayElement(type).empty())
        {std::vector<std::string> parts;return blueprintFieldDefaultParts(type,value,parts);}
        return inputLiteral(type,value);
    }
    bool blueprintParseRGB(const std::string& text,unsigned& colour)
    {
        const auto offset=!text.empty()&&text.front()=='#'?1u:0u;
        if(text.size()!=offset+6||text.find_first_not_of("0123456789abcdefABCDEF",offset)!=std::string::npos)return false;
        colour=0x1000000u+static_cast<unsigned>(std::strtoul(text.c_str()+offset,nullptr,16));return true;
    }
    std::string blueprintRGBHex(unsigned colour)
    {
        if(!colour)return {};
        constexpr unsigned legacy[]={0x34577A,0x963B3D,0x407850,0xA1672C,0x594D91,0x2E7A82,0x8A4A75,0x595E66};
        if(colour<8)colour=legacy[colour];
        char out[7];snprintf(out,sizeof(out),"%06X",colour&0xFFFFFFu);return out;
    }
    bool blueprintVariableType(const std::string& type){return type=="Entity@"||type=="Vec2"||type=="Vec3"||type=="Color"||type=="Quat"||blueprintLiteralType(type)||!blueprintArrayElement(type).empty()||type=="Playlist@"||type=="WebSocket@"||type=="Widget@"||type=="Thread@"||type=="Channel@"||type=="Samples@"||type=="AudioStream@"||type=="Voice"||type=="Sound@"||type=="Curve@"||type=="Batch@"||type=="Packed@"||type=="Zip@"||type=="Font@"||type=="Texture@"||type=="Model@"||type=="BP_MapInt"||type=="BP_MapString"||type=="BP_SetInt"||type=="BP_SetString"||customTypeName(type)||classTypeName(type);}
    bool blueprintLosslessConversion(const std::string& from,const std::string& to)
    {return arrayBorrow(from,to)||(to=="double"&&(from=="int"||from=="uint"||from=="float"))||(to=="int64"&&(from=="int"||from=="uint"))||(to=="uint64"&&from=="uint");}
    bool blueprintInvokesFunction(const std::string& kind)
    {return kind=="call:function"||kind=="call:expression"||kind=="call:library"||kind=="call:event"||kind=="dispatch:broadcast"||kind=="async:start";}
    bool blueprintNamedCall(const std::string& kind)
    {return blueprintInvokesFunction(kind)||kind=="dispatch:bind"||kind=="dispatch:unbind"||kind=="dispatch:bind-listener"||kind=="dispatch:unbind-listener";}
    bool blueprintBehaviourReference(const std::string& kind)
    {return kind=="attach:behaviour"||kind=="attach:direct"||kind=="level:attach"||kind=="actor:is-class"||kind=="actor:cast-class"||kind=="actor:class-entity";}
    bool blueprintFileName(const std::string& file)
    {
        return file.size()>8&&file.size()<=240&&file.ends_with(".bp.json")&&file!="blueprint-recovery.bp.json"&&
            file.front()!='.'&&file.find("..") == std::string::npos&&file.find_first_of("/\\:") == std::string::npos&&
            std::none_of(file.begin(),file.end(),[](unsigned char c){return c<32||c==127;});
    }
    bool blueprintAssetRoot(const std::string& root)
    {
        return root.size()>4&&root.size()<=32&&root.rfind("bpa-",0)==0&&
            root[4]>='0'&&root[4]<='9'&&root.back()>='0'&&root.back()<='9'&&
            root.find_first_not_of("0123456789-",4)==std::string::npos;
    }
    bool blueprintAssetName(const std::string& name,bool folder)
    {
        if(name.empty()||name.size()>64||name.front()=='.'||name.back()=='.'||name.find("..")!=std::string::npos||name.ends_with(".new"))return false;
        for(char c:name)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||(!folder&&c=='.')))return false;
        const auto stem=name.substr(0,name.find('.'));
        if(stem=="con"||stem=="prn"||stem=="aux"||stem=="nul"||
            (stem.size()==4&&(stem.rfind("com",0)==0||stem.rfind("lpt",0)==0)&&stem[3]>='0'&&stem[3]<='9'))return false;
        return true;
    }
    bool blueprintManagedName(const std::string& name,std::string& file)
    {
        if(name.empty()||name.size()>64||name.front()==' '||name.back()==' ')return false;
        for(unsigned char c:name)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c==' '))return false;
        file="blueprint-project-"+name+".bp.json";return true;
    }
    const std::vector<BlueprintNodeSpec>& blueprintCatalogue()
    {
        static const auto catalogue=[]{
            std::vector<BlueprintNodeSpec> result;
            result.reserve(sizeof(rows)/sizeof(rows[0]));
            for(const auto& row:rows)result.push_back({row.id,row.title,row.category,parsePins(row.inputs),parsePins(row.outputs),row.call,row.property,row.result,*row.member!=0,*row.pure!=0,*row.hasOut!=0,parsePins(row.arguments),parsePins(row.defaults)});
            auto operation=[&](const std::string& id,const std::string& title,const std::string& category,
                const std::string& input,const std::string& output,const std::string& op,bool unary=false)
            {
                BlueprintNodeSpec spec;
                spec.id=id;spec.title=title;spec.category=category;spec.pure=true;spec.result=output;spec.operation=op;
                spec.inputs.push_back({"a",input});
                if(!unary)spec.inputs.push_back({"b",input});
                spec.outputs.push_back({"result",output});
                result.push_back(std::move(spec));
            };
            struct Operator {const char* id;const char* title;const char* op;bool comparison;};
            constexpr Operator numeric[]={
                {"add","Add","+",false},{"subtract","Subtract","-",false},{"multiply","Multiply","*",false},
                {"divide","Divide","/",false},{"equal","Equal","==",true},{"not_equal","Not equal","!=",true},
                {"less","Less than","<",true},{"less_equal","Less or equal","<=",true},
                {"greater","Greater than",">",true},{"greater_equal","Greater or equal",">=",true}
            };
            for(const std::string type:{"int","uint","int64","uint64","float","double"})
            {
                for(const auto& op:numeric)
                    operation(std::string(op.id)+":"+type,std::string(op.title)+" ("+type+")","Math",type,op.comparison?"bool":type,op.op);
                if(type=="int"||type=="uint"||type=="int64"||type=="uint64")operation("mod:"+type,"Remainder ("+type+")","Math",type,type,"%");
                if(type!="uint"&&type!="uint64")operation("negate:"+type,"Negate ("+type+")","Math",type,type,"-",true);
                for(const std::string target:{"int","uint","int64","uint64","float","double"})
                    if(target!=type)operation("cast:"+type+":"+target,"Convert "+type+" to "+target,"Conversions",type,target,"cast",true);
            }
            for(const std::string vector:{"Vec2","Vec3"})
            {
                operation("add:"+vector,"Add ("+vector+")","Math / Vector",vector,vector,"+");
                operation("subtract:"+vector,"Subtract ("+vector+")","Math / Vector",vector,vector,"-");
                operation("multiply:"+vector,"Scale ("+vector+")","Math / Vector",vector,vector,"*");
                result.back().inputs[1].type="float";
                operation("divide:"+vector,"Divide by scalar ("+vector+")","Math / Vector",vector,vector,"/");
                result.back().inputs[1].type="float";
            }
            operation("multiply:Quat","Compose quaternions","Math / Quaternion","Quat","Quat","*");
            operation("quat:rotate-vector","Rotate vector by quaternion","Math / Quaternion","Quat","Vec3","*");
            result.back().inputs[1].type="Vec3";
            for(const std::string type:{"bool","int","uint","int64","uint64","float","double","string","Vec2","Vec3","Color","Quat","Model@"})
            {
                BlueprintNodeSpec spec;
                spec.id="select:"+type;spec.title="Select ("+type+")";spec.category="Logic";
                spec.pure=true;spec.result=type;
                spec.inputs={{"condition","bool"},{"true",type},{"false",type}};
                spec.outputs={{"result",type}};result.push_back(std::move(spec));
            }
            for(const std::string type:{"bool","int","uint","int64","uint64","float","double","string","Vec2","Vec3","Color","Quat","Entity@","Playlist@","WebSocket@","Widget@","Thread@","Channel@","Samples@","AudioStream@","Sound@","Curve@","Batch@","Packed@","Zip@","Font@","Texture@","Model@"})
            {
                BlueprintNodeSpec spec;
                spec.id="capture:"+type;spec.title="Capture "+type;spec.category="Variables";
                spec.inputs={{"in","exec"},{"value",type}};
                spec.outputs={{"then","exec"},{"result",type},{"local","local:"+type}};
                spec.result=type;result.push_back(std::move(spec));
                BlueprintNodeSpec assign;
                assign.id="local:set:"+type;assign.title="Assign local "+type;assign.category="Variables";
                assign.inputs={{"in","exec"},{"local","local:"+type},{"value",type}};
                assign.outputs={{"then","exec"}};result.push_back(std::move(assign));
            }
            for(const std::string element:{"int","uint","float","bool","string","Vec2","Color","Entity@","Texture@","Model@","Sound@","Font@","Widget@"})
            {
                const auto type="array<"+element+">";
                for(const std::string scope:{"var","global"})
                {
                    BlueprintNodeSpec getter;getter.id=scope+":get:"+type;getter.title="Get "+type+(scope=="global"?" global":" field");getter.category="Arrays";
                    getter.outputs={{"value",type}};getter.pure=true;getter.result=type;result.push_back(std::move(getter));
                }
                BlueprintNodeSpec each;each.id="flow:foreach:"+element;each.title="For Each ("+element+")";each.category="Arrays";
                each.inputs={{"in","exec"},{"target",type+"@"}};each.outputs={{"body","exec"},{"then","exec"},{"index","uint"},{"element",element}};result.push_back(std::move(each));
                for(const std::string op:{"length","get","set","append","remove","resize","clear"})
                {
                    BlueprintNodeSpec spec;spec.id="array:"+op+":"+element;spec.title="Array "+op+" ("+element+")";spec.category="Arrays";
                    const bool pure=op=="length"||op=="get";spec.pure=pure;
                    if(!pure)spec.inputs.push_back({"in","exec"});
                    spec.inputs.push_back({"target",type});
                    if(op=="get"||op=="set"||op=="remove")spec.inputs.push_back({"index","uint"});
                    if(op=="set"||op=="append")spec.inputs.push_back({"value",element});
                    if(op=="resize")spec.inputs.push_back({"size","uint"});
                    if(pure){spec.result=op=="length"?"uint":element;spec.outputs.push_back({"result",spec.result});}
                    else {spec.result="void";spec.outputs.push_back({"then","exec"});}
                    result.push_back(std::move(spec));
                }
            }
            for(const std::string suffix:{"","-refs"})for(const std::string op:{"length","get","set","append","remove","resize","clear"})
            {
                BlueprintNodeSpec spec;spec.id="data:array-"+op+suffix;
                spec.title="Object array "+op+(suffix.empty()?" (values)":" (references)");spec.category="Arrays / Objects";
                spec.pure=op=="length"||op=="get";result.push_back(std::move(spec));
            }
            for(const std::string collection:{"Map","Set"})for(const std::string element:{"Int","String"})
            {
                const bool map=collection=="Map";
                const std::string type="BP_"+collection+element,scalar=element=="Int"?"int":"string";
                const std::string label=map?"Map (string -> "+scalar+")":"Set ("+scalar+")";
                for(const std::string scope:{"var","global"})
                {
                    BlueprintNodeSpec getter;getter.id=scope+":get:"+type;getter.title="Get "+label+(scope=="global"?" global":" field");getter.category="Collections";
                    getter.outputs={{"value",type}};getter.pure=true;getter.result=type;result.push_back(std::move(getter));
                }
                std::vector<std::string> operations={"length","contains","remove","clear",map?"set":"add"};
                if(map)operations.push_back("get");
                for(const auto& op:operations)
                {
                    BlueprintNodeSpec spec;spec.id="collection:"+type+":"+op;spec.title=label+" "+op;spec.category="Collections";
                    spec.pure=op=="length"||op=="contains"||op=="get";spec.member=true;spec.call="bp_"+op;
                    spec.result=op=="length"?"uint":op=="get"?scalar:op=="clear"?"void":"bool";
                    if(!spec.pure)spec.inputs.push_back({"in","exec"});
                    spec.inputs.push_back({"target",type});
                    if(op!="length"&&op!="clear"){spec.inputs.push_back({"key",map?"string":scalar});spec.arguments.push_back({"in","key"});}
                    if(op=="set"||op=="get"){spec.inputs.push_back({"value",scalar});spec.arguments.push_back({"in","value"});}
                    if(!spec.pure)spec.outputs.push_back({"then","exec"});
                    if(spec.result!="void")spec.outputs.push_back({"result",spec.result});
                    result.push_back(std::move(spec));
                }
            }
            operation("and:bool","And","Logic","bool","bool","&&");
            operation("or:bool","Or","Logic","bool","bool","||");
            operation("not:bool","Not","Logic","bool","bool","!",true);
            operation("equal:bool","Equal (bool)","Logic","bool","bool","==");
            operation("not_equal:bool","Not equal (bool)","Logic","bool","bool","!=");
            operation("add:string","Concatenate","String","string","string","+");
            operation("equal:string","Equal (string)","String","string","bool","==");
            operation("not_equal:string","Not equal (string)","String","string","bool","!=");
            return result;
        }();
        return catalogue;
    }
    const BlueprintNodeSpec* blueprintSpec(const std::string& kind)
    {
        static const auto index=[]{
            std::unordered_map<std::string,const BlueprintNodeSpec*> result;
            for(const auto& spec:blueprintCatalogue())result.emplace(spec.id,&spec);
            return result;
        }();
        const auto found=index.find(kind);
        return found==index.end()?nullptr:found->second;
    }
    namespace
    {
        struct LightingField {const char* key;float BlueprintSceneLighting::*member;float low,high;};
        constexpr LightingField lightingFields[]={
            {"reflections",&BlueprintSceneLighting::reflections,0,1},{"ao",&BlueprintSceneLighting::ao,0,1},
            {"aoRadius",&BlueprintSceneLighting::aoRadius,0.05f,10},{"exposure",&BlueprintSceneLighting::exposure,0,1},
            {"exposureRange",&BlueprintSceneLighting::exposureRange,1,8},{"sun",&BlueprintSceneLighting::sun,0,4},
            {"ambient",&BlueprintSceneLighting::ambient,0,4},{"shadows",&BlueprintSceneLighting::shadows,0,1},
            {"shadowDistance",&BlueprintSceneLighting::shadowDistance,1,500},{"bakeResolution",&BlueprintSceneLighting::bakeResolution,0,32},
            {"bakeBounce",&BlueprintSceneLighting::bakeBounce,0,1},{"bakeBounceCount",&BlueprintSceneLighting::bakeBounceCount,1,4},{"bakeQuality",&BlueprintSceneLighting::bakeQuality,0,3},{"bakeSunRadius",&BlueprintSceneLighting::bakeSunRadius,0,10}
        };
    }
    bool BlueprintSceneLighting::valid() const
    {
        if(mode!="inherit"&&mode!="raster"&&mode!="enhanced"&&mode!="automatic")return false;
        if(bakeResolution!=0&&bakeResolution!=16&&bakeResolution!=32)return false;
        if(bakeQuality!=0&&bakeQuality!=1&&bakeQuality!=2&&bakeQuality!=3)return false;
        if(bakeBounceCount!=1&&bakeBounceCount!=2&&bakeBounceCount!=3&&bakeBounceCount!=4)return false;
        for(const auto& f:lightingFields){const float v=this->*f.member;if(!std::isfinite(v)||v<f.low||v>f.high)return false;}
        return true;
    }
    bool BlueprintSceneLighting::set(const std::string& key,const std::string& value)
    {
        auto next=*this;
        if(key=="mode")next.mode=value;
        else
        {
            bool found=false;
            for(const auto& f:lightingFields)if(key==f.key)
            {
                if(!literal("literal:float",value))return false;
                next.*f.member=static_cast<float>(std::strtod(value.c_str(),nullptr));found=true;break;
            }
            if(!found)return false;
        }
        if(!next.valid())return false;
        *this=next;return true;
    }
    const std::string* BlueprintDocument::sceneSky(const std::string& owner) const
    {
        for(const auto& graph:graphs)if(graph.owner==owner&&graph.kind=="event"&&graph.name=="onEnter")return &graph.sky;
        return nullptr;
    }
    bool BlueprintDocument::setSceneSky(const std::string& owner,const std::string& key,const std::string& value,std::string& error)
    {
        for(size_t i=0;i<graphs.size();++i)if(graphs[i].owner==owner&&graphs[i].kind=="event"&&graphs[i].name=="onEnter")
        {
            std::string next;
            if(key!="off")
            {
                std::string preset="sunny";
                SkySettings sky;skyPreset(sky,preset.c_str());
                if(!graphs[i].sky.empty())
                {
                    if(graphs[i].sky.rfind("preset=",0)==0)preset=graphs[i].sky.substr(7,graphs[i].sky.find(';')-7);
                    skyParse(sky,graphs[i].sky);
                }
                if(!skySet(sky,key,value)){error="That is not a sky setting, or the value doesn't fit it.";return false;}
                if(key=="preset")preset=value;
                next=skyText(sky,preset);
            }
            if(next!=graphs[i].sky){record(i);graphs[i].sky=next;}
            error.clear();return true;
        }
        error="Select a screen with an On Enter graph.";return false;
    }
    const BlueprintSceneLighting* BlueprintDocument::sceneLighting(const std::string& owner) const
    {
        for(const auto& graph:graphs)if(graph.owner==owner&&graph.kind=="event"&&graph.name=="onEnter")return &graph.sceneLighting;
        return nullptr;
    }
    bool BlueprintDocument::setSceneLighting(const std::string& owner,const std::string& key,const std::string& value,std::string& error)
    {
        for(size_t i=0;i<graphs.size();++i)if(graphs[i].owner==owner&&graphs[i].kind=="event"&&graphs[i].name=="onEnter")
        {
            auto next=graphs[i].sceneLighting;
            if(!next.set(key,value)){error="Invalid scene lighting setting or value outside range.";return false;}
            const auto& old=graphs[i].sceneLighting;
            bool changed=old.mode!=next.mode;
            for(const auto& f:lightingFields)if(old.*f.member!=next.*f.member)changed=true;
            if(changed){record(i);graphs[i].sceneLighting=next;}
            error.clear();return true;
        }
        error="Select a screen with an On Enter graph.";return false;
    }
    const std::string* BlueprintDocument::screenManifest(const std::string& owner) const
    {
        for(const auto& m:manifests)if(m.owner==owner)return &m.source;
        return nullptr;
    }
    bool BlueprintDocument::importScreenManifest(const std::string& owner,const std::string& source,std::string& error)
    {
        const auto owners=screens();
        if(std::find(owners.begin(),owners.end(),owner)==owners.end()||screenManifest(owner))
        {error="Unknown or duplicate screen manifest: "+owner;return false;}
        if(source.empty()||source.size()>64*1024||source.find('\0')!=std::string::npos)
        {error="Invalid or oversized screen.json: "+owner;return false;}
        JsonTree tree;
        if(!tree.parse(source.data(),source.size())||!tree.root().isObject()||!validText(tree.root()["title"]))
        {error="screen.json requires a valid object and nonempty title: "+owner;return false;}
        manifests.push_back({owner,source});error.clear();return true;
    }
    namespace
    {
        // Bounded authoring metadata, not a second game runtime or scene schema.
        bool widgetFieldType(const std::string& type)
        {return type=="int"||type=="float"||type=="bool"||type=="string";}
        bool validWidgetField(const BlueprintDocument::Field& f)
        {return identifier(f.name)&&widgetFieldType(f.type)&&(!f.initialized||(f.value.size()<=256&&blueprintFieldDefaultValid(f.type,f.value)));}
        std::string widgetClassName(const std::string& id)
        {
            constexpr char hex[]="0123456789abcdef";std::string name="BP_Widget_";
            for(unsigned char ch:id){name+=hex[ch>>4];name+=hex[ch&15];}
            return name;
        }
        bool writeWidgetDefaults(JsonValue& item,const BlueprintDocument::VisualAsset& asset)
        {
            if(asset.independentScript)
            {
                auto* root=item.put("instanceRoot");if(!root)return false;root->setFlag(true);
                if(!text(item,"scriptClass",widgetClassName(asset.id)))return false;
            }
            if(asset.widgetFields.empty())return true;
            auto* fields=item.put("widgetLocals");if(!fields)return false;fields->setArray();
            for(const auto& f:asset.widgetFields)
            {
                auto* value=fields->add();if(!value||!text(*value,"name",f.name)||!text(*value,"type",f.type)||
                    !text(*value,"value",f.initialized?f.value:f.type=="bool"?"false":f.type=="string"?"":"0"))return false;
            }
            return true;
        }
        bool validVisualAssets(const std::vector<BlueprintDocument::VisualAsset>& assets,std::string& error)
        {
            if(assets.size()>128){error="Too many reusable visual assets.";return false;}
            std::unordered_map<std::string,size_t> ids;
            size_t bytes=0;
            for(size_t i=0;i<assets.size();++i)
            {
                const auto& a=assets[i];
                if(!blueprintAssetName(a.id,true)||!ids.emplace(a.id,i).second||
                    (a.kind!="actor"&&a.kind!="widget"&&a.kind!="theme"&&a.kind!="sequence"&&a.kind!="animation"&&a.kind!="state-machine")||a.title.empty()||a.title.size()>128||
                    std::any_of(a.title.begin(),a.title.end(),[](unsigned char c){return c<32||c==127;})||
                    a.source.empty()||a.source.size()>64*1024||a.source.find('\0')!=std::string::npos||
                    a.dependencies.size()>32)
                {error="Invalid or duplicate reusable visual asset: "+a.id;return false;}
                bytes+=a.source.size();
                if(bytes>512*1024){error="Reusable asset source budget exceeded.";return false;}
                JsonTree tree;
                if(!tree.parse(a.source.data(),a.source.size())||
                    (a.kind=="widget"?!tree.root().isArray():!tree.root().isObject()))
                {error="Invalid reusable visual asset JSON: "+a.id;return false;}
                if(a.independentScript&&(a.kind!="widget"||tree.root().count()!=1))
                {error="Independent widget scripts require one top-level widget.";return false;}
                if(!a.widgetFields.empty())
                {
                    if(a.kind!="widget"||a.widgetFields.size()>32||tree.root().count()!=1)
                    {error="Widget variables require one top-level widget and at most 32 fields.";return false;}
                    std::unordered_set<std::string> names;
                    for(const auto& f:a.widgetFields)if(!validWidgetField(f)||!names.insert(f.name).second)
                    {error="Invalid or duplicate widget variable: "+f.name;return false;}
                }
                if(a.kind=="animation"){PoseGraphAsset pose;if(!a.dependencies.empty()||!readPoseAsset(a.source,pose,error)){error="Invalid animation asset: "+a.id+" "+error;return false;}}
                if(a.kind=="state-machine"){PoseStateMachine machine;if(!a.dependencies.empty()||!readPoseStateMachine(a.source,machine,error)){error="Invalid state machine asset: "+a.id+" "+error;return false;}}
                if(a.kind=="sequence"){std::vector<BlueprintCameraKey> keys;if(!tree.root()["keys"].isString()||!blueprintCameraKeys(tree.root()["keys"].text(),keys,error)||!a.dependencies.empty()){error="Invalid camera sequence asset: "+a.id;return false;}}
            }
            for(const auto& a:assets)
            {
                std::unordered_set<std::string> seen;
                for(const auto& dependency:a.dependencies)
                {
                    const auto found=ids.find(dependency);
                    if(found==ids.end()||!seen.insert(dependency).second)
                    {error="Missing or duplicate visual asset dependency: "+a.id+" -> "+dependency;return false;}
                    if((a.kind=="widget"&&assets[found->second].kind=="actor")||a.kind=="theme"||assets[found->second].kind=="sequence"||assets[found->second].kind=="animation"||a.kind=="animation"||assets[found->second].kind=="state-machine"||a.kind=="state-machine")
                    {error="Invalid visual asset dependency kind: "+a.id;return false;}
                }
            }
            // Animation references are separate from the inheritance dependency
            // list. Validate stored references, including inherited overrides.
            for(const auto& a:assets)if(a.kind=="actor")
            {
                JsonTree tree;if(!tree.parse(a.source.data(),a.source.size()))return false;
                const auto check=[&](auto&& self,JsonTree::Value value)->bool
                {
                    for(auto child=value.first();child.exists();child=child.next())
                    {
                        if(std::string(child.key())=="animationBlueprint"&&child.type()!=JsonTree::Type::Null)
                        {
                            const auto found=ids.find(child.text());
                            if(!child.isString()||found==ids.end()||(assets[found->second].kind!="animation"&&assets[found->second].kind!="state-machine"))
                            {error="Missing Animation Blueprint reference in "+a.id;return false;}
                        }
                        if((child.isObject()||child.isArray())&&!self(self,child))return false;
                    }
                    return true;
                };
                if(!check(check,tree.root()))return false;
            }
            // Each definition must have a finite dependency tree. Memoize longest
            // path, not just visitation, so shared subgraphs cannot evade the limit.
            std::vector<unsigned> state(assets.size()),height(assets.size());
            const auto visit=[&](auto&& self,size_t i)->bool
            {
                if(state[i]==1){error="Cyclic visual asset dependency: "+assets[i].id;return false;}
                if(state[i]==2)return true;
                state[i]=1;height[i]=1;
                for(const auto& dep:assets[i].dependencies)
                {
                    const size_t child=ids.at(dep);
                    if(!self(self,child))return false;
                    height[i]=std::max(height[i],height[child]+1);
                    if(height[i]>16){error="Visual asset dependency nesting limit exceeded: "+assets[i].id;return false;}
                }
                state[i]=2;return true;
            };
            for(size_t i=0;i<assets.size();++i)if(!visit(visit,i))return false;
            error.clear();return true;
        }
    }
    const BlueprintDocument::VisualAsset* BlueprintDocument::visualAsset(const std::string& id)const
    {
        const auto it=std::find_if(m_visualAssets.begin(),m_visualAssets.end(),[&](const VisualAsset& a){return a.id==id;});
        return it==m_visualAssets.end()?nullptr:&*it;
    }
    bool BlueprintDocument::replaceVisualAssets(const std::vector<VisualAsset>& assets,std::string& error)
    {
        if(!validVisualAssets(assets,error))return false;
        // Copy before recording to permit replacing from a reference into this document.
        auto next=assets;
        unsigned serial=m_visualSerial;
        for(const auto& a:next)
        {
            const auto prefix=a.kind+"-";
            if(a.id.rfind(prefix,0)!=0)continue;
            const auto suffix=a.id.substr(prefix.size());
            if(!suffix.empty()&&suffix.size()<=9&&suffix.find_first_not_of("0123456789")==std::string::npos)
                serial=std::max(serial,static_cast<unsigned>(std::strtoul(suffix.c_str(),nullptr,10)));
        }
        recordGraphList();m_visualAssets=std::move(next);m_visualSerial=serial;return true;
    }
    bool BlueprintDocument::createVisualAsset(const std::string& kind,std::string& id,std::string& error)
    {
        if(kind!="actor"&&kind!="widget"&&kind!="theme"&&kind!="sequence"&&kind!="animation"&&kind!="state-machine"){error="Unknown visual asset kind.";return false;}
        if(m_visualAssets.size()>=128){error="Visual asset limit reached.";return false;}
        // The ID is independent of the user-facing name. At this stage there
        // are no external scene-instance references; dependency links are checked.
        if(m_visualSerial>=999999999){error="Visual asset ID limit reached.";return false;}
        const std::string next=kind+"-"+std::to_string(m_visualSerial+1);
        auto assets=m_visualAssets;
        assets.push_back({next,kind,kind=="actor"?"New Actor":kind=="theme"?"New Theme":kind=="sequence"?"New Camera Sequence":"New Widget",
            kind=="actor"?"{\"entities\":[{\"name\":\"Root\",\"shape\":\"box\",\"size\":[1,1,1]}]}":kind=="theme"?"{\"styles\":{}}":kind=="sequence"?"{\"keys\":\"0,0,2,8,0,1,0,60,0;3,5,3,5,0,1,0,50,0;6,0,2,4,0,1,0,60,0\"}":"[]",{}});
        if(kind=="animation")
        {
            assets.back().title="New Animation Blueprint";
            if(!writePoseAsset(defaultPoseAsset(),assets.back().source,error))return false;
        }
        if(kind=="state-machine")
        {
            assets.back().title="New Animation State Machine";
            if(!writePoseStateMachine(defaultPoseStateMachine(),assets.back().source,error))return false;
        }
        if(!replaceVisualAssets(assets,error))return false;
        id=next;return true;
    }
    bool BlueprintDocument::animationPoseAsset(const std::string& id,PoseGraphAsset& pose,std::string& error)const
    {
        const auto* asset=visualAsset(id);
        if(!asset||asset->kind!="animation"){error="Unknown animation asset.";return false;}
        return readPoseAsset(asset->source,pose,error);
    }
    bool BlueprintDocument::setAnimationPoseAsset(const std::string& id,const PoseGraphAsset& pose,std::string& error)
    {
        std::string source;if(!writePoseAsset(pose,source,error))return false;
        auto assets=m_visualAssets;
        for(auto& a:assets)if(a.id==id&&a.kind=="animation")
        {
            if(a.source==source){error.clear();return true;}
            a.source=source;return replaceVisualAssets(assets,error);
        }
        error="Unknown animation asset.";return false;
    }
    bool BlueprintDocument::animationStateAsset(const std::string& id,PoseStateMachine& machine,std::string& error)const
    {
        const auto* asset=visualAsset(id);
        if(!asset||asset->kind!="state-machine"){error="Unknown state machine asset.";return false;}
        return readPoseStateMachine(asset->source,machine,error);
    }
    bool BlueprintDocument::setAnimationStateAsset(const std::string& id,const PoseStateMachine& machine,std::string& error)
    {
        std::string source;if(!writePoseStateMachine(machine,source,error))return false;
        auto assets=m_visualAssets;
        for(auto& a:assets)if(a.id==id&&a.kind=="state-machine")
        {
            if(a.source==source){error.clear();return true;}
            a.source=source;return replaceVisualAssets(assets,error);
        }
        error="Unknown state machine asset.";return false;
    }
    bool BlueprintDocument::cameraSequenceKeys(const std::string& id,std::vector<BlueprintCameraKey>& keys,std::string& error) const
    {
        const auto* asset=visualAsset(id);JsonTree tree;
        if(!asset||asset->kind!="sequence"||!tree.parse(asset->source.data(),asset->source.size())){error="Unknown camera sequence: "+id;return false;}
        return blueprintCameraKeys(tree.root()["keys"].text(),keys,error);
    }
    bool BlueprintDocument::setCameraSequenceKeys(const std::string& id,const std::vector<BlueprintCameraKey>& keys,std::string& error)
    {
        const auto raw=blueprintCameraKeyText(keys);std::vector<BlueprintCameraKey> checked;if(!blueprintCameraKeys(raw,checked,error))return false;
        auto assets=m_visualAssets;for(auto& asset:assets)if(asset.id==id&&asset.kind=="sequence")
        {const auto source="{\"keys\":\""+raw+"\"}";if(asset.source==source){error.clear();return true;}asset.source=source;return replaceVisualAssets(assets,error);}
        error="Unknown camera sequence.";return false;
    }
    bool BlueprintDocument::promoteCameraSequence(size_t graph,size_t node,const std::string& title,const std::vector<BlueprintCameraKey>& keys,std::string& id,std::string& error)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()||graphs[graph].nodes[node].kind!="camera:sequence"){error="Select a camera sequence node.";return false;}
        const auto raw=blueprintCameraKeyText(keys);std::vector<BlueprintCameraKey> checked;if(!blueprintCameraKeys(raw,checked,error))return false;
        if(m_visualSerial>=999999999){error="Asset ID limit reached.";return false;}
        const auto next="sequence-"+std::to_string(m_visualSerial+1);auto assets=m_visualAssets;
        assets.push_back({next,"sequence",title,"{\"keys\":\""+raw+"\"}",{}});
        if(!validVisualAssets(assets,error))return false;
        recordGraphList();m_visualAssets=std::move(assets);++m_visualSerial;auto& values=graphs[graph].nodes[node].values;
        auto at=std::find_if(values.begin(),values.end(),[](const InputValue& v){return v.pin=="asset";});
        if(at==values.end())values.push_back({"asset",next});else at->value=next;
        id=next;error.clear();return true;
    }
    bool BlueprintDocument::placeCameraSequence(const std::string& owner,const std::string& id,size_t& graph,size_t& node,std::string& error)
    {
        std::vector<BlueprintCameraKey> keys;if(!cameraSequenceKeys(id,keys,error))return false;
        size_t index=0;for(;index<graphs.size();++index)if(graphs[index].owner==owner&&graphs[index].name=="update")break;
        if(index==graphs.size()){error="Scene has no Update graph.";return false;}
        BlueprintDocument staged;staged.graphs=graphs;staged.name=name;staged.assetRoot=assetRoot;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        const auto ni=staged.graphs[index].nodes.size();
        if(!staged.addNode(index,"camera:sequence",300.f,80.f+static_cast<float>(ni)*100.f,error)||!staged.setInputValue(index,ni,"asset",id,error))return false;
        if(ni==1&&!staged.connect(index,0,"then",ni,"in",error))return false;
        recordGraphList();graphs=std::move(staged.graphs);m_nextId=staged.m_nextId;graph=index;node=ni;error.clear();return true;
    }
    bool BlueprintDocument::renameVisualAsset(const std::string& id,const std::string& title,std::string& error)
    {
        auto next=m_visualAssets;
        for(auto& a:next)if(a.id==id)
        {
            if(a.title==title){error.clear();return true;}
            a.title=title;return replaceVisualAssets(next,error);
        }
        error="Visual asset not found.";return false;
    }
    bool BlueprintDocument::removeVisualAsset(const std::string& id,std::string& error)
    {
        for(const auto& graph:graphs)if(graph.widgetAsset==id){error="Remove the widget's authored graphs before deleting this asset.";return false;}
        for(const auto& g:graphs)for(const auto& node:g.nodes)if(node.kind=="ui:load-asset"||node.kind=="actor:spawn-asset"||node.kind=="camera:sequence")
            for(const auto& v:node.values)if((v.pin=="id"||v.pin=="asset")&&v.value==id)
            {error="Remove linked nodes before deleting this asset.";return false;}
        auto next=m_visualAssets;
        const auto at=std::find_if(next.begin(),next.end(),[&](const VisualAsset& a){return a.id==id;});
        if(at==next.end()){error="Visual asset not found.";return false;}
        next.erase(at);return replaceVisualAssets(next,error);
    }
    namespace
    {
        const char* const widgetKinds[]={"component","column","sizeBox","scaleBox","row","grid","stack","scroll","label","paragraph","image","button","toggle","slider","progress","choice","field","list","tabs","space","line","custom"};
        const char* widgetKind(const JsonValue& item)
        {
            if(item.type()!=JsonValue::Type::Object)return nullptr;
            for(const char* kind:widgetKinds)if(item.find(kind))return kind;
            return nullptr;
        }
        JsonValue* widgetChildren(JsonValue& item)
        {
            const char* kind=widgetKind(item);
            if(!kind)return nullptr;
            const std::string k=kind;
            if(k!="column"&&k!="sizeBox"&&k!="scaleBox"&&k!="row"&&k!="grid"&&k!="stack"&&k!="scroll"&&k!="button")return nullptr;
            auto* children=item.find(kind);
            return children&&children->type()==JsonValue::Type::Array?children:nullptr;
        }
        struct WidgetMatch {JsonValue* item=nullptr;JsonValue* siblings=nullptr;u32 index=0;unsigned matches=0;};
        void findVisualWidget(JsonValue& value,const std::string& id,WidgetMatch& out,JsonValue* siblings=nullptr,u32 index=0)
        {
            if(widgetKind(value))
            {
                const auto* key=value.find("id");
                if(key&&key->type()==JsonValue::Type::String&&key->text()==id)
                {out.item=&value;out.siblings=siblings;out.index=index;++out.matches;}
            }
            if(value.type()==JsonValue::Type::Array||value.type()==JsonValue::Type::Object)
                for(u32 n=0;n<value.count();++n)if(auto* child=value.at(n))
                    findVisualWidget(*child,id,out,value.type()==JsonValue::Type::Array?&value:nullptr,n);
        }
    }
    bool BlueprintDocument::appendVisualWidget(const std::string& id,const std::string& kind,const std::string& label,std::string& error,const std::string& parent,std::string* addedId)
    {
        const bool container=kind=="column"||kind=="sizeBox"||kind=="scaleBox"||kind=="row"||kind=="grid"||kind=="stack"||kind=="scroll";
        if(!container&&kind!="component"&&kind!="label"&&kind!="button"&&kind!="progress"&&kind!="toggle"&&kind!="slider"&&kind!="field"&&kind!="space"&&kind!="paragraph"&&kind!="image"&&kind!="line")
        {error="Unsupported palette widget.";return false;}
        if(kind=="image"&&(label.empty()||(label.rfind("asset:",0)!=0&&label.rfind("shared:",0)!=0&&label.rfind("engine:",0)!=0&&label.rfind("global:",0)!=0))){error="Choose an asset:, shared: or engine: image path.";return false;}
        if(kind=="component"&&(!visualAsset(label)||visualAsset(label)->kind!="widget"||label==id))
        {error="Choose a different reusable widget asset ID.";return false;}
        if(label.size()>128||std::any_of(label.begin(),label.end(),[](unsigned char ch){return ch<32||ch==127;}))
        {error="Widget text is too long or contains control characters.";return false;}
        auto next=m_visualAssets;
        for(auto& a:next)if(a.id==id&&a.kind=="widget")
        {
            JsonValue root;
            if(!root.parse(a.source.data(),a.source.size(),error)||root.type()!=JsonValue::Type::Array)
            {error="Invalid widget page.";return false;}
            JsonValue* list=&root;
            if(!parent.empty())
            {
                WidgetMatch match;findVisualWidget(root,parent,match);
                if(match.matches!=1||!(list=widgetChildren(*match.item)))
                {error="Select a unique container widget or the page root.";return false;}
                if((match.item->find("sizeBox")||match.item->find("scaleBox"))&&list->count()){error="A Size Box or Scale Box supports only one child.";return false;}
            }
            if(list->count()>=64){error="Container widget limit reached.";return false;}
            std::string widgetId;
            for(unsigned n=1;n<=4096;++n)
            {
                widgetId="item-"+std::to_string(n);
                WidgetMatch match;findVisualWidget(root,widgetId,match);if(!match.matches)break;
                if(n==4096){error="No free widget ID.";return false;}
            }
            JsonValue item;
            if(!text(item,"id",widgetId))return false;
            auto* layoutMode=item.put("studioLayout");if(!layoutMode)return false;layoutMode->setFlag(true);
            if(container)
            {
                auto* children=item.put(kind);if(!children)return false;children->setArray();
                if(kind=="grid"&&!number(item,"columns",2))return false;
                if(kind=="sizeBox"&&(!number(item,"width",160)||!number(item,"height",64)))return false;
                if(kind=="scaleBox"&&(!number(item,"width",240)||!number(item,"height",120)))return false;
            }
            else if(kind=="progress"||kind=="slider")
            {
                if(!number(item,kind.c_str(),0.75)||!number(item,"low",0)||!number(item,"high",1))return false;
            }
            else if(kind=="space"||kind=="line"){if(!number(item,kind.c_str(),kind=="space"?24:1))return false;}
            else if(kind=="component")
            {
                if(!text(item,"component",label))return false;
                if(std::find(a.dependencies.begin(),a.dependencies.end(),label)==a.dependencies.end())a.dependencies.push_back(label);
            }
            else if(!text(item,kind.c_str(),label.empty()?((kind=="label"||kind=="paragraph")?"Text":kind=="button"?"Button":kind=="field"?"":"Toggle"):label))return false;
            auto* added=list->add();if(!added||!added->setCopy(item)){error="Widget hierarchy is too deep.";return false;}
            a.source=root.write(true);
            if(kind=="component")
            {
                if(!validVisualAssets(next,error))return false;
                BlueprintDocument staged;staged.m_visualAssets=next;std::string resolved;
                if(!staged.visualWidgetPage(id,resolved,error))return false;
            }
            if(!replaceVisualAssets(next,error))return false;
            if(addedId)*addedId=widgetId;
            return true;
        }
        error="Select a widget page first.";return false;
    }
    bool BlueprintDocument::removeVisualWidgetComponent(const std::string& id,const std::string& widget,std::string& error)
    {
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;if(!root.parse(page.source.data(),page.source.size(),error))return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(match.matches!=1||!match.siblings||!match.item->find("component"))
            {error="Select a linked widget component.";return false;}
            const std::string target=match.item->find("component")->text();
            match.siblings->removeAt(match.index);
            const auto used=[&](auto&& self,const JsonValue& node)->bool
            {
                if(const auto* ref=node.find("component");ref&&ref->text()==target)return true;
                if(node.type()==JsonValue::Type::Array||node.type()==JsonValue::Type::Object)
                    for(u32 i=0;i<node.count();++i)if(self(self,*node.at(i)))return true;
                return false;
            };
            if(!used(used,root))page.dependencies.erase(std::remove(page.dependencies.begin(),page.dependencies.end(),target),page.dependencies.end());
            page.source=root.write(true);return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::deleteVisualWidget(const std::string& id,const std::string& widget,std::string& error)
    {
        if(widget.empty()){error="Page Root cannot be deleted.";return false;}
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;if(!root.parse(page.source.data(),page.source.size(),error))return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(match.matches!=1||!match.siblings){error="Select a unique authored widget.";return false;}
            const auto collect=[&](auto&& self,const JsonValue& node,std::vector<std::string>& refs)->void
            {
                if(const auto* component=node.find("component");component&&!component->text().empty())refs.push_back(component->text());
                if(node.type()==JsonValue::Type::Array||node.type()==JsonValue::Type::Object)
                    for(u32 i=0;i<node.count();++i)self(self,*node.at(i),refs);
            };
            std::vector<std::string> removed,remaining;
            collect(collect,*match.item,removed);
            match.siblings->removeAt(match.index);
            collect(collect,root,remaining);
            for(const auto& target:removed)
                if(std::find(remaining.begin(),remaining.end(),target)==remaining.end())
                    page.dependencies.erase(std::remove(page.dependencies.begin(),page.dependencies.end(),target),page.dependencies.end());
            page.source=root.write(true);return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::visualWidgetPage(const std::string& id,std::string& source,std::string& error)const
    {
        unsigned nodes=0;std::unordered_set<std::string> names;
        const auto expand=[&](auto&& self,const std::string& assetId,const std::string& prefix,unsigned depth,JsonValue& root)->bool
        {
            const auto* page=visualAsset(assetId);
            if(!page||page->kind!="widget"||depth>8){error="Invalid widget component or nesting limit: "+assetId;return false;}
            if(!root.parse(page->source.data(),page->source.size(),error)||root.type()!=JsonValue::Type::Array)
            {error="Invalid widget component page: "+assetId;return false;}
            const auto walk=[&](auto&& visit,JsonValue& node)->bool
            {
                if(const auto* kind=widgetKind(node);kind)
                {
                    if(++nodes>256){error="Expanded widget count exceeds 256.";return false;}
                    auto* name=node.find("id");
                    std::string qualified;
                    if(name&&name->type()==JsonValue::Type::String&&!name->text().empty())
                    {
                        qualified=prefix+name->text();
                        if(qualified.size()>128||!names.insert(qualified).second){error="Duplicate or excessive expanded widget ID: "+qualified;return false;}
                        name->setText(qualified);
                    }
                    if(!prefix.empty())for(const char* property:uiNavigationProperties)
                    {
                        auto* rule=node.find(property);
                        if(rule&&rule->type()==JsonValue::Type::String&&!rule->text().empty()&&rule->text()!="@stop"&&rule->text()!="@auto")
                        {
                            const auto target=prefix+rule->text();
                            if(!uiNavigationTarget(target)){error="Expanded navigation target exceeds 128 characters.";return false;}
                            rule->setText(target);
                        }
                    }
                    if(std::string(kind)=="component")
                    {
                        const auto* ref=node.find("component");
                        if(qualified.empty()||!ref||ref->type()!=JsonValue::Type::String||
                            std::find(page->dependencies.begin(),page->dependencies.end(),ref->text())==page->dependencies.end())
                        {error="Widget component requires a stable ID and declared dependency.";return false;}
                        const std::string target=ref->text();JsonValue nested;
                        if(!self(self,target,qualified+"/",depth+1,nested))return false;
                        node.remove("component");
                        auto* boundary=node.put("instanceRoot");if(!boundary)return false;boundary->setFlag(true);
                        const auto* component=visualAsset(target);
                        if(!component||!writeWidgetDefaults(node,*component))return false;
                        auto* content=node.put("column");
                        if(!content||!content->setCopy(nested)){error="Expanded widget nesting limit exceeded.";return false;}
                        return true;
                    }
                }
                if(node.type()==JsonValue::Type::Array||node.type()==JsonValue::Type::Object)
                    for(u32 i=0;i<node.count();++i)if(!visit(visit,*node.at(i)))return false;
                return true;
            };
            if(!walk(walk,root))return false;
            if(depth==0&&(!page->widgetFields.empty()||page->independentScript)&&(root.count()!=1||!writeWidgetDefaults(*root.at(0),*page)))
            {error="Widget variables require a single instance root.";return false;}
            return true;
        };
        const auto* page=visualAsset(id);
        if(!page||page->kind!="widget"){error="Select a widget page.";return false;}
        const bool nested=std::any_of(page->dependencies.begin(),page->dependencies.end(),[&](const std::string& dep){const auto* a=visualAsset(dep);return a&&a->kind=="widget";});
        if(!nested&&page->widgetFields.empty()&&!page->independentScript){source=page->source;error.clear();return true;}
        JsonValue root;if(!expand(expand,id,"",0,root))return false;
        source=root.write(true);if(source.size()>64*1024){error="Expanded widget page exceeds 64 KiB.";return false;}
        error.clear();return true;
    }
    bool BlueprintDocument::setVisualWidgetProperty(const std::string& id,const std::string& widget,const std::string& property,const std::string& value,std::string& error)
    {
        auto assets=m_visualAssets;
        for(auto& asset:assets)if(asset.id==id&&asset.kind=="widget")
        {
            JsonValue root;if(!root.parse(asset.source.data(),asset.source.size(),error))return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(match.matches!=1){error="Select a widget with a unique ID.";return false;}
            auto& item=*match.item;
            if(property=="offsetX"||property=="offsetY")
            {
                const auto* offset=item.find("offset");
                const auto axis=property=="offsetX"?0u:1u;
                const auto other=offset&&offset->at(1u-axis)?std::to_string(offset->at(1u-axis)->number()):std::string("0");
                return setVisualWidgetProperty(id,widget,"offset",axis==0?value+","+other:other+","+value,error);
            }
            const std::string allowed="|text|style|translateX|translateY|width|height|minWidth|maxWidth|minHeight|maxHeight|gridSlot|scaleMode|screenRules|backImage|fillImage|shineImage|frameImage|maskImage|fillMode|shineBlend|lowColor|trailColor|lowAt|shineSpeed|segments|bindTo|bindMax|fontFile|fontSize|bold|italic|underline|fontQuality|renderSize|supersample|shadowColor|shadowX|shadowY|outlineColor|outlineWidth|navUp|navDown|navLeft|navRight|gap|grow|padding|value|low|high|step|columnWidth|rowHeight|columns|count|align|justify|self|visible|enabled|checked|wrap|anchor|offset|";
            if(property.empty()||property.find('|')!=std::string::npos||allowed.find("|"+property+"|")==std::string::npos)
            {error="Unsupported widget property.";return false;}
            if(property=="bindTo"&&!value.empty()&&!identifier(value)){error="Choose a variable of this screen.";return false;}
            if(property=="bindMax"&&!value.empty()&&(!literal("literal:float",value)||std::strtod(value.c_str(),nullptr)<=0)){error="Enter a number above 0.";return false;}
            if(property=="screenRules")
            {
                ScreenRules rules;
                if(value.empty())item.remove("screenRules");
                else if(!parseScreenRules(value,rules,error))return false;
                else if(!text(item,"screenRules",value))return false;
            }
            else if(property=="scaleMode")
            {
                if(!item.find("scaleBox")){error="Scale mode requires a Scale Box.";return false;}
                if(value.empty())item.remove("scaleMode");
                else if(uiScaleMode(value.c_str())==UiScaleMode::None){error="Use fit or down-only.";return false;}
                else if(!text(item,"scaleMode",value))return false;
            }
            else if(uiNavigationIndex(property)>=0)
            {
                if(!uiNavigationTarget(value)){error="Navigation target must be a widget ID, @stop, or blank for automatic.";return false;}
                if(value.empty()||value=="@auto")item.remove(property.c_str());
                else if(!text(item,property.c_str(),value))return false;
            }
            else if(property=="gridSlot")
            {
                const auto parent=[&](auto&& self,JsonValue& node)->bool
                {
                    if(node.find("grid")==match.siblings&&match.siblings)return true;
                    if(node.type()==JsonValue::Type::Array||node.type()==JsonValue::Type::Object)
                        for(u32 n=0;n<node.count();++n)if(self(self,*node.at(n)))return true;
                    return false;
                };
                if(value.empty())item.remove("gridSlot");
                else
                {
                    if(!parent(parent,root)){error="Grid slot requires a Grid parent.";return false;}
                    int parts[4]={};size_t start=0;
                    for(unsigned i=0;i<4;++i)
                    {
                        const auto comma=value.find(',',start);
                        if((i<3)!=(comma!=std::string::npos)){error="Enter row,column,rowSpan,columnSpan.";return false;}
                        const auto part=value.substr(start,comma==std::string::npos?comma:comma-start);
                        char* end=nullptr;const double n=std::strtod(part.c_str(),&end);
                        if(end==part.c_str()){error="Enter integer grid coordinates.";return false;}
                        while(*end==' '||*end=='\t')++end;
                        if(*end||!std::isfinite(n)||n<0||n>256||std::floor(n)!=n){error="Enter integer grid coordinates.";return false;}
                        parts[i]=static_cast<int>(n);start=comma==std::string::npos?value.size():comma+1;
                    }
                    const GridSlot slot{parts[0],parts[1],parts[2],parts[3]};
                    if(!slot.valid()){error="Grid supports 64 columns and 256 rows; spans must stay within bounds.";return false;}
                    auto* field=item.put("gridSlot");if(!field)return false;field->setArray();
                    for(int n:parts){auto* part=field->add();if(!part)return false;part->setNumber(n);}
                }
            }
            else if(property=="anchor"||property=="offset")
            {
                const auto isStackParent=[&](auto&& self,JsonValue& node)->bool
                {
                    if(node.find("stack")==match.siblings&&match.siblings)return true;
                    if(node.type()==JsonValue::Type::Array||node.type()==JsonValue::Type::Object)
                        for(u32 n=0;n<node.count();++n)if(self(self,*node.at(n)))return true;
                    return false;
                };
                if(!value.empty()&&!isStackParent(isStackParent,root)){error="Anchors and offsets require a Stack parent.";return false;}
                if(value.empty())
                {
                    item.remove(property.c_str());
                    if(property=="anchor")item.remove("offset");
                }
                else if(property=="anchor")
                {
                    const std::string names="|top-left|top-center|top-right|middle-left|center|middle-right|bottom-left|bottom-center|bottom-right|stretch-x|stretch-y|stretch-both|";
                    if(value.find('|')!=std::string::npos||names.find("|"+value+"|")==std::string::npos)
                    {error="Choose a named point or stretch anchor.";return false;}
                    if(!text(item,"anchor",value))return false;
                }
                else
                {
                    if(!item.find("anchor")){error="Choose an anchor first.";return false;}
                    std::vector<std::string> xy;
                    if(!blueprintInputComponents("Vec2",value,xy)){error="Enter X,Y offset.";return false;}
                    auto* field=item.put("offset");if(!field)return false;field->setArray();
                    for(const auto& axis:xy)
                    {
                        const double n=std::strtod(axis.c_str(),nullptr);
                        if(!std::isfinite(n)||std::abs(n)>100000){error="Offset outside supported range.";return false;}
                        auto* part=field->add();if(!part)return false;part->setNumber(n);
                    }
                }
            }
            else if(value.empty()&&property!="text")item.remove(property.c_str());
            else if(std::string("|fontFile|fontSize|bold|italic|underline|fontQuality|renderSize|supersample|shadowColor|shadowX|shadowY|outlineColor|outlineWidth|").find("|"+property+"|")!=std::string::npos)
            {
                bool lettered=false;
                for(const char* kind:{"label","paragraph","button","toggle","field","choice","tabs","list"})lettered=lettered||item.find(kind);
                if(!lettered){error="Only widgets with text have font settings.";return false;}
                if(property=="bold"||property=="italic"||property=="underline")
                {
                    if(value!="true"&&value!="false"){error="Use true or false.";return false;}
                    auto* field=item.put(property.c_str());if(!field)return false;field->setFlag(value=="true");
                }
                else if(property=="renderSize"||property=="supersample")
                {
                    char* end=nullptr;const double n=std::strtod(value.c_str(),&end);
                    const bool render=property=="renderSize";
                    if(end==value.c_str()||*end||std::floor(n)!=n||n<(render?8:1)||n>(render?190:4))
                    {error=render?"Render size is 8 to 190 pixels.":"Supersampling is 1 to 4.";return false;}
                    auto* field=item.put(property.c_str());if(!field)return false;field->setNumber(n);
                }
                else if(property=="fontSize"||property=="shadowX"||property=="shadowY"||property=="outlineWidth")
                {
                    char* end=nullptr;const double n=std::strtod(value.c_str(),&end);
                    const bool size=property=="fontSize",line=property=="outlineWidth";
                    if(end==value.c_str()||*end||!std::isfinite(n)||n<(size?4:line?0:-100)||n>(size?160:line?16:100))
                    {error=size?"Text size is 4 to 160.":line?"Outline width is 0 to 16.":"Shadow distance is -100 to 100.";return false;}
                    auto* field=item.put(property.c_str());if(!field)return false;field->setNumber(n);
                }
                else
                {
                    UiTextLook check;
                    if(property=="fontQuality"&&!check.setQuality(value.c_str())){error="Use normal or crisp.";return false;}
                    if(property=="fontFile"&&value.rfind("asset:",0)!=0&&value.rfind("shared:",0)!=0&&value.rfind("engine:",0)!=0&&value.rfind("global:",0)!=0)
                    {error="Start the font name with asset: or shared:";return false;}
                    if(value.size()>95||!text(item,property.c_str(),value))return false;
                }
            }
            else if(property=="bindTo"||property=="bindMax")
            {
                const bool meter=item.find("progress");
                if(property=="bindMax"?!meter:!(meter||item.find("label")||item.find("paragraph")||item.find("button"))){error="Only bars and text can follow a variable.";return false;}
                auto* field=item.put(property.c_str());if(!field)return false;
                if(property=="bindMax")field->setNumber(std::strtod(value.c_str(),nullptr));else if(!text(item,property.c_str(),value))return false;
            }
            else if(std::string("|backImage|fillImage|shineImage|frameImage|maskImage|fillMode|shineBlend|lowColor|trailColor|lowAt|shineSpeed|segments|").find("|"+property+"|")!=std::string::npos)
            {
                if(!item.find("progress")){error="Only a Meter (progress bar) has that setting.";return false;}
                if(property=="lowAt"||property=="shineSpeed"||property=="segments")
                {
                    char* end=nullptr;const double n=std::strtod(value.c_str(),&end);
                    if(end==value.c_str()||*end||!std::isfinite(n)||n<-100||n>100){error="Enter a number.";return false;}
                    auto* field=item.put(property.c_str());if(!field)return false;field->setNumber(n);
                }
                else
                {
                    UiMeter check;
                    if(property=="fillMode"&&!check.setFill(value.c_str())){error="Choose a fill direction.";return false;}
                    if(property=="shineBlend"&&!check.setShineBlend(value.c_str())){error="Choose a blend.";return false;}
                    if(property.ends_with("Image")&&value.rfind("asset:",0)!=0&&value.rfind("shared:",0)!=0&&value.rfind("engine:",0)!=0&&value.rfind("global:",0)!=0)
                    {error="Start the picture name with asset: or shared:";return false;}
                    if(value.size()>160||!text(item,property.c_str(),value))return false;
                }
            }
            else if(property=="text"||property=="style")
            {
                if(value.size()>128||std::any_of(value.begin(),value.end(),[](unsigned char ch){return ch<32||ch==127;}))
                {error="Invalid widget text or style.";return false;}
                if(!text(item,property.c_str(),value))return false;
            }
            else if(property=="padding"&&value.find(',')!=std::string::npos)
            {
                std::vector<double> values;
                size_t start=0;
                while(start<=value.size())
                {
                    const auto comma=value.find(',',start);
                    auto part=value.substr(start,comma==std::string::npos?comma:comma-start);
                    const auto first=part.find_first_not_of(" \t"),last=part.find_last_not_of(" \t");
                    if(first==std::string::npos){error="Enter two or four padding numbers.";return false;}
                    part=part.substr(first,last-first+1);
                    if(!literal("literal:float",part)){error="Enter finite padding numbers.";return false;}
                    const double n=std::strtod(part.c_str(),nullptr);
                    if(n<0||n>100000){error="Padding outside supported range.";return false;}
                    values.push_back(n);
                    if(values.size()>4){error="Enter two or four padding numbers.";return false;}
                    if(comma==std::string::npos)break;
                    start=comma+1;
                }
                if(values.size()!=2&&values.size()!=4){error="Enter two or four padding numbers.";return false;}
                auto* field=item.put("padding");if(!field)return false;field->setArray();
                for(double n:values){auto* part=field->add();if(!part)return false;part->setNumber(n);}
            }
            else if(property=="translateX"||property=="translateY"||property=="width"||property=="height"||property=="minWidth"||property=="maxWidth"||property=="minHeight"||property=="maxHeight"||property=="gap"||property=="grow"||property=="padding"||property=="value"||property=="low"||property=="high"||property=="step"||property=="columns"||property=="count"||property=="columnWidth"||property=="rowHeight")
            {
                if(!literal("literal:float",value)){error="Enter a finite number.";return false;}
                const double n=std::strtod(value.c_str(),nullptr);
                if((property!="value"&&property!="low"&&property!="high"&&property!="translateX"&&property!="translateY"&&n<0)||std::abs(n)>100000||
                    (property=="columns"&&(std::floor(n)!=n||n>256))||(property=="count"&&(std::floor(n)!=n||n>4096)))
                {error="Widget property outside supported range.";return false;}
                if(!number(item,property.c_str(),n))return false;
            }
            else if(property=="align"||property=="justify"||property=="self")
            {
                if(value!="start"&&value!="center"&&value!="end"&&value!="stretch"&&value!="spread")
                {error="Use start, center, end, stretch or spread.";return false;}
                if(!text(item,property.c_str(),value))return false;
            }
            else if(property=="visible"||property=="enabled"||property=="checked"||property=="wrap")
            {
                if(value!="true"&&value!="false"){error="Use true or false.";return false;}
                auto* field=item.put(property);if(!field)return false;field->setFlag(value=="true");
            }
            else {error="Unsupported widget property.";return false;}
            if(property=="visible"||property=="enabled"){auto* layoutMode=item.put("studioLayout");if(!layoutMode)return false;layoutMode->setFlag(true);}
            const auto changed=root.write(true);if(changed==asset.source){error.clear();return true;}
            asset.source=changed;return replaceVisualAssets(assets,error);
        }
        error="Select a widget page.";return false;
    }
    bool BlueprintDocument::setWidgetKey(const std::string& id,const std::string& widget,const std::string& track,const std::string& value,float time,std::string& error)
    {
        const char* tracks[]={"x","y","scale","opacity","rotation"};
        const double low[]={-10000,-10000,0.05,0,-3600},high[]={10000,10000,4,1,3600};
        auto assets=m_visualAssets;
        for(auto& asset:assets)if(asset.id==id&&asset.kind=="widget")
        {
            JsonValue root;if(!root.parse(asset.source.data(),asset.source.size(),error))return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(match.matches!=1){error="Select a unique widget.";return false;}
            auto* a=match.item->find("animation");
            if(a&&a->type()!=JsonValue::Type::Object){error="Invalid animation object.";return false;}
            if(!a){a=match.item->put("animation");if(!a||!number(*a,"duration",2))return false;}
            const auto* d=a->find("duration");const double duration=d?d->number():2;
            if(!std::isfinite(duration)||duration<0.01||duration>60){error="Invalid duration.";return false;}
            if(track=="duration")
            {
                if(!literal("literal:float",value)){error="Enter a duration in seconds.";return false;}
                const double n=std::strtod(value.c_str(),nullptr);
                if(n<0.01||n>60){error="Duration must be 0.01 to 60 seconds.";return false;}
                for(const auto* trackName:tracks)if(const auto* keys=a->find(trackName))
                    for(u32 j=0;j<keys->count();++j)if(keys->at(j)->at(0)->number()>n)
                    {error="Remove keys beyond the new duration first.";return false;}
                if(!number(*a,"duration",n))return false;
            }
            else if(track=="loop"||track=="autoPlay")
            {
                if(value!="true"&&value!="false"){error="Use true or false.";return false;}
                auto* v=a->put(track);if(!v)return false;v->setFlag(value=="true");
            }
            else
            {
                size_t index=0;while(index<5&&track!=tracks[index])++index;
                if(index==5||!std::isfinite(time)||time<0||time>duration+0.00001){error="Invalid track or key time.";return false;}
                double n=0;
                if(!value.empty())
                {
                    if(!literal("literal:float",value)){error="Enter a finite key value.";return false;}
                    n=std::strtod(value.c_str(),nullptr);
                    if(n<low[index]||n>high[index]){error="Key value outside supported range.";return false;}
                }
                const double t=std::min<double>(duration,time);
                std::vector<std::pair<double,double>> keys;
                if(const auto* prior=a->find(track.c_str()))
                {
                    if(prior->type()!=JsonValue::Type::Array||prior->count()>64){error="Invalid track.";return false;}
                    for(u32 j=0;j<prior->count();++j)
                    {
                        auto* key=prior->at(j);
                        if(!key||key->type()!=JsonValue::Type::Array||key->count()!=2){error="Invalid key.";return false;}
                        const double old=key->at(0)->number();
                        if(std::abs(old-t)>0.00001)keys.emplace_back(old,key->at(1)->number());
                    }
                }
                if(!value.empty())keys.emplace_back(t,n);
                if(keys.size()>64){error="A track supports 64 keys.";return false;}
                std::sort(keys.begin(),keys.end());
                if(keys.empty())a->remove(track.c_str());
                else
                {
                    auto* out=a->put(track);if(!out)return false;out->setArray();
                    for(const auto& k:keys)
                    {
                        auto* pair=out->add();if(!pair)return false;pair->setArray();
                        auto* first=pair->add();if(!first)return false;first->setNumber(k.first);
                        auto* second=pair->add();if(!second)return false;second->setNumber(k.second);
                    }
                }
            }
            const auto changed=root.write(true);if(changed==asset.source){error.clear();return true;}
            asset.source=changed;return replaceVisualAssets(assets,error);
        }
        error="Select a widget page.";return false;
    }
    bool BlueprintDocument::positionVisualWidget(const std::string& id,const std::string& widget,const std::string& anchor,float x,float y,std::string& error)
    {
        if(!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>100000||std::abs(y)>100000)
        {error="Invalid widget position.";return false;}
        // Stage both edits so conversion from flow to anchored positioning is
        // one history entry. Never publish an incomplete anchor/offset pair.
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;
        staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;
        staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        if(!staged.setVisualWidgetProperty(id,widget,"anchor",anchor,error)||
            !staged.setVisualWidgetProperty(id,widget,"offset",std::to_string(x)+","+std::to_string(y),error))return false;
        const auto* before=visualAsset(id);const auto* after=staged.visualAsset(id);
        if(before&&after&&before->source==after->source){error.clear();return true;}
        return replaceVisualAssets(staged.m_visualAssets,error);
    }
    bool BlueprintDocument::translateVisualWidgets(const std::string& id,const std::vector<WidgetPosition>& positions,std::string& error)
    {
        if(positions.empty()||positions.size()>256){error="Select one or more widgets.";return false;}
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;if(!root.parse(page.source.data(),page.source.size(),error))return false;
            std::vector<std::string> seen;
            for(const auto& position:positions)
            {
                if(!std::isfinite(position.x)||!std::isfinite(position.y)||std::abs(position.x)>100000||std::abs(position.y)>100000)
                {error="Invalid render position.";return false;}
                if(std::find(seen.begin(),seen.end(),position.id)!=seen.end()){error="Duplicate widget position.";return false;}
                seen.push_back(position.id);
                WidgetMatch match;findVisualWidget(root,position.id,match);
                if(match.matches!=1){error="Select unique widgets.";return false;}
                if(!number(*match.item,"translateX",position.x)||!number(*match.item,"translateY",position.y))return false;
            }
            const auto changed=root.write(true);if(changed==page.source){error.clear();return true;}
            page.source=changed;return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::translateVisualWidget(const std::string& id,const std::string& widget,float x,float y,std::string& error)
    {
        return translateVisualWidgets(id,{{widget,x,y}},error);
    }
    bool BlueprintDocument::resizeVisualWidgets(const std::string& id,const std::vector<WidgetDimensions>& dimensions,std::string& error)
    {
        if(dimensions.empty()||dimensions.size()>256){error="Select one or more widgets.";return false;}
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;if(!root.parse(page.source.data(),page.source.size(),error))return false;
            std::vector<std::string> seen;
            for(const auto& dimension:dimensions)
            {
                const float x=dimension.x,y=dimension.y,width=dimension.width,height=dimension.height;
                if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(width)||!std::isfinite(height)||std::abs(x)>100000||std::abs(y)>100000||width<1||height<1||width>100000||height>100000)
                {error="Invalid widget dimensions.";return false;}
                if(std::find(seen.begin(),seen.end(),dimension.id)!=seen.end()){error="Duplicate widget dimensions.";return false;}
                seen.push_back(dimension.id);
                WidgetMatch match;findVisualWidget(root,dimension.id,match);
                if(match.matches!=1){error="Select unique widgets.";return false;}
                if(!number(*match.item,"translateX",x)||!number(*match.item,"translateY",y)||!number(*match.item,"width",width)||!number(*match.item,"height",height))return false;
            }
            const auto changed=root.write(true);if(changed==page.source){error.clear();return true;}
            page.source=changed;return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::resizeVisualWidget(const std::string& id,const std::string& widget,float x,float y,float width,float height,std::string& error)
    {
        return resizeVisualWidgets(id,{{widget,x,y,width,height}},error);
    }
    bool BlueprintDocument::wrapVisualWidget(const std::string& id,const std::string& widget,const std::string& container,std::string& error)
    {
        if(container!="column"&&container!="row"&&container!="grid"&&container!="stack"&&container!="scroll"){error="Choose column, row, grid, stack or scroll.";return false;}
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;if(!root.parse(page.source.data(),page.source.size(),error))return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(match.matches!=1||!match.siblings){error="Select a unique widget to wrap.";return false;}
            std::string next;
            for(unsigned n=1;n<=4096;++n){next="item-"+std::to_string(n);WidgetMatch other;findVisualWidget(root,next,other);if(!other.matches)break;if(n==4096){error="No free widget ID.";return false;}}
            JsonValue wrapper,child;if(!child.setCopy(*match.item)||!text(wrapper,"id",next))return false;
            // Preserve slot placement in the existing parent; the child keeps its identity, style and event bindings.
            for(const char* key:{"anchor","offset","grow","self"})if(const auto* slot=child.find(key))
            {auto* field=wrapper.put(key);if(!field||!field->setCopy(*slot))return false;child.remove(key);}
            auto* list=wrapper.put(container);if(!list)return false;list->setArray();
            if(container=="grid"&&!number(wrapper,"columns",2))return false;
            auto* inserted=list->add();if(!inserted||!inserted->setCopy(child)||!match.item->setCopy(wrapper)){error="Widget nesting limit exceeded.";return false;}
            page.source=root.write(true);return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::replaceVisualWidgetContainer(const std::string& id,const std::string& widget,const std::string& container,std::string& error)
    {
        if(container!="column"&&container!="row"&&container!="grid"&&container!="stack"&&container!="scroll"){error="Choose column, row, grid, stack or scroll.";return false;}
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;if(!root.parse(page.source.data(),page.source.size(),error))return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(match.matches!=1){error="Select a unique container.";return false;}
            const char* old=widgetKind(*match.item);auto* children=widgetChildren(*match.item);
            if(!old||!children||std::string(old)=="button"){error="Only layout containers can be replaced.";return false;}
            if(container==old){error.clear();return true;}
            if(container!="stack")for(u32 i=0;i<children->count();++i)if(children->at(i)->find("anchor")){error="Clear child anchors before replacing a Stack.";return false;}
            JsonValue copy;if(!copy.setCopy(*children))return false;
            const std::string key=old;match.item->remove(key.c_str());match.item->remove("columns");
            auto* out=match.item->put(container);if(!out||!out->setCopy(copy))return false;
            if(container=="grid"&&!number(*match.item,"columns",2))return false;
            page.source=root.write(true);return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::reparentVisualWidget(const std::string& id,const std::string& widget,const std::string& parent,std::string& error,int drop,bool flexible)
    {
        if(widget.empty()||widget==parent){error="Cannot move a widget into itself.";return false;}
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;if(!root.parse(page.source.data(),page.source.size(),error)||root.type()!=JsonValue::Type::Array)return false;
            WidgetMatch from;findVisualWidget(root,widget,from);
            if(from.matches!=1||!from.siblings){error="Select a unique widget inside a container.";return false;}
            JsonValue* dest=&root;bool stack=false,grid=false,sizeBox=false;u32 insertAt=0;
            if(!parent.empty())
            {
                WidgetMatch to,descendant;findVisualWidget(root,parent,to);findVisualWidget(*from.item,parent,descendant);
                if(descendant.matches||to.matches!=1){error="Cannot move a widget into its own subtree.";return false;}
                if(flexible&&(drop!=0||!widgetChildren(*to.item)))
                {
                    dest=to.siblings;if(!dest){error="Invalid destination.";return false;}
                    insertAt=to.index+(drop>0||drop==0?1u:0u);
                    const auto parentOf=[&](auto&& self,JsonValue& node)->JsonValue*
                    {
                        if(widgetChildren(node)==dest)return &node;
                        for(u32 i=0;i<node.count();++i)if(auto* found=self(self,*node.at(i)))return found;
                        return nullptr;
                    };
                    if(auto* holder=parentOf(parentOf,root)){stack=holder->find("stack")!=nullptr;grid=holder->find("grid")!=nullptr;sizeBox=holder->find("sizeBox")!=nullptr||holder->find("scaleBox")!=nullptr;}
                }
                else
                {
                    dest=widgetChildren(*to.item);if(!dest){error="Drop onto a container outside the selected widget's subtree.";return false;}
                    stack=to.item->find("stack")!=nullptr;grid=to.item->find("grid")!=nullptr;sizeBox=to.item->find("sizeBox")!=nullptr||to.item->find("scaleBox")!=nullptr;
                    insertAt=dest->count();
                }
            }
            if(parent.empty())insertAt=dest->count();
            const bool same=dest==from.siblings;
            if(same&&!flexible){error.clear();return true;}
            if(!flexible&&!stack&&from.item->find("anchor")){error="Clear the widget anchor before moving outside a Stack.";return false;}
            if(!flexible&&!grid&&from.item->find("gridSlot")){error="Clear the grid slot before moving outside a Grid.";return false;}
            if(!same&&(dest->count()>=64||(sizeBox&&dest->count()))){error=sizeBox?"A Size Box or Scale Box supports only one child.":"Destination container is full.";return false;}
            JsonValue moving;if(!moving.setCopy(*from.item))return false;
            if(!same&&flexible){if(!stack){moving.remove("anchor");moving.remove("offset");}if(!grid)moving.remove("gridSlot");}
            if(same&&from.index<insertAt)--insertAt;
            from.siblings->removeAt(from.index);
            insertAt=std::min(insertAt,dest->count());
            if(!dest->add()){error="Widget hierarchy nesting limit reached.";return false;}
            for(u32 i=dest->count()-1;i>insertAt;--i)if(!dest->at(i)->setCopy(*dest->at(i-1)))return false;
            if(!dest->at(insertAt)->setCopy(moving)){error="Widget hierarchy nesting limit reached.";return false;}
            page.source=root.write(true);return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::duplicateVisualWidget(const std::string& id,const std::string& widget,std::string& created,std::string& error)
    {
        created.clear();
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;
            if(!root.parse(page.source.data(),page.source.size(),error)||root.type()!=JsonValue::Type::Array)return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(widget.empty()||match.matches!=1||!match.siblings||match.siblings->count()>=64)
            {error="Select a unique widget in a container with room.";return false;}
            const auto single=[&](auto&& self,JsonValue& node)->bool
            {
                if((node.find("sizeBox")==match.siblings||node.find("scaleBox")==match.siblings))return true;
                for(u32 i=0;i<node.count();++i)if(self(self,*node.at(i)))return true;
                return false;
            };
            if(single(single,root)){error="A Size Box or Scale Box supports only one child.";return false;}
            JsonValue copy;if(!copy.setCopy(*match.item))return false;
            std::vector<std::pair<std::string,std::string>> remap;
            unsigned next=1;
            const auto rename=[&](auto&& self,JsonValue& node)->bool
            {
                if(widgetKind(node))if(auto* key=node.find("id"))
                {
                    if(key->type()!=JsonValue::Type::String||key->text().empty())return false;
                    std::string fresh;
                    for(;next<=4096;++next)
                    {
                        fresh="item-"+std::to_string(next);
                        WidgetMatch existing;findVisualWidget(root,fresh,existing);
                        if(!existing.matches)break;
                    }
                    if(next>4096)return false;
                    ++next;remap.emplace_back(key->text(),fresh);key->setText(fresh);
                }
                for(u32 i=0;i<node.count();++i)if(!self(self,*node.at(i)))return false;
                return true;
            };
            if(!rename(rename,copy)||remap.empty()){error="Cannot allocate unique duplicate IDs.";return false;}
            const auto relink=[&](auto&& self,JsonValue& node)->void
            {
                if(widgetKind(node))for(const char* property:uiNavigationProperties)
                    if(auto* rule=node.find(property))
                    {
                        const std::string target=rule->text();
                        for(const auto& entry:remap)
                            if(target==entry.first||target.rfind(entry.first+"/",0)==0)
                            {rule->setText(entry.second+target.substr(entry.first.size()));break;}
                    }
                for(u32 i=0;i<node.count();++i)self(self,*node.at(i));
            };
            relink(relink,copy);
            auto* added=match.siblings->add();
            if(!added||!added->setCopy(copy)){error="Widget hierarchy nesting limit reached.";return false;}
            page.source=root.write(true);
            BlueprintDocument staged;staged.m_visualAssets=assets;std::string resolved;
            if(!staged.visualWidgetPage(id,resolved,error)||!replaceVisualAssets(assets,error))return false;
            created=remap.front().second;return true;
        }
        error="Select a widget page.";return false;
    }
    bool BlueprintDocument::copyVisualWidget(const std::string& id,const std::string& widget,std::string& snippet,std::string& error) const
    {
        const auto* page=visualAsset(id);
        if(!page||page->kind!="widget"){error="Select a widget page.";return false;}
        JsonValue root;if(!root.parse(page->source.data(),page->source.size(),error))return false;
        WidgetMatch match;findVisualWidget(root,widget,match);
        if(widget.empty()||match.matches!=1){error="Select a widget to copy.";return false;}
        JsonValue list;list.setArray();
        auto* copy=list.add();if(!copy||!copy->setCopy(*match.item)){error="Could not copy that widget.";return false;}
        snippet=list.write(true);error.clear();return true;
    }
    bool BlueprintDocument::pasteVisualWidget(const std::string& id,const std::string& target,const std::string& snippet,bool keepEvents,std::string& created,std::string& error)
    {
        created.clear();
        JsonValue pieces;
        if(!pieces.parse(snippet.data(),snippet.size(),error)||pieces.type()!=JsonValue::Type::Array||!pieces.count())
        {error="Nothing to paste yet. Copy a widget first.";return false;}
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;
            if(!root.parse(page.source.data(),page.source.size(),error)||root.type()!=JsonValue::Type::Array)return false;
            JsonValue* list=&root;
            if(!target.empty())
            {
                WidgetMatch match;findVisualWidget(root,target,match);
                if(match.matches!=1){error="Select a unique widget.";return false;}
                list=match.item->find("button")?nullptr:widgetChildren(*match.item);
                if(list&&(match.item->find("sizeBox")||match.item->find("scaleBox"))&&list->count()){error="A Size Box or Scale Box supports only one child.";return false;}
                if(!list)list=match.siblings;
                if(!list){error="Select a container or the page.";return false;}
            }
            for(u32 piece=0;piece<pieces.count();++piece)
            {
                if(list->count()>=64){error="Container widget limit reached.";return false;}
                auto* added=list->add();
                if(!added||!added->setCopy(*pieces.at(piece))){error="Widget hierarchy nesting limit reached.";return false;}
                // Names stay where they are free, so a pasted healthBar is still healthBar.
                std::vector<std::pair<std::string,std::string>> remap;
                const auto rename=[&](auto&& self,JsonValue& node)->bool
                {
                    if(widgetKind(node))
                    {
                        if(!keepEvents)for(const char* event:{"click","change","focus","done","draw","makeRow","construct","destruct"})node.remove(event);
                        if(const auto* component=node.find("component"))
                        {
                            const std::string used=component->text();
                            if(used==id){error="A page can't contain itself.";return false;}
                            if(visualAsset(used)&&std::find(page.dependencies.begin(),page.dependencies.end(),used)==page.dependencies.end())page.dependencies.push_back(used);
                        }
                        if(auto* key=node.find("id"))
                        {
                            const std::string old=key->text();std::string fresh=old;
                            for(unsigned n=2;n<=4096;++n)
                            {
                                WidgetMatch existing;findVisualWidget(root,fresh,existing);
                                if(existing.matches<=1)break;   // only itself
                                fresh=old+"-"+std::to_string(n);
                            }
                            key->setText(fresh);remap.emplace_back(old,fresh);
                            if(created.empty())created=fresh;
                        }
                    }
                    for(u32 i=0;i<node.count();++i)if(!self(self,*node.at(i)))return false;
                    return true;
                };
                if(!rename(rename,*added))return false;
                const auto relink=[&](auto&& self,JsonValue& node)->void
                {
                    if(widgetKind(node))for(const char* property:uiNavigationProperties)
                        if(auto* rule=node.find(property))
                        {
                            const std::string to=rule->text();
                            for(const auto& entry:remap)if(to==entry.first){rule->setText(entry.second);break;}
                        }
                    for(u32 i=0;i<node.count();++i)self(self,*node.at(i));
                };
                relink(relink,*added);
            }
            page.source=root.write(true);
            BlueprintDocument staged;staged.m_visualAssets=assets;std::string resolved;
            if(!staged.visualWidgetPage(id,resolved,error)||!replaceVisualAssets(assets,error))return false;
            error.clear();return true;
        }
        error="Select a widget page.";return false;
    }
    bool BlueprintDocument::moveVisualWidget(const std::string& id,const std::string& widget,int direction,std::string& error)
    {
        if(direction!=-1&&direction!=1){error="Invalid sibling movement.";return false;}
        auto assets=m_visualAssets;
        for(auto& asset:assets)if(asset.id==id&&asset.kind=="widget")
        {
            JsonValue root;if(!root.parse(asset.source.data(),asset.source.size(),error))return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(match.matches!=1||!match.siblings){error="Select a unique widget within a container.";return false;}
            const auto target=static_cast<int>(match.index)+direction;
            if(target<0||static_cast<u32>(target)>=match.siblings->count()){error="Already at the end of this container.";return false;}
            auto* other=match.siblings->at(static_cast<u32>(target));
            JsonValue before;if(!before.setCopy(*match.item)||!match.item->setCopy(*other)||!other->setCopy(before))return false;
            asset.source=root.write(true);return replaceVisualAssets(assets,error);
        }
        error="Select a widget page.";return false;
    }
    namespace
    {
        bool widgetEvent(const std::string& event)
        {return event=="click"||event=="change"||event=="focus"||event=="done"||event=="draw"||event=="makeRow"||event=="construct"||event=="destruct";}
        std::vector<BlueprintPin> widgetEventParameters(const std::string& event)
        {
            if(event=="draw")return {{"canvas","Canvas@"},{"widget","Widget@"}};
            if(event=="makeRow")return {{"widget","Widget@"},{"index","int"}};
            return {{"widget","Widget@"}};
        }
        struct WidgetHandler {std::string event,method;};
        void widgetHandlers(JsonTree::Value item,std::vector<WidgetHandler>& out)
        {
            if(item.isArray()||item.isObject())
            {
                if(item.isObject())
                {
                    bool widget=false;
                    for(const char* kind:widgetKinds)if(item[kind].exists()){widget=true;break;}
                    if(widget)for(const char* event:{"click","change","focus","done","draw","makeRow","construct","destruct"})
                        if(item[event].exists())out.push_back({event,item[event].text()});
                }
                for(auto child=item.first();child.exists();child=child.next())widgetHandlers(child,out);
            }
        }
        bool linksWidgetPage(const BlueprintDocument::Graph& g,const std::string& id)
        {
            for(const auto& n:g.nodes)if(n.kind=="ui:load-asset")
                for(const auto& v:n.values)if(v.pin=="id"&&v.value==id)return true;
            return false;
        }
        bool handlerSignature(const BlueprintDocument::Graph& g,const std::string& event)
        {
            const auto params=widgetEventParameters(event);
            if(g.kind!="function"||g.inlineMacro||g.returnType!="void"||g.parameters.size()!=params.size())return false;
            for(size_t i=0;i<params.size();++i)if(g.parameters[i].type!=params[i].type)return false;
            return true;
        }
        // Page names are actual native method names. Blueprint functions are
        // emitted with bp_fn_ prefixes; imported callbacks must be mapped explicitly.
        bool ensureWidgetHandlers(BlueprintDocument& doc,const std::string& owner,const std::string& source,bool create,std::string& error)
        {
            JsonTree tree;if(!tree.parse(source.data(),source.size())){error="Invalid widget JSON.";return false;}
            std::vector<WidgetHandler> handlers;widgetHandlers(tree.root(),handlers);
            for(const auto& handler:handlers)
            {
                if(handler.method.rfind("bp_fn_",0)!=0||!identifier(handler.method.substr(6)))
                {error="Widget "+handler.event+" callback must reference a Blueprint function: "+handler.method;return false;}
                const auto functionName=handler.method.substr(6);
                const auto* graph=doc.function(owner,functionName);
                if(!graph)
                {
                    if(!create){error="Missing widget callback "+functionName+" on "+owner;return false;}
                    // This is a newly created graph in the transaction. Initialize
                    // its signature before publishing; the normal edit guard
                    // intentionally refuses signature changes to linked handlers.
                    if(!doc.addFunction(functionName,error,owner))return false;
                    doc.graphs.back().parameters=widgetEventParameters(handler.event);
                }
                else if(!handlerSignature(*graph,handler.event))
                {error="Incompatible widget callback signature: "+functionName;return false;}
            }
            return true;
        }
    }
    bool BlueprintDocument::visualWidgetTheme(const std::string& pageId,std::string& source,std::string& error)const
    {
        source.clear();
        const auto* page=visualAsset(pageId);
        if(!page||page->kind!="widget"){error="Select a widget page.";return false;}
        for(const auto& dependency:page->dependencies)
        {
            const auto* asset=visualAsset(dependency);
            if(!asset||asset->kind=="actor"){error="Invalid widget dependency.";return false;}
            if(asset->kind=="theme")
            {
                if(!source.empty()){error="A linked page supports one theme.";return false;}
                source=asset->source;
            }
        }
        error.clear();return true;
    }
    bool BlueprintDocument::setVisualTheme(const std::string& pageId,const std::string& themeId,std::string& error)
    {
        if(!themeId.empty())
        {
            const auto* theme=visualAsset(themeId);
            if(!theme||theme->kind!="theme"){error="Choose an existing theme asset ID.";return false;}
        }
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==pageId&&page.kind=="widget")
        {
            std::vector<std::string> next;
            for(const auto& dependency:page.dependencies)
            {
                const auto* existing=visualAsset(dependency);
                if(!existing||existing->kind=="actor"){error="Invalid existing widget dependency.";return false;}
                if(existing->kind=="widget")next.push_back(dependency);
            }
            if(!themeId.empty())next.push_back(themeId);
            if(page.dependencies==next){error.clear();return true;}
            page.dependencies=next;return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::setVisualThemeProperty(const std::string& id,const std::string& styleName,const std::string& state,const std::string& property,const std::string& value,std::string& error)
    {
        const std::string states="|normal|hovered|checked|focused|pressed|disabled|";
        const std::string colors="|back|text|line|track|";
        const std::string looks="|radius|lineWidth|scale|shadow|";
        const std::string geometry="|size|padding|gap|minWidth|minHeight|seconds|slice|";
        const auto contains=[](const std::string& list,const std::string& key){return !key.empty()&&key.find('|')==std::string::npos&&list.find("|"+key+"|")!=std::string::npos;};
        const bool color=contains(colors,property),look=contains(looks,property),metric=contains(geometry,property),alignment=property=="align",media=property=="font"||property=="image"||contains("|soundMove|soundAccept|soundBack|soundChange|",property);
        if(!identifier(styleName)||styleName.size()>31||!contains(states,state)||
            (!color&&!look&&!metric&&!alignment&&!media)||((metric||alignment||media)&&state!="normal"))
        {error="Invalid style name, state or property.";return false;}
        if(color&&!value.empty()&&((value.size()!=7&&value.size()!=9)||value.front()!='#'||
            value.find_first_not_of("0123456789abcdefABCDEF",1)!=std::string::npos))
        {error="Use #RRGGBB or #RRGGBBAA.";return false;}
        if(alignment&&!value.empty()&&value!="left"&&value!="center"&&value!="right")
        {error="Use left, center or right.";return false;}
        if(media&&!value.empty())
        {
            const auto prefix=value.rfind("asset:",0)==0?6u:(value.rfind("global:",0)==0||value.rfind("shared:",0)==0||value.rfind("engine:",0)==0)?7u:0u;
            if(!prefix||value.size()>95||value.size()<=prefix||value.find('\\')!=std::string::npos)
            {error="Use a local asset:, shared: or engine: path (95 bytes maximum).";return false;}
            size_t begin=prefix;
            while(begin<value.size())
            {
                const auto slash=value.find('/',begin);const auto part=value.substr(begin,slash==std::string::npos?slash:slash-begin);
                if(!blueprintAssetName(part,slash!=std::string::npos)){error="Invalid media asset path.";return false;}
                if(slash==std::string::npos)break;
                begin=slash+1;if(begin==value.size()){error="Invalid media asset path.";return false;}
            }
        }
        double n=0;
        if(!color&&!alignment&&!media&&!value.empty())
        {
            if(!literal("literal:float",value)){error="Enter a finite number.";return false;}
            n=std::strtod(value.c_str(),nullptr);
            if(n<0||n>4096||(property=="size"&&(n<1||n>256||std::floor(n)!=n))||
                (property=="scale"&&(n<0.05||n>4))||(property=="shadow"&&n>1)||(property=="seconds"&&n>10))
            {error="Style value outside supported range.";return false;}
        }
        auto assets=m_visualAssets;
        for(auto& theme:assets)if(theme.id==id&&theme.kind=="theme")
        {
            JsonValue root;if(!root.parse(theme.source.data(),theme.source.size(),error))return false;
            if(property.rfind("sound",0)==0)
            {
                auto* sounds=root.put("sounds");if(!sounds)return false;
                const char* key=property=="soundMove"?"move":property=="soundAccept"?"accept":property=="soundBack"?"back":"change";
                if(value.empty())sounds->remove(key);else if(!text(*sounds,key,value))return false;
                const auto changed=root.write(true);if(changed==theme.source){error.clear();return true;}
                theme.source=changed;return replaceVisualAssets(assets,error);
            }
            auto* styles=root.put("styles");if(!styles)return false;
            if(styles->type()!=JsonValue::Type::Object&&styles->type()!=JsonValue::Type::Null){error="Invalid styles object.";return false;}
            if(!styles->find(styleName.c_str())&&styles->count()>=24){error="Custom style limit reached.";return false;}
            auto* style=styles->put(styleName);if(!style)return false;
            auto* target=state=="normal"?style:style->put(state);if(!target)return false;
            if(value.empty())target->remove(property.c_str());
            else if(color||alignment||media){if(!text(*target,property.c_str(),value))return false;}
            else if(!number(*target,property.c_str(),n))return false;
            const auto changed=root.write(true);if(changed==theme.source){error.clear();return true;}
            theme.source=changed;return replaceVisualAssets(assets,error);
        }
        error="Theme not found.";return false;
    }
    bool BlueprintDocument::visualWidgetForOwner(const std::string& id,const std::string& owner,std::string& json,std::string& error)const
    {
        std::string theme;if(!visualWidgetTheme(id,theme,error)||!visualWidgetPage(id,json,error))return false;
        JsonTree tree;if(!tree.parse(json.data(),json.size())){error="Invalid widget JSON.";return false;}
        std::vector<WidgetHandler> handlers;widgetHandlers(tree.root(),handlers);
        for(const auto& handler:handlers)
        {
            const auto* graph=handler.method.rfind("bp_fn_",0)==0?function(owner,handler.method.substr(6)):nullptr;
            if(!graph||!handlerSignature(*graph,handler.event)){error="Missing or incompatible widget "+handler.event+" callback: "+handler.method;return false;}
        }
        error.clear();return true;
    }
    std::vector<std::string> BlueprintDocument::widgetGraphAssets() const
    {
        // Direct ownership is based on stable page IDs, not names or function prefixes.
        // Propagate a page to helpers only when all reachable callers agree.
        const size_t count=graphs.size();
        std::vector<std::string> result(count);
        std::vector<std::vector<std::string>> sources(count);
        const auto add=[](std::vector<std::string>& list,const std::string& id)
        {
            if(std::find(list.begin(),list.end(),id)!=list.end())return false;
            list.push_back(id);return true;
        };
        for(size_t i=0;i<count;++i)
        {
            const auto& g=graphs[i];
            if(!g.widgetAsset.empty())
            {
                const auto* asset=visualAsset(g.widgetAsset);
                if(asset&&asset->kind=="widget"){result[i]=g.widgetAsset;add(sources[i],g.widgetAsset);}
            }
            if(g.kind!="function"||g.sharedLibrary||!g.dataRole.empty()||!g.objectType.empty())add(sources[i],"");
        }
        for(const auto& page:m_visualAssets)if(page.kind=="widget")
        {
            JsonTree tree;if(!tree.parse(page.source.data(),page.source.size()))continue;
            std::vector<WidgetHandler> handlers;widgetHandlers(tree.root(),handlers);
            for(size_t i=0;i<count;++i)
            {
                const auto& g=graphs[i];if(g.kind!="function"||g.sharedLibrary||!g.widgetAsset.empty())continue;
                if(std::none_of(handlers.begin(),handlers.end(),[&](const WidgetHandler& item){return item.method=="bp_fn_"+g.name;}))continue;
                // A reusable nested page can be reached via a linked containing page.
                const auto reaches=[&](auto&& self,const std::string& id,unsigned depth)->bool
                {
                    if(id==page.id)return true;
                    if(depth>=8)return false;
                    const auto* asset=visualAsset(id);if(!asset||asset->kind!="widget")return false;
                    for(const auto& dep:asset->dependencies)if(self(self,dep,depth+1))return true;
                    return false;
                };
                bool linked=false;
                for(const auto& root:m_visualAssets)if(root.kind=="widget"&&
                    std::any_of(graphs.begin(),graphs.end(),[&](const Graph& candidate){return candidate.owner==g.owner&&linksWidgetPage(candidate,root.id);})&&reaches(reaches,root.id,0))
                {linked=true;break;}
                if(linked)add(sources[i],page.id);
            }
        }
        for(size_t i=0;i<count;++i)if(result[i].empty()&&sources[i].size()==1&&!sources[i][0].empty())result[i]=sources[i][0];
        // Build local call edges once. A screen event or shared library is a non-widget root.
        std::vector<std::pair<size_t,size_t>> edges;
        std::vector<bool> incoming(count,false);
        for(size_t i=0;i<count;++i)for(const auto& node:graphs[i].nodes)
            if(blueprintNamedCall(node.kind)&&node.kind!="call:library")
                for(size_t j=0;j<count;++j)if(graphs[j].owner==graphs[i].owner&&graphs[j].name==node.ref)
                {edges.emplace_back(i,j);incoming[j]=true;break;}
        for(size_t i=0;i<count;++i)if(sources[i].empty()&&!incoming[i])add(sources[i],"");
        bool changed=true;
        while(changed)
        {
            changed=false;
            for(const auto& edge:edges)for(const auto& id:sources[edge.first])
                if(edge.first!=edge.second)changed=add(sources[edge.second],id)||changed;
        }
        for(size_t i=0;i<count;++i)if(result[i].empty()&&graphs[i].kind=="function"&&!graphs[i].sharedLibrary&&graphs[i].dataRole.empty()&&graphs[i].objectType.empty()&&sources[i].size()==1)
            result[i]=sources[i][0];
        return result;
    }
    std::string BlueprintDocument::widgetScriptClass(const std::string& id) const
    {
        const auto* asset=visualAsset(id);
        return asset&&asset->kind=="widget"&&asset->independentScript?widgetClassName(id):std::string{};
    }
    bool BlueprintDocument::validateIndependentWidgets(std::string& error) const
    {
        if(std::none_of(m_visualAssets.begin(),m_visualAssets.end(),[](const VisualAsset& a){return a.independentScript;}))return true;
        const auto owners=widgetGraphAssets();
        const auto independent=[&](size_t i){return !widgetScriptClass(owners[i]).empty();};
        // The current ABI cannot pass an implicit widget instance across the screen boundary.
        // Reject such calls rather than silently emit screen-owned state or a duplicate method.
        for(size_t i=0;i<graphs.size();++i)
        {
            const auto& g=graphs[i];const bool own=independent(i);
            if(own&&(g.kind!="function"||g.sharedLibrary||g.inlineMacro||g.collapsed||!g.dataRole.empty()||!g.objectType.empty()))
            {error="Independent widgets require ordinary function graphs: "+g.name;return false;}
            for(const auto& n:g.nodes)
            {
                const auto& k=n.kind;
                if(blueprintNamedCall(k))
                {
                    const auto* target=k=="call:library"?libraryFunction(n.ref):function(g.owner,n.ref);
                    if(target)
                    {
                        const size_t j=static_cast<size_t>(target-graphs.data());
                        if((independent(j)&&(!own||owners[j]!=owners[i]))||(own&&k!="call:library"&&owners[j]!=owners[i]))
                        {error="Widget script calls need the same instance or a shared library: "+g.name+" -> "+n.ref;return false;}
                    }
                }
                if(!own)continue;
                const auto* spec=blueprintSpec(k);
                const bool supported=k=="entry"||k=="return:function"||k=="branch"||k=="sequence"||k=="repeat"||
                    k=="call:function"||k=="call:expression"||k=="call:library"||k=="ui:element"||
                    k.rfind("api:",0)==0||k.rfind("literal:",0)==0||k.rfind("null:",0)==0||
                    k.rfind("capture:",0)==0||k.rfind("local:set:",0)==0||k.rfind("select:",0)==0||
                    k.rfind("make:",0)==0||k.rfind("constant:",0)==0||k.rfind("array:",0)==0||
                    k.rfind("flow:",0)==0||k.rfind("data:",0)==0||(spec&&!spec->operation.empty());
                if(!supported||k=="data:object-self"||k=="data:write-struct")
                {error="Move screen-owned state or unsupported node out of independent widget graph "+g.name+": "+k;return false;}
            }
        }
        // A callback on a legacy page cannot be moved exclusively to a different receiver.
        for(const auto& page:m_visualAssets)if(page.kind=="widget")
        {
            JsonTree tree;if(!tree.parse(page.source.data(),page.source.size()))continue;
            std::vector<WidgetHandler> handlers;widgetHandlers(tree.root(),handlers);
            for(const auto& handler:handlers)for(size_t i=0;i<graphs.size();++i)
                if("bp_fn_"+graphs[i].name==handler.method&&graphs[i].kind=="function"&&
                    (owners[i]==page.id||visualWidgetUsesFunction(graphs[i].owner,graphs[i].name)))
                {
                    if(independent(i)&&owners[i]!=page.id)
                    {error="Callback shared with another widget cannot be isolated: "+handler.method;return false;}
                    if(page.independentScript&&owners[i]!=page.id)
                    {error="Assign callback exclusively to its widget before enabling an independent script: "+handler.method;return false;}
                }
        }
        return true;
    }
    bool BlueprintDocument::setWidgetIndependent(const std::string& id,bool enabled,std::string& error)
    {
        auto assets=m_visualAssets;
        for(auto& asset:assets)if(asset.id==id&&asset.kind=="widget")
        {
            if(asset.independentScript==enabled){error.clear();return true;}
            asset.independentScript=enabled;
            BlueprintDocument staged;staged.graphs=graphs;staged.m_visualAssets=assets;
            if(!validVisualAssets(assets,error)||!staged.validateIndependentWidgets(error))return false;
            return replaceVisualAssets(assets,error);
        }
        error="Select a widget asset.";return false;
    }
    bool BlueprintDocument::terrainUsesFunction(const std::string& owner,const std::string& functionName)const
    {
        for(const auto& g:graphs)if(g.owner==owner)for(const auto& n:g.nodes)
        {
            if(n.kind=="space:sourced-region")
            {
                std::string region="FillRegion";for(const auto& v:n.values)if(v.pin=="regionFunction")region=v.value;
                if(region==functionName)return true;
            }
            if(n.kind!="space:sourced-land")continue;
            std::string height="Height",color;
            for(const auto& v:n.values){if(v.pin=="heightFunction")height=v.value;else if(v.pin=="colorFunction")color=v.value;}
            if(height==functionName||(!color.empty()&&color==functionName))return true;
        }
        return false;
    }
    bool BlueprintDocument::visualWidgetUsesFunction(const std::string& owner,const std::string& functionName)const
    {
        for(const auto& page:m_visualAssets)if(page.kind=="widget"&&
            std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner&&linksWidgetPage(g,page.id);}))
        {
            std::string resolved,error;if(!visualWidgetPage(page.id,resolved,error))continue;
            JsonTree tree;if(!tree.parse(resolved.data(),resolved.size()))continue;
            std::vector<WidgetHandler> handlers;widgetHandlers(tree.root(),handlers);
            for(const auto& handler:handlers)if(handler.method=="bp_fn_"+functionName)return true;
        }
        return false;
    }
    bool BlueprintDocument::openVisualWidgetEvent(const std::string& owner,const std::string& id,const std::string& widget,const std::string& event,size_t& graph,std::string& error)
    {
        if(!widgetEvent(event)||widget.empty()){error="Select a widget and event.";return false;}
        const auto* page=visualAsset(id);
        if(!page||page->kind!="widget"){error="Select a widget page.";return false;}
        if(std::none_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner&&linksWidgetPage(g,id);}))
        {error="Link this page to the selected screen before authoring callbacks.";return false;}
        JsonValue root;if(!root.parse(page->source.data(),page->source.size(),error))return false;
        WidgetMatch match;findVisualWidget(root,widget,match);
        if(match.matches!=1){error="Select a widget with a unique ID.";return false;}
        const auto* existing=match.item->find(event.c_str());
        std::string functionName;
        if(existing)
        {
            const auto method=existing->text();
            if(method.rfind("bp_fn_",0)!=0||!identifier(method.substr(6)))
            {error="Imported callback is not a Blueprint function; clear the binding first.";return false;}
            functionName=method.substr(6);
        }
        else
        {
            std::string base="ui_"+id+"_"+widget+"_"+event;
            for(char& ch:base)if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'))ch='_';
            if(base.size()>52)base.resize(52);
            functionName=base;
            unsigned serial=0;
            while(std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.name==functionName;}))
                functionName=base+"_"+std::to_string(++serial);
            if(!text(*match.item,event.c_str(),"bp_fn_"+functionName))return false;
        }
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        const std::string source=existing?page->source:root.write(true);
        const auto owners=screens();
        for(const auto& screen:owners)
            if(std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==screen&&linksWidgetPage(g,id);}))
                if(!ensureWidgetHandlers(staged,screen,source,true,error))return false;
        const auto* target=staged.function(owner,functionName);
        if(!target){error="Cannot locate widget handler.";return false;}
        graph=static_cast<size_t>(target-staged.graphs.data());
        if(existing&&staged.graphs.size()==graphs.size()){error.clear();return true;}
        if(!existing)for(auto& g:staged.graphs)if(g.name==functionName&&g.kind=="function"&&
            std::none_of(graphs.begin(),graphs.end(),[&](const Graph& old){return old.owner==g.owner&&old.name==g.name;}))g.widgetAsset=id;
        for(auto& a:staged.m_visualAssets)if(a.id==id)a.source=source;
        std::string checked;
        if(!validVisualAssets(staged.m_visualAssets,error)||!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::clearVisualWidgetEvent(const std::string& id,const std::string& widget,const std::string& event,std::string& error)
    {
        if(!widgetEvent(event)||widget.empty()){error="Select a widget and event.";return false;}
        auto assets=m_visualAssets;
        for(auto& page:assets)if(page.id==id&&page.kind=="widget")
        {
            JsonValue root;if(!root.parse(page.source.data(),page.source.size(),error))return false;
            WidgetMatch match;findVisualWidget(root,widget,match);
            if(match.matches!=1){error="Select a widget with a unique ID.";return false;}
            if(!match.item->find(event.c_str())){error.clear();return true;}
            match.item->remove(event.c_str());page.source=root.write(true);
            // Leave the callback graph intact: other references may still use it.
            return replaceVisualAssets(assets,error);
        }
        error="Widget page not found.";return false;
    }
    bool BlueprintDocument::connectVisualWidget(const std::string& owner,const std::string& id,std::string& error)
    {
        std::string theme,resolved;if(!visualWidgetTheme(id,theme,error)||!visualWidgetPage(id,resolved,error))return false;
        size_t enter=static_cast<size_t>(-1),draw=enter;
        for(size_t i=0;i<graphs.size();++i)if(graphs[i].owner==owner)
        {
            if(graphs[i].name=="onEnter")enter=i;
            if(graphs[i].name=="draw")draw=i;
        }
        if(enter>=graphs.size()||draw>=graphs.size()){error="Select a screen graph.";return false;}
        BlueprintDocument staged;
        staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        // Only append to a complete simple action chain. No implicit rewiring.
        auto tail=[&](size_t index,size_t& last)->bool
        {
            const auto& g=staged.graphs[index];
            last=static_cast<size_t>(-1);
            for(size_t i=0;i<g.nodes.size();++i)if(g.nodes[i].kind=="entry"){last=i;break;}
            if(last>=g.nodes.size())return false;
            std::unordered_set<size_t> seen;
            while(true)
            {
                if(!seen.insert(last).second)return false;
                BlueprintNodeSpec spec;
                if(!staged.nodeSpec(g,g.nodes[last],spec))return false;
                size_t count=0;
                for(const auto& out:spec.outputs)if(out.type=="exec")
                {if(out.name!="then")return false;++count;}
                if(count!=1)return false;
                const auto link=std::find_if(g.links.begin(),g.links.end(),[&](const Link& l){return l.from==last&&l.output=="then";});
                if(link==g.links.end())break;
                if(link->to>=g.nodes.size())return false;
                last=link->to;
            }
            for(size_t i=0;i<g.nodes.size();++i)if(!seen.count(i))
            {
                BlueprintNodeSpec spec;
                if(!staged.nodeSpec(g,g.nodes[i],spec))return false;
                for(const auto& in:spec.inputs)if(in.type=="exec")return false;
            }
            return true;
        };
        size_t enterTail,drawTail;
        if(!tail(enter,enterTail)||!tail(draw,drawTail))
        {error="Existing On Enter or Draw is not a simple action chain. Connect the page manually.";return false;}
        bool linked=false,drawn=false;
        for(const auto& n:staged.graphs[enter].nodes)
        {
            if(n.kind=="api:Ui:Ui::load:string,Widget@")
            {error="Existing UI load found. Connect the page manually.";return false;}
            if(n.kind=="ui:load-asset")
            {
                if(linked||std::none_of(n.values.begin(),n.values.end(),[&](const InputValue& v){return v.pin=="id"&&v.value==id;}))
                {error="Screen already links a different widget page.";return false;}
                linked=true;
            }
        }
        for(const auto& n:staged.graphs[draw].nodes)
            if(n.kind.rfind("api:Ui:Ui::draw:",0)==0)
            {
                if(drawn){error="Multiple existing UI draws; connect manually.";return false;}
                drawn=true;
            }
        if(!linked)
        {
            const auto node=staged.graphs[enter].nodes[enterTail];
            if(!staged.addConnectedNode(enter,enterTail,"then","ui:load-asset",node.x+240,node.y,error)||
                !staged.setInputValue(enter,staged.graphs[enter].nodes.size()-1,"id",id,error))return false;
        }
        if(!drawn)
        {
            const auto node=staged.graphs[draw].nodes[drawTail];
            if(!staged.addConnectedNode(draw,drawTail,"then","api:Ui:Ui::draw:Canvas@",node.x+240,node.y,error))return false;
            const auto target=staged.graphs[draw].nodes.size()-1;
            size_t canvas=0;
            while(canvas<staged.graphs[draw].nodes.size()&&staged.graphs[draw].nodes[canvas].kind!="event:canvas")++canvas;
            if(canvas==staged.graphs[draw].nodes.size()&&!staged.addNode(draw,"event:canvas",node.x,node.y+180,error))return false;
            if(!staged.connect(draw,canvas,"value",target,"canvas",error))return false;
        }
        if(!ensureWidgetHandlers(staged,owner,resolved,true,error))return false;
        if(linked&&drawn&&staged.graphs.size()==graphs.size()){error.clear();return true;}
        std::string verified;
        if(!staged.serialize(verified,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;error.clear();return true;
    }
    std::string BlueprintDocument::parentBehaviour(const std::string& owner)const
    {
        for(const auto& g:graphs)if(g.owner==owner&&g.name=="start"&&!g.parentBehaviour.empty())return "behaviour:"+g.parentBehaviour;
        return "";
    }
    std::string BlueprintDocument::actorBehaviour(const std::string& id)const
    {
        std::string source,error;
        if(!visualActorRoot(id,source,error))return "";
        JsonTree tree;if(!tree.parse(source.data(),source.size()))return "";
        const std::string behaviourName=tree.root()["behaviour"].text();
        return behaviourName.rfind("BP_Behaviour_",0)==0?"behaviour:"+behaviourName.substr(13):"";
    }
    std::vector<BlueprintDocument::Field> BlueprintDocument::actorSpawnFields(const std::string& id)const
    {
        std::vector<Field> result;std::string owner=actorBehaviour(id);
        std::vector<std::string> chain;
        for(unsigned i=0;!owner.empty()&&i<16;++i){chain.push_back(owner);owner=parentBehaviour(owner);}
        for(auto it=chain.rbegin();it!=chain.rend();++it)for(const auto& g:graphs)if(g.owner==*it&&g.name=="start")
            for(const auto& field:g.fields)
            {
                auto found=std::find_if(result.begin(),result.end(),[&](const Field& item){return item.name==field.name;});
                if(found!=result.end()){const bool exposed=found->exposed;*found=field;found->exposed=exposed||field.exposed;}
                else if(field.exposed)result.push_back(field);
            }
        return result;
    }
    bool BlueprintDocument::setActorFieldExposed(const std::string& owner,const std::string& field,bool enabled,std::string& error)
    {
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        for(auto& g:staged.graphs)if(g.owner==owner&&behaviourOwner(owner)&&g.name=="start")
            for(auto& item:g.fields)if(item.name==field)
            {
                if(!blueprintLiteralType(item.type)){error="Only primitive typed fields can be exposed on spawn.";return false;}
                if(item.exposed==enabled){error.clear();return true;}
                item.exposed=enabled;std::string checked;
                if(!staged.serialize(checked,error))return false;
                recordGraphList();graphs.swap(staged.graphs);return true;
            }
        error="Declare a typed Behaviour field first.";return false;
    }
    bool BlueprintDocument::ensureActorComponentBehaviour(const std::string& id,size_t component,std::string& owner,std::string& error)
    {
        if(component==0)return ensureActorBehaviour(id,owner,error);
        std::string source;std::vector<std::string> keys;JsonTree tree;
        if(!resolveVisualActor(id,source,keys,error)||component>=keys.size()||!tree.parse(source.data(),source.size()))return false;
        const std::string existing=tree.root()["entities"][static_cast<u32>(component)]["behaviour"].text();
        if(existing.rfind("BP_Behaviour_",0)==0)
        {const auto behaviourName=existing.substr(13);const auto names=behaviours();if(std::find(names.begin(),names.end(),behaviourName)!=names.end()){owner="behaviour:"+behaviourName;error.clear();return true;}}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::string key=keys[component];for(char& ch:key)if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')))ch='_';
        const auto local="Component_"+key;
        if(!staged.addBehaviour(local,error)||!staged.setVisualActorProperty(id,component,"behaviour",local,error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_nextId=staged.m_nextId;owner="behaviour:"+local;error.clear();return true;
    }
    bool BlueprintDocument::authorActorBlend(const std::string& id,size_t component,const std::string& clipA,const std::string& clipB,float weight,size_t& graph,std::string& error,bool stateMachine,const std::string& middleClip,const std::vector<std::string>& blendClips,const std::vector<float>& blendPoints,const std::vector<float>& planarY,float cursorY)
    {
        const auto* asset=visualAsset(id);
        const auto validName=[](const std::string& v){return !v.empty()&&v.size()<=64&&std::none_of(v.begin(),v.end(),[](unsigned char c){return c<32||c==127;});};
        if(!asset||asset->kind!="actor"||!asset->dependencies.empty()||!validName(clipA)||!validName(clipB)||clipA==clipB||!std::isfinite(weight)||weight<0||weight>1)
        {error="Select an independent actor and two different valid clips.";return false;}
        if(!middleClip.empty()&&(stateMachine||!validName(middleClip)||middleClip==clipA||middleClip==clipB))
        {error="The middle blend clip must be different from both endpoints.";return false;}
        const bool planar=!planarY.empty();
        const bool arrayBlend=!blendClips.empty()||!blendPoints.empty()||planar;
        std::string clipsJson="[",pointsJson="[";
        if(planar&&(!std::isfinite(cursorY)||cursorY<0||cursorY>1||planarY.size()!=blendClips.size()))
        {error="Invalid planar blend coordinates.";return false;}
        if(arrayBlend)
        {
            if(stateMachine||!middleClip.empty()||blendClips.size()<(planar?3u:2u)||blendClips.size()>8||blendPoints.size()!=blendClips.size()||
               blendClips.front()!=clipA||blendClips.back()!=clipB||(!planar&&(blendPoints.front()!=0||blendPoints.back()!=1)))
            {error=planar?"A planar blend needs three to eight samples.":"A blend space needs two to eight ordered samples with fixed endpoints.";return false;}
            for(size_t i=0;i<blendClips.size();++i)
            {
                if(!validName(blendClips[i])||!std::isfinite(blendPoints[i])||
                   (!planar&&i&&blendPoints[i]-blendPoints[i-1]<0.00001f)||
                   std::find(blendClips.begin(),blendClips.begin()+static_cast<std::ptrdiff_t>(i),blendClips[i])!=blendClips.begin()+static_cast<std::ptrdiff_t>(i))
                {error="Blend samples require unique names and strictly increasing finite positions.";return false;}
                if(planar)
                {
                    const float x=blendPoints[i],y=planarY[i];
                    if(x<0||x>1||!std::isfinite(y)||y<0||y>1)
                    {error="Planar sample coordinates must be finite and normalized.";return false;}
                    for(size_t j=0;j<i;++j)
                    {
                        const float dx=x-blendPoints[j],dy=y-planarY[j];
                        if(dx*dx+dy*dy<0.0001f){error="Planar samples must have distinct separated positions.";return false;}
                    }
                }
                if(i){clipsJson+=",";pointsJson+=",";}
                clipsJson+="\"";
                for(char ch:blendClips[i]){if(ch=='"'||ch=='\\')clipsJson+='\\';clipsJson+=ch;}
                clipsJson+="\"";
                if(planar)pointsJson+="\""+std::to_string(blendPoints[i])+","+std::to_string(planarY[i])+"\"";
                else pointsJson+=std::to_string(blendPoints[i]);
            }
            clipsJson+="]";pointsJson+="]";
        }
        std::string resolved;JsonTree tree;
        if(!visualActorSource(id,resolved,error)||!tree.parse(resolved.data(),resolved.size()))return false;
        const auto items=tree.root()["entities"];
        if(component>=items.count()||!items[static_cast<u32>(component)]["model"].isString())
        {error="Select a model component.";return false;}
        // Do not silently change a preexisting or shared Behaviour. The graph node
        // is independently available in the palette for those projects.
        if(items[static_cast<u32>(component)]["behaviour"].exists())
        {error="Component already has a Behaviour. Add animation nodes manually to its graph.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::string owner;
        if(!staged.ensureActorComponentBehaviour(id,component,owner,error))return false;
        size_t gi=staged.graphs.size();
        for(size_t i=0;i<staged.graphs.size();++i)if(staged.graphs[i].owner==owner&&staged.graphs[i].name=="update"){gi=i;break;}
        if(gi==staged.graphs.size()||staged.graphs[gi].nodes.size()!=1||!staged.parentBehaviour(owner).empty())
        {error="Automatic authoring requires an empty independent Update graph.";return false;}
        if(stateMachine)
        {
            if(!staged.editVariableDeclaration(owner,"field animationStateB:bool="+std::string(weight>=0.5f?"true":"false"),error)||
               !staged.editVariableDeclaration(owner,"field appliedAnimationState:int=-1",error)||
               !staged.editVariableDeclaration(owner,"field transitionSeconds:float=0.25",error))return false;
        }
        else if(!staged.editVariableDeclaration(owner,"field blendStarted:bool=false",error)||
                !staged.editVariableDeclaration(owner,planar?"field blendPosition:Vec2="+std::to_string(weight)+","+std::to_string(cursorY):"field blendWeight:float="+std::to_string(weight),error))return false;
        if(arrayBlend&&(!staged.editVariableDeclaration(owner,"field blendClips:array<string>="+clipsJson,error)||
           !staged.editVariableDeclaration(owner,std::string("field blendPoints:")+(planar?"array<Vec2>=":"array<float>=")+pointsJson,error)))return false;
        bool ok=true;
        const auto add=[&](const char* kind,float x,float y){const auto n=staged.graphs[gi].nodes.size();if(ok)ok=staged.addNode(gi,kind,x,y,error);return n;};
        const auto field=[&](const char* name,bool setter,float x,float y){const auto n=staged.graphs[gi].nodes.size();if(ok)ok=staged.addVariableNode(gi,name,false,setter,x,y,error);return n;};
        const auto wire=[&](size_t from,const char* out,size_t to,const char* in){if(ok)ok=staged.connect(gi,from,out,to,in,error);};
        const auto value=[&](size_t n,const char* pin,const std::string& v){if(ok)ok=staged.setInputValue(gi,n,pin,v,error);};
        if(stateMachine)
        {
            const auto actor=add("event:entity",20,220),desired=field("animationStateB",false,20,340);
            const auto applied=field("appliedAnimationState",false,20,460),duration=field("transitionSeconds",false,20,580);
            const auto transition=add("animation:state-two",350,60),remember=field("appliedAnimationState",true,720,60);
            wire(0,"then",transition,"in");wire(actor,"value",transition,"actor");wire(desired,"value",transition,"stateB");
            wire(applied,"value",transition,"applied");wire(duration,"value",transition,"change");
            value(transition,"clipA",clipA);value(transition,"clipB",clipB);
            wire(transition,"then",remember,"in");wire(transition,"result",remember,"value");
            if(!ok||!staged.addComment(gi,{0,actor,desired,applied,duration,transition,remember},
                "Two-state animation | Set animationStateB from gameplay. Transition only on change; retry failed playback. Each actor has independent state.",error))return false;
        }
        else if(planar)
        {
            const auto branch=add("branch",300,60),started=field("blendStarted",false,20,250),actor=add("event:entity",20,370);
            const auto blend=add("api:Entity:animateBlend:Entity@,array<string>@,array<Vec2>@,float",560,60);
            const auto remember=field("blendStarted",true,840,60),success=add("branch",1120,60);
            const auto cursor=field("blendPosition",false,300,500);
            const auto initial=add("api:Entity:set_blendAt:Entity@,Vec2",1380,60),adjust=add("api:Entity:set_blendAt:Entity@,Vec2",560,380);
            const auto names=field("blendClips",false,20,500),points=field("blendPoints",false,20,620);
            wire(0,"then",branch,"in");wire(started,"value",branch,"condition");
            wire(branch,"false",blend,"in");wire(actor,"value",blend,"target");
            if(ok)ok=staged.connectCompatible(gi,names,"value",blend,"names",error)&&staged.connectCompatible(gi,points,"value",blend,"at",error);
            value(blend,"change","0");
            wire(blend,"then",remember,"in");wire(blend,"result",remember,"value");
            wire(remember,"then",success,"in");wire(blend,"result",success,"condition");
            wire(success,"true",initial,"in");wire(actor,"value",initial,"target");wire(cursor,"value",initial,"value");
            wire(branch,"true",adjust,"in");wire(actor,"value",adjust,"target");wire(cursor,"value",adjust,"value");
            if(!ok||!staged.addComment(gi,{0,branch,started,actor,blend,remember,success,cursor,initial,adjust,names,points},
                "2D animation blend | Set blendPosition (X,Y) from gameplay. Retry initialization until successful; clip names and positions are saved per Behaviour.",error))return false;
        }
        else
        {
        const auto branch=add("branch",300,60),started=field("blendStarted",false,20,250),actor=add("event:entity",20,370);
        const auto blend=add(arrayBlend?"animation:blend-space":middleClip.empty()?"animation:blend-two":"animation:blend-three",560,60),weightNode=field("blendWeight",false,300,380),remember=field("blendStarted",true,840,60);
        const auto adjust=add("api:Entity:set_blendBy:Entity@,float",560,380);
        wire(0,"then",branch,"in");wire(started,"value",branch,"condition");
        wire(branch,"false",blend,"in");wire(actor,"value",blend,"actor");wire(weightNode,"value",blend,"weight");
        if(arrayBlend)
        {
            const auto names=field("blendClips",false,20,500),points=field("blendPoints",false,20,620);
            if(ok)ok=staged.connectCompatible(gi,names,"value",blend,"names",error)&&staged.connectCompatible(gi,points,"value",blend,"points",error);
        }
        else
        {
            value(blend,"clipA",clipA);value(blend,"clipB",clipB);
            if(!middleClip.empty())value(blend,"middle",middleClip);
        }
        wire(blend,"then",remember,"in");wire(blend,"result",remember,"value");
        wire(branch,"true",adjust,"in");wire(actor,"value",adjust,"target");wire(weightNode,"value",adjust,"value");
        if(!ok||!staged.addComment(gi,{0,branch,started,actor,blend,weightNode,remember,adjust},
            "Animation blend | Retry initialization until the model is ready. Drive blendWeight (0 to 1) from gameplay; each actor owns its own state.",error))return false;
        }
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_nextId=staged.m_nextId;graph=gi;error.clear();return true;
    }

    // Generated controller layout: fixed legacy/clock prefix, curve/key pairs,
    // then optional independent enable gates. Keep keys and node IDs stable.
    static std::string morphTrackEnableField(const std::string& keys)
    {
        return "morphTrackEnabled"+keys.substr(9);
    }
    static size_t morphTrackEnd(const BlueprintDocument::Graph& g,size_t base)
    {
        size_t end=base;
        while(end+1<g.nodes.size()&&g.nodes[end].kind=="animation:morph-curve")end+=2;
        return end;
    }
    static size_t morphTrackGate(const BlueprintDocument::Graph& g,size_t end,const std::string& field)
    {
        for(size_t i=end;i+1<g.nodes.size();i+=2)
            if(g.nodes[i].kind=="and:bool"&&g.nodes[i+1].ref==field)return i;
        return g.nodes.size();
    }

    bool BlueprintDocument::actorMorphCurve(const std::string& id,size_t component,const std::string& target,MorphCurveDraft& draft,float& phase,std::string& owner,std::string& error,std::string* keyField) const
    {
        const auto* asset=visualAsset(id);std::string source;JsonTree tree;
        if(!asset||asset->kind!="actor"||!asset->dependencies.empty()||!visualActorSource(id,source,error)||!tree.parse(source.data(),source.size()))
        {error="Select an independent actor.";return false;}
        const auto items=tree.root()["entities"];
        if(component>=items.count()){error="Invalid actor component.";return false;}
        const std::string behaviour=items[static_cast<u32>(component)]["behaviour"].text();
        if(behaviour.rfind("BP_Behaviour_",0)!=0){error="No saved morph curve.";return false;}
        const std::string scope="behaviour:"+behaviour.substr(13);
        if(!parentBehaviour(scope).empty()){error="Inherited Behaviour must be edited in its graph.";return false;}
        // Only recover the recognizable generated controller. Do not guess
        // which field drives an arbitrary hand-wired or shared curve graph.
        const Graph* update=nullptr;const Graph* start=nullptr;
        for(const auto& g:graphs)if(g.owner==scope)
        {if(g.name=="update")update=&g;else if(g.name=="start")start=&g;}
        if(!update||!start){error="No matching generated morph controller.";return false;}
        const bool clock=update->nodes.size()>=12&&update->nodes[6].kind=="animation:morph-phase";
        const size_t base=clock?12:6,baseLinks=clock?12:5;
        const size_t end=morphTrackEnd(*update,base);
        if(update->nodes.size()<base||end>base+30||(update->nodes.size()-end)%2||
           (update->nodes.size()-end)/2>1+(end-base)/2||
           update->links.size()!=baseLinks+5*((end-base)/2)+(update->nodes.size()-end))
        {error="No matching generated morph controller.";return false;}
        const auto& ns=update->nodes;
        if(ns[0].kind!="entry"||ns[1].kind!="event:entity"||ns[2].kind!="animation:morph-curve"||
           ns[4].ref!="morphPhase"||ns[5].ref!="morphEnabled")
        {error="Morph graph has been customized; edit its fields directly.";return false;}
        const auto linked=[&](size_t from,const char* output,size_t to,const char* input)
        {return std::any_of(update->links.begin(),update->links.end(),[&](const Link& link){return link.from==from&&link.to==to&&link.output==output&&link.input==input;});};
        if(clock&&(ns[6].kind!="animation:morph-phase"||ns[7].kind!="event:delta"||
           ns[8].ref!="morphDuration"||ns[9].ref!="morphAutoPlay"||ns[10].ref!="morphLoop"||ns[11].ref!="morphPhase"||
           !linked(0,"then",11,"in")||!linked(11,"then",2,"in")||!linked(6,"result",11,"value")||
           !linked(4,"value",6,"phase")||!linked(7,"value",6,"dt")||!linked(8,"value",6,"duration")||
           !linked(9,"value",6,"playing")||!linked(10,"value",6,"loop")))
        {error="Morph playback graph has been customized.";return false;}
        if((!clock&&!linked(0,"then",2,"in"))||!linked(1,"value",2,"actor")||!linked(3,"value",2,"keys")||!linked(4,"value",2,"phase"))
        {error="No matching morph target controller.";return false;}
        std::string selectedField;
        std::vector<std::string> targets,usedFields;
        size_t usedGates=0;
        const auto track=[&](size_t node,const std::string& field)
        {
            bool validField=field=="morphKeys";
            for(unsigned i=2;i<=16;++i)if(field=="morphKeys"+std::to_string(i))validField=true;
            if(!validField||std::find(usedFields.begin(),usedFields.end(),field)!=usedFields.end()||
               ns[node].kind!="animation:morph-curve")return false;
            usedFields.push_back(field);
            const auto enableField=morphTrackEnableField(field);
            const size_t gate=morphTrackGate(*update,end,enableField);
            if(gate==ns.size())
            {
                if(!linked(5,"value",node,"enabled"))return false;
            }
            else
            {
                if(!linked(5,"value",gate,"a")||!linked(gate+1,"value",gate,"b")||!linked(gate,"result",node,"enabled")||
                   std::none_of(start->fields.begin(),start->fields.end(),[&](const Field& f)
                   {return f.name==enableField&&f.type=="bool"&&f.initialized&&(f.value=="true"||f.value=="false");}))return false;
                ++usedGates;
            }
            const auto name=std::find_if(ns[node].values.begin(),ns[node].values.end(),[](const InputValue& v){return v.pin=="name";});
            if(name==ns[node].values.end()||name->value.empty()||std::find(targets.begin(),targets.end(),name->value)!=targets.end())return false;
            targets.push_back(name->value);
            if(name->value==target||(target.empty()&&selectedField.empty()))selectedField=field;
            return true;
        };
        if(!track(2,ns[3].ref)){error="Invalid first morph track.";return false;}
        size_t tail=2;
        for(size_t i=base;i<end;i+=2)
        {
            const auto& key=ns[i+1].ref;
            if(!linked(tail,"then",i,"in")||!linked(1,"value",i,"actor")||
               !linked(i+1,"value",i,"keys")||!linked(4,"value",i,"phase")||!track(i,key))
            {error="Morph tracks have been customized.";return false;}
            tail=i;
        }
        if(usedGates!=(ns.size()-end)/2){error="Unrecognized morph enable gate.";return false;}
        if(selectedField.empty()){error="No saved curve for this morph target.";return false;}
        const Field* keys=nullptr;const Field* position=nullptr;
        for(const auto& field:start->fields)
        {
            if(field.name==selectedField&&field.type=="array<Vec2>"&&field.initialized)keys=&field;
            if(field.name=="morphPhase"&&field.type=="float"&&field.initialized)position=&field;
        }
        std::vector<std::string> parts;
        if(!keys||!position||!blueprintFieldDefaultParts(keys->type,keys->value,parts))
        {error="Invalid saved morph fields.";return false;}
        MorphCurveDraft next;next.x.clear();next.y.clear();
        for(const auto& part:parts)
        {
            std::vector<std::string> xy;
            if(!blueprintInputComponents("Vec2",part,xy)||xy.size()!=2){error="Invalid saved morph key.";return false;}
            next.x.push_back(std::strtof(xy[0].c_str(),nullptr));next.y.push_back(std::strtof(xy[1].c_str(),nullptr));
        }
        const float p=std::strtof(position->value.c_str(),nullptr);
        if(!next.valid()||!std::isfinite(p)||p<0||p>1){error="Invalid saved morph curve.";return false;}
        draft=std::move(next);phase=p;owner=scope;if(keyField)*keyField=selectedField;error.clear();return true;
    }

    bool BlueprintDocument::actorMorphCurves(const std::string& id,size_t component,std::vector<NamedMorphCurve>& tracks,float& phase,std::string& error) const
    {
        MorphCurveDraft first;float p=0;std::string owner;
        if(!actorMorphCurve(id,component,"",first,p,owner,error))return false;
        std::vector<NamedMorphCurve> next;
        for(const auto& g:graphs)if(g.owner==owner&&g.name=="update")
            for(const auto& node:g.nodes)if(node.kind=="animation:morph-curve")
            {
                const auto targetName=std::find_if(node.values.begin(),node.values.end(),[](const InputValue& v){return v.pin=="name";});
                if(targetName==node.values.end()||next.size()>=16){error="Invalid morph track.";return false;}
                NamedMorphCurve item;item.name=targetName->value;
                float q=0;std::string scope,keyField;
                if(!actorMorphCurve(id,component,item.name,item.curve,q,scope,error,&keyField))return false;
                const size_t base=g.nodes.size()>=12&&g.nodes[6].kind=="animation:morph-phase"?12:6;
                const auto enableField=morphTrackEnableField(keyField);
                if(morphTrackGate(g,morphTrackEnd(g,base),enableField)<g.nodes.size())
                    for(const auto& start:graphs)if(start.owner==scope&&start.name=="start")
                        for(const auto& field:start.fields)if(field.name==enableField)item.enabled=field.value=="true";
                next.push_back(std::move(item));
            }
        if(next.empty()){error="No saved morph tracks.";return false;}
        tracks=std::move(next);phase=p;error.clear();return true;
    }

    bool BlueprintDocument::setActorMorphTrackEnabled(const std::string& id,size_t component,const std::string& target,bool enabled,std::string& error)
    {
        if(target.empty()){error="Select a saved morph track.";return false;}
        MorphCurveDraft draft;float phase=0;std::string owner,keyField;
        if(!actorMorphCurve(id,component,target,draft,phase,owner,error,&keyField))return false;
        size_t gi=0;while(gi<graphs.size()&&(graphs[gi].owner!=owner||graphs[gi].name!="update"))++gi;
        if(gi==graphs.size()){error="Missing morph controller.";return false;}
        const auto& original=graphs[gi];
        const size_t base=original.nodes.size()>=12&&original.nodes[6].kind=="animation:morph-phase"?12:6;
        const size_t end=morphTrackEnd(original,base);
        size_t nodeIndex=2;
        if(original.nodes[3].ref!=keyField)
        {
            nodeIndex=base;while(nodeIndex<end&&original.nodes[nodeIndex+1].ref!=keyField)nodeIndex+=2;
        }
        if(nodeIndex>=end){error="Missing morph track.";return false;}
        const auto enableField=morphTrackEnableField(keyField);
        const size_t gate=morphTrackGate(original,end,enableField);
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        if(gate==original.nodes.size())
        {
            for(const auto& item:graphs)if(item.owner==owner)
            {
                for(const auto& field:item.fields)if(field.name==enableField){error="Morph enable field already exists.";return false;}
                for(const auto& node:item.nodes)if(node.ref==enableField){error="Morph enable field already has references.";return false;}
            }
        }
        if(!staged.editVariableDeclaration(owner,"field "+enableField+":bool="+(enabled?"true":"false"),error))return false;
        if(gate==original.nodes.size())
        {
            const float x=original.nodes[nodeIndex].x,y=original.nodes[nodeIndex].y;
            if(!staged.setActorFieldExposed(owner,enableField,true,error)||
               !staged.addNode(gi,"and:bool",x-200,y+140,error)||
               !staged.addVariableNode(gi,enableField,false,false,x-420,y+220,error)||
               !staged.disconnect(gi,nodeIndex,"enabled",false)||
               !staged.connect(gi,5,"value",gate,"a",error)||
               !staged.connect(gi,gate+1,"value",gate,"b",error)||
               !staged.connect(gi,gate,"result",nodeIndex,"enabled",error))return false;
        }
        if(!staged.actorMorphCurve(id,component,target,draft,phase,owner,error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;error.clear();return true;
    }

    bool BlueprintDocument::actorMorphTiming(const std::string& id,size_t component,float& duration,bool& loop,bool& autoPlay,std::string& error) const
    {
        MorphCurveDraft draft;float phase=0;std::string owner;
        if(!actorMorphCurve(id,component,"",draft,phase,owner,error))return false;
        for(const auto& item:graphs)if(item.owner==owner&&item.name=="update")
            if(item.nodes.size()<12||item.nodes[6].kind!="animation:morph-phase")
            {error="This legacy controller has no automatic clock.";return false;}
        for(const auto& item:graphs)if(item.owner==owner&&item.name=="start")
        {
            const Field *seconds=nullptr,*repeat=nullptr,*playing=nullptr;
            for(const auto& field:item.fields)
            {
                if(field.name=="morphDuration"&&field.type=="float"&&field.initialized)seconds=&field;
                if(field.name=="morphLoop"&&field.type=="bool"&&field.initialized)repeat=&field;
                if(field.name=="morphAutoPlay"&&field.type=="bool"&&field.initialized)playing=&field;
            }
            if(!seconds||!repeat||!playing)break;
            const float value=std::strtof(seconds->value.c_str(),nullptr);
            if(!std::isfinite(value)||value<=0.f||
               (repeat->value!="true"&&repeat->value!="false")||(playing->value!="true"&&playing->value!="false"))break;
            duration=value;loop=repeat->value=="true";autoPlay=playing->value=="true";error.clear();return true;
        }
        error="Invalid saved morph clock fields.";return false;
    }

    bool BlueprintDocument::editActorMorphTiming(const std::string& id,size_t component,float duration,bool loop,bool autoPlay,std::string& error)
    {
        if(!std::isfinite(duration)||duration<0.25f||duration>8.f){error="Choose a duration from 0.25 to 8 seconds.";return false;}
        float previousDuration=0;bool previousLoop=false,previousAuto=false;
        if(!actorMorphTiming(id,component,previousDuration,previousLoop,previousAuto,error))return false;
        MorphCurveDraft draft;float phase=0;std::string owner;
        if(!actorMorphCurve(id,component,"",draft,phase,owner,error))return false;
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        if(!staged.editVariableDeclaration(owner,"field morphDuration:float="+std::to_string(duration),error)||
           !staged.editVariableDeclaration(owner,std::string("field morphLoop:bool=")+(loop?"true":"false"),error)||
           !staged.editVariableDeclaration(owner,std::string("field morphAutoPlay:bool=")+(autoPlay?"true":"false"),error))return false;
        recordGraphList();graphs.swap(staged.graphs);error.clear();return true;
    }

    bool BlueprintDocument::editActorMorphCurve(const std::string& id,size_t component,const std::string& target,const MorphCurveDraft& draft,float phase,size_t& graph,std::string& error)
    {
        MorphCurveDraft previous;float previousPhase=0;std::string owner,keyField;
        if(!actorMorphCurve(id,component,target,previous,previousPhase,owner,error,&keyField))return false;
        const auto json=draft.json();
        if(json.empty()||!std::isfinite(phase)||phase<0||phase>1){error="Invalid edited morph curve.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        if(!staged.editVariableDeclaration(owner,"field "+keyField+":array<Vec2>="+json,error)||
           !staged.editVariableDeclaration(owner,"field morphPhase:float="+std::to_string(phase),error))return false;
        size_t gi=0;while(gi<staged.graphs.size()&&(staged.graphs[gi].owner!=owner||staged.graphs[gi].name!="update"))++gi;
        if(gi==staged.graphs.size()){error="Missing morph Update graph.";return false;}
        recordGraphList();graphs.swap(staged.graphs);graph=gi;error.clear();return true;
    }

    bool BlueprintDocument::appendActorMorphCurve(const std::string& id,size_t component,const std::string& target,const MorphCurveDraft& draft,size_t& graph,std::string& error)
    {
        const auto json=draft.json();
        if(json.empty()||target.empty()||target.size()>64||std::any_of(target.begin(),target.end(),[](unsigned char ch){return ch<32||ch==127;}))
        {error="Invalid morph target or curve.";return false;}
        MorphCurveDraft first;float phase=0;std::string owner;
        if(!actorMorphCurve(id,component,"",first,phase,owner,error))return false;
        size_t gi=0;while(gi<graphs.size()&&(graphs[gi].owner!=owner||graphs[gi].name!="update"))++gi;
        if(gi==graphs.size()){error="Missing morph controller.";return false;}
        const auto& g=graphs[gi];
        for(const auto& node:g.nodes)if(node.kind=="animation:morph-curve")
            for(const auto& v:node.values)if(v.pin=="name"&&v.value==target)
            {error="This target already has a curve; reopen it instead.";return false;}
        const size_t base=g.nodes.size()>=12&&g.nodes[6].kind=="animation:morph-phase"?12:6;
        const size_t end=morphTrackEnd(g,base),tracks=1+(end-base)/2;
        if(tracks>=16){error="Morph controller supports up to 16 tracks.";return false;}
        std::string fieldName;
        for(unsigned slot=1;slot<=16;++slot)
        {
            const std::string candidate=slot==1?"morphKeys":"morphKeys"+std::to_string(slot);
            bool used=false;
            for(const auto& item:graphs)if(item.owner==owner)
            {
                for(const auto& field:item.fields)if(field.name==candidate)used=true;
                for(const auto& node:item.nodes)if(node.ref==candidate)used=true;
            }
            if(!used){fieldName=candidate;break;}
        }
        if(fieldName.empty()){error="No free morph key field.";return false;}
        const size_t tail=tracks==1?2:end-2;
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        if(!staged.editVariableDeclaration(owner,"field "+fieldName+":array<Vec2>="+json,error))return false;
        const size_t node=staged.graphs[gi].nodes.size(),keyNode=node+1;
        const float xx=1050.f+static_cast<float>(tracks)*320.f;
        if(!staged.addNode(gi,"animation:morph-curve",xx,60,error)||
           !staged.addVariableNode(gi,fieldName,false,false,xx,340,error)||
           !staged.setInputValue(gi,node,"name",target,error)||
           !staged.connect(gi,tail,"then",node,"in",error)||
           !staged.connect(gi,1,"value",node,"actor",error)||
           !staged.connectCompatible(gi,keyNode,"value",node,"keys",error)||
           !staged.connect(gi,4,"value",node,"phase",error)||
           !staged.connect(gi,5,"value",node,"enabled",error))return false;
        // New curve/key pair belongs before existing enable gates.
        auto& update=staged.graphs[gi];
        if(end<node)
        {
            std::rotate(update.nodes.begin()+static_cast<std::ptrdiff_t>(end),update.nodes.begin()+static_cast<std::ptrdiff_t>(node),update.nodes.end());
            const auto remap=[&](size_t index){return index<end?index:index<node?index+2:end+(index-node);};
            for(auto& link:update.links){link.from=remap(link.from);link.to=remap(link.to);}
        }
        MorphCurveDraft verified;float checkedPhase=0;std::string checkedOwner;
        if(!staged.actorMorphCurve(id,component,target,verified,checkedPhase,checkedOwner,error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;graph=gi;error.clear();return true;
    }

    bool BlueprintDocument::removeActorMorphCurve(const std::string& id,size_t component,const std::string& target,size_t& graph,std::string& error)
    {
        if(target.empty()){error="Select a saved morph track.";return false;}
        MorphCurveDraft draft;float phase=0;std::string owner,keyField;
        if(!actorMorphCurve(id,component,target,draft,phase,owner,error,&keyField))return false;
        std::vector<NamedMorphCurve> tracks;
        if(!actorMorphCurves(id,component,tracks,phase,error))return false;
        if(tracks.size()<2){error="Keep at least one track; remove the Behaviour manually to clear the controller.";return false;}
        size_t gi=0;while(gi<graphs.size()&&(graphs[gi].owner!=owner||graphs[gi].name!="update"))++gi;
        if(gi==graphs.size()){error="Missing morph controller.";return false;}
        for(const auto& item:graphs)if(item.owner==owner&&item.name=="start")
            for(const auto& field:item.fields)if(field.name==keyField&&field.exposed)
            {error="Unexpose the curve field before removing this track.";return false;}
        const auto& original=graphs[gi];
        const size_t base=original.nodes.size()>=12&&original.nodes[6].kind=="animation:morph-phase"?12:6;
        const size_t end=morphTrackEnd(original,base);
        const auto enableField=morphTrackEnableField(keyField);
        const size_t gate=morphTrackGate(original,end,enableField);
        if(gate<original.nodes.size())
            for(const auto& item:graphs)if(item.owner==owner&&item.name=="start")
                for(const auto& field:item.fields)if(field.name==enableField&&field.exposed)
                {error="Unexpose the track enable field before deleting this track.";return false;}
        size_t nodeIndex=2;
        if(original.nodes[3].ref!=keyField)
        {
            nodeIndex=base;
            while(nodeIndex<end&&original.nodes[nodeIndex+1].ref!=keyField)nodeIndex+=2;
        }
        if(nodeIndex>=end){error="Missing morph track.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        auto& update=staged.graphs[gi];
        if(nodeIndex==2)
        {
            // Promote the second track without renaming its field or changing its stable node IDs.
            std::swap(update.nodes[2],update.nodes[base]);
            std::swap(update.nodes[3],update.nodes[base+1]);
            // Unlike the common clock links, enabled inputs follow their track.
            for(auto& link:update.links)if(link.input=="enabled")
            {if(link.to==2)link.to=base;else if(link.to==base)link.to=2;}
            nodeIndex=base;
        }
        const size_t previous=nodeIndex==base?2:nodeIndex-2;
        const bool hasNext=nodeIndex+2<end;
        std::vector<size_t> deleted={nodeIndex,nodeIndex+1};
        if(gate<original.nodes.size()){deleted.push_back(gate);deleted.push_back(gate+1);}
        if(!staged.deleteNodes(gi,deleted,error))return false;
        if(hasNext&&!staged.connect(gi,previous,"then",nodeIndex,"in",error))return false;
        if(!staged.editVariableDeclaration(owner,"field -"+keyField,error))return false;
        if(gate<original.nodes.size()&&!staged.editVariableDeclaration(owner,"field -"+enableField,error))return false;
        std::vector<NamedMorphCurve> remaining;
        if(!staged.actorMorphCurves(id,component,remaining,phase,error)||remaining.size()+1!=tracks.size())
        {error="Remaining morph controller could not be validated.";return false;}
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;graph=gi;error.clear();return true;
    }

    bool BlueprintDocument::authorActorMorphCurve(const std::string& id,size_t component,const std::string& target,float peak,size_t& graph,std::string& error,const MorphCurveDraft* edited,float phase)
    {
        const auto* asset=visualAsset(id);
        if(!asset||asset->kind!="actor"||!asset->dependencies.empty()||target.empty()||target.size()>64||
           std::any_of(target.begin(),target.end(),[](unsigned char ch){return ch<32||ch==127;})||!std::isfinite(peak)||peak<0||peak>1)
        {error="Select an independent actor and a valid normalized morph weight.";return false;}
        std::string resolved;JsonTree tree;
        if(!visualActorSource(id,resolved,error)||!tree.parse(resolved.data(),resolved.size()))return false;
        const auto items=tree.root()["entities"];
        if(component>=items.count()||!items[static_cast<u32>(component)]["model"].isString())
        {error="Select a model component.";return false;}
        if(items[static_cast<u32>(component)]["behaviour"].exists())
        {error="Component already has a Behaviour. Add Apply morph weight curve to its graph manually.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::string owner;
        if(!staged.ensureActorComponentBehaviour(id,component,owner,error))return false;
        size_t gi=staged.graphs.size();
        for(size_t i=0;i<staged.graphs.size();++i)if(staged.graphs[i].owner==owner&&staged.graphs[i].name=="update"){gi=i;break;}
        if(gi==staged.graphs.size()||staged.graphs[gi].nodes.size()!=1||!staged.parentBehaviour(owner).empty())
        {error="Automatic authoring requires an empty independent Update graph.";return false;}
        MorphCurveDraft draft;draft.y[1]=peak;if(edited)draft=*edited;
        const auto json=draft.json();
        if(json.empty()||!std::isfinite(phase)||phase<0||phase>1){error="Invalid morph curve keys or phase.";return false;}
        const std::string keys="field morphKeys:array<Vec2>="+json;
        if(!staged.editVariableDeclaration(owner,keys,error)||
           !staged.editVariableDeclaration(owner,"field morphPhase:float="+std::to_string(phase),error)||
           !staged.editVariableDeclaration(owner,"field morphEnabled:bool=true",error)||
           !staged.editVariableDeclaration(owner,"field morphDuration:float=1",error)||
           !staged.editVariableDeclaration(owner,"field morphAutoPlay:bool=false",error)||
           !staged.editVariableDeclaration(owner,"field morphLoop:bool=true",error)||
           !staged.setActorFieldExposed(owner,"morphPhase",true,error)||
           !staged.setActorFieldExposed(owner,"morphEnabled",true,error)||
           !staged.setActorFieldExposed(owner,"morphDuration",true,error)||
           !staged.setActorFieldExposed(owner,"morphAutoPlay",true,error)||
           !staged.setActorFieldExposed(owner,"morphLoop",true,error))return false;
        bool ok=true;
        const auto add=[&](const char* kind,float x,float y){const auto n=staged.graphs[gi].nodes.size();if(ok)ok=staged.addNode(gi,kind,x,y,error);return n;};
        const auto field=[&](const char* key,float x,float y){const auto n=staged.graphs[gi].nodes.size();if(ok)ok=staged.addVariableNode(gi,key,false,false,x,y,error);return n;};
        const auto wire=[&](size_t from,const char* out,size_t to,const char* in){if(ok)ok=staged.connect(gi,from,out,to,in,error);};
        const auto actor=add("event:entity",20,220),curve=add("animation:morph-curve",1050,60);
        const auto keyNode=field("morphKeys",20,340),phaseNode=field("morphPhase",20,460),enabled=field("morphEnabled",20,580);
        const auto clockNode=add("animation:morph-phase",400,300),deltaNode=add("event:delta",20,700);
        const auto durationNode=field("morphDuration",20,820),playingNode=field("morphAutoPlay",20,940),loopNode=field("morphLoop",20,1060);
        const auto remember=staged.graphs[gi].nodes.size();
        if(ok)ok=staged.addVariableNode(gi,"morphPhase",false,true,720,60,error);
        wire(0,"then",remember,"in");wire(remember,"then",curve,"in");wire(actor,"value",curve,"actor");
        wire(phaseNode,"value",clockNode,"phase");wire(deltaNode,"value",clockNode,"dt");
        wire(durationNode,"value",clockNode,"duration");wire(playingNode,"value",clockNode,"playing");wire(loopNode,"value",clockNode,"loop");
        wire(clockNode,"result",remember,"value");
        if(ok)ok=staged.setInputValue(gi,curve,"name",target,error)&&staged.connectCompatible(gi,keyNode,"value",curve,"keys",error);
        wire(phaseNode,"value",curve,"phase");wire(enabled,"value",curve,"enabled");
        if(!ok||!staged.addComment(gi,{0,actor,curve,keyNode,phaseNode,enabled,clockNode,deltaNode,durationNode,playingNode,loopNode,remember},
            "Morph curve | Set morphAutoPlay to advance morphPhase using Update delta, morphDuration and morphLoop. Leave AutoPlay false for manual phase control. Disable morphEnabled to release the target to native animation. Reset phase to restart.",error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_nextId=staged.m_nextId;graph=gi;error.clear();return true;
    }

    bool BlueprintDocument::authorActorAnimationStates(const std::string& id,size_t component,const std::string& initialClip,size_t& graph,std::string& error)
    {
        const auto* asset=visualAsset(id);
        if(!asset||asset->kind!="actor"||!asset->dependencies.empty()||initialClip.empty()||initialClip.size()>64||
           std::any_of(initialClip.begin(),initialClip.end(),[](unsigned char c){return c<32||c==127;}))
        {error="Select an independent model actor and a valid initial clip.";return false;}
        std::string resolved;JsonTree tree;
        if(!visualActorSource(id,resolved,error)||!tree.parse(resolved.data(),resolved.size()))return false;
        const auto items=tree.root()["entities"];
        if(component>=items.count()||!items[static_cast<u32>(component)]["model"].isString())
        {error="Select a model component.";return false;}
        if(items[static_cast<u32>(component)]["behaviour"].exists())
        {error="Component already has a Behaviour. Add Apply named animation state manually.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::string owner;
        if(!staged.ensureActorComponentBehaviour(id,component,owner,error))return false;
        size_t gi=staged.graphs.size();
        for(size_t i=0;i<staged.graphs.size();++i)if(staged.graphs[i].owner==owner&&staged.graphs[i].name=="update"){gi=i;break;}
        if(gi==staged.graphs.size()||staged.graphs[gi].nodes.size()!=1||!staged.parentBehaviour(owner).empty())
        {error="Automatic authoring requires an empty independent Update graph.";return false;}
        if(!staged.editVariableDeclaration(owner,"field desiredAnimation:string="+initialClip,error)||
           !staged.editVariableDeclaration(owner,"field appliedAnimation:string",error)||
           !staged.editVariableDeclaration(owner,"field animationLoop:bool=true",error)||
           !staged.editVariableDeclaration(owner,"field transitionSeconds:float=0.25",error)||
           !staged.setActorFieldExposed(owner,"desiredAnimation",true,error)||
           !staged.setActorFieldExposed(owner,"animationLoop",true,error)||
           !staged.setActorFieldExposed(owner,"transitionSeconds",true,error))return false;
        bool ok=true;
        const auto add=[&](const char* kind,float x,float y){const auto n=staged.graphs[gi].nodes.size();if(ok)ok=staged.addNode(gi,kind,x,y,error);return n;};
        const auto field=[&](const char* key,bool setter,float x,float y){const auto n=staged.graphs[gi].nodes.size();if(ok)ok=staged.addVariableNode(gi,key,false,setter,x,y,error);return n;};
        const auto wire=[&](size_t from,const char* out,size_t to,const char* in){if(ok)ok=staged.connect(gi,from,out,to,in,error);};
        const auto actor=add("event:entity",20,220),desired=field("desiredAnimation",false,20,340),
            applied=field("appliedAnimation",false,20,460),loop=field("animationLoop",false,20,580),
            duration=field("transitionSeconds",false,20,700),transition=add("animation:state-named",350,60),
            remember=field("appliedAnimation",true,720,60);
        wire(0,"then",transition,"in");wire(actor,"value",transition,"actor");wire(desired,"value",transition,"desired");
        wire(applied,"value",transition,"applied");wire(loop,"value",transition,"loop");wire(duration,"value",transition,"change");
        wire(transition,"then",remember,"in");wire(transition,"result",remember,"value");
        if(!ok||!staged.addComment(gi,{0,actor,desired,applied,loop,duration,transition,remember},
            "Named animation states | Set desiredAnimation to a model clip from any gameplay branch. Set animationLoop and transitionSeconds before changing state. Playback retries until successful.",error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_nextId=staged.m_nextId;graph=gi;error.clear();return true;
    }

    bool BlueprintDocument::createLaunchpadActor(std::string& id,std::string& error)
    {
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::string next;if(!staged.createVisualAsset("actor",next,error)||!staged.renameVisualAsset(next,"Launch Pad",error))return false;
        auto assets=staged.m_visualAssets;
        for(auto& a:assets)if(a.id==next)a.source=R"({"entities":[{"name":"LaunchPad","shape":"box","size":[2,0.2,2],"color":[0.15,0.6,0.9,1]},{"name":"Trigger","place":[0,5,0],"size":[0.5,5,0.5],"cube":[2,2,2],"group":2,"hits":1,"wall":false}],"parents":[-1,0]})";
        if(!staged.replaceVisualAssets(assets,error))return false;
        std::string owner;if(!staged.ensureActorComponentBehaviour(next,1,owner,error))return false;
        size_t hit=staged.graphs.size();for(size_t i=0;i<staged.graphs.size();++i)if(staged.graphs[i].owner==owner&&staged.graphs[i].name=="onHit"){hit=i;break;}
        if(hit>=staged.graphs.size()){error="Missing native overlap event.";return false;}
        bool ok=true;
        const auto add=[&](const char* kind,float x,float y){const auto n=staged.graphs[hit].nodes.size();if(ok)ok=staged.addNode(hit,kind,x,y,error);return n;};
        const auto wire=[&](size_t a,const char* out,size_t b,const char* in){if(ok)ok=staged.connect(hit,a,out,b,in,error);};
        const auto val=[&](size_t n,const char* pin,const char* v){if(ok)ok=staged.setInputValue(hit,n,pin,v,error);};
        const auto find=add("api:Scene:Scene::find:string",320,60),other=add("event:other",30,250),same=add("actor:same",700,250),branch=add("branch",720,60);
        const auto motion=add("api:Entity:get_motion:Entity@",1040,250),launch=add("player:launch-motion",1420,250),set=add("api:Entity:set_motion:Entity@,Vec3",1440,60);
        val(find,"name","Player");wire(0,"then",find,"in");wire(find,"then",branch,"in");wire(other,"value",same,"a");wire(find,"result",same,"b");wire(same,"result",branch,"condition");
        wire(branch,"true",set,"in");wire(other,"value",motion,"target");wire(other,"value",set,"target");wire(motion,"result",launch,"motion");val(launch,"velocity","0,9,0");wire(launch,"result",set,"value");
        if(!ok||!staged.addComment(hit,{0,find,other,same,branch,motion,launch,set},"LAUNCH PAD | Native onHit fires for group 1. Compare the touching entity with the template Player, then add 9 m/s of upward velocity while preserving its horizontal motion.",error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_visualSerial=staged.m_visualSerial;m_nextId=staged.m_nextId;id=next;error.clear();return true;
    }
    bool BlueprintDocument::ensureActorBehaviour(const std::string& id,std::string& owner,std::string& error)
    {
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        const auto ensure=[&](auto&& self,const std::string& assetId,std::string& result)->bool
        {
            const auto* asset=staged.visualAsset(assetId);
            if(!asset||asset->kind!="actor"){error="Select an actor class.";return false;}
            const auto parentId=asset->dependencies.empty()?std::string():asset->dependencies.front();
            std::string parent;
            if(!parentId.empty()&&!self(self,parentId,parent))return false;
            const auto current=staged.actorBehaviour(assetId);
            if(!current.empty()&&current!=parent){result=current;return true;}
            const std::string local="Actor_"+assetId.substr(6);
            if(!staged.addBehaviour(local,error))return false;
            result="behaviour:"+local;
            for(auto& g:staged.graphs)if(g.owner==result&&g.name=="start"&&!parent.empty())g.parentBehaviour=parent.substr(10);
            return staged.setVisualActorProperty(assetId,0,"behaviour",local,error);
        };
        if(!ensure(ensure,id,owner))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        if(staged.graphs.size()==graphs.size()){error.clear();return true;}
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::validateBehaviourInheritance(std::string& error)const
    {
        for(const auto& behaviourName:behaviours())
        {
            const auto owner="behaviour:"+behaviourName;
            std::unordered_set<std::string> seen;
            for(auto at=owner;!at.empty();at=parentBehaviour(at))
            {
                if(!seen.insert(at).second||seen.size()>16||std::none_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==at&&g.name=="start";})||
                    (!moduleForOwner(at).empty()&&at!=owner))
                {error="Invalid or cyclic shared Behaviour inheritance.";return false;}
            }
            for(const auto& g:graphs)if(g.owner==owner&&g.kind=="function")
            {
                if(g.name=="Construction"&&(g.inlineMacro||g.returnType!="void"||!g.parameters.empty()))
                {error="Construction must be a callable void() graph.";return false;}
                const auto* base=function(parentBehaviour(owner),g.name);
                if(base&&(g.inlineMacro||base->inlineMacro||base->returnType!=g.returnType||base->parameters.size()!=g.parameters.size()||
                    !std::equal(base->parameters.begin(),base->parameters.end(),g.parameters.begin(),[](const BlueprintPin& a,const BlueprintPin& b){return a.name==b.name&&a.type==b.type&&a.constRef==b.constRef;})))
                {error="Override must preserve the inherited function signature: "+g.name;return false;}
            }
            // Check the actual virtual call graph for each concrete class, not
            // just the declaring class: a child override can introduce a cycle
            // into a previously acyclic parent function.
            std::vector<unsigned> state(graphs.size(),0);
            const auto visit=[&](auto&& self,const Graph* g)->bool
            {
                if(!g)return false;
                const auto index=static_cast<size_t>(g-graphs.data());
                if(state[index]==1){error="Recursive inherited function dispatch in "+owner+"/"+g->name;return false;}
                if(state[index]==2)return true;
                state[index]=1;
                for(const auto& node:g->nodes)if(blueprintInvokesFunction(node.kind)||node.kind=="call:parent")
                {
                    const auto* target=node.kind=="call:library"?libraryFunction(node.ref):node.kind=="call:parent"?function(parentBehaviour(g->owner),g->name):function(owner,node.ref);
                    if(!target){error="Missing inherited function in "+g->name;return false;}
                    if(!self(self,target))return false;
                    if(node.kind=="dispatch:broadcast")for(const auto* handler:dispatcherListeners(g->owner,node.ref))if(!self(self,function(owner,handler->name)))return false;
                }
                state[index]=2;return true;
            };
            for(const auto& g:graphs)if(g.kind=="function"&&function(owner,g.name)==&g&&!visit(visit,&g))return false;
            // A construction call may not recursively spawn its own class via
            // a helper. Keep this first implementation bounded by forbidding
            // linked actor spawning within the entire construction call chain.
            std::unordered_set<const Graph*> checked;
            const auto constructionSafe=[&](auto&& self,const Graph* g)->bool
            {
                if(!g||!checked.insert(g).second)return true;
                for(const auto& node:g->nodes)
                {
                    if(node.kind=="actor:spawn-asset"||node.kind=="time:delay"||node.kind=="time:retrigger-delay"||node.kind=="time:timer"){error="Construction graphs cannot spawn linked actors or schedule deferred work; use Start instead.";return false;}
                    if(node.kind=="async:start"){error="Construction graphs cannot launch coroutines.";return false;}
                    if(blueprintInvokesFunction(node.kind)&&!self(self,node.kind=="call:library"?libraryFunction(node.ref):function(owner,node.ref)))return false;
                    if(node.kind=="dispatch:broadcast")for(const auto* handler:dispatcherListeners(g->owner,node.ref))if(!self(self,function(owner,handler->name)))return false;
                    if(node.kind=="call:parent"&&!self(self,function(parentBehaviour(g->owner),g->name)))return false;
                }
                return true;
            };
            if(!constructionSafe(constructionSafe,function(owner,"Construction")))return false;
        }
        for(const auto& asset:m_visualAssets)if(asset.kind=="actor"&&actorSpawnFields(asset.id).size()>16)
        {error="An actor supports at most 16 exposed spawn fields.";return false;}
        return true;
    }
    bool BlueprintDocument::validateEditorConstruction(const std::string& classOwner,std::string& error)const
    {
        error.clear();
        const auto* construction=function(classOwner,"Construction");
        if(classOwner.rfind("behaviour:",0)!=0||!construction)
        {error="No Construction graph.";return false;}
        if(construction->returnType!="void"||!construction->parameters.empty()||construction->inlineMacro)
        {error="Construction must be a parameterless void function.";return false;}
        const auto safeType=[](const std::string& type)
        {
            for(const char* allowed:{"void","exec","bool","int","uint","float","double","string","Vec2","Vec3","Color","Entity@","Solid"})
                if(type==allowed)return true;
            return false;
        };
        std::unordered_set<const Graph*> visiting,complete;
        const auto visit=[&](auto&& self,const Graph* graph,unsigned depth)->bool
        {
            if(!graph||depth>32){error="Missing or too deeply nested Construction helper.";return false;}
            if(complete.count(graph))return true;
            if(!visiting.insert(graph).second){error="Recursive Construction preview call: "+graph->name;return false;}
            if(graph->dataRole=="coroutine"||!safeType(graph->returnType)||
                std::any_of(graph->parameters.begin(),graph->parameters.end(),[&](const BlueprintPin& pin){return !safeType(pin.type);}))
            {error="Runtime-only Construction helper signature: "+graph->name;return false;}
            for(const auto& node:graph->nodes)
            {
                const auto& k=node.kind;
                if(k=="call:function"||k=="call:expression"||k=="call:event"||k=="call:library"||k=="call:parent")
                {
                    const auto* target=k=="call:library"?libraryFunction(node.ref):k=="call:parent"?
                        function(parentBehaviour(graph->owner),graph->name):function(graph->owner,node.ref);
                    if(!self(self,target,depth+1))return false;
                    // Native callable methods use virtual dispatch. A parent's safe helper
                    // may be overridden by the selected concrete actor with an unsafe one.
                    // Macros and explicit parent calls are statically bound.
                    if(target&&!target->inlineMacro&&!target->sharedLibrary&&k!="call:parent")
                    {
                        const auto* actual=function(classOwner,node.ref);
                        if(!self(self,actual,depth+1))return false;
                    }
                    continue;
                }
                bool allowed=false;
                for(const char* exact:{"entry","return:function","event:entity","actor:component","actor:valid","null:entity",
                    "branch","sequence","repeat","make:Vec2","make:Vec3","make:Color","math:sin","math:cos","math:orbit-position",
                    "flow:do-once","flow:do-n","flow:flip-flop","flow:multi-gate","flow:controlled-gate","flow:switch-int","flow:priority","flow:cooldown","ai:in-view-cone",
                    "api:Entity:get_place:Entity@","api:Entity:get_angles:Entity@","api:Entity:get_size:Entity@",
                    "api:Entity:get_name:Entity@","api:Entity:get_color:Entity@","api:Entity:set_place:Entity@,Vec3",
                    "api:Entity:set_angles:Entity@,Vec3","api:Entity:set_size:Entity@,Vec3",
                    "api:Entity:set_color:Entity@,Color","api:Entity:set_name:Entity@,string",
                    "api:Entity:shape:Entity@,Solid,Color"})
                    if(k==exact){allowed=true;break;}
                if(k.rfind("literal:",0)==0||k.rfind("constant:color:",0)==0||k.rfind("select:",0)==0||k.rfind("var:get:",0)==0||k.rfind("var:set:",0)==0||
                    k.rfind("capture:",0)==0||(k.rfind("typed:",0)==0&&k.rfind("typed:global:",0)!=0))
                    allowed=true;
                const auto* base=blueprintSpec(k);
                if(base&&!base->operation.empty())allowed=true;
                BlueprintNodeSpec spec;
                if(!allowed||!nodeSpec(*graph,node,spec)||
                    std::any_of(spec.inputs.begin(),spec.inputs.end(),[&](const BlueprintPin& pin){return !safeType(pin.type);})||
                    std::any_of(spec.outputs.begin(),spec.outputs.end(),[&](const BlueprintPin& pin){return !safeType(pin.type);}))
                {error="Runtime-only node in "+graph->owner+"/"+graph->name+": "+k;return false;}
            }
            visiting.erase(graph);complete.insert(graph);return true;
        };
        return visit(visit,construction,0);
    }

    bool BlueprintDocument::createVisualActorChild(const std::string& parentId,std::string& id,std::string& error)
    {
        std::string resolved;if(!visualActorSource(parentId,resolved,error))return false;
        if(m_visualAssets.size()>=128||m_visualSerial>=999999999){error="Visual asset limit reached.";return false;}
        const auto* parent=visualAsset(parentId);const auto nextId="actor-"+std::to_string(m_visualSerial+1);
        auto assets=m_visualAssets;
        assets.push_back({nextId,"actor",parent->title.substr(0,120)+" Child","{\"rootOverrides\":{}}",{parentId}});
        if(!replaceVisualAssets(assets,error))return false;
        id=nextId;return true;
    }
    namespace
    {
        std::vector<std::string> actorOverrideKeys(const std::string& property)
        {
            if(property=="collision")return {"cube","sphere","capsule","exact","convex","colliderAt"};
            if(property=="simpleCollision"||property=="convexCollision")return {"cube","sphere","capsule","exact","convex","colliderAt","wall"};
            if(property=="model"||property=="shape")return {"model","shape","animate","animationBlueprint"};
            return {property};
        }
    }
    bool BlueprintDocument::supportsActorRootOverride(const std::string& property)
    {
        // Only inspector-facing fields supported by the existing inheritance resolver.
        static const std::string allowed="|name|place|angles|size|model|animate|animationBlueprint|camera|mass|friction|bounce|gravity|drag|collision|wall|group|hits|";
        return !property.empty()&&property.find('|')==std::string::npos&&allowed.find("|"+property+"|")!=std::string::npos;
    }
    bool BlueprintDocument::hasActorRootOverride(const std::string& id,const std::string& property) const
    {
        const auto* asset=visualAsset(id);
        if(!asset||asset->kind!="actor"||asset->dependencies.size()!=1||!supportsActorRootOverride(property))return false;
        std::string error;JsonValue delta;
        if(!delta.parse(asset->source.data(),asset->source.size(),error))return false;
        const auto* root=delta.find("rootOverrides");
        if(!root)return false;
        for(const auto& key:actorOverrideKeys(property))if(root->find(key.c_str()))return true;
        return false;
    }
    bool BlueprintDocument::resetActorRootOverride(const std::string& id,const std::string& property,std::string& error)
    {
        if(!supportsActorRootOverride(property)){error="Property does not support inherited root reset.";return false;}
        auto assets=m_visualAssets;
        for(auto& asset:assets)if(asset.id==id&&asset.kind=="actor"&&asset.dependencies.size()==1)
        {
            JsonValue delta;if(!delta.parse(asset.source.data(),asset.source.size(),error))return false;
            auto* root=delta.find("rootOverrides");
            if(!root||root->type()!=JsonValue::Type::Object){error="Invalid child actor overrides.";return false;}
            bool changed=false;
            for(const auto& key:actorOverrideKeys(property))if(root->find(key.c_str())){root->remove(key.c_str());changed=true;}
            if(!changed){error.clear();return true;}
            asset.source=delta.write(true);
            return replaceVisualAssets(assets,error);
        }
        error="Select a derived actor.";return false;
    }
    bool BlueprintDocument::resetVisualActorOverrides(const std::string& id,std::string& error,size_t component)
    {
        std::string resolved;std::vector<std::string> keys;
        if(!resolveVisualActor(id,resolved,keys,error))return false;
        if(component>=keys.size()){error="Select a component.";return false;}
        auto assets=m_visualAssets;
        for(auto& asset:assets)if(asset.id==id&&asset.kind=="actor"&&asset.dependencies.size()==1)
        {
            JsonValue delta;if(!delta.parse(asset.source.data(),asset.source.size(),error))return false;
            if(component==0)
            {
                auto* root=delta.find("rootOverrides");
                if(!root||!root->count()){error.clear();return true;}
                const auto local="BP_Behaviour_Actor_"+id.substr(6);
                const auto* binding=root->find("behaviour");
                const bool keep=binding&&binding->text()==local;
                if(keep&&root->count()==1){error.clear();return true;}
                JsonValue empty;if(!empty.parse("{}",2,error)||!root->setCopy(empty))return false;
                if(keep&&!text(*root,"behaviour",local))return false;
            }
            else
            {
                auto* table=delta.find("componentOverrides");
                if(!table||!table->find(keys[component].c_str())){error.clear();return true;}
                table->remove(keys[component].c_str());
                if(!table->count())delta.remove("componentOverrides");
            }
            asset.source=delta.write(true);return replaceVisualAssets(assets,error);
        }
        error="Select a derived actor.";return false;
    }
    namespace
    {
        bool storeActorOverrides(BlueprintDocument::VisualAsset& asset,const JsonValue& effective,const std::string& property,const std::string& keyId,bool rootComponent,std::string& error)
        {
            JsonValue delta;if(!delta.parse(asset.source.data(),asset.source.size(),error))return false;
            auto* overrides=delta.find("rootOverrides");
            if(!overrides||overrides->type()!=JsonValue::Type::Object){error="Invalid child actor overrides.";return false;}
            if(!rootComponent)
            {
                auto* table=delta.put("componentOverrides");if(!table)return false;
                overrides=table->put(keyId);if(!overrides)return false;
            }
            const auto keys=actorOverrideKeys(property);
            for(const auto& key:keys)
            {
                auto* target=overrides->put(key);if(!target)return false;
                if(const auto* value=effective.find(key.c_str())){if(!target->setCopy(*value))return false;}
                else target->setNull();
            }
            asset.source=delta.write(true);return true;
        }
    }
    bool BlueprintDocument::visualActorSource(const std::string& id,std::string& json,std::string& error)const
    {
        std::vector<std::string> keys;
        return resolveVisualActor(id,json,keys,error);
    }
    bool BlueprintDocument::resolveVisualActor(const std::string& id,std::string& json,std::vector<std::string>& keys,std::string& error)const
    {
        keys.clear();
        const auto* asset=visualAsset(id);
        if(!asset||asset->kind!="actor"){error="Select an actor definition.";return false;}
        std::string source=asset->source;
        if(!asset->dependencies.empty())
        {
            // Dependencies have already passed the document's acyclic, bounded validation.
            if(asset->dependencies.size()!=1){error="A child actor must have one parent.";return false;}
            JsonValue delta;
            if(!delta.parse(source.data(),source.size(),error)||delta.type()!=JsonValue::Type::Object){error="Invalid child actor definition.";return false;}
            for(u32 i=0;i<delta.count();++i)
            {
                const std::string key=delta.key(i);
                if(key!="rootOverrides"&&key!="componentOverrides"&&key!="additions"){error="Unknown child actor field.";return false;}
            }
            const auto* overrides=delta.find("rootOverrides");
            if(!overrides||overrides->type()!=JsonValue::Type::Object){error="Invalid child actor overrides.";return false;}
            if(!resolveVisualActor(asset->dependencies.front(),source,keys,error))return false;
            JsonValue parent;if(!parent.parse(source.data(),source.size(),error))return false;
            auto* entities=parent.find("entities");
            const auto* additions=delta.find("additions");
            if(additions)
            {
                if(additions->type()!=JsonValue::Type::Array){error="Invalid child component additions.";return false;}
                auto* parents=parent.find("parents");
                if(!parents){parents=parent.put("parents");if(!parents)return false;parents->setArray();auto* first=parents->add();if(!first)return false;first->setNumber(-1);}
                for(u32 i=0;i<additions->count();++i)
                {
                    const auto* entry=additions->at(i);
                    const auto* parentKey=entry->find("parent");const auto* definition=entry->find("entity");
                    if(!parentKey||parentKey->type()!=JsonValue::Type::String||!definition||definition->type()!=JsonValue::Type::Object||entities->count()>=32)
                    {error="Invalid child component or component limit reached.";return false;}
                    const auto at=std::find(keys.begin(),keys.end(),parentKey->text());
                    if(at==keys.end()){error="Inherited component parent no longer exists.";return false;}
                    const auto index=static_cast<double>(at-keys.begin());
                    auto* entity=entities->add();auto* p=parents->add();
                    if(!entity||!p||!entity->setCopy(*definition))return false;
                    p->setNumber(index);keys.push_back(id+":"+std::to_string(i+1));
                }
            }
            const std::string allowed="|name|place|angles|size|shape|model|animate|animationBlueprint|camera|mass|friction|bounce|gravity|drag|cube|sphere|capsule|exact|convex|colliderAt|wall|group|hits|behaviour|";
            const auto apply=[&](JsonValue* entity,const JsonValue* fields)->bool
            {
                if(!entity||!fields||fields->type()!=JsonValue::Type::Object){error="Invalid component overrides.";return false;}
                for(u32 i=0;i<fields->count();++i)
                {
                    const std::string key=fields->key(i);
                    if(key.empty()||key.find('|')!=std::string::npos||allowed.find("|"+key+"|")==std::string::npos)
                    {error="Unsupported child actor override: "+key;return false;}
                    const auto* value=fields->at(i);
                    if(value->type()==JsonValue::Type::Null)entity->remove(key.c_str());
                    else {auto* target=entity->put(key);if(!target||!target->setCopy(*value))return false;}
                }
                return true;
            };
            if(!apply(entities->at(0),overrides))return false;
            if(const auto* table=delta.find("componentOverrides"))
            {
                if(table->type()!=JsonValue::Type::Object){error="Invalid component override table.";return false;}
                for(u32 i=0;i<table->count();++i)
                {
                    const auto at=std::find(keys.begin(),keys.end(),table->key(i));
                    if(at==keys.end()||at==keys.begin()){error="Component override target no longer exists.";return false;}
                    if(!apply(entities->at(static_cast<u32>(at-keys.begin())),table->at(i)))return false;
                }
            }
            source=parent.write(true);
        }
        JsonTree tree;
        if(!tree.parse(source.data(),source.size())){error="Invalid actor JSON.";return false;}
        const auto root=tree.root(),entities=root["entities"],parents=root["parents"];
        const auto count=entities.count();
        if(!root.isObject()||!entities.isArray()||!count||count>32||
            root.count()!=(parents.exists()?2u:1u)||
            (parents.exists()?(!parents.isArray()||parents.count()!=count):count!=1))
        {error="Invalid actor hierarchy: use one root and at most 32 parent-first components.";return false;}
        unsigned depths[32]={};
        for(unsigned i=0;i<count;++i)
        {
            if(!entities[i].isObject()||(i&&entities[i]["onLand"].exists()))
            {error="Invalid actor component; terrain-relative placement is root-only.";return false;}
            if(!parents.exists())continue;
            const auto p=parents[i];const double n=p.exact();
            if(!p.isNumber()||(!i?n!=-1:!(n>=0&&n<i&&std::floor(n)==n)))
            {error="Actor component parent must precede the child.";return false;}
            if(i&&(depths[i]=depths[static_cast<unsigned>(n)]+1)>8)
            {error="Actor hierarchy nesting limit exceeded.";return false;}
        }
        if(asset->dependencies.empty())for(u32 i=0;i<count;++i)keys.push_back(id+":"+std::to_string(i));
        if(keys.size()!=count||source.size()>64*1024){error="Resolved actor exceeds source budget.";return false;}
        json=source;error.clear();return true;
    }
    bool BlueprintDocument::visualActorRoot(const std::string& id,std::string& json,std::string& error)const
    {
        std::string source;if(!visualActorSource(id,source,error))return false;
        JsonValue root;if(!root.parse(source.data(),source.size(),error))return false;
        json=root.find("entities")->at(0)->write(true);return true;
    }
    bool BlueprintDocument::setVisualActorShape(const std::string& id,const std::string& shape,std::string& error,size_t component)
    {
        if(shape!="box"&&shape!="sphere"&&shape!="capsule"&&shape!="plane")
        {error="Unsupported actor shape.";return false;}
        std::string checked;std::vector<std::string> keys;if(!resolveVisualActor(id,checked,keys,error))return false;
        auto assets=m_visualAssets;
        for(auto& a:assets)if(a.id==id)
        {
            JsonValue root;if(!root.parse(checked.data(),checked.size(),error))return false;
            auto* entities=root.find("entities");
            if(component>=entities->count()){error="Select a component.";return false;}
            auto* entity=entities->at(static_cast<unsigned>(component));
            const auto* previous=entity->find("shape");
            if(previous&&previous->text()==shape){error.clear();return true;}
            if(entity->find("model")){error="Remove the model before changing the primitive shape.";return false;}
            auto* value=entity->put("shape");if(!value){error="Cannot edit actor shape.";return false;}
            value->setText(shape);
            if(a.dependencies.empty())a.source=root.write(true);
            else if(!storeActorOverrides(a,*entity,"shape",keys[component],component==0,error))return false;
            return replaceVisualAssets(assets,error);
        }
        error="Actor not found.";return false;
    }
    bool BlueprintDocument::appendVisualActorComponent(const std::string& id,size_t parent,const std::string& shape,const std::string& place,std::string& error)
    {
        std::vector<std::string> xyz;
        if((shape!="box"&&shape!="sphere"&&shape!="capsule"&&shape!="plane"&&shape!="camera"&&shape!="trigger")||
            !blueprintInputComponents("Vec3",place,xyz))
        {error="Choose a shape and valid local XYZ.";return false;}
        std::string source;std::vector<std::string> keys;if(!resolveVisualActor(id,source,keys,error))return false;
        auto assets=m_visualAssets;
        for(auto& a:assets)if(a.id==id)
        {
            JsonValue root;if(!root.parse(source.data(),source.size(),error))return false;
            auto* entities=root.find("entities");
            if(parent>=entities->count()||entities->count()>=32){error="Invalid parent or component limit reached.";return false;}
            auto* parents=root.find("parents");
            if(!parents){parents=root.put("parents");if(!parents)return false;parents->setArray();auto* first=parents->add();if(!first)return false;first->setNumber(-1);}
            unsigned depth=1;
            for(auto at=parent;at;at=static_cast<size_t>(parents->at(static_cast<unsigned>(at))->number()))++depth;
            if(depth>8){error="Actor hierarchy nesting limit reached.";return false;}
            auto* child=entities->add();auto* p=parents->add();
            if(!child||!p||!text(*child,"name",std::string(shape=="camera"?"Camera":"Component")+std::to_string(entities->count()-1))||
                (shape=="camera"?!number(*child,"camera",60):shape=="trigger"?false:!text(*child,"shape",shape)))
            {error="Cannot allocate component.";return false;}
            if(shape=="trigger"){auto* cube=child->put("cube");if(!cube)return false;cube->setArray();for(unsigned axis=0;axis<3;++axis){auto* v=cube->add();if(!v)return false;v->setNumber(1);}if(!number(*child,"group",2)||!number(*child,"hits",1))return false;auto* wall=child->put("wall");if(!wall)return false;wall->setFlag(false);}
            p->setNumber(static_cast<double>(parent));
            auto* position=child->put("place");if(!position)return false;position->setArray();
            for(const auto& value:xyz){auto* axis=position->add();if(!axis)return false;axis->setNumber(std::strtod(value.c_str(),nullptr));}
            if(a.dependencies.empty())a.source=root.write(true);
            else
            {
                JsonValue delta;if(!delta.parse(a.source.data(),a.source.size(),error))return false;
                auto* additions=delta.find("additions");
                if(!additions){additions=delta.put("additions");if(!additions)return false;additions->setArray();}
                auto* entry=additions->add();if(!entry||!text(*entry,"parent",keys[parent]))return false;
                auto* definition=entry->put("entity");if(!definition||!definition->setCopy(*child))return false;
                // Names stay fixed when a parent later adds components.
                if(!text(*definition,"name",std::string(shape=="camera"?"Camera":"Component")+a.id.substr(6)+"_"+std::to_string(additions->count())))return false;
                a.source=delta.write(true);
            }
            BlueprintDocument staged;
            if(!validVisualAssets(assets,error))return false;
            staged.m_visualAssets=assets;
            for(const auto& dependent:assets)if(dependent.kind=="actor"&&dependent.source.find("\"rootOverrides\"")!=std::string::npos)
            {std::string resolved;if(!staged.visualActorSource(dependent.id,resolved,error))return false;}
            return replaceVisualAssets(assets,error);
        }
        error="Actor not found.";return false;
    }
    bool BlueprintDocument::visualActorRuntimeSource(const std::string& id,std::string& json,std::string& error)const
    {
        std::string source;if(!visualActorSource(id,source,error))return false;
        JsonValue root;if(!root.parse(source.data(),source.size(),error))return false;
        auto* entities=root.find("entities");bool changed=false;
        for(u32 i=0;i<entities->count();++i)
        {
            auto* item=entities->at(i);
            const auto* ref=item->find("animationBlueprint");
            if(!ref)continue;
            const auto* model=item->find("model");
            const auto* pose=visualAsset(ref->text());
            if(ref->type()!=JsonValue::Type::String||!model||model->type()!=JsonValue::Type::String||
               !pose||(pose->kind!="animation"&&pose->kind!="state-machine"))
            {error="Animation Blueprint requires a valid model and animation asset.";return false;}
            JsonValue graph;if(!graph.parse(pose->source.data(),pose->source.size(),error))return false;
            item->remove("animationBlueprint");
            auto* field=item->put(pose->kind=="state-machine"?"poseStateMachine":"poseGraph");if(!field||!field->setCopy(graph))return false;
            changed=true;
        }
        json=changed?root.write(true):source;
        if(json.size()>64*1024){error="Expanded actor exceeds source budget.";return false;}
        error.clear();return true;
    }

    bool BlueprintDocument::visualActorForOwner(const std::string& id,const std::string& owner,std::string& json,std::string& error)const
    {
        std::string source;if(!visualActorRuntimeSource(id,source,error))return false;
        JsonTree tree;if(!tree.parse(source.data(),source.size()))return false;
        for(auto item=tree.root()["entities"].first();item.exists();item=item.next())
        {
            const auto ref=item["behaviour"];
            if(!ref.exists())continue;
            const std::string behaviourName=ref.text();
            if(!ref.isString()||behaviourName.rfind("BP_Behaviour_",0)!=0||!canAttach(owner,behaviourName.substr(13)))
            {error="Actor references missing or out-of-scope Blueprint Behaviour: "+behaviourName;return false;}
        }
        json.swap(source);error.clear();return true;
    }
    namespace
    {
        bool actorTransform(JsonValue& item,const std::string& property,const std::string& value,std::string& error)
        {
            std::vector<std::string> xyz;
            if(!blueprintInputComponents("Vec3",value,xyz)){error="Enter three finite numbers separated by commas.";return false;}
            double values[3]={};
            for(size_t i=0;i<3;++i)
            {
                values[i]=std::strtod(xyz[i].c_str(),nullptr);
                if(!std::isfinite(values[i])||std::abs(values[i])>1000000||(property=="size"&&values[i]<=0))
                {error="Transform outside supported range; size must be positive.";return false;}
            }
            auto* field=item.put(property);if(!field)return false;field->setArray();
            for(double n:values){auto* v=field->add();if(!v)return false;v->setNumber(n);}
            return true;
        }
        bool actorCollision(JsonValue* item,const std::string& value,bool generateConvex,std::string& error)
        {
            // Exactly one native collider. The dimensions are in engine units.
            std::string shape=value;
            const auto colon=value.find(':');
            if(colon!=std::string::npos)shape=value.substr(0,colon);
            std::vector<std::string> xyz;
            if(shape!="none"&&shape!="box"&&shape!="sphere"&&shape!="capsule"&&shape!="convex")
            {error="Use none, box:X,Y,Z, sphere:radius, capsule:radius,height or convex:corners,pieces.";return false;}
            if(generateConvex&&shape!="convex"){error="Generate convex collision requires a convex hull.";return false;}
            std::string raw=colon==std::string::npos?"":value.substr(colon+1);
            if(shape=="convex")
            {
#if !__has_include("scene/hulls.h")
                error="Convex collision requires the upstream native hull engine. This build cannot generate it.";return false;
#else
                if(colon==std::string::npos)raw="24,8";
                const auto comma=raw.find(',');
                if(comma==std::string::npos||!literal("literal:uint",raw.substr(0,comma))||!literal("literal:uint",raw.substr(comma+1)))
                {error="Convex collision requires integer corners,pieces (4-64, 1-32).";return false;}
                xyz={raw.substr(0,comma),raw.substr(comma+1)};
                const auto corners=std::strtoul(xyz[0].c_str(),nullptr,10);
                const auto pieces=std::strtoul(xyz[1].c_str(),nullptr,10);
                if(corners<4||corners>64||pieces<1||pieces>32){error="Convex collision requires 4-64 corners and 1-32 pieces.";return false;}
                // A generated box's local centre is not a hull offset: hulls use the original mesh coordinates.
                if(!item->find("convex"))item->remove("colliderAt");
                if(generateConvex){auto* solid=item->put("wall");if(!solid)return false;solid->setFlag(true);}
#endif
            }
            else if(shape=="box")
            {
                if(!blueprintInputComponents("Vec3",raw,xyz)){error="Box requires X,Y,Z dimensions.";return false;}
            }
            else if(shape=="sphere")
            {
                if(!literal("literal:float",raw)){error="Sphere requires a radius.";return false;}
                xyz={raw};
            }
            else if(shape=="capsule")
            {
                const auto comma=raw.find(',');
                if(comma==std::string::npos||!literal("literal:float",raw.substr(0,comma))||!literal("literal:float",raw.substr(comma+1)))
                {error="Capsule requires radius,height.";return false;}
                xyz={raw.substr(0,comma),raw.substr(comma+1)};
            }
            else if(colon!=std::string::npos){error="Use none without dimensions.";return false;}
            std::vector<double> dimensions;
            for(const auto& axis:xyz)
            {
                const double n=std::strtod(axis.c_str(),nullptr);
                if(n<=0||n>1000000){error="Collider dimensions must be positive.";return false;}
                dimensions.push_back(n);
            }
            if(shape=="capsule"&&dimensions[1]<2*dimensions[0]){error="Capsule height must be at least twice its radius.";return false;}
            for(const char* key:{"cube","sphere","capsule","exact","convex"})item->remove(key);
            if(shape!="none")
            {
                auto* field=item->put(shape=="box"?"cube":shape);if(!field)return false;
                if(shape=="sphere")field->setNumber(dimensions[0]);
                else
                {
                    field->setArray();
                    for(double n:dimensions){auto* v=field->add();if(!v)return false;v->setNumber(n);}
                }
            }
            return true;
        }
        bool actorName(JsonValue& item,const std::string& value,std::string& error)
        {
            if(value.empty()||value.size()>23||std::any_of(value.begin(),value.end(),[](unsigned char ch){return ch<32||ch==127;}))
            {error="Use a nonempty component name of at most 23 UTF-8 bytes.";return false;}
            return text(item,"name",value);
        }
    }
    bool BlueprintDocument::visualActorInstance(const std::string& id,const std::string& owner,const std::vector<InputValue>& overrides,std::string& json,std::string& error)const
    {
        std::string source;if(!visualActorForOwner(id,owner,source,error))return false;
        JsonValue root;if(!root.parse(source.data(),source.size(),error))return false;
        auto* item=root.find("entities")->at(0);
        bool edited=false;
        for(const auto& v:overrides)
        {
            if(v.value.empty())continue; // Empty means inherit, not reset to zero.
            if(v.pin=="instanceName"){if(!actorName(*item,v.value,error))return false;edited=true;}
            else if(v.pin=="collisionOverride")
            {
                if(!actorCollision(item,v.value,false,error))return false;
                edited=true;
            }
            else if(v.pin=="rotationOverride"||v.pin=="sizeOverride")
            {
                if(!actorTransform(*item,v.pin=="rotationOverride"?"angles":"size",v.value,error))return false;
                edited=true;
            }
        }
        json=edited?root.write(true):source;error.clear();return true;
    }
    namespace
    {
        using BakeVector=Vec3;
        BakeVector bakeVector(JsonTree::Value value,BakeVector fallback={})
        {
            if(value.isNumber())return {value.number(),value.number(),value.number()};
            if(!value.isArray()||value.count()!=3)return fallback;
            return {value[0u].number(),value[1u].number(),value[2u].number()};
        }
        // Export only staged project assets, never arbitrary own:/engine: paths.
        std::string bakeModelPath(const std::string& root,const std::string& owner,const std::string& reference)
        {
            if(!blueprintAssetRoot(root)||(owner!="Screen"&&!blueprintAssetName(owner,true)))return {};
            const bool local=reference.rfind("asset:",0)==0,shared=reference.rfind("shared:",0)==0;
            if(!local&&!shared)return {};
            const std::string relative=reference.substr(local?6:7);
            if(relative.empty()||relative.size()>128)return {};
            size_t at=0;
            while(true)
            {
                const size_t slash=relative.find('/',at);
                const bool last=slash==std::string::npos;
                const auto part=relative.substr(at,last?std::string::npos:slash-at);
                if(!blueprintAssetName(part,!last))return {};
                if(last)break;
                at=slash+1;
            }
            const size_t dot=relative.find_last_of('.');
            if(dot==std::string::npos)return {};
            const auto ext=relative.substr(dot);
            if(ext!=".glb"&&ext!=".gltf"&&ext!=".obj"&&ext!=".stl"&&ext!=".ply"&&ext!=".fbx")return {};
            const auto path="own/"+root+(local?"/"+owner+"/asset/":"/_global/")+relative;
            return path.size()<192?path:std::string{};
        }
        struct BakeBox {BakeVector place,half;Quat inverse;size_t node;BakeVector colour;};
        struct BakeLight {BakeVector place,colour,forward;float radius,outer,inner;bool shadows;float sourceRadius=0;};
        bool bakeBlocked(BakeVector at,BakeVector direction,float reach,const std::vector<BakeBox>& boxes,size_t receiver)
        {
            for(const auto& box:boxes)
            {
                if(box.node==receiver)continue;
                const auto local=box.inverse.rotate(at-box.place),ray=box.inverse.rotate(direction);
                const float p[]={local.x,local.y,local.z},d[]={ray.x,ray.y,ray.z};
                const float lo[]={-box.half.x,-box.half.y,-box.half.z},hi[]={box.half.x,box.half.y,box.half.z};
                float enter=0.001f,exit=reach;
                for(unsigned axis=0;axis<3&&exit>=enter;++axis)
                {
                    if(std::abs(d[axis])<0.000001f)
                    {if(p[axis]<lo[axis]||p[axis]>hi[axis]){exit=-1;break;}}
                    else
                    {
                        float a=(lo[axis]-p[axis])/d[axis],b=(hi[axis]-p[axis])/d[axis];
                        if(a>b)std::swap(a,b);
                        enter=std::max(enter,a);exit=std::min(exit,b);
                    }
                }
                if(exit>=enter)return true;
            }
            return false;
        }
    }
    bool BlueprintDocument::bakeActorLightmap(const Graph& graph,size_t node,std::string& json,std::string& error,BlueprintBakeExport* offline)const
    {
        const auto& settings=graph.sceneLighting;
        if(graph.kind!="event"||graph.name!="onEnter"||settings.bakeResolution==0||node>=graph.nodes.size())return true;
        // Only constant, unconditional actor placements in a short linear
        // On Enter graph. Do not guess procedural scene or construction code.
        if(graph.nodes.size()>49)return true;
        std::vector<size_t> chain;size_t at=0;
        for(;at<graph.nodes.size()&&graph.nodes[at].kind!="entry";++at){}
        if(at==graph.nodes.size())return true;
        while(true)
        {
            const Link* next=nullptr;
            for(const auto& l:graph.links)if(l.from==at&&l.output=="then")
            {if(next)return true;next=&l;}
            if(!next)break;
            at=next->to;
            if(at>=graph.nodes.size()||graph.nodes[at].kind!="actor:spawn-asset"||
               std::find(chain.begin(),chain.end(),at)!=chain.end())return true;
            chain.push_back(at);
        }
        if(chain.size()+1!=graph.nodes.size()||std::find(chain.begin(),chain.end(),node)==chain.end())return true;
        std::vector<BakeBox> boxes;std::vector<BakeLight> lights;
        std::vector<BlueprintBakeCaster> casters;
        BakeVector receiver{},size{};Quat rotation;unsigned receiverFaces=0,faces=0,modelReceivers=0;bool modelReceiver=false;
        std::string receiverModelPath;
        for(size_t index:chain)
        {
            const auto& n=graph.nodes[index];
            for(const auto& link:graph.links)if(link.to==index&&link.input!="in")return true;
            std::string id,position="0,0,0",actor;
            for(const auto& value:n.values)
            {if(value.pin=="id")id=value.value;else if(value.pin=="place")position=value.value;}
            if(!actorBehaviour(id).empty())return true;
            if(!visualActorInstance(id,graph.owner,n.values,actor,error))return false;
            JsonTree tree;
            if(!tree.parse(actor.data(),actor.size())){error="Invalid actor for lightmap.";return false;}
            const auto entities=tree.root()["entities"];
            if(entities.count()!=1)return true;
            const auto item=entities[0u];
            if(item["onLand"].flag()||item["mass"].number()>0||item["behaviour"].exists())return true;
            std::vector<std::string> xyz;
            if(!blueprintInputComponents("Vec3",position,xyz))return true;
            const BakeVector base{std::strtof(xyz[0].c_str(),nullptr),std::strtof(xyz[1].c_str(),nullptr),std::strtof(xyz[2].c_str(),nullptr)};
            const BakeVector place=base+bakeVector(item["place"]),extent=bakeVector(item["size"],{1,1,1});
            const auto angles=item["angles"];
            const Quat turn=Quat::fromAngles(angles.isNumber()?Vec3(0,angles.number(),0):bakeVector(angles));
            const std::string shape=item["shape"].text();
            const bool opaque=item["color"][3u].number(1)>=1;
            const bool box=shape=="box",plane=shape=="plane";
            const bool solid=opaque&&!item["model"].exists()&&!item["sprite"].exists()&&extent.x>0&&extent.y>0&&extent.z>0;
            if((plane||box)&&solid&&item["glowing"].number()==0&&item["sway"].number()==0&&!item["impostor"].flag())
            {
                const unsigned count=box?6u:1u;
                receiverFaces+=count;
                if(index==node){receiver=place;size=extent;rotation=turn;faces=count;}
            }
            if(item["model"].isString()&&opaque&&!item["sprite"].exists()&&!item["animate"].exists()&&
                item["glowing"].number()==0&&item["sway"].number()==0&&!item["impostor"].flag()&&extent.x>0&&extent.y>0&&extent.z>0)
            {
                ++modelReceivers;
                if(index==node)
                {
                    modelReceiver=true;receiver=place;size=extent;rotation=turn;
                    if(offline&&offline->receiverProbes&&blueprintAssetRoot(assetRoot))
                        receiverModelPath=bakeModelPath(assetRoot,graph.owner,item["model"].text());
                }
                if(offline&&offline->prepare&&blueprintAssetRoot(assetRoot)&&item["shadow"].flag(true)&&casters.size()<4)
                {
                    const auto modelPath=bakeModelPath(assetRoot,graph.owner,item["model"].text());
                    if(!modelPath.empty())
                    {
                        BlueprintBakeCaster caster{modelPath,index,{}};
                        for(unsigned k=0;k<3;++k)caster.tint[k]=std::clamp(item["color"][k].number(1),0.f,1.f);
                        const auto world=compose(place,turn,extent);
                        for(unsigned k=0;k<16;++k)caster.world[k]=world.m[k];
                        casters.push_back(std::move(caster));
                    }
                }
            }
            if(box&&solid&&item["shadow"].flag(true))
                boxes.push_back({place,extent*0.5f,turn.conjugate(),index,
                    {std::clamp(item["color"][0u].number(1),0.f,1.f),std::clamp(item["color"][1u].number(1),0.f,1.f),std::clamp(item["color"][2u].number(1),0.f,1.f)}});
            if(item["light"].exists()&&item["range"].number(8)>0&&lights.size()<16)
            {
                const auto colour=item["light"];
                if(!colour.isArray()||colour.count()<3)continue;
                const float intensity=std::clamp(item["lightIntensity"].number(1),0.f,16.f);
                const float angle=std::clamp(item["spotAngle"].number(),0.f,179.f)*0.00872664626f;
                const float softness=std::clamp(item["spotSoftness"].number(0.3f),0.f,1.f);
                lights.push_back({place,{colour[0u].number()*intensity,colour[1u].number()*intensity,colour[2u].number()*intensity},turn.rotate({0,0,1}),
                    item["range"].number(8),angle>0?std::cos(angle):-2.f,angle>0?std::cos(angle*(1-softness)):-2.f,item["lightShadows"].flag(),std::clamp(item["bakeSourceRadius"].number(),0.f,100.f)});
            }
        }
        if((!faces&&!modelReceiver)||receiverFaces>32)return true;
        if(offline&&offline->prepare)offline->prepare(offline->user,graph.owner,casters);
        const auto hidden=[&](Vec3 point,Vec3 way,float distance,size_t skip)
        {
            return bakeBlocked(point,way,distance,boxes,skip)||
                (offline&&offline->blocked&&offline->blocked(offline->user,point,way,distance,skip));
        };
        const unsigned resolution=static_cast<unsigned>(settings.bakeResolution);
        const BakeVector sun=BakeVector{0.4f,0.8f,0.45f}*(1.f/std::sqrt(0.4f*0.4f+0.8f*0.8f+0.45f*0.45f));
        const float sunStrength=settings.mode=="inherit"?1.f:settings.sun,ambient=settings.mode=="inherit"?1.f:settings.ambient;
        const float shadow=settings.mode=="inherit"?0.75f:settings.shadows,reach=settings.mode=="inherit"?40.f:settings.shadowDistance;
        const auto patchHidden=[&](Vec3 point,Vec3 way,float distance,size_t skip,unsigned sourceTriangle)
        {
            return hidden(point,way,distance,skip)||
                (sourceTriangle!=~0u&&offline&&offline->emitterBlocked&&
                    offline->emitterBlocked(offline->user,skip,sourceTriangle,point,way,distance));
        };
        const auto directAt=[&](Vec3 point,Vec3 normal,size_t skip,unsigned sourceTriangle=~0u)
        {
            const float facing=std::max(0.f,normal.dot(sun));
            const float visible=facing>0&&sunStrength>0&&shadow>0?
                bakedShadow::visibility(sun,settings.bakeSunRadius,static_cast<unsigned>(settings.bakeQuality),reach,
                    [&](Vec3 way,float distance){return patchHidden(point,way,distance,skip,sourceTriangle);}):1.f;
            const float direct=facing*sunStrength*(1.f-shadow*(1.f-visible));
            Vec3 rgb=Vec3{0.9f,0.86f,0.78f}*direct;
            for(const auto& light:lights)
            {
                const auto delta=light.place-point;const float distance=delta.length();
                if(distance<0.001f||distance>=light.radius)continue;
                const auto way=delta/distance;const float falloff=1-distance/light.radius;
                float power=std::max(0.f,normal.dot(way))*falloff*falloff;
                if(power<=0)continue;
                if(light.outer>-1.5f)power*=std::clamp((-way.dot(light.forward)-light.outer)/std::max(0.0001f,light.inner-light.outer),0.f,1.f);
                if(light.shadows&&power>0)power*=bakedShadow::localVisibility(way,distance,light.sourceRadius,static_cast<unsigned>(settings.bakeQuality),
                    [&](Vec3 ray,float limit){return patchHidden(point,ray,limit,skip,sourceTriangle);});
                rgb=rgb+light.colour*power;
            }
            return rgb;
        };
        bakedIndirect::Patch patches[bakedIndirect::maxPatches];unsigned patchCount=0;
        Vec3 reflectance[bakedIndirect::maxPatches];
        size_t owners[bakedIndirect::maxPatches]={};
        unsigned patchSources[bakedIndirect::maxPatches]={};
        bakedIndirect::EmitterSamples selectedSamples[bakedIndirect::maxPatches]={};
        // All eligible box faces and the bounded imported shortlist compete
        // for one fixed runtime budget. Imported receivers may also use
        // tagged own-model patches where native self-visibility is available.
        if(settings.bakeBounce>0)
        {
            bakedIndirect::Patch candidates[bakedIndirect::maxSceneCandidates]={};
            Vec3 candidateReflectance[bakedIndirect::maxSceneCandidates]={};
            size_t candidateOwners[bakedIndirect::maxSceneCandidates]={};
            unsigned candidateSources[bakedIndirect::maxSceneCandidates];
            std::fill_n(candidateSources,bakedIndirect::maxSceneCandidates,~0u);
            float scores[bakedIndirect::maxSceneCandidates]={};
            unsigned selected[bakedIndirect::maxPatches]={};
            unsigned count=0;
            const float gain=settings.bakeBounce*.5f;
            for(const auto& box:boxes)
            {
                if(box.node==node)continue;
                if(count+6>bakedIndirect::maxBoxCandidates)break;
                const Quat turn=box.inverse.conjugate();const Vec3 extent=box.half*2.f;
                for(unsigned face=0;face<6;++face)
                {
                    const auto local=bakedGeometry::point(face,.5f,.5f);
                    const auto normal=turn.rotate(bakedGeometry::normal(face));
                    const auto point=box.place+turn.rotate({local.x*extent.x,local.y*extent.y,local.z*extent.z})+normal*.01f;
                    const auto light=directAt(point,normal,box.node);
                    const float area=face<2?extent.x*extent.y:face<4?extent.z*extent.y:extent.x*extent.z;
                    candidateReflectance[count]=box.colour*gain;candidateOwners[count]=box.node;
                    candidates[count]={point,normal,{std::clamp(light.x*box.colour.x,0.f,1.f)*gain,
                        std::clamp(light.y*box.colour.y,0.f,1.f)*gain,std::clamp(light.z*box.colour.z,0.f,1.f)*gain},area};
                    ++count;
                }
            }
            const unsigned boxCount=count;
            if(offline&&offline->emitters)
            {
                Vec3 emission[bakedIndirect::maxCandidates]={};
                const bool includeOwn=modelReceiver&&offline->emitterBlocked&&offline->receiverBlocked;
                const unsigned added=std::min(bakedIndirect::maxCandidates,
                    offline->emitters(offline->user,includeOwn?~size_t(0):node,candidates+count,emission,candidateOwners+count,candidateSources+count,bakedIndirect::maxCandidates));
                unsigned retained=0;
                for(unsigned i=0;i<added;++i)
                {
                    const unsigned inputIndex=count+i;
                    if(candidateOwners[inputIndex]==node&&(!includeOwn||candidateSources[inputIndex]==~0u))continue;
                    const unsigned candidateIndex=count+retained++;
                    if(inputIndex!=candidateIndex)
                    {
                        candidates[candidateIndex]=candidates[inputIndex];
                        candidateOwners[candidateIndex]=candidateOwners[inputIndex];
                        candidateSources[candidateIndex]=candidateSources[inputIndex];
                    }
                    auto& patch=candidates[candidateIndex];
                    const Vec3 albedo=patch.colour;
                    const size_t owner=candidateOwners[candidateIndex];
                    const unsigned sourceTriangle=candidateSources[candidateIndex];
                    bakedIndirect::EmitterSamples samples{};
                    if(offline->emitterSamples&&sourceTriangle!=~0u&&
                        !offline->emitterSamples(offline->user,owner,sourceTriangle,samples))samples.count=0;
                    candidateReflectance[candidateIndex]=albedo*gain;
                    patch.colour=bakedIndirect::seedRadiance(patch,albedo,emission[i],gain,sourceTriangle,samples,
                        [&](Vec3 point,Vec3 normal,unsigned triangle){return directAt(point,normal,owner,triangle);});
                }
                count+=retained;
            }
            // Preserve old pure-box ordering when all faces fit. Mixed or
            // oversubscribed scenes use a common energy ranking and owner cap.
            unsigned chosen=0;
            if(count==boxCount&&count<=bakedIndirect::maxPatches)
            {
                chosen=count;
                for(unsigned i=0;i<chosen;++i)selected[i]=i;
            }
            else
            {
                // Imported receivers use bounded native geometry probes.
                // Without a readable eligible asset retain the origin
                // approximation; primitives use five points per face.
                bakedIndirect::ReceiverProbe probes[30]={};
                unsigned probeCount=0;
                if(modelReceiver)
                {
                    if(offline&&offline->receiverProbes&&!receiverModelPath.empty())
                        probeCount=std::min(30u,offline->receiverProbes(offline->user,receiverModelPath,
                            compose(receiver,rotation,size),probes,30u));
                    if(!probeCount)probes[probeCount++]={receiver,{}};
                }
                else
                {
                    constexpr float uv[5][2]={{.5f,.5f},{.15f,.15f},{.85f,.15f},{.15f,.85f},{.85f,.85f}};
                    for(unsigned receiverFace=0;receiverFace<faces;++receiverFace)
                    {
                        const unsigned surface=faces==1?6u:receiverFace;
                        const auto normal=rotation.rotate(bakedGeometry::normal(surface));
                        for(const auto& sampleUv:uv)
                        {
                            const auto local=bakedGeometry::point(surface,sampleUv[0],sampleUv[1]);
                            probes[probeCount++]={receiver+rotation.rotate({local.x*size.x,local.y*size.y,local.z*size.z})+normal*.005f,normal};
                        }
                    }
                }
                for(unsigned candidate=0;candidate<count;++candidate)
                    scores[candidate]=bakedIndirect::receiverPriority(candidates[candidate],candidateReflectance[candidate],
                        probes,probeCount,[&](const bakedIndirect::ReceiverProbe& probe,Vec3 way,float distance)
                        {
                            if(candidateOwners[candidate]==node&&candidateSources[candidate]==probe.source)return false;
                            const float limit=distance-.005f;
                            return !hidden(probe.place,way,limit,node)&&
                                !(modelReceiver&&probe.source!=~0u&&offline&&offline->receiverBlocked&&
                                    offline->receiverBlocked(offline->user,probe,way,limit));
                        });
                chosen=bakedIndirect::selectCandidates(scores,candidateOwners,count,bakedIndirect::maxPatches,selected);
            }
            for(unsigned i=0;i<chosen;++i)
            {
                const unsigned from=selected[i];
                patches[patchCount]=candidates[from];
                reflectance[patchCount]=candidateReflectance[from];
                patchSources[patchCount]=candidateSources[from];
                owners[patchCount]=candidateOwners[from];
                if(offline&&offline->emitterSamples&&patchSources[patchCount]!=~0u&&
                    !offline->emitterSamples(offline->user,owners[patchCount],patchSources[patchCount],selectedSamples[patchCount]))
                    selectedSamples[patchCount].count=0;
                ++patchCount;
            }
            bakedIndirect::accumulateSampledBounces(patches,reflectance,patchCount,static_cast<unsigned>(settings.bakeBounceCount),
                patchSources,selectedSamples,[&](unsigned i,unsigned j,const bakedIndirect::EmitterSample& receiving,
                    const bakedIndirect::EmitterSample& emitting,Vec3 way,float distance)
                {
                    return bakedIndirect::exchangeAllowed(owners[i],owners[j],receiving.source,emitting.source,
                        offline&&offline->emitterBlocked)&&
                        !patchHidden(receiving.place,way,distance-.005f,owners[i],receiving.source);
                });
        }
        bakedIndirect::ExpandedPatches expanded;
        unsigned selfTags[bakedIndirect::maxPatches]={};
        for(unsigned i=0;i<patchCount;++i)
            if(modelReceiver&&owners[i]==node&&patchSources[i]!=~0u)selfTags[i]=patchSources[i]+1u;
        expanded.build(patches,patchCount,selectedSamples,selfTags);
        if(modelReceiver)
        {
            // The native model loader owns actual vertex/LOD geometry. Export
            // a small fixed scene recipe, evaluated once when that asset arrives.
            if(modelReceivers>4||boxes.size()>8||lights.size()>8)return true;
            JsonValue root;if(!root.parse(json.data(),json.size(),error))return false;
            auto* recipe=root.find("entities")->at(0)->put("bakedModel");
            if(!recipe)return false;
            recipe->setArray();
            const auto append=[&](double value){auto* field=recipe->add();if(!field)return false;field->setNumber(value);return true;};
            const auto vec=[&](Vec3 value){return append(value.x)&&append(value.y)&&append(value.z);};
            bool ownPatches=false;
            for(unsigned i=0;i<patchCount;++i)if(owners[i]==node&&patchSources[i]!=~0u)ownPatches=true;
            const bool localRadius=ownPatches||std::any_of(lights.begin(),lights.end(),[](const BakeLight& light){return light.sourceRadius>0;});
            if(!append(ownPatches?9:(patchCount?2:1)+(localRadius?6:settings.bakeSunRadius>0?4:settings.bakeQuality!=1?2:0))||!append(sunStrength)||!append(ambient)||!append(shadow)||!append(reach)||
                !append(static_cast<double>(boxes.size()))||!append(static_cast<double>(lights.size())))return false;
            for(const auto& box:boxes)if(!vec(box.place)||!vec(box.half)||!append(box.inverse.x)||!append(box.inverse.y)||
                !append(box.inverse.z)||!append(box.inverse.w))return false;
            for(const auto& light:lights)if(!vec(light.place)||!vec(light.colour)||!vec(light.forward)||!append(light.radius)||
                !append(light.outer)||!append(light.inner)||!append(light.shadows?1:0)||(localRadius&&!append(light.sourceRadius)))return false;
            if(patchCount)
            {
                if(!append(patchCount))return false;
                for(unsigned i=0;i<patchCount;++i)
                {
                    const auto& patch=patches[i];
                    if(!vec(patch.place)||!vec(patch.normal)||!vec(patch.colour)||!append(patch.area))return false;
                    if(ownPatches&&!append(owners[i]==node&&patchSources[i]!=~0u?patchSources[i]+1u:0u))return false;
                }
            }
            if((localRadius||settings.bakeQuality!=1||settings.bakeSunRadius>0)&&!append(settings.bakeQuality))return false;
            if((localRadius||settings.bakeSunRadius>0)&&!append(settings.bakeSunRadius))return false;
            json=root.write(true);
            // Staged local/shared models use the application's native importer.
            // Missing or unsupported assets keep the existing runtime recipe.
            if(offline&&offline->bake&&blueprintAssetRoot(assetRoot))
            {
                JsonTree tree;
                if(tree.parse(json.data(),json.size()))
                {
                    const auto item=tree.root()["entities"][0u];
                    const auto path=bakeModelPath(assetRoot,graph.owner,item["model"].text());
                    if(!path.empty())
                    {
                        std::string bytes;
                        if(offline->bake(offline->user,path,json,compose(receiver,rotation,size),node,bytes,&expanded))
                        {
                            const auto filename="bp-lightmap-"+std::to_string(node)+".bin";
                            if(text(*root.find("entities")->at(0),"bakedModelCache",filename))
                            {
                                offline->files.push_back({graph.owner,filename,std::move(bytes)});
                                json=root.write(true);
                            }
                        }
                    }
                }
            }
            error.clear();return true;
        }
        static constexpr char hex[]="0123456789abcdef";
        const unsigned sampleGrid=static_cast<unsigned>(settings.bakeQuality)+1;
        const float sampleWeight=1.f/static_cast<float>(sampleGrid*sampleGrid);
        std::string pixels;pixels.reserve(static_cast<size_t>(resolution)*resolution*6*faces);
        for(unsigned face=0;face<faces;++face)
        {
        const unsigned surface=faces==1?6u:face;
        const auto normal=rotation.rotate(bakedGeometry::normal(surface));
        const float sky=std::clamp(normal.y*0.5f+0.5f,0.f,1.f);
        const BakeVector fill=(BakeVector{0.38f,0.44f,0.55f}*sky+BakeVector{0.12f,0.14f,0.18f}*(1.f-sky))*ambient;
        for(unsigned y=0;y<resolution;++y)for(unsigned x=0;x<resolution;++x)
        {
            BakeVector sum{};
            for(unsigned sy=0;sy<sampleGrid;++sy)for(unsigned sx=0;sx<sampleGrid;++sx)
            {
                const float u=(static_cast<float>(x)+(static_cast<float>(sx)+0.5f)/static_cast<float>(sampleGrid))/static_cast<float>(resolution);
                const float v=(static_cast<float>(y)+(static_cast<float>(sy)+0.5f)/static_cast<float>(sampleGrid))/static_cast<float>(resolution);
                const auto local=bakedGeometry::point(surface,u,v);
                const BakeVector p=receiver+rotation.rotate({local.x*size.x,local.y*size.y,local.z*size.z})+normal*0.005f;
                const auto rgb=fill+directAt(p,normal,node);
                sum=sum+rgb;
            }
            if(patchCount)
            {
                const auto local=bakedGeometry::point(surface,(static_cast<float>(x)+.5f)/static_cast<float>(resolution),(static_cast<float>(y)+.5f)/static_cast<float>(resolution));
                const Vec3 point=receiver+rotation.rotate({local.x*size.x,local.y*size.y,local.z*size.z})+normal*.005f;
                sum=sum+bakedIndirect::sample(point,normal,expanded.patches,expanded.count,[&](unsigned,Vec3 way,float distance){return !hidden(point,way,distance-.005f,node);})*static_cast<float>(sampleGrid*sampleGrid);
            }
            for(float channel:{sum.x,sum.y,sum.z})
            {
                const unsigned byte=static_cast<unsigned>(std::clamp(channel*sampleWeight,0.f,1.f)*255.f+0.5f);
                pixels+=hex[byte>>4];pixels+=hex[byte&15];
            }
        }
        }
        JsonValue root;if(!root.parse(json.data(),json.size(),error))return false;
        if(!text(*root.find("entities")->at(0),"bakedLightmap",pixels)){error="Cannot store baked lightmap.";return false;}
        json=root.write(true);error.clear();return true;
    }
    bool BlueprintDocument::setVisualActorProperty(const std::string& id,size_t component,const std::string& property,const std::string& value,std::string& error,const std::string& startupClip)
    {
        if(!startupClip.empty()&&(property!="model"||value.empty()||startupClip.size()>64||
            std::any_of(startupClip.begin(),startupClip.end(),[](unsigned char ch){return ch<32||ch==127;})))
        {error="Invalid startup clip or model assignment.";return false;}
        std::string source;std::vector<std::string> keys;if(!resolveVisualActor(id,source,keys,error))return false;
        auto assets=m_visualAssets;
        for(auto& a:assets)if(a.id==id)
        {
            JsonValue root;if(!root.parse(source.data(),source.size(),error))return false;
            auto* entities=root.find("entities");
            if(component>=entities->count()){error="Select a component.";return false;}
            auto* item=entities->at(static_cast<unsigned>(component));
            if(property=="place"||property=="angles"||property=="size")
            {
                if(!actorTransform(*item,property,value,error))return false;
            }
            else if(property=="name")
            {
                if(!actorName(*item,value,error))return false;
            }
            else if(property=="color")
            {
                if(value.empty())item->remove("color");
                else
                {
                    auto* field=item->put("color");if(!field)return false;field->setArray();
                    size_t start=0;unsigned channels=0;
                    while(start<=value.size())
                    {
                        const auto comma=value.find(',',start);const auto channel=value.substr(start,comma==std::string::npos?comma:comma-start);
                        if(!literal("literal:float",channel)||channels>=4){error="Use R,G,B,A values from 0 to 1.";return false;}
                        const double n=std::strtod(channel.c_str(),nullptr);if(n<0||n>1){error="Color channels must be 0 to 1.";return false;}
                        auto* componentValue=field->add();if(!componentValue)return false;componentValue->setNumber(n);++channels;
                        if(comma==std::string::npos)break;
                        start=comma+1;
                    }
                    if(channels!=4){error="Use four R,G,B,A channels.";return false;}
                }
            }
            else if(property=="light")
            {
                if(value.empty())item->remove("light");
                else
                {
                    auto* field=item->put("light");if(!field)return false;field->setArray();
                    size_t start=0;unsigned channels=0;
                    while(start<=value.size())
                    {
                        const auto comma=value.find(',',start);const auto channel=value.substr(start,comma==std::string::npos?comma:comma-start);
                        if(!literal("literal:float",channel)||channels>=4){error="Use R,G,B,A values from 0 to 1.";return false;}
                        const double n=std::strtod(channel.c_str(),nullptr);if(n<0||n>1){error="Light channels must be 0 to 1.";return false;}
                        auto* v=field->add();if(!v)return false;v->setNumber(n);++channels;
                        if(comma==std::string::npos)break;
                        start=comma+1;
                    }
                    if(channels!=4){error="Use four R,G,B,A channels.";return false;}
                }
            }
            else if(property=="probeBox")
            {
                if(value.empty())item->remove("probeBox");
                else
                {
                    std::vector<std::string> xyz;
                    if(!blueprintInputComponents("Vec3",value,xyz)){error="Enter three half extents, or 0,0,0 to disable.";return false;}
                    bool allZero=true,allPositive=true;
                    for(const auto& axis:xyz){const double n=std::strtod(axis.c_str(),nullptr);allZero=allZero&&n==0;allPositive=allPositive&&n>0&&n<=1000;}
                    if(!allZero&&!allPositive){error="Use three positive half extents up to 1000, or all zero.";return false;}
                    if(!actorTransform(*item,property,value,error))return false;
                }
            }
            else if(property=="range"||property=="lightIntensity"||property=="spotAngle"||property=="spotSoftness"||property=="bakeSourceRadius"||property=="probeRadius"||property=="probeAmbient"||property=="probeRefresh")
            {
                if(value.empty())item->remove(property.c_str());
                else
                {
                    if(!literal("literal:float",value)){error="Enter a finite light value.";return false;}
                    const double n=std::strtod(value.c_str(),nullptr);
                    const double max=(property=="range"||property=="probeRadius")?1000:property=="lightIntensity"?16:property=="spotAngle"?179:property=="bakeSourceRadius"?100:property=="probeRefresh"?60:1;
                    if(n<0||n>max||(property=="probeRefresh"&&n>0&&n<1)){error="Light value outside supported range.";return false;}
                    if(!number(*item,property.c_str(),n))return false;
                }
            }
            else if(property=="lightShadows")
            {
                if(value.empty())item->remove("lightShadows");
                else{if(value!="true"&&value!="false"){error="Use true or false.";return false;}auto* field=item->put("lightShadows");if(!field)return false;field->setFlag(value=="true");}
            }
            else if(property=="shine"||property=="glowing")
            {
                if(value.empty())item->remove(property.c_str());else{if(!literal("literal:float",value)){error="Enter a finite material value.";return false;}const double n=std::strtod(value.c_str(),nullptr);if(n<0||n>100){error="Material value must be 0 to 100.";return false;}if(!number(*item,property.c_str(),n))return false;}
            }
            else if(property=="twoSided"||property=="shadow")
            {
                if(value.empty())item->remove(property.c_str());else{if(value!="true"&&value!="false"){error="Use true or false.";return false;}auto* field=item->put(property.c_str());if(!field)return false;field->setFlag(value=="true");}
            }
            else if(property=="camera")
            {
                if(value.empty())item->remove("camera");
                else
                {
                    if(!literal("literal:float",value)){error="Enter a finite vertical camera FOV.";return false;}
                    const double n=std::strtod(value.c_str(),nullptr);
                    if(n<5||n>150){error="Camera FOV must be between 5 and 150 degrees.";return false;}
                    if(!number(*item,"camera",n))return false;
                }
            }
            else if(property=="mass"||property=="friction"||property=="bounce"||property=="gravity"||property=="drag")
            {
                if(value.empty())item->remove(property.c_str());
                else
                {
                    if(!literal("literal:float",value)){error="Enter a finite number or leave blank to inherit the engine default.";return false;}
                    const double n=std::strtod(value.c_str(),nullptr);
                    if(n<0||n>(property=="bounce"?1:1000000)){error="Physics property outside supported range.";return false;}
                    if(!number(*item,property.c_str(),n))return false;
                }
            }
            else if(property=="animationBlueprint")
            {
                if(value.empty())item->remove("animationBlueprint");
                else
                {
                    const auto* pose=visualAsset(value);
                    if(!item->find("model")||!pose||(pose->kind!="animation"&&pose->kind!="state-machine"))
                    {error="Select a model component and a valid Animation Blueprint.";return false;}
                    if(!text(*item,"animationBlueprint",value))return false;
                }
            }
            else if(property=="animate")
            {
                if(value.empty())item->remove("animate");
                else
                {
                    if(!item->find("model")){error="Assign a model before selecting a startup animation.";return false;}
                    if(value.size()>64||std::any_of(value.begin(),value.end(),[](unsigned char ch){return ch<32||ch==127;}))
                    {error="Invalid animation name.";return false;}
                    if(!text(*item,"animate",value))return false;
                }
            }
            else if(property=="colliderAt"){if(!actorTransform(*item,"colliderAt",value,error))return false;}
            else if(property=="wall"){if(value!="true"&&value!="false"){error="Use true for solid or false for overlap only.";return false;}auto* field=item->put("wall");if(!field)return false;field->setFlag(value=="true");}
            else if(property=="group"||property=="hits")
            {
                if(value.empty())item->remove(property.c_str());else{if(!literal("literal:uint",value)||std::strtoul(value.c_str(),nullptr,10)>15){error="Enter a collision group 0 through 15.";return false;}if(!number(*item,property.c_str(),std::strtoul(value.c_str(),nullptr,10)))return false;}
            }
            else if(property=="simpleCollision")
            {
                const auto split=value.find(';');std::vector<std::string> dims,center;
                if(split==std::string::npos||!blueprintInputComponents("Vec3",value.substr(0,split),dims)||!blueprintInputComponents("Vec3",value.substr(split+1),center)){error="Invalid local bounds.";return false;}
                for(const auto& dim:dims){const double n=std::strtod(dim.c_str(),nullptr);if(n<=0||n>1000000){error="Invalid collider extent.";return false;}}
                for(const char* key:{"cube","sphere","capsule","exact","convex"})item->remove(key);
                auto* cube=item->put("cube");if(!cube)return false;cube->setArray();
                for(const auto& dim:dims){auto* v=cube->add();if(!v)return false;v->setNumber(std::strtod(dim.c_str(),nullptr));}
                auto* at=item->put("colliderAt");if(!at)return false;at->setArray();
                for(const auto& dim:center){auto* v=at->add();if(!v)return false;v->setNumber(std::strtod(dim.c_str(),nullptr));}
                auto* wall=item->put("wall");if(!wall)return false;wall->setFlag(true);
            }
            else if(property=="collision"||property=="convexCollision")
            {
                if(!actorCollision(item,value,property=="convexCollision",error))return false;
            }
            else if(property=="behaviour")
            {
                const auto local="Actor_"+id.substr(6);
                if(component==0&&actorBehaviour(id)=="behaviour:"+local&&value!=local)
                {error="The actor's class graphs own its root Behaviour. Edit those graphs instead.";return false;}
                if(value.empty())item->remove("behaviour");
                else
                {
                    const auto names=behaviours();
                    if(std::find(names.begin(),names.end(),value)==names.end()||!moduleForOwner("behaviour:"+value).empty())
                    {error="Select a shared Blueprint Behaviour by name; screen-local Behaviours cannot be reused.";return false;}
                    if(!text(*item,"behaviour","BP_Behaviour_"+value))return false;
                }
            }
            else if(property=="model"||property=="skin")
            {
                if(value.empty()){item->remove(property.c_str());if(property=="model"){item->remove("animate");item->remove("animationBlueprint");}}
                else
                {
                    size_t at=value.rfind("asset:",0)==0?6:(value.rfind("global:",0)==0||value.rfind("shared:",0)==0||value.rfind("engine:",0)==0)?7:0;
                    if(!at||at>=value.size()||value.size()>128){error="Use asset:, shared: or engine: followed by a portable model path.";return false;}
                    while(at<value.size())
                    {
                        const auto slash=value.find('/',at);
                        const auto part=value.substr(at,slash==std::string::npos?slash:slash-at);
                        if(!blueprintAssetName(part,slash!=std::string::npos)){error="Invalid model asset path.";return false;}
                        if(slash==std::string::npos)break;
                        at=slash+1;if(at==value.size()){error="Invalid model asset path.";return false;}
                    }
                    if(!text(*item,property.c_str(),value))return false;
                    if(property=="model")
                    {
                        item->remove("shape");
                        if(!startupClip.empty()&&!text(*item,"animate",startupClip))return false;
                    }
                }
            }
            else {error="Unsupported actor property.";return false;}
            if(!a.dependencies.empty())
            {
                const auto before=a.source;
                if(!storeActorOverrides(a,*item,property,keys[component],component==0,error))return false;
                if(before==a.source){error.clear();return true;}
            }
            else
            {
                const auto changed=root.write(true);
                if(changed==a.source){error.clear();return true;}
                a.source=changed;
            }
            return replaceVisualAssets(assets,error);
        }
        error="Actor not found.";return false;
    }
    bool BlueprintDocument::editVisualActorPlacement(const std::string& owner,const std::string& nodeId,const std::string& property,const std::string& value,std::string& error)
    {
        if(nodeId.empty()||(property!="place"&&property!="instanceName"&&property!="rotationOverride"&&property!="sizeOverride"&&property!="collisionOverride"))
        {error="Select an instance and a supported property.";return false;}
        for(size_t g=0;g<graphs.size();++g)
        {
            const auto& graph=graphs[g];if(graph.owner!=owner||graph.name!="onEnter")continue;
            for(size_t n=0;n<graph.nodes.size();++n)
            {
                const auto& node=graph.nodes[n];if(node.id!=nodeId||node.kind!="actor:spawn-asset")continue;
                for(const auto& link:graph.links)if(link.to==n&&(link.input=="id"||link.input=="place"||link.input==property))
                {error="This property is wired in the graph. Edit its source node instead.";return false;}
                if(property=="place")
                {
                    JsonValue checked;if(!actorTransform(checked,"place",value,error))return false;
                }
                return setInputValue(g,n,property,value,error);
            }
        }
        error="The selected linked instance no longer exists.";return false;
    }
    bool BlueprintDocument::editSceneActorProperties(const std::string& owner,const std::vector<std::pair<std::string,std::string>>& edits,const std::string& property,std::string& error)
    {
        if(edits.empty()){error="Select actors to edit.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::unordered_set<std::string> seen;
        for(const auto& edit:edits)
        {
            if(!seen.insert(edit.first).second){error="Duplicate actor in selection.";return false;}
            if(!staged.editVisualActorPlacement(owner,edit.first,property,edit.second,error))return false;
        }
        if(staged.revision()==0){error.clear();return true;}
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);error.clear();return true;
    }
    bool BlueprintDocument::editSceneActorTransforms(const std::string& owner,const std::vector<SceneActorEdit>& edits,std::string& error)
    {
        if(edits.empty()){error="Select actors to transform.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::unordered_set<std::string> seen;
        for(const auto& edit:edits)
        {
            if(!seen.insert(edit.id+"/"+edit.property).second){error="Duplicate transform property.";return false;}
            if(!staged.editVisualActorPlacement(owner,edit.id,edit.property,edit.value,error))return false;
        }
        if(staged.revision()==0){error.clear();return true;}
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);error.clear();return true;
    }
    bool BlueprintDocument::createPlacedPrimitive(const std::string& owner,const std::string& shape,const std::string& place,std::string& id,std::string& error)
    {
        if(shape!="box"&&shape!="sphere"&&shape!="capsule"&&shape!="plane"&&shape!="light"&&shape!="spotlight"&&shape!="reflectionProbe"&&shape!="camera"&&shape!="trigger"){error="Unsupported placement actor.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::string next;const auto label=shape=="box"?"Cube":shape=="sphere"?"Sphere":shape=="capsule"?"Capsule":shape=="plane"?"Plane":shape=="light"?"Point Light":shape=="spotlight"?"Spot Light":shape=="reflectionProbe"?"Reflection Probe":shape=="camera"?"Camera":"Box Trigger";
        if(!staged.createVisualAsset("actor",next,error)||!staged.renameVisualAsset(next,label,error))return false;
        if(shape=="light"||shape=="spotlight"||shape=="reflectionProbe"||shape=="camera"||shape=="trigger")
        {
            auto assets=staged.m_visualAssets;
            for(auto& asset:assets)if(asset.id==next)
                asset.source=shape=="light"?R"({"entities":[{"name":"PointLight","light":[1,0.92,0.8,1],"range":8}]})":shape=="spotlight"?R"({"entities":[{"name":"SpotLight","light":[1,0.92,0.8,1],"range":12,"spotAngle":45,"spotSoftness":0.3,"lightShadows":true}]})":shape=="reflectionProbe"?R"({"entities":[{"name":"ReflectionProbe","probeRadius":25,"probeAmbient":0.15,"probeRefresh":0,"probeBox":[0,0,0]}]})":shape=="camera"?R"({"entities":[{"name":"Camera","camera":60}]})":R"({"entities":[{"name":"Trigger","cube":[2,2,2],"group":2,"hits":1,"wall":false}]})";
            if(!staged.replaceVisualAssets(assets,error))return false;
        }
        else if(!staged.setVisualActorShape(next,shape,error)||!staged.setVisualActorProperty(next,0,"name",label,error))return false;
        if(shape=="box"&&!staged.setVisualActorProperty(next,0,"simpleCollision","1,1,1;0,0,0",error))return false;
        if(!staged.placeVisualActor(owner,next,place,error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_visualSerial=staged.m_visualSerial;m_nextId=staged.m_nextId;id=next;error.clear();return true;
    }
    bool BlueprintDocument::placeVisualActor(const std::string& owner,const std::string& id,const std::string& place,std::string& error)
    {
        std::string json;std::vector<std::string> components;
        if(!visualActorForOwner(id,owner,json,error))return false;
        if(!blueprintInputComponents("Vec3",place,components)){error="Enter a valid XYZ position.";return false;}
        size_t enter=static_cast<size_t>(-1),draw=enter;
        for(size_t i=0;i<graphs.size();++i)if(graphs[i].owner==owner)
        {
            if(graphs[i].name=="onEnter")enter=i;
            if(graphs[i].name=="draw")draw=i;
        }
        if(enter>=graphs.size()||draw>=graphs.size()){error="Select a screen.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        // Only append to an existing simple On Enter chain, preserving prior logic.
        const auto& g=staged.graphs[enter];size_t last=0;
        while(last<g.nodes.size()&&g.nodes[last].kind!="entry")++last;
        if(last==g.nodes.size()){error="Missing On Enter entry.";return false;}
        std::unordered_set<size_t> seen;
        for(;;)
        {
            BlueprintNodeSpec spec;
            if(!seen.insert(last).second||!staged.nodeSpec(g,g.nodes[last],spec)||
                std::count_if(spec.outputs.begin(),spec.outputs.end(),[](const BlueprintPin& p){return p.type=="exec";})!=1||
                std::none_of(spec.outputs.begin(),spec.outputs.end(),[](const BlueprintPin& p){return p.name=="then"&&p.type=="exec";}))
            {error="On Enter branches or terminates; place a Spawn linked actor node manually.";return false;}
            const auto link=std::find_if(g.links.begin(),g.links.end(),[&](const Link& l){return l.from==last&&l.output=="then";});
            if(link==g.links.end())break;
            if(link->to>=g.nodes.size()){error="Invalid On Enter connection.";return false;}
            last=link->to;
        }
        for(size_t i=0;i<g.nodes.size();++i)if(!seen.count(i))
        {
            BlueprintNodeSpec spec;if(!staged.nodeSpec(g,g.nodes[i],spec))return false;
            if(std::any_of(spec.inputs.begin(),spec.inputs.end(),[](const BlueprintPin& p){return p.type=="exec";}))
            {error="Connect existing On Enter actions before placing an actor.";return false;}
        }
        const auto tail=g.nodes[last];
        if(!staged.addConnectedNode(enter,last,"then","actor:spawn-asset",tail.x+240,tail.y,error))return false;
        const auto placed=staged.graphs[enter].nodes.size()-1;
        if(!staged.setInputValue(enter,placed,"id",id,error)||!staged.setInputValue(enter,placed,"place",place,error))return false;
        // Auto-create a renderer only for a truly empty Draw graph. Other
        // projects may already draw 3D, or need to control layering themselves.
        if(staged.graphs[draw].nodes.size()==1&&staged.graphs[draw].nodes[0].kind=="entry")
        {
            const auto entry=staged.graphs[draw].nodes[0];
            if(!staged.addConnectedNode(draw,0,"then","render:space",entry.x+240,entry.y,error))return false;
        }
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::editSceneActorSet(const std::string& owner,const std::vector<std::string>& ids,bool duplicate,std::vector<std::string>& created,std::string& error)
    {
        created.clear();
        if(ids.empty()){error="Select actors in the World Outliner.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::vector<std::string> copies;
        for(const auto& id:ids)
        {
            const auto found=std::find_if(staged.graphs.begin(),staged.graphs.end(),[&](const Graph& g){return g.owner==owner&&g.name=="onEnter";});
            if(found==staged.graphs.end()){error="Missing On Enter graph.";return false;}
            const size_t gi=static_cast<size_t>(found-staged.graphs.begin());
            auto& graph=staged.graphs[gi];
            const auto node=std::find_if(graph.nodes.begin(),graph.nodes.end(),[&](const Node& n){return n.id==id&&n.kind=="actor:spawn-asset";});
            if(node==graph.nodes.end()){error="Selected actor no longer exists.";return false;}
            const size_t ni=static_cast<size_t>(node-graph.nodes.begin());
            size_t before=static_cast<size_t>(-1),after=before;
            for(const auto& link:graph.links)
            {
                if(link.to==ni)
                {
                    if(link.input!="in"||before!=static_cast<size_t>(-1)){error="Actor has wired inputs. Edit its spawn graph directly.";return false;}
                    before=link.from;
                }
                if(link.from==ni)
                {
                    if(link.output!="then"||after!=static_cast<size_t>(-1)){error="Actor output is in use. Edit its spawn graph directly.";return false;}
                    after=link.to;
                }
            }
            if(before==static_cast<size_t>(-1)){error="Actor is not in an execution chain.";return false;}
            if(duplicate)
            {
                const auto values=node->values;std::string asset,place="0,0,0";
                for(const auto& value:values){if(value.pin=="id")asset=value.value;else if(value.pin=="place")place=value.value;}
                std::vector<std::string> xyz;if(!blueprintInputComponents("Vec3",place,xyz)){error="Invalid actor position.";return false;}
                const auto offset=std::to_string(std::strtof(xyz[0].c_str(),nullptr)+1.f)+","+xyz[1]+","+xyz[2];
                if(!staged.placeVisualActor(owner,asset,offset,error))return false;
                auto& g=staged.graphs[gi];const size_t last=g.nodes.size()-1;
                for(const auto& value:values)if(value.pin!="id"&&value.pin!="place"&&value.pin!="instanceName")
                    if(!staged.setInputValue(gi,last,value.pin,value.value,error))return false;
                copies.push_back(g.nodes[last].id);
            }
            else
            {
                // Preserve the exact surrounding execution pins, including
                // a branch output or custom successor input.
                std::string output,input;
                for(const auto& link:graph.links){if(link.to==ni)output=link.output;if(link.from==ni)input=link.input;}
                if(!staged.deleteNode(gi,ni,error))return false;
                if(after!=static_cast<size_t>(-1)&&!staged.connect(gi,before-(before>ni?1u:0u),output,after-(after>ni?1u:0u),input,error))return false;
            }
        }
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;created=std::move(copies);error.clear();return true;
    }
    void BlueprintDocument::create()
    {
        *this=BlueprintDocument{};
        name="Untitled";
        for(const char* event:{"onEnter","update","draw","onSuspend","onResume","onExit"})
        {
            Graph g;g.owner="Screen";g.name=event;g.kind="event";
            g.nodes.push_back({"entry","entry","",24,60});graphs.push_back(std::move(g));
        }
    }
    bool BlueprintDocument::load(const char* data,size_t size,std::string& error)
    {
        if(!data||!size||size>16*1024*1024||std::memchr(data,0,size)){error="Invalid or oversized native Blueprint file.";return false;}
        JsonTree tree;
        if(!tree.parse(data,size)){error="JSON line "+std::to_string(tree.errorLine())+": "+tree.error();return false;}
        auto root=tree.root();auto gs=root["graphs"];
        if(!root.isObject()||root["version"].exact()!=2||std::strcmp(root["kind"].text(),"NativeBlueprint")||
            !validText(root["name"])||!gs.isArray()||!gs.count()||gs.count()>kMaxGraphs)
        {error="Expected native Blueprint version 2. Browser prototypes are not supported.";return false;}
        BlueprintDocument candidate;candidate.name=root["name"].text();
        candidate.assetRoot=root["assetRoot"].text();
        const auto watches=root["debugWatches"];
        if(watches.exists())
        {
            if(!watches.isArray()||watches.count()>12){error="Invalid debug watch list.";return false;}
            for(auto item=watches.first();item.exists();item=item.next())
            {
                const std::string value=item.text();
                if(!item.isString()||value.empty()||value[0]=='!'||!validBreakpointCondition(value)||
                    std::find(candidate.m_debugWatches.begin(),candidate.m_debugWatches.end(),value)!=candidate.m_debugWatches.end())
                {error="Invalid or duplicate debug watch name.";return false;}
                candidate.m_debugWatches.push_back(value);
            }
        }
        const auto target=root["target"];
        if(target.exists())
        {
            if(!target.isObject()){error="Invalid project target.";return false;}
            const auto platform=target["platform"],ram=target["ram"],resolution=target["resolution"];
            const auto validInteger=[](JsonTree::Value v){return v.isNumber()&&v.exact()>=0&&v.exact()<=256&&std::floor(v.exact())==v.exact();};
            if(!validInteger(platform)||!validInteger(ram)||!validInteger(resolution))
            {error="Invalid target profile values.";return false;}
            candidate.m_target={static_cast<unsigned>(platform.exact()),static_cast<unsigned>(ram.exact()),static_cast<unsigned>(resolution.exact())};
            if(!candidate.m_target.valid()){error="Unsupported target profile.";return false;}
        }
        if(!candidate.assetRoot.empty()&&!blueprintAssetRoot(candidate.assetRoot)){error="Invalid project asset directory.";return false;}
        const auto serialValue=root["visualSerial"];
        if(serialValue.exists())
        {
            const auto n=serialValue.exact();
            if(!serialValue.isNumber()||n<0||n>999999999||std::floor(n)!=n)
            {error="Invalid visual asset allocator.";return false;}
            candidate.m_visualSerial=static_cast<unsigned>(n);
        }
        const auto visual=root["visualAssets"];
        if(visual.exists())
        {
            if(!visual.isArray()||visual.count()>128){error="Invalid reusable visual asset list.";return false;}
            for(auto a=visual.first();a.exists();a=a.next())
            {
                const auto deps=a["dependencies"];
                if(!a.isObject()||!a["id"].isString()||!a["kind"].isString()||!a["title"].isString()||
                    !a["source"].isString()||!deps.isArray()||deps.count()>32)
                {error="Invalid reusable visual asset entry.";return false;}
                VisualAsset entry{a["id"].text(),a["kind"].text(),a["title"].text(),a["source"].text(),{}};
                for(auto d=deps.first();d.exists();d=d.next())
                {
                    if(!d.isString()){error="Invalid visual asset dependency.";return false;}
                    entry.dependencies.emplace_back(d.text());
                }
                const auto independent=a["independentScript"];
                if(independent.exists()&&independent.type()!=JsonTree::Type::Bool){error="Invalid independent widget script flag.";return false;}
                entry.independentScript=independent.flag();
                const auto fields=a["widgetFields"];
                if(fields.exists())
                {
                    if(!fields.isArray()||fields.count()>32){error="Invalid widget variable list.";return false;}
                    for(auto item=fields.first();item.exists();item=item.next())
                    {
                        if(!item["name"].isString()||!item["type"].isString()||(item["value"].exists()&&!item["value"].isString()))
                        {error="Invalid widget variable declaration.";return false;}
                        entry.widgetFields.push_back({item["name"].text(),item["type"].text(),item["value"].text(),item["value"].exists()});
                    }
                }
                candidate.m_visualAssets.push_back(std::move(entry));
            }
            if(!validVisualAssets(candidate.m_visualAssets,error))return false;
            unsigned serial=candidate.m_visualSerial;
        for(const auto& a:candidate.m_visualAssets)
        {
            const auto prefix=a.kind+"-";
            if(a.id.rfind(prefix,0)!=0)continue;
            const auto suffix=a.id.substr(prefix.size());
            if(!suffix.empty()&&suffix.size()<=9&&suffix.find_first_not_of("0123456789")==std::string::npos)
                serial=std::max(serial,static_cast<unsigned>(std::strtoul(suffix.c_str(),nullptr,10)));
        }
            candidate.m_visualSerial=serial;
        }
        std::unordered_set<std::string> graphNames;
        // Load every graph header first so forward function references resolve consistently.
        for(auto value=gs.first();value.exists();value=value.next())
        {
            auto ns=value["nodes"],ls=value["links"];
            const std::string owner=value["owner"].text("Screen");
            if((!screenId(owner)&&!behaviourOwner(owner))||!validText(value["name"])||!graphNames.emplace(scoped(owner,value["name"].text())).second||
                !ns.isArray()||!ls.isArray()||ns.count()>kMaxNodes||ls.count()>kMaxLinks)
            {error="Invalid or duplicate graph.";return false;}
            Graph g;g.name=value["name"].text();g.owner=owner;g.kind="event";
            const auto kind=value["kind"].text("event");
            g.kind=kind;
            if((g.kind=="event"&&!ownerEvent(owner,g.name))||
                (g.kind=="function"&&(!identifier(g.name)||ownerEvent(owner,g.name)))||(g.kind!="event"&&g.kind!="function"))
            {error="Invalid event or function graph.";return false;}
            if(value["sky"].exists())
            {
                g.sky=value["sky"].text();SkySettings sky;
                if(g.sky.size()>2048||!skyParse(sky,g.sky)){error="Invalid scene sky.";return false;}
            }
            const auto lighting=value["sceneLighting"];
            if(lighting.exists())
            {
                if(behaviourOwner(owner)||g.kind!="event"||g.name!="onEnter"||!lighting.isObject()||!lighting["mode"].isString())
                {error="Invalid scene lighting owner or object.";return false;}
                g.sceneLighting.mode=lighting["mode"].text();
                for(const auto& f:lightingFields)
                {
                    const auto v=lighting[f.key];
                    if(v.exists()){if(!v.isNumber()){error="Invalid scene lighting number.";return false;}g.sceneLighting.*f.member=v.number();}
                }
                if(!g.sceneLighting.valid()){error="Invalid scene lighting range or mode.";return false;}
            }
            auto parameters=value["parameters"];
            if(parameters.exists())
            {
                if(!parameters.isArray()||parameters.count()>(std::string(value["dataRole"].text())=="struct"?32u:8u)){error="Invalid function parameters.";return false;}
                for(auto p=parameters.first();p.exists();p=p.next())
                {
                    const auto mode=p["constRef"];
                    if(mode.exists()&&mode.type()!=JsonTree::Type::Bool){error="Invalid parameter reference mode.";return false;}
                    g.parameters.push_back({p["name"].text(),p["type"].text(),mode.flag()});
                }
            }
            g.returnType=value["returnType"].text("void");
            const auto macro=value["inlineMacro"];
            if(macro.exists()&&(macro.type()!=JsonTree::Type::Bool||g.kind!="function"||g.returnType!="void")){error="Invalid inline macro.";return false;}
            g.inlineMacro=macro.flag();
            const auto shared=value["sharedLibrary"];
            if(shared.exists()&&(shared.type()!=JsonTree::Type::Bool||g.kind!="function"||behaviourOwner(owner))){error="Invalid shared library graph.";return false;}
            g.sharedLibrary=shared.flag();
            const auto widgetAsset=value["widgetAsset"];
            if(widgetAsset.exists())
            {
                const auto* asset=widgetAsset.isString()?candidate.visualAsset(widgetAsset.text()):nullptr;
                if(!asset||asset->kind!="widget"||g.kind!="function"){error="Invalid widget graph owner.";return false;}
                g.widgetAsset=widgetAsset.text();
            }
            const auto widgetPrivate=value["widgetPrivate"];
            if(widgetPrivate.exists()&&(widgetPrivate.type()!=JsonTree::Type::Bool||g.widgetAsset.empty())){error="Invalid widget function access.";return false;}
            g.widgetPrivate=widgetPrivate.flag();
            const auto collapsed=value["collapsed"];
            if(collapsed.exists()&&(collapsed.type()!=JsonTree::Type::Bool||g.kind!="function"||g.inlineMacro||g.sharedLibrary)){error="Invalid collapsed graph.";return false;}
            g.collapsed=collapsed.flag();
            const auto role=value["dataRole"];const std::string roleText=role.text();
            if(role.exists()&&(!role.isString()||g.kind!="function"||(roleText!="enum"&&roleText!="struct"&&roleText!="event"&&roleText!="coroutine"))){error="Invalid graph role.";return false;}
            g.dataRole=roleText;
            const auto objectType=value["objectType"],objectMethod=value["objectMethod"];
            if(objectType.exists()!=objectMethod.exists()||(objectType.exists()&&(!objectType.isString()||!objectMethod.isString()||!identifier(objectType.text())||!identifier(objectMethod.text()))))
            {error="Invalid object method metadata.";return false;}
            g.objectType=objectType.text();g.objectMethod=objectMethod.text();
            if(!validSignature(g.parameters,g.returnType,g.dataRole=="struct"?32u:8u)||(g.kind!="function"&&(!g.parameters.empty()||g.returnType!="void"))||((g.inlineMacro||g.dataRole=="struct"||g.dataRole=="enum")&&std::any_of(g.parameters.begin(),g.parameters.end(),[](const BlueprintPin& p){return p.constRef;})))
            {error="Invalid function signature in "+g.name;return false;}
            const auto declarations=value["fields"];
            if(declarations.exists())
            {
                if((g.dataRole!="struct"&&(g.name!=(behaviourOwner(owner)?"start":"onEnter")||g.kind!="event"))||!declarations.isArray()||declarations.count()>256)
                {error="Invalid field declarations.";return false;}
                std::unordered_set<std::string> names;
                for(auto f=declarations.first();f.exists();f=f.next())
                {
                    Field field{f["name"].text(),f["type"].text(),f["value"].text(),f["value"].exists()};
                    if(!f.isObject()||!identifier(field.name)||!blueprintVariableType(field.type)||!names.insert(field.name).second||
                        (behaviourOwner(owner)&&field.name=="entity")||
                        (field.initialized&&(!f["value"].isString()||!blueprintFieldDefaultValid(field.type,field.value))))
                    {error="Invalid or duplicate field declaration.";return false;}
                    const auto exposed=f["exposed"];
                    if(exposed.exists()&&(g.dataRole=="struct"||exposed.type()!=JsonTree::Type::Bool||!behaviourOwner(owner)||!blueprintLiteralType(field.type)))
                    {error="Invalid exposed spawn field.";return false;}
                    field.exposed=exposed.flag();g.fields.push_back(std::move(field));
                }
            }
            const auto parent=value["parentBehaviour"];
            if(parent.exists())
            {
                if(!behaviourOwner(owner)||g.name!="start"||g.kind!="event"||!parent.isString()||!identifier(parent.text()))
                {error="Invalid parent Behaviour.";return false;}
                g.parentBehaviour=parent.text();
            }
            const auto scope=value["moduleOwner"];
            if(scope.exists())
            {
                if(!behaviourOwner(owner)||g.name!="start"||g.kind!="event"||!scope.isString()||!screenId(scope.text()))
                {error="Invalid Behaviour module scope.";return false;}
                g.moduleOwner=scope.text();
            }
            const auto globals=value["globals"];
            if(globals.exists())
            {
                if(behaviourOwner(owner)||g.name!="onEnter"||g.kind!="event"||!globals.isArray()||globals.count()>256)
                {error="Invalid module variable declarations.";return false;}
                std::unordered_set<std::string> names;
                for(auto f=globals.first();f.exists();f=f.next())
                {
                    Field field{f["name"].text(),f["type"].text(),f["value"].text(),f["value"].exists()};
                    if(!f.isObject()||!identifier(field.name)||!blueprintVariableType(field.type)||!names.insert(field.name).second||
                        (field.initialized&&(!f["value"].isString()||!blueprintFieldDefaultValid(field.type,field.value))))
                    {error="Invalid or duplicate module variable.";return false;}
                    g.globals.push_back(std::move(field));
                }
            }
            candidate.graphs.push_back(std::move(g));
        }
        if(!candidate.validateBehaviourInheritance(error))return false;
        size_t graphIndex=0;
        for(auto value=gs.first();value.exists();value=value.next(),++graphIndex)
        {
            auto& g=candidate.graphs[graphIndex];
            auto ns=value["nodes"],ls=value["links"];
            std::unordered_map<std::string,size_t> ids;unsigned entries=0;
            for(auto n=ns.first();n.exists();n=n.next())
            {
                std::string kind=n["kind"].text();const std::string ref=n["value"].text();
                // Upstream extended joint signatures with optional limits. Old
                // links and values remain valid, with native defaults for new pins.
                if(kind=="api:Space:Space::join:Entity@,Entity@,Vec3")kind="api:Space:Space::join:Entity@,Entity@,Vec3,float";
                if(kind=="api:Space:Space::hinge:Entity@,Entity@,Vec3,Vec3")kind="api:Space:Space::hinge:Entity@,Entity@,Vec3,Vec3,float,float";
                // The optional sky fallback defaults to zero, preserving legacy SSR.
                if(kind=="api:Space:Space::reflections:float")kind="api:Space:Space::reflections:float,float";
                const float x=n["x"].number(),y=n["y"].number();
                if(!validText(n["id"])||!blueprintSpec(kind)||!context(g.name,kind,g.owner)||!n["x"].isNumber()||!n["y"].isNumber()||
                    !coordinate(x)||!coordinate(y)||!ids.emplace(n["id"].text(),g.nodes.size()).second||
                    (kind.rfind("literal:",0)==0&&(!n["value"].isString()||!literal(kind,ref)))||
                    ((variableKind(kind)||globalKind(kind)||kind.rfind("capture:",0)==0||blueprintNamedCall(kind)||blueprintBehaviourReference(kind)||typeNode(kind)||typedVariable(kind))&&(!n["value"].isString()||!identifier(ref))))
                {error="Invalid node in "+g.name;return false;}
                if(g.inlineMacro&&kind=="return:function"){error="Inline macros cannot return from the caller.";return false;}
                if(kind=="entry")++entries;
                Node node{n["id"].text(),kind,ref,x,y};
                if(n["watch"].exists()&&n["watch"].type()!=JsonTree::Type::Bool){error="Invalid node watch flag.";return false;}
                node.watch=n["watch"].flag();
                if(n["watchCondition"].exists()&&(!n["watchCondition"].isString()||!validBreakpointCondition(n["watchCondition"].text()))){error="Invalid breakpoint condition.";return false;}
                node.watchCondition=n["watchCondition"].text();
                for(const char* key:{"displayName","comment"})if(n[key].exists()){const std::string annotation=n[key].text();if(!n[key].isString()||annotation.size()>(std::string(key)=="displayName"?96u:256u)){error="Invalid node annotation.";return false;}}
                node.displayName=n["displayName"].text();node.comment=n["comment"].text();
                if(n["colour"].exists())
                {
                    if(n["colour"].isString()){if(!blueprintParseRGB(n["colour"].text(),node.colour)){error="Invalid node RGB colour.";return false;}}
                    else {const float colour=n["colour"].number();if(!n["colour"].isNumber()||colour<0||colour>7||std::floor(colour)!=colour){error="Invalid legacy node colour.";return false;}node.colour=static_cast<unsigned>(colour);}
                }
                BlueprintNodeSpec resolved;
                const auto values=n["values"];
                if(kind=="actor:spawn-asset"&&values["id"].isString())node.values.push_back({"id",values["id"].text()});
                if(!candidate.nodeSpec(g,node,resolved)){error="Invalid function node in "+g.name;return false;}
                node.values.clear();
                if(values.exists())
                {
                    if(!values.isObject()||values.count()>resolved.inputs.size())
                    {error="Invalid input values in "+g.name;return false;}
                    for(auto v=values.first();v.exists();v=v.next())
                    {
                        const std::string pin=v.key();
                        const auto* input=findPin(resolved.inputs,pin);
                        if(!input||!v.isString()||!inputLiteral(input->type,v.text())||
                            std::any_of(node.values.begin(),node.values.end(),[&](const InputValue& old){return old.pin==pin;}))
                        {error="Invalid or duplicate input value: "+pin;return false;}
                        node.values.push_back({pin,v.text()});
                    }
                }
                g.nodes.push_back(std::move(node));
            }
            if(entries!=1){error="Each graph needs exactly one entry.";return false;}
            for(auto l=ls.first();l.exists();l=l.next())
            {
                auto a=ids.find(l["from"].text()),b=ids.find(l["to"].text());
                if(a==ids.end()||b==ids.end()||!validWire(candidate,g,a->second,l["output"].text(),b->second,l["input"].text(),error))
                {if(a==ids.end()||b==ids.end())error="Dangling connection.";return false;}
                Link wire{a->second,b->second,l["output"].text(),l["input"].text()};
                const auto route=l["route"];
                if(route.exists())
                {
                    if(!route.isArray()||route.count()>16){error="Invalid wire route.";return false;}
                    for(auto p=route.first();p.exists();p=p.next())
                    {
                        const float x=p["x"].number(),y=p["y"].number();
                        if(!p.isObject()||!p["x"].isNumber()||!p["y"].isNumber()||!coordinate(x)||!coordinate(y)){error="Invalid route point.";return false;}
                        wire.route.push_back({x,y});
                    }
                }
                g.links.push_back(std::move(wire));
            }
            const auto comments=value["comments"];
            if(comments.exists())
            {
                if(!comments.isArray()||comments.count()>128){error="Invalid comment groups.";return false;}
                std::unordered_set<std::string> claimed;
                for(auto item=comments.first();item.exists();item=item.next())
                {
                    const std::string title=item["title"].text();const auto members=item["members"];
                    if(!item.isObject()||!item["title"].isString()||title.empty()||title.size()>256||!members.isArray()||!members.count()||members.count()>kMaxNodes)
                    {error="Invalid comment group.";return false;}
                    Comment comment{title,{}};
                    if(item["width"].exists())
                    {
                        if(!item["x"].isNumber()||!item["y"].isNumber()||!item["width"].isNumber()||!item["height"].isNumber()){error="Invalid comment bounds.";return false;}
                        comment.x=item["x"].number();comment.y=item["y"].number();comment.width=item["width"].number();comment.height=item["height"].number();
                        if(!coordinate(comment.x)||!coordinate(comment.y)||!coordinate(comment.width)||!coordinate(comment.height)||comment.width<80||comment.height<48){error="Invalid comment bounds.";return false;}
                    }
                    if(item["colour"].exists()&&(!item["colour"].isString()||!blueprintParseRGB(item["colour"].text(),comment.colour))){error="Invalid comment colour.";return false;}
                    for(auto member=members.first();member.exists();member=member.next())
                    {
                        const std::string id=member.text();
                        if(!member.isString()||!ids.count(id)||!claimed.insert(id).second){error="Unknown or overlapping comment member.";return false;}
                        comment.members.push_back(id);
                    }
                    g.comments.push_back(std::move(comment));
                }
            }
        }
        for(const auto& owner:candidate.screens())
        {
            for(const char* event:{"onEnter","update","draw"})
                if(!graphNames.count(scoped(owner,event))){error="Missing required event graph in "+owner;return false;}
            std::vector<BlueprintPin> vars;if(!candidate.variables(vars,error,owner))return false;
        }
        if(candidate.screens().empty()){error="A project requires at least one screen.";return false;}
        const auto metadata=root["manifests"];
        if(metadata.exists())
        {
            if(!metadata.isArray()||metadata.count()>candidate.screens().size())
            {error="Invalid screen manifest list.";return false;}
            for(auto m=metadata.first();m.exists();m=m.next())
            {
                if(!m.isObject()||!m["owner"].isString()||!m["source"].isString())
                {error="Invalid screen manifest entry.";return false;}
                if(!candidate.importScreenManifest(m["owner"].text(),m["source"].text(),error))return false;
            }
        }
        const auto behaviours=candidate.behaviours();
        for(const auto& behaviour:behaviours)
        {
            const auto owner="behaviour:"+behaviour;
            for(const char* event:{"start","update","onHit","onLeave","onGone"})
                if(!graphNames.count(scoped(owner,event))){error="Missing behaviour event "+owner+"/"+event;return false;}
            std::vector<BlueprintPin> vars;if(!candidate.variables(vars,error,owner))return false;
        }
        const auto screens=candidate.screens();
        // Migrate older single-screen documents whose Behaviours used implicit module scope.
        if(screens.size()==1&&!candidate.moduleGlobals(screens.front()).empty())
        {
            bool changed=true;
            while(changed)
            {
                changed=false;
                for(auto& g:candidate.graphs)if(behaviourOwner(g.owner)&&g.name=="start"&&g.moduleOwner.empty())
                {
                    bool needsScope=false;
                    for(const auto& method:candidate.graphs)if(method.owner==g.owner)for(const auto& n:method.nodes)
                        if(globalKind(n.kind)||typedGlobal(n.kind)||(blueprintBehaviourReference(n.kind)&&!candidate.moduleForOwner("behaviour:"+n.ref).empty()))needsScope=true;
                    if(needsScope){g.moduleOwner=screens.front();changed=true;}
                }
            }
        }
        for(const auto& g:candidate.graphs)
        {
            if(!g.moduleOwner.empty()&&std::find(screens.begin(),screens.end(),g.moduleOwner)==screens.end())
            {error="Missing Behaviour module: "+g.moduleOwner;return false;}
            const auto& globals=candidate.moduleGlobals(g.owner);
            for(const auto& n:g.nodes)
            {
                if(blueprintBehaviourReference(n.kind)&&!candidate.canAttach(g.owner,n.ref))
                {error="Missing or out-of-scope Behaviour: "+n.ref;return false;}
                if(globalKind(n.kind)&&std::none_of(globals.begin(),globals.end(),[&](const Field& f){return f.name==n.ref&&f.type==n.kind.substr(11);}))
                {error="Unknown or incompatible module variable: "+n.ref;return false;}
            }
        }
        if(!candidate.validateBehaviourInheritance(error)||!candidate.functions(error))return false;
        *this=std::move(candidate);error.clear();return true;
    }
    bool BlueprintDocument::serialize(std::string& result,std::string& error)const
    {
        if(graphs.empty()){error="No Blueprint open.";return false;}
        auto fail=[&](){error="Not enough memory to serialize Blueprint.";return false;};
        JsonValue root;
        if(!number(root,"version",2)||!text(root,"kind","NativeBlueprint")||!text(root,"name",name)||!text(root,"assetRoot",assetRoot))return fail();
        if(!m_debugWatches.empty())
        {
            auto* watches=root.put("debugWatches");if(!watches)return fail();watches->setArray();
            for(const auto& watchName:m_debugWatches){auto* item=watches->add();if(!item)return fail();item->setText(watchName);}
        }
        auto* target=root.put("target");
        if(!m_target.valid()||!target||!number(*target,"platform",m_target.platform)||!number(*target,"ram",m_target.ram)||!number(*target,"resolution",m_target.resolution))return fail();
        if(!manifests.empty())
        {
            auto* metadata=root.put("manifests");if(!metadata)return fail();metadata->setArray();
            for(const auto& m:manifests)
            {
                if(m.source.find('\0')!=std::string::npos){error="Invalid screen manifest bytes.";return false;}
                auto* entry=metadata->add();if(!entry||!text(*entry,"owner",m.owner)||!text(*entry,"source",m.source))return fail();
            }
        }
        if(m_visualSerial&&!number(root,"visualSerial",m_visualSerial))return fail();
        if(!m_visualAssets.empty())
        {
            if(!validVisualAssets(m_visualAssets,error))return false;
            auto* list=root.put("visualAssets");if(!list)return fail();list->setArray();
            for(const auto& a:m_visualAssets)
            {
                auto* item=list->add();
                if(!item||!text(*item,"id",a.id)||!text(*item,"kind",a.kind)||
                    !text(*item,"title",a.title)||!text(*item,"source",a.source))return fail();
                if(a.independentScript){auto* flag=item->put("independentScript");if(!flag)return fail();flag->setFlag(true);}
                if(!a.widgetFields.empty())
                {
                    auto* fields=item->put("widgetFields");if(!fields)return fail();fields->setArray();
                    for(const auto& f:a.widgetFields)
                    {
                        auto* field=fields->add();if(!field||!text(*field,"name",f.name)||!text(*field,"type",f.type)||
                            (f.initialized&&!text(*field,"value",f.value)))return fail();
                    }
                }
                auto* deps=item->put("dependencies");if(!deps)return fail();deps->setArray();
                for(const auto& dependency:a.dependencies)
                {
                    auto* d=deps->add();if(!d)return fail();d->setText(dependency);
                }
            }
        }
        auto* gs=root.put("graphs");if(!gs)return fail();gs->setArray();
        for(const auto& g:graphs)
        {
            auto* v=gs->add();if(!v||!text(*v,"owner",g.owner)||!text(*v,"name",g.name)||!text(*v,"kind",g.kind))return fail();
            if(g.inlineMacro){auto* macro=v->put("inlineMacro");if(!macro)return fail();macro->setFlag(true);}
            if(g.collapsed){auto* field=v->put("collapsed");if(!field)return fail();field->setFlag(true);}
            if(g.sharedLibrary){auto* shared=v->put("sharedLibrary");if(!shared)return fail();shared->setFlag(true);}
            if(!g.dataRole.empty()&&!text(*v,"dataRole",g.dataRole))return fail();
            if(!g.objectType.empty()&&(!text(*v,"objectType",g.objectType)||!text(*v,"objectMethod",g.objectMethod)))return fail();
            if(g.kind=="function")
            {
                if(!text(*v,"returnType",g.returnType))return fail();
                auto* parameters=v->put("parameters");if(!parameters)return fail();parameters->setArray();
                for(const auto& p:g.parameters)
                {
                    auto* item=parameters->add();if(!item||!text(*item,"name",p.name)||!text(*item,"type",p.type))return fail();
                    if(p.constRef){auto* mode=item->put("constRef");if(!mode)return fail();mode->setFlag(true);}
                }
            }
            if(!g.fields.empty())
            {
                auto* fields=v->put("fields");if(!fields)return fail();fields->setArray();
                for(const auto& f:g.fields)
                {
                    auto* item=fields->add();if(!item||!text(*item,"name",f.name)||!text(*item,"type",f.type))return fail();
                    if(f.initialized&&!text(*item,"value",f.value))return fail();
                    if(f.exposed){auto* exposed=item->put("exposed");if(!exposed)return fail();exposed->setFlag(true);}
                }
            }
            if(!g.sky.empty()&&!text(*v,"sky",g.sky))return fail();
            if(!g.sceneLighting.valid()){error="Invalid scene lighting values.";return false;}
            const BlueprintSceneLighting defaults;
            bool hasLighting=g.sceneLighting.mode!="inherit";
            for(const auto& f:lightingFields)if(g.sceneLighting.*f.member!=defaults.*f.member)hasLighting=true;
            if(hasLighting)
            {
                if(behaviourOwner(g.owner)||g.kind!="event"||g.name!="onEnter"){error="Invalid scene lighting owner.";return false;}
                auto* lighting=v->put("sceneLighting");if(!lighting||!text(*lighting,"mode",g.sceneLighting.mode))return fail();
                for(const auto& f:lightingFields)if(!number(*lighting,f.key,g.sceneLighting.*f.member))return fail();
            }
            if(!g.parentBehaviour.empty()&&!text(*v,"parentBehaviour",g.parentBehaviour))return fail();
            if(!g.moduleOwner.empty()&&!text(*v,"moduleOwner",g.moduleOwner))return fail();
            if(!g.widgetAsset.empty()&&!text(*v,"widgetAsset",g.widgetAsset))return fail();
            if(g.widgetPrivate){auto* access=v->put("widgetPrivate");if(!access)return fail();access->setFlag(true);}
            if(!g.globals.empty())
            {
                auto* fields=v->put("globals");if(!fields)return fail();fields->setArray();
                for(const auto& f:g.globals)
                {
                    auto* item=fields->add();if(!item||!text(*item,"name",f.name)||!text(*item,"type",f.type))return fail();
                    if(f.initialized&&!text(*item,"value",f.value))return fail();
                }
            }
            auto* ns=v->put("nodes");if(!ns)return fail();ns->setArray();
            for(const auto& n:g.nodes)
            {
                auto* j=ns->add();if(!j||!text(*j,"id",n.id)||!text(*j,"kind",n.kind)||!number(*j,"x",n.x)||!number(*j,"y",n.y))return fail();
                if((n.kind.rfind("literal:",0)==0||variableKind(n.kind)||globalKind(n.kind)||n.kind.rfind("capture:",0)==0||blueprintNamedCall(n.kind)||blueprintBehaviourReference(n.kind)||typeNode(n.kind)||typedVariable(n.kind))&&!text(*j,"value",n.ref))return fail();
                if(n.watch){auto* watch=j->put("watch");if(!watch)return fail();watch->setFlag(true);}
                if(!n.watchCondition.empty()&&(!validBreakpointCondition(n.watchCondition)||!text(*j,"watchCondition",n.watchCondition)))return fail();
                if(!n.displayName.empty()&&!text(*j,"displayName",n.displayName))return fail();
                if(!n.comment.empty()&&!text(*j,"comment",n.comment))return fail();
                if(n.colour&&!text(*j,"colour",blueprintRGBHex(n.colour)))return fail();
                if(!n.values.empty())
                {
                    auto* values=j->put("values");if(!values)return fail();
                    for(const auto& input:n.values)if(!text(*values,input.pin.c_str(),input.value))return fail();
                }
            }
            if(!g.comments.empty())
            {
                auto* comments=v->put("comments");if(!comments)return fail();comments->setArray();
                for(const auto& comment:g.comments)
                {
                    auto* item=comments->add();if(!item||!text(*item,"title",comment.title))return fail();
                    if(comment.width>0&&(!number(*item,"x",comment.x)||!number(*item,"y",comment.y)||!number(*item,"width",comment.width)||!number(*item,"height",comment.height)))return fail();
                    if(comment.colour&&!text(*item,"colour",blueprintRGBHex(comment.colour)))return fail();
                    auto* members=item->put("members");if(!members)return fail();members->setArray();
                    for(const auto& id:comment.members){auto* member=members->add();if(!member)return fail();member->setText(id);}
                }
            }
            auto* ls=v->put("links");if(!ls)return fail();ls->setArray();
            for(const auto& l:g.links)
            {
                if(l.from>=g.nodes.size()||l.to>=g.nodes.size()){error="Dangling connection.";return false;}
                auto* j=ls->add();
                if(!j||!text(*j,"from",g.nodes[l.from].id)||!text(*j,"to",g.nodes[l.to].id)||
                    !text(*j,"output",l.output)||!text(*j,"input",l.input))return fail();
                if(!l.route.empty())
                {
                    auto* route=j->put("route");if(!route)return fail();route->setArray();
                    for(const auto& p:l.route){auto* item=route->add();if(!item||!number(*item,"x",p.x)||!number(*item,"y",p.y))return fail();}
                }
            }
        }
        auto output=root.write(false);BlueprintDocument check;
        if(!check.load(output.data(),output.size(),error))return false;
        result.swap(output);return true;
    }
    void BlueprintDocument::record(size_t graph)
    {
        if(m_undo.size()>=kHistory)m_undo.erase(m_undo.begin());
        m_undo.push_back({graph,graphs[graph],m_revision,{}});m_redo.clear();m_revision=++m_nextRevision;
    }
    bool BlueprintDocument::move(size_t graph,size_t node,float x,float y)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()||!coordinate(x)||!coordinate(y))return false;
        auto& n=graphs[graph].nodes[node];if(n.x==x&&n.y==y)return false;
        record(graph);n.x=x;n.y=y;return true;
    }
    bool BlueprintDocument::moveNodes(size_t graph,const std::vector<size_t>& nodes,float dx,float dy)
    {
        if(graph>=graphs.size()||nodes.empty()||(!dx&&!dy)||!std::isfinite(dx)||!std::isfinite(dy))return false;
        auto& g=graphs[graph];std::unordered_set<size_t> selected(nodes.begin(),nodes.end());
        for(const auto i:selected)if(i>=g.nodes.size()||!coordinate(g.nodes[i].x+dx)||!coordinate(g.nodes[i].y+dy))return false;
        for(const auto& l:g.links)if(selected.count(l.from)&&selected.count(l.to))
            for(const auto& p:l.route)if(!coordinate(p.x+dx)||!coordinate(p.y+dy))return false;
        record(graph);
        for(const auto i:selected){g.nodes[i].x+=dx;g.nodes[i].y+=dy;}
        for(auto& l:g.links)if(selected.count(l.from)&&selected.count(l.to))for(auto& p:l.route){p.x+=dx;p.y+=dy;}
        for(auto& item:g.comments)if(item.width>0&&!item.members.empty()&&std::all_of(item.members.begin(),item.members.end(),[&](const std::string& id){return std::any_of(selected.begin(),selected.end(),[&](size_t i){return g.nodes[i].id==id;});})){item.x+=dx;item.y+=dy;}
        return true;
    }
    bool BlueprintDocument::arrange(size_t graph,std::string& error,const std::vector<float>& widths)
    {
        if(graph>=graphs.size()){error="Unknown graph.";return false;}
        auto& g=graphs[graph];const size_t count=g.nodes.size();
        std::vector<size_t> indegree(count,0),rank(count,0),order;
        std::vector<std::vector<size_t>> outgoing(count);
        for(const auto& l:g.links)
        {
            if(l.from>=count||l.to>=count){error="Invalid graph connection.";return false;}
            ++indegree[l.to];outgoing[l.from].push_back(l.to);
        }
        for(size_t i=0;i<count;++i)if(!indegree[i])order.push_back(i);
        for(size_t i=0;i<order.size();++i)for(const auto child:outgoing[order[i]])
        {rank[child]=std::max(rank[child],rank[order[i]]+1);if(!--indegree[child])order.push_back(child);}
        if(order.size()!=count){error="Cannot arrange cyclic graph.";return false;}
        std::vector<float> offsets(count+1,60.f),columns(count+1,196.f);std::vector<Point> positions(count);
        if(widths.size()==count)for(size_t i=0;i<count;++i)if(std::isfinite(widths[i]))columns[rank[i]]=std::max(columns[rank[i]],std::clamp(widths[i],196.f,640.f));
        std::vector<float> x(count+1,24.f);for(size_t i=1;i<x.size();++i)x[i]=x[i-1]+columns[i-1]+56.f;
        for(const auto i:order)
        {
            BlueprintNodeSpec spec;if(!nodeSpec(g,g.nodes[i],spec)){error="Unknown node.";return false;}
            positions[i]={x[rank[i]],offsets[rank[i]]};
            offsets[rank[i]]+=std::max(72.f,46.f+22.f*static_cast<float>(std::max(spec.inputs.size(),spec.outputs.size())))+36.f;
        }
        bool changed=std::any_of(g.links.begin(),g.links.end(),[](const Link& l){return !l.route.empty();});
        for(size_t i=0;i<count;++i)changed=changed||g.nodes[i].x!=positions[i].x||g.nodes[i].y!=positions[i].y;
        if(changed){record(graph);for(size_t i=0;i<count;++i){g.nodes[i].x=positions[i].x;g.nodes[i].y=positions[i].y;}for(auto& l:g.links)l.route.clear();}
        error.clear();return true;
    }
    bool BlueprintDocument::alignNodes(size_t graph,const std::vector<size_t>& nodes,bool horizontal,std::string& error)
    {
        if(graph>=graphs.size()||nodes.size()<2){error="Select at least two nodes.";return false;}
        auto& g=graphs[graph];float position=1000000.f;
        for(const auto i:nodes){if(i>=g.nodes.size()){error="Invalid node selection.";return false;}position=std::min(position,horizontal?g.nodes[i].y:g.nodes[i].x);}
        bool changed=false;for(const auto i:nodes)changed=changed||(horizontal?g.nodes[i].y:g.nodes[i].x)!=position;
        if(changed){record(graph);for(const auto i:nodes){if(horizontal)g.nodes[i].y=position;else g.nodes[i].x=position;}}
        error.clear();return true;
    }
    bool BlueprintDocument::addComment(size_t graph,const std::vector<size_t>& nodes,const std::string& title,std::string& error)
    {
        if(graph>=graphs.size()||nodes.empty()||title.empty()||title.size()>256||title.find('\0')!=std::string::npos||graphs[graph].comments.size()>=128){error="Select nodes and enter a comment title.";return false;}
        auto& g=graphs[graph];Comment comment{title,{}};
        for(const auto i:nodes)
        {
            if(i>=g.nodes.size()){error="Invalid node selection.";return false;}
            const auto& id=g.nodes[i].id;
            if(std::find(comment.members.begin(),comment.members.end(),id)!=comment.members.end())continue;
            for(const auto& other:g.comments)if(std::find(other.members.begin(),other.members.end(),id)!=other.members.end()){error="A selected node already belongs to a comment group.";return false;}
            comment.members.push_back(id);
        }
        record(graph);g.comments.push_back(std::move(comment));error.clear();return true;
    }
    bool BlueprintDocument::resizeComment(size_t graph,size_t comment,float x,float y,float width,float height)
    {
        if(graph>=graphs.size()||comment>=graphs[graph].comments.size()||!coordinate(x)||!coordinate(y)||!coordinate(width)||!coordinate(height)||width<80||height<48)return false;
        auto& item=graphs[graph].comments[comment];if(item.x==x&&item.y==y&&item.width==width&&item.height==height)return true;
        record(graph);item.x=x;item.y=y;item.width=width;item.height=height;return true;
    }
    bool BlueprintDocument::editComment(size_t graph,size_t comment,const std::string& title,unsigned colour,std::string& error)
    {
        if(graph>=graphs.size()||comment>=graphs[graph].comments.size()||title.empty()||title.size()>256||title.find('\0')!=std::string::npos||colour>0x1FFFFFFu){error="Invalid comment title or colour.";return false;}
        auto& item=graphs[graph].comments[comment];if(item.title!=title||item.colour!=colour){record(graph);item.title=title;item.colour=colour;}error.clear();return true;
    }
    bool BlueprintDocument::renameComment(size_t graph,size_t comment,const std::string& title,std::string& error)
    {
        if(graph>=graphs.size()||comment>=graphs[graph].comments.size()||title.empty()||title.size()>256||title.find('\0')!=std::string::npos){error="Invalid comment title.";return false;}
        auto& item=graphs[graph].comments[comment];if(item.title!=title){record(graph);item.title=title;}error.clear();return true;
    }
    bool BlueprintDocument::deleteComment(size_t graph,size_t comment)
    {
        if(graph>=graphs.size()||comment>=graphs[graph].comments.size())return false;
        record(graph);auto& items=graphs[graph].comments;items.erase(items.begin()+static_cast<std::ptrdiff_t>(comment));return true;
    }
    bool BlueprintDocument::insertRoutePoint(size_t graph,size_t link,size_t point,float x,float y)
    {
        if(graph>=graphs.size()||link>=graphs[graph].links.size()||!coordinate(x)||!coordinate(y))return false;
        auto& route=graphs[graph].links[link].route;if(point>route.size()||route.size()>=16)return false;
        record(graph);route.insert(route.begin()+static_cast<std::ptrdiff_t>(point),{x,y});return true;
    }
    bool BlueprintDocument::moveRoutePoint(size_t graph,size_t link,size_t point,float x,float y)
    {
        if(graph>=graphs.size()||link>=graphs[graph].links.size()||point>=graphs[graph].links[link].route.size()||!coordinate(x)||!coordinate(y))return false;
        auto& p=graphs[graph].links[link].route[point];if(p.x==x&&p.y==y)return false;
        record(graph);p={x,y};return true;
    }
    bool BlueprintDocument::deleteRoutePoint(size_t graph,size_t link,size_t point)
    {
        if(graph>=graphs.size()||link>=graphs[graph].links.size()||point>=graphs[graph].links[link].route.size())return false;
        record(graph);auto& route=graphs[graph].links[link].route;route.erase(route.begin()+static_cast<std::ptrdiff_t>(point));return true;
    }
    bool BlueprintDocument::addNode(size_t graph,const std::string& kind,float x,float y,std::string& error,const std::string& functionTarget)
    {
        if(graph>=graphs.size()||!blueprintSpec(kind)||kind=="entry"||!coordinate(x)||!coordinate(y)||graphs[graph].nodes.size()>=kMaxNodes)
        {error="Cannot add this node.";return false;}
        auto& g=graphs[graph];
        if(kind=="return:function"&&g.inlineMacro){error="Inline macros cannot contain return nodes.";return false;}
        if(kind=="return:function"&&g.kind!="function"){error="Return belongs in a function graph.";return false;}
        if(kind=="call:parent"&&(g.kind!="function"||!function(parentBehaviour(g.owner),g.name)))
        {error="Call parent belongs in an overridden function.";return false;}
        if(!context(g.name,kind,g.owner)){error="This event value belongs to a different event graph.";return false;}
        if((kind=="async:wait"||kind=="async:next")&&g.dataRole!="coroutine"){error="Wait nodes require a Coroutine graph.";return false;}
        if(g.dataRole=="enum"||g.dataRole=="struct"){error="Edit the declaration signature, not its graph.";return false;}
        std::string id;
        do{id="n"+std::to_string(++m_nextId);}while(std::any_of(g.nodes.begin(),g.nodes.end(),[&](const Node& n){return n.id==id;}));
        std::string value=kind=="literal:string"?"":kind=="literal:bool"?"false":kind.rfind("literal:",0)==0?"0":"";
        if(kind.rfind("capture:",0)==0)value="captured";
        if(globalKind(kind))
        {
            const auto& globals=moduleGlobals(g.owner);
            const auto found=std::find_if(globals.begin(),globals.end(),[&](const Field& f){return f.type==kind.substr(11);});
            if(found==globals.end()){error="No declared module variable of this type.";return false;}
            value=found->name;
        }
        if(variableKind(kind))
        {
            const auto type=kind.substr(8);
            value="value_"+type; if(value.back()=='@')value.pop_back();
            if(!blueprintArrayElement(type).empty())value="array_"+blueprintArrayElement(type);
            std::vector<BlueprintPin> vars;
            if(!variables(vars,error,g.owner))return false;
            for(unsigned i=1;std::any_of(vars.begin(),vars.end(),[&](const BlueprintPin& p){return p.name==value&&p.type!=type;});++i)value="variable_"+std::to_string(i);
        }
        if(typedVariable(kind))
        {
            std::vector<BlueprintPin> vars;
            if(typedGlobal(kind)){for(const auto& f:moduleGlobals(g.owner))vars.push_back({f.name,f.type});}
            else if(!variables(vars,error,g.owner))return false;
            const auto it=std::find_if(vars.begin(),vars.end(),[&](const BlueprintPin& p){return (functionTarget.empty()||p.name==functionTarget)&&(customTypeName(p.type)||customArrayType(p.type)||classTypeName(p.type)||p.type=="Thread@"||p.type=="Channel@"||p.type=="Samples@"||p.type=="AudioStream@"||p.type=="Voice"||p.type=="Sound@"||p.type=="Curve@"||p.type=="Batch@"||p.type=="Packed@"||p.type=="Zip@"||p.type=="Font@"||p.type=="Texture@"||p.type=="Model@");});
            if(it==vars.end()){error="Declare a custom typed variable first.";return false;}value=it->name;
        }
        if(typeNode(kind))
        {
            const bool method=kind=="data:method-call"||kind=="data:method-value";
            const auto it=std::find_if(graphs.begin(),graphs.end(),[&](const Graph& declaration){BlueprintNodeSpec resolved;return (functionTarget.empty()||functionTarget==declaration.name)&&(method?objectMethodGraph(declaration.name)==&declaration:dataType(declaration.name)==&declaration)&&nodeSpec(g,{"",kind,declaration.name},resolved);});
            if(it==graphs.end()){error="Create a matching custom type first.";return false;}value=it->name;
        }
        if(blueprintBehaviourReference(kind))
        {
            const auto names=behaviours();const auto found=std::find_if(names.begin(),names.end(),[&](const std::string& n){return canAttach(g.owner,n)&&(functionTarget.empty()||functionTarget==n);});
            if(found==names.end()){error="No Behaviour available in this module.";return false;}value=*found;
        }
        if(blueprintNamedCall(kind))
        {
            // Choose the first valid target, not merely the first function in the list.
            bool valid=false;
            for(const auto& fn:graphs)
            {
                if(fn.kind!="function"||fn.collapsed||(kind=="call:library"?libraryFunction(fn.name):function(g.owner,fn.name))!=&fn||&fn==&g||(!functionTarget.empty()&&fn.name!=functionTarget)||
                    (kind=="call:expression"&&(fn.inlineMacro||fn.sharedLibrary||fn.returnType=="void"||!fn.dataRole.empty()))||
                    (kind!="call:function"&&kind!="call:expression"&&kind!="call:library"&&(fn.sharedLibrary||fn.inlineMacro||fn.returnType!="void"))||((kind=="async:start")!=(fn.dataRole=="coroutine")))continue;
                value=fn.name;g.nodes.push_back({id,kind,value,x,y});
                valid=functions(error);g.nodes.pop_back();if(valid)break;
            }
            if(!valid){error="No nonrecursive function target. Create another function first.";return false;}
        }
        Node added{id,kind,value,x,y};added.displayName=nodeDisplayName(graph,added);record(graph);g.nodes.push_back(std::move(added));error.clear();return true;
    }
    bool BlueprintDocument::addConnectedNode(size_t graph,size_t from,const std::string& output,const std::string& kind,float x,float y,std::string& error)
    {return placeContextNode(graph,from,output,true,kind,"","",x,y,error);}
    bool BlueprintDocument::canCallFunction(size_t graph,const std::string& target) const
    {
        if(graph>=graphs.size())return false;
        const auto& caller=graphs[graph];
        const auto* first=function(caller.owner,target);
        if(!first)return false;
        const auto owners=widgetGraphAssets();
        const auto callerClass=widgetScriptClass(owners[graph]),targetClass=widgetScriptClass(owners[static_cast<size_t>(first-graphs.data())]);
        if(callerClass!=targetClass&&(!callerClass.empty()||!targetClass.empty()))return false;
        if(first->widgetPrivate&&widgetGraphAssets()[graph]!=first->widgetAsset)return false;
        std::vector<const Graph*> work{first},seen;
        while(!work.empty())
        {
            const auto* g=work.back();work.pop_back();
            if(g==&caller||(caller.kind=="function"&&g->name==caller.name))return false;
            if(std::find(seen.begin(),seen.end(),g)!=seen.end())continue;
            seen.push_back(g);
            for(const auto& n:g->nodes)if(blueprintInvokesFunction(n.kind))
            {const auto* child=n.kind=="call:library"?libraryFunction(n.ref):function(caller.owner,n.ref);if(child)work.push_back(child);}
        }
        return true;
    }
    bool BlueprintDocument::promotePin(size_t graph,size_t node,const std::string& pin,bool output,const std::string& variable,std::string& error)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()||!identifier(variable)){error="Choose a valid variable name.";return false;}
        const auto& g=graphs[graph];BlueprintNodeSpec spec;
        if(!nodeSpec(g,g.nodes[node],spec)){error="Unknown node.";return false;}
        const auto* p=findPin(output?spec.outputs:spec.inputs,pin);
        if(!p||!blueprintVariableType(p->type)||!blueprintArrayElement(p->type).empty()){error="This pin cannot be promoted.";return false;}
        std::vector<BlueprintPin> vars;if(!variables(vars,error,g.owner))return false;
        if(std::any_of(vars.begin(),vars.end(),[&](const BlueprintPin& v){return v.name==variable;})){error="Choose a new variable name.";return false;}
        if(!output&&std::any_of(g.links.begin(),g.links.end(),[&](const Link& l){return l.to==node&&l.input==pin;})){error="Disconnect the input before promoting it.";return false;}
        size_t executionSource=node;std::string executionPin="then";
        if(output&&!findPin(spec.outputs,"then"))
        {
            // A pure output can be captured before its one directly connected action.
            // Refuse ambiguous branches or several consumers rather than invent an execution order.
            size_t consumer=static_cast<size_t>(-1);for(const auto& l:g.links)if(l.from==node&&l.output==pin){if(consumer!=static_cast<size_t>(-1)&&consumer!=l.to){error="Pure value has multiple consumers. Use an explicit Set node.";return false;}consumer=l.to;}
            const auto before=std::find_if(g.links.begin(),g.links.end(),[&](const Link& l){return l.to==consumer&&l.input=="in";});
            if(before==g.links.end()){error="Connect the pure value to one executed action first.";return false;}
            executionSource=before->from;executionPin=before->output;
        }
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        std::string declaration="field "+variable+":"+p->type;
        if(!output&&blueprintInputLiteralType(p->type))
        {
            const auto custom=std::find_if(g.nodes[node].values.begin(),g.nodes[node].values.end(),[&](const InputValue& v){return v.pin==pin;});
            std::string initial;
            if(custom!=g.nodes[node].values.end())initial=custom->value;
            else if(const auto* fallback=findPin(spec.defaults,pin)){initial=fallback->type;const auto prefix=p->type+"(";if(initial.rfind(prefix,0)==0&&initial.ends_with(")"))initial=initial.substr(prefix.size(),initial.size()-prefix.size()-1);if(p->type=="string"&&initial.size()>=2&&initial.front()=='"'&&initial.back()=='"')initial=initial.substr(1,initial.size()-2);}
            if(inputLiteral(p->type,initial))declaration+="="+initial;
        }
        if(!staged.editVariableDeclaration(g.owner,declaration,error)||!staged.addVariableNode(graph,variable,false,output,g.nodes[node].x+(output?300.f:-300.f),g.nodes[node].y+80.f,error))return false;
        auto& next=staged.graphs[graph];const auto added=next.nodes.size()-1;
        if(output)
        {
            std::vector<Link> continuation;for(const auto& l:next.links)if(l.from==executionSource&&l.output==executionPin)continuation.push_back(l);
            if(continuation.size()>1){error="Ambiguous execution continuation.";return false;}
            staged.disconnect(graph,executionSource,executionPin,true);
            if(!staged.connect(graph,node,pin,added,"value",error)||!staged.connect(graph,executionSource,executionPin,added,"in",error))return false;
            for(const auto& l:continuation)if(!staged.connect(graph,added,"then",l.to,l.input,error))return false;
        }
        else if(!staged.connect(graph,added,"value",node,pin,error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::canAutoConvertPin(size_t graph,size_t from,const std::string& output,const std::string& toType) const
    {
        if(graph>=graphs.size()||from>=graphs[graph].nodes.size())return false;
        const auto& g=graphs[graph];const auto& node=g.nodes[from];BlueprintNodeSpec spec;
        if(!nodeSpec(g,node,spec))return false;
        const auto* pin=findPin(spec.outputs,output);if(!pin)return false;
        const auto& type=pin->type;
        if(type==toType||blueprintLosslessConversion(type,toType)||classAssignable(type,toType))return true;
        // These numeric conversions are only automatic for literal values proven exact.
        // An explicit cast node remains visible and editable if the literal is later changed.
        if(node.kind!="literal:"+type||!literal(node.kind,node.ref))return false;
        if(type!="int"&&type!="uint"&&type!="double"&&type!="float")return false;
        double n=std::strtod(node.ref.c_str(),nullptr);if(type=="float")n=static_cast<float>(n);
        if(toType=="float")return std::abs(n)<=3.402823466e38&&static_cast<double>(static_cast<float>(n))==n;
        if(toType=="int")return std::floor(n)==n&&n>=-2147483648.0&&n<=2147483647.0;
        if(toType=="uint")return std::floor(n)==n&&n>=0&&n<=4294967295.0;
        return false;
    }
    bool BlueprintDocument::connectCompatible(size_t graph,size_t from,const std::string& output,size_t to,const std::string& input,std::string& error)
    {
        if(graph>=graphs.size()||from>=graphs[graph].nodes.size()||to>=graphs[graph].nodes.size())
        {error="Invalid connection endpoints.";return false;}
        const auto& g=graphs[graph];BlueprintNodeSpec a,b;
        if(!nodeSpec(g,g.nodes[from],a)||!nodeSpec(g,g.nodes[to],b)){error="Unknown node.";return false;}
        const auto* out=findPin(a.outputs,output);const auto* in=findPin(b.inputs,input);
        if(!out||!in){error="Unknown pin.";return false;}
        if(out->type==in->type||arrayBorrow(out->type,in->type)||classAssignable(out->type,in->type))return connect(graph,from,output,to,input,error);
        if(!canAutoConvertPin(graph,from,output,in->type)){error="Pins need matching types or an explicit conversion.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_nextId=m_nextId;
        const float x=(g.nodes[from].x+g.nodes[to].x)*0.5f,y=(g.nodes[from].y+g.nodes[to].y)*0.5f+100.f;
        if(!staged.addNode(graph,"cast:"+out->type+":"+in->type,x,y,error))return false;
        const auto cast=staged.graphs[graph].nodes.size()-1;
        if(!staged.connect(graph,from,output,cast,"a",error)||!staged.connect(graph,cast,"result",to,input,error))return false;
        record(graph);graphs[graph]=std::move(staged.graphs[graph]);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::placeContextNode(size_t graph,size_t existing,const std::string& pin,bool output,const std::string& kind,const std::string& reference,const std::string& otherPin,float x,float y,std::string& error)
    {
        if(graph>=graphs.size()||(existing!=static_cast<size_t>(-1)&&existing>=graphs[graph].nodes.size())){error="Invalid source pin.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_nextId=m_nextId;
        if(!reference.empty()&&(globalKind(kind)||variableKind(kind)||typedVariable(kind)))
        {
            if(!staged.addVariableNode(graph,reference,globalKind(kind)||typedGlobal(kind),kind.find(":set:")!=std::string::npos||kind.ends_with(":set"),x,y,error))return false;
            if(staged.graphs[graph].nodes.back().kind!=kind){error="Variable type changed.";return false;}
        }
        else if(!staged.addNode(graph,kind,x,y,error,(blueprintNamedCall(kind)||blueprintBehaviourReference(kind)||typeNode(kind))?reference:""))return false;
        const auto added=staged.graphs[graph].nodes.size()-1;
        if(existing!=static_cast<size_t>(-1))
        {
            BlueprintNodeSpec sourceSpec,targetSpec;
            if(!staged.nodeSpec(staged.graphs[graph],staged.graphs[graph].nodes[existing],sourceSpec)||
               !staged.nodeSpec(staged.graphs[graph],staged.graphs[graph].nodes[added],targetSpec)){error="Invalid node.";return false;}
            const auto* endpoint=findPin(output?sourceSpec.outputs:sourceSpec.inputs,pin);
            if(!endpoint){error="Invalid source pin.";return false;}
            const auto& candidates=output?targetSpec.inputs:targetSpec.outputs;
            const BlueprintPin* match=nullptr;
            for(const auto& candidate:candidates)if((otherPin.empty()||otherPin==candidate.name)&&candidate.type==endpoint->type){match=&candidate;break;}
            if(!match)for(const auto& candidate:candidates)if((otherPin.empty()||otherPin==candidate.name)&&
                (output?staged.canAutoConvertPin(graph,existing,pin,candidate.type):(blueprintLosslessConversion(candidate.type,endpoint->type)||staged.classAssignable(candidate.type,endpoint->type)))){match=&candidate;break;}
            if(!match){error="No compatible pin on this node.";return false;}
            if(!(output?staged.connectCompatible(graph,existing,pin,added,match->name,error):staged.connectCompatible(graph,added,match->name,existing,pin,error)))return false;
        }
        record(graph);graphs[graph]=std::move(staged.graphs[graph]);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::editWidgetVariable(const std::string& id,const std::string& command,std::string& error)
    {
        auto assets=m_visualAssets;
        for(auto& asset:assets)if(asset.id==id&&asset.kind=="widget")
        {
            const bool remove=!command.empty()&&command.front()=='-';
            const auto colon=command.find(':');const auto arrow=command.find('>');
            if(!remove&&colon==std::string::npos){error="Use name:type or name:type=value.";return false;}
            const auto old=remove?command.substr(1):command.substr(0,arrow<colon?arrow:colon);
            Field next;
            if(!remove)
            {
                next.name=arrow<colon?command.substr(arrow+1,colon-arrow-1):old;
                const auto equals=command.find('=',colon+1);
                next.type=command.substr(colon+1,equals==std::string::npos?equals:equals-colon-1);
                next.initialized=equals!=std::string::npos;if(next.initialized)next.value=command.substr(equals+1);
                if(!validWidgetField(next)){error="Use a valid name and int, float, bool or string default.";return false;}
            }
            auto& fields=asset.widgetFields;
            auto at=std::find_if(fields.begin(),fields.end(),[&](const Field& field){return field.name==old;});
            if(remove&&at==fields.end()){error="Unknown widget variable.";return false;}
            if(!remove&&std::any_of(fields.begin(),fields.end(),[&](const Field& field){return field.name==next.name&&field.name!=old;}))
            {error="Widget variable name already exists.";return false;}
            const auto owners=widgetGraphAssets();
            if(at!=fields.end()&&(remove||old!=next.name||at->type!=next.type))
                for(size_t i=0;i<graphs.size();++i)if(owners[i]==id)for(const auto& n:graphs[i].nodes)
                    if(n.kind.rfind("api:Widget:getLocal",0)==0||n.kind.rfind("api:Widget:setLocal",0)==0)
                        for(const auto& v:n.values)if(v.pin=="name"&&v.value==old)
                        {error="Remove references to this widget variable before changing its name or type.";return false;}
            if(remove)fields.erase(at);else if(at==fields.end())fields.push_back(next);else *at=next;
            return replaceVisualAssets(assets,error);
        }
        error="Select a widget asset.";return false;
    }
    bool BlueprintDocument::addWidgetVariableNode(size_t graph,const std::string& variableName,bool setter,float x,float y,std::string& error)
    {
        if(graph>=graphs.size()){error="Select a widget graph.";return false;}
        const auto* asset=visualAsset(widgetGraphAssets()[graph]);
        if(!asset){error="Select a widget graph.";return false;}
        const auto at=std::find_if(asset->widgetFields.begin(),asset->widgetFields.end(),[&](const Field& f){return f.name==variableName;});
        if(at==asset->widgetFields.end()){error="Unknown widget variable.";return false;}
        const auto field=*at;
        const std::string suffix=field.type=="int"?"Int":field.type=="float"?"Float":field.type=="bool"?"Bool":"Text";
        const auto kind=std::string("api:Widget:")+(setter?"setLocal":"getLocal")+suffix+":Widget@,string,"+field.type;
        BlueprintDocument staged;staged.graphs=graphs;staged.m_visualAssets=m_visualAssets;staged.m_nextId=m_nextId;
        const auto& g=staged.graphs[graph];
        const auto widget=std::find_if(g.parameters.begin(),g.parameters.end(),[](const BlueprintPin& p){return p.name=="widget"&&p.type=="Widget@";});
        size_t root=static_cast<size_t>(-1);
        if(widget!=g.parameters.end())
        {
            root=g.nodes.size();
            if(!staged.addNode(graph,"api:Widget:get_widgetInstance:Widget@",x-270,y+85,error)||
                !staged.connect(graph,0,"arg_widget",root,"target",error))return false;
        }
        const auto node=g.nodes.size();
        if(!staged.addNode(graph,kind,x,y,error)||!staged.setInputValue(graph,node,"name",field.name,error))return false;
        if(!setter&&!staged.setInputValue(graph,node,"fallback",field.initialized?field.value:field.type=="bool"?"false":field.type=="string"?"":"0",error))return false;
        if(root!=static_cast<size_t>(-1)&&!staged.connect(graph,root,"result",node,"target",error))return false;
        staged.graphs[graph].nodes[node].displayName=std::string(setter?"Set ":"Get ")+field.name;
        record(graph);graphs[graph]=std::move(staged.graphs[graph]);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::addVariableNode(size_t graph,const std::string& variableName,bool global,bool setter,float x,float y,std::string& error)
    {
        if(graph>=graphs.size()||!identifier(variableName)||!coordinate(x)||!coordinate(y)||graphs[graph].nodes.size()>=kMaxNodes)
        {error="Cannot place variable node.";return false;}
        auto& g=graphs[graph];std::string type;
        if(global)
        {
            for(const auto& f:moduleGlobals(g.owner))if(f.name==variableName){type=f.type;break;}
        }
        else
        {
            std::vector<BlueprintPin> vars;if(!variables(vars,error,g.owner))return false;
            for(const auto& f:vars)if(f.name==variableName){type=f.type;break;}
        }
        if(setter&&!blueprintArrayElement(type).empty()){error="Use array element operations rather than whole-array assignment.";return false;}
        const auto kind=(customTypeName(type)||customArrayType(type)||classTypeName(type)||type=="Thread@"||type=="Channel@"||type=="Samples@"||type=="AudioStream@"||type=="Voice"||type=="Sound@"||type=="Curve@"||type=="Batch@"||type=="Packed@"||type=="Zip@"||type=="Font@"||type=="Texture@"||type=="Model@")?std::string(global?"typed:global:":"typed:field:")+(setter?"set":"get"):std::string(global?"global:":"var:")+(setter?"set:":"get:")+type;
        if(type.empty()||!blueprintSpec(kind)||!context(g.name,kind,g.owner)){error="Variable is not available in this graph.";return false;}
        std::string id;do{id="n"+std::to_string(++m_nextId);}while(std::any_of(g.nodes.begin(),g.nodes.end(),[&](const Node& n){return n.id==id;}));
        Node added{id,kind,variableName,x,y};added.displayName=nodeDisplayName(graph,added);record(graph);g.nodes.push_back(std::move(added));error.clear();return true;
    }
    bool BlueprintDocument::deleteNode(size_t graph,size_t node,std::string& error)
    {return deleteNodes(graph,{node},error);}
    bool BlueprintDocument::deleteNodes(size_t graph,const std::vector<size_t>& nodes,std::string& error)
    {
        if(graph>=graphs.size()||nodes.empty()){error="Select a node to delete.";return false;}
        auto& g=graphs[graph];std::vector<bool> removed(g.nodes.size(),false);
        for(const auto node:nodes)
        {
            if(node>=g.nodes.size()||g.nodes[node].kind=="entry"){error="The event entry cannot be deleted.";return false;}
            removed[node]=true;
        }
        std::vector<size_t> remap(g.nodes.size());size_t next=0;
        for(size_t n=0;n<g.nodes.size();++n)if(!removed[n])remap[n]=next++;
        record(graph);
        for(auto& comment:g.comments)comment.members.erase(std::remove_if(comment.members.begin(),comment.members.end(),[&](const std::string& id){for(size_t n=0;n<g.nodes.size();++n)if(removed[n]&&g.nodes[n].id==id)return true;return false;}),comment.members.end());
        g.comments.erase(std::remove_if(g.comments.begin(),g.comments.end(),[](const Comment& item){return item.members.empty();}),g.comments.end());
        g.links.erase(std::remove_if(g.links.begin(),g.links.end(),[&](const Link& l){return removed[l.from]||removed[l.to];}),g.links.end());
        for(auto& l:g.links){l.from=remap[l.from];l.to=remap[l.to];}
        for(size_t n=g.nodes.size();n>0;--n)if(removed[n-1])g.nodes.erase(g.nodes.begin()+static_cast<std::ptrdiff_t>(n-1));
        error.clear();return true;
    }
    // Match the scene viewport's editable terrain envelope. Finite squares
    // have already been rounded by studioScriptObjects to the native grid.
    static bool terrainAuthoringContains(const StudioScriptObject& site,float x,float z)
    {
        const float half=site.endless?std::min(99999.f,30000.f*site.spacing):static_cast<float>(site.squares)*site.spacing*0.5f;
        return std::isfinite(x)&&std::isfinite(z)&&std::abs(x)<=half&&std::abs(z)<=half;
    }
    bool BlueprintDocument::editTerrainGenerator(size_t graph,size_t terrain,const std::string& pin,const std::string& value,std::string& error)
    {
        if(graph>=graphs.size()||terrain>=graphs[graph].nodes.size()||!studioSeededTerrain(graphs[graph].nodes[terrain].kind))
        {error="Select a seeded terrain generator.";return false;}
        if(pin!="seed"&&pin!="squares"&&pin!="spacing"&&pin!="height"&&pin!="roughness"&&pin!="reach"&&pin!="island")
        {error="Unknown terrain property.";return false;}
        const auto sites=studioScriptObjects(*this,graphs[graph].owner);
        if(std::count_if(sites.begin(),sites.end(),[](const StudioScriptObject& s){return s.terrain;})!=1||
            std::none_of(sites.begin(),sites.end(),[&](const StudioScriptObject& s){return s.terrain&&s.graph==graph&&s.node==terrain;}))
        {error="Select one literal terrain generator.";return false;}
        if(std::any_of(graphs[graph].links.begin(),graphs[graph].links.end(),[&](const Link& l){return l.to==terrain&&l.input==pin;}))
        {error="This property is wired; edit its source graph.";return false;}
        BlueprintDocument staged;staged.graphs=graphs;staged.name=name;staged.assetRoot=assetRoot;staged.manifests=manifests;
        if(!staged.setInputValue(graph,terrain,pin,value,error))return false;
        const auto changed=studioScriptObjects(staged,graphs[graph].owner);
        const auto generator=std::find_if(changed.begin(),changed.end(),[&](const StudioScriptObject& s){return s.terrain&&s.graph==graph&&s.node==terrain;});
        if(generator==changed.end())
        {error="Terrain property is outside the supported generator range.";return false;}
        // Never silently discard or strand persistent literal brush edits.
        std::vector<StudioTerrainBrush> brushes;size_t last=0;
        if((pin=="squares"||pin=="spacing")&&studioTerrainBrushes(graphs[graph],terrain,brushes,last)&&
            std::any_of(brushes.begin(),brushes.end(),[&](const StudioTerrainBrush& b){return !terrainAuthoringContains(*generator,b.x,b.z);}))
        {error="Terrain size would leave existing brush strokes outside the terrain; edit the strokes first.";return false;}
        record(graph);graphs[graph]=std::move(staged.graphs[graph]);error.clear();return true;
    }
    bool BlueprintDocument::appendTerrainBrush(size_t graph,size_t terrain,unsigned mode,float x,float z,float radius,float amount,const std::string& color,std::string& error)
    {return appendTerrainStroke(graph,terrain,mode,{{x,z}},radius,amount,color,error);}
    bool BlueprintDocument::appendTerrainStroke(size_t graph,size_t terrain,unsigned mode,const std::vector<Point>& points,float radius,float amount,const std::string& color,std::string& error)
    {
        if(graph>=graphs.size()||mode<1||mode>3||points.empty()||points.size()>64||!std::isfinite(radius)||!std::isfinite(amount)||
            std::any_of(points.begin(),points.end(),[](const Point& p){return !std::isfinite(p.x)||!std::isfinite(p.y);}))
        {error="Invalid terrain brush.";return false;}
        const auto sites=studioScriptObjects(*this,graphs[graph].owner);
        if(std::count_if(sites.begin(),sites.end(),[](const StudioScriptObject& s){return s.terrain||s.callbackTerrain;})!=1||
            std::none_of(sites.begin(),sites.end(),[&](const StudioScriptObject& s){return studioEditableTerrain(s)&&s.graph==graph&&s.node==terrain;}))
        {error="Select one eligible literal terrain generator.";return false;}
        const auto generator=std::find_if(sites.begin(),sites.end(),[&](const StudioScriptObject& s){return studioEditableTerrain(s)&&s.graph==graph&&s.node==terrain;});
        if(generator==sites.end()||std::any_of(points.begin(),points.end(),[&](const Point& p){return !terrainAuthoringContains(*generator,p.x,p.y);}))
        {error="Brush is outside the terrain.";return false;}
        std::vector<StudioTerrainBrush> brushes;size_t last=0;
        if(!studioTerrainBrushes(graphs[graph],terrain,brushes,last)||brushes.size()+points.size()>512)
        {error="Terrain has dynamic or unsupported edits, or reached 512 brushes.";return false;}
        BlueprintDocument staged;staged.graphs=graphs;staged.name=name;staged.assetRoot=assetRoot;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_nextId=m_nextId;
        auto& g=staged.graphs[graph];
        for(const auto& point:points)
        {
        const auto node=g.nodes.size();
        const auto continuation=std::find_if(g.links.begin(),g.links.end(),[&](const Link& l){return l.from==last&&l.output=="then";});
        size_t next=g.nodes.size();std::string input;
        if(continuation!=g.links.end()){next=continuation->to;input=continuation->input;g.links.erase(continuation);}
        const char* kinds[]={"","api:Space:Space::raise:float,float,float,float","api:Space:Space::smooth:float,float,float,float","api:Space:Space::paint:float,float,float,Color,float"};
        const auto number=[](float value){char text[48];std::snprintf(text,sizeof(text),"%.9g",static_cast<double>(value));return std::string(text);};
        const float nx=std::min(100000.f,g.nodes[last].x+260.f),ny=g.nodes[last].y;
        if(!staged.addNode(graph,kinds[mode],nx,ny,error)||
            !staged.setInputValue(graph,node,"x",number(point.x),error)||!staged.setInputValue(graph,node,"z",number(point.y),error)||
            !staged.setInputValue(graph,node,"radius",number(radius),error)||!staged.setInputValue(graph,node,mode==1?"by":"amount",number(amount),error)||
            (mode==3&&!staged.setInputValue(graph,node,"color",color,error))||!staged.connect(graph,last,"then",node,"in",error)||
            (next<node&&!staged.connect(graph,node,"then",next,input,error)))return false;
        if(!studioTerrainBrushes(g,terrain,brushes,last)){error="Brush is outside the supported terrain editing range.";return false;}
        g.nodes[node].displayName=mode==1?(amount<0?"Terrain lower":"Terrain raise"):mode==2?"Terrain smooth":"Terrain paint";
        }
        record(graph);graphs[graph]=std::move(g);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::connect(size_t graph,size_t from,const std::string& output,size_t to,const std::string& input,std::string& error)
    {
        if(graph>=graphs.size()||graphs[graph].links.size()>=kMaxLinks){error="Graph link limit reached.";return false;}
        auto& g=graphs[graph];if(!validWire(*this,g,from,output,to,input,error))return false;
        record(graph);g.links.push_back({from,to,output,input});error.clear();return true;
    }
    bool BlueprintDocument::disconnect(size_t graph,size_t node,const std::string& pin,bool output)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size())return false;
        auto& g=graphs[graph];
        const auto match=[&](const Link& l){return output?l.from==node&&l.output==pin:l.to==node&&l.input==pin;};
        if(std::none_of(g.links.begin(),g.links.end(),match))return false;
        record(graph);g.links.erase(std::remove_if(g.links.begin(),g.links.end(),match),g.links.end());return true;
    }
    bool BlueprintDocument::toggleWatch(size_t graph,size_t node)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size())return false;
        BlueprintNodeSpec spec;const auto& g=graphs[graph];
        if(!nodeSpec(g,g.nodes[node],spec))return false;
        const auto exec=[](const BlueprintPin& p){return p.type=="exec";};
        if(!std::any_of(spec.inputs.begin(),spec.inputs.end(),exec)&&!std::any_of(spec.outputs.begin(),spec.outputs.end(),exec))return false;
        record(graph);graphs[graph].nodes[node].watch=!graphs[graph].nodes[node].watch;return true;
    }
    bool BlueprintDocument::setWatchCondition(size_t graph,size_t node,const std::string& condition,std::string& error)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()||!validBreakpointCondition(condition))
        {error="Use a boolean variable name, !name, or blank.";return false;}
        const auto& g=graphs[graph];BlueprintNodeSpec spec;
        if(!nodeSpec(g,g.nodes[node],spec)){error="Invalid node.";return false;}
        const auto exec=[](const BlueprintPin& p){return p.type=="exec";};
        if(!std::any_of(spec.inputs.begin(),spec.inputs.end(),exec)&&!std::any_of(spec.outputs.begin(),spec.outputs.end(),exec))
        {error="Select an execution node.";return false;}
        record(graph);auto& n=graphs[graph].nodes[node];n.watchCondition=condition;n.watch=true;error.clear();return true;
    }
    bool BlueprintDocument::setLiteral(size_t graph,size_t node,const std::string& value,std::string& error)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()||!literal(graphs[graph].nodes[node].kind,value))
        {error="Invalid value for this literal type.";return false;}
        auto& n=graphs[graph].nodes[node];if(n.ref==value){error.clear();return true;}
        record(graph);n.ref=value;error.clear();return true;
    }
    namespace
    {
        std::string nodeNameIdentity(const BlueprintDocument& doc,size_t graph,const BlueprintDocument::Node& n)
        {
            const auto& g=doc.graphs[graph];
            if(n.kind=="entry")return "entry/"+g.owner+"/"+g.name;
            if(n.kind=="call:function"||n.kind=="call:expression"||n.kind=="call:library"||n.kind=="call:parent"||n.kind=="call:event"||n.kind=="async:start")
            {
                const auto* target=n.kind=="call:library"?doc.libraryFunction(n.ref):n.kind=="call:parent"?doc.function(doc.parentBehaviour(g.owner),g.name):doc.function(g.owner,n.ref);
                if(target)return "function/"+target->owner+"/"+target->name;
            }
            if(n.kind.rfind("global:",0)==0||n.kind.rfind("typed:global:",0)==0)return "global/"+doc.moduleForOwner(g.owner)+"/"+n.kind+"/"+n.ref;
            if(n.kind.rfind("var:",0)==0||n.kind.rfind("typed:",0)==0||n.kind.rfind("capture:",0)==0||n.kind.rfind("local:",0)==0)return "scope/"+g.owner+"/"+(n.kind.rfind("capture:",0)==0||n.kind.rfind("local:",0)==0?g.name:"")+"/"+n.kind+"/"+n.ref;
            return n.kind+"/"+n.ref;
        }
    }
    std::string BlueprintDocument::nodeDisplayName(size_t graph,const Node& node) const
    {
        if(graph>=graphs.size())return node.displayName;
        if(!node.displayName.empty())return node.displayName;
        const auto identity=nodeNameIdentity(*this,graph,node);
        for(size_t i=0;i<graphs.size();++i)for(const auto& other:graphs[i].nodes)
            if(!other.displayName.empty()&&nodeNameIdentity(*this,i,other)==identity)return other.displayName;
        return {};
    }
    bool BlueprintDocument::moveConnection(size_t graph,size_t link,size_t node,const std::string& pin,bool output,std::string& error)
    {
        if(graph>=graphs.size()||link>=graphs[graph].links.size()||node>=graphs[graph].nodes.size()){error="Invalid connection.";return false;}
        const auto old=graphs[graph].links[link];
        if((output&&old.from==node&&old.output==pin)||(!output&&old.to==node&&old.input==pin)){error.clear();return true;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_nextId=m_nextId;
        auto& links=staged.graphs[graph].links;links.erase(links.begin()+static_cast<std::ptrdiff_t>(link));
        if(!staged.connectCompatible(graph,output?node:old.from,output?pin:old.output,output?old.to:node,output?old.input:pin,error))return false;
        record(graph);graphs[graph]=std::move(staged.graphs[graph]);m_nextId=staged.m_nextId;return true;
    }
    bool BlueprintDocument::disconnectNode(size_t graph,size_t node)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size())return false;
        auto& links=graphs[graph].links;const auto match=[&](const Link& l){return l.from==node||l.to==node;};
        if(std::none_of(links.begin(),links.end(),match))return false;
        record(graph);links.erase(std::remove_if(links.begin(),links.end(),match),links.end());return true;
    }
    bool BlueprintDocument::editNodeValues(size_t graph,size_t node,const std::vector<InputValue>& values,const std::string* literalValue,std::string& error,const std::string* displayName,const std::string* comment,const unsigned* colour)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()){error="Unknown node.";return false;}
        if(values.empty()&&!literalValue&&!displayName&&!comment&&!colour){error.clear();return true;}
        if((displayName&&(displayName->size()>96||displayName->find_first_of("\r\n\t")!=std::string::npos||displayName->find('\0')!=std::string::npos))||(comment&&(comment->size()>256||comment->find('\0')!=std::string::npos))||(colour&&*colour>0x1FFFFFFu)){error="Invalid node name, comment or colour.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        if(literalValue&&!staged.setLiteral(graph,node,*literalValue,error))return false;
        for(const auto& value:values)if(!staged.setInputValue(graph,node,value.pin,value.value,error)){error=value.pin+": "+error;return false;}
        if(displayName)
        {
            const auto identity=nodeNameIdentity(staged,graph,staged.graphs[graph].nodes[node]);
            for(size_t i=0;i<staged.graphs.size();++i)for(auto& other:staged.graphs[i].nodes)
                if(nodeNameIdentity(staged,i,other)==identity)other.displayName=*displayName;
        }
        auto& edited=staged.graphs[graph].nodes[node];if(comment)edited.comment=*comment;if(colour)edited.colour=*colour;
        if(displayName){recordGraphList();graphs=std::move(staged.graphs);}
        else {record(graph);graphs[graph]=std::move(staged.graphs[graph]);}
        error.clear();return true;
    }
    bool BlueprintDocument::setInputValue(size_t graph,size_t node,const std::string& pin,const std::string& rawValue,std::string& error)
    {
        std::string value=rawValue;
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()){error="Invalid node.";return false;}
        auto& n=graphs[graph].nodes[node];
        BlueprintNodeSpec spec;
        const auto* input=nodeSpec(graphs[graph],n,spec)?findPin(spec.inputs,pin):nullptr;
        if(n.kind=="camera:sequence"&&pin=="asset"&&!value.empty()){std::vector<BlueprintCameraKey> keys;if(!cameraSequenceKeys(value,keys,error))return false;}
        if(n.kind=="camera:sequence"&&pin=="keys"){std::vector<BlueprintCameraKey> keys;if(!blueprintCameraKeys(value,keys,error))return false;value=blueprintCameraKeyText(keys);}
        if(input&&input->type=="Color"){unsigned rgb;if(blueprintParseRGB(value,rgb))value=blueprintRGBHex(rgb);}
        if(!input||!inputLiteral(input->type,value))
        {error="Invalid value for input "+pin+".";return false;}
        if(n.kind=="actor:spawn-asset"&&pin=="id")
        {
            Node proposed=n;auto prior=std::find_if(proposed.values.begin(),proposed.values.end(),[](const InputValue& v){return v.pin=="id";});
            if(prior==proposed.values.end())proposed.values.push_back({"id",value});else prior->value=value;
            BlueprintNodeSpec changed;if(!nodeSpec(graphs[graph],proposed,changed))return false;
            for(const auto& v:n.values)if(v.pin.rfind("spawn_",0)==0)
            {const auto* p=findPin(changed.inputs,v.pin);if(!p||!inputLiteral(p->type,v.value)){error="Clear incompatible exposed spawn values before changing actor.";return false;}}
            for(const auto& link:graphs[graph].links)if(link.to==node&&link.input.rfind("spawn_",0)==0)
            {
                const auto* before=findPin(spec.inputs,link.input);const auto* after=findPin(changed.inputs,link.input);
                if(!before||!after||before->type!=after->type){error="Disconnect incompatible spawn pins before changing actor.";return false;}
            }
        }
        if(n.kind=="actor:spawn-asset"&&pin=="collisionOverride"&&!value.empty())
        {
            JsonValue checked;
            if(!actorCollision(&checked,value,false,error))return false;
        }
        if(n.kind=="actor:spawn-asset"&&!value.empty()&&(pin=="instanceName"||pin=="rotationOverride"||pin=="sizeOverride"))
        {
            JsonValue checked;
            if(pin=="instanceName"?!actorName(checked,value,error):!actorTransform(checked,pin=="rotationOverride"?"angles":"size",value,error))return false;
        }
        if((n.kind=="data:enum-value"&&pin=="member")||(listenerNode(n.kind)&&pin=="handler"))
        {
            const auto old=n.values;
            auto proposed=std::find_if(n.values.begin(),n.values.end(),[&](const InputValue& v){return v.pin==pin;});
            if(proposed==n.values.end())n.values.push_back({pin,value});else proposed->value=value;
            const bool ok=functions(error);n.values=old;if(!ok)return false;
        }
        const auto it=std::find_if(n.values.begin(),n.values.end(),[&](const InputValue& v){return v.pin==pin;});
        if(it!=n.values.end()&&it->value==value){error.clear();return true;}
        record(graph);
        if(it==n.values.end())n.values.push_back({pin,value});
        else it->value=value;
        error.clear();return true;
    }
    bool blueprintPhysicsJoint(const std::string& kind)
    {
        for(const char* name:{"join","hinge","weld","rope","spring","slider","drag","dragTo","motor","wheel"})
            if(kind.rfind(std::string("api:Scene:Scene::")+name+":",0)==0)return true;
        for(const char* name:{"join","hinge","rope","spring"})
            if(kind.rfind(std::string("api:Space:Space::")+name+":",0)==0)return true;
        return false;
    }
    bool BlueprintDocument::setJointProjection(size_t graph,size_t node,const std::string& pin,
        unsigned plane,float horizontal,float vertical,std::string& error)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()||!blueprintPhysicsJoint(graphs[graph].nodes[node].kind)||
            plane>2||!std::isfinite(horizontal)||!std::isfinite(vertical)||std::abs(horizontal)>1000000.f||std::abs(vertical)>1000000.f)
        {error="Invalid physics joint projection.";return false;}
        const auto& g=graphs[graph];const auto& n=g.nodes[node];BlueprintNodeSpec spec;
        if(!nodeSpec(g,n,spec)){error="Invalid physics joint.";return false;}
        const auto* input=findPin(spec.inputs,pin);
        if(!input||(input->type!="Vec2"&&input->type!="Vec3")||(input->type=="Vec2"&&plane!=0))
        {error="Select a vector pin and valid projection.";return false;}
        if(std::any_of(g.links.begin(),g.links.end(),[&](const Link& l){return l.to==node&&l.input==pin;}))
        {error="Connected vector pins must be edited at their source.";return false;}
        const auto prefix=input->type+"(";std::string value=input->type=="Vec2"?"0,0":"0,0,0";
        for(const auto& def:spec.defaults)if(def.name==pin&&def.type.rfind(prefix,0)==0&&def.type.ends_with(")"))
            value=def.type.substr(prefix.size(),def.type.size()-prefix.size()-1);
        for(const auto& v:n.values)if(v.pin==pin)value=v.value;
        std::vector<std::string> parts;
        if(!blueprintInputComponents(input->type,value,parts)){error="Invalid joint vector.";return false;}
        const unsigned u=plane==2?1:0,v=plane==0?1:2;
        char first[64],second[64];std::snprintf(first,sizeof(first),"%.9g",static_cast<double>(horizontal));
        std::snprintf(second,sizeof(second),"%.9g",static_cast<double>(vertical));parts[u]=first;parts[v]=second;
        std::string combined;for(const auto& part:parts){if(!combined.empty())combined+=",";combined+=part;}
        if(pin=="axis")
        {
            bool nonzero=false;for(const auto& part:parts)if(std::strtod(part.c_str(),nullptr)!=0)nonzero=true;
            if(!nonzero){error="A joint axis cannot be zero.";return false;}
        }
        return setInputValue(graph,node,pin,combined,error);
    }
    bool BlueprintDocument::cubicPoints(size_t graph,size_t node,std::vector<std::string>& points,std::string& error)const
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()||graphs[graph].nodes[node].kind!="curve:cubic")
        {error="Select a Create cubic Bezier curve node.";return false;}
        const auto& g=graphs[graph];const auto& n=g.nodes[node];const auto* spec=blueprintSpec(n.kind);
        std::vector<std::string> result;
        for(const char* pin:{"p0","p1","p2","p3"})
        {
            if(std::any_of(g.links.begin(),g.links.end(),[&](const Link& l){return l.to==node&&l.input==pin;}))
            {error="Visual editing needs four constant points. Disconnect the point wires first.";return false;}
            std::string value;
            for(const auto& d:spec->defaults)if(d.name==pin)value=d.type.substr(5,d.type.size()-6);
            for(const auto& v:n.values)if(v.pin==pin)value=v.value;
            std::vector<std::string> parts;
            if(!blueprintInputComponents("Vec2",value,parts)){error="Invalid curve point.";return false;}
            result.push_back(value);
        }
        points.swap(result);error.clear();return true;
    }
    bool BlueprintDocument::setCubicPoints(size_t graph,size_t node,const std::vector<std::string>& points,std::string& error)
    {
        std::vector<std::string> old;
        if(!cubicPoints(graph,node,old,error))return false;
        if(points.size()!=4){error="A cubic curve has four control points.";return false;}
        for(const auto& v:points){std::vector<std::string> parts;if(!blueprintInputComponents("Vec2",v,parts)){error="Invalid curve point.";return false;}}
        if(old==points){error.clear();return true;}
        auto values=graphs[graph].nodes[node].values;
        for(size_t i=0;i<4;++i)
        {
            const std::string pin="p"+std::to_string(i);
            const auto it=std::find_if(values.begin(),values.end(),[&](const InputValue& v){return v.pin==pin;});
            if(it==values.end())values.push_back({pin,points[i]});else it->value=points[i];
        }
        record(graph);graphs[graph].nodes[node].values.swap(values);error.clear();return true;
    }
    bool BlueprintDocument::clearInputValue(size_t graph,size_t node,const std::string& pin)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size())return false;
        const auto& n=graphs[graph].nodes[node];
        if(n.kind=="actor:spawn-asset"&&pin=="id"&&
            (std::any_of(n.values.begin(),n.values.end(),[](const InputValue& v){return v.pin.rfind("spawn_",0)==0;})||
             std::any_of(graphs[graph].links.begin(),graphs[graph].links.end(),[&](const Link& l){return l.to==node&&l.input.rfind("spawn_",0)==0;})))return false;
        auto& values=graphs[graph].nodes[node].values;
        const auto it=std::find_if(values.begin(),values.end(),[&](const InputValue& v){return v.pin==pin;});
        if(it==values.end())return false;
        record(graph);values.erase(it);return true;
    }
    std::string BlueprintDocument::moduleForOwner(const std::string& owner) const
    {
        if(!behaviourOwner(owner))return owner;
        for(const auto& g:graphs)if(g.owner==owner&&g.name=="start")return g.moduleOwner;
        return "";
    }
    const std::vector<BlueprintDocument::Field>& BlueprintDocument::moduleGlobals(const std::string& owner) const
    {
        static const std::vector<Field> empty;
        const auto owners=screens();
        const auto module=owner.empty()?(owners.size()==1?owners.front():""):moduleForOwner(owner);
        if(module.empty())return empty;
        for(const auto& g:graphs)if(g.owner==module&&g.name=="onEnter")return g.globals;
        return empty;
    }
    bool BlueprintDocument::canAttach(const std::string& owner,const std::string& behaviour) const
    {
        const auto target="behaviour:"+behaviour;
        if(std::none_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==target&&g.name=="start";}))return false;
        const auto scope=moduleForOwner(target);
        return scope.empty()||scope==moduleForOwner(owner);
    }
    bool BlueprintDocument::variables(std::vector<BlueprintPin>& values,std::string& error,const std::string& owner)const
    {
        std::vector<BlueprintPin> result;
        const auto parent=parentBehaviour(owner);
        if(!parent.empty())
        {
            std::unordered_set<std::string> seen;
            for(auto at=owner;!at.empty();at=parentBehaviour(at))
                if(!seen.insert(at).second||seen.size()>16){error="Invalid Behaviour inheritance.";return false;}
            if(!variables(result,error,parent))return false;
        }
        for(const auto& graph:graphs)if(graph.owner==owner&&graph.dataRole!="struct")for(const auto& field:graph.fields)
        {
            const auto inherited=std::find_if(result.begin(),result.end(),[&](const BlueprintPin& p){return p.name==field.name;});
            if(!identifier(field.name)||!blueprintVariableType(field.type)||(inherited!=result.end()&&inherited->type!=field.type))
            {error="Invalid or conflicting declared field: "+field.name;return false;}
            if(inherited==result.end())result.push_back({field.name,field.type});
        }
        for(const auto& graph:graphs)if(graph.owner==owner)for(const auto& node:graph.nodes)
        {
            if(!variableKind(node.kind))continue;
            if(!identifier(node.ref)){error="Invalid variable name in "+graph.name;return false;}
            const auto type=node.kind.substr(8);
            const auto found=std::find_if(result.begin(),result.end(),[&](const BlueprintPin& p){return p.name==node.ref;});
            if(found!=result.end())
            {
                if(found->type!=type){error="Variable "+node.ref+" has conflicting types.";return false;}
            }
            else result.push_back({node.ref,type});
        }
        std::sort(result.begin(),result.end(),[](const BlueprintPin& a,const BlueprintPin& b){return a.name<b.name;});
        values.swap(result);error.clear();return true;
    }
    bool BlueprintDocument::editVariableDeclaration(const std::string& owner,const std::string& command,std::string& error)
    {
        const bool global=command.rfind("global ",0)==0;
        if(!global&&command.rfind("field ",0)!=0){error="Use field or global followed by name:type.";return false;}
        const auto body=command.substr(global?7:6);
        const auto scope=global?moduleForOwner(owner):owner;
        const auto event=behaviourOwner(scope)?"start":"onEnter";
        if(scope.empty()){error="Shared Behaviours have no single module. Select a screen for global variables.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        auto graph=std::find_if(staged.graphs.begin(),staged.graphs.end(),[&](const Graph& g){return g.owner==scope&&g.name==event;});
        if(graph==staged.graphs.end()){error="Unknown declaration owner.";return false;}
        auto& fields=global?graph->globals:graph->fields;
        const bool remove=!body.empty()&&body.front()=='-';
        std::string oldName;Field next;
        if(remove)oldName=body.substr(1);
        else
        {
            const auto colon=body.find(':');
            if(colon==std::string::npos){error="Use name:type, optionally =value.";return false;}
            const auto names=body.substr(0,colon);const auto arrow=names.find('>');
            oldName=arrow==std::string::npos?names:names.substr(0,arrow);
            next.name=arrow==std::string::npos?names:names.substr(arrow+1);
            const auto equals=body.find('=',colon+1);
            next.type=body.substr(colon+1,equals==std::string::npos?equals:equals-colon-1);
            next.initialized=equals!=std::string::npos;
            if(next.initialized)next.value=body.substr(equals+1);
            if(!identifier(next.name)||!blueprintVariableType(next.type)||(!global&&behaviourOwner(scope)&&next.name=="entity")||
                (next.initialized&&!blueprintFieldDefaultValid(next.type,next.value)))
            {error="Invalid variable name, type or typed initial value.";return false;}
        }
        if(!identifier(oldName)){error="Invalid variable name.";return false;}
        auto old=std::find_if(fields.begin(),fields.end(),[&](const Field& f){return f.name==oldName;});
        const auto matches=[&](const Graph& g,const Node& n,const std::string& ref)
        {return (global?staged.moduleForOwner(g.owner)==scope&&(globalKind(n.kind)||typedGlobal(n.kind)):g.owner==scope&&(variableKind(n.kind)||(typedVariable(n.kind)&&!typedGlobal(n.kind))))&&n.ref==ref;};
        bool inheritedField=false;
        if(!global&&!staged.parentBehaviour(scope).empty())
        {
            std::vector<BlueprintPin> inherited;
            if(!staged.variables(inherited,error,staged.parentBehaviour(scope)))return false;
            const auto inheritedPin=std::find_if(inherited.begin(),inherited.end(),[&](const BlueprintPin& p){return p.name==oldName;});
            inheritedField=inheritedPin!=inherited.end();
            if(inheritedField&&!remove&&(oldName!=next.name||inheritedPin->type!=next.type))
            {error="Inherited fields preserve their name and type; only the default may be overridden.";return false;}
        }
        if(!global&&!inheritedField&&(remove||oldName!=next.name||(old!=fields.end()&&old->type!=next.type)))
            for(const auto& g:staged.graphs)
            {
                bool descendant=false;
                for(auto at=staged.parentBehaviour(g.owner);!at.empty();at=staged.parentBehaviour(at))if(at==scope){descendant=true;break;}
                if(descendant&&(std::any_of(g.fields.begin(),g.fields.end(),[&](const Field& field){return field.name==oldName;})||
                    std::any_of(g.nodes.begin(),g.nodes.end(),[&](const Node& node){return (variableKind(node.kind)||(typedVariable(node.kind)&&!typedGlobal(node.kind)))&&node.ref==oldName;})))
                {error="Remove derived field overrides and references before changing this inherited contract.";return false;}
            }
        bool referenced=false;
        for(const auto& g:staged.graphs)for(const auto& n:g.nodes)if(matches(g,n,oldName))
        {
            referenced=true;
            if((remove&&!inheritedField)||(!remove&&(typedVariable(n.kind)?(old==fields.end()||old->type!=next.type):n.kind.substr(global?11:8)!=next.type))){error="Remove or replace variable nodes before deleting or changing its type.";return false;}
        }
        if(remove)
        {
            if(old==fields.end()){error="No explicit declaration with that name.";return false;}
            fields.erase(old);
        }
        else
        {
            if(oldName!=next.name)
            {
                if(old==fields.end()&&!referenced){error="Unknown declaration to rename.";return false;}
                if(std::any_of(fields.begin(),fields.end(),[&](const Field& f){return f.name==next.name;}))
                {error="Destination variable already exists.";return false;}
                for(const auto& g:staged.graphs)for(const auto& n:g.nodes)if(matches(g,n,next.name))
                {error="Destination variable already has nodes.";return false;}
                for(auto& g:staged.graphs)for(auto& n:g.nodes)if(matches(g,n,oldName))n.ref=next.name;
            }
            if(old==fields.end())
            {
                if(fields.size()>=256){error="Declaration limit reached.";return false;}
                fields.push_back(std::move(next));
            }
            else {next.exposed=old->exposed;*old=std::move(next);}
        }
        std::string checked;
        if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);error.clear();return true;
    }
    bool BlueprintDocument::setReference(size_t graph,size_t node,const std::string& value,std::string& error)
    {
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size()||
            (!variableKind(graphs[graph].nodes[node].kind)&&!globalKind(graphs[graph].nodes[node].kind)&&graphs[graph].nodes[node].kind.rfind("capture:",0)!=0&&!blueprintNamedCall(graphs[graph].nodes[node].kind)&&!blueprintBehaviourReference(graphs[graph].nodes[node].kind)&&!typeNode(graphs[graph].nodes[node].kind)&&!typedVariable(graphs[graph].nodes[node].kind))||!identifier(value))
        {error="Use a variable name containing letters, digits and underscores.";return false;}
        auto& n=graphs[graph].nodes[node];
        if(n.ref==value){error.clear();return true;}
        if(globalKind(n.kind))
        {
            const auto& globals=moduleGlobals(graphs[graph].owner);
            if(std::none_of(globals.begin(),globals.end(),[&](const Field& f){return f.name==value&&f.type==n.kind.substr(11);}))
            {error="Unknown or incompatible module variable.";return false;}
            record(graph);n.ref=value;error.clear();return true;
        }
        if(n.kind.rfind("capture:",0)==0){record(graph);n.ref=value;error.clear();return true;}
        if(blueprintBehaviourReference(n.kind))
        {
            if(!canAttach(graphs[graph].owner,value)){error="Unknown or out-of-scope Behaviour "+value;return false;}
            record(graph);n.ref=value;error.clear();return true;
        }
        if(blueprintNamedCall(n.kind)||typeNode(n.kind)||typedVariable(n.kind))
        {
            const std::string previous=n.ref;n.ref=value;
            std::string checked;
            const bool valid=functions(error)&&serialize(checked,error);n.ref=previous;if(!valid)return false;
            record(graph);n.ref=value;error.clear();return true;
        }
        const auto type=n.kind.substr(8);
        for(const auto& g:graphs)if(g.owner==graphs[graph].owner&&g.dataRole!="struct")for(const auto& f:g.fields)
            if(f.name==value&&f.type!=type){error="Declared variable has a different type.";return false;}
        for(const auto& g:graphs)if(g.owner==graphs[graph].owner)for(const auto& other:g.nodes)
            if(&other!=&n&&variableKind(other.kind)&&other.ref==value&&other.kind.substr(8)!=type)
            {error="Variable name already has a different type.";return false;}
        record(graph);n.ref=value;error.clear();return true;
    }
    bool BlueprintDocument::functions(std::string& error) const
    {
        if(!validateIndependentWidgets(error))return false;
        std::unordered_set<std::string> dataNames,objectMethods,methodGraphs;
        for(const auto& g:graphs)
        {
            if(!g.objectType.empty()||!g.objectMethod.empty())
            {
                const auto* decl=dataType(g.objectType);
                if(!decl||decl->dataRole!="struct"||g.kind!="function"||behaviourOwner(g.owner)||
                    !identifier(g.objectMethod)||!g.dataRole.empty()||g.sharedLibrary||g.inlineMacro||g.collapsed||
                    (g.objectMethod=="constructor"&&g.returnType!="void")||
                    !objectMethods.insert(g.objectType+"/"+g.objectMethod).second||!methodGraphs.insert(g.name).second)
                {error="Invalid, duplicate or overloaded object method.";return false;}
                for(const auto& n:g.nodes)
                {
                    const auto& k=n.kind;
                    if(variableKind(k)||(typedVariable(k)&&!typedGlobal(k))||blueprintNamedCall(k)||k=="call:parent"||
                        k.rfind("event:",0)==0||k.rfind("time:",0)==0||k.rfind("camera:",0)==0||
                        k.rfind("level:",0)==0||k.rfind("flow:do-",0)==0||k=="flow:flip-flop"||k=="flow:multi-gate"||k=="flow:controlled-gate"||k=="flow:cooldown")
                    {error="Object methods cannot access Screen instance state: "+k;return false;}
                }
            }
            if(g.collapsed&&(g.kind!="function"||g.inlineMacro||g.sharedLibrary||!g.dataRole.empty())){error="Invalid private collapsed graph.";return false;}
            if(g.dataRole=="coroutine"&&(behaviourOwner(g.owner)||g.returnType!="void"||!g.parameters.empty()||g.inlineMacro||g.sharedLibrary||g.name=="Construction")){error="Coroutines must be local screen void() graphs.";return false;}
            if(g.dataRole=="event"&&(g.returnType!="void"||g.inlineMacro||g.sharedLibrary||g.name=="Construction")){error="Custom events must be local callable void graphs.";return false;}
            if(g.dataRole=="enum"||g.dataRole=="struct")
            {
                if(behaviourOwner(g.owner)||g.sharedLibrary||g.inlineMacro||g.returnType!="void"||g.parameters.empty()||g.nodes.size()!=1||!dataNames.insert(g.name).second){error="Custom types must be unique nonempty declarations in a screen.";return false;}
                for(const auto& p:g.parameters)if((g.dataRole=="enum"&&p.type!="int")||(g.dataRole=="struct"&&(!signatureType(p.type)||p.type=="Canvas@"||classTypeName(p.type)))){error="Invalid custom type member.";return false;}
            }
        }
        for(const auto& g:graphs)
        {
            for(const auto& n:g.nodes)if((n.kind=="async:wait"||n.kind=="async:next")&&g.dataRole!="coroutine"){error="Wait nodes require a Coroutine graph.";return false;}
            const auto validType=[&](const std::string& type)
            {
                const auto array=blueprintArrayElement(type),object=blueprintObjectTypeName(array.empty()?type:array);
                const auto* decl=object.empty()?nullptr:dataType(object);
                if(!object.empty()&&(!decl||((type.ends_with("@")||(!array.empty()&&array.ends_with("@"))||!array.empty())&&decl->dataRole!="struct")))return false;
                return !classTypeName(type)||(canAttach(g.owner,type.substr(13,type.size()-14))&&(!g.sharedLibrary||moduleForOwner("behaviour:"+type.substr(13,type.size()-14)).empty()));
            };
            if(!validType(g.returnType)){error="Unknown or out-of-scope return type.";return false;}
            for(const auto& p:g.parameters)if(!validType(p.type)){error="Unknown or out-of-scope parameter type.";return false;}
            for(const auto& f:g.fields)
            {
                if(!validType(f.type)){error="Unknown or out-of-scope field type.";return false;}
                if(g.dataRole=="struct"&&std::none_of(g.parameters.begin(),g.parameters.end(),[&](const BlueprintPin& p){return p.name==f.name&&p.type==f.type;}))
                {error="Object default must match a declared member.";return false;}
            }
            for(const auto& f:g.globals)if(!validType(f.type)){error="Unknown or out-of-scope global type.";return false;}
        }
        std::vector<unsigned> typeState(graphs.size(),0);
        const auto visitType=[&](auto&& self,const Graph& g)->bool
        {
            const auto index=static_cast<size_t>(&g-graphs.data());
            if(typeState[index]==1){error="Recursive structure declarations are not supported.";return false;}
            if(typeState[index]==2)return true;
            typeState[index]=1;
            if(g.dataRole=="struct")for(const auto& p:g.parameters)if(customTypeName(p.type)&&!p.type.ends_with("@"))
            {const auto* dep=dataType(blueprintObjectTypeName(p.type));if(!dep||!self(self,*dep))return false;}
            typeState[index]=2;return true;
        };
        for(const auto& g:graphs)if((g.dataRole=="struct"||g.dataRole=="enum")&&!visitType(visitType,g))return false;
        for(const auto& g:graphs)for(const auto& n:g.nodes)
        {
            if(n.kind=="data:enum-value")for(const auto& v:n.values)if(v.pin=="member")
            {const auto* decl=dataType(n.ref);if(!decl||std::none_of(decl->parameters.begin(),decl->parameters.end(),[&](const BlueprintPin& p){return p.name==v.value;})){error="Unknown enum member: "+v.value;return false;}}
            if(listenerNode(n.kind))for(const auto& v:n.values)if(v.pin=="handler")
            {const auto handlers=dispatcherListeners(g.owner,n.ref);if(std::none_of(handlers.begin(),handlers.end(),[&](const Graph* handler){return handler->name==v.value;})){error="Invalid dispatcher listener: "+v.value;return false;}}
        }
        std::unordered_set<std::string> libraryNames;
        for(const auto& g:graphs)if(g.sharedLibrary)
        {
            if(g.kind!="function"||behaviourOwner(g.owner)||g.name=="Construction"||!libraryNames.insert(g.name).second)
            {error="Shared library names must be unique across the project.";return false;}
            for(const auto& n:g.nodes)
            {
                const auto* spec=blueprintSpec(n.kind);
                const bool portable=n.kind=="api:Input:Input::key:string"||n.kind=="api:Input:Input::padButton:uint,uint"||n.kind=="entry"||n.kind=="return:function"||n.kind=="call:library"||n.kind=="branch"||n.kind=="sequence"||n.kind=="repeat"||n.kind.rfind("literal:",0)==0||n.kind.rfind("capture:",0)==0||n.kind.rfind("local:set:",0)==0||n.kind.rfind("make:",0)==0||typeNode(n.kind)||(spec&&!spec->operation.empty());
                if(!portable){error="Shared library "+g.name+" contains a non-portable node: "+n.kind;return false;}
            }
        }
        const bool scopedAccess=std::any_of(graphs.begin(),graphs.end(),[](const Graph& g){return g.widgetPrivate;});
        const auto widgetOwners=scopedAccess?widgetGraphAssets():std::vector<std::string>{};
        if(scopedAccess)for(const auto& g:graphs)if(g.widgetPrivate&&(g.widgetAsset.empty()||g.sharedLibrary||g.kind!="function"||!g.dataRole.empty()||!g.objectType.empty()))
        {error="Private widget functions must be ordinary local widget graphs.";return false;}
        std::vector<std::vector<size_t>> calls(graphs.size());
        std::vector<unsigned> collapsedUses(graphs.size(),0);
        for(size_t i=0;i<graphs.size();++i)for(const auto& node:graphs[i].nodes)
        {
            if(node.kind=="data:method-call"||node.kind=="data:method-value"||node.kind=="data:new-object")
            {
                const auto* method=node.kind=="data:new-object"?objectMethod(node.ref,"constructor"):objectMethodGraph(node.ref);
                if(method)calls[i].push_back(static_cast<size_t>(method-graphs.data()));
                continue;
            }
            if(!blueprintInvokesFunction(node.kind)&&node.kind!="call:parent")
            {
                if(scopedAccess&&blueprintNamedCall(node.kind)){const auto* target=function(graphs[i].owner,node.ref);if(target&&target->widgetPrivate&&widgetOwners[i]!=target->widgetAsset){error="Private widget delegate is not accessible.";return false;}}
                continue;
            }
            const auto* target=node.kind=="call:library"?libraryFunction(node.ref):node.kind=="call:parent"?function(parentBehaviour(graphs[i].owner),graphs[i].name):function(graphs[i].owner,node.ref);
            if(!target){error="Missing function: "+node.ref;return false;}
            const auto targetIndex=static_cast<size_t>(target-graphs.data());
            if(target->widgetPrivate&&widgetOwners[i]!=target->widgetAsset){error="Private widget function is not accessible outside its widget: "+target->name;return false;}
            if(target->collapsed&&(node.kind!="call:function"||graphs[i].owner!=target->owner||++collapsedUses[targetIndex]>1)){error="Collapsed graphs belong to one private call site.";return false;}
            calls[i].push_back(targetIndex);
            if(node.kind=="dispatch:broadcast")for(const auto* handler:dispatcherListeners(graphs[i].owner,node.ref))calls[i].push_back(static_cast<size_t>(handler-graphs.data()));
        }
        // Topological elimination avoids recursion and catches indirect cycles.
        std::vector<size_t> indegree(graphs.size(),0),ready;
        for(const auto& edges:calls)for(size_t to:edges)++indegree[to];
        for(size_t i=0;i<graphs.size();++i)if(!indegree[i])ready.push_back(i);
        size_t visited=0;
        while(!ready.empty())
        {
            const size_t i=ready.back();ready.pop_back();++visited;
            for(size_t to:calls[i])if(--indegree[to]==0)ready.push_back(to);
        }
        if(visited!=graphs.size()){error="Recursive function calls are not supported.";return false;}
        error.clear();return true;
    }

    bool BlueprintDocument::setDebugWatches(const std::vector<std::string>& names,std::string& error)
    {
        if(names.size()>12){error="Maximum 12 watched VM names.";return false;}
        std::vector<std::string> seen;
        for(const auto& watchName:names)
        {
            if(watchName.empty()||watchName[0]=='!'||!validBreakpointCondition(watchName)||std::find(seen.begin(),seen.end(),watchName)!=seen.end())
            {error="Use unique VM variable names only.";return false;}
            seen.push_back(watchName);
        }
        if(names!=m_debugWatches){recordGraphList();m_debugWatches=names;}
        error.clear();return true;
    }
    bool BlueprintDocument::setTarget(const BlueprintTarget& target)
    {
        if(!target.valid())return false;
        if(target==m_target)return true;
        recordGraphList();m_target=target;return true;
    }
    void BlueprintDocument::recordGraphList()
    {
        if(m_undo.size()>=kHistory)m_undo.erase(m_undo.begin());
        m_undo.push_back({static_cast<size_t>(-1),{},m_revision,graphs,manifests,m_visualAssets,m_target,m_debugWatches});
        m_redo.clear();m_revision=++m_nextRevision;
    }
    const BlueprintDocument::Graph* BlueprintDocument::function(const std::string& owner,const std::string& functionName) const
    {
        std::string at=owner;
        for(unsigned depth=0;depth<16&&!at.empty();++depth,at=parentBehaviour(at))
        {
            const auto found=std::find_if(graphs.begin(),graphs.end(),[&](const Graph& g)
            {return g.owner==at&&g.name==functionName&&g.kind=="function"&&g.dataRole!="enum"&&g.dataRole!="struct"&&g.objectType.empty();});
            if(found!=graphs.end())return &*found;
        }
        return nullptr;
    }
    const BlueprintDocument::Graph* BlueprintDocument::libraryFunction(const std::string& functionName) const
    {
        const auto at=std::find_if(graphs.begin(),graphs.end(),[&](const Graph& g){return g.sharedLibrary&&g.name==functionName;});
        return at==graphs.end()?nullptr:&*at;
    }
    const BlueprintDocument::Graph* BlueprintDocument::objectMethod(const std::string& type,const std::string& method) const
    {
        if(type.empty()||method.empty())return nullptr;
        const auto at=std::find_if(graphs.begin(),graphs.end(),[&](const Graph& g){return g.objectType==type&&g.objectMethod==method;});
        return at==graphs.end()?nullptr:&*at;
    }
    const BlueprintDocument::Graph* BlueprintDocument::objectMethodGraph(const std::string& graphName) const
    {
        const auto at=std::find_if(graphs.begin(),graphs.end(),[&](const Graph& g){return g.name==graphName&&!g.objectType.empty();});
        return at==graphs.end()?nullptr:&*at;
    }
    const BlueprintDocument::Graph* BlueprintDocument::dataType(const std::string& typeName) const
    {
        const auto at=std::find_if(graphs.begin(),graphs.end(),[&](const Graph& g){return g.name==typeName&&(g.dataRole=="enum"||g.dataRole=="struct");});
        return at==graphs.end()?nullptr:&*at;
    }
    std::vector<const BlueprintDocument::Graph*> BlueprintDocument::dispatcherListeners(const std::string& owner,const std::string& signal) const
    {
        std::vector<const Graph*> result;
        const auto* source=function(owner,signal);if(!source)return result;
        for(unsigned depth=0;depth<16;++depth)
        {const auto* parent=function(parentBehaviour(source->owner),signal);if(!parent)break;source=parent;}
        for(const auto& g:graphs)if(g.owner==source->owner)for(const auto& n:g.nodes)
            if(n.ref==signal&&(n.kind=="dispatch:bind-listener"||n.kind=="dispatch:unbind-listener"))
                for(const auto& v:n.values)if(v.pin=="handler")
                {
                    const auto* handler=function(source->owner,v.value);
                    if(handler&&handler!=source&&handler->owner==source->owner&&handler->returnType=="void"&&!handler->inlineMacro&&!handler->sharedLibrary&&handler->dataRole!="coroutine"&&handler->parameters.size()==source->parameters.size()&&
                        std::equal(handler->parameters.begin(),handler->parameters.end(),source->parameters.begin(),[](const BlueprintPin& a,const BlueprintPin& b){return a.type==b.type&&a.constRef==b.constRef;})&&std::find(result.begin(),result.end(),handler)==result.end())result.push_back(handler);
                }
        return result;
    }
    bool BlueprintDocument::classAssignable(const std::string& from,const std::string& to) const
    {
        if(!from.ends_with("@")&&to==from+"@")
        {
            const auto* decl=dataType(blueprintObjectTypeName(from));
            if(decl&&decl->dataRole=="struct")return true;
        }
        if(!classTypeName(from)||!classTypeName(to))return false;
        const auto target="behaviour:"+to.substr(13,to.size()-14);
        auto current="behaviour:"+from.substr(13,from.size()-14);
        for(unsigned i=0;i<16&&!current.empty();++i,current=parentBehaviour(current))if(current==target)return true;
        return false;
    }
    bool BlueprintDocument::exportLibrary(std::string& result,std::string& error) const
    {
        BlueprintDocument package;package.create();package.name="Shared Blueprint library";
        for(const auto& g:graphs)if(g.sharedLibrary||!g.objectType.empty()||g.dataRole=="enum"||g.dataRole=="struct")
        {
            if(package.graphs.size()>=kMaxGraphs){error="Library package exceeds graph limit.";return false;}
            if(std::any_of(package.graphs.begin(),package.graphs.end(),[&](const Graph& item){return item.name==g.name;})){error="Library package has a duplicate or reserved name: "+g.name;return false;}
            Graph copy=g;copy.owner="Screen";package.graphs.push_back(std::move(copy));
        }
        if(package.graphs.size()==6){error="Publish a function, macro or custom type first.";return false;}
        return package.serialize(result,error);
    }
    bool BlueprintDocument::importLibrary(const char* bytes,size_t count,const std::string& owner,std::string& error)
    {
        BlueprintDocument package;if(!package.load(bytes,count,error))return false;
        const auto screensHere=screens();
        const auto target=behaviourOwner(owner)?(screensHere.empty()?std::string():screensHere.front()):owner;
        if(std::find(screensHere.begin(),screensHere.end(),target)==screensHere.end()){error="Select a target screen.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        size_t added=0;
        for(const auto& g:package.graphs)if(g.sharedLibrary||!g.objectType.empty()||g.dataRole=="enum"||g.dataRole=="struct")
        {
            if(staged.graphs.size()>=kMaxGraphs||std::any_of(staged.graphs.begin(),staged.graphs.end(),[&](const Graph& item){return item.name==g.name&&(item.owner==target||item.sharedLibrary||item.dataRole=="enum"||item.dataRole=="struct");}))
            {error="Library import conflicts with existing graph: "+g.name;return false;}
            Graph copy=g;copy.owner=target;staged.graphs.push_back(std::move(copy));++added;
        }
        if(!added){error="No shared graphs or custom types in this package.";return false;}
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);error.clear();return true;
    }
    bool BlueprintDocument::setWidgetFunctionPrivate(size_t graph,bool enabled,std::string& error)
    {
        if(graph>=graphs.size()){error="Select a widget function.";return false;}
        auto& g=graphs[graph];const auto asset=widgetGraphAssets()[graph];
        if(asset.empty()||g.kind!="function"||g.sharedLibrary||!g.dataRole.empty()||!g.objectType.empty())
        {error="Select an ordinary widget function.";return false;}
        if(g.widgetPrivate==enabled){error.clear();return true;}
        const auto oldAsset=g.widgetAsset;const bool old=g.widgetPrivate;
        g.widgetAsset=asset;g.widgetPrivate=enabled;
        const bool valid=functions(error);g.widgetAsset=oldAsset;g.widgetPrivate=old;
        if(!valid)return false;
        record(graph);g.widgetAsset=asset;g.widgetPrivate=enabled;error.clear();return true;
    }
    bool BlueprintDocument::setSharedLibrary(size_t graph,bool enabled,std::string& error)
    {
        if(graph>=graphs.size()||graphs[graph].kind!="function"||behaviourOwner(graphs[graph].owner)){error="Select a screen function or macro.";return false;}
        auto& g=graphs[graph];if(g.sharedLibrary==enabled){error.clear();return true;}
        if(g.collapsed||g.widgetPrivate){error="Private graphs must be made public before publishing.";return false;}
        if(enabled&&visualWidgetUsesFunction(g.owner,g.name)){error="Unbind the widget callback first.";return false;}
        if(enabled&&terrainUsesFunction(g.owner,g.name)){error="Unbind the terrain callback before sharing it.";return false;}
        const bool old=g.sharedLibrary;g.sharedLibrary=enabled;std::string checked;
        const bool ok=serialize(checked,error);g.sharedLibrary=old;if(!ok)return false;
        record(graph);g.sharedLibrary=enabled;error.clear();return true;
    }
    bool BlueprintDocument::nodeSpec(const Graph& graph,const Node& node,BlueprintNodeSpec& spec) const
    {
        const auto* base=blueprintSpec(node.kind);if(!base)return false;
        spec=*base;
        if(node.kind=="actor:cast-class"||node.kind=="actor:class-entity")
        {
            if(!canAttach(graph.owner,node.ref))return false;
            const auto type="BP_Behaviour_"+node.ref+"@";
            if(node.kind=="actor:cast-class")spec.outputs.push_back({"typed",type});
            else {spec.inputs={{"target",type}};spec.pure=true;}
        }
        if(typedVariable(node.kind))
        {
            std::vector<BlueprintPin> vars;std::string why;
            if(typedGlobal(node.kind)){for(const auto& f:moduleGlobals(graph.owner))vars.push_back({f.name,f.type});}
            else if(!variables(vars,why,graph.owner))return false;
            const auto p=std::find_if(vars.begin(),vars.end(),[&](const BlueprintPin& v){return v.name==node.ref&&(customTypeName(v.type)||customArrayType(v.type)||classTypeName(v.type)||v.type=="Thread@"||v.type=="Channel@"||v.type=="Samples@"||v.type=="AudioStream@"||v.type=="Voice"||v.type=="Sound@"||v.type=="Curve@"||v.type=="Batch@"||v.type=="Packed@"||v.type=="Zip@"||v.type=="Font@"||v.type=="Texture@"||v.type=="Model@");});
            if(p==vars.end())return false;
            if(node.kind.ends_with(":set"))spec.inputs.push_back({"value",p->type});
            else {spec.outputs={{"value",p->type}};spec.pure=true;spec.result=p->type;}
        }
        if(node.kind=="data:method-call"||node.kind=="data:method-value")
        {
            const auto* method=objectMethodGraph(node.ref);
            if(!method||method->objectMethod=="constructor"||(node.kind=="data:method-value"&&method->returnType=="void"))return false;
            spec.pure=node.kind=="data:method-value";
            spec.inputs=spec.pure?std::vector<BlueprintPin>{}:std::vector<BlueprintPin>{{"in","exec"}};
            spec.inputs.push_back({"target","BP_Data_"+method->objectType+"@"});
            for(const auto& p:method->parameters)spec.inputs.push_back({"arg_"+p.name,p.type});
            spec.outputs=spec.pure?std::vector<BlueprintPin>{}:std::vector<BlueprintPin>{{"then","exec"}};
            spec.result=method->returnType;if(spec.result!="void")spec.outputs.push_back({"result",spec.result});
            spec.title=method->objectType+"."+method->objectMethod+(spec.pure?" (evaluate)":"");
            return true;
        }
        if(typeNode(node.kind))
        {
            const auto* decl=dataType(node.ref);if(!decl||((node.kind.rfind("data:enum-",0)==0)!=(decl->dataRole=="enum")))return false;
            const auto type="BP_Data_"+decl->name;spec.pure=true;
            if(node.kind=="data:new-object"||node.kind=="data:null-object"||node.kind=="data:object-self")
            {
                if(node.kind=="data:object-self"&&graph.objectType!=decl->name)return false;
                spec.result=type+"@";spec.outputs={{"result",spec.result}};
                if(node.kind=="data:new-object")if(const auto* ctor=objectMethod(decl->name,"constructor"))
                    for(const auto& p:ctor->parameters)spec.inputs.push_back({"arg_"+p.name,p.type});
            }
            else if(node.kind=="data:read-object")
            {spec.inputs={{"value",type+"@"}};spec.outputs=decl->parameters;}
            else if(node.kind=="data:write-object")
            {
                spec.pure=false;spec.inputs={{"in","exec"},{"target",type+"@"}};spec.outputs={{"then","exec"}};
                for(const auto& p:decl->parameters)spec.inputs.push_back({"member_"+p.name,p.type});
            }
            else if(node.kind=="data:capture-object")
            {
                spec.pure=false;spec.inputs={{"in","exec"},{"value",type+"@"}};
                spec.outputs={{"then","exec"},{"result",type+"@"},{"local","local:"+type+"@"}};
            }
            else if(node.kind=="data:assign-object")
            {
                spec.pure=false;spec.inputs={{"in","exec"},{"local","local:"+type+"@"},{"value",type+"@"}};spec.outputs={{"then","exec"}};
            }
            else if(node.kind.rfind("data:array-",0)==0)
            {
                const bool handles=node.kind.ends_with("-refs");
                const auto element=type+(handles?"@":""),array="array<"+element+">";
                const auto op=node.kind.substr(11,node.kind.size()-11-(handles?5u:0u));
                spec.pure=op=="length"||op=="get";spec.inputs.clear();spec.outputs.clear();
                if(!spec.pure)spec.inputs.push_back({"in","exec"});
                spec.inputs.push_back({"target",array});
                if(op=="get"||op=="set"||op=="remove")spec.inputs.push_back({"index","uint"});
                if(op=="set"||op=="append")spec.inputs.push_back({"value",element});
                if(op=="resize")spec.inputs.push_back({"size","uint"});
                if(spec.pure){spec.result=op=="length"?"uint":element;spec.outputs={{"result",spec.result}};}
                else spec.outputs={{"then","exec"}};
            }
            else if(node.kind=="data:enum-value"){spec.inputs={{"member","string"}};spec.outputs={{"result",type}};if(!decl->parameters.empty())spec.defaults={{"member","\""+decl->parameters.front().name+"\""}};}
            else if(node.kind=="data:enum-switch")
            {spec.pure=false;spec.inputs={{"in","exec"},{"value",type}};spec.outputs.clear();for(const auto& p:decl->parameters)spec.outputs.push_back({"case_"+p.name,"exec"});spec.outputs.push_back({"default","exec"});spec.outputs.push_back({"then","exec"});}
            else if(node.kind=="data:enum-equal"){spec.inputs={{"a",type},{"b",type}};}
            else if(node.kind=="data:enum-index"){spec.inputs={{"value",type}};}
            else if(node.kind=="data:make-struct"){if(objectMethod(decl->name,"constructor"))return false;spec.inputs=decl->parameters;spec.outputs={{"result",type}};}
            else if(node.kind=="data:break-struct"){spec.inputs={{"value",type}};spec.outputs=decl->parameters;}
            else if(node.kind=="data:write-struct")
            {
                spec.pure=false;spec.inputs={{"in","exec"},{"target",type}};spec.outputs={{"then","exec"}};
                for(const auto& p:decl->parameters)spec.inputs.push_back({"member_"+p.name,p.type});
            }
        }
        if(node.kind=="actor:spawn-asset")
        {
            const auto id=std::find_if(node.values.begin(),node.values.end(),[](const InputValue& v){return v.pin=="id";});
            if(id!=node.values.end())for(const auto& field:actorSpawnFields(id->value))
                spec.inputs.push_back({"spawn_"+field.name,field.type});
        }
        if(node.kind=="entry"&&graph.kind=="function")
            for(const auto& p:graph.parameters)spec.outputs.push_back({"arg_"+p.name,p.type});
        if(node.kind=="return:function")
        {
            if(graph.kind!="function"||graph.inlineMacro)return false;
            if(graph.returnType!="void")spec.inputs.push_back({"value",graph.returnType});
        }
        if(blueprintNamedCall(node.kind)||node.kind=="call:parent")
        {
            if(node.kind=="call:parent"&&graph.kind!="function")return false;
            const auto* target=node.kind=="call:library"?libraryFunction(node.ref):node.kind=="call:parent"?function(parentBehaviour(graph.owner),graph.name):function(graph.owner,node.ref);
            if(!target||(node.kind=="call:parent"&&target->inlineMacro))return false;
            if(target->widgetPrivate&&!graph.widgetAsset.empty()&&graph.widgetAsset!=target->widgetAsset)return false;
            if((node.kind=="async:start")!=(target->dataRole=="coroutine"))return false;
            if(node.kind=="call:expression"&&(target->inlineMacro||target->sharedLibrary||target->collapsed||target->returnType=="void"||!target->dataRole.empty()))return false;
            if(node.kind!="call:function"&&node.kind!="call:expression"&&node.kind!="call:library"&&node.kind!="call:parent"&&(target->sharedLibrary||target->inlineMacro||target->returnType!="void"))return false;
            if(listenerNode(node.kind)&&(target->owner!=graph.owner||function(parentBehaviour(target->owner),target->name)))return false;
            if(node.kind!="dispatch:bind"&&node.kind!="dispatch:unbind"&&node.kind!="dispatch:bind-listener"&&node.kind!="dispatch:unbind-listener")
                for(const auto& p:target->parameters)spec.inputs.push_back({"arg_"+p.name,p.type});
            if(target->inlineMacro)spec.title="Macro "+target->name;
            if(target->collapsed)spec.title="Collapsed "+target->name;
            spec.result=target->returnType;
            if(spec.result!="void")spec.outputs.push_back({"result",spec.result});
        }
        return true;
    }
    bool BlueprintDocument::setFunctionSignature(size_t graph,const std::vector<BlueprintPin>& parameters,const std::string& returnType,std::string& error)
    {
        if(graph>=graphs.size()||graphs[graph].kind!="function"||!validSignature(parameters,returnType))
        {error="Invalid signature: up to eight uniquely named typed parameters.";return false;}
        auto& g=graphs[graph];
        if(visualWidgetUsesFunction(g.owner,g.name))
        {if(g.returnType!=returnType||g.parameters.size()!=parameters.size()||!std::equal(g.parameters.begin(),g.parameters.end(),parameters.begin(),[](const BlueprintPin& a,const BlueprintPin& b){return a.type==b.type&&a.constRef==b.constRef;})){error="Unbind the widget callback before changing its signature.";return false;}}
        if(terrainUsesFunction(g.owner,g.name)&&g.parameters.size()==2&&g.parameters[0].type=="float"&&g.parameters[1].type=="float"&&
            (g.returnType=="float"||g.returnType=="Color")&&(g.returnType!=returnType||parameters.size()!=2||
            parameters[0].type!="float"||parameters[1].type!="float"||parameters[0].constRef||parameters[1].constRef))
        {error="Unbind the terrain callback before changing its signature.";return false;}
        if(terrainUsesFunction(g.owner,g.name)&&g.returnType=="void"&&g.parameters.size()==6&&g.parameters[4].type=="array<float>@"&&g.parameters[5].type=="array<Color>@"&&
            (returnType!="void"||parameters.size()!=g.parameters.size()||!std::equal(g.parameters.begin(),g.parameters.end(),parameters.begin(),[](const BlueprintPin& a,const BlueprintPin& b){return a.type==b.type&&a.constRef==b.constRef;})))
        {error="Unbind the region callback before changing its signature.";return false;}
        if(g.inlineMacro&&(returnType!="void"||std::any_of(parameters.begin(),parameters.end(),[](const BlueprintPin& p){return p.constRef;}))){error="Inline macros require a void, value-parameter signature.";return false;}
        const auto old=g.parameters;const auto oldReturn=g.returnType;
        if(oldReturn==returnType&&old.size()==parameters.size()&&
            std::equal(old.begin(),old.end(),parameters.begin(),[](const BlueprintPin& a,const BlueprintPin& b){return a.name==b.name&&a.type==b.type&&a.constRef==b.constRef;}))
        {error.clear();return true;}
        // A signature is a contract. Reject incompatible connected pins or stored input values.
        g.parameters=parameters;g.returnType=returnType;
        std::string checked;
        const bool valid=serialize(checked,error);
        g.parameters=old;g.returnType=oldReturn;
        if(!valid){error="Signature would invalidate existing pins: "+error;return false;}
        record(graph);g.parameters=parameters;g.returnType=returnType;error.clear();return true;
    }
    std::string BlueprintDocument::functionSignature(size_t graph)const
    {
        if(graph>=graphs.size()||graphs[graph].kind!="function")return "";
        const auto& g=graphs[graph];std::string s=(g.objectType.empty()?"":g.objectMethod=="constructor"?"constructor "+g.objectType+" ":"method "+g.objectType+"."+g.objectMethod+" ")+(g.dataRole.empty()?g.returnType:g.dataRole)+"(";
        for(size_t i=0;i<g.parameters.size();++i)
        {if(i)s+=", ";s+=g.parameters[i].name;if(g.dataRole!="enum")s+=":"+std::string(g.parameters[i].constRef?"const ":"")+g.parameters[i].type+(g.parameters[i].constRef?" &in":"");}
        return s+")";
    }
    bool BlueprintDocument::editFunctionSignature(size_t graph,const std::string& signature,std::string& error)
    {
        const auto trim=[](const std::string& s)
        {
            const auto first=s.find_first_not_of(" \t"),last=s.find_last_not_of(" \t");
            return first==std::string::npos?std::string():s.substr(first,last-first+1);
        };
        const auto s=trim(signature);const auto open=s.find('(');
        auto fail=[&](){error="Use returnType(name:type, name:type), e.g. float(amount:float).";return false;};
        if(open==std::string::npos||s.empty()||s.back()!=')')return fail();
        auto result=trim(s.substr(0,open));const auto body=trim(s.substr(open+1,s.size()-open-2));
        std::string objectType,objectMember;
        const bool ctor=result.rfind("constructor ",0)==0;
        if(ctor||result.rfind("method ",0)==0)
        {
            const auto start=ctor?12u:7u;const auto space=result.find(' ',start);
            if(space==std::string::npos)return fail();
            const auto target=result.substr(start,space-start);
            if(ctor){objectType=target;objectMember="constructor";}
            else
            {
                const auto dot=target.find('.');if(dot==std::string::npos)return fail();
                objectType=target.substr(0,dot);objectMember=target.substr(dot+1);
            }
            result=trim(result.substr(space+1));
            if(!identifier(objectType)||!identifier(objectMember)||!dataType(objectType)||(ctor&&result!="void"))return fail();
        }
        std::vector<BlueprintPin> parameters;
        if(!body.empty())
        {
            for(size_t at=0;;)
            {
                const auto comma=body.find(',',at);const auto item=trim(body.substr(at,comma==std::string::npos?comma:comma-at));
                const auto colon=item.find(':');
                if(result=="enum"&&colon==std::string::npos)parameters.push_back({item,"int"});
                else
                {
                    if(colon==std::string::npos)return fail();
                    auto type=trim(item.substr(colon+1));bool ref=false;
                    if(type.starts_with("const ")&&type.ends_with(" &in"))
                    {type=trim(type.substr(6,type.size()-10));ref=true;}
                    parameters.push_back({trim(item.substr(0,colon)),type,ref});
                }
                if(comma==std::string::npos)break;
                at=comma+1;
            }
        }
        if(!objectType.empty()||(graph<graphs.size()&&!graphs[graph].objectType.empty()))
        {
            if(graph>=graphs.size()||graphs[graph].kind!="function"||!validSignature(parameters,result)||!graphs[graph].dataRole.empty())
            {error="Use a function graph and a valid object method signature.";return false;}
            auto& g=graphs[graph];const auto old=g;
            g.objectType=objectType;g.objectMethod=objectMember;g.returnType=result;g.parameters=parameters;
            std::string checked;const bool ok=serialize(checked,error);const auto next=g;g=old;if(!ok)return false;
            record(graph);g=next;error.clear();return true;
        }
        if(result=="enum"||result=="struct"||result=="event"||result=="coroutine"||(graph<graphs.size()&&!graphs[graph].dataRole.empty()))
        {
            if(graph>=graphs.size()||graphs[graph].kind!="function"){error="Select a function graph.";return false;}
            auto& g=graphs[graph];const auto old=g;const bool role=result=="enum"||result=="struct"||result=="event"||result=="coroutine";
            if((result=="enum"||result=="struct")&&(g.nodes.size()!=1||visualWidgetUsesFunction(g.owner,g.name))){error="Use an empty function graph for a type declaration.";return false;}
            g.dataRole=role?result:"";g.parameters=parameters;g.returnType=role?"void":result;
            std::string checked;const bool ok=serialize(checked,error);const auto next=g;g=old;if(!ok)return false;
            record(graph);g=next;error.clear();return true;
        }
        return setFunctionSignature(graph,parameters,result,error);
    }
    std::vector<BlueprintDocument::InputActionBinding> BlueprintDocument::inputActions() const
    {
        std::vector<InputActionBinding> result;
        for(const auto& g:graphs)
        {
            if(!g.sharedLibrary||g.inlineMacro||g.returnType!="bool"||!g.parameters.empty()||g.name.rfind("Input_",0)!=0||g.nodes.size()!=5||g.links.size()!=4)continue;
            if(g.nodes[0].kind!="entry"||g.nodes[1].kind!="api:Input:Input::key:string"||g.nodes[2].kind!="api:Input:Input::padButton:uint,uint"||g.nodes[3].kind!="or:bool"||g.nodes[4].kind!="return:function")continue;
            const auto wired=[&](size_t from,const char* out,size_t to,const char* in){return std::any_of(g.links.begin(),g.links.end(),[&](const Link& l){return l.from==from&&l.to==to&&l.output==out&&l.input==in;});};
            if(!wired(0,"then",4,"in")||!wired(1,"result",3,"a")||!wired(2,"result",3,"b")||!wired(3,"result",4,"value"))continue;
            InputActionBinding binding;binding.name=g.name.substr(6);std::string button,pad;
            for(const auto& v:g.nodes[1].values)if(v.pin=="name")binding.key=v.value;
            for(const auto& v:g.nodes[2].values){if(v.pin=="button")button=v.value;if(v.pin=="pad")pad=v.value;}
            if(binding.key.empty()||pad!="0")continue;
            bool valid=false;for(unsigned i=0;i<=14;++i)if(button==std::to_string(i)){binding.button=i;valid=true;break;}
            if(valid)result.push_back(std::move(binding));
        }
        return result;
    }
    bool BlueprintDocument::setInputAction(const std::string& action,const std::string& key,unsigned button,std::string& error)
    {
        const std::string functionName="Input_"+action;
        const std::string keys="|None|Up|Down|Left|Right|Space|Enter|Escape|Tab|Backspace|Shift|Control|Alt|";
        const bool validKey=(key.size()==1&&((key[0]>='A'&&key[0]<='Z')||(key[0]>='0'&&key[0]<='9')))||(!key.empty()&&key.find('|')==std::string::npos&&keys.find("|"+key+"|")!=std::string::npos);
        if(!identifier(action)||!identifier(functionName)||!validKey||button>14||(key=="None"&&button==14)){error="Enter a valid action identifier and at least one keyboard or controller binding.";return false;}
        const auto owners=screens();if(owners.empty()){error="Create a scene first.";return false;}
        BlueprintDocument staged;staged.graphs=graphs;staged.name=name;staged.assetRoot=assetRoot;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        size_t g=graphs.size();
        if(const auto* existing=libraryFunction(functionName))
        {
            const auto actions=inputActions();
            if(std::none_of(actions.begin(),actions.end(),[&](const InputActionBinding& a){return a.name==action;})){error="That shared function is not a managed input action.";return false;}
            g=static_cast<size_t>(existing-graphs.data());
        }
        else
        {
            if(!staged.addFunction(functionName,error,owners.front())||!staged.setFunctionSignature(g,{},"bool",error)||
                !staged.addNode(g,"api:Input:Input::key:string",24,220,error)||!staged.addNode(g,"api:Input:Input::padButton:uint,uint",24,400,error)||
                !staged.addNode(g,"or:bool",340,220,error)||!staged.addNode(g,"return:function",660,60,error)||
                !staged.connect(g,0,"then",4,"in",error)||!staged.connect(g,1,"result",3,"a",error)||
                !staged.connect(g,2,"result",3,"b",error)||!staged.connect(g,3,"result",4,"value",error))return false;
        }
        if(!staged.setInputValue(g,1,"name",key,error)||!staged.setInputValue(g,2,"pad","0",error)||
            !staged.setInputValue(g,2,"button",std::to_string(button),error)||!staged.setSharedLibrary(g,true,error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs=std::move(staged.graphs);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::addFunction(const std::string& functionName,std::string& error,const std::string& owner,const std::string& widgetAsset)
    {
        if(!widgetAsset.empty()){const auto* asset=visualAsset(widgetAsset);if(!asset||asset->kind!="widget"||behaviourOwner(owner)){error="Select a widget asset and screen module.";return false;}}
        if(!identifier(functionName)||graphs.size()>=kMaxGraphs||
            std::none_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner;})||
            std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner&&g.name==functionName;})||
            ownerEvent(owner,functionName))
        {error="Choose a unique function name (letters, digits and underscores).";return false;}
        Graph g;g.owner=owner;g.name=functionName;g.kind="function";g.widgetAsset=widgetAsset;
        if(const auto* inherited=function(parentBehaviour(owner),functionName))
        {
            if(inherited->inlineMacro){error="Inline macros cannot be overridden.";return false;}
            g.parameters=inherited->parameters;g.returnType=inherited->returnType;
        }
        recordGraphList();
        g.nodes.push_back({"entry","entry","",24,60});graphs.push_back(std::move(g));
        error.clear();return true;
    }
    std::vector<size_t> BlueprintDocument::availableFunctionOverrides(const std::string& owner,const std::string& actor) const
    {
        std::vector<size_t> candidates;
        std::string local=owner;
        if(!actor.empty())
        {
            const auto* asset=visualAsset(actor);
            if(!asset||asset->kind!="actor")return candidates;
            local=actorBehaviour(actor);
            if(!asset->dependencies.empty()&&local==actorBehaviour(asset->dependencies.front()))local.clear();
        }
        std::string base=parentBehaviour(local);
        if(local.empty()&&!actor.empty())
        {
            const auto* asset=visualAsset(actor);
            if(asset&&!asset->dependencies.empty())base=actorBehaviour(asset->dependencies.front());
        }
        if(base.empty())return candidates;
        for(size_t i=0;i<graphs.size();++i)
        {
            const auto& g=graphs[i];
            if(g.kind!="function"||g.inlineMacro||g.sharedLibrary||g.collapsed||!g.dataRole.empty()||!g.objectType.empty()||
                !g.widgetAsset.empty()||g.name=="Construction"||function(base,g.name)!=&g)continue;
            if(!local.empty()&&std::any_of(graphs.begin(),graphs.end(),[&](const Graph& own){return own.owner==local&&own.name==g.name;}))continue;
            candidates.push_back(i);
        }
        return candidates;
    }
    bool BlueprintDocument::createFunctionOverride(const std::string& owner,const std::string& actor,const std::string& functionName,size_t& index,std::string& error)
    {
        const auto choices=availableFunctionOverrides(owner,actor);
        if(std::none_of(choices.begin(),choices.end(),[&](size_t i){return graphs[i].name==functionName;}))
        {error="Select an available inherited function.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;staged.m_target=m_target;staged.m_debugWatches=m_debugWatches;
        std::string local=owner;
        if(!actor.empty()&&!staged.ensureActorBehaviour(actor,local,error))return false;
        if(!staged.addFunction(functionName,error,local))return false;
        const auto at=staged.graphs.size()-1;
        // Start with an exact parent pass-through, not a silent behaviour change.
        if(!staged.addNode(at,"call:parent",300,60,error)||!staged.connect(at,0,"then",1,"in",error))return false;
        const auto parameters=staged.graphs[at].parameters;
        for(const auto& p:parameters)
            if(!staged.connect(at,0,"arg_"+p.name,1,"arg_"+p.name,error))return false;
        if(staged.graphs[at].returnType!="void")
        {
            if(!staged.addNode(at,"return:function",600,60,error)||!staged.connect(at,1,"then",2,"in",error)||
                !staged.connect(at,1,"result",2,"value",error))return false;
        }
        std::string verified;
        if(!staged.serialize(verified,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_visualAssets.swap(staged.m_visualAssets);m_nextId=staged.m_nextId;m_visualSerial=staged.m_visualSerial;
        index=at;error.clear();return true;
    }
    bool BlueprintDocument::setInlineMacro(size_t graph,bool enabled,std::string& error)
    {
        if(graph>=graphs.size()||graphs[graph].kind!="function"){error="Select a reusable graph.";return false;}
        auto& g=graphs[graph];
        if(enabled&&terrainUsesFunction(g.owner,g.name)){error="Unbind the terrain callback before making it a macro.";return false;}
        if(enabled&&(g.collapsed||visualWidgetUsesFunction(g.owner,g.name)||!g.dataRole.empty())){error="Widget callbacks and explicit graph roles cannot become inline macros.";return false;}
        if(enabled&&(g.returnType!="void"||std::any_of(g.nodes.begin(),g.nodes.end(),[](const Node& n){return n.kind=="return:function";})))
        {error="Inline macros require a void signature and no return nodes.";return false;}
        if(g.inlineMacro!=enabled){record(graph);g.inlineMacro=enabled;}error.clear();return true;
    }
    bool BlueprintDocument::renameFunction(size_t graph,const std::string& functionName,std::string& error)
    {
        if(graph>=graphs.size()||graphs[graph].kind!="function"||!identifier(functionName)||ownerEvent(graphs[graph].owner,functionName))
        {error="Choose a valid function name.";return false;}
        if(graphs[graph].sharedLibrary||!graphs[graph].objectType.empty()||graphs[graph].dataRole=="enum"||graphs[graph].dataRole=="struct"){error="Shared libraries and custom data types cannot be renamed while published.";return false;}
        const auto owner=graphs[graph].owner,old=graphs[graph].name;
        if(old==functionName){error.clear();return true;}
        if(visualWidgetUsesFunction(owner,old)){error="Unbind the widget callback before renaming it.";return false;}
        if(function(parentBehaviour(owner),old)){error="Inherited overrides cannot be renamed; remove the override to inherit instead.";return false;}
        for(const auto& g:graphs)
        {
            bool derived=false;for(auto at=parentBehaviour(g.owner);!at.empty();at=parentBehaviour(at))if(at==owner){derived=true;break;}
            if(derived&&((g.kind=="function"&&g.name==old)||std::any_of(g.nodes.begin(),g.nodes.end(),[&](const Node& node){return blueprintNamedCall(node.kind)&&node.ref==old;})))
            {error="Remove derived function references and overrides before renaming.";return false;}
        }
        if(std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner&&g.name==functionName;}))
        {error="A graph already uses that name.";return false;}
        recordGraphList();graphs[graph].name=functionName;
        for(auto& g:graphs)if(g.owner==owner)for(auto& n:g.nodes)
        {
            if(blueprintNamedCall(n.kind)&&n.ref==old)n.ref=functionName;
            if(listenerNode(n.kind))for(auto& v:n.values)if(v.pin=="handler"&&v.value==old)v.value=functionName;
            if(n.kind=="space:sourced-land")
            {
                bool explicitHeight=false;
                for(auto& v:n.values){if(v.pin=="heightFunction")explicitHeight=true;if((v.pin=="heightFunction"||v.pin=="colorFunction")&&v.value==old)v.value=functionName;}
                if(!explicitHeight&&old=="Height")n.values.push_back({"heightFunction",functionName});
            }
            if(n.kind=="space:sourced-region")
            {
                bool explicitRegion=false;
                for(auto& v:n.values)if(v.pin=="regionFunction"){explicitRegion=true;if(v.value==old)v.value=functionName;}
                if(!explicitRegion&&old=="FillRegion")n.values.push_back({"regionFunction",functionName});
            }
        }
        error.clear();return true;
    }
    bool BlueprintDocument::duplicateFunction(size_t graph,const std::string& functionName,std::string& error)
    {
        if(graph>=graphs.size()||graphs[graph].kind!="function"||graphs.size()>=kMaxGraphs||!identifier(functionName)||ownerEvent(graphs[graph].owner,functionName)||
            std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==graphs[graph].owner&&g.name==functionName;}))
        {error="Choose a unique name for the copied function.";return false;}
        Graph copy=graphs[graph];copy.name=functionName;copy.sharedLibrary=false;copy.collapsed=false;copy.dataRole.clear();copy.objectType.clear();copy.objectMethod.clear();
        recordGraphList();graphs.push_back(std::move(copy));error.clear();return true;
    }
    bool BlueprintDocument::collapseToFunction(size_t graph,const std::vector<size_t>& nodes,const std::string& functionName,std::string& error,bool collapsed)
    {
        const auto fail=[&](const std::string& reason){error=reason;return false;};
        if(graph>=graphs.size()||nodes.empty()||graphs.size()>=kMaxGraphs||!identifier(functionName))return fail("Select nodes and choose a unique function name.");
        const auto& original=graphs[graph];const size_t count=original.nodes.size(),none=static_cast<size_t>(-1);
        if(ownerEvent(original.owner,functionName)||std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==original.owner&&g.name==functionName;}))
            return fail("A graph already uses that function name.");
        std::vector<bool> selected(count,false),action(count,false);bool structured=false;
        std::vector<BlueprintNodeSpec> specs(count);size_t actions=0,selectedCount=0;
        for(const auto i:nodes){if(i>=count)return fail("Invalid selection.");if(!selected[i]){selected[i]=true;++selectedCount;}}
        for(size_t i=0;i<count;++i)
        {
            const auto& n=original.nodes[i];
            if(!nodeSpec(original,n,specs[i]))return fail("Unknown node in graph.");
            if(!selected[i])continue;
            if(n.kind=="entry"||n.kind=="return:function"||n.kind.rfind("event:",0)==0||n.kind.rfind("local:set:",0)==0)
                return fail("Event entries, returns, event values and mutable local assignments cannot be extracted.");
            const auto isExec=[](const BlueprintPin& p){return p.type=="exec";};
            const auto inputs=std::count_if(specs[i].inputs.begin(),specs[i].inputs.end(),isExec);
            const auto outputs=std::count_if(specs[i].outputs.begin(),specs[i].outputs.end(),isExec);
            if(inputs||outputs)
            {
                if(inputs!=1||!findPin(specs[i].inputs,"in")||!findPin(specs[i].outputs,"then"))return fail("Unsupported execution boundary.");
                if(outputs!=1)
                {
                    if(n.kind!="branch"&&n.kind!="sequence"&&n.kind!="repeat")return fail("Unsupported structured flow node.");
                    structured=true;
                }
                action[i]=true;++actions;
            }
        }
        if(!actions)return fail("Select at least one connected execution node.");
        struct Boundary { size_t node;std::string pin,type; };
        std::vector<Boundary> arguments;Boundary returned{none,"","void"};
        const Link* entering=nullptr;const Link* leaving=nullptr;
        std::vector<size_t> next(count,none);std::vector<std::vector<size_t>> execChildren(count);
        for(const auto& l:original.links)
        {
            if(l.from>=count||l.to>=count)return fail("Invalid graph link.");
            const auto* source=findPin(specs[l.from].outputs,l.output);
            if(!source)return fail("Unknown source pin.");
            const bool a=selected[l.from],b=selected[l.to];
            if(source->type=="exec")
            {
                if(!a&&b){if(entering)return fail("Selection has more than one execution entry.");entering=&l;}
                else if(a&&!b){if(leaving||l.output!="then")return fail("Include all branch and loop bodies; only a single Then continuation may leave.");leaving=&l;}
                else if(a&&b){execChildren[l.from].push_back(l.to);if(l.output=="then")next[l.from]=l.to;}
                continue;
            }
            if(!a&&b)
            {
                const auto& n=original.nodes[l.from];
                const bool stable=n.kind.rfind("literal:",0)==0||(n.kind=="entry"&&l.output.rfind("arg_",0)==0)||n.kind.rfind("event:",0)==0||
                    std::any_of(specs[l.from].inputs.begin(),specs[l.from].inputs.end(),[](const BlueprintPin& p){return p.type=="exec";});
                if(!stable||!signatureType(source->type))return fail("Include live expression dependencies in the selection; only stable typed boundary inputs can become parameters.");
                if(std::none_of(arguments.begin(),arguments.end(),[&](const Boundary& p){return p.node==l.from&&p.pin==l.output;}))
                {if(arguments.size()>=8)return fail("Extraction supports at most eight distinct input values.");arguments.push_back({l.from,l.output,source->type});}
            }
            else if(a&&!b)
            {
                if(!action[l.from]||!signatureType(source->type))return fail("Only an executed value can cross the function return boundary.");
                if(returned.node!=none&&(returned.node!=l.from||returned.pin!=l.output))return fail("Extraction supports one returned value.");
                returned={l.from,l.output,source->type};
            }
        }
        if(!entering)return fail("Selection must be connected to an execution entry.");
        size_t cursor=entering->to,last=none,visited=0;
        while(cursor!=none&&visited<=actions)
        {if(!action[cursor])return fail("Invalid selected execution chain.");last=cursor;cursor=next[cursor];++visited;}
        if(cursor!=none||(leaving&&leaving->from!=last))return fail("Selected actions must have one outer continuation.");
        if(structured&&returned.node!=none)return fail("Structured extraction currently requires no outgoing data value.");
        std::vector<bool> reached(count,false);std::vector<size_t> flowWork{entering->to};reached[entering->to]=true;
        for(size_t i=0;i<flowWork.size();++i)for(const auto child:execChildren[flowWork[i]])if(!reached[child]){reached[child]=true;flowWork.push_back(child);}
        if(flowWork.size()!=actions)return fail("Select one connected execution region including all nested bodies.");
        std::vector<bool> used(count,false);std::vector<size_t> work;
        for(size_t i=0;i<count;++i)if(action[i]){used[i]=true;work.push_back(i);}
        std::vector<std::vector<size_t>> predecessors(count);
        for(const auto& l:original.links)if(selected[l.from]&&selected[l.to])predecessors[l.to].push_back(l.from);
        for(size_t i=0;i<work.size();++i)for(const auto dep:predecessors[work[i]])if(!used[dep]){used[dep]=true;work.push_back(dep);}
        for(size_t i=0;i<count;++i)if(selected[i]&&!used[i])return fail("Selection includes unused value nodes.");
        for(const auto& comment:original.comments)
        {
            size_t included=0;
            for(size_t i=0;i<count;++i)if(selected[i]&&std::find(comment.members.begin(),comment.members.end(),original.nodes[i].id)!=comment.members.end())++included;
            if(included&&included!=comment.members.size())return fail("Select the complete comment group or remove it before extraction.");
        }
        if(selectedCount+2>kMaxNodes)return fail("Extracted graph exceeds node limit.");
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_nextId=m_nextId;
        Graph outer=original,inner;outer.nodes.clear();outer.links.clear();outer.comments.clear();
        inner.owner=original.owner;inner.name=functionName;inner.kind="function";inner.returnType=returned.type;inner.collapsed=collapsed;
        for(size_t i=0;i<arguments.size();++i)inner.parameters.push_back({"input_"+std::to_string(i+1),arguments[i].type});
        std::unordered_set<std::string> ids;for(const auto& n:original.nodes)ids.insert(n.id);
        auto newId=[&](){std::string id;do{id="n"+std::to_string(++staged.m_nextId);}while(!ids.insert(id).second);return id;};
        inner.nodes.push_back({newId(),"entry","",24,60});
        std::vector<size_t> outside(count,none),inside(count,none);
        const auto& first=original.nodes[entering->to];
        for(size_t i=0;i<count;++i)
        {
            if(selected[i]){inside[i]=inner.nodes.size();inner.nodes.push_back(original.nodes[i]);}
            else {outside[i]=outer.nodes.size();outer.nodes.push_back(original.nodes[i]);}
        }
        const size_t call=outer.nodes.size();outer.nodes.push_back({newId(),"call:function",functionName,first.x,first.y});
        const size_t ret=inner.nodes.size();
        if(collapsed||returned.node!=none)inner.nodes.push_back({newId(),"return:function","",24,60});
        for(const auto& comment:original.comments)
        {
            const bool moved=std::any_of(inner.nodes.begin(),inner.nodes.end(),[&](const Node& n){return n.id==comment.members.front();});
            (moved?inner.comments:outer.comments).push_back(comment);
        }
        for(const auto& l:original.links)
        {
            const bool a=selected[l.from],b=selected[l.to];
            if(a&&b){Link copy=l;copy.from=inside[l.from];copy.to=inside[l.to];inner.links.push_back(std::move(copy));}
            else if(!a&&!b){Link copy=l;copy.from=outside[l.from];copy.to=outside[l.to];outer.links.push_back(std::move(copy));}
            else if(&l==entering){outer.links.push_back({outside[l.from],call,l.output,"in"});inner.links.push_back({0,inside[l.to],"then",l.input});}
            else if(&l==leaving)outer.links.push_back({call,outside[l.to],"then",l.input});
            else if(!a&&b)
            {
                const auto found=std::find_if(arguments.begin(),arguments.end(),[&](const Boundary& p){return p.node==l.from&&p.pin==l.output;});
                if(found==arguments.end())return fail("Missing extraction argument.");
                const auto arg="arg_input_"+std::to_string(static_cast<size_t>(found-arguments.begin())+1);
                if(std::none_of(outer.links.begin(),outer.links.end(),[&](const Link& wire){return wire.to==call&&wire.input==arg;}))
                    outer.links.push_back({outside[l.from],call,l.output,arg});
                inner.links.push_back({0,inside[l.to],arg,l.input});
            }
            else outer.links.push_back({call,outside[l.to],"result",l.input});
        }
        if(collapsed||returned.node!=none)inner.links.push_back({inside[last],ret,"then","in"});
        if(returned.node!=none)inner.links.push_back({inside[returned.node],ret,returned.pin,"value"});
        staged.graphs[graph]=std::move(outer);staged.graphs.push_back(std::move(inner));
        if(!staged.arrange(staged.graphs.size()-1,error))return false;
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::expandCollapsed(size_t graph,size_t node,std::string& error)
    {
        const auto fail=[&](const char* why){error=why;return false;};
        if(graph>=graphs.size()||node>=graphs[graph].nodes.size())return fail("Select a collapsed node.");
        const auto& original=graphs[graph];const auto& call=original.nodes[node];
        const auto* inner=function(original.owner,call.ref);
        if(call.kind!="call:function"||!inner||!inner->collapsed)return fail("Select a collapsed graph call.");
        size_t uses=0;for(const auto& g:graphs)for(const auto& n:g.nodes)if(blueprintNamedCall(n.kind)&&function(g.owner,n.ref)==inner)++uses;
        if(uses!=1)return fail("Collapsed graph is shared; expansion would change other calls.");
        const auto innerIndex=static_cast<size_t>(inner-graphs.data()),none=static_cast<size_t>(-1);
        size_t entry=none,exit=none;
        for(size_t i=0;i<inner->nodes.size();++i)
        {
            if(inner->nodes[i].kind=="entry"){if(entry!=none)return fail("Multiple input tunnels.");entry=i;}
            if(inner->nodes[i].kind=="return:function"){if(exit!=none)return fail("Multiple output tunnels.");exit=i;}
        }
        if(entry==none||exit==none)return fail("Both tunnels are required for expansion.");
        const Link *enter=nullptr,*leave=nullptr,*result=nullptr;
        for(const auto& l:inner->links)
        {
            if(l.from==entry&&l.output=="then"){if(enter)return fail("Multiple entry flows.");enter=&l;}
            if(l.to==exit&&l.input=="in"){if(leave)return fail("Multiple exit flows.");leave=&l;}
            if(l.to==exit&&l.input=="value")result=&l;
        }
        if(!enter||!leave||enter->to==exit||leave->from==entry)return fail("Connect both execution tunnels before expanding.");
        if(inner->returnType!="void"&&(!result||result->from==entry))return fail("Connect an internal result to the output tunnel.");
        if(original.nodes.size()+inner->nodes.size()-3>kMaxNodes)return fail("Expanded graph exceeds node limit.");
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        Graph outer=original;outer.nodes.clear();outer.links.clear();outer.comments.clear();
        std::vector<size_t> outside(original.nodes.size(),none),inside(inner->nodes.size(),none);
        std::unordered_set<std::string> ids;std::unordered_map<std::string,std::string> moved;
        for(size_t i=0;i<original.nodes.size();++i)if(i!=node){outside[i]=outer.nodes.size();outer.nodes.push_back(original.nodes[i]);ids.insert(original.nodes[i].id);}
        const auto& anchor=inner->nodes[enter->to];
        for(size_t i=0;i<inner->nodes.size();++i)if(i!=entry&&i!=exit)
        {
            Node copy=inner->nodes[i];const auto old=copy.id;
            if(ids.count(copy.id))do{copy.id="n"+std::to_string(++staged.m_nextId);}while(ids.count(copy.id));
            ids.insert(copy.id);moved[old]=copy.id;copy.x+=call.x-anchor.x;copy.y+=call.y-anchor.y;inside[i]=outer.nodes.size();outer.nodes.push_back(std::move(copy));
        }
        for(auto comment:original.comments){comment.members.erase(std::remove(comment.members.begin(),comment.members.end(),call.id),comment.members.end());if(!comment.members.empty())outer.comments.push_back(std::move(comment));}
        for(auto comment:inner->comments){for(auto& member:comment.members){const auto it=moved.find(member);member=it==moved.end()?"":it->second;}comment.members.erase(std::remove(comment.members.begin(),comment.members.end(),""),comment.members.end());if(!comment.members.empty())outer.comments.push_back(std::move(comment));}
        const auto add=[&](size_t a,const std::string& output,size_t b,const std::string& input){outer.links.push_back({a,b,output,input});};
        for(const auto& l:original.links)
        {
            if(l.from!=node&&l.to!=node){Link copy=l;copy.from=outside[l.from];copy.to=outside[l.to];outer.links.push_back(std::move(copy));}
            else if(l.to==node&&l.input=="in")add(outside[l.from],l.output,inside[enter->to],enter->input);
            else if(l.from==node&&l.output=="then")add(inside[leave->from],leave->output,outside[l.to],l.input);
            else if(l.from==node&&l.output=="result"&&result)add(inside[result->from],result->output,outside[l.to],l.input);
        }
        for(const auto& l:inner->links)
        {
            if(l.from!=entry&&l.to!=exit){Link copy=l;copy.from=inside[l.from];copy.to=inside[l.to];copy.route.clear();outer.links.push_back(std::move(copy));}
            else if(l.from==entry&&l.to!=exit&&l.output!="then")
            {
                const auto external=std::find_if(original.links.begin(),original.links.end(),[&](const Link& q){return q.to==node&&q.input==l.output;});
                if(external==original.links.end())return fail("Wire all data input tunnels before expanding.");
                add(outside[external->from],external->output,inside[l.to],l.input);
            }
        }
        staged.graphs[graph]=std::move(outer);staged.graphs.erase(staged.graphs.begin()+static_cast<std::ptrdiff_t>(innerIndex));
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);m_nextId=staged.m_nextId;error.clear();return true;
    }
    bool BlueprintDocument::removeFunction(size_t graph,std::string& error)
    {
        if(graph>=graphs.size()||graphs[graph].kind!="function")
        {error="Only function graphs can be deleted.";return false;}
        if(visualWidgetUsesFunction(graphs[graph].owner,graphs[graph].name)){error="Unbind the widget callback before deleting it.";return false;}
        if(terrainUsesFunction(graphs[graph].owner,graphs[graph].name)){error="Unbind the terrain callback before deleting it.";return false;}
        const auto& removed=graphs[graph];
        if(!function(parentBehaviour(removed.owner),removed.name))
        {
            for(const auto& g:graphs)
            {
                if(g.kind=="function"&&g.name==removed.name&&function(parentBehaviour(g.owner),g.name)==&removed)
                {error="Remove inherited overrides before deleting the base function.";return false;}
                for(const auto& n:g.nodes)if(blueprintNamedCall(n.kind)&&(n.kind=="call:library"?libraryFunction(n.ref):function(g.owner,n.ref))==&removed)
                {error="Remove calls to this function before deleting it.";return false;}
            }
        }
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;
        staged.graphs.erase(staged.graphs.begin()+static_cast<std::ptrdiff_t>(graph));
        std::string checked;if(!staged.serialize(checked,error))return false;
        recordGraphList();graphs.swap(staged.graphs);error.clear();return true;
    }
    std::vector<std::string> BlueprintDocument::screens() const
    {
        std::vector<std::string> result;
        for(const auto& g:graphs)if(!behaviourOwner(g.owner)&&std::find(result.begin(),result.end(),g.owner)==result.end())result.push_back(g.owner);
        return result;
    }
    std::vector<std::string> BlueprintDocument::behaviours() const
    {
        std::vector<std::string> result;
        for(const auto& g:graphs)if(behaviourOwner(g.owner))
        {
            const auto behaviourName=g.owner.substr(10);
            if(std::find(result.begin(),result.end(),behaviourName)==result.end())result.push_back(behaviourName);
        }
        return result;
    }
    bool BlueprintDocument::addBehaviour(const std::string& behaviourName,std::string& error)
    {
        const auto owner="behaviour:"+behaviourName;
        if(!identifier(behaviourName)||graphs.size()+5>kMaxGraphs||
            std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner;}))
        {error="Choose a unique behaviour identifier.";return false;}
        recordGraphList();
        for(const char* event:{"start","update","onHit","onLeave","onGone"})
        {
            Graph g;g.owner=owner;g.name=event;g.kind="event";
            g.nodes.push_back({"entry","entry","",24,60});graphs.push_back(std::move(g));
        }
        error.clear();return true;
    }
    bool BlueprintDocument::removeBehaviour(const std::string& behaviourName,std::string& error)
    {
        const auto owner="behaviour:"+behaviourName;
        for(const auto& g:graphs)if(g.parentBehaviour==behaviourName){error="Remove derived Behaviours first.";return false;}
        if(std::none_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner;}))
        {error="Unknown behaviour.";return false;}
        for(const auto& g:graphs)for(const auto& n:g.nodes)
            if(blueprintBehaviourReference(n.kind)&&n.ref==behaviourName){error="Remove attachment nodes referencing "+behaviourName+" first.";return false;}
        for(const auto& asset:m_visualAssets)if(asset.kind=="actor")
        {
            JsonTree tree;std::string resolved,why;
            if(visualActorSource(asset.id,resolved,why)&&tree.parse(resolved.data(),resolved.size()))
                for(auto item=tree.root()["entities"].first();item.exists();item=item.next())
                    if(std::string(item["behaviour"].text())=="BP_Behaviour_"+behaviourName)
                    {error="Remove actor component assignments referencing "+behaviourName+" first.";return false;}
        }
        recordGraphList();
        graphs.erase(std::remove_if(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner;}),graphs.end());
        error.clear();return true;
    }
    bool BlueprintDocument::openOwnerEvent(const std::string& owner,const std::string& event,size_t& index,std::string& error)
    {
        if(!ownerEvent(owner,event)||std::none_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner;}))
        {error="Event unavailable for this class.";return false;}
        for(size_t i=0;i<graphs.size();++i)if(graphs[i].owner==owner&&graphs[i].name==event&&graphs[i].kind=="event")
        {index=i;error.clear();return true;}
        if(graphs.size()>=kMaxGraphs){error="Graph limit reached.";return false;}
        recordGraphList();
        Graph g;g.owner=owner;g.name=event;g.kind="event";g.nodes.push_back({"entry","entry","",24,60});
        index=graphs.size();graphs.push_back(std::move(g));error.clear();return true;
    }
    bool BlueprintDocument::setBehaviourParent(const std::string& owner,const std::string& parent,std::string& error)
    {
        if(!behaviourOwner(owner)||(!parent.empty()&&!identifier(parent))){error="Select a Behaviour and a valid parent name.";return false;}
        // Actor asset inheritance and its generated Behaviour chain must agree.
        for(const auto& asset:m_visualAssets)if(asset.kind=="actor"&&actorBehaviour(asset.id)==owner)
        {error="Actor inheritance follows its asset parent. Create a derived actor in Class Settings.";return false;}
        BlueprintDocument staged;staged.name=name;staged.assetRoot=assetRoot;staged.graphs=graphs;staged.manifests=manifests;
        staged.m_visualAssets=m_visualAssets;staged.m_visualSerial=m_visualSerial;staged.m_nextId=m_nextId;staged.m_target=m_target;staged.m_debugWatches=m_debugWatches;
        auto at=std::find_if(staged.graphs.begin(),staged.graphs.end(),[&](const Graph& g){return g.owner==owner&&g.name=="start";});
        if(at==staged.graphs.end()){error="Unknown Behaviour.";return false;}
        if(at->parentBehaviour==parent){error.clear();return true;}
        at->parentBehaviour=parent;
        std::string checked;
        if(!staged.validateBehaviourInheritance(error)||!staged.serialize(checked,error))return false;
        BlueprintDocument verified;if(!verified.load(checked.data(),checked.size(),error))return false;
        recordGraphList();graphs.swap(staged.graphs);error.clear();return true;
    }
    bool BlueprintDocument::addLevelEvents(const std::string& owner,std::string& error)
    {
        const auto owners=screens();
        if(std::find(owners.begin(),owners.end(),owner)==owners.end())
        {error="Select a screen graph.";return false;}
        std::vector<std::string> missing;
        for(const char* eventName:{"onLevelTouch","onLevelAgent"})
            if(std::none_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==owner&&g.name==eventName;}))missing.emplace_back(eventName);
        if(missing.empty()){error="Level events already exist for this screen.";return false;}
        if(graphs.size()+missing.size()>kMaxGraphs){error="Graph limit reached.";return false;}
        recordGraphList();
        for(const auto& eventName:missing)
        {
            Graph g;g.owner=owner;g.name=eventName;g.kind="event";
            g.nodes.push_back({"entry","entry","",24,60});graphs.push_back(std::move(g));
        }
        error.clear();return true;
    }
    bool BlueprintDocument::addScreen(const std::string& id,std::string& error)
    {
        if(!screenId(id)||graphs.size()+6>kMaxGraphs||
            std::any_of(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==id;}))
        {error="Choose a unique lowercase screen ID (letters, digits, hyphens or underscores; not screen).";return false;}
        recordGraphList();
        for(const char* event:{"onEnter","update","draw","onSuspend","onResume","onExit"})
        {
            Graph g;g.owner=id;g.name=event;g.kind="event";
            g.nodes.push_back({"entry","entry","",24,60});graphs.push_back(std::move(g));
        }
        error.clear();return true;
    }
    bool BlueprintDocument::removeScreen(const std::string& id,std::string& error)
    {
        const auto owners=screens();
        if(owners.size()<2||id==owners.front()||std::find(owners.begin(),owners.end(),id)==owners.end())
        {error="The initial screen cannot be deleted.";return false;}
        for(const auto& g:graphs)if(g.moduleOwner==id){error="Remove module-scoped Behaviours before deleting "+id+".";return false;}
        // Reject references in both stored input values and wired constant nodes.
        for(const auto& g:graphs)if(g.owner!=id)for(size_t i=0;i<g.nodes.size();++i)
        {
            const auto& n=g.nodes[i];
            if(n.kind!="api:Screens:Screens::push:string"&&n.kind!="api:Screens:Screens::replace:string")continue;
            for(const auto& v:n.values)if(v.pin=="id"&&v.value==id)
            {error="Remove navigation references to "+id+" first.";return false;}
            for(const auto& l:g.links)if(l.to==i&&l.input=="id"&&g.nodes[l.from].kind=="literal:string"&&g.nodes[l.from].ref==id)
            {error="Remove navigation references to "+id+" first.";return false;}
        }
        recordGraphList();
        graphs.erase(std::remove_if(graphs.begin(),graphs.end(),[&](const Graph& g){return g.owner==id;}),graphs.end());
        manifests.erase(std::remove_if(manifests.begin(),manifests.end(),[&](const ScreenManifest& m){return m.owner==id;}),manifests.end());
        error.clear();return true;
    }
    bool BlueprintDocument::undo()
    {
        if(m_undo.empty())return false;
        auto e=std::move(m_undo.back());m_undo.pop_back();
        if(e.graph==static_cast<size_t>(-1))
        {
            m_redo.push_back({e.graph,{},m_revision,std::move(graphs),std::move(manifests),std::move(m_visualAssets),m_target,std::move(m_debugWatches)});graphs=std::move(e.all);manifests=std::move(e.manifests);m_visualAssets=std::move(e.visualAssets);m_target=e.target;m_debugWatches=std::move(e.debugWatches);
        }
        else
        {
            m_redo.push_back({e.graph,std::move(graphs[e.graph]),m_revision,{}});graphs[e.graph]=std::move(e.state);
        }
        m_revision=e.revision;return true;
    }
    bool BlueprintDocument::redo()
    {
        if(m_redo.empty())return false;
        auto e=std::move(m_redo.back());m_redo.pop_back();
        if(e.graph==static_cast<size_t>(-1))
        {
            m_undo.push_back({e.graph,{},m_revision,std::move(graphs),std::move(manifests),std::move(m_visualAssets),m_target,std::move(m_debugWatches)});graphs=std::move(e.all);manifests=std::move(e.manifests);m_visualAssets=std::move(e.visualAssets);m_target=e.target;m_debugWatches=std::move(e.debugWatches);
        }
        else
        {
            m_undo.push_back({e.graph,std::move(graphs[e.graph]),m_revision,{}});graphs[e.graph]=std::move(e.state);
        }
        m_revision=e.revision;return true;
    }
}
