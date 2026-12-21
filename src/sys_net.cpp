#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>

#include "sys.h"

#include <cstdio>

#pragma comment(lib, "iphlpapi.lib")

// The network panel's facts, from astraeus island's sampler: here the bar counts the bytes itself and knows the wi-fi's name already,
// so only the adapter, its address and, when the user asks, the public address are left.
namespace sys {

namespace {

constexpr ULONG kProbe = 0x08080808; // 8.8.8.8, the same bytes either way round
constexpr wchar_t kWanUrl[] = L"https://api.ipify.org"; // returns the bare address as text
constexpr size_t kWanMax = 1024; // far more than an address; a page instead is refused
constexpr size_t kIpMax = 45; // the longest ipv6 text

std::wstring Ipv4Str(const SOCKADDR_INET& a) {
    const auto& b = a.Ipv4.sin_addr.S_un.S_un_b; // network order
    wchar_t buf[16]; // "255.255.255.255"
    swprintf_s(buf, L"%u.%u.%u.%u", b.s_b1, b.s_b2, b.s_b3, b.s_b4);
    return buf;
}

bool IsIp(const std::string& s) { // a loose check, turns away error pages
    if (s.empty() || s.size() > kIpMax) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || c == '.' || c == ':' || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    return true;
}

}

Net ReadNet() {
    Net n;
    SOCKADDR_INET dest{}, source{};
    dest.Ipv4.sin_family = AF_INET;
    dest.Ipv4.sin_addr.S_un.S_addr = kProbe; // the route there tells which adapter is in use
    MIB_IPFORWARD_ROW2 route{};
    if (GetBestRoute2(nullptr, 0, nullptr, &dest, 0, &route, &source) != NO_ERROR) return n; // no default route: offline
    MIB_IF_ROW2 row{};
    row.InterfaceLuid = route.InterfaceLuid;
    if (GetIfEntry2Ex(MibIfEntryNormalWithoutStatistics, &row) != NO_ERROR || row.OperStatus != IfOperStatusUp || row.Type == IF_TYPE_SOFTWARE_LOOPBACK) return n;
    n.online = true;
    n.adapter = row.Alias; // its friendly name, "Wi-Fi"
    n.lanIp = Ipv4Str(source);
    return n;
}

std::wstring PublicIp(std::atomic<bool>& stop, std::atomic<void*>& slot) {
    std::string body;
    if (!detail::HttpGet(kWanUrl, body, stop, slot, kWanMax)) return {};
    while (!body.empty() && (body.back() == '\n' || body.back() == '\r' || body.back() == ' ')) body.pop_back();
    return IsIp(body) ? std::wstring(body.begin(), body.end()) : std::wstring();
}

}
