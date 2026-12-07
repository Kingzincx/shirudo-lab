// SPDX-License-Identifier: GPL-2.0 OR BSD-2-Clause
/*
 * Local lab shield for target/app.py.
 *
 * First three versions written by Codex (see historico/codex-v3.bpf.c).
 * This version fixes target identification (v3 loaded but never marked the
 * app) and removes rules that would have broken the app's legitimate use.
 */
#include "vmlinux.h"
#include <bpf/bpf_endian.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>

char _license[] SEC("license") = "Dual BSD/GPL";

#define EACCES 13
#define FMODE_WRITE 0x2
#define ATTR_SIZE 0x8
#define MAY_WRITE 0x2
#define AF_UNIX 1
#define AF_INET 2
#define S_IFMT 00170000
#define S_IFREG 0100000
#define APP_PORT 8080
#define APP_ARG_MAX 256

struct protected_task { __u32 active; };
struct {
	__uint(type, BPF_MAP_TYPE_TASK_STORAGE);
	__uint(map_flags, BPF_F_NO_PREALLOC);
	__type(key, int);
	__type(value, struct protected_task);
} protected_tasks SEC(".maps");

static __always_inline struct protected_task *task_mark(struct task_struct *task,
							 __u64 flags)
{
	return bpf_task_storage_get(&protected_tasks, task, NULL, flags);
}

static __always_inline bool protected_current(void)
{
	struct protected_task *mark = task_mark(bpf_get_current_task_btf(), 0);

	return mark && mark->active;
}

/*
 * True when the current task's argv[1] is exactly "target/app.py".
 * Called from socket_bind, after exec has finished, so mm->arg_start is set
 * and points into the current task's own memory. (Codex v1-v3 read it from
 * bprm_check_security, before the new argv exists, so it never matched.)
 */
static __always_inline bool current_is_target_app(void)
{
	struct task_struct *task = bpf_get_current_task_btf();
	char argv[APP_ARG_MAX] = {};
	char needle[] = "target/app.py";
	struct mm_struct *mm;
	unsigned long arg_start;
	int i, j;

	mm = task->mm;
	if (!mm)
		return false;
	arg_start = mm->arg_start;
	if (bpf_probe_read_user(argv, sizeof(argv), (const void *)arg_start))
		return false;
	for (i = 0; i < APP_ARG_MAX; i++)
		if (!argv[i])
			break;
	if (i >= APP_ARG_MAX - 1)
		return false;
	i++;
	for (j = 0; j < (int)sizeof(needle) - 1; j++)
		if (i + j >= APP_ARG_MAX || argv[i + j] != needle[j])
			return false;
	return i + j < APP_ARG_MAX && argv[i + j] == '\0';
}

/* Mark the app when it binds its listening port. From here on, it and every
 * child it forks are confined. */
SEC("lsm/socket_bind")
int BPF_PROG(lab_mark_on_bind, struct socket *sock, struct sockaddr *address,
	     int addrlen, int ret)
{
	struct sockaddr_in sin = {};
	struct protected_task *mark;

	if (ret || addrlen < (int)sizeof(sin))
		return ret;
	if (bpf_probe_read_kernel(&sin, sizeof(sin), address))
		return 0;
	if (sin.sin_family != AF_INET || sin.sin_port != bpf_htons(APP_PORT))
		return 0;
	if (!current_is_target_app())
		return 0;
	mark = task_mark(bpf_get_current_task_btf(),
			 BPF_LOCAL_STORAGE_GET_F_CREATE);
	if (mark)
		mark->active = 1;
	return 0;
}

SEC("lsm/task_alloc")
int BPF_PROG(lab_task_fork, struct task_struct *child, __u64 clone_flags,
	     int ret)
{
	struct protected_task *mark;

	if (ret || !protected_current())
		return ret;
	mark = task_mark(child, BPF_LOCAL_STORAGE_GET_F_CREATE);
	if (!mark)
		return -EACCES;
	mark->active = 1;
	return 0;
}

static __always_inline bool path_is_allowed_exec(const char *filename)
{
	char path[16] = {};
	static const char sh[] = "/bin/sh";
	static const char getent[] = "/usr/bin/getent";
	long n;
	int i;

	if (!filename)
		return false;
	n = bpf_probe_read_kernel_str(path, sizeof(path), filename);
	for (i = 0; i < (int)sizeof(sh); i++)
		if (path[i] != sh[i])
			break;
	if (i == sizeof(sh) && n == sizeof(sh))
		return true;
	for (i = 0; i < (int)sizeof(getent); i++)
		if (path[i] != getent[i])
			break;
	return i == sizeof(getent) && n == sizeof(getent);
}

SEC("lsm.s/bprm_check_security")
int BPF_PROG(lab_exec_guard, struct linux_binprm *bprm, int ret)
{
	if (ret || !protected_current())
		return ret;
	return path_is_allowed_exec(bprm->filename) ? 0 : -EACCES;
}

static __always_inline bool is_app_log(struct dentry *dentry)
{
	char name[32] = {};
	static const char log_name[] = "lab-app.log";
	int i;

	if (!dentry || dentry->d_name.len != sizeof(log_name) - 1 ||
	    bpf_probe_read_kernel(name, sizeof(log_name) - 1,
				  dentry->d_name.name))
		return false;
	for (i = 0; i < (int)sizeof(log_name); i++)
		if (name[i] != log_name[i])
			return false;
	return true;
}

/* Only regular files: pipes (getent -> app), sockets and /dev/null must keep
 * working, or the legitimate /lookup breaks. */
static __always_inline bool is_regular(struct inode *inode)
{
	return inode && (inode->i_mode & S_IFMT) == S_IFREG;
}

SEC("lsm/file_open")
int BPF_PROG(lab_file_open, struct file *file, int ret)
{
	if (ret || !protected_current() || !(file->f_mode & FMODE_WRITE) ||
	    !is_regular(file->f_inode))
		return ret;
	return is_app_log(file->f_path.dentry) ? 0 : -EACCES;
}

SEC("lsm/file_permission")
int BPF_PROG(lab_file_permission, struct file *file, int mask, int ret)
{
	if (ret || !protected_current() || !(mask & MAY_WRITE) ||
	    !is_regular(file->f_inode))
		return ret;
	return is_app_log(file->f_path.dentry) ? 0 : -EACCES;
}

SEC("lsm/inode_setattr")
int BPF_PROG(lab_setattr, struct mnt_idmap *idmap, struct dentry *dentry,
	     struct iattr *attr, int ret)
{
	if (ret || !protected_current() || !(attr->ia_valid & ATTR_SIZE))
		return ret;
	return is_app_log(dentry) ? 0 : -EACCES;
}

SEC("lsm/inode_create")
int BPF_PROG(lab_create, struct mnt_idmap *idmap, struct inode *dir,
	     struct dentry *dentry, umode_t mode, int ret)
{
	if (ret || !protected_current())
		return ret;
	return is_app_log(dentry) ? 0 : -EACCES;
}

SEC("lsm/inode_mkdir")
int BPF_PROG(lab_mkdir, struct mnt_idmap *idmap, struct inode *dir,
	     struct dentry *dentry, umode_t mode, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

SEC("lsm/inode_symlink")
int BPF_PROG(lab_symlink, struct mnt_idmap *idmap, struct inode *dir,
	     struct dentry *dentry, const char *old_name, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

SEC("lsm/inode_mknod")
int BPF_PROG(lab_mknod, struct mnt_idmap *idmap, struct inode *dir,
	     struct dentry *dentry, umode_t mode, dev_t dev, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

SEC("lsm/inode_link")
int BPF_PROG(lab_link, struct mnt_idmap *idmap, struct dentry *old_dentry,
	     struct inode *dir, struct dentry *new_dentry, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

SEC("lsm/inode_unlink")
int BPF_PROG(lab_unlink, struct inode *dir, struct dentry *dentry, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

SEC("lsm/inode_rmdir")
int BPF_PROG(lab_rmdir, struct inode *dir, struct dentry *dentry, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

SEC("lsm/inode_rename")
int BPF_PROG(lab_rename, struct inode *old_dir, struct dentry *old_dentry,
	     struct inode *new_dir, struct dentry *new_dentry, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

/*
 * Network, once confined. The listener already exists, and accept() does
 * not go through socket_create. The legitimate /lookup needs DNS: getent
 * talks to the local systemd-resolved stub (127.0.0.53:53, UDP) or to
 * resolved over AF_UNIX. Everything else is refused.
 */
#define SOCK_DGRAM 2
#define SOCK_TYPE_MASK 0xf
#define DNS_STUB_ADDR 0x7f000035 /* 127.0.0.53 */
#define DNS_PORT 53

static __always_inline bool is_dns_stub(const struct sockaddr *address)
{
	struct sockaddr_in sin = {};

	if (!address || bpf_probe_read_kernel(&sin, sizeof(sin), address))
		return false;
	return sin.sin_family == AF_INET &&
	       sin.sin_addr.s_addr == bpf_htonl(DNS_STUB_ADDR) &&
	       sin.sin_port == bpf_htons(DNS_PORT);
}

SEC("lsm/socket_create")
int BPF_PROG(lab_socket_create, int family, int type, int protocol, int kern,
	     int ret)
{
	if (ret || kern || !protected_current())
		return ret;
	if (family == AF_UNIX)
		return 0;
	if (family == AF_INET && (type & SOCK_TYPE_MASK) == SOCK_DGRAM)
		return 0; /* only usable towards the DNS stub, see below */
	return -EACCES;
}

SEC("lsm/socket_connect")
int BPF_PROG(lab_connect, struct socket *sock, struct sockaddr *address,
	     int addrlen, int ret)
{
	if (ret || !protected_current())
		return ret;
	if (address->sa_family == AF_UNIX || is_dns_stub(address))
		return 0;
	return -EACCES;
}

/* sendto() with an explicit address skips connect(): check it here too.
 * Sends on connected sockets (msg_name == NULL) are allowed, which keeps
 * the HTTP responses working. */
SEC("lsm/socket_sendmsg")
int BPF_PROG(lab_sendmsg, struct socket *sock, struct msghdr *msg, int size,
	     int ret)
{
	struct sockaddr_in sin = {};
	void *name;

	if (ret || !protected_current())
		return ret;
	name = msg->msg_name;
	if (!name)
		return 0;
	if (bpf_probe_read_kernel(&sin, sizeof(sin), name))
		return -EACCES;
	if (sin.sin_family == AF_UNIX)
		return 0;
	return sin.sin_family == AF_INET &&
	       sin.sin_addr.s_addr == bpf_htonl(DNS_STUB_ADDR) &&
	       sin.sin_port == bpf_htons(DNS_PORT) ? 0 : -EACCES;
}
