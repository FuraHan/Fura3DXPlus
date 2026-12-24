/* The console builds load on the game's own thread, so app.c's loader locks have nothing to lock. */
#ifndef PORT_PTHREAD_H
#define PORT_PTHREAD_H
typedef int port_lock;
#define pthread_mutex_t port_lock
#define pthread_cond_t port_lock
#define pthread_mutex_init(m, a) ((void)(m))
#define pthread_mutex_lock(m) ((void)(m))
#define pthread_mutex_unlock(m) ((void)(m))
#define pthread_cond_init(c, a) ((void)(c))
#define pthread_cond_wait(c, m) ((void)(c))
#define pthread_cond_broadcast(c) ((void)(c))
#endif
