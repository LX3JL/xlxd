// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdlib>
#include <cstring>
#include <netdb.h>
#include <unistd.h>

#include "main.h"
#include "cconfig.h"
#include "chttpconnect.h"

// Use the resolver's loopback addresses for this fixture host so the test
// does not depend on which families /etc/hosts assigns to localhost.
extern "C" int __real_getaddrinfo(const char *, const char *, const addrinfo *, addrinfo **);
extern "C" int __wrap_getaddrinfo(const char *host, const char *service,
                                  const addrinfo *hints, addrinfo **result)
{
    if ( host && std::strcmp(host, "loopback.test") == 0 )
        return __real_getaddrinfo(nullptr, "0", hints, result);
    return __real_getaddrinfo(host, service, hints, result);
}

int main(int argc, char **argv)
{
    if ( argc != 4 || !g_Config.Load(argv[1]) )
        return 2;

    const int fd = HttpConnect(argv[2], std::atoi(argv[3]), 5);
    if ( fd < 0 )
        return 1;

    sockaddr_storage peer;
    socklen_t length = sizeof(peer);
    const int status = getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &length);
    close(fd);
    if ( status < 0 )
        return 2;
    std::cout << (peer.ss_family == AF_INET6 ? "IPv6" : "IPv4") << std::endl;
    return 0;
}
