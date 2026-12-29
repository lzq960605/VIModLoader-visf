#pragma once
#include "screen_ask.h"
#include "screen_serve.h"
#include "screen_state.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

enum {
    CONNS = 8,
    REQUEST_MAX = 8192,
    HEAD_MAX = 1024,
    TICK_MS = 100,
    READ_MS = 3000,
    WRITE_MS = 10000,
    DRAIN_MS = 1000,
    NONCE_SIZE = 32,
    ORDER_MAX = 64,
};
#define NONCE_BLANK "00000000000000000000000000000000"
#define KEY_BLANK "ffffffffffffffffffffffffffffffff"

enum Stage { STAGE_FREE, STAGE_READ, STAGE_WRITE, STAGE_DRAIN };
struct Conn {
    int fd;
    enum Stage stage;
    int64_t since, until;
    size_t got, sent, answer_size, body_size;
    const char* body;
    char* owned;
    uint64_t version;
    char request[REQUEST_MAX], answer[HEAD_MAX + STATE_JSON_MAX];
};
struct Server {
    int fd;
    unsigned port;
    atomic_int stopping;
    pthread_t thread;
    char nonce[NONCE_SIZE + 1], key[NONCE_SIZE + 1], host[32], origin[40];
    const struct ScreenApp* app;
    char* page;
    const char* font;
    size_t page_size, font_size;
    struct Conn conns[CONNS];
};

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static int socket_ready(int fd) {
    const int on = 1, flags = fcntl(fd, F_GETFL, 0);
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
    return flags >= 0 && !fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}
static int would_wait(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

static void conn_stage(struct Conn* c, enum Stage stage, int ms) { c->stage = stage; c->until = now_ms() + ms; }
static void conn_close(struct Conn* c) { close(c->fd); free(c->owned); c->owned = 0; c->stage = STAGE_FREE; }

static void answer_head(const struct Server* s, struct Conn* c, const char* status, const char* type, size_t size) {
    c->answer_size = (size_t)snprintf(c->answer, HEAD_MAX,
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\nAllow: %s\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: same-origin\r\n"
        "Content-Security-Policy: default-src 'none'; script-src 'nonce-%s'; style-src 'nonce-%s'; connect-src 'self'; "
        "font-src 'self'; "
        "img-src data:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n\r\n",
        status, type, size, s->app ? "GET, POST" : "GET", s->nonce, s->nonce);
}
static void answer_error(const struct Server* s, struct Conn* c, const char* status) { answer_head(s, c, status, "text/plain; charset=utf-8", 0); }
static void answer_state(const struct Server* s, struct Conn* c) {
    char json[STATE_JSON_MAX];
    struct Text t = { json, 0, sizeof json };
    c->version = state_write(&t, s->app != 0, s->app ? s->app->changes(s->app->who) : 0, now_ms());
    answer_head(s, c, "200 OK", "application/json; charset=utf-8", t.used);
    memcpy(c->answer + c->answer_size, json, t.used);
    c->answer_size += t.used;
}
static void answer_file(const struct Server* s, struct Conn* c, const char* type, const char* data, size_t size) {
    answer_head(s, c, "200 OK", type, size);
    c->body = data;
    c->body_size = size;
}

static void answer_app(const struct Server* s, struct Conn* c, const char* order, size_t size) {
    struct ScreenReply r = { 200, 0, 0 };
    s->app->answer(s->app->who, order, size, &r);
    if (!r.json) { answer_error(s, c, "500 Internal Server Error"); return; }
    answer_file(s, c, "application/json; charset=utf-8", r.json, r.size);
    if (r.status != 200) answer_head(s, c, "409 Conflict", "application/json; charset=utf-8", r.size);
    c->owned = r.json;
}
static void answer_order(const struct Server* s, struct Conn* c, size_t head) {
    const char* const origin = header_wrong(c->request, head, "Origin", s->origin) ? "Origin" : 0;
    const char* const key = header_wrong(c->request, head, "X-VIMod-Key", s->key) ? "clave" : 0;
    if (origin || key) {
        char text[80];
        snprintf(text, sizeof text, "pagina: orden rechazada por %s", origin ? origin : key);
        s->app->say(text);
        answer_error(s, c, "403 Forbidden");
    } else answer_app(s, c, c->request + head, c->got - head);
}
static const char* font_type(const struct Server* s) { return starts(s->font, s->font_size, "OTTO") ? "font/otf" : "font/ttf"; }
static void answer(const struct Server* s, struct Conn* c, size_t head) {
    const char* const end = memchr(c->request, '\r', c->got);
    const char* const gap = end ? memchr(c->request, ' ', (size_t)(end - c->request)) : 0;
    const char* const path = gap ? gap + 1 : 0;
    const char* const stop = path ? memchr(path, ' ', (size_t)(end - path)) : 0;
    const size_t size = stop ? (size_t)(stop - path) : 0;
    if (!size || *path != '/' || end - stop != 9 || !starts(stop, 9, " HTTP/1.")) answer_error(s, c, "400 Bad Request");
    else if (header_wrong(c->request, head, "Host", s->host)) answer_error(s, c, "403 Forbidden");
    else if (s->app && size == 3 && !memcmp(path, "/do", 3) && starts(c->request, (size_t)(path - c->request), "POST ")) answer_order(s, c, head);
    else if (!starts(c->request, (size_t)(path - c->request), "GET ")) answer_error(s, c, "405 Method Not Allowed");
    else if (size == 1) answer_file(s, c, "text/html; charset=utf-8", s->page, s->page_size);
    else if (size == 5 && !memcmp(path, "/font", 5) && s->font_size) answer_file(s, c, font_type(s), s->font, s->font_size);
    else if (size == 6 && !memcmp(path, "/state", 6)) answer_state(s, c);
    else if (s->app && size == 5 && !memcmp(path, "/mods", 5)) answer_app(s, c, 0, 0);
    else answer_error(s, c, "404 Not Found");
}

static void conn_read(const struct Server* s, struct Conn* c) {
    const ssize_t n = recv(c->fd, c->request + c->got, sizeof c->request - c->got, 0);
    if (n < 0 && would_wait()) return;
    if (n <= 0) { conn_close(c); return; }
    c->got += (size_t)n;
    const size_t head = request_end(c->request, c->got);
    const long body = head ? request_body(c->request, head) : 0;
    if (body < 0 || body > ORDER_MAX) answer_error(s, c, body < 0 ? "400 Bad Request" : "413 Payload Too Large");
    else if (head && c->got < head + (size_t)body) return;
    else if (head) c->got = head + (size_t)body, answer(s, c, head);
    else if (c->got == sizeof c->request) answer_error(s, c, "431 Request Header Fields Too Large");
    else return;
    conn_stage(c, STAGE_WRITE, WRITE_MS);
}
static void conn_write(struct Conn* c) {
    const int head = c->sent < c->answer_size;
    const char* const from = head ? c->answer + c->sent : c->body + (c->sent - c->answer_size);
    const size_t left = head ? c->answer_size - c->sent : c->answer_size + c->body_size - c->sent;
    const ssize_t n = send(c->fd, from, left, MSG_NOSIGNAL);
    if (n < 0 && would_wait()) return;
    if (n <= 0) { conn_close(c); return; }
    c->sent += (size_t)n;
    if (c->sent < c->answer_size + c->body_size) return;
    shutdown(c->fd, SHUT_WR);
    conn_stage(c, STAGE_DRAIN, DRAIN_MS);
}
static void conn_drain(struct Conn* c) {
    char waste[1024];
    const ssize_t n = recv(c->fd, waste, sizeof waste, 0);
    if (n > 0 || (n < 0 && would_wait())) return;
    if (!n && c->version) state_seen(c->version);
    conn_close(c);
}
static void conn_step(const struct Server* s, struct Conn* c) {
    if (c->stage == STAGE_READ) conn_read(s, c);
    else if (c->stage == STAGE_WRITE) conn_write(c);
    else if (c->stage == STAGE_DRAIN) conn_drain(c);
}

static struct Conn* conn_place(struct Server* s) {
    struct Conn* oldest = s->conns;
    for (struct Conn* c = s->conns; c < s->conns + CONNS; c++) {
        if (c->stage == STAGE_FREE) return c;
        if (c->since < oldest->since) oldest = c;
    }
    conn_close(oldest);
    return oldest;
}
static void server_accept(struct Server* s) {
    const int fd = accept(s->fd, 0, 0);
    if (fd < 0) {
        if (!would_wait()) usleep(TICK_MS * 1000);
        return;
    }
    if (!socket_ready(fd)) { close(fd); return; }
    struct Conn* const c = conn_place(s);
    c->fd = fd;
    c->got = c->sent = c->answer_size = c->body_size = 0;
    c->body = c->owned = 0;
    c->version = 0;
    c->since = now_ms();
    conn_stage(c, STAGE_READ, READ_MS);
}

static void* server_run(void* arg) {
    struct Server* const s = arg;
    while (!atomic_load(&s->stopping)) {
        struct pollfd fds[CONNS + 1];
        struct Conn* who[CONNS];
        nfds_t n = 0;
        for (struct Conn* c = s->conns; c < s->conns + CONNS; c++) {
            if (c->stage != STAGE_FREE && now_ms() >= c->until) conn_close(c);
            if (c->stage == STAGE_FREE) continue;
            who[n] = c;
            fds[n++] = (struct pollfd){ .fd = c->fd, .events = c->stage == STAGE_WRITE ? POLLOUT : POLLIN };
        }
        fds[n] = (struct pollfd){ .fd = s->fd, .events = POLLIN };
        if (poll(fds, n + 1, TICK_MS) < 0) { usleep(TICK_MS * 1000); continue; }
        for (nfds_t i = 0; i < n; i++) if (fds[i].revents) conn_step(s, who[i]);
        if (fds[n].revents) server_accept(s);
    }
    for (struct Conn* c = s->conns; c < s->conns + CONNS; c++) if (c->stage != STAGE_FREE) conn_close(c);
    return 0;
}

static int server_listen_on(struct Server* s, unsigned port) {
    struct sockaddr_in at = { .sin_len = sizeof at, .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    socklen_t size = sizeof at;
    const int again = 1;
    s->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (s->fd < 0) return 0;
    if (port) setsockopt(s->fd, SOL_SOCKET, SO_REUSEADDR, &again, sizeof again);
    if (bind(s->fd, (struct sockaddr*)&at, sizeof at) || listen(s->fd, CONNS) || !socket_ready(s->fd)
        || getsockname(s->fd, (struct sockaddr*)&at, &size)) { close(s->fd); return 0; }
    s->port = ntohs(at.sin_port);
    snprintf(s->host, sizeof s->host, "127.0.0.1:%u", s->port);
    snprintf(s->origin, sizeof s->origin, "http://%s", s->host);
    return 1;
}
static int server_listen(struct Server* s) { return (s->app && server_listen_on(s, SCREEN_PORT)) || server_listen_on(s, 0); }
static void random_word(char word[NONCE_SIZE + 1]) {
    unsigned char noise[NONCE_SIZE / 2];
    arc4random_buf(noise, sizeof noise);
    for (size_t i = 0; i < sizeof noise; i++) snprintf(word + 2 * i, 3, "%02x", noise[i]);
}
static void page_hide(char* page, size_t size, const char* from, const char* to) {
    int inside = 0;
    for (size_t i = 0; i < size; i++) {
        if (!inside) inside = starts(page + i, size - i, from);
        else if (starts(page + i, size - i, to)) return;
        if (inside) page[i] = ' ';
    }
}
static int server_page(struct Server* s, const char* page, size_t size) {
    s->page = malloc(size);
    if (!s->page) return 0;
    random_word(s->nonce);
    random_word(s->key);
    memcpy(s->page, page, size);
    s->page_size = size;
    if (!s->font_size) page_hide(s->page, size, "/*letra*/", "/*fin*/");
    for (size_t i = 0; i + NONCE_SIZE <= size; i++)
        if (!memcmp(s->page + i, NONCE_BLANK, NONCE_SIZE)) memcpy(s->page + i, s->nonce, NONCE_SIZE);
        else if (!memcmp(s->page + i, KEY_BLANK, NONCE_SIZE)) memcpy(s->page + i, s->key, NONCE_SIZE);
    return 1;
}
static void server_free(struct Server* s) { free(s->page); free(s); }

static struct Server* server_start(const char* page, size_t size, const char* font, size_t font_size, const struct ScreenApp* app) {
    struct Server* const s = calloc(1, sizeof *s);
    if (!s) return 0;
    s->font = font;
    s->font_size = font_size;
    s->app = app;
    if (!server_page(s, page, size) || !server_listen(s)) { server_free(s); return 0; }
    if (pthread_create(&s->thread, 0, server_run, s)) { close(s->fd); server_free(s); return 0; }
    return s;
}
static void server_stop(struct Server* s) {
    atomic_store(&s->stopping, 1);
    pthread_join(s->thread, 0);
    close(s->fd);
    server_free(s);
}
