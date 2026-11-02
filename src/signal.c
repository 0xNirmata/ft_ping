#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/time.h>

#include "ft_ping.h"

volatile sig_atomic_t g_stop = 0;
volatile sig_atomic_t g_tick = 0;

static void handler(int sig) {
	if (sig == SIGINT)
		g_stop = 1;
	else if (sig == SIGALRM)
		g_tick = 1;
}

static int install_handlers(const sigset_t *both) {
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler;
	sa.sa_mask = *both;
	sa.sa_flags = 0;
	if (sigaction(SIGINT, &sa, NULL) < 0 || sigaction(SIGALRM, &sa, NULL) < 0) {
		print_error("sigaction: %s", strerror(errno));
		return -1;
	}
	return 0;
}

int setup_signals(ping_t *ping) {
	sigset_t both;

	sigemptyset(&both);
	sigaddset(&both, SIGINT);
	sigaddset(&both, SIGALRM);
	if (install_handlers(&both) < 0)
		return -1;
	if (sigprocmask(SIG_BLOCK, &both, &ping->wait_mask) < 0) {
		print_error("sigprocmask: %s", strerror(errno));
		return -1;
	}
	sigdelset(&ping->wait_mask, SIGINT);
	sigdelset(&ping->wait_mask, SIGALRM);
	return 0;
}

/* pselect does not deliver pending signals when the socket is already
 * readable, so briefly unblock them here */
void deliver_pending_signals(const ping_t *ping) {
	sigset_t old;

	if (sigprocmask(SIG_SETMASK, &ping->wait_mask, &old) < 0)
		return;
	sigprocmask(SIG_SETMASK, &old, NULL);
}

int start_timer(void) {
	struct itimerval timer;

	timer.it_value.tv_sec = 1;
	timer.it_value.tv_usec = 0;
	timer.it_interval = timer.it_value;
	return setitimer(ITIMER_REAL, &timer, NULL);
}
