//
//  cudpsocket.cpp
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

#include "main.h"
#include "cconfig.h"
#include "creflector.h"
#include "cudpsocket.h"

#include <algorithm>
#include <cstring>
#include <poll.h>

CUdpSocket::~CUdpSocket()
{
    Close();
}

bool CUdpSocket::Open(uint16 port)
{
    Close();
    const auto &ipv4 = g_Reflector.GetListenIp();
    const auto &ipv6 = g_Reflector.GetListenIpv6();
    if ( (ipv4.IsValid() && !Bind(port, ipv4)) || (ipv6.IsValid() && !Bind(port, ipv6)) )
    {
        Close();
        return false;
    }
    return SupportsFamily(AF_INET) || SupportsFamily(AF_INET6);
}

bool CUdpSocket::Open(uint16 port, const CIp &ip)
{
    Close();
    if ( !ip.IsValid() )
    {
        errno = EAFNOSUPPORT;
        return false;
    }
    return Bind(port, ip);
}

bool CUdpSocket::Bind(uint16 port, const CIp &ip)
{
    const int family = ip.GetFamily();
    const int fd = socket(family, SOCK_DGRAM, 0);
    CIp local(ip);
    local.SetPort(htons(port));

    if ( fd < 0 )
    {
        const int error = errno;
        std::cout << "Cannot open UDP socket for " << local.ToEndpointString()
                  << " (" << std::strerror(error) << ")" << std::endl;
        errno = error;
        return false;
    }

    const int yes = 1;
    if ( (family == AF_INET6 && setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &yes, sizeof(yes)) < 0)
         || fcntl(fd, F_SETFL, O_NONBLOCK) < 0
         || bind(fd, local.GetSockAddr(), local.GetSockAddrLen()) < 0 )
    {
        const int error = errno;
        close(fd);
        std::cout << "Cannot bind UDP socket to " << local.ToEndpointString()
                  << " (" << std::strerror(error) << ")" << std::endl;
        errno = error;
        return false;
    }

    Socket &sock = family == AF_INET ? m_Ipv4 : m_Ipv6;
    std::lock_guard<std::mutex> lock(sock.sendMutex);
    sock.fd = fd;
    return true;
}

void CUdpSocket::Close()
{
    for ( Socket *sock : {&m_Ipv4, &m_Ipv6} )
    {
        std::lock_guard<std::mutex> lock(sock->sendMutex);
        if ( sock->fd >= 0 )
            close(sock->fd);
        sock->fd = -1;
        sock->tos = 0;
        sock->tosValid = true;
    }
    m_ReceiveIpv6First = false;
}

bool CUdpSocket::SupportsFamily(int family) const
{
    if ( family != AF_INET && family != AF_INET6 )
        return false;

    const Socket &sock = family == AF_INET ? m_Ipv4 : m_Ipv6;
    std::lock_guard<std::mutex> lock(sock.sendMutex);
    return sock.fd >= 0;
}

int CUdpSocket::Receive(CBuffer *buffer, CIp *ip, int timeout)
{
    pollfd sockets[] = {{m_Ipv4.fd, POLLIN, 0}, {m_Ipv6.fd, POLLIN, 0}};
    if ( poll(sockets, 2, timeout) <= 0 )
        return -1;

    for ( int step = 0; step < 2; ++step )
    {
        const int index = (step + m_ReceiveIpv6First) % 2;
        const auto &sock = sockets[index];
        if ( !(sock.revents & POLLIN) )
            continue;

        struct sockaddr_storage from = {};
        socklen_t len = sizeof(from);
        buffer->resize(UDP_BUFFER_LENMAX);
        const int got = recvfrom(sock.fd, buffer->data(), buffer->size(), 0,
                                 reinterpret_cast<struct sockaddr *>(&from), &len);
        if ( got < 0 )
            continue;

        buffer->resize(got);
        ip->SetSockAddr(reinterpret_cast<const struct sockaddr *>(&from), len);
        m_ReceiveIpv6First = index == 0;
        return got;
    }
    return -1;
}

void CUdpSocket::SetTosIfChanged(Socket &sock, int family, int tos)
{
    if ( sock.tosValid && tos == sock.tos )
        return;

    const bool ipv6 = family == AF_INET6;
    if ( setsockopt(sock.fd, ipv6 ? IPPROTO_IPV6 : IPPROTO_IP,
                    ipv6 ? IPV6_TCLASS : IP_TOS, &tos, sizeof(tos)) == 0 )
    {
        sock.tos = tos;
        sock.tosValid = true;
        return;
    }

    const int error = errno;
    sock.tosValid = false;
    static std::atomic<bool> logged[2] = {{false}, {false}};
    if ( !logged[ipv6].exchange(true) )
    {
        std::cout << "Warning: setsockopt(" << (ipv6 ? "IPV6_TCLASS" : "IP_TOS")
                  << "=" << tos << ") failed (" << std::strerror(error)
                  << "), subsequent sends will retry" << std::endl;
    }
}

int CUdpSocket::SendTo(const void *data, size_t size, const CIp &ip, bool voice)
{
    const int family = ip.GetFamily();
    if ( family != AF_INET && family != AF_INET6 )
    {
        errno = EAFNOSUPPORT;
        return -1;
    }

    Socket &sock = family == AF_INET ? m_Ipv4 : m_Ipv6;
    std::lock_guard<std::mutex> lock(sock.sendMutex);
    if ( sock.fd < 0 )
    {
        errno = EAFNOSUPPORT;
        return -1;
    }
    SetTosIfChanged(sock, family, voice ? std::max(0, g_Config.GetVoiceTos()) : 0);

    for ( int retries = 0; ; ++retries )
    {
        const int sent = sendto(sock.fd, data, size, 0, ip.GetSockAddr(), ip.GetSockAddrLen());
        if ( sent >= 0 || !voice || errno != EAGAIN || retries >= 5 )
            return sent;
        usleep(1000);
    }
}

int CUdpSocket::Send(const CBuffer &buffer, const CIp &ip)
{
    return SendTo(buffer.data(), buffer.size(), ip, false);
}

int CUdpSocket::Send(const CBuffer &buffer, const CIp &ip, uint16 port)
{
    CIp dest(ip);
    dest.SetPort(htons(port));
    return Send(buffer, dest);
}

int CUdpSocket::Send(const char *buffer, const CIp &ip)
{
    return SendTo(buffer, std::strlen(buffer), ip, false);
}

int CUdpSocket::Send(const char *buffer, const CIp &ip, uint16 port)
{
    CIp dest(ip);
    dest.SetPort(htons(port));
    return Send(buffer, dest);
}

int CUdpSocket::SendVoice(const CBuffer &buffer, const CIp &ip)
{
    return SendTo(buffer.data(), buffer.size(), ip, true);
}

int CUdpSocket::SendVoice(const CBuffer &buffer, const CIp &ip, uint16 port)
{
    CIp dest(ip);
    dest.SetPort(htons(port));
    return SendVoice(buffer, dest);
}

void CUdpSocket::LogDscpStatus(void)
{
    // DSCP_VALUE is range checked when xlxd.ini is read
    int tos = g_Config.GetVoiceTos();
    if ( tos >= 0 )
    {
        std::cout << "Voice packets marked DSCP " << (tos >> 2)
                  << "; signalling packets unmarked (BE)" << std::endl;
    }
    else
    {
        std::cout << "Voice packets not marked, DSCP marking is off" << std::endl;
    }
}
