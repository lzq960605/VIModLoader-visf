#pragma once
#ifdef __cplusplus
extern "C" {
#endif

enum ScreenPhase { SCREEN_READING, SCREEN_CONVERTING, SCREEN_DONE, SCREEN_FAILED };

struct ScreenState {
    int phase;
    unsigned done, total, failed;
    unsigned long long bytes_done;
    double seconds, seconds_left;
    char mod[96];
    char item[96];
    char message[256];
};

int screen_open(void);
void screen_set(const struct ScreenState*);
void screen_close(void);

#ifdef __cplusplus
}
#endif
