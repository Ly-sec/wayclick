#include "daemon.h"

#include "clicker.h"
#include "log.h"

#include <errno.h>
#include <fcntl.h>
#include <gio/gio.h>
#include <glib.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int read_pid_file(pid_t *out) {
    g_autofree char *path = wc_pid_path();
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    long pid = 0;
    if (fscanf(f, "%ld", &pid) != 1) {
        fclose(f);
        return -1;
    }
    fclose(f);
    *out = (pid_t)pid;
    return 0;
}

static int write_pid_file(pid_t pid) {
    g_autofree char *path = wc_pid_path();
    FILE *f = fopen(path, "w");
    if (!f)
        return -1;
    fprintf(f, "%d\n", (int)pid);
    fclose(f);
    return 0;
}

static void remove_pid_file(void) {
    g_autofree char *path = wc_pid_path();
    unlink(path);
}

bool wc_daemon_is_running(void) {
    pid_t pid = 0;
    if (read_pid_file(&pid) != 0)
        return false;
    return kill(pid, 0) == 0;
}

pid_t wc_daemon_pid(void) {
    pid_t pid = 0;
    if (read_pid_file(&pid) != 0)
        return 0;
    if (kill(pid, 0) != 0)
        return 0;
    return pid;
}

void wc_daemon_request_stop(void) {
    pid_t pid = wc_daemon_pid();
    if (pid > 0)
        kill(pid, SIGTERM);
}

int wc_daemon_stop(void) {
    pid_t pid = wc_daemon_pid();
    if (pid == 0) {
        fprintf(stderr, "wayclick: not running\n");
        return 1;
    }
    wc_daemon_request_stop();
    for (int i = 0; i < 100; i++) {
        if (!wc_daemon_is_running()) {
            remove_pid_file();
            return 0;
        }
        g_usleep(50000);
    }
    kill(pid, SIGKILL);
    g_usleep(100000);
    remove_pid_file();
    fprintf(stderr, "wayclick: force-stopped daemon\n");
    return 0;
}

static int daemon_fork(const WcConfig *cfg) {
    wc_config_save(cfg);
    pid_t child = fork();
    if (child < 0) {
        perror("fork");
        return 1;
    }
    if (child > 0)
        return 0;

    setsid();
    if (fork() > 0)
        _exit(0);

    write_pid_file(getpid());
    wc_log_init_daemon();

    WcConfig local = *cfg;
    int rc = wc_clicker_run(&local);
    remove_pid_file();
    _exit(rc);
}

int wc_daemon_start_async(const WcConfig *cfg) {
    if (wc_daemon_is_running()) {
        pid_t pid = wc_daemon_pid();
        kill(pid, SIGHUP);
        wc_config_save(cfg);
        return 0;
    }
    return daemon_fork(cfg);
}

int wc_daemon_start(const WcConfig *cfg) {
    if (wc_daemon_is_running()) {
        pid_t pid = wc_daemon_pid();
        kill(pid, SIGHUP);
        wc_config_save(cfg);
        printf("wayclick: reloaded running daemon (pid %d)\n", (int)pid);
        return 0;
    }

    if (daemon_fork(cfg) != 0)
        return 1;

    for (int i = 0; i < 100; i++) {
        pid_t pid = wc_daemon_pid();
        if (pid > 0) {
            printf("wayclick: started (pid %d)\n", (int)pid);
            return 0;
        }
        g_usleep(20000);
    }
    fprintf(stderr, "wayclick: daemon failed to start\n");
    return 1;
}

int wc_daemon_toggle(const WcConfig *cfg) {
    if (wc_daemon_is_running())
        return wc_daemon_stop();
    return wc_daemon_start(cfg);
}

int wc_daemon_status(void) {
    pid_t pid = wc_daemon_pid();
    if (pid == 0) {
        printf("stopped\n");
        return 1;
    }
    printf("running (pid %d)\n", (int)pid);
    return 0;
}
