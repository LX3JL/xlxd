//
//  cysfnodedirhttp.cpp
//  xlxd
//
//  Created by Jean-Luc Deltombe (LX3JL) on 08/10/2019.
//  Copyright © 2019 Jean-Luc Deltombe (LX3JL). All rights reserved.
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

#include <string.h>
#include <chrono>
#include "chttpconnect.h"
#include "main.h"
#include "creflector.h"
#include "cysfnodedirhttp.h"

#if (YSFNODEDB_USE_RLX_SERVER == 1)
CYsfNodeDirHttp g_YsfNodeDir;
#endif


////////////////////////////////////////////////////////////////////////////////////////
// refresh

bool CYsfNodeDirHttp::LoadContent(CBuffer *buffer)
{
    // get file from xlxapi server
    return HttpGet("xlxapi.rlx.lu", "api/exportysfrepeaters.php", 80, buffer);
}

bool CYsfNodeDirHttp::RefreshContent(const CBuffer &buffer)
{
    bool ok = false;

    // clear directory
    clear();
    
    // scan buffer
    if ( buffer.size() > 0 )
    {
        // crack it
        char *ptr1 = (char *)buffer.data();
        char *ptr2;
        
        // get next line
        while ( (ptr2 = ::strchr(ptr1, '\n')) != NULL )
        {
            *ptr2 = 0;
            // get items
            char *callsign;
            char *txfreq;
            char *rxfreq;
            if ( ((callsign = ::strtok(ptr1, ";")) != NULL) )
            {
                if ( ((txfreq = ::strtok(NULL, ";")) != NULL) )
                {
                    if ( ((rxfreq = ::strtok(NULL, ";")) != NULL) )
                    {
                        // new entry
                        CCallsign cs(callsign);
                        CYsfNode node(cs, atoi(txfreq), atoi(rxfreq));
                        if ( cs.IsValid() && node.IsValid() )
                        {
                            insert(std::pair<CCallsign, CYsfNode>(cs, node));
                        }
                    }
                }
            }
            // next line
            ptr1 = ptr2+1;
        }
        
        // done
        ok = true;
    }
    
    // report
    std::cout << "Read " << size() << " YSF nodes from xlxapi.rlx.lu database " << std::endl;
    
    // done
    return ok;
}


////////////////////////////////////////////////////////////////////////////////////////
// httpd helpers

#define YSFNODE_HTTPGET_SIZEMAX        (256)
#define HTTPGET_RW_TIMEOUT_SEC         (5)
#define HTTPGET_TOTAL_TIMEOUT_SEC      (60)

bool CYsfNodeDirHttp::HttpGet(const char *hostname, const char *filename, int port, CBuffer *buffer)
{
    const int sock_id = HttpConnect(hostname, port, HTTPGET_RW_TIMEOUT_SEC);
    if ( sock_id < 0 )
        return false;

    char request[YSFNODE_HTTPGET_SIZEMAX];
    int requestLen = ::snprintf(request, sizeof(request),
        "GET /%s HTTP/1.0\r\nHost: %s\r\nFrom: %s\r\nUser-Agent: xlxd\r\n\r\n",
        filename, hostname, (const char *)g_Reflector.GetCallsign());
    if ( requestLen > 0 && requestLen < (int)sizeof(request) )
    {
        ::write(sock_id, request, requestLen);
    }

    buffer->clear();
    bool ok = false;
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(HTTPGET_TOTAL_TIMEOUT_SEC);
    while ( std::chrono::steady_clock::now() < deadline )
    {
        char buf[1440];
        ssize_t len = ::read(sock_id, buf, sizeof(buf));
        if ( len > 0 )
        {
            buffer->Append((uint8 *)buf, (int)len);
            ok = true;
            continue;
        }
        if ( len == 0 )
        {
            break;
        }
        break;
    }
    buffer->Append((uint8)0);

    ::close(sock_id);
    return ok;
}
