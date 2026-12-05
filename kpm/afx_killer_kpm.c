#include <compiler.h>
#include <common.h>
#include <kallsyms.h>
#include <kpmodule.h>
#include <ktypes.h>
#include <linux/printk.h>
#include <linux/string.h>
#include <linux/pid.h>
#include <asm/current.h>

struct mm_struct;

#define AFX_QUEUE_DEPTH 128

struct afx_kill_request {
    int pid;
    int signal;
    char mode[16];
};

typedef int (*kill_pid_fn)(struct pid *, int, int);
typedef struct pid *(*find_get_pid_fn)(int);
typedef struct task_struct *(*pid_task_fn)(struct pid *, int);
typedef void (*put_pid_fn)(struct pid *);
typedef int (*task_pid_nr_ns_fn)(struct task_struct *, int, struct pid_namespace *);
typedef struct mm_struct *(*get_task_mm_fn)(struct task_struct *);
typedef void (*mmput_fn)(struct mm_struct *);
typedef void *(*kthread_create_fn)(int (*)(void *), void *, int, const char *, ...);
typedef int (*wake_up_process_fn)(void *);
typedef int (*kthread_stop_fn)(void *);
typedef int (*kthread_should_stop_fn)(void);
typedef void (*msleep_fn)(unsigned int);
typedef void (*raw_spin_lock_fn)(void *);
typedef void (*raw_spin_unlock_fn)(void *);
typedef unsigned long (*raw_spin_lock_irqsave_fn)(void *);
typedef void (*raw_spin_unlock_irqrestore_fn)(void *, unsigned long);
typedef void (*rcu_lock_fn)(void);
typedef void (*rcu_unlock_fn)(void);

static kill_pid_fn afx_kill_pid;
static find_get_pid_fn afx_find_get_pid;
static pid_task_fn afx_pid_task;
static put_pid_fn afx_put_pid;
static task_pid_nr_ns_fn afx_task_pid_nr_ns;
static get_task_mm_fn afx_get_task_mm;
static mmput_fn afx_mmput;
static struct pid_namespace *afx_init_pid_ns;
static kthread_create_fn afx_kthread_create;
static wake_up_process_fn afx_wake_up_process;
static kthread_stop_fn afx_kthread_stop;
static kthread_should_stop_fn afx_kthread_should_stop;
static msleep_fn afx_msleep;
static raw_spin_lock_fn afx_raw_spin_lock;
static raw_spin_unlock_fn afx_raw_spin_unlock;
static raw_spin_lock_irqsave_fn afx_raw_spin_lock_irqsave;
static raw_spin_unlock_irqrestore_fn afx_raw_spin_unlock_irqrestore;
static rcu_lock_fn afx_rcu_lock;
static rcu_unlock_fn afx_rcu_unlock;
static int *afx_system_state;
static int afx_system_running = 2;

static atomic_t afx_lock = ATOMIC_INIT(0);
static struct afx_kill_request afx_queue[AFX_QUEUE_DEPTH];
static int afx_queue_head;
static int afx_queue_tail;
static void *afx_thread;
static int afx_daemon_tgid;
static bool afx_authenticated;

static void afx_plain_lock(void)
{
    afx_raw_spin_lock(&afx_lock);
}

static void afx_plain_unlock(void)
{
    afx_raw_spin_unlock(&afx_lock);
}

static unsigned long afx_irq_lock(void)
{
    return afx_raw_spin_lock_irqsave(&afx_lock);
}

static void afx_irq_unlock(unsigned long flags)
{
    afx_raw_spin_unlock_irqrestore(&afx_lock, flags);
}

static void afx_rcu_enter(void)
{
    if (afx_rcu_lock) {
        afx_rcu_lock();
    }
}

static void afx_rcu_leave(void)
{
    if (afx_rcu_unlock) {
        afx_rcu_unlock();
    }
}

static char *afx_next_token(char **cursor)
{
    char *position = *cursor;
    char *start;
    while (*position == ' ' || *position == '\t' || *position == '\r' || *position == '\n') {
        ++position;
    }
    if (!*position) {
        *cursor = position;
        return NULL;
    }
    start = position;
    while (*position && *position != ' ' && *position != '\t' &&
           *position != '\r' && *position != '\n') {
        ++position;
    }
    if (*position) {
        *position = '\0';
        ++position;
    }
    *cursor = position;
    return start;
}

static int afx_parse_int(const char *text, int *value)
{
    int sign = 1;
    int result = 0;
    const char *p = text;
    if (!p || !*p) {
        return -1;
    }
    if (*p == '-') {
        sign = -1;
        ++p;
    }
    if (!*p) {
        return -1;
    }
    while (*p >= '0' && *p <= '9') {
        result = result * 10 + (*p - '0');
        ++p;
    }
    if (*p) {
        return -1;
    }
    *value = result * sign;
    return 0;
}

static int afx_enqueue(const struct afx_kill_request *request)
{
    int next;
    unsigned long flags = afx_irq_lock();
    next = (afx_queue_head + 1) % AFX_QUEUE_DEPTH;
    if (next == afx_queue_tail) {
        afx_irq_unlock(flags);
        return -1;
    }
    afx_queue[afx_queue_head] = *request;
    afx_queue_head = next;
    afx_irq_unlock(flags);
    return 0;
}

static void afx_process_request(const struct afx_kill_request *request)
{
    struct pid *pid_ref;
    struct task_struct *task;
    struct mm_struct *mm = NULL;
    int tgid = -1;
    bool denied = false;
    bool daemon_target = false;
    int result;

    pid_ref = afx_find_get_pid(request->pid);
    if (!pid_ref) {
        pr_info("afx_killer: mode=%s pid=%d not found\n", request->mode, request->pid);
        return;
    }

    afx_rcu_enter();
    task = afx_pid_task(pid_ref, 0);
    if (task) {
        tgid = afx_task_pid_nr_ns(task, 1, afx_init_pid_ns);
        mm = afx_get_task_mm(task);
    }
    afx_rcu_leave();

    if (!task) {
        afx_put_pid(pid_ref);
        pr_info("afx_killer: mode=%s pid=%d task gone\n", request->mode, request->pid);
        return;
    }

    if (mm) {
        afx_mmput(mm);
    } else {
        denied = true;
    }

    if (request->pid <= 2) {
        denied = true;
    }

    afx_plain_lock();
    if (afx_authenticated && afx_daemon_tgid == tgid) {
        daemon_target = true;
        if (afx_system_state && *afx_system_state <= afx_system_running) {
            denied = true;
        }
    }
    afx_plain_unlock();

    if (denied) {
        pr_warn("afx_killer: denied whitelist pid=%d mode=%s\n",
                request->pid, request->mode);
    } else {
        result = afx_kill_pid(pid_ref, request->signal, 1);
        pr_info("afx_killer: mode=%s pid=%d sig=%d result=%d%s\n",
                request->mode, request->pid, request->signal, result,
                daemon_target ? " shutdown-daemon" : "");
    }
    afx_put_pid(pid_ref);
}

static int afx_kthread_fn(void *data)
{
    (void)data;
    while (!afx_kthread_should_stop()) {
        bool processed = false;
        for (;;) {
            struct afx_kill_request request;
            unsigned long flags = afx_irq_lock();
            if (afx_queue_head == afx_queue_tail) {
                afx_irq_unlock(flags);
                break;
            }
            request = afx_queue[afx_queue_tail];
            afx_queue_tail = (afx_queue_tail + 1) % AFX_QUEUE_DEPTH;
            afx_irq_unlock(flags);
            afx_process_request(&request);
            processed = true;
        }
        if (!processed) {
            afx_msleep(100);
        }
    }
    return 0;
}

static long afx_control(const char *args, char *__user out_msg, int outlen)
{
    char buffer[256];
    char *cursor;
    char *first;
    char *second;
    char *third;
    int pid = 0;
    int signal_number = 0;
    struct afx_kill_request request;
    (void)out_msg;
    (void)outlen;

    if (!args) {
        return -1;
    }
    strncpy(buffer, args, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';
    cursor = buffer;
    first = afx_next_token(&cursor);
    second = afx_next_token(&cursor);
    third = afx_next_token(&cursor);
    if (!first) {
        return -1;
    }

    if (strcmp(first, "auth") == 0) {
        if (!second || afx_parse_int(second, &pid) != 0 || pid <= 1) {
            return -1;
        }
        afx_plain_lock();
        afx_daemon_tgid = pid;
        afx_authenticated = true;
        afx_plain_unlock();
        pr_info("afx_killer: daemon pid=%d authenticated\n", pid);
        return 0;
    }

    if (!second || !third || afx_parse_int(first, &pid) != 0 || pid <= 0 ||
        afx_parse_int(third, &signal_number) != 0) {
        return -1;
    }
    if (signal_number < 0) {
        signal_number = -signal_number;
    }
    if (signal_number <= 0 || signal_number > 64) {
        return -1;
    }
    if (strcmp(second, "Enforcing") != 0 && strcmp(second, "Permissive") != 0) {
        return -1;
    }
    afx_plain_lock();
    if (!afx_authenticated) {
        afx_plain_unlock();
        return -1;
    }
    afx_plain_unlock();

    memset(&request, 0, sizeof(request));
    request.pid = pid;
    request.signal = signal_number;
    strncpy(request.mode, second, sizeof(request.mode) - 1);
    return afx_enqueue(&request) == 0 ? 0 : -1;
}

static void afx_cleanup(void)
{
    if (afx_thread && afx_kthread_stop) {
        afx_kthread_stop(afx_thread);
        afx_thread = NULL;
    }
    afx_authenticated = false;
    afx_daemon_tgid = 0;
}

static long afx_kpm_init(const char *args, const char *event, void *reserved)
{
    (void)args;
    (void)event;
    (void)reserved;

    afx_kill_pid = (kill_pid_fn)kallsyms_lookup_name("kill_pid");
    afx_find_get_pid = (find_get_pid_fn)kallsyms_lookup_name("find_get_pid");
    afx_pid_task = (pid_task_fn)kallsyms_lookup_name("pid_task");
    afx_put_pid = (put_pid_fn)kallsyms_lookup_name("put_pid");
    afx_task_pid_nr_ns = (task_pid_nr_ns_fn)kallsyms_lookup_name("__task_pid_nr_ns");
    afx_get_task_mm = (get_task_mm_fn)kallsyms_lookup_name("get_task_mm");
    afx_mmput = (mmput_fn)kallsyms_lookup_name("mmput");
    afx_init_pid_ns = (struct pid_namespace *)kallsyms_lookup_name("init_pid_ns");
    afx_kthread_create = (kthread_create_fn)kallsyms_lookup_name("kthread_create_on_node");
    afx_wake_up_process = (wake_up_process_fn)kallsyms_lookup_name("wake_up_process");
    afx_kthread_stop = (kthread_stop_fn)kallsyms_lookup_name("kthread_stop");
    afx_kthread_should_stop = (kthread_should_stop_fn)kallsyms_lookup_name("kthread_should_stop");
    afx_msleep = (msleep_fn)kallsyms_lookup_name("msleep");
    afx_raw_spin_lock = (raw_spin_lock_fn)kallsyms_lookup_name("_raw_spin_lock");
    afx_raw_spin_unlock = (raw_spin_unlock_fn)kallsyms_lookup_name("_raw_spin_unlock");
    afx_raw_spin_lock_irqsave = (raw_spin_lock_irqsave_fn)kallsyms_lookup_name("_raw_spin_lock_irqsave");
    afx_raw_spin_unlock_irqrestore = (raw_spin_unlock_irqrestore_fn)kallsyms_lookup_name("_raw_spin_unlock_irqrestore");
    afx_rcu_lock = (rcu_lock_fn)kallsyms_lookup_name("__rcu_read_lock");
    afx_rcu_unlock = (rcu_unlock_fn)kallsyms_lookup_name("__rcu_read_unlock");
    afx_system_state = (int *)kallsyms_lookup_name("system_state");
    afx_system_running = kver >= VERSION(6, 1, 0) ? 3 : 2;

    if (!afx_kill_pid || !afx_find_get_pid || !afx_pid_task || !afx_put_pid ||
        !afx_task_pid_nr_ns || !afx_get_task_mm || !afx_mmput || !afx_init_pid_ns ||
        !afx_kthread_create || !afx_wake_up_process || !afx_kthread_stop ||
        !afx_kthread_should_stop || !afx_msleep || !afx_raw_spin_lock ||
        !afx_raw_spin_unlock || !afx_raw_spin_lock_irqsave || !afx_raw_spin_unlock_irqrestore) {
        pr_err("afx_killer: missing kernel symbols\n");
        return -1;
    }

    afx_thread = afx_kthread_create(afx_kthread_fn, NULL, -1, "kworker/AFX_Killer");
    if (!afx_thread || (unsigned long)afx_thread >= (unsigned long)-4095) {
        afx_thread = NULL;
        pr_err("afx_killer: kthread_create_on_node failed\n");
        return -1;
    }
    afx_wake_up_process(afx_thread);
    pr_info("afx_killer: KPM control backend loaded\n");
    return 0;
}

static long afx_kpm_exit(void *reserved)
{
    (void)reserved;
    afx_cleanup();
    pr_info("afx_killer: KPM unloaded\n");
    return 0;
}

KPM_NAME("afx_killer");
KPM_VERSION("2.1.0");
KPM_LICENSE("GPL v2");
KPM_AUTHOR("AFX");
KPM_DESCRIPTION("AFX Thread Killer KPM control backend");
KPM_INIT(afx_kpm_init);
KPM_CTL0(afx_control);
KPM_EXIT(afx_kpm_exit);
