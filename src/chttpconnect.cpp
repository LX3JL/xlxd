#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <unistd.h>

#include "chttpconnect.h"
#include "cip.h"
#include "main.h"
#include "cconfig.h"

static bool ConnectWithTimeout(int socket, const CIp &address, int timeoutMs)
{
    const int flags = ::fcntl(socket, F_GETFL, 0);
    if ( flags < 0 || ::fcntl(socket, F_SETFL, flags | O_NONBLOCK) < 0 )
        return false;

    if ( ::connect(socket, address.GetSockAddr(), address.GetSockAddrLen()) < 0 )
    {
        if ( errno != EINPROGRESS )
            return false;

        struct pollfd pending = {socket, POLLOUT, 0};
        if ( ::poll(&pending, 1, timeoutMs) <= 0 )
            return false;

        int error = 0;
        socklen_t length = sizeof(error);
        if ( ::getsockopt(socket, SOL_SOCKET, SO_ERROR, &error, &length) < 0 || error != 0 )
            return false;
    }
    return ::fcntl(socket, F_SETFL, flags) == 0;
}

int HttpConnect(const char *hostname, int port, int rwTimeoutSeconds)
{
    const auto preference = g_Config.GetPeerAddressFamily();
    auto addresses = CIp::ResolveAll(hostname, true, preference != "ipv4-only",
                                     preference == "ipv4-first");
    if ( addresses.empty() )
    {
        std::cout << "Host " << hostname << " not found" << std::endl;
        return -1;
    }

    // Give each family its own 10-second connect budget so a stalled
    // preferred family cannot prevent trying the other family.
    using Clock = std::chrono::steady_clock;
    auto first = addresses.begin();
    while ( first != addresses.end() )
    {
        const int family = first->GetFamily();
        auto end = first;
        while ( end != addresses.end() && end->GetFamily() == family )
            ++end;

        const auto deadline = Clock::now() + std::chrono::seconds(10);
        for ( auto address = first; address != end; ++address )
        {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - Clock::now()).count();
            if ( remaining <= 0 )
                break;

            address->SetPort(htons(port));
            const int fd = ::socket(family, SOCK_STREAM, 0);
            if ( fd < 0 )
                continue;

            const int timeout = remaining / (end - address);
            if ( ConnectWithTimeout(fd, *address, timeout) )
            {
                const struct timeval rwTimeout = {rwTimeoutSeconds, 0};
                ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &rwTimeout, sizeof(rwTimeout));
                ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &rwTimeout, sizeof(rwTimeout));
                return fd;
            }
            ::close(fd);
        }
        first = end;
    }

    std::cout << "Cannot establish connection with host " << hostname << std::endl;
    return -1;
}
