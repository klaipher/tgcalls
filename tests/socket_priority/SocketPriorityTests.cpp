// Call Traffic Priority: the WebRTC fork's PhysicalSocket::Create asks for the network service type that
// tgcalls::CallsRuntimeSwitches::setNetworkPriority sets. Reads SO_NET_SERVICE_TYPE back from real UDP and TCP,
// IPv4 and IPv6 sockets with the switch off, on and off again. Sends nothing. Run: run.sh.

#include <sys/socket.h>

#include <cstdio>
#include <memory>

#include "CallsRuntimeSwitches.h"
#include "rtc_base/physical_socket_server.h"

#ifndef TGCALLS_HAS_SOCKET_NET_SERVICE_TYPE
#error "the WebRTC fork's rtc_base/socket_net_service_type.h is not on the include path"
#endif

namespace {

int gFailures = 0;

void check(webrtc::PhysicalSocketServer &server, int family, int type, int expected, const char *label) {
    std::unique_ptr<webrtc::Socket> socket(server.CreateSocket(family, type));
    if (!socket) {
        std::printf("FAIL %s: no socket\n", label);
        gFailures++;
        return;
    }
    const int descriptor = static_cast<webrtc::SocketDispatcher *>(socket.get())->GetDescriptor();
    int value = -1;
    socklen_t length = sizeof(value);
    if (::getsockopt(descriptor, SOL_SOCKET, SO_NET_SERVICE_TYPE, &value, &length) != 0 || value != expected) {
        std::printf("FAIL %s: SO_NET_SERVICE_TYPE %d, expected %d\n", label, value, expected);
        gFailures++;
    } else {
        std::printf("ok   %s: SO_NET_SERVICE_TYPE %d\n", label, value);
    }
}

void checkAll(webrtc::PhysicalSocketServer &server, int expected, const char *stage) {
    std::printf("-- %s\n", stage);
    check(server, AF_INET, SOCK_DGRAM, expected, "UDP IPv4");
    check(server, AF_INET6, SOCK_DGRAM, expected, "UDP IPv6");
    check(server, AF_INET, SOCK_STREAM, expected, "TCP IPv4");
    check(server, AF_INET6, SOCK_STREAM, expected, "TCP IPv6");
}

} // namespace

int main() {
    webrtc::PhysicalSocketServer server;
    checkAll(server, NET_SERVICE_TYPE_BE, "switch never set");
    tgcalls::CallsRuntimeSwitches::setNetworkPriority(true);
    checkAll(server, NET_SERVICE_TYPE_VI, "switch on");
    tgcalls::CallsRuntimeSwitches::setNetworkPriority(false);
    checkAll(server, NET_SERVICE_TYPE_BE, "switch off again");
    std::printf("%s\n", gFailures == 0 ? "PASS" : "FAILED");
    return gFailures == 0 ? 0 : 1;
}
