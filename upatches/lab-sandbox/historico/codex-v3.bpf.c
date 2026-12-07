// SPDX-License-Identifier: GPL-2.0 OR BSD-2-Clause
/* Local lab shield for target/app.py. */
#include "vmlinux.h"
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>

char _license[] SEC("license") = "Dual BSD/GPL";

#define EACCES 13
#define FMODE_WRITE 0x2
#define ATTR_SIZE 0x8
#define MAY_WRITE 0x2
#define VM_WRITE 0x2
#define AF_INET 2
#define SOCK_STREAM 1
#define SOCK_TYPE_MASK 0xf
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

/* Find the script argument in the initial Python argv, without relying on
 * the generic comm name "python3". The caller is the task about to exec.
 */
static __always_inline bool is_target_app(struct linux_binprm *bprm)
{
	char argv[APP_ARG_MAX] = {};
	char needle[] = "target/app.py";
	struct mm_struct *mm;
	unsigned long arg_start;
	long n;
	int i, j;

	mm = bprm->mm;
	if (!mm)
		return false;
	arg_start = mm->arg_start;
	n = bpf_probe_read_user(argv, sizeof(argv),
				(const void *)arg_start);
	if (n)
		return false;
	/* argv[0] ends at its NUL; argv[1] is the script argument. */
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

static __always_inline bool path_is_allowed_exec(const char *filename)
{
	char path[16];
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
	if (i == (int)sizeof(sh) && n == (long)sizeof(sh))
		return true;
	for (i = 0; i < (int)sizeof(getent); i++)
		if (path[i] != getent[i])
			break;
	return i == (int)sizeof(getent) && n == (long)sizeof(getent);
}

SEC("lsm.s/bprm_check_security")
int BPF_PROG(lab_exec_guard, struct linux_binprm *bprm, int ret)
{
	struct protected_task *mark;

	if (ret)
		return ret;
	mark = task_mark(bpf_get_current_task_btf(), 0);
	if (mark && mark->active)
		return path_is_allowed_exec(bprm->filename) ? 0 : -EACCES;
	if (is_target_app(bprm)) {
		mark = task_mark(bpf_get_current_task_btf(),
				 BPF_LOCAL_STORAGE_GET_F_CREATE);
		if (!mark)
			return -EACCES;
		mark->active = 1;
	}
	return 0;
}

SEC("lsm/task_alloc")
int BPF_PROG(lab_task_fork, struct task_struct *child, __u64 clone_flags,
	     int ret)
{
	struct protected_task *parent, *mark;

	if (ret)
		return ret;
	parent = task_mark(bpf_get_current_task_btf(), 0);
	if (!parent || !parent->active)
		return 0;
	mark = task_mark(child, BPF_LOCAL_STORAGE_GET_F_CREATE);
	if (!mark)
		return -EACCES;
	mark->active = 1;
	return 0;
}

static __always_inline bool protected_current(void)
{
	struct protected_task *mark = task_mark(bpf_get_current_task_btf(), 0);
	return mark && mark->active;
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

SEC("lsm/file_open")
int BPF_PROG(lab_file_open, struct file *file, int ret)
{
	if (ret || !protected_current() || !(file->f_mode & FMODE_WRITE))
		return ret;
	/* The server's BaseHTTPRequestHandler appends each request to this log. */
	return is_app_log(file->f_path.dentry) ? 0 : -EACCES;
}

SEC("lsm/file_permission")
int BPF_PROG(lab_file_permission, struct file *file, int mask, int ret)
{
	if (ret || !protected_current() || !(mask & MAY_WRITE))
		return ret;
	return is_app_log(file->f_path.dentry) ? 0 : -EACCES;
}

SEC("lsm/file_mprotect")
int BPF_PROG(lab_file_mprotect, struct vm_area_struct *vma,
	     unsigned long reqprot, unsigned long prot, int ret)
{
	return ret || !protected_current() || !(prot & VM_WRITE) ? ret : -EACCES;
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

SEC("lsm/socket_connect")
int BPF_PROG(lab_connect, struct socket *sock, struct sockaddr *address,
	     int addrlen, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

SEC("lsm/socket_sendmsg")
int BPF_PROG(lab_sendmsg, struct socket *sock, struct msghdr *msg,
	     int size, int ret)
{
	return ret || !protected_current() ? ret : -EACCES;
}

SEC("lsm/socket_create")
int BPF_PROG(lab_socket_create, int family, int type, int protocol, int kern,
	     int ret)
{
	if (ret || kern || !protected_current())
		return ret;
	/* The app creates its IPv4 TCP listening socket after startup. */
	return family == AF_INET && (type & SOCK_TYPE_MASK) == SOCK_STREAM ?
		0 : -EACCES;
}
