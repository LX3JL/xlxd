//
//  cbuffer.cpp
//  xlxd
//
//  Created by Jean-Luc Deltombe (LX3JL) on 02/11/2015.
//  Copyright © 2015 Jean-Luc Deltombe (LX3JL). All rights reserved.
//  Copyright (c) 2026 Luc Engelmann (LX1IQ)
//  Maintenance and further development of XLX.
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
#include <string.h>
#include "cprotocol.h"

////////////////////////////////////////////////////////////////////////////////////////
// constructor

CBuffer::CBuffer(const uint8 *buffer, int len)
{
    resize(len);
    ::memcpy(data(), buffer, len);
}

////////////////////////////////////////////////////////////////////////////////////////
// set

void CBuffer::Set(const uint8 *buffer, int len)
{
    resize(len);
    ::memcpy(data(), buffer, len);
}

void CBuffer::Set(const char *sz)
{
    resize(::strlen(sz)+1);
    ::strcpy((char *)data(), sz);
}

void CBuffer::SetFromAsciiHex(const char *sz, int len)
{
    char ascii[3];
    
    resize(len/2);
    ascii[2] = 0x00;
    for ( int i = 0; i < len/2; i++ )
    {
        ::memcpy(ascii, sz+(i*2), 2);
        data()[i] = ::strtol(ascii, NULL, 16);
    }
}


void CBuffer::Append(const uint8 *buffer, int len)
{
    const size_type n = size();
    if ( len == 0 ) return;
    resize(n + static_cast<size_type>(len));
    ::memcpy(&(data()[n]), buffer, len);
}

void CBuffer::Append(uint8 ui, int len)
{
    const size_type n = size();
    if ( len == 0 ) return;
    resize(n + static_cast<size_type>(len));
    ::memset(&(data()[n]), ui, len);
}

void CBuffer::Append(uint8 ui)
{
    const size_type n = size();
    resize(n+sizeof(uint8));
    ::memcpy(&(data()[n]), &ui, sizeof(uint8));
}

void CBuffer::Append(uint16 ui)
{
    const size_type n = size();
    resize(n+sizeof(uint16));
    ::memcpy(&(data()[n]), &ui, sizeof(uint16));
}

void CBuffer::Append(uint32 ui)
{
    const size_type n = size();
    resize(n+sizeof(uint32));
    ::memcpy(&(data()[n]), &ui, sizeof(uint32));
}

void CBuffer::Append(const char *sz)
{
    insert(end(), sz, sz + ::strlen(sz));
    Append((uint8)0x00);
}

void CBuffer::AppendAsAsciiHex(uint8 *buffer, int len)
{
    char sz[3];
    for ( int i = 0; i < len; i++ )
    {
        ::sprintf(sz, "%02X", buffer[i]);
        Append((uint8 *)sz, 2);
    }
}


void CBuffer::ReplaceAt(int i, uint8 ui)
{
    if ( size() < (i+sizeof(uint8)) )
    {
        resize(i+sizeof(uint8));
    }
    *(uint8 *)(&(data()[i])) = ui;
}

void CBuffer::ReplaceAt(int i, uint16 ui)
{
    if ( size() < (i+sizeof(uint16)) )
    {
        resize(i+sizeof(uint16));
    }
    ::memcpy(&(data()[i]), &ui, sizeof(uint16));
}

void CBuffer::ReplaceAt(int i, uint32 ui)
{
    if ( size() < (i+sizeof(uint32)) )
    {
        resize(i+sizeof(uint32));
    }
    ::memcpy(&(data()[i]), &ui, sizeof(uint32));
}

void CBuffer::ReplaceAt(int i, const uint8 *ptr, int len)
{
    const size_type pos = static_cast<size_type>(i);
    const size_type count = static_cast<size_type>(len);
    const size_type endPos = pos + count;
    if ( size() < endPos )
    {
        resize(endPos);
    }
    if ( count != 0 )
    {
        ::memcpy(data() + pos, ptr, count);
    }
}

////////////////////////////////////////////////////////////////////////////////////////
// operation

int CBuffer::Compare(const uint8 *buffer, int len) const
{
    return Compare(buffer, 0, len);
}

int CBuffer::Compare(const uint8 *buffer, int off, int len) const
{
    if ( (off < 0) || (len < 0) )
    {
        return -1;
    }
    const size_type pos = static_cast<size_type>(off);
    const size_type count = static_cast<size_type>(len);
    if ( (pos > size()) || (count > size() - pos) )
    {
        return -1;
    }
    return count == 0 ? 0 : ::memcmp(data() + pos, buffer, count);
}


////////////////////////////////////////////////////////////////////////////////////////
// operator

bool CBuffer::operator ==(const CBuffer &Buffer) const
{
    if ( size() == Buffer.size() )
    {
        return (::memcmp((const char *)data(), (const char *)Buffer.data(), size()) == 0);
    }
    return false;
}

bool CBuffer::operator ==(const char *sz) const
{
    if ( size() == ::strlen(sz) )
    {
        return (::memcmp((const char *)data(), sz, size()) == 0);
    }
    return false;
}

CBuffer::operator const char *() const
{
    return (const char *)data();
}

////////////////////////////////////////////////////////////////////////////////////////
// debug

void CBuffer::DebugDump(std::ofstream &debugout) const
{
    // dump an hex line
    for ( size_type i = 0; i < size(); i++ )
    {
        char sz[16];
        //sprintf(sz, "%02X", data()[i]);
        sprintf(sz, "0x%02X", data()[i]);
        debugout << sz;
        if ( i == size()-1 )
        {
            debugout << std::endl;
        }
        else
        {
            debugout << ',';
        }
    }
}

void CBuffer::DebugDumpAscii(std::ofstream &debugout) const
{
    // dump an ascii line
    for ( size_type i = 0; i < size(); i++ )
    {
        char c = data()[i];
        if ( isascii(c) )
        {
            debugout << c;
        }
        else
        {
            debugout << '.';
        }
        if ( i == size()-1 )
        {
            debugout << std::endl;
        }
        //else
        //{
        //    debugout << ',';
        //}
    }
}


