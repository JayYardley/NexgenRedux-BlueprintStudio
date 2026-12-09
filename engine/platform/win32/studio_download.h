#pragma once

#include "base/thread.h"
#include "platform/windows/wide.h"
#include "tools/blueprint/studio_update_verify.h"
#include <winhttp.h>
#include <atomic>

namespace nx
{
    // Windows SDK transport: stream straight into an exclusive temporary
    // sibling, hash the same bytes, then publish without replacing a file.
    // No extraction, execution or installed-file changes are permitted here.
    class StudioDownloadWin32 : NonCopyable
    {
    public:
        ~StudioDownloadWin32(){cancel();if(m_thread)joinThread(m_thread);}
        bool start(const std::wstring& destination,const std::string& version,
            const std::string& package,u64 bytes,const std::string& digest)
        {
            if(m_thread||destination.empty()||!bytes||bytes>2147483648ull)return false;
            StudioBetaVersion parsed;
            if(!parsed.parse(version)||package!=studioHostPackage()||
                !studioDesktopPackage(package)||digest.size()!=64)return false;
            const auto manifest=digest+"  "+package+"\n";
            std::string checked;
            if(!studioPackageDigest(manifest,package,checked))return false;
            if(GetFileAttributesW(destination.c_str())!=INVALID_FILE_ATTRIBUTES)return false;
            m_destination=destination;m_version=version;m_package=package;
            m_manifest=manifest;m_bytes=bytes;m_cancelled.store(false);m_state.store(-1);
            m_thread=startThread(run,this,ThreadPriority::Normal);
            if(!m_thread){m_state.store(-2);return false;}
            return true;
        }
        void cancel(){m_cancelled.store(true);}
        int poll()
        {
            if(!m_thread)return -2;
            const int state=m_state.load();
            if(state==-1)return -1;
            joinThread(m_thread);m_thread={};return state;
        }
    private:
        struct Internet : NonCopyable
        {
            HINTERNET value=nullptr;
            ~Internet(){if(value)WinHttpCloseHandle(value);}
        };
        struct Reader
        {
            HINTERNET request;
            HANDLE file;
            StudioDownloadWin32* self;
            ULONGLONG start;
        };
        static bool receive(void* user,void* buffer,size_t capacity,size_t& count)
        {
            auto& r=*static_cast<Reader*>(user);count=0;
            if(r.self->m_cancelled.load()||GetTickCount64()-r.start>600000ull)return false;
            DWORD got=0;
            if(!WinHttpReadData(r.request,buffer,static_cast<DWORD>(capacity),&got))return false;
            if(got)
            {
                DWORD written=0;
                if(!WriteFile(r.file,buffer,got,&written,nullptr)||written!=got)return false;
            }
            count=got;return true;
        }
        static void run(void* user)
        {
            auto& self=*static_cast<StudioDownloadWin32*>(user);
            self.m_state.store(self.download()?0:1);
        }
        bool download()
        {
            const auto started=GetTickCount64();
            Internet session,connection,request;
            session.value=WinHttpOpen(L"Nexgen Blueprint Studio",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
            if(!session.value||!WinHttpSetTimeouts(session.value,5000,5000,5000,5000))return false;
            connection.value=WinHttpConnect(session.value,L"github.com",INTERNET_DEFAULT_HTTPS_PORT,0);
            if(!connection.value||m_cancelled.load())return false;
            const auto path=windows::wide(("/JayYardley/NexgenRedux-BlueprintStudio/releases/download/blueprint-studio-beta."+m_version+"/"+m_package).c_str());
            request.value=WinHttpOpenRequest(connection.value,L"GET",path.c_str(),nullptr,
                WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE);
            if(!request.value)return false;
            DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
            DWORD maxRedirects=5;
            if(!WinHttpSetOption(request.value,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect))||
                !WinHttpSetOption(request.value,WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS,&maxRedirects,sizeof(maxRedirects)))return false;
            if(!WinHttpSendRequest(request.value,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0)||
                !WinHttpReceiveResponse(request.value,nullptr)||m_cancelled.load())return false;
            DWORD status=0,size=sizeof(status);
            if(!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX)||status!=200)return false;
            const auto temporary=m_destination+L".partial-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(started);
            HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file==INVALID_HANDLE_VALUE)return false;
            Reader reader{request.value,file,this,started};
            const bool verified=verifyStudioPackage(m_manifest,m_package,m_bytes,receive,&reader);
            const bool flushed=verified&&FlushFileBuffers(file);
            const bool closed=CloseHandle(file)!=0;
            const bool published=flushed&&closed&&!m_cancelled.load()&&
                MoveFileExW(temporary.c_str(),m_destination.c_str(),MOVEFILE_WRITE_THROUGH)!=0;
            if(!published)DeleteFileW(temporary.c_str());
            return published;
        }
        ThreadHandle m_thread;
        std::atomic<bool> m_cancelled{false};
        std::atomic<int> m_state{-2};
        std::wstring m_destination;
        std::string m_version,m_package,m_manifest;
        u64 m_bytes=0;
    };
}
