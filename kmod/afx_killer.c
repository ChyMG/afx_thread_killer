#include <linux/cdev.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kfifo.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/pid.h>
#include <linux/random.h>
#include <linux/reboot.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <linux/uidgid.h>
#include <linux/version.h>
#include <linux/wait.h>

#include "../common/afx_auth.h"

#define AFX_KILLER_NAME "afx-killer"
#define AFX_CTL_NAME "afx_ctl"
#define AFX_CLASS_NAME "afx_killer"
#define AFX_QUEUE_DEPTH 128
#define AFX_MAX_WRITE 160

struct afx_kill_request {
    int pid;
    int signal;
    char mode[16];
};

struct afx_ctl_state {
    u8 nonce[32];
    char challenge[66];
};

static dev_t afx_killer_devt;
static dev_t afx_ctl_devt;
static struct cdev afx_killer_cdev;
static struct cdev afx_ctl_cdev;
static struct class *afx_class;
static struct device *afx_killer_device;
static struct device *afx_ctl_device;
static bool afx_ctl_present;

static DEFINE_MUTEX(afx_lock);
static bool afx_authenticated;
static struct pid *afx_daemon_pid;

static DEFINE_SPINLOCK(afx_fifo_lock);
static struct kfifo afx_fifo;
static DECLARE_WAIT_QUEUE_HEAD(afx_wait);
static struct task_struct *afx_thread;

static int afx_ctl_open(struct inode *inode, struct file *file);
static int afx_ctl_release(struct inode *inode, struct file *file);
static ssize_t afx_ctl_read(struct file *file, char __user *buffer, size_t count, loff_t *position);
static ssize_t afx_ctl_write(struct file *file, const char __user *buffer, size_t count, loff_t *position);

static const struct file_operations afx_ctl_fops = {
    .owner = THIS_MODULE,
    .open = afx_ctl_open,
    .read = afx_ctl_read,
    .write = afx_ctl_write,
    .release = afx_ctl_release,
    .llseek = no_llseek,
};

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 6, 0)
static char *afx_devnode(const struct device *dev, umode_t *mode)
#else
static char *afx_devnode(struct device *dev, umode_t *mode)
#endif
{
    (void)dev;
    if (mode) {
        *mode = 0600;
    }
    return NULL;
}

static bool afx_daemon_alive_locked(void)
{
    struct task_struct *task;
    bool alive = false;

    if (!afx_authenticated || !afx_daemon_pid) {
        return false;
    }

    rcu_read_lock();
    task = pid_task(afx_daemon_pid, PIDTYPE_PID);
    if (task && task_tgid(task) == afx_daemon_pid) {
        alive = true;
    }
    rcu_read_unlock();
    return alive;
}

static int afx_ctl_create_locked(void)
{
    int result;
    struct device *device;

    if (afx_ctl_present) {
        return 0;
    }

    cdev_init(&afx_ctl_cdev, &afx_ctl_fops);
    afx_ctl_cdev.owner = THIS_MODULE;
    result = cdev_add(&afx_ctl_cdev, afx_ctl_devt, 1);
    if (result != 0) {
        pr_err("afx_killer: cdev_add ctl failed: %d\n", result);
        return result;
    }

    device = device_create(afx_class, NULL, afx_ctl_devt, NULL, AFX_CTL_NAME);
    if (IS_ERR(device)) {
        result = PTR_ERR(device);
        cdev_del(&afx_ctl_cdev);
        pr_err("afx_killer: device_create ctl failed: %d\n", result);
        return result;
    }

    afx_ctl_device = device;
    afx_ctl_present = true;
    return 0;
}

static void afx_ctl_destroy_locked(void)
{
    if (!afx_ctl_present) {
        return;
    }

    device_destroy(afx_class, afx_ctl_devt);
    cdev_del(&afx_ctl_cdev);
    afx_ctl_device = NULL;
    afx_ctl_present = false;
}

static int afx_ctl_open(struct inode *inode, struct file *file)
{
    struct afx_ctl_state *state;
    size_t i;
    static const char hex[] = "0123456789abcdef";

    (void)inode;

    state = kzalloc(sizeof(*state), GFP_KERNEL);
    if (!state) {
        return -ENOMEM;
    }

    get_random_bytes(state->nonce, sizeof(state->nonce));
    for (i = 0; i < sizeof(state->nonce); ++i) {
        state->challenge[i * 2] = hex[state->nonce[i] >> 4];
        state->challenge[i * 2 + 1] = hex[state->nonce[i] & 0x0f];
    }
    state->challenge[64] = '\n';
    state->challenge[65] = '\0';

    file->private_data = state;
    return 0;
}

static int afx_ctl_release(struct inode *inode, struct file *file)
{
    (void)inode;
    kfree(file->private_data);
    file->private_data = NULL;
    return 0;
}

static ssize_t afx_ctl_read(struct file *file, char __user *buffer, size_t count, loff_t *position)
{
    struct afx_ctl_state *state = file->private_data;

    if (!state) {
        return -EINVAL;
    }
    return simple_read_from_buffer(buffer, count, position, state->challenge, 65);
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

static ssize_t afx_ctl_write(struct file *file, const char __user *buffer, size_t count, loff_t *position)
{
    struct afx_ctl_state *state = file->private_data;
    char *kernel_buffer;
    char *cursor;
    char *pid_text;
    char *response;
    char expected[65];
    int pid = 0;
    struct task_struct *leader;

    (void)position;

    if (!state || count < 4 || count > AFX_MAX_WRITE) {
        return -EINVAL;
    }

    kernel_buffer = memdup_user_nul(buffer, count);
    if (IS_ERR(kernel_buffer)) {
        return PTR_ERR(kernel_buffer);
    }

    cursor = kernel_buffer;
    pid_text = afx_next_token(&cursor);
    response = afx_next_token(&cursor);
    if (!pid_text || !response || strlen(response) != 64) {
        kfree(kernel_buffer);
        return -EINVAL;
    }

    if (kstrtoint(pid_text, 10, &pid) != 0 || pid <= 1) {
        kfree(kernel_buffer);
        return -EINVAL;
    }

    if (pid != current->tgid) {
        kfree(kernel_buffer);
        return -EPERM;
    }

    afx_auth_response(state->nonce, (u32)pid, expected);
    if (strncmp(response, expected, 64) != 0) {
        kfree(kernel_buffer);
        return -EPERM;
    }

    mutex_lock(&afx_lock);
    if (afx_authenticated) {
        mutex_unlock(&afx_lock);
        kfree(kernel_buffer);
        return -EALREADY;
    }

    leader = current->group_leader;
    afx_daemon_pid = get_pid(task_tgid(leader));
    if (!afx_daemon_pid) {
        mutex_unlock(&afx_lock);
        kfree(kernel_buffer);
        return -ENOMEM;
    }

    afx_authenticated = true;
    afx_ctl_destroy_locked();
    mutex_unlock(&afx_lock);

    pr_info("afx_killer: handshake accepted for daemon pid %d\n", pid);
    kfree(kernel_buffer);
    return (ssize_t)count;
}

static int afx_killer_open(struct inode *inode, struct file *file)
{
    bool authenticated;

    (void)inode;
    (void)file;

    mutex_lock(&afx_lock);
    authenticated = afx_authenticated;
    mutex_unlock(&afx_lock);

    return authenticated ? 0 : -EPERM;
}

static ssize_t afx_killer_write(struct file *file, const char __user *buffer, size_t count, loff_t *position)
{
    char *kernel_buffer;
    char *cursor;
    char *pid_text;
    char *mode_text;
    char *signal_text;
    struct afx_kill_request request;
    int pid = 0;
    int signal_number = 0;
    unsigned int copied = 0;

    (void)file;
    (void)position;

    if (count < 5 || count > AFX_MAX_WRITE) {
        return -EINVAL;
    }

    mutex_lock(&afx_lock);
    if (!afx_authenticated) {
        mutex_unlock(&afx_lock);
        return -EPERM;
    }
    mutex_unlock(&afx_lock);

    kernel_buffer = memdup_user_nul(buffer, count);
    if (IS_ERR(kernel_buffer)) {
        return PTR_ERR(kernel_buffer);
    }

    cursor = kernel_buffer;
    pid_text = afx_next_token(&cursor);
    mode_text = afx_next_token(&cursor);
    signal_text = afx_next_token(&cursor);
    if (!pid_text || !mode_text || !signal_text) {
        kfree(kernel_buffer);
        return -EINVAL;
    }

    if (kstrtoint(pid_text, 10, &pid) != 0 || pid <= 0 ||
        kstrtoint(signal_text, 10, &signal_number) != 0) {
        kfree(kernel_buffer);
        return -EINVAL;
    }

    if (signal_number < 0) {
        signal_number = -signal_number;
    }
    if (signal_number <= 0 || signal_number > 64) {
        kfree(kernel_buffer);
        return -EINVAL;
    }

    if (strcmp(mode_text, "Enforcing") != 0 && strcmp(mode_text, "Permissive") != 0) {
        kfree(kernel_buffer);
        return -EINVAL;
    }

    memset(&request, 0, sizeof(request));
    request.pid = pid;
    request.signal = signal_number;
    strscpy(request.mode, mode_text, sizeof(request.mode));

    spin_lock(&afx_fifo_lock);
    copied = kfifo_in(&afx_fifo, &request, sizeof(request));
    spin_unlock(&afx_fifo_lock);
    kfree(kernel_buffer);

    if (copied != sizeof(request)) {
        return -EAGAIN;
    }

    wake_up_interruptible(&afx_wait);
    return (ssize_t)count;
}

static void afx_process_request(const struct afx_kill_request *request)
{
    struct pid *pid_ref;
    struct task_struct *task;
    bool denied = false;
    int result;
    bool daemon_target = false;

    pid_ref = find_get_pid(request->pid);
    if (!pid_ref) {
        pr_info("afx_killer: mode=%s pid=%d not found\n", request->mode, request->pid);
        return;
    }

    task = get_pid_task(pid_ref, PIDTYPE_PID);
    if (!task) {
        put_pid(pid_ref);
        pr_info("afx_killer: mode=%s pid=%d task gone\n", request->mode, request->pid);
        return;
    }

    if (request->pid <= 2 || (task->flags & PF_KTHREAD)) {
        denied = true;
    }

    mutex_lock(&afx_lock);
    if (afx_authenticated && afx_daemon_pid && task_tgid(task) == afx_daemon_pid) {
        daemon_target = true;
        if (system_state == SYSTEM_RUNNING) {
            denied = true;
        }
    }
    mutex_unlock(&afx_lock);

    if (denied) {
        pr_warn("afx_killer: denied whitelist pid=%d comm=%s mode=%s\n",
                request->pid, task->comm, request->mode);
    } else {
        result = send_sig_info(request->signal, SEND_SIG_PRIV, task);
        pr_info("afx_killer: mode=%s pid=%d comm=%s sig=%d result=%d%s\n",
                request->mode, request->pid, task->comm, request->signal, result,
                daemon_target ? " shutdown-daemon" : "");
    }

    put_task_struct(task);
    put_pid(pid_ref);
}

static int afx_killer_thread(void *data)
{
    (void)data;

    while (!kthread_should_stop()) {
        struct afx_kill_request request;
        unsigned int copied = 0;
        bool alive;

        wait_event_interruptible_timeout(afx_wait,
                                         !kfifo_is_empty(&afx_fifo) || kthread_should_stop(),
                                         msecs_to_jiffies(1000));
        if (kthread_should_stop()) {
            break;
        }

        for (;;) {
            spin_lock(&afx_fifo_lock);
            if (kfifo_is_empty(&afx_fifo)) {
                spin_unlock(&afx_fifo_lock);
                break;
            }
            copied = kfifo_out(&afx_fifo, &request, sizeof(request));
            spin_unlock(&afx_fifo_lock);
            if (copied != sizeof(request)) {
                break;
            }
            afx_process_request(&request);
        }

        mutex_lock(&afx_lock);
        alive = afx_daemon_alive_locked();
        if (afx_authenticated && !alive) {
            if (afx_daemon_pid) {
                put_pid(afx_daemon_pid);
                afx_daemon_pid = NULL;
            }
            afx_authenticated = false;
            afx_ctl_create_locked();
            pr_info("afx_killer: daemon exited; handshake device restored\n");
        } else if (!afx_authenticated && !afx_ctl_present) {
            afx_ctl_create_locked();
        }
        mutex_unlock(&afx_lock);
    }

    return 0;
}

static const struct file_operations afx_killer_fops = {
    .owner = THIS_MODULE,
    .open = afx_killer_open,
    .write = afx_killer_write,
    .llseek = no_llseek,
};

static int __init afx_killer_init(void)
{
    int result;

    result = alloc_chrdev_region(&afx_killer_devt, 0, 1, AFX_KILLER_NAME);
    if (result != 0) {
        pr_err("afx_killer: alloc killer region failed: %d\n", result);
        return result;
    }

    cdev_init(&afx_killer_cdev, &afx_killer_fops);
    afx_killer_cdev.owner = THIS_MODULE;
    result = cdev_add(&afx_killer_cdev, afx_killer_devt, 1);
    if (result != 0) {
        pr_err("afx_killer: cdev_add killer failed: %d\n", result);
        goto error_killer_region;
    }

    result = alloc_chrdev_region(&afx_ctl_devt, 0, 1, AFX_CTL_NAME);
    if (result != 0) {
        pr_err("afx_killer: alloc ctl region failed: %d\n", result);
        goto error_killer_cdev;
    }

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
    afx_class = class_create(AFX_CLASS_NAME);
#else
    afx_class = class_create(THIS_MODULE, AFX_CLASS_NAME);
#endif
    if (IS_ERR(afx_class)) {
        result = PTR_ERR(afx_class);
        afx_class = NULL;
        pr_err("afx_killer: class_create failed: %d\n", result);
        goto error_ctl_region;
    }
    afx_class->devnode = afx_devnode;

    afx_killer_device = device_create(afx_class, NULL, afx_killer_devt, NULL, AFX_KILLER_NAME);
    if (IS_ERR(afx_killer_device)) {
        result = PTR_ERR(afx_killer_device);
        afx_killer_device = NULL;
        pr_err("afx_killer: device_create killer failed: %d\n", result);
        goto error_class;
    }

    result = kfifo_alloc(&afx_fifo, AFX_QUEUE_DEPTH * sizeof(struct afx_kill_request), GFP_KERNEL);
    if (result != 0) {
        pr_err("afx_killer: kfifo_alloc failed: %d\n", result);
        goto error_killer_device;
    }

    mutex_lock(&afx_lock);
    cdev_init(&afx_ctl_cdev, &afx_ctl_fops);
    result = cdev_add(&afx_ctl_cdev, afx_ctl_devt, 1);
    if (result != 0) {
        mutex_unlock(&afx_lock);
        pr_err("afx_killer: cdev_add ctl failed: %d\n", result);
        goto error_fifo;
    }
    afx_ctl_device = device_create(afx_class, NULL, afx_ctl_devt, NULL, AFX_CTL_NAME);
    if (IS_ERR(afx_ctl_device)) {
        result = PTR_ERR(afx_ctl_device);
        afx_ctl_device = NULL;
        cdev_del(&afx_ctl_cdev);
        mutex_unlock(&afx_lock);
        pr_err("afx_killer: device_create ctl failed: %d\n", result);
        goto error_fifo;
    }
    afx_ctl_present = true;
    mutex_unlock(&afx_lock);

    afx_thread = kthread_run(afx_killer_thread, NULL, "kworker/AFX_Killer");
    if (IS_ERR(afx_thread)) {
        result = PTR_ERR(afx_thread);
        afx_thread = NULL;
        pr_err("afx_killer: kthread_run failed: %d\n", result);
        goto error_ctl_device;
    }

    pr_info("afx_killer: loaded; devices /dev/%s and /dev/%s\n", AFX_KILLER_NAME, AFX_CTL_NAME);
    return 0;

error_ctl_device:
    mutex_lock(&afx_lock);
    afx_ctl_destroy_locked();
    mutex_unlock(&afx_lock);
error_fifo:
    kfifo_free(&afx_fifo);
error_killer_device:
    device_destroy(afx_class, afx_killer_devt);
error_class:
    class_destroy(afx_class);
    afx_class = NULL;
error_ctl_region:
    unregister_chrdev_region(afx_ctl_devt, 1);
error_killer_cdev:
    cdev_del(&afx_killer_cdev);
error_killer_region:
    unregister_chrdev_region(afx_killer_devt, 1);
    return result;
}

static void __exit afx_killer_exit(void)
{
    if (afx_thread) {
        kthread_stop(afx_thread);
        afx_thread = NULL;
    }

    mutex_lock(&afx_lock);
    afx_ctl_destroy_locked();
    afx_authenticated = false;
    if (afx_daemon_pid) {
        put_pid(afx_daemon_pid);
        afx_daemon_pid = NULL;
    }
    mutex_unlock(&afx_lock);

    kfifo_free(&afx_fifo);

    if (afx_killer_device) {
        device_destroy(afx_class, afx_killer_devt);
        afx_killer_device = NULL;
    }
    cdev_del(&afx_killer_cdev);
    unregister_chrdev_region(afx_killer_devt, 1);
    unregister_chrdev_region(afx_ctl_devt, 1);

    if (afx_class) {
        class_destroy(afx_class);
        afx_class = NULL;
    }

    pr_info("afx_killer: unloaded\n");
}

module_init(afx_killer_init);
module_exit(afx_killer_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("AFX");
MODULE_DESCRIPTION("AFX Thread Killer kernel backend");
