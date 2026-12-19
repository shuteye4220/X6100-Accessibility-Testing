/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - tests for the tap between the Winlink modem
 *  and its client (src/winlink_tap.c), with a pretend modem and client on
 *  this computer's loopback.
 */

#include <catch2/catch_test_macros.hpp>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <string>

#include "winlink_tap.h"

namespace {

constexpr int TAP_PORT   = 18300; // the client's, as 8300 on the radio
constexpr int MODEM_PORT = 18310; // the modem's own

int listen_local(int port) {
    int fd  = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in a{};
    a.sin_family      = AF_INET;
    a.sin_port        = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(bind(fd, (sockaddr *)&a, sizeof(a)) == 0);
    REQUIRE(listen(fd, 2) == 0);
    return fd;
}

int connect_local(int port) {
    int         fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family      = AF_INET;
    a.sin_port        = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    REQUIRE(connect(fd, (sockaddr *)&a, sizeof(a)) == 0);
    return fd;
}

// Accepts within a second, -1 if nothing came.
int accept_within(int lfd) {
    pollfd p{lfd, POLLIN, 0};
    if (poll(&p, 1, 1000) != 1) {
        return -1;
    }
    return accept(lfd, nullptr, nullptr);
}

// Reads exactly n bytes, or what came within a second.
std::string read_n(int fd, size_t n) {
    std::string out;
    char        buf[4096];
    while (out.size() < n) {
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 1000) != 1) {
            break;
        }
        ssize_t r = recv(fd, buf, std::min(sizeof(buf), n - out.size()), 0);
        if (r <= 0) {
            break;
        }
        out.append(buf, (size_t)r);
    }
    return out;
}

// True if the other end hangs up within a second.
bool hung_up(int fd) {
    pollfd p{fd, POLLIN, 0};
    if (poll(&p, 1, 1000) != 1) {
        return false;
    }
    char c;
    return recv(fd, &c, 1, 0) == 0;
}

struct Line {
    std::string text;
    bool        from_modem = false;
};

// The next line the tap saw, waiting up to a second for it.
bool next_line(Line &l) {
    char buf[160];
    bool from;
    for (int i = 0; i < 100; i++) {
        if (winlink_tap_line(buf, sizeof(buf), &from)) {
            l.text       = buf;
            l.from_modem = from;
            return true;
        }
        usleep(10000);
    }
    return false;
}

} // namespace

TEST_CASE("The tap passes commands and data on, and copies the command lines", "[winlink_tap]") {
    int modem_cmd  = listen_local(MODEM_PORT);
    int modem_data = listen_local(MODEM_PORT + 1);

    REQUIRE(winlink_tap_start("127.0.0.1", TAP_PORT, MODEM_PORT));

    int client_cmd = connect_local(TAP_PORT);
    int m_cmd      = accept_within(modem_cmd);
    REQUIRE(m_cmd >= 0);
    int client_data = connect_local(TAP_PORT + 1);
    int m_data      = accept_within(modem_data);
    REQUIRE(m_data >= 0);

    // Pat calls: the modem gets it as sent, and the window sees it
    const char call[] = "MYCALL VE3XYZ\rCONNECT VE3XYZ VA3ABC\r";
    REQUIRE(send(client_cmd, call, strlen(call), 0) == (ssize_t)strlen(call));
    REQUIRE(read_n(m_cmd, strlen(call)) == call);

    Line l;
    REQUIRE(next_line(l));
    CHECK(l.text == "MYCALL VE3XYZ");
    CHECK_FALSE(l.from_modem);
    REQUIRE(next_line(l));
    CHECK(l.text == "CONNECT VE3XYZ VA3ABC");

    // The modem answers, a line in two pieces
    const char a1[] = "CONNECTED VE3XYZ VA3AB", a2[] = "C 2300\rBUSY ON\r";
    send(m_cmd, a1, strlen(a1), 0);
    usleep(50000);
    send(m_cmd, a2, strlen(a2), 0);
    REQUIRE(read_n(client_cmd, strlen(a1) + strlen(a2)) == std::string(a1) + a2);
    REQUIRE(next_line(l));
    CHECK(l.text == "CONNECTED VE3XYZ VA3ABC 2300");
    CHECK(l.from_modem);
    REQUIRE(next_line(l));
    CHECK(l.text == "BUSY ON");

    // Data, both ways, untouched and not copied
    std::string up(20000, '\0');
    for (size_t i = 0; i < up.size(); i++) {
        up[i] = (char)(i * 7);
    }
    REQUIRE(send(client_data, up.data(), up.size(), 0) == (ssize_t)up.size());
    CHECK(read_n(m_data, up.size()) == up);
    REQUIRE(send(m_data, "\r\rFC EM\r", 8, 0) == 8);
    CHECK(read_n(client_data, 8) == "\r\rFC EM\r");
    char none[8];
    bool from;
    CHECK_FALSE(winlink_tap_line(none, sizeof(none), &from));

    // A second client is turned away: the modem takes one
    int other = connect_local(TAP_PORT);
    CHECK(hung_up(other));
    close(other);

    // The modem hangs up its command port: the client loses both
    close(m_cmd);
    CHECK(hung_up(client_cmd));
    CHECK(hung_up(client_data));
    close(client_cmd);
    close(client_data);
    close(m_data);

    // And a new client is let in again
    client_cmd = connect_local(TAP_PORT);
    m_cmd      = accept_within(modem_cmd);
    CHECK(m_cmd >= 0);

    winlink_tap_stop();
    CHECK(hung_up(client_cmd));
    close(client_cmd);
    close(m_cmd);
    close(modem_cmd);
    close(modem_data);
}

TEST_CASE("No modem listening: the client is hung up on", "[winlink_tap]") {
    REQUIRE(winlink_tap_start("127.0.0.1", TAP_PORT, MODEM_PORT));
    int c = connect_local(TAP_PORT);
    CHECK(hung_up(c));
    close(c);
    winlink_tap_stop();
}

TEST_CASE("Ports in use: start says so", "[winlink_tap]") {
    int busy = listen_local(TAP_PORT + 1);
    CHECK_FALSE(winlink_tap_start("127.0.0.1", TAP_PORT, MODEM_PORT));
    close(busy);
    REQUIRE(winlink_tap_start("127.0.0.1", TAP_PORT, MODEM_PORT));
    winlink_tap_stop();
}

TEST_CASE("Data without a command connection is turned away", "[winlink_tap]") {
    int modem_cmd  = listen_local(MODEM_PORT);
    int modem_data = listen_local(MODEM_PORT + 1);
    REQUIRE(winlink_tap_start("127.0.0.1", TAP_PORT, MODEM_PORT));

    int data_first = connect_local(TAP_PORT + 1);
    CHECK(hung_up(data_first));
    CHECK(accept_within(modem_data) < 0);
    close(data_first);

    winlink_tap_stop();
    close(modem_cmd);
    close(modem_data);
}
