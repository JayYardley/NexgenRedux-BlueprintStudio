#pragma once
#include "script/studio_live_source.h"
#include "script/studio_input.h"

#include "base/types.h"
#include "base/thread.h"
#include "net/socket.h"
#include "script/script_host.h"

#include <string>
#include <vector>

namespace nx
{
    class JsonValue;

    // Lets a debugger, such as the one for VS Code in tools/vscode, stop scripts where it is asked to, step
    // through them, and look at what they hold. It listens on a TCP port; what passes is JSON, a line each.
    //
    // Asked:    {"cmd":"breakpoints","file":"showcase/blocks/main.as","lines":[12,40]}   (all of that file's)
    //           {"cmd":"ready"}  {"cmd":"pause"}  {"cmd":"continue"}  {"cmd":"next"}  {"cmd":"stepIn"}  {"cmd":"stepOut"}
    //           {"cmd":"stack","id":1}  {"cmd":"variables","id":2,"frame":0,"scope":"locals"|"globals"}
    //           {"cmd":"variables","id":3,"ref":7}  {"cmd":"evaluate","id":4,"frame":0,"expr":"player.position.x"}
//           {"cmd":"profile","id":5,"on":true}  then  {"cmd":"profile","id":6,"on":false}, which answers with what was seen
    // Told:     {"event":"hello",...}  {"event":"stopped","reason":"breakpoint"|"step"|"pause"|"exception","text":...}
    //           {"event":"continued"}  {"event":"output","level":"info","text":...}  and {"id":n,...} for each question.
    //
    // Files are named as the engine reads them, from its media folder: "showcase/blocks/main.as", "engine/scene.as".
    class ScriptDebugger final : public ScriptWatcher, NonCopyable
    {
    public:
        ~ScriptDebugger() override { stop(); }

        // Open to other machines unless onlyHere, so that a console can be debugged from a computer.
        bool start(ScriptHost& host, u16 port, bool onlyHere);
        void stop();
        // Run while scripts are stopped, so that the window goes on answering.
        void setIdle(void (*idle)(void* user), void* user)
        {
            m_idle = idle;
            m_idleUser = user;
        }
        // Seconds, from the platform, for the profiler's samples.
        void setClock(double (*clock)(void* user), void* user)
        {
            m_clock = clock;
            m_clockUser = user;
        }
        // Each frame: takes questions and passes the log on.
        void update();
        bool remoteInputActive(double now)const{return connected()&&!m_paused&&m_remotePad.active(now);}
        void applyRemoteInput(InputState& state,double now)const{if(remoteInputActive(now))m_remotePad.apply(state,now);}
        // Until a debugger has connected and said it is ready, so that the first lines can be stopped at too.
        void waitForReady();
        bool connected() const { return m_client.state() == TcpState::Open; }
        bool listening() const { return m_host != nullptr; }
#ifdef NX_DESKTOP_BLUEPRINT
        // Local graph trace uses the same native watcher, without opening a socket.
        using TraceCallback=void (*)(void*,const char*,int,u32,asIScriptContext*);
        bool startLocalTrace(ScriptHost& host,TraceCallback callback,void* user);
        void stopLocalTrace();
        void traceValues(asIScriptContext* context,std::vector<std::string>& values);
        void traceStack(asIScriptContext* context,std::vector<std::string>& frames);
#endif

        // Scalar snapshot only; no retained VM/object pointers.
        static void traceActorIdentity(asIScriptContext* context,u32& epoch,u32& entity);
        void line(asIScriptContext* context) override;
        void exception(asIScriptContext* context) override;
        void compiled() override { resetProfiler();m_files.clear();m_last=Where();m_remoteTraceHits.clear();m_remoteTraceGap=true; }

    private:
        enum class Mode : u8 { Run, Pause, StepIn, StepOver, StepOut };

        // The entities of the screen on top, and what each is like, to look at and change while it runs.
        void entities(int id);
        void studioActors(int id,const std::string& command,const JsonValue& ask);
        bool m_actorFrame=false;
        StudioPadPulse m_remotePad;
        void entity(int id, const JsonValue& ask,bool studio=false);
        void setEntity(int id, const JsonValue& ask,bool studio=false);

        struct Breakpoints
        {
            std::string file;
            std::vector<int> lines;
            std::string fingerprint;
            std::vector<std::pair<int,std::string>> conditions;
        };

        struct Ref
        {
            void* address;
            int typeId;
        };

        struct Where
        {
            const char* section = nullptr;
            int line = 0;
            u32 depth = 0;
            asIScriptContext* context = nullptr;
            u32 run = 0;
        };

        void pump();
        std::string m_pendingLaunch,m_launchId,m_launchKey;
        void loadLaunchIdentity();
        StudioLiveSource m_liveUpload;
        bool m_liveApplying=false;
        int m_liveCommitId=0;
        void liveCommand(int id,const std::string& name,const JsonValue& ask);
        void applyLiveUpload();
        void handle(const char* text, size_t size);
        void send(const std::string& line);
        void flush();
        void stopHere(asIScriptContext* context, const char* reason, const char* text);
        void resume(Mode mode);
        int fileOf(const char* section);

        void stack(int id);
        void variables(int id, const JsonValue& ask);
        void studioPins(int id);
        void studioPreview(int id);
        double m_previewAt=-10;
        void evaluate(int id, const JsonValue& ask);
        bool describe(JsonValue& out, const char* name, int typeId, void* address);
        bool child(const Ref& of, const std::string& name, Ref& out);
        bool lookUp(u32 frame, const std::string& name, Ref& out);
        void children(JsonValue& out, const Ref& of);
        void sample(asIScriptContext* context);
        void recordRemoteTrace(const Where& here);
        void drainRemoteTrace(int id);
        void resetRemoteTrace();
        struct RemoteTraceHit
        {
            std::string file,fingerprint;
            u32 run=0,depth=0;
            int line=0;
            u32 epoch=0,entity=0;
        };
        bool m_remoteTrace=false,m_remoteTraceGap=false;
        static constexpr u32 kRemoteTraceLimit=32;
        std::vector<RemoteTraceHit> m_remoteTraceHits;
        void profile(int id, bool on);
        void resetProfiler(){m_profiling=false;m_functionHits.clear();m_lineHits.clear();m_samples=0;m_profileTick=0;m_nextSample=0;}
        bool callGetter(void* object, asIScriptFunction* getter, Ref& out);
        void forget();

        ScriptHost* m_host = nullptr;
#ifdef NX_DESKTOP_BLUEPRINT
        ScriptHost* m_localHost=nullptr;
        TraceCallback m_trace=nullptr;
        void* m_traceUser=nullptr;
#endif
        UdpSocket m_discovery;
        TcpSocket m_listener;
        TcpSocket m_client;
        std::string m_in;
        std::string m_out;
        Mutex m_logLock;
        std::string m_log;
        void (*m_idle)(void*) = nullptr;
        void* m_idleUser = nullptr;

        std::vector<Breakpoints> m_breakpoints;
        std::vector<std::pair<const char*, int>> m_files;
        Mode m_mode = Mode::Run;
        Where m_last;
        Where m_from;
        bool m_paused = false;
        bool m_ready = false;
        bool m_resume = false;
        asIScriptContext* m_stopped = nullptr;
        std::vector<Ref> m_refs;
        // What getters gave back lives in the context that called them, until the scripts go on.
        std::vector<asIScriptContext*> m_temporaries;
        u32 m_tick = 0;
        int m_stringType = 0;

        // The profiler: now and then, which function and line is running.
        struct Hit
        {
            const void* key;     // a function, or a line of a section
            int line;
            u32 self, total;
        };
        double (*m_clock)(void*) = nullptr;
        void* m_clockUser = nullptr;
        bool m_profiling = false;
        double m_nextSample = 0, m_profileStart = 0;
        u32 m_profileTick = 0, m_samples = 0;
        std::vector<Hit> m_functionHits, m_lineHits;
        u32 m_summaries = 0;
    };
}
