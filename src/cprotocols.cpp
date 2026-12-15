//
//  cprotocols.cpp
//  xlxd
//
//  Created by Jean-Luc Deltombe (LX3JL) on 01/11/2015.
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
#include "cdextraprotocol.h"
#include "cdplusprotocol.h"
#include "cdcsprotocol.h"
#include "cxlxprotocol.h"
#include "cdmrplusprotocol.h"
#include "cdmrmmdvmprotocol.h"
#include "cysfprotocol.h"
#include "cg3protocol.h"
#include "cimrsprotocol.h"
#include "cm17protocol.h"
#include "cnxdnprotocol.h"
#include "cp25protocol.h"
#include "cprotocols.h"


////////////////////////////////////////////////////////////////////////////////////////
// constructor

CProtocols::CProtocols()
{
    for ( int i = 0; i < m_Protocols.size(); i++ )
    {
        m_Protocols[i] = NULL;
    }
}

////////////////////////////////////////////////////////////////////////////////////////
// destructor

CProtocols::~CProtocols()
{
    m_Mutex.lock();
    {
        for ( int i = 0; i < m_Protocols.size(); i++ )
        {
           delete m_Protocols[i];
        }
    }
    m_Mutex.unlock();
}

////////////////////////////////////////////////////////////////////////////////////////
// initialization

////////////////////////////////////////////////////////////////////////////////////////
// single-mode build: only the slots marked true are created. A slot left
// false gets no object, opens no socket, accepts no links and creates no
// peers, and the router skips it.
//
//   D-Star : 0 DEXTRA, 1 DPLUS, 2 DCS, 7 G3
//   DMR    : 4 DMRPLUS, 5 DMRMMDVM
//   YSF    : 6 YSF, 8 IMRS
//   M17    : 9    NXDN : 10    P25 : 11
//   XLX interlink (carries every mode) : 3

static const bool g_ProtocolEnabled[NB_OF_PROTOCOLS] =
{
    false,  //  0 DEXTRA
    false,  //  1 DPLUS
    false,  //  2 DCS
    false,  //  3 XLX interlink
    false,   //  4 DMRPLUS
    false,   //  5 DMRMMDVM
    true,  //  6 YSF
    false,  //  7 G3
    false,  //  8 IMRS
    false,  //  9 M17
    false,  // 10 NXDN
    false,  // 11 P25
};

template <class T>
static bool CreateProtocol(std::array<CProtocol *, NB_OF_PROTOCOLS> &slots, int i)
{
    delete slots[i];
    slots[i] = NULL;
    if ( !g_ProtocolEnabled[i] )
    {
        return true;            // disabled is not a failure
    }
    slots[i] = new T;
    return slots[i]->Init();
}

bool CProtocols::Init(void)
{
    bool ok = true;
    
    m_Mutex.lock();
    {
        // create and initialize DEXTRA
        ok &= CreateProtocol<CDextraProtocol>(m_Protocols, 0);
        
        // create and initialize DPLUS
        ok &= CreateProtocol<CDplusProtocol>(m_Protocols, 1);
        
        // create and initialize DCS
        ok &= CreateProtocol<CDcsProtocol>(m_Protocols, 2);
        
        // create and initialize XLX - interlink
        ok &= CreateProtocol<CXlxProtocol>(m_Protocols, 3);
        
        // create and initialize DMRPLUS
        ok &= CreateProtocol<CDmrplusProtocol>(m_Protocols, 4);
        
        // create and initialize DMRMMDVM
        ok &= CreateProtocol<CDmrmmdvmProtocol>(m_Protocols, 5);
        
        // create and initialize YSF
        ok &= CreateProtocol<CYsfProtocol>(m_Protocols, 6);

        // create and initialize G3
        ok &= CreateProtocol<CG3Protocol>(m_Protocols, 7);

        // create and initialize IMRS
        ok &= CreateProtocol<CImrsProtocol>(m_Protocols, 8);

        // create and initialize M17
        ok &= CreateProtocol<CM17Protocol>(m_Protocols, 9);

        // create and initialize NXDN (peer-only)
        ok &= CreateProtocol<CNxdnProtocol>(m_Protocols, 10);

        // create and initialize P25 (peer-only)
        ok &= CreateProtocol<CP25Protocol>(m_Protocols, 11);
    }
    m_Mutex.unlock();
   
    // done
    return ok;
}

void CProtocols::Close(void)
{
    m_Mutex.lock();
    {
        for ( int i = 0; i < m_Protocols.size(); i++ )
        {
            if ( m_Protocols[i] != NULL )
            {
                m_Protocols[i]->Close();
            }
        }
    }
    m_Mutex.unlock();
}
