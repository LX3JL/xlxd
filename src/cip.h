//
//  cip.h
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

#ifndef cip_h
#define cip_h

#include <netinet/in.h>
#include <string>
#include <vector>

class CIp
{
public:
    CIp() = default;
    explicit CIp(const struct sockaddr_in *);
    CIp(const char *);

    static CIp Parse(const char *);
    static CIp Resolve(const char *, bool ipv4, bool ipv6, bool ipv4First = false);
    static std::vector<CIp> ResolveAll(const char *, bool ipv4, bool ipv6, bool ipv4First = false);

    void SetSockAddr(const struct sockaddr *, socklen_t);
    void SetSockAddr(const struct sockaddr_in *addr)
    {
        SetSockAddr(reinterpret_cast<const struct sockaddr *>(addr), sizeof(*addr));
    }
    const struct sockaddr *GetSockAddr() const
    {
        return reinterpret_cast<const struct sockaddr *>(&m_Addr);
    }
    socklen_t GetSockAddrLen() const;
    int GetFamily() const { return GetSockAddr()->sa_family; }
    bool IsValid() const { return GetFamily() == AF_INET || GetFamily() == AF_INET6; }
    bool IsUnspecified() const;
    bool IsLoopback() const;

    // The IPv4 address and the UDP port use network byte order.
    uint32_t GetAddr() const;
    uint16_t GetPort() const;
    void SetPort(uint16_t);
    std::string ToString() const;
    std::string ToEndpointString() const;
    operator const char *() const;

    bool operator==(const CIp &) const;
    bool operator<(const CIp &) const;
    bool IsSameAddress(const CIp &) const;
    // Loopback services are distinguished by port. Remote peers can change ports.
    bool IsSamePeerAs(const CIp &) const;

private:
    int CompareAddress(const CIp &) const;
    const struct sockaddr_in &V4() const { return reinterpret_cast<const struct sockaddr_in &>(m_Addr); }
    const struct sockaddr_in6 &V6() const { return reinterpret_cast<const struct sockaddr_in6 &>(m_Addr); }
    struct sockaddr_storage m_Addr = {};
};

#endif /* cip_h */
