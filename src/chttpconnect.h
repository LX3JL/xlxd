#ifndef CHTTPCONNECT_H
#define CHTTPCONNECT_H

// Connect using the configured address-family preference. The caller owns
// the returned socket. Returns -1 if none of the resolved endpoints respond.
int HttpConnect(const char *hostname, int port, int rwTimeoutSeconds);

#endif
