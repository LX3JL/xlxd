//
//  ctranscoder.h
//  xlxd
//
//  Created by Jean-Luc Deltombe (LX3JL) on 13/04/2017.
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

#ifndef ctranscoder_h
#define ctranscoder_h

#include <atomic>
#include <string>
#include "csemaphore.h"
#include "ccodecstream.h"
#include "cudpsocket.h"

////////////////////////////////////////////////////////////////////////////////////////
// define


////////////////////////////////////////////////////////////////////////////////////////
// class

class CPacketStream;

class CTranscoder
{
public:
    // constructor
    CTranscoder();
    
    // destructor
    virtual ~CTranscoder();

    // initialization
    bool Init(void);
    void Close(void);

    // AMBEd's IP or hostname from xlxd.ini, looked up when it changes.
    // Called from the main thread only, at start-up and after each reload.
    void SetServer(const std::string &);

    // locks
    void Lock(void)                     { m_Mutex.lock(); }
    void Unlock(void)                   { m_Mutex.unlock(); }
    
    // status
    bool IsConnected(void) const        { return m_bConnected.load(); }
    
    // manage streams
    CCodecStream *GetStream(CPacketStream *, uint8);
    void ReleaseStream(CCodecStream *);
    
    // task
    static void Thread(CTranscoder *);
    void Task(void);

protected:
    // AMBEd's current address, false if it has none
    bool GetIp(CIp *) const;

    // the address our sockets to AMBEd bind to, for AMBEd at this address
    static CIp LocalIpFor(const CIp &);

    // keepalive helpers
    void HandleKeepalives(void);

    // packet decoding helpers
    bool IsValidKeepAlivePacket(const CBuffer &);
    bool IsValidStreamDescrPacket(const CBuffer &, uint16 *, uint16 *);
    bool IsValidNoStreamAvailablePacket(const CBuffer&);

    // packet encoding helpers
    void EncodeKeepAlivePacket(CBuffer *);
    void EncodeOpenstreamPacket(CBuffer *, uint8, uint8, uint8, uint8);
    void EncodeClosestreamPacket(CBuffer *, uint16);
    
protected:
    // streams
    std::mutex                  m_Mutex;
    std::vector<CCodecStream *> m_Streams;

    // sync objects for Openstream
    CSemaphore      m_SemaphoreOpenStream;
    std::atomic<bool> m_bStreamOpened;
    std::atomic<bool> m_bWaitingForStream;  // true while GetStream is waiting for a response
    std::atomic<uint16> m_StreamidOpenStream;
    std::atomic<uint16> m_PortOpenStream;
    
    // thread
    std::atomic<bool> m_bStopThread;
    std::thread     *m_pThread;

    // AMBEd's address. Its own lock, not m_Mutex: GetStream() holds m_Mutex
    // while it waits for AMBEd's reply, which the transcoder thread handles.
    mutable std::mutex m_IpMutex;
    CIp             m_Ip;
    bool            m_bHaveIp;          // false until a lookup succeeds
    std::string     m_Server;           // IP or hostname in use, main thread only
    std::atomic<bool> m_bKeepaliveNow;  // send a keepalive now, after a change

    // socket
    uint16          m_uiPort;           // AMBEd port, TRANSCODER_PORT
    CUdpSocket      m_Socket;
    CIp             m_LocalIp;          // our end, set by Init()
    bool            m_bSocketOpen;      // Init() has bound m_LocalIp
    std::atomic<bool> m_bConnected;

    // time
    CTimePoint      m_LastKeepaliveTime;
    CTimePoint      m_LastActivityTime;
};


////////////////////////////////////////////////////////////////////////////////////////
#endif /* ctranscoder_h */
