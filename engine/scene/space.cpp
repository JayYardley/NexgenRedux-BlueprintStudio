#include "scene/space.h"
#include "scene/reflection_probe.h"
#include "scene/model_bake.h"
#include "scene/pose_graph_runtime.h"
#include "scene/pose_state_runtime.h"
#include "scene/offline_model_bake.h"
#include "base/log.h"
#include "scene/world.h"

#include <algorithm>
#include <math.h>
#include <string.h>

namespace nx
{
    // An animation that is several mixed by a number: its time then is how far through a step it is.
    constexpr int kBlended = -2;

    namespace
    {
        constexpr float kDegrees = 3.14159265f / 180.0f;
        constexpr gpu::Color kWhite = { 1, 1, 1, 1 };

        // How much a matrix enlarges, at most.
        float enlarges(const Mat4& m)
        {
            const float x = m.m[0] * m.m[0] + m.m[1] * m.m[1] + m.m[2] * m.m[2];
            const float y = m.m[4] * m.m[4] + m.m[5] * m.m[5] + m.m[6] * m.m[6];
            const float z = m.m[8] * m.m[8] + m.m[9] * m.m[9] + m.m[10] * m.m[10];
            return sqrtf(fmaxf(x, fmaxf(y, z)));
        }
    }

    namespace
    {
        void buildSolid(MeshData& d, Solid solid, u32 around)
        {
        switch (solid)
        {
        case Solid::Box: d.box({}, { 0.5f, 0.5f, 0.5f }, kWhite); break;
        case Solid::Sphere: d.sphere({}, 0.5f, around, kWhite); break;
        case Solid::Cylinder: d.cylinder({ 0, -0.5f, 0 }, 1, 0.5f, 0.5f, around, kWhite); break;
        case Solid::Cone: d.cylinder({ 0, -0.5f, 0 }, 1, 0.5f, 0, around, kWhite); break;
        case Solid::Torus: d.torus(0.35f, 0.15f, around, kWhite); break;
        case Solid::Capsule: d.capsule(0.5f, 0.5f, around, kWhite); break;
        default: d.plane(0.5f, 0.5f, 1, kWhite); break;
        }
        }
    }

    // --- Meshes that everyone uses ---

    bool SolidMeshes::make()
    {
        if (m_made || m_device == nullptr)
        {
            return m_made;
        }
        gpu::Device& device = *m_device;
        bool ok = true;
        for (u32 detail = 0; detail < 3; detail++)
        {
            static const u32 rounds[3] = { 28, 14, 8 };
            const u32 around = rounds[detail];
            for (u32 s = 1; s < static_cast<u32>(Solid::Count); s++)
            {
                MeshData d;
                buildSolid(d,static_cast<Solid>(s),around);
                m_meshes[s][detail] = device.createMesh(d.vertices.begin(), d.vertices.count(), d.indices.begin(), d.indices.count(), false);
                ok = ok && m_meshes[s][detail];
            }
        }
        MeshData square;
        square.quad({ -1, -1, 0 }, { 1, -1, 0 }, { 1, 1, 0 }, { -1, 1, 0 }, kWhite);
        m_square = device.createMesh(square.vertices.begin(), 4, square.indices.begin(), 6, false);
        // Seen from inside. Its colours are set by where it is drawn.
        MeshData dome;
        dome.sphere({}, 1, 20, kWhite);
        m_dome = device.createMesh(dome.vertices.begin(), dome.vertices.count(), dome.indices.begin(), dome.indices.count(), true);
        u8 soft[32 * 32 * 4];
        for (u32 i = 0; i < 32 * 32; i++)
        {
            const float dx = (static_cast<float>(i % 32) - 15.5f) / 15.0f, dy = (static_cast<float>(i / 32) - 15.5f) / 15.0f;
            const float left = 1 - sqrtf(dx * dx + dy * dy);
            soft[i * 4] = soft[i * 4 + 1] = soft[i * 4 + 2] = 255;
            soft[i * 4 + 3] = left > 0 ? static_cast<u8>(left * left * (3 - 2 * left) * 255) : 0;
        }
        m_soft = device.createTexture(gpu::rgbaTexture(soft, 32, 32));
        // Grey, a little lighter and darker, the same at each edge as at the other.
        constexpr u32 kGrain = 128;
        u8* grain = static_cast<u8*>(memAlloc(kGrain * kGrain * 4, MemTag::General));
        if (grain)
        {
            u32 random = 1234567;
            float level[kGrain];
            memset(level, 0, sizeof(level));
            for (u32 i = 0; i < kGrain * kGrain; i++)
            {
                const u32 x = i % kGrain, y = i / kGrain;
                random = random * 1664525u + 1013904223u;
                const float speck = static_cast<float>(random >> 24) / 255.0f - 0.5f;
                level[x] = level[x] * 0.6f + speck * 0.4f;
                const float wave = sinf(static_cast<float>(x) * 0.1963f + sinf(static_cast<float>(y) * 0.0982f) * 2) * sinf(static_cast<float>(y) * 0.1473f + sinf(static_cast<float>(x) * 0.0491f) * 3);
                const float v = 0.88f + level[x] * 0.28f + speck * 0.08f + wave * 0.05f;
                grain[i * 4] = grain[i * 4 + 1] = grain[i * 4 + 2] = static_cast<u8>(v < 0 ? 0 : v > 1 ? 255 : v * 255);
                grain[i * 4 + 3] = 255;
            }
            gpu::TextureData data = gpu::rgbaTexture(grain, kGrain, kGrain);
            data.mips = true;
            m_grain = device.createTexture(data);
            memFree(grain);
        }
        m_made = ok && m_grain && m_square && m_dome && m_soft;
        return m_made;
    }

    namespace
    {
    // Edges smoothed after they are drawn, as FXAA does: where the brightness changes sharply, which way the edge runs is
    // found, it is followed both ways to its ends, and each pixel takes in as much of its neighbour across the edge as it
    // is near where the edge crosses. Written once, in the words every GPU's effects have.
    const char kFxaa[] = R"(
float lumaOf(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }
float lumaAt(float2 uv) { return lumaOf(picture(uv).rgb); }

float4 effect(float2 uv, float4 color)
{
    float2 px = 1.0 / size;
    float4 middle = picture(uv);
    float lM = lumaOf(middle.rgb);
    float lN = lumaAt(uv + float2(0.0, -px.y));
    float lS = lumaAt(uv + float2(0.0, px.y));
    float lW = lumaAt(uv + float2(-px.x, 0.0));
    float lE = lumaAt(uv + float2(px.x, 0.0));
    float lo = min(lM, min(min(lN, lS), min(lW, lE)));
    float hi = max(lM, max(max(lN, lS), max(lW, lE)));
    float range = hi - lo;
    if (range < max(0.0312, hi * 0.125))
    {
        return middle;
    }
    float lNW = lumaAt(uv + float2(-px.x, -px.y));
    float lNE = lumaAt(uv + float2(px.x, -px.y));
    float lSW = lumaAt(uv + float2(-px.x, px.y));
    float lSE = lumaAt(uv + float2(px.x, px.y));
    float across = abs(-2.0 * lW + lNW + lSW) + 2.0 * abs(-2.0 * lM + lN + lS) + abs(-2.0 * lE + lNE + lSE);
    float down = abs(-2.0 * lN + lNW + lNE) + 2.0 * abs(-2.0 * lM + lW + lE) + abs(-2.0 * lS + lSW + lSE);
    float runsAcross = across >= down ? 1.0 : 0.0;   // 1: the edge runs across, and is crossed going up or down
    float l1 = lerp(lW, lN, runsAcross);
    float l2 = lerp(lE, lS, runsAcross);
    float g1 = abs(l1 - lM);
    float g2 = abs(l2 - lM);
    float crossing = lerp(px.x, px.y, runsAcross);
    float local = 0.5 * (l2 + lM);
    float gradient = g2;
    if (g1 >= g2)
    {
        crossing = -crossing;
        local = 0.5 * (l1 + lM);
        gradient = g1;
    }
    float2 along = lerp(float2(0.0, px.y), float2(px.x, 0.0), runsAcross);
    float2 edge = uv + lerp(float2(crossing * 0.5, 0.0), float2(0.0, crossing * 0.5), runsAcross);
    float2 uv1 = edge - along;
    float2 uv2 = edge + along;
    float e1 = lumaAt(uv1) - local;
    float e2 = lumaAt(uv2) - local;
    float enough = gradient * 0.25;
    float done1 = abs(e1) >= enough ? 1.0 : 0.0;
    float done2 = abs(e2) >= enough ? 1.0 : 0.0;
    for (int i = 0; i < 10; i++)
    {
        if (done1 > 0.5 && done2 > 0.5)
        {
            break;
        }
        float stride = i < 3 ? 1.0 : (i < 6 ? 2.0 : 4.0);
        if (done1 < 0.5)
        {
            uv1 -= along * stride;
            e1 = lumaAt(uv1) - local;
            done1 = abs(e1) >= enough ? 1.0 : 0.0;
        }
        if (done2 < 0.5)
        {
            uv2 += along * stride;
            e2 = lumaAt(uv2) - local;
            done2 = abs(e2) >= enough ? 1.0 : 0.0;
        }
    }
    float d1 = lerp(uv.y - uv1.y, uv.x - uv1.x, runsAcross);
    float d2 = lerp(uv2.y - uv.y, uv2.x - uv.x, runsAcross);
    float nearer = min(d1, d2);
    float span = d1 + d2;
    float offset = -nearer / max(span, 0.00001) + 0.5;
    float endLuma = d1 < d2 ? e1 : e2;
    float right = ((lM - local) < 0.0) != (endLuma < 0.0) ? 1.0 : 0.0;
    offset *= right;
    // What a pixel too small for the edge to cross takes in from all around it.
    float average = (2.0 * (lN + lS + lW + lE) + lNW + lNE + lSW + lSE) / 12.0;
    float sub = saturate(abs(average - lM) / range);
    sub = (-2.0 * sub + 3.0) * sub * sub;
    offset = max(offset, sub * sub * 0.75);
    // Blended with the pixel across the edge by hand, not by the GPU's filtering, which some pictures haven't.
    float2 toward = lerp(float2(crossing, 0.0), float2(0.0, crossing), runsAcross);
    return float4(lerp(middle.rgb, picture(uv + toward).rgb, saturate(offset)), middle.a);
}
)";
    }

    gpu::Effect SolidMeshes::fxaa()
    {
        if (!m_fxaaTried && m_device)
        {
            m_fxaaTried = true;
            char error[256] = "";
            m_fxaa = m_device->createEffect(gpu::EffectKind::Picture, kFxaa, error, sizeof(error));
            if (!m_fxaa && error[0])
            {
                NX_WARN("smoothing edges: %s", error);
            }
        }
        return m_fxaa;
    }

    void SolidMeshes::shutdown()
    {
        if (m_device == nullptr)
        {
            return;
        }
        m_made = false;
        m_device->destroyEffect(m_fxaa);
        m_fxaa = {};
        m_fxaaTried = false;
        for (auto& solid : m_meshes)
        {
            for (gpu::Mesh& mesh : solid)
            {
                m_device->destroyMesh(mesh);
                mesh = {};
            }
        }
        m_device->destroyMesh(m_square);
        m_device->destroyMesh(m_dome);
        m_device->destroyTexture(m_soft);
        m_device->destroyTexture(m_grain);
        m_device = nullptr;
    }

    void CustomMesh::release()
    {
        if (--refs == 0)
        {
            if (device)
            {
                device->destroyMesh(mesh);
            }
            destroy(this);
        }
    }

    u32 CustomMesh::newEdition()
    {
        static u32 editions = 0;
        editions = editions + 1 != 0 ? editions + 1 : 1;
        return editions;
    }

    void CustomMesh::upload()
    {
        if ((!changed && !moved) || device == nullptr)
        {
            return;
        }
        edition = newEdition();   // a new shape: hulls that follow it are made again
        data.bounds(middle, radius);
        if (!changed && dynamic && mesh)
        {
            // The same vertices, moved: written over where they are, as a wave or a flag does each frame.
            moved = false;
            device->updateMesh(mesh, data.vertices.begin(), data.vertices.count());
            return;
        }
        // Made again; to be written over from now on, once something has moved its vertices. Every hull of it is made again.
        made = edition;
        dynamic = dynamic || moved;
        changed = moved = false;
        device->destroyMesh(mesh);
        mesh = {};
        if (data.indices.count() >= 3)
        {
            mesh = device->createMesh(data.vertices.begin(), data.vertices.count(), data.indices.begin(), data.indices.count(), dynamic);
        }
    }

    // --- Components ---

    template <typename T>
    T* Space::get(GrowArray<T>& parts, u32 kind, u32 id)
    {
        const World::Entity* e = m_world.find(id);
        return e && e->parts3[kind] != kNone ? &parts[e->parts3[kind]] : nullptr;
    }

    template <typename T>
    T* Space::getOrAdd(GrowArray<T>& parts, u32 kind, u32 id, const T& fresh)
    {
        World::Entity* e = m_world.find(id);
        if (e == nullptr)
        {
            return nullptr;
        }
        u32& at = e->parts3[kind];
        if (at == kNone)
        {
            if (!parts.push(fresh))
            {
                return nullptr;
            }
            at = parts.count() - 1;
            parts[at].owner = id & 0xFFFF;
        }
        return &parts[at];
    }

    template <typename T>
    void Space::removePart(GrowArray<T>& parts, u32 kind, u32 index)
    {
        u32& at = m_world.m_entities[index].parts3[kind];
        if (at == kNone)
        {
            return;
        }
        parts.swapRemove(at);
        if (at < parts.count())
        {
            m_world.m_entities[parts[at].owner].parts3[kind] = at;
        }
        at = kNone;
    }

    Spatial* Space::spatial(u32 id)
    {
        Spatial fresh = {};
        fresh.turn = Quat();
        fresh.size = { 1, 1, 1 };
        fresh.bone = -1;
        Spatial* s = getOrAdd(m_spatials, 0, id, fresh);
        if (s)
        {
            transform(s->owner);
        }
        return s;
    }

    Spatial* Space::getSpatial(u32 id) { return get(m_spatials, 0, id); }

    Appearance* Space::appearance(u32 id)
    {
        Appearance fresh = {};
        fresh.color = kWhite;
        fresh.casts = true;
        fresh.rough = 1;
        fresh.animation = fresh.before = -1;
        fresh.speed = 1;
        spatial(id);
        return getOrAdd(m_appearances, 1, id, fresh);
    }

    Appearance* Space::getAppearance(u32 id) { return get(m_appearances, 1, id); }

    Copies* Space::copies(u32 id)
    {
        Appearance* a = appearance(id);
        if (a && a->copies == nullptr)
        {
            a->copies = create<Copies>(MemTag::General);
        }
        return a ? a->copies : nullptr;
    }

    Light3* Space::light(u32 id)
    {
        Light3 fresh = {};
        fresh.range = 5;
        fresh.outer = fresh.inner = -2;
        fresh.shadows = false;
        spatial(id);
        return getOrAdd(m_lights, 2, id, fresh);
    }

    Collider3* Space::collider(u32 id)
    {
        Collider3 fresh = {};
        fresh.half = { 0.5f, 0.5f, 0.5f };
        spatial(id);
        Collider3* c = getOrAdd(m_colliders, 3, id, fresh);
        if (c)
        {
            c->version = 0;  // whoever asks may be about to change it
        }
        return c;
    }

    Collider3* Space::getCollider(u32 id)
    {
        Collider3* c = get(m_colliders, 3, id);
        if (c)
        {
            c->version = 0;
        }
        return c;
    }

    Body3* Space::body(u32 id)
    {
        Body3 fresh = {};
        fresh.friction = 0.6f;
        fresh.ground = { 0, 1, 0 };
        spatial(id);
        return getOrAdd(m_bodies, 4, id, fresh);
    }

    Body3* Space::getBody(u32 id) { return get(m_bodies, 4, id); }

    void Space::freeAppearance(Appearance& a)
    {
        destroy(a.poseGraph);a.poseGraph=nullptr;
        destroy(a.pendingPoseGraph);a.pendingPoseGraph=nullptr;
        destroy(a.poseState);a.poseState=nullptr;
        destroy(a.pendingPoseState);a.pendingPoseState=nullptr;
        if (a.model)
        {
            m_assets.release(a.model);
        }
        if (a.texture)
        {
            m_assets.release(a.texture);
        }
        if(a.bakedLightmap){m_assets.release(a.bakedLightmap);a.bakedLightmap=nullptr;}
        if(a.bakedSurface&&m_solids&&m_solids->device())m_solids->device()->destroyMesh(a.bakedSurface);
        a.bakedSurface={};
        destroy(a.modelBake);a.modelBake=nullptr;a.bakedModelReady=a.bakedModelUv2=false;
        if (a.sprite)
        {
            m_assets.release(a.sprite);
            a.sprite = nullptr;
        }
        if (a.custom)
        {
            a.custom->release();
        }
        if (a.bent && m_solids)
        {
            m_solids->device()->destroyMesh(a.bent);
        }
        if (a.effect)
        {
            a.effect->release();
        }
        if (a.moves && a.moves->ragdoll)
        {
            dropRagdoll(a);
            memFree(a.moves->ragdoll);
        }
        memFree(a.moves);
        a.moves = nullptr;
        destroy(a.copies);
        a.copies = nullptr;
        a.model = a.texture = nullptr;
        a.custom = nullptr;
        a.effect = nullptr;
        a.bent = {};
    }

    void Space::removed(u32 index)
    {
        if (m_joints3.count())
        {
            unjoin(m_world.idOf(index));
        }
        const u32 look = m_world.m_entities[index].parts3[1];
        if (look != kNone)
        {
            freeAppearance(m_appearances[look]);
        }
        removePart(m_spatials, 0, index);
        removePart(m_appearances, 1, index);
        removePart(m_lights, 2, index);
        removePart(m_colliders, 3, index);
        removePart(m_bodies, 4, index);
        removePart(m_emitters, 5, index);
    }

    void Space::forget()
    {
        m_rigid.clear();
        m_touches.clear();
        m_touchesBefore.clear();
    }

    u32 Space::countGroup(u32 group) const
    {
        u32 count = 0;
        for (const Collider3& c : m_colliders)
        {
            count += c.group == group && visibleCollider(c);
        }
        return count;
    }

    void Space::clear()
    {
        m_cameraEntity=0;m_cameraUp={0,1,0};
        m_decals.clear();
        freeHulls();
        if (m_navMesh && m_solids)
        {
            m_solids->device()->destroyMesh(m_navMesh);
            m_navMesh = {};
        }
        if (m_debugMesh && m_solids)
        {
            m_solids->device()->destroyMesh(m_debugMesh);
            m_debugMesh = {};
        }
        m_debug.clear();
        freeCards();
        clearMists();
        clearVoxels();
        clearNav();
        for (const Waiting& w : m_waiting)
        {
            m_assets.release(w.sound);
        }
        m_waiting.clear();
        setSkyPicture(nullptr);
        resetReflectionProbe();
        clearEdits();
        forget();
        m_joints3.clear();
        gpu::Device* device = m_solids ? m_solids->device() : nullptr;
        m_waters.forgetMesh(device);
        m_particles.forgetMeshes(device);
        if (device) device->destroyMesh(m_editorGridMesh);
        m_editorGridMesh = {};
        clearParticles();
        m_hdr = false;
        m_hdrLook = {};
        while (m_chunks.count())
        {
            removeChunk(m_chunks.count() - 1);
        }
        letGoOfSource();
        m_landOn = false;
        m_fields.clear(device);
    }

    void Space::setModel(u32 id, Asset* model)
    {
        if (Appearance* a = appearance(id))
        {
            m_assets.addRef(model);
            destroy(a->poseGraph);a->poseGraph=nullptr;
            destroy(a->pendingPoseGraph);a->pendingPoseGraph=nullptr;
            destroy(a->poseState);a->poseState=nullptr;
            destroy(a->pendingPoseState);a->pendingPoseState=nullptr;
            destroy(a->modelBake);a->modelBake=nullptr;a->bakedModelReady=a->bakedModelUv2=false;
            if(a->bakedLightmap){m_assets.release(a->bakedLightmap);a->bakedLightmap=nullptr;}
            if(a->bakedSurface&&m_solids&&m_solids->device())m_solids->device()->destroyMesh(a->bakedSurface);
            a->bakedSurface={};
            if (a->model)
            {
                m_assets.release(a->model);
            }
            if (a->bent)
            {
                m_solids->device()->destroyMesh(a->bent);
                a->bent = {};
            }
            a->model = model;
            a->animation = a->before = -1;
            if (a->moves && a->moves->ragdoll)
            {
                dropRagdoll(*a);
                a->moves->ragdoll->leaving = 0;
            }
            if (a->moves)
            {
                a->moves->blendCount = 0;
                a->moves->layer = a->moves->lookBone = -1;
                for (int& bone : a->moves->reachBone)
                {
                    bone = -1;
                }
            }
        }
    }

    void Space::setTexture(u32 id, Asset* texture)
    {
        if (Appearance* a = appearance(id))
        {
            if (texture)
            {
                m_assets.addRef(texture);
            }
            if (a->texture)
            {
                m_assets.release(a->texture);
            }
            a->texture = texture;
        }
    }

    void Space::setCustom(u32 id, CustomMesh* mesh)
    {
        if (Appearance* a = appearance(id))
        {
            mesh->addRef();
            if (a->custom)
            {
                a->custom->release();
            }
            a->custom = mesh;
            a->solid = Solid::None;
        }
    }

    void Space::setSolid(u32 id, Solid solid)
    {
        if (Appearance* a = appearance(id))
        {
            a->solid = solid;
        }
    }

    void Space::setEffect(u32 id, EffectUse* effect)
    {
        if (Appearance* a = appearance(id))
        {
            if (effect)
            {
                effect->addRef();
            }
            if (a->effect)
            {
                a->effect->release();
            }
            a->effect = effect;
        }
    }

    bool Space::play(u32 id, const char* name, bool loop, float change)
    {
        Appearance* a = getAppearance(id);
        if (a == nullptr || a->model == nullptr || a->model->model == nullptr)
        {
            return false;
        }
        const int animation = a->model->model->findAnimation(name);
        if (animation < 0)
        {
            return false;
        }
        if(a->poseGraph||a->pendingPoseGraph||a->poseState||a->pendingPoseState)clearPoseGraph(id);
        if (animation != a->animation || (!loop && a->time >= a->model->model->animations[static_cast<u32>(animation)].length))
        {
            a->before = a->animation;
            a->beforeTime = a->time;
            a->change = a->changeFor = a->animation >= 0 ? change : 0;
            a->animation = animation;
            a->time = 0;
        }
        a->loop = loop;
        return true;
    }

    bool Space::setPoseGraph(u32 id,const PoseGraphDraft& graph,std::string& error)
    {
        auto* a=getAppearance(id);
        if(!a||!a->model||!a->model->model){error="Actor model is not loaded.";return false;}
        BoundPoseGraph candidate;
        if(!bindPoseGraph(graph,*a->model->model,candidate,error))return false;
        auto* instance=a->poseGraph;
        if(!instance)instance=create<PoseGraphInstance>(MemTag::Scene);
        if(!instance){error="Not enough memory for actor pose graph.";return false;}
        instance->graph=candidate;instance->playback=PoseGraphPlayback{};
        a->poseGraph=instance;
        destroy(a->poseState);a->poseState=nullptr;
        destroy(a->pendingPoseState);a->pendingPoseState=nullptr;
        destroy(a->pendingPoseGraph);a->pendingPoseGraph=nullptr;
        a->animation=a->before=-1;
        a->waiting[0]=0;a->time=a->beforeTime=a->change=a->changeFor=0;
        a->bentReady=false;
        error.clear();return true;
    }

    void Space::clearPoseGraph(u32 id)
    {
        auto* a=getAppearance(id);
        if(!a)return;
        destroy(a->poseGraph);a->poseGraph=nullptr;
        destroy(a->pendingPoseGraph);a->pendingPoseGraph=nullptr;
        destroy(a->poseState);a->poseState=nullptr;
        destroy(a->pendingPoseState);a->pendingPoseState=nullptr;
        a->bentReady=false;
    }

    bool Space::queuePoseGraph(u32 id,const PoseGraphDraft& graph,std::string& error)
    {
        auto* a=getAppearance(id);
        if(!a||!a->model){error="Animation Blueprint requires a model.";return false;}
        if(a->model->model)return setPoseGraph(id,graph,error);
        if(a->model->failed){error="Animation Blueprint model failed to load.";return false;}
        PoseGraphPlan plan;
        if(!compilePoseGraph(graph,plan,error))return false;
        auto* pending=create<PoseGraphDraft>(MemTag::Scene,graph);
        if(!pending){error="Not enough memory for pending Animation Blueprint.";return false;}
        clearPoseGraph(id);a->pendingPoseGraph=pending;
        error.clear();return true;
    }

    void Space::resolvePendingPoseGraph(Appearance& a)
    {
        if(!a.pendingPoseGraph)return;
        if(a.model&&!a.model->model&&!a.model->failed)return;
        auto* draft=a.pendingPoseGraph;a.pendingPoseGraph=nullptr;
        std::string error;
        if(!setPoseGraph(m_world.idOf(a.owner),*draft,error))
            NX_WARN("Animation Blueprint binding failed for actor %u: %s",a.owner,error.c_str());
        destroy(draft);
    }

    bool Space::setPoseStateMachine(u32 id,const PoseStateMachine& machine,std::string& error)
    {
        auto* a=getAppearance(id);
        if(!a||!a->model||!a->model->model){error="Actor model is not loaded.";return false;}
        auto* candidate=create<PoseStateInstance>(MemTag::Scene);
        if(!candidate){error="Not enough memory for animation state machine.";return false;}
        if(!bindPoseStateMachine(machine,*a->model->model,candidate->machine,error)||
           !resetPoseStateMachine(candidate->machine,candidate->playback))
        {destroy(candidate);if(error.empty())error="Invalid state machine entry.";return false;}
        clearPoseGraph(id);a->poseState=candidate;
        a->animation=a->before=-1;a->waiting[0]=0;
        a->time=a->beforeTime=a->change=a->changeFor=0;a->bentReady=false;
        error.clear();return true;
    }
    bool Space::queuePoseStateMachine(u32 id,const PoseStateMachine& machine,std::string& error)
    {
        auto* a=getAppearance(id);
        if(!a||!a->model){error="State machine requires a model.";return false;}
        if(a->model->model)return setPoseStateMachine(id,machine,error);
        if(a->model->failed){error="State machine model failed to load.";return false;}
        PoseStatePlan plan;if(!compilePoseStateMachine(machine,plan,error))return false;
        auto* pending=create<PendingPoseState>(MemTag::Scene,machine);
        if(!pending){error="Not enough memory for pending state machine.";return false;}
        clearPoseGraph(id);a->pendingPoseState=pending;error.clear();return true;
    }
    void Space::resolvePendingPoseState(Appearance& a)
    {
        if(!a.pendingPoseState)return;
        if(a.model&&!a.model->model&&!a.model->failed)return;
        auto* draft=a.pendingPoseState;a.pendingPoseState=nullptr;
        std::string error;
        if(!setPoseStateMachine(m_world.idOf(a.owner),draft->asset,error))
            NX_WARN("Animation state machine binding failed for actor %u: %s",a.owner,error.c_str());
        else
        {
            for(unsigned i=0;i<kPoseParameters;++i)a.poseState->playback.parameters[i]=draft->inputs.parameters[i];
            a.poseState->playback.requested=draft->inputs.requested;
        }
        destroy(draft);
    }
    bool Space::actorPoseParameter(u32 id,u32 parameter,float value)
    {
        auto* a=getAppearance(id);
        if(!a)return false;
        if(a->poseState)
        {
            if(!setPoseStateParameter(a->poseState->playback,parameter,value))return false;
            a->bentReady=false;return true;
        }
        return a->pendingPoseState&&a->model&&!a->model->failed&&setPoseStateParameter(a->pendingPoseState->inputs,parameter,value);
    }
    bool Space::actorPoseParameterNamed(u32 id,const std::string& name,float value)
    {
        auto* a=getAppearance(id);
        if(!a)return false;
        const auto* names=a->poseState?a->poseState->machine.parameterNames:a->pendingPoseState?a->pendingPoseState->asset.parameterNames:nullptr;
        if(!names)return false;
        const int parameter=poseParameterIndex(names,name);
        return parameter>=0&&actorPoseParameter(id,static_cast<u32>(parameter),value);
    }
    bool Space::actorRestartPoseClip(u32 id,const std::string& nodeId)
    {
        auto* a=getAppearance(id);
        if(!a)return false;
        bool restarted=false;
        if(a->poseState)
        {
            auto& instance=*a->poseState;
            if(instance.playback.state>=instance.machine.stateCount)return false;
            restarted=restartPoseClip(instance.machine.poses[instance.playback.state],instance.playback.current,nodeId);
        }
        else if(a->poseGraph)
            restarted=restartPoseClip(a->poseGraph->graph,a->poseGraph->playback,nodeId);
        if(restarted)a->bentReady=false;
        return restarted;
    }
    bool Space::actorRequestPoseState(u32 id,const char* state)
    {
        auto* a=getAppearance(id);
        if(!a||!state)return false;
        if(!a->poseState)
        {
            if(!a->pendingPoseState||!a->model||a->model->failed)return false;
            const int target=poseStateIndex(a->pendingPoseState->asset,state);
            if(target<0)return false;
            a->pendingPoseState->inputs.requested=target;return true;
        }
        auto& instance=*a->poseState;
        for(unsigned i=0;i<instance.machine.stateCount;++i)
            if(instance.machine.names[i]==state)return requestPoseState(instance.machine,instance.playback,i);
        return false;
    }
    bool Space::advanceActorPoseState(u32 id,float seconds)
    {
        auto* a=getAppearance(id);
        if(!a||!a->poseState||!a->model||a->poseState->machine.model!=a->model->model)return false;
        auto& instance=*a->poseState;
        if(!advancePoseStateMachine(instance.machine,instance.playback,seconds))return false;
        a->bentReady=false;return true;
    }
    std::string Space::actorPoseStateName(u32 id) const
    {
        const auto* a=const_cast<Space*>(this)->getAppearance(id);
        if(!a||!a->poseState)return {};
        const auto& p=*a->poseState;
        return p.playback.state<p.machine.stateCount?p.machine.names[p.playback.state]:std::string();
    }
    float Space::actorPoseStatePhase(u32 id) const
    {
        const auto* a=const_cast<Space*>(this)->getAppearance(id);
        return a&&a->poseState?a->poseState->playback.current.phase:0.f;
    }
    bool Space::actorPoseTransitioning(u32 id) const
    {
        const auto* a=const_cast<Space*>(this)->getAppearance(id);
        return a&&a->poseState&&a->poseState->playback.outgoing>=0;
    }
    bool Space::seekActorPoseGraph(u32 id,float phase)
    {
        auto* a=getAppearance(id);
        if(!a||!a->poseGraph||!seekPoseGraph(a->poseGraph->playback,phase))return false;
        a->bentReady=false;return true;
    }

    bool Space::actorPoseTransport(u32 id,bool playing,bool loop,float speed)
    {
        auto* a=getAppearance(id);
        if(!a||!a->poseGraph||!std::isfinite(speed)||speed<0)return false;
        auto& playback=a->poseGraph->playback;
        playback.playing=playing;playback.loop=loop;playback.speed=speed;
        return true;
    }

    void Space::pendingAnimation(u32 id, const char* name)
    {
        if (Appearance* a = getAppearance(id))
        {
            snprintf(a->waiting, sizeof(a->waiting), "%s", name);
        }
    }

    bool Space::played(u32 id) const
    {
        const Appearance* a = const_cast<Space*>(this)->getAppearance(id);
        if(a&&a->poseState)
        {
            const auto& p=*a->poseState;return p.playback.outgoing<0&&!p.playback.current.loop&&p.playback.current.phase>=1;
        }
        if(a&&a->poseGraph)
        {
            const auto& p=*a->poseGraph;
            return p.graph.duration==0||(!p.playback.loop&&p.playback.phase>=1);
        }
        if (a && a->animation == kBlended)
        {
            return false;
        }
        return a == nullptr || a->model == nullptr || a->model->model == nullptr || a->animation < 0 || (!a->loop && a->time >= a->model->model->animations[static_cast<u32>(a->animation)].length);
    }

    void Space::transform(u32 index)
    {
        const World::Entity& e = m_world.m_entities[index];
        if (e.parts3[0] == kNone)
        {
            return;
        }
        Spatial& s = m_spatials[e.parts3[0]];
        const Spatial* parent = e.parent != kNone && m_world.m_entities[e.parent].parts3[0] != kNone ? &m_spatials[m_world.m_entities[e.parent].parts3[0]] : nullptr;
        const u32 above = parent ? parent->version : 0;
        const float now[10] = { s.place.x, s.place.y, s.place.z, s.turn.x, s.turn.y, s.turn.z, s.turn.w, s.size.x, s.size.y, s.size.z };
        // One that follows a bone moves whenever the bone does, which may be every frame.
        Mat4 bone;
        const bool onBone = parent && s.boneName[0] && bonePose(m_world.idOf(e.parent), s, bone);
        if (!onBone && s.version && s.parentVersion == above && memcmp(now, s.made, sizeof(now)) == 0)
        {
            return;
        }
        memcpy(s.made, now, sizeof(now));
        s.parentVersion = above;
        s.version = ++m_version;
        s.world = compose(s.place, s.turn, s.size);
        if (parent)
        {
            s.world = onBone ? parent->world * bone * s.world : parent->world * s.world;
        }
    }

    // Where a bone of the model that `owner` shows is now, in that model's own space.
    bool Space::bonePose(u32 owner, Spatial& s, Mat4& out)
    {
        Appearance* a = getAppearance(owner);
        const ModelData* model = a && a->model && a->model->ready ? a->model->model : nullptr;
        if (model == nullptr || model->bones.count() == 0)
        {
            return false;
        }
        if (s.bone < 0 || static_cast<u32>(s.bone) >= model->bones.count() || strcmp(model->bones[static_cast<u32>(s.bone)].name, s.boneName) != 0)
        {
            s.bone = -1;
            for (u32 i = 0; i < model->bones.count(); i++)
            {
                s.bone = strcmp(model->bones[i].name, s.boneName) == 0 ? static_cast<int>(i) : s.bone;
            }
            if (s.bone < 0)
            {
                return false;
            }
        }
        Mat4 bones[kModelBones];
        poseOf(*a, bones);
        // What the vertices are given is the bone's pose undoing where it was at rest: put back, that is the bone.
        out = bones[s.bone] * model->bones[static_cast<u32>(s.bone)].inverseBind.inverse();
        return true;
    }

    bool Space::attachToBone(u32 id, u32 parent, const char* bone)
    {
        Spatial* s = spatial(id);
        if (s == nullptr || m_world.find(id) == nullptr || (parent && m_world.find(parent) == nullptr))
        {
            return false;
        }
        m_world.setParent(id, parent);
        s = getSpatial(id);
        snprintf(s->boneName, sizeof(s->boneName), "%s", bone ? bone : "");
        s->bone = -1;
        s->version = 0;
        transform(id & ((1u << World::kIndexBits) - 1));
        return true;
    }

    u32 Space::boneCount(u32 id)
    {
        const Appearance* a = getAppearance(id);
        return a && a->model && a->model->ready && a->model->model ? a->model->model->bones.count() : 0;
    }

    const char* Space::boneName(u32 id, u32 index)
    {
        return index < boneCount(id) ? getAppearance(id)->model->model->bones[index].name : "";
    }

    Vec3 Space::worldPlace(u32 id) const
    {
        const World::Entity* e = m_world.find(id);
        if (e == nullptr || e->parts3[0] == kNone)
        {
            return {};
        }
        const Spatial& own = m_spatials[e->parts3[0]];
        if (own.boneName[0] && e->parent != kNone)
        {
            // Where the bone last put it.
            return { own.world.m[12], own.world.m[13], own.world.m[14] };
        }
        Vec3 p = own.place;
        for (u32 at = e->parent; at != kNone; at = m_world.m_entities[at].parent)
        {
            const u32 part = m_world.m_entities[at].parts3[0];
            if (part != kNone)
            {
                const Spatial& up = m_spatials[part];
                p = up.place + up.turn.rotate({ p.x * up.size.x, p.y * up.size.y, p.z * up.size.z });
            }
        }
        return p;
    }

    // --- Every step ---

    bool Space::activateActorCamera(u32 actor,const char* componentName)
    {
        if(!m_world.alive(actor)||!componentName)return false;
        u32 selected=0,matches=0;
        m_world.eachEntity([&](u32 id,const World::Entity& entity)
        {
            const auto* camera=getSpatial(id);
            if(!camera||camera->cameraFov<=0||(*componentName&&strcmp(componentName,entity.name)!=0))return;
            for(u32 at=id;at;at=m_world.parentOf(at))
                if(at==actor){selected=id;++matches;break;}
        });
        if(matches!=1)return false;
        m_cameraEntity=selected;refreshActorCamera(false);return true;
    }

    void Space::refreshActorCamera(bool focus)
    {
        if(!m_cameraEntity)return;
        const auto* e=m_world.find(m_cameraEntity);const auto* camera=getSpatial(m_cameraEntity);
        if(!e||!camera||camera->cameraFov<=0){m_cameraEntity=0;m_cameraUp={0,1,0};return;}
        Vec3 forward=camera->turn.rotate({0,0,1}),up=camera->turn.rotate({0,1,0});
        for(u32 at=e->parent;at!=kNone;at=m_world.m_entities[at].parent)
        {
            const u32 part=m_world.m_entities[at].parts3[0];
            if(part!=kNone){forward=m_spatials[part].turn.rotate(forward);up=m_spatials[part].turn.rotate(up);}
        }
        m_from=worldPlace(m_cameraEntity);m_to=m_from+forward;m_cameraUp=up;m_angle=camera->cameraFov;
        if(focus){m_focusTo[m_focusCount<3?m_focusCount:3]=m_to;m_focus[m_focusCount<3?m_focusCount++:3]=m_from;}
    }

    void Space::update(float dt)
    {
        refreshActorCamera(true);
        m_look.exposureAdapt = 1 - expf(-dt * m_exposureSpeed);
        m_time += dt;
        if (m_debugOld)
        {
            m_debug.clear();
        }
        m_debugOld = true;
        listen(dt);
        stream();
        animate(dt);
        follow(dt);
        walk(dt);
        physics(dt);
        emitParticles(dt);
        moveParticles(dt);
    }

    void Space::animate(float dt)
    {
        m_animFrame++;
        for (Appearance& a : m_appearances)
        {
            resolvePendingPoseGraph(a);resolvePendingPoseState(a);
            if (a.waiting[0] && a.model && a.model->model)
            {
                const int found = a.model->model->findAnimation(a.waiting);
                a.waiting[0] = 0;
                if(found>=0||(!a.poseGraph&&!a.poseState))
                {
                    destroy(a.poseGraph);a.poseGraph=nullptr;
                    destroy(a.poseState);a.poseState=nullptr;
                    a.animation=found;a.time=0;a.loop=true;a.bentReady=false;
                }
            }
            if (a.model == nullptr || a.model->model == nullptr)
            {
                continue;
            }
            Moves* m = a.moves;
            if (m)
            {
                // The layer and the look come and go smoothly.
                if (m->layer >= 0)
                {
                    advance(a, m->layer, m->layerTime, dt, m->layerLoop);
                    m->layerWeight += m->layerRate * dt;
                    m->layerWeight = m->layerWeight > 1 ? 1 : m->layerWeight;
                    if (m->layerWeight <= 0)
                    {
                        m->layer = -1;
                        m->layerWeight = 0;
                    }
                }
                const float step = dt * 4;
                m->lookAmount += m->lookWanted > m->lookAmount ? fminf(step, m->lookWanted - m->lookAmount) : -fminf(step, m->lookAmount - m->lookWanted);
                for (u32 r = 0; r < Moves::kReaches; r++)
                {
                    float& amount = m->reachAmount[r];
                    amount += m->reachWanted[r] > amount ? fminf(step, m->reachWanted[r] - amount) : -fminf(step, amount - m->reachWanted[r]);
                    if (amount <= 0 && m->reachWanted[r] <= 0)
                    {
                        m->reachBone[r] = -1;
                    }
                }
                if (m->ragdoll)
                {
                    if (m->ragdoll->on)
                    {
                        followRagdoll(a);
                        a.bentReady = false;
                    }
                    m->ragdoll->leaving -= m->ragdoll->leaving > 0 ? dt : 0;
                }
            }
            if(a.poseState)
            {
                auto& instance=*a.poseState;
                if(instance.machine.model==a.model->model)advancePoseStateMachine(instance.machine,instance.playback,dt);
                const u32 every=a.detail==0?1u:a.detail==1?2u:4u;
                a.bentReady=a.bentReady&&(m_animFrame+a.owner)%every!=0;
                continue;
            }
            if(a.poseGraph)
            {
                auto& instance=*a.poseGraph;
                if(instance.graph.model==a.model->model)
                    advancePoseGraph(instance.graph,instance.playback,dt);
                // Preserve the native near/mid/far skinning cadence. Even a
                // paused base pose can have a moving native layer or controller.
                const u32 every=a.detail==0?1u:a.detail==1?2u:4u;
                a.bentReady=a.bentReady&&(m_animFrame+a.owner)%every!=0;
                continue;
            }
            if (a.animation == -1)
            {
                continue;
            }
            const float was = a.time, wasBefore = a.beforeTime;
            advance(a, a.animation, a.time, dt, a.loop);
            if (a.change > 0)
            {
                a.change -= dt;
                advance(a, a.before, a.beforeTime, dt, true);
            }
            if (m && m->root)
            {
                // How far the animation carried its highest bone, along the ground, moves the whole thing.
                Vec3 by = travelled(a, a.animation, was, a.time, a.loop && a.time < was);
                if (a.change > 0 && a.changeFor > 0 && a.before != -1)
                {
                    const float part = 1 - a.change / a.changeFor;
                    by = by * part + travelled(a, a.before, wasBefore, a.beforeTime, a.beforeTime < wasBefore) * (1 - part);
                }
                const World::Entity& e = m_world.m_entities[a.owner];
                if (e.parts3[0] != kNone && (by.x != 0 || by.z != 0))
                {
                    Spatial& s = m_spatials[e.parts3[0]];
                    const Vec3 moved = s.turn.rotate({ by.x * s.size.x, by.y * s.size.y, by.z * s.size.z });
                    Body3* body = e.parts3[4] != kNone ? &m_bodies[e.parts3[4]] : nullptr;
                    if (body && body->walker)
                    {
                        body->carried = body->carried + moved;
                    }
                    else
                    {
                        s.place = s.place + moved;
                    }
                }
            }
            // Bent again every frame when near; further away, every second or fourth, a few at a time.
            const u32 every = a.detail == 0 ? 1 : a.detail == 1 ? 2 : 4;
            a.bentReady = a.bentReady && (m_animFrame + a.owner) % every != 0;
        }
    }

    void Space::advance(const Appearance& a, int animation, float& time, float dt, bool loop) const
    {
        const float length = trackLength(a, animation);
        if (animation == kBlended)
        {
            // Its time is how far through a step it is, 0 to 1.
            time += length > 0 ? dt * a.speed / length : 0;
            time -= floorf(time);
            return;
        }
        time += dt * a.speed;
        if (loop && length > 0)
        {
            time = fmodf(time, length);
            time = time < 0 ? time + length : time;
        }
        else
        {
            time = time > length ? length : time;
        }
    }

    namespace
    {
        // Where `blendBy` falls among the points of a blend: which two, and how far from the first.
        void between(const Moves& m, u32& low, u32& high, float& part)
        {
            low = high = 0;
            part = 0;
            if (m.blendCount < 2 || m.blendBy <= m.blendAt[0])
            {
                return;
            }
            low = high = m.blendCount - 1;
            for (u32 i = 0; i + 1 < m.blendCount; i++)
            {
                if (m.blendBy < m.blendAt[i + 1])
                {
                    low = i;
                    high = i + 1;
                    const float span = m.blendAt[high] - m.blendAt[low];
                    part = span > 0 ? (m.blendBy - m.blendAt[low]) / span : 0;
                    return;
                }
            }
        }
    }

    float Space::trackLength(const Appearance& a, int animation) const
    {
        const ModelData& model = *a.model->model;
        if (animation == kBlended)
        {
            if (a.moves == nullptr || a.moves->blendCount == 0)
            {
                return 0;
            }
            u32 low, high;
            float part;
            between(*a.moves, low, high, part);
            const float x = model.animations[static_cast<u32>(a.moves->blend[low])].length;
            const float y = model.animations[static_cast<u32>(a.moves->blend[high])].length;
            return x + (y - x) * part;
        }
        return animation >= 0 && static_cast<u32>(animation) < model.animations.count() ? model.animations[static_cast<u32>(animation)].length : 0;
    }

    void Space::sampleTrack(const Appearance& a, int animation, float time, BonePose* out) const
    {
        const ModelData& model = *a.model->model;
        if (animation != kBlended)
        {
            model.sample(animation, time, out);
            return;
        }
        if (a.moves == nullptr || a.moves->blendCount == 0)
        {
            model.sample(-1, 0, out);
            return;
        }
        // Both at the same point of their steps.
        u32 low, high;
        float part;
        between(*a.moves, low, high, part);
        const int x = a.moves->blend[low], y = a.moves->blend[high];
        model.sample(x, time * model.animations[static_cast<u32>(x)].length, out);
        if (high != low && part > 0)
        {
            BonePose other[kModelBones];
            model.sample(y, time * model.animations[static_cast<u32>(y)].length, other);
            model.mix(out, other, part);
        }
    }

    int Space::rootOf(const Appearance& a, int animation) const
    {
        const ModelData& model = *a.model->model;
        if (animation == kBlended)
        {
            animation = a.moves && a.moves->blendCount ? a.moves->blend[0] : -1;
        }
        return animation >= 0 && static_cast<u32>(animation) < model.animations.count() ? model.animations[static_cast<u32>(animation)].root : -1;
    }

    Vec3 Space::travelled(const Appearance& a, int animation, float from, float to, bool wrapped) const
    {
        const ModelData& model = *a.model->model;
        const int root = rootOf(a, animation);
        if (root < 0)
        {
            return {};
        }
        BonePose pose[kModelBones];
        auto at = [&](float t) { sampleTrack(a, animation, t, pose); return pose[root].place; };
        Vec3 by = at(to) - at(from);
        if (wrapped)
        {
            // Round the end of the loop: to the end, then on from the start.
            const float end = animation == kBlended ? 1 : trackLength(a, animation);
            by = by + at(end) - at(0);
        }
        // Into the model's space, along the ground only.
        const int parent = model.bones[static_cast<u32>(root)].parent;
        if (parent >= 0)
        {
            Mat4 rest[kModelBones];
            model.sample(-1, 0, pose);
            model.place(pose, rest);
            by = rest[parent].transformDirection(by);
        }
        return { by.x, 0, by.z };
    }

    void Space::poseOf(const Appearance& a, Mat4* out) const
    {
        BonePose bones[kModelBones];
        posed(a, bones);
        a.model->model->finish(bones, out);
    }

    void Space::posed(const Appearance& a, BonePose* bones) const
    {
        const ModelData& model = *a.model->model;
        const bool state=a.poseState&&a.poseState->machine.model==&model;
        const bool graph=a.poseGraph&&a.poseGraph->graph.model==&model;
        if(state)
        {
            PoseGraphScratch scratch;
            if(!evaluatePoseStateLocals(a.poseState->machine,a.poseState->playback,scratch,bones))model.sample(-1,0,bones);
        }
        else if(graph)
        {
            PoseGraphScratch scratch;
            const auto* local=evaluatePoseGraphLocals(a.poseGraph->graph,a.poseGraph->playback.phase,scratch,nullptr,a.poseGraph->playback.elapsed,a.poseGraph->playback.clipOrigins);
            if(local)memcpy(bones,local,sizeof(BonePose)*model.bones.count());
            else model.sample(-1,0,bones);
        }
        else sampleTrack(a, a.animation, a.time, bones);
        if (!state&&!graph&&a.change > 0 && a.changeFor > 0)
        {
            BonePose was[kModelBones];
            sampleTrack(a, a.before, a.beforeTime, was);
            model.mix(was, bones, 1 - a.change / a.changeFor);
            memcpy(bones, was, sizeof(BonePose) * model.bones.count());
        }
        const Moves* m = a.moves;
        if (!state&&!graph&&m && m->root)
        {
            // Where the animation has carried it, the whole thing now is: the bone stays over the middle.
            int done = -1;
            for (const int track : { a.animation, a.before })
            {
                const int root = track != -1 ? rootOf(a, track) : -1;
                if (root < 0 || root == done)
                {
                    continue;
                }
                done = root;
                const ModelBone& bone = model.bones[static_cast<u32>(root)];
                Vec3 off = bones[root].place - bone.place;
                if (bone.parent >= 0)
                {
                    BonePose still[kModelBones];
                    Mat4 rest[kModelBones];
                    model.sample(-1, 0, still);
                    model.place(still, rest);
                    Vec3 flat = rest[bone.parent].transformDirection(off);
                    flat.y = 0;
                    off = rest[bone.parent].inverse().transformDirection(flat);
                }
                else
                {
                    off.y = 0;
                }
                bones[root].place = bones[root].place - off;
            }
        }
        if (m && m->ragdoll)
        {
            const Ragdoll& r = *m->ragdoll;
            if (r.on)
            {
                // Limp: where its bodies have fallen, and nothing else.
                ragdollPose(a, bones);
                return;
            }
            if (r.leaving > 0 && r.leaveFor > 0)
            {
                // Getting up: from where it lay into what it now plays.
                BonePose lay[kModelBones];
                memcpy(lay, r.last, sizeof(BonePose) * model.bones.count());
                model.mix(lay, bones, 1 - r.leaving / r.leaveFor);
                memcpy(bones, lay, sizeof(BonePose) * model.bones.count());
            }
        }
        if (m && m->layer >= 0 && m->layerWeight > 0)
        {
            BonePose over[kModelBones];
            model.sample(m->layer, m->layerTime, over);
            model.mix(bones, over, m->layerWeight, m->only);
        }
        for (u32 r = 0; m && r < Moves::kReaches; r++)
        {
            if (m->reachBone[r] >= 0 && m->reachAmount[r] > 0)
            {
                reachWith(a, bones, static_cast<u32>(m->reachBone[r]), m->reachAt[r], m->reachAmount[r]);
            }
        }
        if (m && m->lookBone >= 0 && m->lookAmount > 0 && static_cast<u32>(m->lookBone) < model.bones.count())
        {
            const World::Entity& e = m_world.m_entities[a.owner];
            if (e.parts3[0] != kNone)
            {
                // Its turn in the model's space, and at rest, from those above it.
                const u32 b = static_cast<u32>(m->lookBone);
                Quat now, rest, above;
                int chain[kModelBones];
                u32 count = 0;
                for (int at = static_cast<int>(b); at >= 0 && count < kModelBones; at = model.bones[static_cast<u32>(at)].parent)
                {
                    chain[count++] = at;
                }
                while (count)
                {
                    const u32 at = static_cast<u32>(chain[--count]);
                    if (at == b)
                    {
                        above = now;
                    }
                    now = now * bones[at].turn;
                    rest = rest * model.bones[at].turn;
                }
                Mat4 worlds[kModelBones];
                model.place(bones, worlds);
                const Vec3 head(worlds[b].m[12], worlds[b].m[13], worlds[b].m[14]);
                const Vec3 target = m_spatials[e.parts3[0]].world.inverse().transformPoint(m->lookAt);
                // The way it faces, which at rest is the model's front.
                const Vec3 facing = (now * rest.conjugate()).rotate({ 0, 0, 1 }).normalized();
                const Vec3 want = (target - head).normalized();
                const Vec3 axis = facing.cross(want);
                const float sine = axis.length();
                if (sine > 1e-4f)
                {
                    float angle = atan2f(sine, facing.dot(want));
                    const float most = 1.309f;   // 75 degrees
                    angle = (angle > most ? most : angle) * m->lookAmount;
                    const Quat turn = Quat::axisAngle(axis * (1 / sine), angle);
                    bones[b].turn = (above.conjugate() * turn * above * bones[b].turn).normalized();
                }
            }
        }
    }

    Moves* Space::moves(u32 id)
    {
        Appearance* a = getAppearance(id);
        if (a == nullptr)
        {
            return nullptr;
        }
        if (a->moves == nullptr)
        {
            a->moves = static_cast<Moves*>(memAlloc(sizeof(Moves), MemTag::General));
            if (a->moves)
            {
                *a->moves = Moves{};
                a->moves->layer = a->moves->layerBone = a->moves->lookBone = -1;
                for (int& bone : a->moves->reachBone)
                {
                    bone = -1;
                }
            }
        }
        return a->moves;
    }

    bool Space::blend(u32 id, const char* const* names, const float* at, u32 count, float change)
    {
        Appearance* a = getAppearance(id);
        if (a == nullptr || a->model == nullptr || a->model->model == nullptr || count == 0 || count > Moves::kBlends)
        {
            return false;
        }
        u8 found[Moves::kBlends];
        for (u32 i = 0; i < count; i++)
        {
            const int index = a->model->model->findAnimation(names[i]);
            if (index < 0 || index > 255)
            {
                return false;
            }
            found[i] = static_cast<u8>(index);
        }
        Moves* m = moves(id);
        if (m == nullptr)
        {
            return false;
        }
        if(a->poseGraph||a->pendingPoseGraph||a->poseState||a->pendingPoseState)clearPoseGraph(id);
        // Kept in order of where they are.
        for (u32 i = 0; i < count; i++)
        {
            m->blend[i] = found[i];
            m->blendAt[i] = at[i];
            for (u32 j = i; j > 0 && m->blendAt[j] < m->blendAt[j - 1]; j--)
            {
                const u8 x = m->blend[j];
                m->blend[j] = m->blend[j - 1];
                m->blend[j - 1] = x;
                const float y = m->blendAt[j];
                m->blendAt[j] = m->blendAt[j - 1];
                m->blendAt[j - 1] = y;
            }
        }
        m->blendCount = count;
        if (a->animation != kBlended)
        {
            a->before = a->animation;
            a->beforeTime = a->time;
            a->change = a->changeFor = a->animation != -1 ? change : 0;
            a->animation = kBlended;
            a->time = 0;
            a->loop = true;
        }
        return true;
    }

    bool Space::playLayer(u32 id, const char* name, const char* bone, bool loop, float change)
    {
        Appearance* a = getAppearance(id);
        if (a == nullptr || a->model == nullptr || a->model->model == nullptr)
        {
            return false;
        }
        const ModelData& model = *a->model->model;
        const int animation = model.findAnimation(name);
        int top = -1;
        for (u32 i = 0; i < model.bones.count(); i++)
        {
            top = strcmp(model.bones[i].name, bone) == 0 ? static_cast<int>(i) : top;
        }
        Moves* m = animation >= 0 && top >= 0 ? moves(id) : nullptr;
        if (m == nullptr)
        {
            return false;
        }
        // Asking again for what is playing does nothing.
        if (m->layer == animation && m->layerBone == top && m->layerRate >= 0 && (loop || m->layerTime < model.animations[static_cast<u32>(animation)].length))
        {
            m->layerLoop = loop;
            return true;
        }
        if (m->layer != animation || m->layerBone != top)
        {
            m->layerWeight = 0;
        }
        m->layer = animation;
        m->layerBone = top;
        m->layerTime = 0;
        m->layerLoop = loop;
        m->layerRate = change > 0 ? 1 / change : 1000;
        // The bone and every one that hangs from it.
        for (u32 i = 0; i < model.bones.count(); i++)
        {
            bool under = false;
            for (int at = static_cast<int>(i); at >= 0 && !under; at = model.bones[static_cast<u32>(at)].parent)
            {
                under = at == top;
            }
            m->only[i] = under;
        }
        return true;
    }

    void Space::stopLayer(u32 id, float change)
    {
        Appearance* a = getAppearance(id);
        if (a && a->moves && a->moves->layer >= 0)
        {
            a->moves->layerRate = change > 0 ? -1 / change : -1000;
        }
    }

    bool Space::layerPlayed(u32 id) const
    {
        const Appearance* a = const_cast<Space*>(this)->getAppearance(id);
        if (a == nullptr || a->moves == nullptr || a->moves->layer < 0 || a->model == nullptr || a->model->model == nullptr)
        {
            return true;
        }
        const Moves& m = *a->moves;
        return m.layerRate < 0 || (!m.layerLoop && m.layerTime >= a->model->model->animations[static_cast<u32>(m.layer)].length);
    }

    bool Space::reach(u32 id, const char* bone, const Vec3& place, float amount)
    {
        Appearance* a = getAppearance(id);
        if (a == nullptr || a->model == nullptr || a->model->model == nullptr)
        {
            return false;
        }
        const ModelData& model = *a->model->model;
        int found = -1;
        for (u32 i = 0; i < model.bones.count(); i++)
        {
            found = strcmp(model.bones[i].name, bone) == 0 ? static_cast<int>(i) : found;
        }
        Moves* m = found >= 0 && model.bones[static_cast<u32>(found)].parent >= 0 ? moves(id) : nullptr;
        if (m == nullptr)
        {
            return false;
        }
        // Its own slot, or a free one, or the faintest.
        u32 slot = Moves::kReaches;
        for (u32 r = 0; r < Moves::kReaches && slot == Moves::kReaches; r++)
        {
            slot = m->reachBone[r] == found ? r : slot;
        }
        for (u32 r = 0; r < Moves::kReaches && slot == Moves::kReaches; r++)
        {
            slot = m->reachBone[r] < 0 ? r : slot;
        }
        if (slot == Moves::kReaches)
        {
            slot = 0;
            for (u32 r = 1; r < Moves::kReaches; r++)
            {
                slot = m->reachAmount[r] < m->reachAmount[slot] ? r : slot;
            }
        }
        if (m->reachBone[slot] != found)
        {
            m->reachAmount[slot] = 0;
        }
        m->reachBone[slot] = found;
        m->reachAt[slot] = place;
        m->reachWanted[slot] = amount < 0 ? 0 : amount > 1 ? 1 : amount;
        return true;
    }

    // The two bones above a limb's end turned, by the law of cosines, so that the end is at a place; part of the way, by
    // amount. In the model's space, from the bones as they are.
    void Space::reachWith(const Appearance& a, BonePose* bones, u32 lower, const Vec3& place, float amount) const
    {
        const ModelData& model = *a.model->model;
        const World::Entity& e = m_world.m_entities[a.owner];
        const int up = model.bones[lower].parent;
        if (e.parts3[0] == kNone || up < 0)
        {
            return;
        }
        const u32 upper = static_cast<u32>(up);
        // Where the end is in the lower bone's space: at its first child, or as far again as it is from the upper.
        Vec3 end = bones[lower].place;
        for (u32 i = 0; i < model.bones.count(); i++)
        {
            if (model.bones[i].parent == static_cast<int>(lower))
            {
                end = bones[i].place;
                break;
            }
        }
        Mat4 worlds[kModelBones];
        model.place(bones, worlds);
        Quat turns[kModelBones];
        bool known[kModelBones] = {};
        const auto turnOf = [&](u32 b, auto&& self) -> Quat
        {
            if (!known[b])
            {
                const int p = model.bones[b].parent;
                turns[b] = p >= 0 ? self(static_cast<u32>(p), self) * bones[b].turn : bones[b].turn;
                known[b] = true;
            }
            return turns[b];
        };
        const Quat upperTurn = turnOf(upper, turnOf), lowerTurn = turnOf(lower, turnOf);
        const int above = model.bones[upper].parent;
        const Quat parentTurn = above >= 0 ? turnOf(static_cast<u32>(above), turnOf) : Quat();
        const Vec3 A(worlds[upper].m[12], worlds[upper].m[13], worlds[upper].m[14]);
        const Vec3 B(worlds[lower].m[12], worlds[lower].m[13], worlds[lower].m[14]);
        const Vec3 C = worlds[lower].transformPoint(end);
        const Vec3 T = m_spatials[e.parts3[0]].world.inverse().transformPoint(place);
        const float lab = (B - A).length(), lcb = (C - B).length();
        if (lab < 1e-4f || lcb < 1e-4f)
        {
            return;
        }
        const Vec3 at = T - A;
        const float lat = fminf(fmaxf((at).length(), fabsf(lab - lcb) + 1e-3f), lab + lcb - 1e-3f);
        const auto angle = [](const Vec3& x, const Vec3& y) { return acosf(fminf(1, fmaxf(-1, x.normalized().dot(y.normalized())))); };
        const Vec3 ac = C - A, ab = B - A;
        // Bent about the way across both; if they are in line, about the model's side.
        Vec3 axis = ac.cross(ab);
        if (axis.dot(axis) < 1e-10f)
        {
            axis = ac.cross(Vec3(0, 0, 1));
            axis = axis.dot(axis) < 1e-10f ? Vec3(1, 0, 0) : axis;
        }
        axis = axis.normalized();
        const float acab0 = angle(ac, ab), babc0 = angle(A - B, C - B);
        const float acab1 = acosf(fminf(1, fmaxf(-1, (lcb * lcb - lab * lab - lat * lat) / (-2 * lab * lat))));
        const float babc1 = acosf(fminf(1, fmaxf(-1, (lat * lat - lab * lab - lcb * lcb) / (-2 * lab * lcb))));
        const Quat r0 = Quat::axisAngle(axis, acab1 - acab0);
        const Quat r1 = Quat::axisAngle(axis, babc1 - babc0);
        // Then the whole limb swung so that the end points at the place.
        Vec3 swing = ac.cross(at);
        const float sine = swing.length();
        const Quat r2 = sine > 1e-6f ? Quat::axisAngle(swing * (1 / sine), angle(ac, at)) : Quat();
        const Quat newUpper = (r2 * r0 * upperTurn).normalized();
        const Quat newLower = (r2 * r0 * r1 * lowerTurn).normalized();
        const Quat upperLocal = (parentTurn.conjugate() * newUpper).normalized();
        const Quat lowerLocal = (newUpper.conjugate() * newLower).normalized();
        bones[upper].turn = Quat::slerp(bones[upper].turn, upperLocal, amount);
        bones[lower].turn = Quat::slerp(bones[lower].turn, lowerLocal, amount);
    }

    bool Space::lookAt(u32 id, const char* bone, const Vec3& place, float amount)
    {
        Appearance* a = getAppearance(id);
        if (a == nullptr || a->model == nullptr || a->model->model == nullptr)
        {
            return false;
        }
        const ModelData& model = *a->model->model;
        int found = -1;
        for (u32 i = 0; i < model.bones.count(); i++)
        {
            found = strcmp(model.bones[i].name, bone) == 0 ? static_cast<int>(i) : found;
        }
        Moves* m = found >= 0 ? moves(id) : nullptr;
        if (m == nullptr)
        {
            return false;
        }
        if (m->lookBone != found)
        {
            m->lookAmount = 0;
        }
        m->lookBone = found;
        m->lookAt = place;
        m->lookWanted = amount < 0 ? 0 : amount > 1 ? 1 : amount;
        return true;
    }

    // --- Seeing ---

    bool Space::toScreen(const Vec3& place, Vec2& out) const
    {
        const Mat4 m = m_lastView.projection * m_lastView.view;
        const float w = m.m[3] * place.x + m.m[7] * place.y + m.m[11] * place.z + m.m[15];
        const Vec3 p = m.transformPoint(place);
        if (w <= 0.001f)
        {
            return false;
        }
        out = { m_lastAt.x + (p.x / w * 0.5f + 0.5f) * m_lastSize.x, m_lastAt.y + (0.5f - p.y / w * 0.5f) * m_lastSize.y };
        return true;
    }

    Vec3 Space::rayThrough(const Vec2& screen) const
    {
        const float x = m_lastSize.x > 0 ? (screen.x - m_lastAt.x) / m_lastSize.x * 2 - 1 : 0;
        const float y = m_lastSize.y > 0 ? 1 - (screen.y - m_lastAt.y) / m_lastSize.y * 2 : 0;
        if (m_lastOrtho)
        {
            return m_lastView.forward;   // all alike
        }
        return (m_lastView.forward + m_lastView.right * x + m_lastView.up * y).normalized();
    }

    Vec3 Space::rayStart(const Vec2& screen) const
    {
        if (!m_lastOrtho)
        {
            return m_lastView.eye;
        }
        const float x = m_lastSize.x > 0 ? (screen.x - m_lastAt.x) / m_lastSize.x * 2 - 1 : 0;
        const float y = m_lastSize.y > 0 ? 1 - (screen.y - m_lastAt.y) / m_lastSize.y * 2 : 0;
        return m_lastView.eye + m_lastView.right * x + m_lastView.up * y - m_lastView.forward * m_far;
    }

    bool Space::pickSurface(u32 id,const Vec3& from,const Vec3& direction,float& distance,SurfaceTriangle* triangle)
    {
        auto* a=getAppearance(id);
        const auto* spatial=getSpatial(id);
        if(!a||!spatial||a->sprite||a->glowBall||a->color.a<=0)return false;
        const auto& world=spatial->world;
        const auto intersect=[&](const MeshData& mesh,const gpu::MeshVertex* vertices,u32 vertexCount,u32 first,u32 count,bool twoSided)
        {
            bool hit=false;
            if(first>mesh.indices.count()||count>mesh.indices.count()-first||!vertices)return false;
            for(u32 i=first;i+2<first+count;i+=3)
            {
                const auto ia=mesh.indices[i],ib=mesh.indices[i+1],ic=mesh.indices[i+2];
                if(ia>=vertexCount||ib>=vertexCount||ic>=vertexCount)continue;
                const auto point=[&](u32 j){const auto& v=vertices[j];return world.transformPoint({v.x,v.y,v.z});};
                const Vec3 p=point(ia),edge1=point(ib)-p,edge2=point(ic)-p;
                const Vec3 cross=direction.cross(edge2);
                const float det=edge1.dot(cross);
                // Selection is geometric; double-sided tests also allow mirrored transforms.
                (void)twoSided;
                if(fabsf(det)<1e-8f)continue;
                const float inv=1.f/det;
                const Vec3 delta=from-p;
                const float u=delta.dot(cross)*inv;if(u<0||u>1)continue;
                const Vec3 q=delta.cross(edge1);
                const float v=direction.dot(q)*inv;if(v<0||u+v>1)continue;
                const float t=edge2.dot(q)*inv;
                if(t>0&&t<distance){distance=t;hit=true;if(triangle)*triangle={p,p+edge1,p+edge2};}
            }
            return hit;
        };
        if(a->model)
        {
            const auto* model=a->model->model;if(!model)return false;
            const auto& mesh=model->mesh;
            const auto* vertices=mesh.vertices.begin();
            u32 count=mesh.vertices.count();
            gpu::MeshVertex* moved=nullptr;
            if(model->weights.count())
            {
                count=model->weights.count();
                moved=static_cast<gpu::MeshVertex*>(memAlloc(count*sizeof(gpu::MeshVertex),MemTag::Frame));
                if(!moved)return false;
                Mat4 bones[kModelBones];poseOf(*a,bones);model->bend(bones,moved);vertices=moved;
            }
            bool hit=false;const u32 detail=std::min(2u,static_cast<u32>(a->detail));
            for(const auto& part:model->parts)
                if(part.color.a>0&&intersect(mesh,vertices,count,part.first[detail],part.count[detail],part.twoSided))hit=true;
            if(moved)memFree(moved);
            return hit;
        }
        if(a->custom)
        {
            const auto& mesh=a->custom->data;
            return intersect(mesh,mesh.vertices.begin(),mesh.vertices.count(),0,mesh.indices.count(),a->twoSided);
        }
        if(a->solid==Solid::None||a->solid>=Solid::Count)return false;
        static const u32 rounds[3]={28,14,8};
        MeshData mesh;buildSolid(mesh,a->solid,rounds[std::min(2u,static_cast<u32>(a->detail))]);
        return intersect(mesh,mesh.vertices.begin(),mesh.vertices.count(),0,mesh.indices.count(),a->twoSided);
    }

    u32 Space::editorBonePositions(u32 id,Vec3 (&out)[kModelBones])
    {
        const auto* a=getAppearance(id);
        const auto* spatial=getSpatial(id);
        const auto* model=a&&a->model?a->model->model:nullptr;
        if(!spatial||!model||!model->bones.count()||model->bones.count()>kModelBones)return 0;
        BonePose locals[kModelBones];
        Mat4 transforms[kModelBones];
        posed(*a,locals);
        model->place(locals,transforms);
        for(u32 i=0;i<model->bones.count();++i)
            out[i]=spatial->world.transformPoint(transforms[i].transformPoint({0,0,0}));
        return model->bones.count();
    }

    bool Space::editorMeshBounds(u32 id,Vec3& low,Vec3& high)
    {
        auto* a=getAppearance(id);const auto* spatial=getSpatial(id);
        if(!a||!spatial||a->sprite||a->glowBall||a->color.a<=0)return false;
        bool found=false;
        const auto include=[&](const gpu::MeshVertex* vertices,u32 count)
        {
            if(!vertices)return;
            for(u32 i=0;i<count;++i)
            {
                const auto& v=vertices[i];const auto p=spatial->world.transformPoint({v.x,v.y,v.z});
                if(!found){low=high=p;found=true;}
                else {low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};}
            }
        };
        if(a->model)
        {
            const auto* model=a->model->model;if(!model)return false;
            if(model->weights.count())
            {
                const auto count=model->weights.count();auto* moved=static_cast<gpu::MeshVertex*>(memAlloc(count*sizeof(gpu::MeshVertex),MemTag::Frame));
                if(!moved)return false;
                Mat4 bones[kModelBones];poseOf(*a,bones);model->bend(bones,moved);include(moved,count);memFree(moved);
            }
            else include(model->mesh.vertices.begin(),model->mesh.vertices.count());
        }
        else if(a->custom)include(a->custom->data.vertices.begin(),a->custom->data.vertices.count());
        else if(a->solid!=Solid::None&&a->solid<Solid::Count){MeshData mesh;buildSolid(mesh,a->solid,14);include(mesh.vertices.begin(),mesh.vertices.count());}
        return found;
    }

    void Space::boundsOf(const Appearance& a, const Mat4& world, Vec3& middle, float& radius) const
    {
        Copies* c = a.copies;
        if (c == nullptr || c->each.count() == 0)
        {
            oneBounds(a, world, middle, radius);
            return;
        }
        // Round all of them, made again when they change, or what one is has come.
        Vec3 m;
        float r;
        oneBounds(a, Mat4(), m, r);
        if (c->stale || c->madeFor != r)
        {
            Vec3 low(1e30f, 1e30f, 1e30f), high(-1e30f, -1e30f, -1e30f);
            for (const gpu::MeshCopy& one : c->each)
            {
                const Vec3 at = one.world.transformPoint(m);
                const float reach = r * enlarges(one.world);
                low = Vec3(fminf(low.x, at.x - reach), fminf(low.y, at.y - reach), fminf(low.z, at.z - reach));
                high = Vec3(fmaxf(high.x, at.x + reach), fmaxf(high.y, at.y + reach), fmaxf(high.z, at.z + reach));
            }
            c->middle = (low + high) * 0.5f;
            c->radius = (high - low).length() * 0.5f;
            c->madeFor = r;
            c->stale = false;
        }
        middle = world.transformPoint(c->middle);
        radius = c->radius * enlarges(world);
    }

    namespace
    {
        Copies::Ball ballOf(const gpu::MeshCopy& one, const Vec3& look, float lookRadius)
        {
            return { one.world.transformPoint(look), lookRadius * enlarges(one.world) };
        }

        // The ball holds the other.
        void hold(Copies::Ball& ball, const Copies::Ball& other)
        {
            const Vec3 d = other.middle - ball.middle;
            const float reach = sqrtf(d.dot(d)) + other.radius;
            if (reach > ball.radius)
            {
                ball.radius = reach;
            }
        }
    }

    void Copies::moved(u32 index)
    {
        if (!sorted || index >= balls.count())
        {
            changed();
            return;
        }
        const Ball ball = ballOf(each[index], lookMiddle, lookRadius);
        balls[index] = ball;
        hold(cells[cellOf[index]].ball, ball);
        if (!stale)
        {
            Ball all = { middle, radius };
            hold(all, ball);
            radius = all.radius;
        }
    }

    void Copies::sort(const Vec3& look, float radiusOfLook)
    {
        lookMiddle = look;
        lookRadius = radiusOfLook;
        const u32 count = each.count();
        balls.clear();
        cellOf.clear();
        order.clear();
        cells.clear();
        float lowX = 1e30f, lowZ = 1e30f, highX = -1e30f, highZ = -1e30f;
        for (const gpu::MeshCopy& one : each)
        {
            const Ball ball = ballOf(one, look, radiusOfLook);
            if (!balls.push(ball))
            {
                return;
            }
            lowX = fminf(lowX, ball.middle.x);
            highX = fmaxf(highX, ball.middle.x);
            lowZ = fminf(lowZ, ball.middle.z);
            highZ = fmaxf(highZ, ball.middle.z);
        }
        // Up to 32 cells each way, about 64 copies to a cell where there are few.
        const u32 across = count < 64 ? 1 : std::min(32u, static_cast<u32>(sqrtf(static_cast<float>(count) / 64.0f)) + 1);
        const float wide = fmaxf(highX - lowX, 1e-3f) / static_cast<float>(across), deep = fmaxf(highZ - lowZ, 1e-3f) / static_cast<float>(across);
        if (!cells.reserve(across * across) || !cellOf.reserve(count) || !order.reserve(count))
        {
            return;
        }
        cells.resize(across * across);
        cellOf.resize(count);
        order.resize(count);
        for (Cell& cell : cells)
        {
            cell = { { {}, -1 }, 0, 0 };
        }
        for (u32 i = 0; i < count; i++)
        {
            const u32 x = std::min(across - 1, static_cast<u32>((balls[i].middle.x - lowX) / wide));
            const u32 z = std::min(across - 1, static_cast<u32>((balls[i].middle.z - lowZ) / deep));
            cellOf[i] = z * across + x;
            cells[cellOf[i]].count++;
        }
        u32 first = 0;
        for (Cell& cell : cells)
        {
            cell.first = first;
            first += cell.count;
            cell.count = 0;
        }
        for (u32 i = 0; i < count; i++)
        {
            Cell& cell = cells[cellOf[i]];
            order[cell.first + cell.count++] = i;
        }
        // Each cell's ball: round the middle of its box, holding every copy's.
        for (Cell& cell : cells)
        {
            if (cell.count == 0)
            {
                continue;
            }
            Vec3 low(1e30f, 1e30f, 1e30f), high(-1e30f, -1e30f, -1e30f);
            for (u32 k = cell.first; k < cell.first + cell.count; k++)
            {
                const Vec3& m = balls[order[k]].middle;
                low = Vec3(fminf(low.x, m.x), fminf(low.y, m.y), fminf(low.z, m.z));
                high = Vec3(fmaxf(high.x, m.x), fmaxf(high.y, m.y), fmaxf(high.z, m.z));
            }
            cell.ball = { (low + high) * 0.5f, 0 };
            for (u32 k = cell.first; k < cell.first + cell.count; k++)
            {
                hold(cell.ball, balls[order[k]]);
            }
        }
        sorted = true;
    }

    void Space::drawEach(const Appearance& a, const gpu::MeshDraw& draw, bool shadow, const ModelPart* part, u32 detail)
    {
        gpu::Device& device = *m_solids->device();
        if (a.copies == nullptr || a.copies->each.count() == 0)
        {
            device.drawMesh(draw);
            return;
        }
        // Each copy where it is in the world: those out of view left out, and for shadows, those beyond where they
        // fall. With Space::copyDetail, each at its own level of detail, as an entity of its own would be, and left
        // out when too small to see. Sorted once for all the parts of its model, a cell of them at a time.
        Copies& c = *a.copies;
        const bool levels = m_copyDetail && !shadow && (part || a.solid != Solid::None);
        if (c.seenStamp != m_drawStamp)
        {
            c.seenStamp = m_drawStamp;
            for (auto& level : c.seen)
            {
                level.clear();
            }
            Vec3 m;
            float r;
            oneBounds(a, Mat4(), m, r);
            if (!c.sorted || c.lookRadius != r || !(c.lookMiddle == m))
            {
                c.sort(m, r);
            }
            const bool look = !shadow && m_seeingSet;
            const bool near = shadow && m_shadowReach > 0;
            const float grows = enlarges(draw.world);
            // Whether a ball, in the world, is to be drawn, and at what level.
            const auto wanted = [&](const Copies::Ball& local, u32& level)
            {
                const Vec3 middle = draw.world.transformPoint(local.middle);
                const float radius = local.radius * grows;
                if (near)
                {
                    const Vec3 d = middle - m_shadowFocus;
                    const float within = m_shadowReach + radius;
                    return d.dot(d) < within * within;
                }
                if (!look)
                {
                    return true;
                }
                if (!m_seeing.sees(middle, radius))
                {
                    return false;
                }
                if (!m_copyDetail)
                {
                    return true;
                }
                const Vec3 d = middle - m_from;
                const float size = radius / (m_editorOrthoHalfHeight > 0 ? m_editorOrthoHalfHeight : m_ortho > 0 ? m_seeingTall : fmaxf(sqrtf(d.dot(d)) - radius, 0.1f) * m_seeingTall);
                if (size <= 0.004f)
                {
                    return false;   // too small to see, as an entity would be
                }
                if (levels)
                {
                    level = size > kDetailEnough[0] ? 0 : size > kDetailEnough[1] ? 1 : 2;
                }
                return true;
            };
            const auto take = [&](u32 index, u32 level)
            {
                gpu::MeshCopy placed;
                placed.world = draw.world * c.each[index].world;
                placed.tint = c.each[index].tint;
                c.seen[level].push(placed);
            };
            if (c.sorted)
            {
                for (const Copies::Cell& cell : c.cells)
                {
                    u32 level = detail;
                    if (cell.count == 0 || !wanted({ cell.ball.middle, cell.ball.radius }, level))
                    {
                        continue;
                    }
                    for (u32 k = cell.first; k < cell.first + cell.count; k++)
                    {
                        const u32 index = c.order[k];
                        level = detail;
                        if (wanted(c.balls[index], level))
                        {
                            take(index, level);
                        }
                    }
                }
            }
            else
            {
                for (u32 index = 0; index < c.each.count(); index++)
                {
                    u32 level = detail;
                    if (wanted(ballOf(c.each[index], m, r), level))
                    {
                        take(index, level);
                    }
                }
            }
        }
        for (u32 level = 0; level < 3; level++)
        {
            if (c.seen[level].count() == 0)
            {
                continue;
            }
            gpu::MeshDraw d = draw;
            if (part)
            {
                d.first = part->first[level];
                d.count = part->count[level];
            }
            else if (a.solid != Solid::None && !a.custom)
            {
                d.mesh = m_solids->get(a.solid, level);
            }
            device.drawCopies(d, c.seen[level].begin(), c.seen[level].count());
        }
    }

    void Space::oneBounds(const Appearance& a, const Mat4& world, Vec3& middle, float& radius) const
    {
        Vec3 local;
        radius = 0.87f;
        if (a.model)
        {
            radius = a.model->model ? a.model->model->radius : 0;
            local = a.model->model ? a.model->model->middle : Vec3();
        }
        else if (a.custom)
        {
            radius = a.custom->radius;
            local = a.custom->middle;
        }
        middle = world.transformPoint(local);
        radius *= enlarges(world);
    }

    // Each point of the model, where its bones have put it.
    bool Space::bend(Appearance& a)
    {
        const ModelData& model = *a.model->model;
        gpu::Device& device = *m_solids->device();
        if (a.bentReady && a.bent)
        {
            return true;
        }
        const u32 count = model.weights.count();
        gpu::MeshVertex* moved = static_cast<gpu::MeshVertex*>(memAlloc(count * sizeof(gpu::MeshVertex), MemTag::Frame));
        if (moved == nullptr)
        {
            return static_cast<bool>(a.bent);
        }
        Mat4 bones[kModelBones];
        poseOf(a, bones);
        model.bend(bones, moved);
        if (a.bent)
        {
            device.updateMesh(a.bent, moved, count);
        }
        else
        {
            a.bent = device.createMesh(moved, count, model.mesh.indices.begin(), model.mesh.indices.count(), true);
        }
        memFree(moved);
        a.bentReady = true;
        return static_cast<bool>(a.bent);
    }

    void Space::pickLights(const gpu::View& view, const Vec3& middle, float radius, gpu::MeshDraw& draw) const
    {
        // The strongest few that reach it: as many as the GPU lights a mesh with.
        const u32 most = m_solids && m_solids->device() ? std::min(m_solids->device()->lightsPerMesh(), gpu::kMeshLights) : 4;
        float strengths[gpu::kMeshLights] = {};
        for (u32 i = 0; i < view.lightCount; i++)
        {
            const gpu::PointLight& l = view.lights[i];
            const Vec3 d = l.place - middle;
            const float far = sqrtf(d.dot(d)) - radius;
            if (far >= l.range)
            {
                continue;
            }
            const float strength = (1 - (far > 0 ? far : 0) / l.range) * (l.color.r + l.color.g + l.color.b);
            u32 slot = draw.lightCount;
            if (slot == most)
            {
                for (u32 k = 0; k < most; k++)
                {
                    slot = slot == most || strengths[k] < strengths[slot] ? k : slot;
                }
                if (strengths[slot] >= strength)
                {
                    continue;
                }
            }
            else
            {
                draw.lightCount++;
            }
            strengths[slot] = strength;
            draw.lights[slot] = static_cast<u8>(i);
        }
    }

    // Do at most one model per ordinary draw; consume its recipe whether
    // it succeeds or falls back. No repeated per-frame lighting calculation.
    void Space::prepareBakedModel(gpu::Device& device)
    {
        for(auto& a:m_appearances)
        {
            if(!a.modelBake||!a.model||!a.model->ready)continue;
            auto* recipe=a.modelBake;a.modelBake=nullptr;
            const auto part=m_world.m_entities[a.owner].parts3[0];
            const auto* model=a.model->model;
            if(model&&part!=kNone&&!a.model->failed&&recipe->staticEligible(*model)&&
                !a.custom&&!a.sprite&&!a.effect&&!a.copies&&!a.impostor&&!a.sway&&!a.glow&&a.blend==gpu::Blend::None&&
                memcmp(a.bakedAt.m,m_spatials[part].world.m,sizeof(a.bakedAt.m))==0)
            {
                MeshData mesh;
                const bool separate=device.seesDepth()&&device.supportsLightmapUv();
                const bool wantAtlas=device.seesDepth()&&(separate||!a.texture)&&!a.bakedLightmap&&recipe->atlasEligible(*model,separate);
                FileData cached;
                const bool haveCache=recipe->cachePath[0]&&m_assets.platform().readFile(recipe->cachePath,cached,MemTag::General)&&cached.size<=OfflineModelBake::maxBytes;
                if(wantAtlas)
                {
                    GrowArray<u8,MemTag::General> pixels;u32 side=0;
                    GrowArray<gpu::LightmapUv,MemTag::General> uv2;
                    const bool decoded=haveCache&&OfflineModelBake::decode(cached.data,cached.size,*model,a.bakedAt,*recipe,true,separate,mesh,pixels,uv2,side)&&side;
                    if(decoded||recipe->atlas(model->mesh,a.bakedAt,mesh,pixels,side,separate?&uv2:nullptr,model))
                    {
                        const u32 height=pixels.count()==side*side*16?side*4:side;
                        Asset* atlas=m_assets.generatedTexture(pixels.begin(),side,height);
                        if(atlas)
                        {
                            a.bakedSurface=separate?device.createLightmapMesh(mesh.vertices.begin(),uv2.begin(),mesh.vertices.count(),mesh.indices.begin(),mesh.indices.count()):
                                device.createMesh(mesh.vertices.begin(),mesh.vertices.count(),mesh.indices.begin(),mesh.indices.count(),false);
                            if(a.bakedSurface){a.bakedLightmap=atlas;a.bakedModelReady=true;a.bakedModelUv2=separate;}
                            else m_assets.release(atlas);
                        }
                    }
                }
                if(!a.bakedModelReady&&recipe->eligible(*model))
                {
                    GrowArray<u8,MemTag::General> unusedPixels;GrowArray<gpu::LightmapUv,MemTag::General> unusedUv;u32 unusedSide=0;
                    const bool decoded=haveCache&&OfflineModelBake::decode(cached.data,cached.size,*model,a.bakedAt,*recipe,false,false,mesh,unusedPixels,unusedUv,unusedSide);
                    if(decoded||recipe->mesh(model->mesh,a.bakedAt,mesh))
                    {
                    a.bakedSurface=device.createMesh(mesh.vertices.begin(),mesh.vertices.count(),mesh.indices.begin(),mesh.indices.count(),false);
                    a.bakedModelReady=static_cast<bool>(a.bakedSurface);
                    }
                }
            }
            destroy(recipe);return;
        }
    }

    // Either what is solid, or what can be seen through.
    void Space::drawAppearance(const Appearance& a, u32 detail, const gpu::View& view, bool shadow, bool see)
    {
        m_drawStamp++;   // its copies sorted again
        gpu::Device& device = *m_solids->device();
        const Mat4& world = m_spatials[m_world.m_entities[a.owner].parts3[0]].world;
        gpu::MeshDraw draw;
        draw.world = world;
        if (a.sway != 0 && (m_wind.x != 0 || m_wind.z != 0))
        {
            // Leant downwind, more the higher up: the base stays where it is. Gusts roll along the way the wind
            // blows, so a wood moves as a wave, and a sheared matrix needs nothing of the device.
            const float along = (world.m[12] * m_wind.x + world.m[14] * m_wind.z) * 0.12f;
            const float t = view.time;
            const float gust = (sinf(t * 1.3f - along) * 0.55f + sinf(t * 2.9f - along * 1.7f + world.m[12]) * 0.2f + 0.35f) * a.sway;
            const float kx = gust * m_wind.x, kz = gust * m_wind.z;
            for (u32 c = 0; c < 3; c++)
            {
                draw.world.m[c * 4 + 0] += kx * world.m[c * 4 + 1];
                draw.world.m[c * 4 + 2] += kz * world.m[c * 4 + 1];
            }
        }
        draw.color = a.color;
        draw.glow = a.glow;
        draw.shine = a.shine;
        if (a.material)
        {
            draw.physical = true;
            draw.metal = a.metal;
            draw.rough = a.rough;
        }
        draw.blend = a.blend;
        draw.depthWrite = a.blend == gpu::Blend::None;
        draw.cull = a.twoSided ? gpu::Cull::None : gpu::Cull::Back;
        draw.repeat = a.repeat;
        draw.lines = m_lines && !shadow;
        if (a.effect && a.effect->works())
        {
            a.effect->bind(device);
            draw.effect = a.effect->asset->effect;
            draw.values = a.effect->values;
        }
        const bool ownTexture = a.texture && a.texture->ready && !a.texture->failed;
        if (ownTexture)
        {
            draw.texture = a.texture->texture;
        }
        if (!shadow)
        {
            Vec3 middle;
            float radius;
            boundsOf(a, world, middle, radius);
            pickLights(view, middle, radius, draw);
        }
        // Baked untextured planes use a small light texture; textured
        // planes and boxes use prelit vertices, preserving original skin UVs.
        // Neither needs an extra pass or a new shader on low-memory targets.
        const bool bakeValid=!shadow&&(a.solid==Solid::Plane||a.solid==Solid::Box)&&!a.model&&!a.custom&&!a.sprite&&!a.effect&&!a.copies&&
            a.blend==gpu::Blend::None&&a.glow==0&&a.sway==0&&!a.impostor&&
            memcmp(a.bakedAt.m,world.m,sizeof(world.m))==0;
        const bool bakedSkin=bakeValid&&(!a.texture||ownTexture)&&a.bakedSurface;
        const bool bakedPlain=bakeValid&&!a.texture&&a.bakedLightmap&&a.bakedLightmap->ready&&!a.bakedLightmap->failed;
        if(bakedSkin||bakedPlain)
        {
            if(bakedPlain){draw.texture=a.bakedLightmap->texture;draw.repeat=false;}
            draw.lit=false;draw.physical=false;draw.glow=1;draw.shine=0;draw.lightCount=0;
        }
        const bool through = a.blend != gpu::Blend::None;
        if (a.model)
        {
            const ModelData* model = a.model->model;
            if (model == nullptr)
            {
                return;
            }
            const bool atlas=a.bakedLightmap&&a.bakedModelReady;
            const bool atlasValid=!atlas||((a.bakedModelUv2||!a.texture)&&a.bakedLightmap->ready&&!a.bakedLightmap->failed);
            const bool prelit=!shadow&&a.bakedModelReady&&a.bakedSurface&&atlasValid&&(!a.texture||ownTexture)&&!a.custom&&!a.sprite&&!a.effect&&!a.copies&&
                !a.impostor&&!a.sway&&!a.glow&&a.blend==gpu::Blend::None&&memcmp(a.bakedAt.m,world.m,sizeof(world.m))==0;
            draw.mesh = prelit?a.bakedSurface:model->weights.count() ? a.bent : model->gpuMesh;
            if (!draw.mesh)
            {
                return;
            }
            for (const ModelPart& part : model->parts)
            {
                if ((part.see || through) != see)
                {
                    continue;
                }
                gpu::MeshDraw d = draw;
                d.first = part.first[detail];
                d.count = part.count[detail];
                d.color = { a.color.r * part.color.r, a.color.g * part.color.g, a.color.b * part.color.b, a.color.a * part.color.a };
                d.glow = a.glow;   // its own light is in its emissive, lit physically
                d.indoors = part.indoors;
                d.cull = part.twoSided ? gpu::Cull::None : draw.cull;
                if (part.see)
                {
                    d.blend = a.blend == gpu::Blend::None ? gpu::Blend::Alpha : a.blend;
                    d.depthWrite = false;
                }
                if (!ownTexture && part.texture >= 0)
                {
                    d.texture = model->textures[static_cast<u32>(part.texture)].texture;
                    d.repeat = true;
                }
                // Its own material, lit physically; its maps repeated, as glTF's are unless it says.
                d.physical = true;
                d.repeat = true;
                d.metal = part.metal;
                d.rough = part.rough;
                d.normalStrength = part.normalStrength;
                d.occlusionStrength = part.occlusionStrength;
                d.emissive = part.emissive;
                auto map = [&](int which) { return which >= 0 ? model->textures[static_cast<u32>(which)].texture : gpu::Texture(); };
                d.normalMap = map(part.normalMap);
                d.materialMap = map(part.materialMap);
                d.emissiveMap = map(part.emissiveMap);
                d.occlusionMap = map(part.occlusionMap);
                if(prelit)
                {
                    const bool physicalAtlas=atlas&&a.bakedModelUv2&&!ModelBake::diffusePart(part);
                    if(!physicalAtlas){d.lit=false;d.physical=false;d.glow=1;d.shine=0;d.lightCount=0;}
                    if(atlas){if(a.bakedModelUv2)d.lightmap=a.bakedLightmap->texture;else{d.texture=a.bakedLightmap->texture;d.repeat=false;}}
                }
                drawEach(a, d, shadow, &part, detail);
            }
            return;
        }
        if (through != see)
        {
            return;
        }
        draw.mesh = bakedSkin ? a.bakedSurface : a.custom ? a.custom->mesh : a.solid != Solid::None ? m_solids->get(a.solid, detail) : gpu::Mesh();
        if (draw.mesh)
        {
            drawEach(a, draw, shadow, nullptr, a.custom ? 0 : detail);
        }
    }

    // Everything solid, as rays see it: each model's parts, meshes and shapes, and each of their copies, wherever they
    // are, in view or not, as what is out of view casts shadows and shows in what shines.
    bool Space::traceRays(gpu::Device& device)
    {
        m_rayThings.clear();
        const auto add = [&](const Appearance& a, gpu::RayThing t)
        {
            if (a.copies == nullptr || a.copies->each.count() == 0)
            {
                m_rayThings.push(t);
                return;
            }
            const Mat4 world = t.world;
            const gpu::Color color = t.color;
            for (const gpu::MeshCopy& one : a.copies->each)
            {
                t.world = world * one.world;
                t.color = { color.r * one.tint.r, color.g * one.tint.g, color.b * one.tint.b, color.a * one.tint.a };
                m_rayThings.push(t);
            }
        };
        for (Appearance& a : m_appearances)
        {
            const World::Entity& e = m_world.m_entities[a.owner];
            if (!a.casts || a.glowBall || a.sprite || !e.shown || e.dying || e.parts3[0] == kNone || a.blend != gpu::Blend::None || a.color.a <= 0)
            {
                continue;
            }
            gpu::RayThing t;
            t.world = m_spatials[e.parts3[0]].world;
            t.color = a.color;
            t.emissive = { a.color.r * a.glow, a.color.g * a.glow, a.color.b * a.glow, 1 };
            t.glows = a.glow > 0;
            t.metal = a.material ? a.metal : 0;
            t.rough = a.material ? a.rough : 1;
            if (a.model)
            {
                const ModelData* model = a.model->model;
                if (model == nullptr)
                {
                    continue;
                }
                if (model->weights.count())
                {
                    bend(a);
                }
                t.mesh = model->weights.count() ? a.bent : model->gpuMesh;
                if (!t.mesh)
                {
                    continue;
                }
                for (const ModelPart& part : model->parts)
                {
                    if (part.see)
                    {
                        continue;
                    }
                    gpu::RayThing p = t;
                    p.first = part.first[0];
                    p.count = part.count[0];
                    p.color = { a.color.r * part.color.r, a.color.g * part.color.g, a.color.b * part.color.b, a.color.a * part.color.a };
                    p.emissive = { part.emissive.r, part.emissive.g, part.emissive.b, 1 };
                    p.metal = part.metal;
                    p.rough = part.rough;
                    add(a, p);
                }
                continue;
            }
            t.mesh = a.custom ? a.custom->mesh : a.solid != Solid::None ? m_solids->get(a.solid, 0) : gpu::Mesh();
            if (t.mesh)
            {
                add(a, t);
            }
        }
        traceLand();
        traceVoxels();
        // The field, as triangles standing in for it, where it isn't repeated for ever.
        if (m_fields.field().count && m_fields.field().repeat <= 0)
        {
            gpu::RayThing t;
            t.standIn = true;
            t.mesh = m_fields.triangles(device, m_time);
            if (t.mesh)
            {
                m_rayThings.push(t);
            }
            for (u32 i = 0; i < m_fields.field().count; i++)
            {
                const gpu::FieldShape& s = m_fields.field().shapes[i];
                if (s.kind == gpu::FieldKind::Plane && s.operation == gpu::FieldOperation::Join)
                {
                    t.mesh = m_solids->get(Solid::Plane, 0);
                    t.world = compose({ m_from.x, s.place.y, m_from.z }, Quat(), Vec3(1, 1, 1) * (m_fields.field().farthest * 2));
                    t.color = s.color;
                    m_rayThings.push(t);
                }
            }
        }
        return m_rayThings.count() && device.traceScene(m_rayThings.begin(), m_rayThings.count());
    }

    void Space::finishReflectionCapture()
    {
        if(m_probeTarget){m_assets.release(m_probeTarget);m_probeTarget=nullptr;}
        m_probeFaces.free();m_probeHdrFaces.free();m_probeHdr=false;m_probeSchedule.reset();
        if(m_probeSlot<2){auto& probe=m_probes[m_probeSlot];probe.attempted=true;probe.lastAttempt=m_time;}
        m_probeSlot=kNone;
    }

    void Space::clearReflectionSlot(u32 slot)
    {
        if(m_probeSlot==slot)finishReflectionCapture();
        auto& probe=m_probes[slot];
        if(m_solids&&m_solids->device())
        {
            if(probe.picture)m_solids->device()->destroyTexture(probe.picture);
            if(m_probeBlend)m_solids->device()->destroyTexture(m_probeBlend);
        }
        m_probeBlend={};m_probeBlendStep=kNone;m_probeBlendRetry=0;
        probe.picture={};probe.pixels.free();probe.hdrPixels.free();probe.owner=0;probe.weight=0;probe.radius=0;probe.attempted=false;probe.lastAttempt=0;
    }

    void Space::resetReflectionProbe()
    {
        finishReflectionCapture();
        clearReflectionSlot(0);clearReflectionSlot(1);
        m_probeWarmup=0;m_probeCapturing=false;
    }

    void Space::updateReflectionProbe(Canvas& canvas,gpu::Device& device)
    {
        // Never allocate capture memory on original Xbox or nested target draws.
        if(m_probeCapturing||canvas.inTarget()||!device.seesDepth()||m_editorOrthoHalfHeight>0||m_ortho>0)return;
        using namespace reflectionProbe;
        struct Candidate {u32 owner=0;Vec3 position,half;float weight=0,ambient=0,refresh=0,radius=0;};
        Candidate selected[2];
        for(const auto& spatial:m_spatials)
        {
            if(spatial.probeRadius<=0)continue;
            const auto& entity=m_world.m_entities[spatial.owner];
            if(!entity.shown||entity.dying)continue;
            const Vec3 at(spatial.world.m[12],spatial.world.m[13],spatial.world.m[14]);
            const Vec3 delta=at-m_from;
            const float weight=influence(delta.dot(delta),spatial.probeRadius);
            if(weight<=0||weight<=selected[1].weight)continue;
            const Candidate next{m_world.idOf(spatial.owner),at,spatial.probeHalf,weight,spatial.probeAmbient,spatial.probeRefresh,spatial.probeRadius};
            if(weight>selected[0].weight){selected[1]=selected[0];selected[0]=next;}
            else selected[1]=next;
        }
        if(!selected[0].owner)
        {
            if(m_probes[0].owner||m_probes[1].owner)resetReflectionProbe();
            return;
        }
        for(u32 slot=0;slot<2;++slot)
            if(m_probes[slot].owner&&m_probes[slot].owner!=selected[0].owner&&m_probes[slot].owner!=selected[1].owner)
                clearReflectionSlot(slot);
        // Keep slot identity stable when the camera changes nearest order.
        for(const auto& candidate:selected)
        {
            if(!candidate.owner)continue;
            u32 slot=0;
            if(m_probes[1].owner==candidate.owner||(m_probes[0].owner&&m_probes[0].owner!=candidate.owner))slot=1;
            auto& probe=m_probes[slot];
            const Vec3 moved=candidate.position-probe.position;
            if(probe.owner!=candidate.owner||moved.dot(moved)>.0625f)
            {
                clearReflectionSlot(slot);probe.owner=candidate.owner;probe.position=candidate.position;
            }
            probe.half=candidate.half;probe.weight=candidate.weight;probe.ambient=candidate.ambient;probe.refresh=candidate.refresh;probe.radius=candidate.radius;
        }
        if(m_probeWarmup<12){++m_probeWarmup;return;}
        if(m_probeSlot==kNone)
        {
            // Fill missing probes before refreshing an existing one.
            for(u32 pass=0;pass<2&&m_probeSlot==kNone;++pass)
            {
                float best=0;
                for(u32 slot=0;slot<2;++slot)
                {
                    const auto& probe=m_probes[slot];
                    if(probe.owner&&(!probe.picture||pass!=0)&&probe.weight>best&&refreshDue(probe.attempted,probe.refresh,m_time,probe.lastAttempt))
                    {m_probeSlot=slot;best=probe.weight;}
                }
            }
            if(m_probeSlot==kNone)return;
            if(device.supportsHdrProbe()&&m_probeHdrFaces.reserve(6*faceBytes))
            {
                m_probeTarget=m_assets.target(side,side,true);
                if(m_probeTarget){m_probeHdr=true;m_probeHdrFaces.resize(6*faceBytes);}
                else m_probeHdrFaces.free();
            }
            if(!m_probeHdr)
            {
                m_probeTarget=m_assets.target(side,side);
                if(!m_probeTarget||!m_probeFaces.reserve(6*faceBytes)){finishReflectionCapture();return;}
                m_probeFaces.resize(6*faceBytes);
            }
        }
        auto& probe=m_probes[m_probeSlot];
        // Do not render a new face until the previous one has been read.
        // Keeping the target across views lets the GPU finish earlier work.
        if(m_probeSchedule.phase==CapturePhase::Read)
        {
            const u32 face=m_probeSchedule.face;
            if(!m_probeTarget){finishReflectionCapture();return;}
            const bool read=m_probeHdr?device.readHdrProbe(m_probeTarget->texture,m_probeHdrFaces.begin()+face*faceBytes,faceBytes*sizeof(float)):
                device.readTarget(m_probeTarget->texture,m_probeFaces.begin()+face*faceBytes,faceBytes);
            if(!read){finishReflectionCapture();return;}
            m_probeSchedule.advance();
            if(m_probeSchedule.phase==CapturePhase::Assemble)
            {
                m_assets.release(m_probeTarget);m_probeTarget=nullptr;
            }
            return;
        }
        if(m_probeSchedule.phase==CapturePhase::Assemble)
        {
            // Reuse the face array's ownership for the completed panorama.
            // Free faces before the subsequent upload; no extra persistent
            // scratch allocation and no partial update of the live probe.
            if(m_probeHdr)
            {
                GrowArray<float,MemTag::General> pixels;
                if(!pixels.reserve(panoramaBytes)){finishReflectionCapture();return;}
                pixels.resize(panoramaBytes);
                assembleHdr(m_probeHdrFaces.begin(),pixels.begin(),m_probePendingSky,m_probePendingGround);
                m_probeHdrFaces.swap(pixels);
            }
            else
            {
                GrowArray<u8,MemTag::General> pixels;
                if(!pixels.reserve(panoramaBytes)){finishReflectionCapture();return;}
                pixels.resize(panoramaBytes);
                assemble(m_probeFaces.begin(),pixels.begin(),m_probePendingSky,m_probePendingGround);
                m_probeFaces.swap(pixels);
            }
            m_probeSchedule.advance();return;
        }
        if(m_probeSchedule.phase==CapturePhase::Upload)
        {
            const auto picture=m_probeHdr?device.createHdrProbeTexture(m_probeHdrFaces.begin(),width,height):
                device.createProbeTexture(m_probeFaces.begin(),width,height);
            if(picture)
            {
                if(probe.picture)device.destroyTexture(probe.picture);
                probe.picture=picture;probe.sky=m_probePendingSky;probe.ground=m_probePendingGround;
                if(m_probeHdr){probe.pixels.free();probe.hdrPixels.swap(m_probeHdrFaces);}
                else{probe.hdrPixels.free();probe.pixels.swap(m_probeFaces);}
                m_probeBlendStep=kNone;m_probeBlendRetry=0;
            }
            finishReflectionCapture();return;
        }
        if(m_probeSchedule.phase!=CapturePhase::Draw||!m_probeTarget){finishReflectionCapture();return;}
        if(!canvas.beginTarget(*m_probeTarget,m_ambientSky))
        {finishReflectionCapture();return;}
        // One draw or read per eligible view, with no recursive captures.
        const Vec3 from=m_from,to=m_to,oldUp=m_cameraUp;
        const float angle=m_angle,roll=m_roll,ortho=m_ortho,editorOrtho=m_editorOrthoHalfHeight,shadows=m_shadowStrength;
        const u32 camera=m_cameraEntity;
        m_probeCapturing=true;m_cameraEntity=0;m_from=probe.position;m_to=probe.position+forward(m_probeSchedule.face);
        m_cameraUp=up(m_probeSchedule.face);m_angle=90;m_roll=m_ortho=m_editorOrthoHalfHeight=m_shadowStrength=0;
        draw(canvas,0,0,static_cast<float>(side),static_cast<float>(side));
        canvas.endTarget();
        m_probeCapturing=false;m_cameraEntity=camera;m_from=from;m_to=to;m_cameraUp=oldUp;
        m_angle=angle;m_roll=roll;m_ortho=ortho;m_editorOrthoHalfHeight=editorOrtho;m_shadowStrength=shadows;
        m_probeSchedule.advance();
    }


    void Space::applyReflectionProbes(gpu::View& view,gpu::Device& device)
    {
        if(m_probeCapturing||!device.seesDepth()||m_editorOrthoHalfHeight>0||m_ortho>0)return;
        using namespace reflectionProbe;
        const auto& first=m_probes[0];const auto& second=m_probes[1];
        if(!first.picture&&!second.picture)return;
        const u32 step=blendStep(first.picture?first.weight:0,second.picture?second.weight:0);
        const bool hdr=first.hdrPixels.count()&&second.hdrPixels.count();
        const bool sameFormat=hdr||(!first.hdrPixels.count()&&!second.hdrPixels.count());
        const bool overlap=first.picture&&second.picture&&sameFormat&&step>0&&step<blendSteps;
        const auto mix=[](gpu::Color a,gpu::Color b,float t)
        {return gpu::Color{a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t,1};};
        // Keep both available captures even at quantized camera endpoints:
        // a distant visible surface can still lie inside the weaker probe.
        if(first.picture&&second.picture&&sameFormat&&!(m_rays&&device.rayTracing())&&device.supportsProjectedProbeBlend())
        {
            if(m_probeBlend)device.destroyTexture(m_probeBlend);
            m_probeBlend={};m_probeBlendStep=kNone;m_probeBlendRetry=0;
            const float sum=first.weight+second.weight;
            const float fraction=sum>0?second.weight/sum:0.f;
            view.skyPicture=first.picture;view.probeCenter=first.position;view.probeHalf=first.half;
            view.secondProbePicture=second.picture;view.secondProbeCenter=second.position;view.secondProbeHalf=second.half;
            view.secondProbeWeight=fraction;view.probeRadius=first.radius;view.secondProbeRadius=second.radius;
            view.ambientSky=mix(mix(view.ambientSky,first.sky,first.ambient),mix(view.ambientSky,second.sky,second.ambient),fraction);
            view.ambientGround=mix(mix(view.ambientGround,first.ground,first.ambient),mix(view.ambientGround,second.ground,second.ambient),fraction);
            return;
        }
        if(overlap)
        {
            if(m_probeBlendStep!=step&&m_time>=m_probeBlendRetry)
            {
                m_probeBlendRetry=m_time+.1f;
                gpu::Texture picture;
                if(hdr)
                {
                    GrowArray<float,MemTag::General> pixels;
                    if(pixels.reserve(panoramaBytes))
                    {
                        pixels.resize(panoramaBytes);
                        blendHdr(first.hdrPixels.begin(),second.hdrPixels.begin(),pixels.begin(),step);
                        picture=device.createHdrProbeTexture(pixels.begin(),width,height);
                    }
                }
                else
                {
                    GrowArray<u8,MemTag::General> pixels;
                    if(pixels.reserve(panoramaBytes))
                    {
                        pixels.resize(panoramaBytes);
                        blendPanorama(first.pixels.begin(),second.pixels.begin(),pixels.begin(),step);
                        picture=device.createProbeTexture(pixels.begin(),width,height);
                    }
                }
                if(picture)
                {
                    if(m_probeBlend)device.destroyTexture(m_probeBlend);
                    m_probeBlend=picture;m_probeBlendStep=step;
                }
            }
            if(m_probeBlend&&m_probeBlendStep!=kNone)
            {
                const float fraction=static_cast<float>(m_probeBlendStep)/static_cast<float>(blendSteps);
                view.skyPicture=m_probeBlend;
                // No unique projection centre for a blended panorama.
                view.ambientSky=mix(mix(view.ambientSky,first.sky,first.ambient),mix(view.ambientSky,second.sky,second.ambient),fraction);
                view.ambientGround=mix(mix(view.ambientGround,first.ground,first.ambient),mix(view.ambientGround,second.ground,second.ambient),fraction);
                return;
            }
        }
        else if(m_probeBlend)
        {
            device.destroyTexture(m_probeBlend);m_probeBlend={};m_probeBlendStep=kNone;m_probeBlendRetry=0;
        }
        const auto& probe=second.picture&&(!first.picture||step>=blendSteps/2)?second:first;
        view.skyPicture=probe.picture;view.probeCenter=probe.position;view.probeHalf=probe.half;
        view.ambientSky=mix(view.ambientSky,probe.sky,probe.ambient);view.ambientGround=mix(view.ambientGround,probe.ground,probe.ambient);
    }
    void Space::draw(Canvas& canvas, float x, float y, float w, float h)
    {
        for(auto& a:m_appearances){if(a.pendingPoseGraph)resolvePendingPoseGraph(a);if(a.pendingPoseState)resolvePendingPoseState(a);}
        refreshActorCamera(false);
        if (m_solids == nullptr || !m_solids->make())
        {
            return;
        }
        canvas.finish();
        gpu::Device& device = *m_solids->device();
        if(!m_probeCapturing){prepareBakedModel(device);updateReflectionProbe(canvas,device);}
        if (w <= 0 || h <= 0)
        {
            x = y = 0;
            w = canvas.width();
            h = canvas.height();
        }
        m_lastAt = { x, y };
        m_lastSize = { w, h };
        gpu::View view;
        view.area = canvas.toPixels(x, y, w, h);
        if (view.area.width <= 0 || view.area.height <= 0)
        {
            return;
        }
        const float aspect = static_cast<float>(view.area.width) / static_cast<float>(view.area.height);
        const float angle = m_angle * kDegrees;
        // Up, rolled about the way it looks.
        Vec3 skyward=m_cameraUp;
        if (m_roll != 0 && m_editorOrthoHalfHeight<=0)
        {
            const Vec3 ahead = (m_to - m_from).normalized();
            if (ahead.dot(ahead) > 0.5f)
            {
                skyward = Quat::axisAngle(ahead, -m_roll * kDegrees).rotate(skyward);
            }
        }
        view.view = Mat4::lookAt(m_from, m_to, skyward);
        if (m_editorOrthoHalfHeight>0)
        {
            view.projection = Mat4::ortho(-m_editorOrthoHalfHeight*aspect,m_editorOrthoHalfHeight*aspect,-m_editorOrthoHalfHeight,m_editorOrthoHalfHeight,-0.1f,-m_far);
        }
        else if (m_ortho > 0)
        {
            // Depth from the eye to as far as it sees, 0 to 1 as the GPUs here have it.
            const float halfH = m_ortho * 0.5f, halfW = halfH * aspect, nearest = -m_far, farthest = m_far;
            Mat4 o;
            o.m[0] = 1.0f / halfW;
            o.m[5] = 1.0f / halfH;
            o.m[10] = 1.0f / (nearest - farthest);
            o.m[14] = nearest / (nearest - farthest);
            view.projection = o;
        }
        else
        {
            view.projection = Mat4::perspective(angle, aspect, 0.1f, m_far);
        }
        m_lastOrtho = m_ortho > 0;
        view.eye = m_from;
        // In orthographic, everything as big as it is a metre away at the angle that sees so much.
        const float tall = m_ortho > 0 ? m_ortho * 0.5f : tanf(angle * 0.5f);
        view.right = Vec3(view.view.m[0], view.view.m[4], view.view.m[8]) * (tall * aspect);
        view.up = Vec3(view.view.m[1], view.view.m[5], view.view.m[9]) * tall;
        view.forward = Vec3(-view.view.m[2], -view.view.m[6], -view.view.m[10]);
        view.sunDirection = m_sun;
        view.sunColor = m_sunColor;
        view.ambientSky = m_ambientSky;
        view.ambientGround = m_ambientGround;
        view.fogColor = m_fog;
        view.fogStart = m_fogStart;
        view.fogEnd = m_fogEnd;
        view.skyTop = m_skyTop;
        view.skyHorizon = m_skyHorizon;
        view.skyDrawn = m_hasSky;
        view.skyPicture = m_skyPicture && m_skyPicture->ready && !m_skyPicture->failed ? m_skyPicture->texture : gpu::Texture();
        applyReflectionProbes(view,device); // material environment only; authored sky background unchanged
        view.time = m_time;

        // The nearest lights, if there are too many.
        m_items.clear();
        for (u32 i = 0; i < m_lights.count(); i++)
        {
            const World::Entity& e = m_world.m_entities[m_lights[i].owner];
            if (e.shown && !e.dying && e.parts3[0] != kNone)
            {
                const Mat4& at = m_spatials[e.parts3[0]].world;
                const Vec3 d = Vec3(at.m[12], at.m[13], at.m[14]) - m_from;
                m_items.push({ d.dot(d), i });
            }
        }
        std::sort(m_items.begin(), m_items.end(), [](const Item& a, const Item& b) { return a.key < b.key; });
        for (u32 i = 0; i < m_items.count() && view.lightCount < gpu::kLights; i++)
        {
            const Light3& l = m_lights[m_items[i].index];
            const Mat4& at = m_spatials[m_world.m_entities[l.owner].parts3[0]].world;
            gpu::PointLight& out = view.lights[view.lightCount++];
            out.place = { at.m[12], at.m[13], at.m[14] };
            out.range = l.range;
            out.color = l.color;
            out.outer = l.outer;
            out.inner = l.inner;
            out.shadows = l.shadows;
            const Vec3 ahead(at.m[8], at.m[9], at.m[10]);
            const float length = ahead.length();
            out.aim = length > 0 ? ahead * (1 / length) : Vec3(0, 0, 1);
        }

        const Mat4 both = view.projection * view.view;
        Frustum frustum;
        for (u32 i = 0; i < 6; i++)
        {
            // Clip space is -w to w across and down, and 0 to w deep.
            const u32 row = i / 2;
            const float sign = i % 2 ? -1.0f : 1.0f;
            for (u32 c = 0; c < 4; c++)
            {
                frustum.planes[i][c] = (i == 4 ? 0.0f : both.m[c * 4 + 3]) + sign * both.m[c * 4 + row];
            }
            float* p = frustum.planes[i];
            const float length = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            for (u32 c = 0; c < 4 && length > 0; c++)
            {
                p[c] /= length;
            }
        }
        m_seeing = frustum;   // for copies, each seen or not, and at what level
        m_seeingSet = true;
        m_seeingTall = tall;

        // What can be seen, at what level of detail. Custom meshes go to the GPU here.
        m_stats.drawn = m_stats.hidden = 0;
        memset(m_stats.details, 0, sizeof(m_stats.details));
        m_items.clear();
        for (u32 i = 0; i < m_appearances.count(); i++)
        {
            Appearance& a = m_appearances[i];
            const World::Entity& e = m_world.m_entities[a.owner];
            if (a.custom)
            {
                a.custom->upload();
            }
            if (!e.shown || e.dying || e.parts3[0] == kNone || a.color.a <= 0)
            {
                continue;
            }
            const Mat4& placed = m_spatials[e.parts3[0]].world;
            if (a.sprite)
            {
                // A picture: about as big as it is said to be.
                const Vec3 up = { placed.m[4], placed.m[5], placed.m[6] }, across = { placed.m[0], placed.m[1], placed.m[2] };
                const float high = sqrtf(up.dot(up)), wide = sqrtf(across.dot(across));
                if (frustum.sees(Vec3(placed.m[12], placed.m[13], placed.m[14]) + up * 0.5f, high + wide) && card(a, placed, view))
                {
                    m_stats.drawn++;
                }
                continue;
            }
            Vec3 middle;
            float radius;
            boundsOf(a, placed, middle, radius);
            const Vec3 d = middle - m_from;
            const float far = m_ortho > 0 ? 1.0f : sqrtf(d.dot(d));
            const float size = radius / (m_editorOrthoHalfHeight>0 ? m_editorOrthoHalfHeight : m_ortho > 0 ? tall : fmaxf(far - radius, 0.1f) * tall);  // of half the picture
            const bool seen = frustum.sees(middle, radius) && size > 0.004f;
            // With some give, so that it doesn't change its mind every frame.
            const float* enough = kDetailEnough;
            u32 detail = a.detail;
            while (detail > 0 && size > enough[detail - 1] * 1.15f)
            {
                detail--;
            }
            while (detail < 2 && size < enough[detail] * 0.87f)
            {
                detail++;
            }
            a.detail = static_cast<u8>(detail);
            m_stats.hidden += !seen;
            if (seen && m_editorOrthoHalfHeight<=0 && a.impostor && m_impostorFar > 0 && far > m_impostorFar && card(a, placed, view))
            {
                m_stats.drawn++;
                continue;
            }
            if (seen)
            {
                if (a.model && a.model->model && a.model->model->weights.count())
                {
                    bend(a);
                }
                m_stats.drawn++;
                m_stats.details[detail]++;
                m_items.push({ far, i });
            }
        }
        std::sort(m_items.begin(), m_items.end(), [](const Item& a, const Item& b) { return a.key < b.key; });

        // Rays, where they are asked for and the GPU can: the scene given it, and then no shadow maps, as every light's
        // shadows are traced.
        const bool rays = !m_probeCapturing && m_rays && device.rayTracing() && traceRays(device);
        m_traced = rays;
        const auto look = m_probeCapturing?gpu::SpaceLook{}:m_editorLighting.effective(m_look, device.seesDepth(),
            rays && m_rayReflections, rays && m_rayOcclusion > 0);
        view.rays = rays;
        view.rayReflections = m_rayReflections;
        view.rayReach = m_far;
        view.raySamples = m_raySamples;
        view.raySunSize = m_raySunSize;
        view.rayLightSize = m_rayLightSize;
        view.rayOcclusion = m_rayOcclusion;
        if (rays)
        {
            view.shadowStrength = m_shadowStrength;
        }

        // Shadows: the sun's, around what the camera is looking at, and, where the GPU has room, nearer the camera
        // more sharply; and one spotlight's.
        const bool dear = device.shadowSize() < gpu::kShadowSize;
        // What casts them, within so far of a place, drawn into the layer begun.
        const auto cast = [&](const Vec3& focus, float reach, bool land)
        {
            // Where that is dear, only things cast them, as simply as they can be drawn.
            if (land && !dear)
            {
                drawLand(view, frustum, true);
                drawVoxels(view, frustum, true);
            }
            for (Appearance& a : m_appearances)
            {
                const World::Entity& e = m_world.m_entities[a.owner];
                if (!a.casts || a.glowBall || a.sprite || !e.shown || e.dying || e.parts3[0] == kNone || a.blend != gpu::Blend::None)
                {
                    continue;
                }
                Vec3 middle;
                float radius;
                boundsOf(a, m_spatials[e.parts3[0]].world, middle, radius);
                const Vec3 d = middle - focus;
                const float within = reach * (dear ? 1.0f : 1.5f) + radius;
                if (d.dot(d) < within * within && (!dear || radius > reach * 0.012f))
                {
                    if (a.model && a.model->model && a.model->model->weights.count())
                    {
                        bend(a);
                    }
                    m_shadowFocus = focus;
                    m_shadowReach = reach * (dear ? 1.0f : 1.5f);
                    drawAppearance(a, dear ? 2 : a.detail, view, true, false);
                    m_shadowReach = 0;
                }
            }
            device.endShadows();
        };
        // The sun, looking down at a place, as far each way as reach.
        const auto sunOver = [&](const Vec3& focus, float reach)
        {
            Mat4 look = Mat4::lookAt(focus + m_sun * (reach * 3), focus, { 0, 1, 0 });
            // In whole steps of the map, so that edges don't swim as the camera moves.
            const float step = 2 * reach / static_cast<float>(device.shadowSize());
            look.m[12] = floorf(look.m[12] / step) * step;
            look.m[13] = floorf(look.m[13] / step) * step;
            // Depth grows away from the light, which looks along -z.
            Mat4 flat;
            flat.m[0] = 1 / reach;
            flat.m[5] = 1 / reach;
            flat.m[10] = -1 / (reach * 6);
            return flat * look;
        };
        if (m_shadowStrength > 0 && !rays)
        {
            const float reach = m_shadowDistance;
            const Vec3 focus = m_from + view.forward * (reach * 0.8f);
            view.shadows = sunOver(focus, reach);
            if (device.beginShadows(view.shadows, 0))
            {
                view.shadowStrength = m_shadowStrength;
                cast(focus, reach, true);
                // And nearer, a quarter as far each way, four times as sharp.
                const float near = reach * 0.25f;
                const Vec3 close = m_from + view.forward * (near * 0.8f);
                view.shadowsNear = sunOver(close, near);
                if (device.shadowLayers() > 1 && device.beginShadows(view.shadowsNear, 1))
                {
                    view.cascaded = true;
                    cast(close, near, true);
                }
            }
        }
        // The nearest spotlight that casts them: what it sees, as far as it reaches.
        for (u32 i = 0; i < view.lightCount && device.shadowLayers() > 2 && !rays; i++)
        {
            const gpu::PointLight& l = view.lights[i];
            if (!l.shadows || l.outer < -1.5f)
            {
                continue;
            }
            const Vec3 up = fabsf(l.aim.y) > 0.95f ? Vec3(1, 0, 0) : Vec3(0, 1, 0);
            const float cone = 2 * acosf(l.outer) + 0.1f;
            view.spotShadows = Mat4::perspective(cone < 3 ? cone : 3.0f, 1, 0.05f, l.range) * Mat4::lookAt(l.place, l.place + l.aim, up);
            if (device.beginShadows(view.spotShadows, 2))
            {
                view.spotShadowLight = static_cast<int>(i);
                cast(l.place, l.range, false);
            }
            break;
        }
        // And the nearest light all round that casts them: a cube around it, each face a little wider than a quarter
        // turn, so that the soft edge of one meets the next.
        for (u32 i = 0; i < view.lightCount && device.pointShadows() && !rays; i++)
        {
            const gpu::PointLight& l = view.lights[i];
            if (!l.shadows || l.outer >= -1.5f)
            {
                continue;
            }
            static const Vec3 ways[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
            static const Vec3 ups[6] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 1, 0 }, { 0, 1, 0 } };
            bool drawn = true;
            for (u32 f = 0; f < 6 && drawn; f++)
            {
                view.pointShadows[f] = Mat4::perspective(1.64f, 1, 0.05f, l.range) * Mat4::lookAt(l.place, l.place + ways[f], ups[f]);
                drawn = device.beginShadows(view.pointShadows[f], 3 + f);
                if (drawn)
                {
                    cast(l.place, l.range, false);
                }
            }
            view.pointShadowLight = drawn ? static_cast<int>(i) : -1;
            break;
        }

        if(!m_probeCapturing)stepSwarms(device);
        m_lastView = view;
        // Light brighter than white, if it is asked for and the GPU can.
        const bool bright = !m_probeCapturing && m_hdr && device.beginHdr();
        // Many samples to a pixel, if they are chosen and nothing of this view's look reads its depth.
        const Antialias antialias = m_probeCapturing?Antialias::Off:m_solids->antialias();
        const bool readsDepth = look.occlusion > 0 || look.reflections > 0 || (look.focus > 0 && look.focusBlur > 0) || look.exposure > 0;
        const bool smooth = antialias == Antialias::Msaa && !readsDepth && device.beginSmooth(4);
        device.beginView(view);
        if (m_editorOrthoHalfHeight<=0 && (m_hasSky || (m_editorSky && (!m_skyPicture || !m_skyPicture->ready || m_skyPicture->failed))) && !device.drawSky())
        {
            // A dome around the camera, coloured by how high each part of it is.
            const gpu::Color colors[3] = { m_skyTop, m_skyHorizon, m_sunColor };
            MeshData dome;
            const bool stale = memcmp(colors, m_domeColors, sizeof(colors)) != 0 || !(m_domeSun == m_sun) || m_solids->domeOwner() != this;
            if (stale)
            {
                dome.sphere({}, 1, 20, kWhite);
                memcpy(m_domeColors, colors, sizeof(colors));
                m_domeSun = m_sun;
                m_solids->setDomeOwner(this);
            }
            for (gpu::MeshVertex& v : dome.vertices)
            {
                const float above = fmaxf(v.y + 0.08f, 0), up = 1 - expf(-3.6f * above * above / (above + 0.2f));
                const float sun = powf(fmaxf(0, Vec3(v.x, v.y, v.z).dot(m_sun)), 24) * 0.2f;
                const gpu::MeshVertex c = meshVertex({}, {}, { m_skyHorizon.r + (m_skyTop.r - m_skyHorizon.r) * up + m_sunColor.r * sun, m_skyHorizon.g + (m_skyTop.g - m_skyHorizon.g) * up + m_sunColor.g * sun,
                    m_skyHorizon.b + (m_skyTop.b - m_skyHorizon.b) * up + m_sunColor.b * sun, 1 }, 0, 0);
                v.r = c.r;
                v.g = c.g;
                v.b = c.b;
            }
            if (stale)
            {
                device.updateMesh(m_solids->dome(), dome.vertices.begin(), dome.vertices.count());
            }
            gpu::MeshDraw d;
            d.mesh = m_solids->dome();
            d.world = compose(m_from, Quat(), Vec3(1, 1, 1) * (m_far * 0.5f));
            d.cull = gpu::Cull::None;
            d.depthWrite = d.lit = d.fogged = false;
            device.drawMesh(d);
        }
        if (m_editorOrthoHalfHeight<=0 && m_skyPicture && m_skyPicture->ready && !m_skyPicture->failed)
        {
            gpu::MeshDraw d;
            d.mesh = m_solids->get(Solid::Sphere, 0);
            d.texture = m_skyPicture->texture;
            d.repeat = true;
            // From the inside, which turns it round.
            d.world = compose(m_from, Quat(), Vec3(-m_far, m_far, m_far) * 0.9f);
            d.cull = gpu::Cull::None;
            d.depthWrite = d.lit = d.fogged = false;
            device.drawMesh(d);
        }
        // Render the authoring reference as actual world geometry, not a
        // 2D Canvas overlay. Opaque meshes can occlude it through the depth buffer.
        if(m_editorGrid&&!m_probeCapturing)
        {
            if(!m_editorGridMesh)
            {
                MeshData data;
                for(int i=-20;i<=20;++i)
                {
                    const float n=static_cast<float>(i),half=i%5==0?0.012f:0.005f;
                    const gpu::Color ink=i==0?gpu::Color{0.48f,0.49f,0.53f,1}:i%5==0?gpu::Color{0.30f,0.31f,0.34f,1}:gpu::Color{0.19f,0.20f,0.22f,1};
                    data.quad({n-half,0,-20},{n+half,0,-20},{n+half,0,20},{n-half,0,20},ink);
                    data.quad({-20,0,n-half},{20,0,n-half},{20,0,n+half},{-20,0,n+half},ink);
                }
                m_editorGridMesh=device.createMesh(data.vertices.begin(),data.vertices.count(),data.indices.begin(),data.indices.count(),false);
            }
            if(m_editorGridMesh)
            {
                gpu::MeshDraw grid;grid.mesh=m_editorGridMesh;grid.world=Mat4::translation({m_editorGridX,m_editorGridHeight-0.002f,m_editorGridZ});
                grid.cull=gpu::Cull::None;grid.lit=grid.fogged=false;device.drawMesh(grid);
            }
        }
        drawLand(view, frustum, false);
        drawVoxels(view, frustum, false);
        drawGrass(view, frustum);
        for (const Item& item : m_items)
        {
            const Appearance& a = m_appearances[item.index];
            if (!a.glowBall)
            {
                drawAppearance(a, a.detail, view, false, false);
            }
        }
        drawCards(view);
        if (m_fields.field().count && !device.drawField(m_fields.field()))
        {
            // As triangles, made afresh as it moves. Planes go on for ever, so they are drawn as they are.
            for (u32 i = 0; i < m_fields.field().count; i++)
            {
                const gpu::FieldShape& s = m_fields.field().shapes[i];
                if (s.kind == gpu::FieldKind::Plane && s.operation == gpu::FieldOperation::Join)
                {
                    gpu::MeshDraw d;
                    d.mesh = m_solids->get(Solid::Plane, 0);
                    d.world = compose({ m_from.x, s.place.y, m_from.z }, Quat(), Vec3(1, 1, 1) * (m_fields.field().farthest * 2));
                    d.color = s.color;
                    device.drawMesh(d);
                }
            }
            m_fields.triangles(device, m_time);
            if (m_fields.latest())
            {
                gpu::MeshDraw d;
                d.mesh = m_fields.latest();
                d.shine = m_fields.field().shine;
                d.cull = gpu::Cull::None;
                device.drawMesh(d);
                // Once more to each side, if it goes on and on.
                for (int along = -2; m_fields.field().repeat > 0 && along <= 2; along++)
                {
                    for (int side = -2; side <= 2; side++)
                    {
                        if (side || along)
                        {
                            d.world = Mat4::translation({ static_cast<float>(side) * m_fields.field().repeat, 0, static_cast<float>(along) * m_fields.field().repeat });
                            device.drawMesh(d);
                        }
                    }
                }
            }
        }
        drawWater(view);
        if(!m_probeCapturing)drawMists(view, frustum);
        if (view.shadowStrength <= 0 && m_shadowStrength > 0)
        {
            drawBlobs(view, frustum);
        }
        // What can be seen through, from far to near.
        for (u32 i = m_items.count(); i-- > 0;)
        {
            const Appearance& a = m_appearances[m_items[i].index];
            if (a.glowBall)
            {
                const Mat4& at = m_spatials[m_world.m_entities[a.owner].parts3[0]].world;
                gpu::MeshDraw d;
                d.mesh = m_solids->square();
                const float size = enlarges(at) * 0.5f;
                const Vec3 rx = view.right.normalized() * size, ry = view.up.normalized() * size, rz = view.forward * -size;
                d.world.m[0] = rx.x;
                d.world.m[1] = rx.y;
                d.world.m[2] = rx.z;
                d.world.m[4] = ry.x;
                d.world.m[5] = ry.y;
                d.world.m[6] = ry.z;
                d.world.m[8] = rz.x;
                d.world.m[9] = rz.y;
                d.world.m[10] = rz.z;
                d.world.m[12] = at.m[12];
                d.world.m[13] = at.m[13];
                d.world.m[14] = at.m[14];
                d.texture = m_solids->soft();
                d.color = a.color;
                d.blend = gpu::Blend::Additive;
                d.depthWrite = d.lit = d.fogged = false;
                device.drawMesh(d);
            }
            else
            {
                drawAppearance(a, a.detail, view, false, true);
            }
        }
        if(!m_probeCapturing){drawParticles(view);drawSwarms(device);}
        if (bright)
        {
            // Back for the screen; then what is finished from its depth is finished from what the screen shows.
            if (smooth)
            {
                device.endSmooth(view.area);
            }
            device.endHdr(m_hdrLook, view.area);
        }
        if (look.occlusion > 0 || look.reflections > 0 || (look.focus > 0 && look.focusBlur > 0) || look.exposure > 0)
        {
            device.spaceLook(look, view.area);
        }
        if (!m_probeCapturing && (m_showShapes || m_editorColliderEntity || m_showNavigation || m_debug.vertices.count()))
        {
            drawOverlays();
        }
        if (smooth)
        {
            if (!bright)
            {
                device.endSmooth(view.area);
            }
        }
        else if (antialias != Antialias::Off && m_solids->fxaa())
        {
            const float values[gpu::kEffectValues] = {};
            device.applyEffect(m_solids->fxaa(), values, 0, view.area);
        }
    }

    // --- Particles ---

    bool Space::burst(const char* name, const Vec3& place, u32 count, const Vec3& aim)
    {
        const u32 index = m_world.styleNamed(name);
        if (index == kNone)
        {
            return false;
        }
        m_particles.burst(m_world, index, place, count, aim, m_solids ? m_solids->device() : nullptr);
        return true;
    }

    bool Space::emit(u32 id, const char* name, float rate)
    {
        const u32 index = m_world.styleNamed(name);
        if (index == kNone)
        {
            return false;
        }
        Emitter3 fresh = {};
        spatial(id);
        if (Emitter3* e = getOrAdd(m_emitters, 5, id, fresh))
        {
            e->style = index;
            e->rate = rate < 0 ? 0 : rate;
        }
        return true;
    }

    void Space::emitParticles(float dt)
    {
        for (u32 i = 0; i < m_emitters.count(); i++)
        {
            Emitter3& e = m_emitters[i];
            const World::Entity& owner = m_world.m_entities[e.owner];
            if (owner.dying || !owner.shown || owner.parts3[0] == kNone)
            {
                continue;
            }
            e.owed += e.rate * dt;
            const u32 count = static_cast<u32>(e.owed);
            e.owed -= static_cast<float>(count);
            if (count)
            {
                const Mat4& at = m_spatials[owner.parts3[0]].world;
                burst(m_world.style(e.style).name, { at.m[12], at.m[13], at.m[14] }, count, { at.m[4], at.m[5], at.m[6] });
            }
        }
    }

    // Smoke is lit by the day, all over: by the sky and the sun.
    gpu::Color Space::dayLight() const
    {
        return { fminf(1, m_ambientSky.r * 0.7f + m_sunColor.r * 0.5f), fminf(1, m_ambientSky.g * 0.7f + m_sunColor.g * 0.5f), fminf(1, m_ambientSky.b * 0.7f + m_sunColor.b * 0.5f), 1 };
    }

    void Space::drawParticles(const gpu::View& view)
    {
        if (m_particles.count())
        {
            m_particles.draw(*m_solids->device(), m_world, view, m_far, dayLight(), m_solids->soft());
        }
    }

    // --- Sound ---

    void Space::follow(Voice voice, u32 entity, const Vec3& place, float volume, float range, float pitch)
    {
        if (voice)
        {
            m_heard.push({ voice, entity, place, volume, range > 0.1f ? range : 0.1f, -1, 0, pitch, -1, pitch });
        }
    }

    void Space::hear(const Vec3& place, float volume, float range, float& gain, float& pan, float* nearest) const
    {
        gain = pan = 0;
        float closest = 1e30f;
        for (u32 i = 0; i < m_earCount; i++)
        {
            const Vec3 d = place - m_ears[i];
            const float far = d.length();
            const float near = fmaxf(0, 1 - far / range);
            closest = fminf(closest, far);
            if (near * near * volume > gain)
            {
                gain = near * near * volume;
                pan = far > 0.01f ? d.dot(m_earSides[i]) / far * 0.85f * fminf(1, far * 0.5f) : 0;
            }
        }
        if (nearest)
        {
            *nearest = closest;
        }
    }

    // Where the cameras were, and what can be heard from there.
    void Space::setSkyPicture(Asset* texture)
    {
        if (texture)
        {
            m_assets.addRef(texture);
        }
        if (m_skyPicture)
        {
            m_assets.release(m_skyPicture);
        }
        m_skyPicture = texture;
    }

    void Space::startSounds()
    {
        for (u32 i = 0; i < m_waiting.count();)
        {
            const Waiting w = m_waiting[i];
            bool over = w.sound->failed || !m_world.alive(w.entity);
            if (!over && w.sound->sound)
            {
                PlayOptions o;
                const Vec3 place = worldPlace(w.entity);
                hear(place, w.volume, w.range, o.volume, o.pan);
                o.loop = true;
                o.priority = 140;
                // Whoever is too far to hear it needs no voice yet.
                const Voice voice = o.volume > 0 ? m_audio->play(*w.sound->sound, w.sound, o) : Voice();
                if (voice)
                {
                    m_assets.addRef(w.sound);  // for the voice
                    follow(voice, w.entity, place, w.volume, w.range);
                    over = true;
                }
            }
            if (over)
            {
                m_assets.release(w.sound);
                m_waiting.swapRemove(i);
                continue;
            }
            i++;
        }
    }

    void Space::listen(float dt)
    {
        if (m_focusCount)
        {
            m_earCount = m_focusCount;
            for (u32 i = 0; i < m_focusCount; i++)
            {
                m_ears[i] = m_focus[i];
                m_earSides[i] = (m_focusTo[i] - m_focus[i]).cross({ 0, 1, 0 }).normalized();
            }
        }
        if (m_audio == nullptr)
        {
            m_heard.clear();
            return;
        }
        startSounds();
        for (u32 i = 0; i < m_heard.count();)
        {
            Heard& h = m_heard[i];
            const bool gone = h.entity && !m_world.alive(h.entity);
            if (gone)
            {
                m_audio->stop(h.voice, 0.15f);
            }
            if (gone || !m_audio->playing(h.voice))
            {
                m_heard.swapRemove(i);
                continue;
            }
            float gain, pan, far;
            hear(h.entity ? worldPlace(h.entity) : h.place, h.volume, h.range, gain, pan, &far);
            // Doppler: higher coming closer, lower going away, as fast as the distance changes against sound's 343
            // metres a second. A jump, as a camera cut, is no speed at all.
            if (m_doppler > 0 && dt > 0 && far < 1e29f)
            {
                const float speed = h.far >= 0 ? (far - h.far) / dt * m_doppler : 0;
                const float pitch = fabsf(speed) < 150 ? h.pitch * 343 / (343 + fmaxf(-200.0f, speed)) : h.bent;
                const float bent = h.bent + (fminf(2.0f, fmaxf(0.5f, pitch)) - h.bent) * fminf(1, dt * 10);
                if (fabsf(bent - h.bent) > 0.002f)
                {
                    h.bent = bent;
                    m_audio->setPitch(h.voice, bent);
                }
            }
            h.far = far;
            // Only when it makes a difference: the mixer is told through a short queue.
            if (fabsf(gain - h.gain) > 0.008f || (gain == 0 && h.gain > 0))
            {
                h.gain = gain;
                m_audio->setVolume(h.voice, gain, 0.06f);
            }
            if (fabsf(pan - h.pan) > 0.03f)
            {
                h.pan = pan;
                m_audio->setPan(h.voice, pan);
            }
            i++;
        }
    }

    // A soft dark patch under each thing, for a GPU that can't draw real shadows.
    void Space::drawBlobs(const gpu::View&, const Frustum& frustum)
    {
        gpu::Device& device = *m_solids->device();
        for (const Item& item : m_items)
        {
            const Appearance& a = m_appearances[item.index];
            if (!a.casts || a.glowBall || a.blend != gpu::Blend::None || item.key > m_shadowDistance * 0.7f)
            {
                continue;
            }
            Vec3 middle;
            float radius;
            boundsOf(a, m_spatials[m_world.m_entities[a.owner].parts3[0]].world, middle, radius);
            const float ground = heightAt(middle.x, middle.z);
            const float above = middle.y - ground;
            if (above < -radius || above > radius * 4 + 2 || radius > 12 || !frustum.sees({ middle.x, ground, middle.z }, radius))
            {
                continue;
            }
            const Vec3 up = normalAt(middle.x, middle.z);
            const float size = radius * 1.05f;
            const Vec3 x = Vec3(up.y, -up.x, 0).normalized() * size, z = x.cross(up).normalized() * size;
            gpu::MeshDraw d;
            d.mesh = m_solids->square();
            d.world.m[0] = x.x;
            d.world.m[1] = x.y;
            d.world.m[2] = x.z;
            d.world.m[4] = z.x;
            d.world.m[5] = z.y;
            d.world.m[6] = z.z;
            d.world.m[8] = up.x;
            d.world.m[9] = up.y;
            d.world.m[10] = up.z;
            d.world.m[12] = middle.x;
            d.world.m[13] = ground + 0.06f;
            d.world.m[14] = middle.z;
            d.texture = m_solids->soft();
            d.color = { 0, 0, 0, fminf(1, m_shadowStrength * 1.25f) * fmaxf(0, 1 - above / (radius * 4 + 2)) };
            d.blend = gpu::Blend::Alpha;
            d.cull = gpu::Cull::None;
            d.depthWrite = d.lit = false;
            device.drawMesh(d);
        }
    }

    // --- Decals ---

    namespace
    {
        // A polygon of up to nine corners, cut by one side of a box: what is within `limit` along axis k, from one way.
        u32 clipSide(const Vec3* in, u32 count, Vec3* out, u32 k, float sign, float limit)
        {
            u32 made = 0;
            const auto along = [&](const Vec3& p) { return (k == 0 ? p.x : k == 1 ? p.y : p.z) * sign; };
            for (u32 i = 0; i < count; i++)
            {
                const Vec3& a = in[i];
                const Vec3& b = in[(i + 1) % count];
                const float da = limit - along(a), db = limit - along(b);
                if (da >= 0 && made < 9)
                {
                    out[made++] = a;
                }
                if ((da >= 0) != (db >= 0) && made < 9)
                {
                    out[made++] = a + (b - a) * (da / (da - db));
                }
            }
            return made;
        }
    }

    u32 Space::decal(Asset* picture, const Vec3& place, const Vec3& facing, float size, float degrees, const gpu::Color& color)
    {
        if (m_solids == nullptr || size <= 0 || facing.dot(facing) < 1e-8f)
        {
            return 0;
        }
        // Its own directions: across, up the picture, and out of the surface.
        const Vec3 out = facing.normalized();
        const Vec3 other = fabsf(out.y) > 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
        Vec3 across = other.cross(out).normalized();
        Vec3 upward = out.cross(across);
        const float turn = degrees * 0.0174533f;
        const Vec3 a = across * cosf(turn) + upward * sinf(turn);
        upward = out.cross(a);
        across = a;
        const float half = size * 0.5f, deep = fmaxf(half, 0.25f);
        const float reach = sqrtf(half * half * 2 + deep * deep);
        const auto into = [&](const Vec3& p) { const Vec3 d = p - place; return Vec3(d.dot(across), d.dot(upward), d.dot(out)); };

        CustomMesh* mesh = create<CustomMesh>(MemTag::General);
        if (mesh == nullptr)
        {
            return 0;
        }
        mesh->device = m_solids->device();
        const float lift = 0.004f + size * 0.002f;
        // One triangle of something, in the world: the part of it within the box, if it faces the way the decal does.
        const auto take = [&](const Vec3& p0, const Vec3& p1, const Vec3& p2)
        {
            const Vec3 normal = (p1 - p0).cross(p2 - p0);
            const float length = normal.length();
            if (length < 1e-9f || normal.dot(out) < length * 0.2f)
            {
                return;
            }
            Vec3 polygon[9] = { into(p0), into(p1), into(p2) }, cut[9];
            u32 count = 3;
            for (u32 k = 0; k < 3 && count >= 3; k++)
            {
                const float limit = k == 2 ? deep : half;
                count = clipSide(polygon, count, cut, k, 1, limit);
                count = clipSide(cut, count, polygon, k, -1, limit);
            }
            if (count < 3)
            {
                return;
            }
            const Vec3 n = normal * (1 / length);
            const u32 first = mesh->data.vertices.count();
            for (u32 i = 0; i < count; i++)
            {
                const Vec3& q = polygon[i];
                const Vec3 world = place + across * q.x + upward * q.y + out * q.z + n * lift;
                if (!mesh->data.vertex(world, n, gpu::Color(1, 1, 1, 1), q.x / size + 0.5f, 0.5f - q.y / size))
                {
                    return;
                }
            }
            for (u32 i = 2; i < count; i++)
            {
                mesh->data.triangle(first, first + i - 1, first + i);
            }
        };

        // What is drawn there, that doesn't bend: models and meshes.
        for (const Appearance& look : m_appearances)
        {
            const World::Entity& e = m_world.m_entities[look.owner];
            if (look.decal || look.sprite || !e.shown || e.dying || e.parts3[0] == kNone)
            {
                continue;
            }
            const ModelData* model = look.model && look.model->ready ? look.model->model : nullptr;
            if ((model == nullptr || model->weights.count()) && look.custom == nullptr)
            {
                continue;
            }
            const Mat4& world = m_spatials[e.parts3[0]].world;
            Vec3 middle;
            float radius;
            if (look.custom)
            {
                // Its bounds are only kept once it is on the GPU.
                look.custom->data.bounds(middle, radius);
                middle = world.transformPoint(middle);
                radius *= enlarges(world);
            }
            else
            {
                boundsOf(look, world, middle, radius);
            }
            if ((middle - place).length() > radius + reach)
            {
                continue;
            }
            if (look.custom)
            {
                const MeshData& d = look.custom->data;
                for (u32 t = 0; t + 2 < d.indices.count(); t += 3)
                {
                    const gpu::MeshVertex* v[3] = { &d.vertices[d.indices[t]], &d.vertices[d.indices[t + 1]], &d.vertices[d.indices[t + 2]] };
                    take(world.transformPoint({ v[0]->x, v[0]->y, v[0]->z }), world.transformPoint({ v[1]->x, v[1]->y, v[1]->z }), world.transformPoint({ v[2]->x, v[2]->y, v[2]->z }));
                }
                continue;
            }
            // The first level's triangles, by the cells the box covers, each once.
            u32 triangles = 0;
            for (const ModelPart& part : model->parts)
            {
                triangles = triangles > (part.first[0] + part.count[0]) / 3 ? triangles : (part.first[0] + part.count[0]) / 3;
            }
            const auto corners = [&](Vec3& least, Vec3& most)
            {
                const Mat4 back = world.inverse();
                for (u32 i = 0; i < 8; i++)
                {
                    const Vec3 c = place + across * ((i & 1) ? half : -half) + upward * ((i & 2) ? half : -half) + out * ((i & 4) ? deep : -deep);
                    const Vec3 m = back.transformPoint(c);
                    least = i ? Vec3(fminf(least.x, m.x), fminf(least.y, m.y), fminf(least.z, m.z)) : m;
                    most = i ? Vec3(fmaxf(most.x, m.x), fmaxf(most.y, m.y), fmaxf(most.z, m.z)) : m;
                }
            };
            const auto triangle = [&](u32 t)
            {
                const gpu::MeshVertex* v[3] = { &model->mesh.vertices[model->mesh.indices[t * 3]], &model->mesh.vertices[model->mesh.indices[t * 3 + 1]], &model->mesh.vertices[model->mesh.indices[t * 3 + 2]] };
                take(world.transformPoint({ v[0]->x, v[0]->y, v[0]->z }), world.transformPoint({ v[1]->x, v[1]->y, v[1]->z }), world.transformPoint({ v[2]->x, v[2]->y, v[2]->z }));
            };
            u8* seen = triangles ? static_cast<u8*>(memAlloc(triangles, MemTag::Frame)) : nullptr;
            if (seen && model->makeCells())
            {
                memset(seen, 0, triangles);
                Vec3 least, most;
                corners(least, most);
                int from[3], to[3];
                model->cellsOf(least, most, from, to);
                for (int z = from[2]; z <= to[2]; z++)
                {
                    for (int y = from[1]; y <= to[1]; y++)
                    {
                        for (int x = from[0]; x <= to[0]; x++)
                        {
                            const u32 cell = (static_cast<u32>(z) * model->cellCount[1] + static_cast<u32>(y)) * model->cellCount[0] + static_cast<u32>(x);
                            for (u32 i = model->cellStarts[cell]; i < model->cellStarts[cell + 1]; i++)
                            {
                                const u32 t = model->cellTriangles[i];
                                if (t < triangles && !seen[t])
                                {
                                    seen[t] = 1;
                                    triangle(t);
                                }
                            }
                        }
                    }
                }
            }
            else
            {
                for (u32 t = 0; t < triangles; t++)
                {
                    triangle(t);
                }
            }
            memFree(seen);
        }

        // The land, in small squares, and the flat ground.
        float lowX = place.x, highX = place.x, lowZ = place.z, highZ = place.z, lowY = place.y, highY = place.y;
        for (u32 i = 0; i < 8; i++)
        {
            const Vec3 c = place + across * ((i & 1) ? half : -half) + upward * ((i & 2) ? half : -half) + out * ((i & 4) ? deep : -deep);
            lowX = fminf(lowX, c.x);
            highX = fmaxf(highX, c.x);
            lowZ = fminf(lowZ, c.z);
            highZ = fmaxf(highZ, c.z);
            lowY = fminf(lowY, c.y);
            highY = fmaxf(highY, c.y);
        }
        if (m_landOn)
        {
            const u32 squares = 12;
            const float stepX = (highX - lowX) / squares, stepZ = (highZ - lowZ) / squares;
            for (u32 z = 0; z < squares; z++)
            {
                for (u32 x = 0; x < squares; x++)
                {
                    const float x0 = lowX + stepX * static_cast<float>(x), z0 = lowZ + stepZ * static_cast<float>(z);
                    const Vec3 p00(x0, heightAt(x0, z0), z0), p10(x0 + stepX, heightAt(x0 + stepX, z0), z0);
                    const Vec3 p01(x0, heightAt(x0, z0 + stepZ), z0 + stepZ), p11(x0 + stepX, heightAt(x0 + stepX, z0 + stepZ), z0 + stepZ);
                    take(p00, p01, p11);
                    take(p00, p11, p10);
                }
            }
        }
        if (m_hasGround && m_ground >= lowY && m_ground <= highY)
        {
            const Vec3 p00(lowX, m_ground, lowZ), p10(highX, m_ground, lowZ), p01(lowX, m_ground, highZ), p11(highX, m_ground, highZ);
            take(p00, p01, p11);
            take(p00, p11, p10);
        }

        if (mesh->data.indices.count() == 0)
        {
            mesh->release();
            return 0;
        }
        const u32 id = m_world.spawn({});
        if (id == 0)
        {
            mesh->release();
            return 0;
        }
        spatial(id);
        setCustom(id, mesh);
        mesh->release();
        if (picture)
        {
            setTexture(id, picture);
        }
        if (Appearance* look = getAppearance(id))
        {
            look->decal = true;
            look->blend = gpu::Blend::Alpha;
            look->casts = false;
            look->color = color;
        }
        // The oldest go, past the limit.
        const auto dropAt = [this](u32 i)
        {
            for (u32 k = i; k + 1 < m_decals.count(); k++)
            {
                m_decals[k] = m_decals[k + 1];
            }
            m_decals.resize(m_decals.count() - 1);
        };
        for (u32 i = 0; i < m_decals.count();)
        {
            if (m_world.find(m_decals[i]) == nullptr)
            {
                dropAt(i);
                continue;
            }
            i++;
        }
        while (m_decalLimit && m_decals.count() >= m_decalLimit)
        {
            m_world.destroyEntity(m_decals[0]);
            dropAt(0);
        }
        m_decals.push(id);
        return id;
    }
}
