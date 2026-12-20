//
//  ccallsignlistitem.h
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

#ifndef ccallsignlistitem_h
#define ccallsignlistitem_h

#include <vector>
#include "main.h"
#include "ccallsign.h"
#include "cip.h"

////////////////////////////////////////////////////////////////////////////////////////
// define

#define URL_MAXLEN          256

////////////////////////////////////////////////////////////////////////////////////////
// class

class CCallsignListItem
{
public:
    // constructor
    CCallsignListItem();
    CCallsignListItem(const CCallsign &, const CIp &, const char *);
    CCallsignListItem(const CCallsign &, const char *, const char *);
    CCallsignListItem(const CCallsignListItem &);
    
    // destructor
    virtual ~CCallsignListItem() {}

    // compare
    bool HasSameCallsign(const CCallsign &) const;
    bool HasSameCallsignWithWildcard(const CCallsign &) const;
    bool HasModuleListed(char) const;
    bool CheckListedModules(char*) const;
    
    // get
    const CCallsign &GetCallsign(void) const        { return m_Callsign; }
    const std::vector<CIp> &GetAddresses(void) const { return m_Addresses; }
    bool HasAddress(const CIp &) const;
    const char *GetModules(void)                    { return m_Modules; }
    uint16 GetPort(void) const                      { return m_uiPort; }

    // For REF peers: modules string is "XY" where X=local module, Y=remote module
    char GetLocalModule(void) const                 { return (m_Modules[0] != '\0') ? m_Modules[0] : ' '; }
    char GetRemoteModule(void) const                { return (m_Modules[1] != '\0') ? m_Modules[1] : m_Modules[0]; }

    // set
    void SetPort(uint16 port)                       { m_uiPort = port; }

    // update
    void ResolveAddresses(void);

protected:
    // data
    CCallsign   m_Callsign;
    char        m_szUrl[URL_MAXLEN+1];
    std::vector<CIp> m_Addresses;
    char        m_Modules[NB_MODULES_MAX+1];
    uint16      m_uiPort;   // custom port (0 = use protocol default)
};


////////////////////////////////////////////////////////////////////////////////////////

#endif /* ccallsignlistitem_h */
