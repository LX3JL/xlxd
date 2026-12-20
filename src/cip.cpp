//
//  cip.cpp
//  xlxd
//
//  Created by Jean-Luc Deltombe (LX3JL) on 31/10/2015.
//  Copyright © 2015 Jean-Luc Deltombe (LX3JL). All rights reserved.
//
// ----------------------------------------------------------------------------
//    This file is part of xlxd.
//
//    xlxd is free software: you can redistribute it and/or modify
//    it under the terms of the GNU General Public License as published by
//    the Free Software Foundation, either version 3 of the License, or
//    (at your option) any later version.
//
//    xlxd is distributed in the hope that it will be useful,
//    but WITHOUT ANY WARRANTY; without even the implied warranty of
//    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//    GNU General Public License for more details.
//
//    You should have received a copy of the GNU General Public License
//    along with Foobar.  If not, see <http://www.gnu.org/licenses/>. 
// ----------------------------------------------------------------------------

#include "cip.h"

#include <algorithm>
#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <netdb.h>

namespace
{
std::vector<CIp> Lookup(const char *host, int family, int flags)
{
    std::vector<CIp> addresses;
    if ( host == nullptr || *host == '\0' )
        return addresses;

    struct addrinfo hints = {};
    hints.ai_family = family;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_flags = flags;
    struct addrinfo *result;
    if ( getaddrinfo(host, nullptr, &hints, &result) != 0 )
        return addresses;

    for ( const struct addrinfo *item = result; item != nullptr; item = item->ai_next )
    {
        CIp ip;
        ip.SetSockAddr(item->ai_addr, item->ai_addrlen);
        if ( ip.IsValid() && std::find(addresses.begin(), addresses.end(), ip) == addresses.end() )
            addresses.push_back(ip);
    }
    freeaddrinfo(result);
    return addresses;
}
}

CIp::CIp(const char *host)
    : CIp(Parse(host))
{
    if ( !IsValid() )
        *this = Resolve(host, true, true);
}

CIp::CIp(const struct sockaddr_in *addr)
{
    SetSockAddr(addr);
}

CIp CIp::Parse(const char *host)
{
    if ( host == nullptr )
        return CIp();
    if ( std::strchr(host, ':') == nullptr )
    {
        struct sockaddr_in addr = {};
        addr.sin_family = AF_INET;
        return inet_pton(AF_INET, host, &addr.sin_addr) == 1 ? CIp(&addr) : CIp();
    }
    const auto addresses = Lookup(host, AF_INET6, AI_NUMERICHOST);
    return addresses.empty() ? CIp() : addresses.front();
}

CIp CIp::Resolve(const char *host, bool ipv4, bool ipv6, bool ipv4First)
{
    const auto addresses = ResolveAll(host, ipv4, ipv6, ipv4First);
    return addresses.empty() ? CIp() : addresses.front();
}

std::vector<CIp> CIp::ResolveAll(const char *host, bool ipv4, bool ipv6, bool ipv4First)
{
    if ( !ipv4 && !ipv6 )
        return {};

    auto addresses = Lookup(host, AF_UNSPEC, 0);
    addresses.erase(std::remove_if(addresses.begin(), addresses.end(), [=](const CIp &ip) {
        return ip.IsUnspecified() || (ip.GetFamily() == AF_INET ? !ipv4 : !ipv6);
    }), addresses.end());
    const int preferred = ipv4First ? AF_INET : AF_INET6;
    std::stable_partition(addresses.begin(), addresses.end(), [=](const CIp &ip) {
        return ip.GetFamily() == preferred;
    });
    return addresses;
}

void CIp::SetSockAddr(const struct sockaddr *addr, socklen_t len)
{
    m_Addr = {};
    if ( addr->sa_family == AF_INET && len >= sizeof(struct sockaddr_in) )
    {
        std::memcpy(&m_Addr, addr, sizeof(struct sockaddr_in));
    }
    else if ( addr->sa_family == AF_INET6 && len >= sizeof(struct sockaddr_in6) )
    {
        const auto &v6 = reinterpret_cast<const struct sockaddr_in6 &>(*addr);
        if ( IN6_IS_ADDR_V4MAPPED(&v6.sin6_addr) )
        {
            struct sockaddr_in v4 = {};
            v4.sin_family = AF_INET;
            v4.sin_port = v6.sin6_port;
            std::memcpy(&v4.sin_addr, &v6.sin6_addr.s6_addr[12], sizeof(v4.sin_addr));
            std::memcpy(&m_Addr, &v4, sizeof(v4));
        }
        else
        {
            std::memcpy(&m_Addr, addr, sizeof(v6));
        }
    }
}

socklen_t CIp::GetSockAddrLen() const
{
    if ( GetFamily() == AF_INET )
        return sizeof(struct sockaddr_in);
    if ( GetFamily() == AF_INET6 )
        return sizeof(struct sockaddr_in6);
    return 0;
}

uint32_t CIp::GetAddr() const
{
    return GetFamily() == AF_INET ? V4().sin_addr.s_addr : 0;
}

uint16_t CIp::GetPort() const
{
    if ( GetFamily() == AF_INET )
        return V4().sin_port;
    return GetFamily() == AF_INET6 ? V6().sin6_port : 0;
}

void CIp::SetPort(uint16_t port)
{
    if ( GetFamily() == AF_INET )
        reinterpret_cast<struct sockaddr_in &>(m_Addr).sin_port = port;
    else if ( GetFamily() == AF_INET6 )
        reinterpret_cast<struct sockaddr_in6 &>(m_Addr).sin6_port = port;
}

bool CIp::IsUnspecified() const
{
    if ( GetFamily() == AF_INET )
        return GetAddr() == INADDR_ANY;
    return GetFamily() == AF_INET6 && IN6_IS_ADDR_UNSPECIFIED(&V6().sin6_addr);
}

bool CIp::IsLoopback() const
{
    if ( GetFamily() == AF_INET )
        return (ntohl(GetAddr()) >> 24) == 127;
    return GetFamily() == AF_INET6 && IN6_IS_ADDR_LOOPBACK(&V6().sin6_addr);
}

std::string CIp::ToString() const
{
    char addr[INET6_ADDRSTRLEN];
    if ( GetFamily() == AF_INET && inet_ntop(AF_INET, &V4().sin_addr, addr, sizeof(addr)) )
        return addr;
    if ( GetFamily() == AF_INET6 && inet_ntop(AF_INET6, &V6().sin6_addr, addr, sizeof(addr)) )
    {
        if ( V6().sin6_scope_id != 0 )
            return std::string(addr) + "%" + std::to_string(V6().sin6_scope_id);
        return addr;
    }
    return "";
}

std::string CIp::ToEndpointString() const
{
    if ( !IsValid() )
        return "";
    const auto port = std::to_string(ntohs(GetPort()));
    return GetFamily() == AF_INET6 ? "[" + ToString() + "]:" + port : ToString() + ":" + port;
}

CIp::operator const char *() const
{
    // Keep independent values for multiple addresses in the same expression.
    // The legacy conversion is for immediate logging; ToString() owns its text.
    thread_local char text[8][INET6_ADDRSTRLEN + 12];
    thread_local unsigned index = 0;
    char *slot = text[index++ % 8];
    std::snprintf(slot, sizeof(text[0]), "%s", ToString().c_str());
    return slot;
}

int CIp::CompareAddress(const CIp &ip) const
{
    if ( GetFamily() != ip.GetFamily() )
        return GetFamily() < ip.GetFamily() ? -1 : 1;
    if ( GetFamily() == AF_INET )
        return std::memcmp(&V4().sin_addr, &ip.V4().sin_addr, sizeof(struct in_addr));
    if ( GetFamily() == AF_INET6 )
    {
        const int cmp = std::memcmp(&V6().sin6_addr, &ip.V6().sin6_addr, sizeof(struct in6_addr));
        if ( cmp != 0 )
            return cmp;
        if ( V6().sin6_scope_id != ip.V6().sin6_scope_id )
            return V6().sin6_scope_id < ip.V6().sin6_scope_id ? -1 : 1;
    }
    return 0;
}

bool CIp::IsSameAddress(const CIp &ip) const
{
    return CompareAddress(ip) == 0;
}

bool CIp::operator==(const CIp &ip) const
{
    return IsSameAddress(ip) && GetPort() == ip.GetPort();
}

bool CIp::operator<(const CIp &ip) const
{
    const int cmp = CompareAddress(ip);
    return cmp < 0 || (cmp == 0 && GetPort() < ip.GetPort());
}

bool CIp::IsSamePeerAs(const CIp &ip) const
{
    return IsValid() && IsSameAddress(ip) && (!IsLoopback() || GetPort() == ip.GetPort());
}
