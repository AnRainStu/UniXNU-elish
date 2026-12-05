/* The owner launchd job forwards selected unified logs over the boot probe. */
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include <zlib.h>

extern void nativeOsLogWritePass(const char *directory, unsigned pass);
extern char **environ;

static void send(const char *line)
{
    sysctlbyname("debug.elish_owner_log", NULL, NULL, (void *)line, strlen(line));
}

static void sendLaunchdLog(void)
{
    static off_t previous;
    FILE *log = fopen("/private/var/log/com.apple.xpc.launchd/launchd.log", "r");
    if (!log) return;
    if (fseeko(log, 0, SEEK_END) == 0) {
        off_t end = ftello(log);
        if (end >= 0) {
            off_t start = previous > end ? 0 : previous;
            if (end - start > 32768) start = end - 32768;
            if (fseeko(log, start, SEEK_SET) == 0) {
                char line[740], message[768];
                while (ftello(log) < end && fgets(line, sizeof(line), log)) {
                    if (!strstr(line, "SpringBoard") && !strstr(line, "backboardd") &&
                        !strstr(line, "budd") && !strstr(line, "Setup")) continue;
                    snprintf(message, sizeof(message), "launchd: %s", line);
                    send(message);
                }
                previous = end;
            }
        }
    }
    fclose(log);
}

int main(int argc, char **argv)
{
    (void)argc;
    if (getpid() == 1) {
        static char collector[] = "/private/var/ngpu/bin/adrenoprobed";
        static char launchd[] = "/sbin/launchd";
        char *const childArgv[] = {collector, NULL};
        pid_t child;
        if (posix_spawn(&child, collector, NULL, NULL, childArgv, environ) != 0)
            send("could not start root collector");
        argv[0] = launchd;
        execve(launchd, argv, environ);
        send("could not hand PID 1 to original launchd");
        return 126;
    }
    unsigned long sent = 0;
    if (geteuid() != 0) return 1;
    int lock = open("/private/var/ngpu/elish-oslog.lock", O_CREAT | O_RDWR, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB) != 0) return 1;
    send("root collector started");
    for (unsigned pass = 1;; ++pass) {
        sleep(45);
        nativeOsLogWritePass("/private/var/ngpu", pass);
        gzFile file = gzopen("/private/var/ngpu/oslog.txt.gz", "rb");
        if (!file) {
            send("could not open unified-log snapshot");
            sendLaunchdLog();
            continue;
        }
        /* Match whole process names in the exporter header, never in the message. */
        unsigned long seen = 0;
        char line[768], process[32];
        while (gzgets(file, line, sizeof(line))) {
            if (!strchr(line, '\n')) {
                int ch;
                while ((ch = gzgetc(file)) != -1 && ch != '\n') {}
            }
            if (strncmp(line, "# no ", 5) == 0) {
                sendLaunchdLog();
            } else {
                if (sscanf(line, "%*f %*d %31s", process) != 1 ||
                    (strcmp(process, "SpringBoard") && strcmp(process, "backboardd") &&
                     strcmp(process, "budd") && strcmp(process, "Setup") && strcmp(process, "PreBoard") &&
                     strcmp(process, "com.apple.datamigrator"))) continue;
                if (++seen <= sent) continue;
            }
            line[strcspn(line, "\r\n")] = '\0';
            send(line);
        }
        gzclose(file);
        sent = seen;
    }
}
