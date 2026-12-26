/* A server that wants a login, on this machine, for the tests of the git
 * module and of its screen: it has no repository, only the door of one.
 */

#pragma once

// before the system's headers: Windows has two of the sockets
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "studio/threads.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
typedef SOCKET Socket;
#else
typedef int Socket;
#define closesocket close
#endif

// A private repository's door: whoever comes hears 401, which asks for a
// login. It keeps how many came, and whether one brought a login.
typedef struct
{
    Socket listener;
    struct sockaddr_in address;
    Thread thread;
    s32 came;
    bool login;
} Door;

static Socket newSocket(void)
{
    const Socket made = socket(AF_INET, SOCK_STREAM, 0);
    assert(made != (Socket)-1);
    return made;
}

static THREAD_RESULT keepDoor(void* data)
{
    static const char Answer[] = "HTTP/1.1 401 Unauthorized\r\n"
                                 "WWW-Authenticate: Basic realm=\"door\"\r\n"
                                 "Content-Length: 0\r\n"
                                 "Connection: close\r\n\r\n";

    Door* door = data;

    for(bool open = true; open;)
    {
        const Socket guest = accept(door->listener, NULL, NULL);
        assert(guest != (Socket)-1);

        char text[4096] = "";

        for(size_t size = 0; size < sizeof text - 1 && !strstr(text, "\r\n\r\n");)
        {
            const s32 got = (s32)recv(guest, text + size, (int)(sizeof text - 1 - size), 0);

            if(got <= 0)
                break;

            size += (size_t)got;
            text[size] = '\0';
        }

        // who closes the door comes by it too
        open = strncmp(text, "CLOSE", 5) != 0;

        if(open)
        {
            door->came++;
            door->login = door->login || strstr(text, "uthorization:");
            send(guest, Answer, (int)strlen(Answer), 0);
        }

        closesocket(guest);
    }

    return THREAD_RETURN;
}

static void openDoor(Door* door)
{
#if defined(_WIN32)
    WSADATA data;
    assert(WSAStartup(MAKEWORD(2, 2), &data) == 0);
#endif

    memset(door, 0, sizeof *door);
    door->listener = newSocket();
    door->address.sin_family = AF_INET;
    door->address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    // the port is one the system has free
    socklen_t size = sizeof door->address;
    struct sockaddr* address = (struct sockaddr*)&door->address;
    assert(bind(door->listener, address, size) == 0);
    assert(listen(door->listener, 8) == 0);
    assert(getsockname(door->listener, address, &size) == 0);
    assert(threadStart(&door->thread, keepDoor, door));
}

static void closeDoor(Door* door)
{
    const Socket guest = newSocket();

    assert(connect(guest, (struct sockaddr*)&door->address, sizeof door->address) == 0);
    send(guest, "CLOSE\r\n\r\n", 9, 0);
    threadJoin(door->thread);
    closesocket(guest);
    closesocket(door->listener);

#if defined(_WIN32)
    WSACleanup();
#endif
}
