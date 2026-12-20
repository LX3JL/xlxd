//
//  cxlxcallsignlist.cpp
//  xlxd
//
//  Created by Jean-Luc Deltombe (LX3JL) on 31/01/2016.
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

#include <algorithm>
#include <string.h>
#include "main.h"
#include "cpeercallsignlist.h"


namespace {
bool ParsePeerEndpoint(const std::string &endpoint, std::string &host, uint16 &port)
{
    if ( endpoint.empty() )
        return false;
    std::string portText;
    if ( endpoint.front() == '[' )
    {
        const auto close = endpoint.find(']');
        if ( close == std::string::npos )
            return false;
        host = endpoint.substr(1, close - 1);
        if ( host.empty() || (host.find(':') != std::string::npos && !CIp::Parse(host.c_str()).IsValid()) )
            return false;
        if ( close + 1 == endpoint.size() )
            return true;
        if ( endpoint[close + 1] != ':' )
            return false;
        portText = endpoint.substr(close + 2);
    }
    else
    {
        const auto colon = endpoint.find(':');
        if ( colon == std::string::npos || endpoint.find(':', colon + 1) != std::string::npos )
        {
            host = endpoint;
            return colon == std::string::npos || CIp::Parse(host.c_str()).IsValid();
        }
        host = endpoint.substr(0, colon);
        portText = endpoint.substr(colon + 1);
    }

    if ( host.empty() || portText.empty() || portText.size() > 5 ||
         !std::all_of(portText.begin(), portText.end(), [](char c) { return c >= '0' && c <= '9'; }) )
        return false;
    const auto value = std::stoul(portText);
    if ( value == 0 || value > 65535 )
        return false;
    port = static_cast<uint16>(value);
    return true;
}
}

////////////////////////////////////////////////////////////////////////////////////////
// file io

bool CPeerCallsignList::LoadFromFile(const char *filename)
{
    std::ifstream file(filename);
    if ( !file.is_open() )
    {
        std::cout << "Gatekeeper cannot find " << filename << std::endl;
        return false;
    }

    std::vector<CCallsignListItem> snapshot;
    bool hasRecords = false;
    std::string line;
    while ( std::getline(file, line) )
    {
        const auto first = line.find_first_not_of(" \t\r");
        if ( first == std::string::npos || line[first] == '#' )
            continue;

        hasRecords = true;
        char *state = nullptr;
        const char *name = ::strtok_r(&line[first], " ,\t\r", &state);
        const char *endpoint = ::strtok_r(nullptr, " ,\t\r", &state);
        const char *modules = ::strtok_r(nullptr, " ,\t\r", &state);
        if ( name == nullptr || endpoint == nullptr || modules == nullptr )
            continue;

        const std::string peerName(name);
        const auto numberedPeer = [&peerName](const std::string &prefix) {
            return peerName.size() > prefix.size() && peerName.compare(0, prefix.size(), prefix) == 0 &&
                   peerName[prefix.size()] >= '0' && peerName[prefix.size()] <= '9';
        };
        const bool isYsfPeer = peerName.compare(0, 3, "YSF") == 0;
        const bool isNxdnPeer = numberedPeer("NX");
        const bool isP25Peer = numberedPeer("P25");
        const bool isRefPeer = numberedPeer("REF");
        const bool isXrfPeer = numberedPeer("XRF");
        const bool isDcsPeer = numberedPeer("DCS");

        CCallsign callsign;
        if ( isYsfPeer )
            callsign.SetYsfCallsign(name);
        else if ( isNxdnPeer )
            callsign.SetNxdnCallsign(name);
        else if ( isP25Peer )
            callsign.SetP25Callsign(name);
        else
            callsign.SetCallsign(name);

        uint16 port = 0;
        std::string host;
        if ( !ParsePeerEndpoint(endpoint, host, port) || host.size() > URL_MAXLEN )
        {
            std::cout << "Gatekeeper: invalid endpoint for peer " << callsign << std::endl;
            continue;
        }

        const bool singleModule = isYsfPeer || isNxdnPeer || isP25Peer;
        const bool pairedModules = isRefPeer || isXrfPeer || isDcsPeer;
        if ( (singleModule && ::strlen(modules) != 1) ||
             (pairedModules && (::strlen(modules) != 2 ||
                                modules[0] < 'A' || modules[0] > 'Z' ||
                                modules[1] < 'A' || modules[1] > 'Z')) )
        {
            std::cout << "Gatekeeper: invalid module list '" << modules
                      << "' for peer " << callsign << std::endl;
            continue;
        }

        if ( port == 0 && (isNxdnPeer || isP25Peer) )
        {
            std::cout << "Gatekeeper: peer " << callsign
                      << " requires a port (host:port or [IPv6]:port)" << std::endl;
            continue;
        }

        if ( port == 0 && isYsfPeer )
            port = YSF_PORT;
        else if ( port == 0 && isRefPeer )
            port = DPLUS_PORT;
        else if ( port == 0 && isXrfPeer )
            port = DEXTRA_PORT;
        else if ( port == 0 && isDcsPeer )
            port = DCS_PORT;

        CCallsignListItem item(callsign, host.c_str(), modules);
        item.SetPort(port);
        snapshot.push_back(item);
    }

    if ( file.bad() )
    {
        std::cout << "Gatekeeper could not read " << filename << std::endl;
        return false;
    }

    const auto count = snapshot.size();
    Lock();
    m_Filename = filename;
    GetLastModTime(&m_LastModTime);
    if ( hasRecords && snapshot.empty() )
    {
        // An intentionally empty file allows all XLX peers. Keep the last
        // valid policy when all records in its replacement are malformed.
        const bool havePreviousList = m_HasLoadedList;
        m_RejectAllPeers = !havePreviousList;
        Unlock();
        std::cout << "Gatekeeper: no valid interlink records in " << filename
                  << (havePreviousList ? " (keeping previous list)" : " (rejecting XLX peers)")
                  << std::endl;
        return false;
    }

    swap(snapshot);
    m_HasLoadedList = true;
    m_RejectAllPeers = false;
    Unlock();
    std::cout << "Gatekeeper loaded " << count << " lines from " << filename << std::endl;
    return true;
}

void CPeerCallsignList::RefreshAddresses(void)
{
    // The gatekeeper thread owns list updates. Lookups can keep using the
    // previous snapshot while DNS queries run.
    std::vector<CCallsignListItem> snapshot;
    Lock();
    snapshot.assign(begin(), end());
    Unlock();

    for ( auto &item : snapshot )
        item.ResolveAddresses();

    Lock();
    swap(snapshot);
    Unlock();
}

////////////////////////////////////////////////////////////////////////////////////////
// find by IP

CCallsignListItem *CPeerCallsignList::FindListItemByIp(const CIp &ip)
{
    CCallsignListItem *item = NULL;

    for ( int i = 0; i < size(); i++ )
    {
        if ( data()[i].HasAddress(ip) )
        {
            item = &(data()[i]);
            break;
        }
    }
    return item;
}

