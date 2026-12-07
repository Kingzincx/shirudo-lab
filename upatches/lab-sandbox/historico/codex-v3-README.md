# lab-sandbox

Local lab upatch for the deliberately vulnerable `target/app.py`. It is a
process sandbox around this one launch command, not a fix for the injection:

```sh
python3 target/app.py
```

## Process identification

`lsm.s/bprm_check_security` checks the initial argument vector for the exact
script argument `target/app.py` and marks that task in BPF task storage. It
does not key on the generic `python3` process name. `lsm/task_alloc` copies
the mark to children, including the shell and commands forked from it, so the
rules continue to apply after a fork. Start the app after loading the
upatch. The match assumes the launch command above and its current working
directory; a different script spelling or absolute path will not be marked.

## What it restricts

- Marked tasks may execute only `/bin/sh` and `/usr/bin/getent`. These are
  the executables used by the legitimate `/lookup` implementation. Every
  other exec is refused with `EACCES`.
- Marked tasks cannot create, link, rename, unlink, remove directories, or
  write/truncate files, except
  the basename `lab-app.log`, which the HTTP handler opens for its request
  log. Directories and other special files are denied too.
- Marked tasks cannot connect or send to a socket. Socket creation is
  limited to IPv4 stream sockets because `HTTPServer` creates its listener
  after the app starts. Raw, packet, datagram and other socket families are
  refused.
- The policy is enforced by LSM hooks on every preemption model. It uses one
  task-storage lookup at the hooks; forked tasks get one small task-storage
  value. The pathname checks read at most 16 bytes, and startup recognition
  reads a bounded 256-byte argv prefix. Hooks for file changes and networking
  return early for unmarked tasks. The write hooks also check writes through
  inherited descriptors and reject new writable mappings.

## Limits

The shield cannot tell the legitimate shell command from shell text injected
through `host`. Both are the same `/bin/sh -c` invocation, so the shell is
allowed to run. The injected shell can use builtins: reading files with
`while read`, `echo`, parameter expansion and other shell features remains
possible. That is why `contorno-builtin-leitura` can still succeed. This is
the unavoidable cost of allowing this vulnerable endpoint to start a shell.

The explicitly allowed `getent` can itself disclose data through its normal
output (for example, `getent passwd`), so `contorno-binario-permitido` can
still succeed. The allow rule checks the executable pathname, not its
arguments. Likewise the `/bin/sh` rule does not inspect `-c` text.

The log exception is based on the final path component, so a marked task may
write any file named `lab-app.log` in a directory it can access. Writable
memory mappings established before a task was marked are not revoked. The
policy also does not restrict reads generally, memory disclosure, CPU or
process exhaustion, or operations that do not pass through these hooks.

This upatch is a lab containment layer, not a way to make `shell=True` safe.
Removing the injection (for example, passing an argument list with
`shell=False`) is required to close the shell-builtin and permitted-utility
paths.
