#pragma once

#include "base/types.h"

#include <stddef.h>

// The sockets that every platform has. Nothing here waits, but for netResolve.
namespace nx
{
    // An IPv4 address. The first number is the highest byte.
    struct Endpoint
    {
        u32 ip = 0;
        u16 port = 0;

        bool operator==(const Endpoint& o) const { return ip == o.ip && port == o.port; }
    };

    constexpr u32 kLoopback = 0x7F000001;
    constexpr u32 kBroadcast = 0xFFFFFFFF;

    // False where there is no network. Counted: stop as often as it was started.
    bool netStart();
    void netStop();
    // Stops the system's network and starts it again, if it is going, so that settings saved meanwhile are used.
    bool netRestart();
    // This machine's own address, or 0 while it has none.
    u32 netLocalAddress();
    // Directed broadcast for a usable IPv4 broadcast interface; 0 for invalid
    // masks, loopback, point-to-point /31 or host-only /32 networks.
    constexpr u32 netSubnetBroadcast(u32 ip,u32 mask)
    {
        const u32 host=~mask;
        if(!ip||!mask||host<3||(host&(host+1))!=0||(ip>>24)==0||(ip>>24)==127||(ip>>28)>=14||
            (ip&host)==0||(ip&host)==host)return 0;
        return ip|host;
    }
    struct BroadcastInterface {u32 address=0,broadcast=0,mask=0;};
    // Bound the direct-discovery sweep to at most 254 hosts per adapter. Wider
    // prefixes still get their actual directed broadcast, plus their local /24.
    struct DiscoveryRange {u32 first=0,last=0;};
    constexpr DiscoveryRange netDiscoveryRange(const BroadcastInterface& adapter)
    {
        if(netSubnetBroadcast(adapter.address,adapter.mask)!=adapter.broadcast||!adapter.broadcast)return {};
        const u32 mask=adapter.mask<0xffffff00u?0xffffff00u:adapter.mask;
        const u32 network=adapter.address&mask;
        return {network+1,(network|~mask)-1};
    }
    constexpr bool netDiscoveryOnLink(const BroadcastInterface& adapter,u32 target)
    {
        return netSubnetBroadcast(adapter.address,adapter.mask)==adapter.broadcast&&adapter.broadcast&&
            (target&adapter.mask)==(adapter.address&adapter.mask)&&target!=(adapter.address&adapter.mask)&&
            target!=adapter.address&&target!=adapter.broadcast;
    }
    // Enumerates current active IPv4 broadcast interfaces, bounded by capacity.
    // Requires netStart(); no DNS or changes to network configuration.
    size_t netBroadcastInterfaces(BroadcastInterface* out,size_t capacity);
    // "a.b.c.d", with no name to look up.
    bool netParseAddress(const char* text, u32& ip);
    void netFormatAddress(u32 ip, char (&out)[16]);
    // Looks a name up. Waits, so not on the game's thread.
    bool netResolve(const char* host, u32& ip);

    class UdpSocket : NonCopyable
    {
    public:
        ~UdpSocket() { close(); }

        // Port 0 is any that is free. Closed to other machines if it is only for this one.
        bool open(u16 port, bool onlyHere);
        // Bind to a specific local IPv4 interface (0 = wildcard).
        bool openOn(u16 port,u32 localAddress);
        void close();
        bool isOpen() const { return m_socket != kNone; }
        u16 port() const { return m_port; }
        bool send(const Endpoint& to, const void* data, size_t size);
        // 0 when there is nothing.
        size_t receive(Endpoint& from, void* data, size_t size);

    private:
        static constexpr uintptr_t kNone = ~static_cast<uintptr_t>(0);
        uintptr_t m_socket = kNone;
        u16 m_port = 0;
    };

    enum class TcpState : u8 { Closed, Connecting, Open, Listening };

    class TcpSocket : NonCopyable
    {
    public:
        ~TcpSocket() { close(); }

        // Begins to connect; update() says when it has.
        bool connect(const Endpoint& to);
        bool listen(u16 port, bool onlyHere);
        // False when nobody is waiting.
        bool accept(TcpSocket& out, Endpoint& from);
        void close();
        TcpState update();
        TcpState state() const { return m_state; }
        u16 port() const { return m_port; }
        // How much was taken, which may be none of it. Closes itself if the other end has gone.
        size_t send(const void* data, size_t size);
        size_t receive(void* data, size_t size);

    private:
        static constexpr uintptr_t kNone = ~static_cast<uintptr_t>(0);
        uintptr_t m_socket = kNone;
        u16 m_port = 0;
        TcpState m_state = TcpState::Closed;
    };
}
