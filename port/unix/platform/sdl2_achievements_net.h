#ifndef SDL2_ACHIEVEMENTS_NET_H
#define SDL2_ACHIEVEMENTS_NET_H

#include <stdbool.h>
#include <stddef.h>

/* One web request at a time per call, on a thread of its own. */

enum { NET_REPLY_MAX = 8 * 1024 * 1024 };

typedef struct {
    int status;  /* HTTP status, or 0 for no answer */
    char *body;  /* ends in a NUL that `size` leaves out */
    size_t size;
} NetReply;

/* Runs on the main thread, from net_poll */
typedef void (*NetDone)(const NetReply *reply, void *user);

bool net_available(void);
/* `post`: form data to send, or NULL to fetch. False: it never started. */
bool net_request(const char *url, const char *post, const char *user_agent, NetDone done, void *user);
void net_poll(void);
/* Requests without an answer yet */
int net_pending(void);

#endif
