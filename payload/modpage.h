#pragma once
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <unistd.h>
#include "manage/manage.h"

enum { PAGE_HOLD_TRIES = 200, PAGE_HOLD_MS = 50 };

static const char kPageGame[] = "The game is open. Close it to change your mods.";
static const char kPageModels[] = "Models are being prepared. Wait until it finishes.";
static _Atomic(const char*) g_page_busy;
static int g_page_wanted = 1;

static const char* page_busy(void) { return atomic_load(&g_page_busy); }

static void page_knock(int port) {
    struct sockaddr_in a = {0};
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return;
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (struct sockaddr*)&a, sizeof a)) printf("mods: no contesta el cargador que ya estaba\n");
    close(s);
}
static int page_knocked(int door) {
    int times = 0;
    for (int c; (c = accept(door, 0, 0)) >= 0; times++) close(c);
    return times;
}

static void page_start(int door, const struct ManageHooks* hooks) {
    fcntl(door, F_SETFL, fcntl(door, F_GETFL, 0) | O_NONBLOCK);
    if (manage_start(hooks, 0)) printf("mods: la pagina no arranca; lo demas sigue igual\n"), g_page_wanted = 0;
}
static void page_turn(int door, int game_open) {
    const int knocked = page_knocked(door);
    atomic_store(&g_page_busy, game_open ? kPageGame : 0);
    if (game_open) {
        if (knocked) notice("VIModLoader: close the game to change your mods.");
        g_page_wanted = 0;
        return;
    }
    if (!knocked && !g_page_wanted) return;
    g_page_wanted = 0;
    if (manage_show()) notice("VIModLoader: could not open the mods page.");
}
static int page_hold(void) {
    for (int i = 0; i < PAGE_HOLD_TRIES; i++, usleep(PAGE_HOLD_MS * 1000)) if (manage_pause()) return 1;
    printf("mods: la carpeta no se suelta; la leo como este\n");
    return 0;
}
