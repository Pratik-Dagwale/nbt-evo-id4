/* This client shares the receiver's version encoder and parser. Its socket
 * is a separate transport. It never creates a fake USB attachment. */
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include "session.h"

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
typedef SOCKET endpoint;
#define BAD_SOCKET INVALID_SOCKET
#define close_endpoint closesocket
static uint64_t now_ms(void) { return GetTickCount64(); }
static int pending(void) { return WSAGetLastError()==WSAEWOULDBLOCK; }
static int nonblocking(endpoint s)
{
    u_long one=1;
    return ioctlsocket(s,FIONBIO,&one)==0;
}
#elif defined(EV_PHONE_TEST_BRIDGE)
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef int endpoint;
#define BAD_SOCKET (-1)
#define close_endpoint close
static uint64_t now_ms(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return UINT64_MAX;
    return (uint64_t)t.tv_sec*1000u+(uint64_t)t.tv_nsec/1000000u;
}
static int pending(void) { return errno==EINPROGRESS; }
static int nonblocking(endpoint s)
{
    int flags=fcntl(s,F_GETFL);
    return s<FD_SETSIZE && flags>=0 && fcntl(s,F_SETFL,flags|O_NONBLOCK)==0;
}
#else
#error "Outside Windows only the isolated loopback tests are available"
#endif

static ev_result remaining(uint64_t start, unsigned *ms)
{
    uint64_t now=now_ms();
    if (now==UINT64_MAX || now<start) return EV_CLOCK;
    if (now-start>=EV_EXCHANGE_MS) return EV_TIMEOUT;
    *ms=EV_EXCHANGE_MS-(unsigned)(now-start);
    return EV_OK;
}

/* One budget over connect, write and all reads. Check the exception set
 * for a failed WinSock connect and SO_ERROR before issuing the offer. */
static ev_result wait_io(endpoint s, int writing, uint64_t start)
{
    fd_set ready,failed;
    struct timeval tv;
    int n;
    unsigned ms;
    ev_result result=remaining(start,&ms);
    if (result!=EV_OK) return result;
    tv.tv_sec=(long)(ms/1000);
    tv.tv_usec=(long)(ms%1000)*1000;
    FD_ZERO(&ready);
    FD_ZERO(&failed);
    FD_SET(s,&ready);
    FD_SET(s,&failed);
#ifdef _WIN32
    n=0;
#else
    n=s+1;
#endif
    n=select(n,writing?NULL:&ready,writing?&ready:NULL,&failed,&tv);
    if (!n) return EV_TIMEOUT;
    if (n<0 || FD_ISSET(s,&failed) || !FD_ISSET(s,&ready)) return EV_TRANSPORT;
    return remaining(start,&ms);
}

static ev_result exchange(endpoint s, ev_version *out, uint8_t *rx)
{
    struct sockaddr_in target={0};
    uint64_t start=now_ms();
    uint8_t offer[EV_VERSION_REQUEST_SIZE];
    size_t used=0;
    unsigned ms;
    int error=0,n;
    ev_result r;
#ifdef _WIN32
    int length=sizeof error;
#else
    socklen_t length=sizeof error;
#endif
    if (start==UINT64_MAX) return EV_CLOCK;
    if (!nonblocking(s)) return EV_TRANSPORT;
    target.sin_family=AF_INET;
    target.sin_port=htons(5277);
    target.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    if (connect(s,(const struct sockaddr *)&target,sizeof target) && !pending())
        return EV_TRANSPORT;
    r=wait_io(s,1,start);
    if (r!=EV_OK) return r;
    if (getsockopt(s,SOL_SOCKET,SO_ERROR,(char *)&error,&length) || error)
        return EV_TRANSPORT;
    ev_version_request(offer);
#ifdef _WIN32
    n=send(s,(const char *)offer,sizeof offer,0);
#else
    n=(int)send(s,offer,sizeof offer,MSG_NOSIGNAL);
#endif
    if (n!=EV_VERSION_REQUEST_SIZE) return EV_TRANSPORT;
    do {
        r=wait_io(s,0,start);
        if (r!=EV_OK) return r;
        if (used>=EV_MAX_RESPONSE) return EV_FRAMING;
        n=(int)recv(s,(char *)rx+used,(int)(EV_MAX_RESPONSE-used),0);
        if (n<=0) return used ? EV_FRAMING : EV_TRANSPORT;
        used+=(size_t)n;
        r=remaining(start,&ms);
        if (r!=EV_OK) return r;
        r=ev_parse_version(rx,used,out);
    } while (r==EV_MORE);
    if (r!=EV_OK) return r;
    if (out->minor!=6 && out->minor!=7) return EV_UNSUPPORTED;
    return out->extension_size ? EV_VERSION_EXTENSION : EV_OK;
}

ev_result ev_phone_version(ev_version *out)
{
    uint8_t rx[EV_MAX_RESPONSE];
    size_t i;
    endpoint s;
    const ev_version empty={0};
    ev_result r=EV_TRANSPORT;
#ifdef _WIN32
    WSADATA state;
#endif
    if (!out) return EV_INVALID;
    *out=empty;
#ifdef _WIN32
    if (WSAStartup(MAKEWORD(2,2),&state)) return EV_TRANSPORT;
#endif
    s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if (s!=BAD_SOCKET) {
        r=exchange(s,out,rx);
        close_endpoint(s);
    }
#ifdef _WIN32
    WSACleanup();
#endif
    for (i=0;i<sizeof rx;++i) ((volatile uint8_t *)rx)[i]=0;
    return r;
}
