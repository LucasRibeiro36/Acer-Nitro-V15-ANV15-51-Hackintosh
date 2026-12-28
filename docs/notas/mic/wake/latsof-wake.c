/*
 * latsof-wake: religa o microfone LatSOFAudio depois do wake.
 *
 * Escuta as notificações de energia do sistema (IORegisterForSystemPower, API pública do IOKit).
 * A cada wake (kIOMessageSystemHasPoweredOn):
 *   espera 10 s -> kern.latsof_lab="auto=0" -> espera 5 s -> kern.latsof_lab="auto=1"
 *   e, 10 s depois, registra o "Status" do LatSOFAudioDevice.
 * Se o Mac voltar a dormir no meio da sequência, ela é cancelada; o próximo wake roda tudo de novo.
 * Não mexe em mais nada. Tudo é gravado em /var/log/latsof-wake.log.
 *
 * Uso: latsof-wake            (como root, pelo LaunchDaemon)
 *      latsof-wake --dry-run  (teste sem root: loga na tela e não chama o sysctl)
 *
 * Compilar: clang -Wall -Wextra -O2 -o latsof-wake latsof-wake.c -framework IOKit -framework CoreFoundation
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOMessage.h>
#include <IOKit/pwr_mgt/IOPMLib.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

#define LOG_PATH       "/var/log/latsof-wake.log"
#define SYSCTL_NAME    "kern.latsof_lab"
#define DELAY_FIRST_S  10
#define DELAY_SECOND_S 5
#define DELAY_CHECK_S  10

static io_connect_t g_root_port = MACH_PORT_NULL;
static uint64_t g_generation = 0;   /* só é tocado na fila principal */
static int g_dry_run = 0;

static void logmsg(const char *fmt, ...)
{
    FILE *f = g_dry_run ? stdout : fopen(LOG_PATH, "a");
    if (!f)
        return;
    char ts[32];
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tm);
    fprintf(f, "%s latsof-wake[%d] ", ts, getpid());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    if (g_dry_run)
        fflush(f);
    else
        fclose(f);
}

/* Mesmo formato do `sysctl -w kern.latsof_lab="..."`: string sem o NUL final. */
static const char *set_lab(const char *value)
{
    if (g_dry_run)
        return "dry-run (não executado)";
    if (sysctlbyname(SYSCTL_NAME, NULL, NULL, (void *)value, strlen(value)) == 0)
        return "ok";
    return strerror(errno);
}

static void copy_string_property(const char *service_class, CFStringRef key, char *out, size_t len)
{
    snprintf(out, len, "?");
    io_service_t s = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching(service_class));
    if (!s) {
        snprintf(out, len, "(%s não encontrado)", service_class);
        return;
    }
    CFTypeRef p = IORegistryEntryCreateCFProperty(s, key, kCFAllocatorDefault, 0);
    if (p && CFGetTypeID(p) == CFStringGetTypeID())
        CFStringGetCString((CFStringRef)p, out, (CFIndex)len, kCFStringEncodingUTF8);
    if (p)
        CFRelease(p);
    IOObjectRelease(s);
}

static void log_mic_status(const char *when)
{
    char status[256];
    copy_string_property("LatSOFAudioDevice", CFSTR("Status"), status, sizeof(status));
    logmsg("%s: Status=%s", when, status);
}

static dispatch_time_t in_seconds(int64_t s)
{
    return dispatch_time(DISPATCH_TIME_NOW, s * (int64_t)NSEC_PER_SEC);
}

static void run_sequence(uint64_t gen)
{
    if (gen != g_generation) {
        logmsg("sequência cancelada antes do auto=0 (novo sleep)");
        return;
    }
    log_mic_status("antes do auto=0");
    logmsg("auto=0 -> %s", set_lab("auto=0"));
    dispatch_after(in_seconds(DELAY_SECOND_S), dispatch_get_main_queue(), ^{
        if (gen != g_generation) {
            logmsg("sequência cancelada entre auto=0 e auto=1 (novo sleep); o próximo wake repete");
            return;
        }
        logmsg("auto=1 -> %s", set_lab("auto=1"));
        dispatch_after(in_seconds(DELAY_CHECK_S), dispatch_get_main_queue(), ^{
            if (gen == g_generation)
                log_mic_status("10 s depois do auto=1");
        });
    });
}

static void power_callback(void *refcon, io_service_t service, natural_t type, void *arg)
{
    (void)refcon;
    (void)service;
    switch (type) {
    case kIOMessageCanSystemSleep:
        IOAllowPowerChange(g_root_port, (long)arg);
        break;
    case kIOMessageSystemWillSleep:
        g_generation++;
        logmsg("sleep");
        IOAllowPowerChange(g_root_port, (long)arg);
        break;
    case kIOMessageSystemHasPoweredOn: {
        g_generation++;
        uint64_t gen = g_generation;
        char reason[256];
        copy_string_property("IOPMrootDomain", CFSTR("Wake Reason"), reason, sizeof(reason));
        logmsg("wake (motivo: %s); auto=0 em %d s", reason, DELAY_FIRST_S);
        dispatch_after(in_seconds(DELAY_FIRST_S), dispatch_get_main_queue(), ^{
            run_sequence(gen);
        });
        break;
    }
    default:
        break;
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--dry-run") == 0)
        g_dry_run = 1;

    IONotificationPortRef notify_port = NULL;
    io_object_t notifier = IO_OBJECT_NULL;
    g_root_port = IORegisterForSystemPower(NULL, &notify_port, power_callback, &notifier);
    if (g_root_port == MACH_PORT_NULL) {
        logmsg("ERRO: IORegisterForSystemPower falhou");
        return 1;
    }
    IONotificationPortSetDispatchQueue(notify_port, dispatch_get_main_queue());
    logmsg("iniciado%s (uid %d); aguardando wake", g_dry_run ? " em dry-run" : "", getuid());
    dispatch_main();
}
