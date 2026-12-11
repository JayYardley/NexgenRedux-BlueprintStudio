#pragma once
#include "tools/blueprint/morph_curve.h"
#include "tools/blueprint/target_profile.h"
#include <cstddef>
#include <string>
#include <vector>

namespace nx
{
    struct PoseGraphAsset;
    struct PoseStateMachine;
    struct Mat4;
    struct Vec3;
    namespace bakedIndirect {struct Patch;struct ReceiverProbe;struct EmitterSamples;struct ExpandedPatches;}
    struct BlueprintBakeCaster {std::string path;size_t node;float world[16];float tint[3]={1,1,1};};
    struct BlueprintBakeFile {std::string screen,name,bytes;};
    // The application supplies the model importer; standalone document tools do not link it.
    struct BlueprintBakeExport
    {
        void* user=nullptr;
        bool (*bake)(void*,const std::string&,const std::string&,const Mat4&,size_t,std::string&,const bakedIndirect::ExpandedPatches*)=nullptr;
        void (*prepare)(void*,const std::string&,const std::vector<BlueprintBakeCaster>&)=nullptr;
        bool (*blocked)(void*,const Vec3&,const Vec3&,float,size_t)=nullptr;
        std::vector<BlueprintBakeFile> files;
        unsigned (*emitters)(void*,size_t,bakedIndirect::Patch*,Vec3*,size_t*,unsigned*,unsigned)=nullptr;
        // Optional area quadrature for a shortlisted aggregate, keyed by its representative triangle.
        bool (*emitterSamples)(void*,size_t,unsigned,bakedIndirect::EmitterSamples&)=nullptr;
        // Test the emitter's own mesh, excluding the originating triangle.
        bool (*emitterBlocked)(void*,size_t,unsigned,const Vec3&,const Vec3&,float)=nullptr;
        unsigned (*receiverProbes)(void*,const std::string&,const Mat4&,bakedIndirect::ReceiverProbe*,unsigned)=nullptr;
        // Only valid for probes returned by the most recent receiverProbes call.
        bool (*receiverBlocked)(void*,const bakedIndirect::ReceiverProbe&,const Vec3&,float)=nullptr;
    };
    struct BlueprintPin { std::string name, type; bool constRef=false; };
    struct BlueprintNodeSpec
    {
        std::string id, title, category;
        std::vector<BlueprintPin> inputs, outputs;
        std::string call,property,result;
        bool member=false,pure=false,hasOut=false;
        // name=in/out is encoded as a pin pair; defaults are trusted generated expressions.
        std::vector<BlueprintPin> arguments, defaults;
        // Trusted builtin operator or cast from the native catalogue, never from document text.
        std::string operation{};
    };
    const std::vector<BlueprintNodeSpec>& blueprintCatalogue();
    const BlueprintNodeSpec* blueprintSpec(const std::string& kind);
    struct BlueprintWireInsertPins { std::string input,output; };
    // Deliberately exact-typed; data insertion requires a pure node, flow
    // insertion one unambiguous execution input and continuation.
    std::vector<BlueprintWireInsertPins> blueprintWireInsertPins(const BlueprintNodeSpec& spec,const std::string& type);
    // Editor-only discovery: zero means no match, higher ranks are more relevant.
    int blueprintNodeSearchRank(const std::string& query,const std::string& id,const std::string& title,const std::string& category);
    bool blueprintPhysicsJoint(const std::string& kind);
    bool blueprintLiteralType(const std::string& type);
    bool blueprintInputLiteralType(const std::string& type);
    bool blueprintAssetDefaultType(const std::string& type);
    bool blueprintFieldDefaultType(const std::string& type);
    // Complex defaults use an asset path (font: path|size), size:N, or a JSON array.
    bool blueprintFieldDefaultParts(const std::string& type,const std::string& value,std::vector<std::string>& parts);
    bool blueprintFieldDefaultValid(const std::string& type,const std::string& value);
    std::vector<std::string> blueprintEnumChoices(const std::string& type);
    bool blueprintEnumValue(const std::string& type,const std::string& value);
    std::string blueprintEnumType(const std::string& value);
    struct BlueprintCameraKey { float time=0,from[3]{},to[3]{},fov=60; bool cut=false,smooth=false; std::string event{}; };
    bool blueprintCameraKeys(const std::string& text,std::vector<BlueprintCameraKey>& keys,std::string& error);
    std::string blueprintCameraKeyText(const std::vector<BlueprintCameraKey>& keys);
    BlueprintCameraKey blueprintCameraSample(const std::vector<BlueprintCameraKey>& keys,float time);
    bool blueprintInputComponents(const std::string& type,const std::string& value,std::vector<std::string>& components);
    std::vector<std::string> blueprintInputComponentLabels(const std::string& type);
    std::string blueprintArrayElement(const std::string& type);
    std::string blueprintObjectTypeName(const std::string& type);
    bool blueprintVariableType(const std::string& type);
    bool blueprintLosslessConversion(const std::string& from,const std::string& to);
    bool blueprintNamedCall(const std::string& kind);
    bool blueprintInvokesFunction(const std::string& kind);
    bool blueprintBehaviourReference(const std::string& kind);
    // Managed authoring files are direct children of Redux's own folder.
    bool blueprintFileName(const std::string& file);
    bool blueprintManagedName(const std::string& name,std::string& file);
    bool blueprintAssetRoot(const std::string& root);
    bool blueprintParseRGB(const std::string& text,unsigned& colour);
    std::string blueprintRGBHex(unsigned colour);
    bool blueprintAssetName(const std::string& name,bool folder=false);

    // Native version 2: one canonical model. Node indices are internal; persisted links use stable IDs.
    // The pre-release browser format is deliberately not supported.
    struct BlueprintSceneLighting
    {
        std::string mode="inherit"; // inherit, raster, enhanced, automatic
        float reflections=0.6f,ao=0.65f,aoRadius=0.6f,exposure=0.4f,exposureRange=2.5f;
        float sun=1.f,ambient=1.f,shadows=0.75f,shadowDistance=40.f;
        float bakeResolution=0; // 0, 16 or 32; generated offline for primitives
        float bakeSunRadius=0; // baked angular radius in degrees (0 = hard)
        float bakeQuality=1; // 0 Fast, 1 Balanced, 2 High, 3 Ultra
        float bakeBounceCount=1; // total diffuse reflection orders (1-4)
        float bakeBounce=0; // optional bounded diffuse colour transfer, 0 to 1
        bool valid() const;
        bool set(const std::string& key,const std::string& value);
    };
    struct BlueprintDocument
    {
        struct InputValue { std::string pin,value; };
        struct Node { std::string id, kind, ref; float x=0,y=0; std::vector<InputValue> values{}; bool watch=false; std::string displayName{},comment{}; unsigned colour=0; std::string watchCondition{}; };
        struct Point { float x=0,y=0; };
        struct Link { size_t from=0,to=0; std::string output,input; std::vector<Point> route{}; };
        struct Comment { std::string title; std::vector<std::string> members; float x=0,y=0,width=0,height=0; unsigned colour=0; };
        struct Field { std::string name,type,value; bool initialized=false; bool exposed=false; };
        struct Graph
        {
            std::string owner,name,kind;
            std::vector<Node> nodes;
            std::vector<Link> links;
            std::vector<BlueprintPin> parameters{};
            std::string returnType="void";
            bool inlineMacro=false;
            bool sharedLibrary=false;
            bool collapsed=false; // private, function-backed editor subgraph
            std::string dataRole{}; // enum, struct or custom event
            std::string objectType{},objectMethod{}; // native object class and member; "constructor" for its constructor
            // Explicit imported fields live on the owner lifecycle entry graph.
            std::vector<Field> fields{};
            std::vector<Field> globals{};
            std::vector<Comment> comments{};
            std::string moduleOwner{}; // optional screen scope on Behaviour start graph
            std::string parentBehaviour{}; // shared parent class, on start only
            std::string widgetAsset{}; // stable authoring owner; runtime module remains owner
            bool widgetPrivate=false; // optional, legacy functions remain public
            BlueprintSceneLighting sceneLighting{}; // optional screen onEnter authoring defaults
        };
        const BlueprintTarget& target()const{return m_target;}
        const std::vector<std::string>& debugWatches()const{return m_debugWatches;}
        bool setDebugWatches(const std::vector<std::string>& names,std::string& error);
        bool setTarget(const BlueprintTarget& target);
        std::string name;
        std::string assetRoot; // external project directory, separate from graph history
        std::vector<Graph> graphs;
        struct ScreenManifest { std::string owner, source; };
        // Original screen.json bytes, optional for backwards-compatible v2 documents.
        std::vector<ScreenManifest> manifests;
        const std::string* screenManifest(const std::string& owner) const;
        const BlueprintSceneLighting* sceneLighting(const std::string& owner) const;
        bool setSceneLighting(const std::string& owner,const std::string& key,const std::string& value,std::string& error);
        bool importScreenManifest(const std::string& owner,const std::string& source,std::string& error);
        // Project-level reusable definitions. Native JSON source remains lossless;
        // the specific actor/widget editors will interpret it in later stages.
        struct VisualAsset
        {
            std::string id,kind,title,source;
            std::vector<std::string> dependencies;
            std::vector<Field> widgetFields{};
            bool independentScript=false;
        };
        const std::vector<VisualAsset>& visualAssets()const{return m_visualAssets;}
        const VisualAsset* visualAsset(const std::string& id)const;
        // Atomic replacement validates all references, including forward references.
        bool replaceVisualAssets(const std::vector<VisualAsset>& assets,std::string& error);
        bool createVisualAsset(const std::string& kind,std::string& id,std::string& error);
        bool animationPoseAsset(const std::string& id,PoseGraphAsset& asset,std::string& error) const;
        bool setAnimationPoseAsset(const std::string& id,const PoseGraphAsset& asset,std::string& error);
        bool animationStateAsset(const std::string& id,PoseStateMachine& machine,std::string& error) const;
        bool setAnimationStateAsset(const std::string& id,const PoseStateMachine& machine,std::string& error);
        bool cameraSequenceKeys(const std::string& id,std::vector<BlueprintCameraKey>& keys,std::string& error) const;
        bool setCameraSequenceKeys(const std::string& id,const std::vector<BlueprintCameraKey>& keys,std::string& error);
        bool promoteCameraSequence(size_t graph,size_t node,const std::string& title,const std::vector<BlueprintCameraKey>& keys,std::string& id,std::string& error);
        bool placeCameraSequence(const std::string& owner,const std::string& id,size_t& graph,size_t& node,std::string& error);
        bool renameVisualAsset(const std::string& id,const std::string& title,std::string& error);
        bool removeVisualAsset(const std::string& id,std::string& error);
        bool appendVisualWidget(const std::string& id,const std::string& kind,const std::string& label,std::string& error,const std::string& parent="",std::string* addedId=nullptr);
        bool wrapVisualWidget(const std::string& id,const std::string& widget,const std::string& container,std::string& error);
        bool replaceVisualWidgetContainer(const std::string& id,const std::string& widget,const std::string& container,std::string& error);
        bool visualWidgetPage(const std::string& id,std::string& source,std::string& error)const;
        bool deleteVisualWidget(const std::string& id,const std::string& widget,std::string& error);
        bool removeVisualWidgetComponent(const std::string& id,const std::string& widget,std::string& error);
        bool setVisualWidgetProperty(const std::string& id,const std::string& widget,const std::string& property,const std::string& value,std::string& error);
        bool setWidgetKey(const std::string& id,const std::string& widget,const std::string& track,const std::string& value,float time,std::string& error);
        bool positionVisualWidget(const std::string& id,const std::string& widget,const std::string& anchor,float x,float y,std::string& error);
        bool reparentVisualWidget(const std::string& id,const std::string& widget,const std::string& parent,std::string& error,int drop=0,bool flexible=false);
        struct WidgetPosition {std::string id;float x=0,y=0;};
        bool translateVisualWidgets(const std::string& id,const std::vector<WidgetPosition>& positions,std::string& error);
        bool translateVisualWidget(const std::string& id,const std::string& widget,float x,float y,std::string& error);
        struct WidgetDimensions {std::string id;float x=0,y=0,width=1,height=1;};
        bool resizeVisualWidgets(const std::string& id,const std::vector<WidgetDimensions>& dimensions,std::string& error);
        bool resizeVisualWidget(const std::string& id,const std::string& widget,float x,float y,float width,float height,std::string& error);
        bool duplicateVisualWidget(const std::string& id,const std::string& widget,std::string& created,std::string& error);
        bool moveVisualWidget(const std::string& id,const std::string& widget,int direction,std::string& error);
        // Native callbacks are ordinary typed screen function graphs.
        bool openVisualWidgetEvent(const std::string& owner,const std::string& id,const std::string& widget,const std::string& event,size_t& graph,std::string& error);
        bool clearVisualWidgetEvent(const std::string& id,const std::string& widget,const std::string& event,std::string& error);
        bool visualWidgetForOwner(const std::string& id,const std::string& owner,std::string& json,std::string& error)const;
        // Resolve explicit owners and migrate legacy callbacks/helpers without rewriting runtime symbols.
        std::vector<std::string> widgetGraphAssets() const;
        std::string widgetScriptClass(const std::string& asset) const;
        bool setWidgetIndependent(const std::string& asset,bool enabled,std::string& error);
        bool validateIndependentWidgets(std::string& error) const;
        bool visualWidgetUsesFunction(const std::string& owner,const std::string& functionName)const;
        bool terrainUsesFunction(const std::string& owner,const std::string& functionName)const;
        bool setVisualTheme(const std::string& page,const std::string& theme,std::string& error);
        bool visualWidgetTheme(const std::string& page,std::string& source,std::string& error)const;
        bool setVisualThemeProperty(const std::string& id,const std::string& style,const std::string& state,const std::string& property,const std::string& value,std::string& error);
        bool connectVisualWidget(const std::string& owner,const std::string& id,std::string& error);
        // Linked actor definitions use native entity JSON and a parent-first hierarchy.
        bool createVisualActorChild(const std::string& parentId,std::string& id,std::string& error);
        bool resetVisualActorOverrides(const std::string& id,std::string& error,size_t component=0);
        bool resetVisualActorProperty(const std::string& id,size_t component,const std::string& property,std::string& error);
        static bool supportsActorRootOverride(const std::string& property);
        bool hasActorRootOverride(const std::string& id,const std::string& property) const;
        bool resetActorRootOverride(const std::string& id,const std::string& property,std::string& error);
        bool resolveVisualActor(const std::string& id,std::string& json,std::vector<std::string>& keys,std::string& error)const;
        bool visualActorRoot(const std::string& id,std::string& json,std::string& error)const;
        bool visualActorSource(const std::string& id,std::string& json,std::string& error)const;
        bool visualActorRuntimeSource(const std::string& id,std::string& json,std::string& error)const;
        bool setVisualActorShape(const std::string& id,const std::string& shape,std::string& error,size_t component=0);
        bool appendVisualActorComponent(const std::string& id,size_t parent,const std::string& shape,const std::string& place,std::string& error);
        // Inspector properties use the native entity loader's names and units.
        // A nonempty startupClip is valid only with a nonempty model assignment.
        bool setVisualActorProperty(const std::string& id,size_t component,const std::string& property,const std::string& value,std::string& error,const std::string& startupClip={});
        bool visualActorInstance(const std::string& id,const std::string& owner,const std::vector<InputValue>& overrides,std::string& json,std::string& error)const;
        // Optional offline bake for a constant actor in a simple static scene. Does not mutate assets.
        bool bakeActorLightmap(const Graph& graph,size_t node,std::string& json,std::string& error,BlueprintBakeExport* offline=nullptr)const;
        bool visualActorForOwner(const std::string& id,const std::string& owner,std::string& json,std::string& error)const;
        bool editVisualActorPlacement(const std::string& owner,const std::string& nodeId,const std::string& property,const std::string& value,std::string& error);
        struct SceneActorEdit {std::string id,property,value;};
        bool editSceneActorTransforms(const std::string& owner,const std::vector<SceneActorEdit>& edits,std::string& error);
        bool editSceneActorProperties(const std::string& owner,const std::vector<std::pair<std::string,std::string>>& edits,const std::string& property,std::string& error);
        bool createPlacedPrimitive(const std::string& owner,const std::string& shape,const std::string& place,std::string& id,std::string& error);
        bool placeVisualActor(const std::string& owner,const std::string& id,const std::string& place,std::string& error);
        bool editSceneActorSet(const std::string& owner,const std::vector<std::string>& ids,bool duplicate,std::vector<std::string>& created,std::string& error);
        void create();
        bool load(const char* data,size_t size,std::string& error);
        bool serialize(std::string& result,std::string& error) const;
        bool move(size_t graph,size_t node,float x,float y);
        bool moveNodes(size_t graph,const std::vector<size_t>& nodes,float dx,float dy);
        bool arrange(size_t graph,std::string& error,const std::vector<float>& widths={});
        bool alignNodes(size_t graph,const std::vector<size_t>& nodes,bool horizontal,std::string& error);
        bool addComment(size_t graph,const std::vector<size_t>& nodes,const std::string& title,std::string& error);
        bool renameComment(size_t graph,size_t comment,const std::string& title,std::string& error);
        bool resizeComment(size_t graph,size_t comment,float x,float y,float width,float height);
        bool editComment(size_t graph,size_t comment,const std::string& title,unsigned colour,std::string& error,bool autoFit=false);
        bool deleteComment(size_t graph,size_t comment);
        bool insertRoutePoint(size_t graph,size_t link,size_t point,float x,float y);
        bool moveRoutePoint(size_t graph,size_t link,size_t point,float x,float y);
        bool deleteRoutePoint(size_t graph,size_t link,size_t point);
        bool addNode(size_t graph,const std::string& kind,float x,float y,std::string& error,const std::string& functionTarget="");
        bool placeContextNode(size_t graph,size_t existing,const std::string& pin,bool output,const std::string& kind,const std::string& reference,const std::string& otherPin,float x,float y,std::string& error);
        bool canAutoConvertPin(size_t graph,size_t from,const std::string& output,const std::string& toType) const;
        bool promotePin(size_t graph,size_t node,const std::string& pin,bool output,const std::string& variable,std::string& error);
        bool connectCompatible(size_t graph,size_t from,const std::string& output,size_t to,const std::string& input,std::string& error);
        bool canCallFunction(size_t graph,const std::string& target) const;
        bool addConnectedNode(size_t graph,size_t from,const std::string& output,const std::string& kind,float x,float y,std::string& error);
        bool editWidgetVariable(const std::string& asset,const std::string& command,std::string& error);
        bool addWidgetVariableNode(size_t graph,const std::string& name,bool setter,float x,float y,std::string& error);
        bool addVariableNode(size_t graph,const std::string& variableName,bool global,bool setter,float x,float y,std::string& error);
        bool deleteNode(size_t graph,size_t node,std::string& error);
        bool deleteNodes(size_t graph,const std::vector<size_t>& nodes,std::string& error);
        bool connect(size_t graph,size_t from,const std::string& output,size_t to,const std::string& input,std::string& error);
        bool disconnect(size_t graph,size_t node,const std::string& pin,bool output);
        bool setLiteral(size_t graph,size_t node,const std::string& value,std::string& error);
        bool toggleWatch(size_t graph,size_t node);
        bool setWatchCondition(size_t graph,size_t node,const std::string& condition,std::string& error);
        bool editTerrainGenerator(size_t graph,size_t terrain,const std::string& pin,const std::string& value,std::string& error);
        bool appendTerrainStroke(size_t graph,size_t terrain,unsigned mode,const std::vector<Point>& points,float radius,float amount,const std::string& color,std::string& error);
        bool appendTerrainBrush(size_t graph,size_t terrain,unsigned mode,float x,float z,float radius,float amount,const std::string& color,std::string& error);
        bool setInputValue(size_t graph,size_t node,const std::string& pin,const std::string& value,std::string& error);
        bool editNodeValues(size_t graph,size_t node,const std::vector<InputValue>& values,const std::string* literalValue,std::string& error,const std::string* displayName=nullptr,const std::string* comment=nullptr,const unsigned* colour=nullptr,const std::vector<std::string>& resetInputs={});
        bool disconnectNode(size_t graph,size_t node);
        bool moveConnection(size_t graph,size_t link,size_t node,const std::string& pin,bool output,std::string& error);
        std::string wireInsertType(size_t graph,size_t link) const;
        bool insertNodeOnWire(size_t graph,size_t link,size_t segment,const std::string& kind,const std::string& reference,const std::string& input,const std::string& output,float x,float y,std::string& error);
        std::string nodeDisplayName(size_t graph,const Node& node) const;
        bool clearInputValue(size_t graph,size_t node,const std::string& pin);
        // Constant four-point curves can be edited as a single undoable transaction.
        bool cubicPoints(size_t graph,size_t node,std::vector<std::string>& points,std::string& error)const;
        bool setCubicPoints(size_t graph,size_t node,const std::vector<std::string>& points,std::string& error);
        bool setJointProjection(size_t graph,size_t node,const std::string& pin,unsigned plane,float horizontal,float vertical,std::string& error);
        bool setReference(size_t graph,size_t node,const std::string& value,std::string& error);
        struct InputActionBinding { std::string name,key; unsigned button=14; };
        std::vector<InputActionBinding> inputActions() const;
        bool setInputAction(const std::string& action,const std::string& key,unsigned button,std::string& error);
        bool addFunction(const std::string& name,std::string& error,const std::string& owner="Screen",const std::string& widgetAsset="");
        const Graph* function(const std::string& owner,const std::string& name) const;
        std::vector<size_t> availableFunctionOverrides(const std::string& owner,const std::string& actor={}) const;
        bool createFunctionOverride(const std::string& owner,const std::string& actor,const std::string& name,size_t& index,std::string& error);
        const Graph* libraryFunction(const std::string& name) const;
        const Graph* dataType(const std::string& name) const;
        const Graph* objectMethod(const std::string& type,const std::string& method) const;
        const Graph* objectMethodGraph(const std::string& graphName) const;
        std::vector<const Graph*> dispatcherListeners(const std::string& owner,const std::string& signal) const;
        bool setSharedLibrary(size_t graph,bool enabled,std::string& error);
        bool setWidgetFunctionPrivate(size_t graph,bool enabled,std::string& error);
        bool exportLibrary(std::string& result,std::string& error) const;
        bool importLibrary(const char* bytes,size_t count,const std::string& owner,std::string& error);
        bool classAssignable(const std::string& from,const std::string& to) const;
        bool nodeSpec(const Graph& graph,const Node& node,BlueprintNodeSpec& spec) const;
        bool setFunctionSignature(size_t graph,const std::vector<BlueprintPin>& parameters,const std::string& returnType,std::string& error);
        bool editFunctionSignature(size_t graph,const std::string& signature,std::string& error);
        std::string functionSignature(size_t graph) const;
        bool addScreen(const std::string& id,std::string& error);
        bool addLevelEvents(const std::string& owner,std::string& error);
        bool openOwnerEvent(const std::string& owner,const std::string& event,size_t& index,std::string& error);
        bool setBehaviourParent(const std::string& owner,const std::string& parent,std::string& error);
        bool removeScreen(const std::string& id,std::string& error);
        std::vector<std::string> screens() const;
        std::vector<std::string> behaviours() const;
        bool addBehaviour(const std::string& name,std::string& error);
        std::string parentBehaviour(const std::string& owner)const;
        bool ensureActorComponentBehaviour(const std::string& id,size_t component,std::string& owner,std::string& error);
        bool createLaunchpadActor(std::string& id,std::string& error);
        bool actorMorphCurves(const std::string& id,size_t component,std::vector<NamedMorphCurve>& tracks,float& phase,std::string& error) const;
        bool actorMorphCurve(const std::string& id,size_t component,const std::string& target,MorphCurveDraft& draft,float& phase,std::string& owner,std::string& error,std::string* keyField=nullptr) const;
        bool removeActorMorphCurve(const std::string& id,size_t component,const std::string& target,size_t& graph,std::string& error);
        bool appendActorMorphCurve(const std::string& id,size_t component,const std::string& target,const MorphCurveDraft& draft,size_t& graph,std::string& error);
        bool setActorMorphTrackEnabled(const std::string& id,size_t component,const std::string& target,bool enabled,std::string& error);
        bool actorMorphTiming(const std::string& id,size_t component,float& duration,bool& loop,bool& autoPlay,std::string& error) const;
        bool editActorMorphTiming(const std::string& id,size_t component,float duration,bool loop,bool autoPlay,std::string& error);
        bool editActorMorphCurve(const std::string& id,size_t component,const std::string& target,const MorphCurveDraft& draft,float phase,size_t& graph,std::string& error);
        bool authorActorMorphCurve(const std::string& id,size_t component,const std::string& target,float peak,size_t& graph,std::string& error,const MorphCurveDraft* edited=nullptr,float phase=0.5f);
        bool authorActorAnimationStates(const std::string& id,size_t component,const std::string& initialClip,size_t& graph,std::string& error);
        bool authorActorBlend(const std::string& id,size_t component,const std::string& clipA,const std::string& clipB,float weight,size_t& graph,std::string& error,bool stateMachine=false,const std::string& middleClip={},const std::vector<std::string>& blendClips={},const std::vector<float>& blendPoints={},const std::vector<float>& planarY={},float cursorY=0.5f);
        bool ensureActorBehaviour(const std::string& id,std::string& owner,std::string& error);
        bool setActorFieldExposed(const std::string& owner,const std::string& field,bool enabled,std::string& error);
        std::string actorBehaviour(const std::string& id)const;
        std::vector<Field> actorSpawnFields(const std::string& id)const;
        bool validateBehaviourInheritance(std::string& error)const;
        // True only for a synchronous, preview-safe Construction call tree.
        bool validateEditorConstruction(const std::string& classOwner,std::string& error)const;
        bool removeBehaviour(const std::string& name,std::string& error);
        bool removeFunction(size_t graph,std::string& error);
        bool setInlineMacro(size_t graph,bool enabled,std::string& error);
        bool renameFunction(size_t graph,const std::string& functionName,std::string& error);
        bool duplicateFunction(size_t graph,const std::string& functionName,std::string& error);
        bool collapseToFunction(size_t graph,const std::vector<size_t>& nodes,const std::string& functionName,std::string& error,bool collapsed=false);
        bool expandCollapsed(size_t graph,size_t node,std::string& error);
        bool functions(std::string& error) const;
        // Named instance variables and function names are scoped to their owning screen.
        std::string moduleForOwner(const std::string& owner) const;
        const std::vector<Field>& moduleGlobals(const std::string& owner="") const;
        bool canAttach(const std::string& owner,const std::string& behaviour) const;
        bool editVariableDeclaration(const std::string& owner,const std::string& command,std::string& error);
        bool variables(std::vector<BlueprintPin>& values,std::string& error,const std::string& owner="Screen") const;
        bool undo();
        bool redo();
        bool dirty()const{return m_revision!=m_savedRevision;}
        bool canUndo()const{return !m_undo.empty();}
        bool canRedo()const{return !m_redo.empty();}
        bool isProject()const{return screens().size()>1;}
        void markSaved(){m_savedRevision=m_revision;}
        size_t revision()const{return m_revision;}
        void markRecovered(){m_revision=++m_nextRevision;}
    private:
        struct Edit { size_t graph; Graph state; size_t revision; std::vector<Graph> all; std::vector<ScreenManifest> manifests{}; std::vector<VisualAsset> visualAssets{}; BlueprintTarget target{}; std::vector<std::string> debugWatches{}; };
        void record(size_t graph);
        void recordGraphList();
        BlueprintTarget m_target;
        std::vector<std::string> m_debugWatches;
        std::vector<VisualAsset> m_visualAssets;
        std::vector<Edit> m_undo,m_redo;
        size_t m_revision=0,m_savedRevision=0,m_nextRevision=0;
        unsigned m_nextId=0,m_visualSerial=0;
    };
}
