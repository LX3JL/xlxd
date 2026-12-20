//
//  cudpsocket.h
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

#ifndef cudpsocket_h
#define cudpsocket_h

#include <sys/types.h>
//#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <mutex>

#include "main.h"
#include "cip.h"
#include "cbuffer.h"

////////////////////////////////////////////////////////////////////////////////////////
// define

#define UDP_BUFFER_LENMAX       1024


// A protocol owns one socket per enabled family. A per-socket lock keeps
// each DSCP change and its datagram sends together across transmit threads.
// The owner stops its receive thread before opening or closing the sockets.
class CUdpSocket
{
public:
    CUdpSocket() = default;
    ~CUdpSocket();

    CUdpSocket(const CUdpSocket &) = delete;
    CUdpSocket &operator=(const CUdpSocket &) = delete;

    bool Open(uint16);
    bool Open(uint16, const CIp &);
    void Close();
    bool SupportsFamily(int) const;

    int Receive(CBuffer *, CIp *, int);

    int Send(const CBuffer &, const CIp &);
    int Send(const CBuffer &, const CIp &, uint16);
    int Send(const char *, const CIp &);
    int Send(const char *, const CIp &, uint16);
    int SendVoice(const CBuffer &, const CIp &);
    int SendVoice(const CBuffer &, const CIp &, uint16);
    static void LogDscpStatus();

protected:
    int GetSocket() const { return m_Ipv4.fd; }

private:
    struct Socket
    {
        mutable std::mutex sendMutex;
        int fd = -1;
        int tos = 0;
        bool tosValid = true;
    };

    bool Bind(uint16, const CIp &);
    int SendTo(const void *, size_t, const CIp &, bool voice);
    static void SetTosIfChanged(Socket &, int family, int tos);

    Socket m_Ipv4;
    Socket m_Ipv6;
    bool m_ReceiveIpv6First = false;
};

#endif /* cudpsocket_h */
