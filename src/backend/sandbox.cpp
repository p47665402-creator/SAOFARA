#include "saofara/backend/sandbox.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if defined(__linux__)
#include <fcntl.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/landlock.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace saofara::backend {

namespace {

using namespace std::chrono_literals;

enum class SetupStage : int {
    Child = 1,
    WorkingDirectory = 2,
    ResourceLimits = 3,
    Privileges = 4,
    Filesystem = 5,
    SyscallFilter = 6,
    Exec = 7
};

struct SetupFailure {
    SetupStage stage = SetupStage::Child;
    int code = 0;
};

std::string setup_failure_message(const SetupFailure& failure) {
    const std::string reason = std::strerror(failure.code);

    switch (failure.stage) {
        case SetupStage::Child:
            return "cannot prepare the sandboxed child: " + reason;
        case SetupStage::WorkingDirectory:
            return "cannot enter the isolated working directory: " + reason;
        case SetupStage::ResourceLimits:
            return "cannot apply resource limits: " + reason;
        case SetupStage::Privileges:
            return "cannot drop privileges: " + reason;
        case SetupStage::Filesystem:
            return "cannot enable the filesystem sandbox (Landlock): " + reason;
        case SetupStage::SyscallFilter:
            return "cannot install the syscall filter (seccomp): " + reason;
        case SetupStage::Exec:
            return "cannot start process executable: " + reason;
    }

    return "sandbox setup failed";
}

struct StartupFailure {
    SetupStage stage = SetupStage::Child;
    int code = 0;
};

#if defined(__unix__) || defined(__APPLE__)

int set_close_on_exec(int descriptor) {
    const int flags = fcntl(descriptor, F_GETFD);

    if (flags < 0) {
        return errno;
    }

    if (fcntl(descriptor, F_SETFD, flags | FD_CLOEXEC) < 0) {
        return errno;
    }

    return 0;
}

void set_sandbox_metadata(
    SandboxResult& result,
    const SandboxCapabilities& capabilities,
    const SandboxPolicy& policy
) {
    result.backend = capabilities.backend;
    result.isolation_degraded =
        policy.mode == SandboxMode::Disabled ||
        (policy.mode == SandboxMode::BestEffort &&
         !capabilities.mandatory_satisfied);
}

int apply_resource_limits(const SandboxPolicy& policy) {
    if (policy.cpu_time_limit.count() > 0) {
        const rlim_t seconds = static_cast<rlim_t>(
            std::min<std::uint64_t>(
                static_cast<std::uint64_t>(policy.cpu_time_limit.count()),
                static_cast<std::uint64_t>(
                    std::numeric_limits<rlim_t>::max() - 1
                )
            )
        );
        const rlimit limit{seconds, seconds + 1};

        if (setrlimit(RLIMIT_CPU, &limit) != 0) {
            return errno;
        }
    }

    if (policy.memory_limit_bytes > 0) {
        const rlim_t bytes = static_cast<rlim_t>(
            std::min<std::uint64_t>(
                policy.memory_limit_bytes,
                static_cast<std::uint64_t>(
                    std::numeric_limits<rlim_t>::max()
                )
            )
        );
        const rlimit limit{bytes, bytes};

        if (setrlimit(RLIMIT_AS, &limit) != 0) {
            return errno;
        }
    }

    if (policy.process_limit > 0) {
        const rlim_t processes = static_cast<rlim_t>(policy.process_limit);
        const rlimit limit{processes, processes};

        if (setrlimit(RLIMIT_NPROC, &limit) != 0) {
            return errno;
        }
    }

    if (policy.file_descriptor_limit > 0) {
        const rlim_t descriptors =
            static_cast<rlim_t>(policy.file_descriptor_limit);
        const rlimit limit{descriptors, descriptors};

        if (setrlimit(RLIMIT_NOFILE, &limit) != 0) {
            return errno;
        }
    }

    if (policy.file_size_limit_bytes > 0) {
        const rlim_t bytes = static_cast<rlim_t>(
            std::min<std::uint64_t>(
                policy.file_size_limit_bytes,
                static_cast<std::uint64_t>(
                    std::numeric_limits<rlim_t>::max()
                )
            )
        );
        const rlimit limit{bytes, bytes};

        if (setrlimit(RLIMIT_FSIZE, &limit) != 0) {
            return errno;
        }
    }

    const rlimit no_core{0, 0};

    if (setrlimit(RLIMIT_CORE, &no_core) != 0) {
        return errno;
    }

    return 0;
}

void close_unneeded_descriptors(int preserved) {
    struct rlimit limit{};

    if (getrlimit(RLIMIT_NOFILE, &limit) != 0) {
        return;
    }

    std::uint64_t upper = 65536;

    if (limit.rlim_cur != RLIM_INFINITY) {
        upper = std::min<std::uint64_t>(
            static_cast<std::uint64_t>(limit.rlim_cur),
            upper
        );
    }

    for (int descriptor = 3;
         static_cast<std::uint64_t>(descriptor) < upper;
         ++descriptor) {
        if (descriptor != preserved) {
            (void)close(descriptor);
        }
    }
}

void signal_process_group(pid_t process, int signal) {
    if (kill(-process, signal) != 0) {
        (void)kill(process, signal);
    }
}

SandboxResult status_result(int status) {
    SandboxResult result;
    result.launched = true;

    if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
        return result;
    }

    if (WIFSIGNALED(status)) {
        result.signaled = true;
        result.signal = WTERMSIG(status);
        result.exit_code = 128 + result.signal;
        return result;
    }

    result.exit_code = 128;
    return result;
}

bool reap_process(pid_t process, int& status) {
    while (true) {
        const pid_t waited = waitpid(process, &status, 0);

        if (waited == process) {
            return true;
        }

        if (waited < 0 && errno == EINTR) {
            continue;
        }

        return false;
    }
}

#endif // __unix__ || __APPLE__

#if defined(__linux__)

long landlock_abi() {
#ifdef SYS_landlock_create_ruleset
    const long value = syscall(
        SYS_landlock_create_ruleset,
        nullptr,
        0,
        LANDLOCK_CREATE_RULESET_VERSION
    );
    return value >= 1 ? value : 0;
#else
    return 0;
#endif
}

__u64 landlock_handled_access(long abi) {
    __u64 access =
        LANDLOCK_ACCESS_FS_EXECUTE |
        LANDLOCK_ACCESS_FS_WRITE_FILE |
        LANDLOCK_ACCESS_FS_READ_FILE |
        LANDLOCK_ACCESS_FS_READ_DIR |
        LANDLOCK_ACCESS_FS_REMOVE_DIR |
        LANDLOCK_ACCESS_FS_REMOVE_FILE |
        LANDLOCK_ACCESS_FS_MAKE_CHAR |
        LANDLOCK_ACCESS_FS_MAKE_DIR |
        LANDLOCK_ACCESS_FS_MAKE_REG |
        LANDLOCK_ACCESS_FS_MAKE_SOCK |
        LANDLOCK_ACCESS_FS_MAKE_FIFO |
        LANDLOCK_ACCESS_FS_MAKE_BLOCK |
        LANDLOCK_ACCESS_FS_MAKE_SYM;

#ifdef LANDLOCK_ACCESS_FS_REFER
    if (abi >= 2) {
        access |= LANDLOCK_ACCESS_FS_REFER;
    }
#endif
#ifdef LANDLOCK_ACCESS_FS_TRUNCATE
    if (abi >= 3) {
        access |= LANDLOCK_ACCESS_FS_TRUNCATE;
    }
#endif
#ifdef LANDLOCK_ACCESS_FS_IOCTL_DEV
    if (abi >= 5) {
        access |= LANDLOCK_ACCESS_FS_IOCTL_DEV;
    }
#endif

    return access;
}

int add_landlock_rule(
    int ruleset,
    const std::filesystem::path& path,
    __u64 access,
    bool required
) {
#ifdef SYS_landlock_add_rule
    const int descriptor = open(
        path.c_str(),
        O_PATH | O_CLOEXEC
    );

    if (descriptor < 0) {
        if (!required && errno == ENOENT) {
            return 0;
        }

        return errno;
    }

    landlock_path_beneath_attr attribute{};
    attribute.allowed_access = access;
    attribute.parent_fd = descriptor;

    const int added = static_cast<int>(syscall(
        SYS_landlock_add_rule,
        ruleset,
        LANDLOCK_RULE_PATH_BENEATH,
        &attribute,
        0
    ));
    const int saved = errno;
    (void)close(descriptor);

    if (added != 0) {
        return saved;
    }

    return 0;
#else
    (void)ruleset;
    (void)path;
    (void)access;
    (void)required;
    return ENOTSUP;
#endif
}

int enable_landlock(
    const std::filesystem::path& executable,
    const std::filesystem::path& working_directory
) {
#ifdef SYS_landlock_create_ruleset
    const long abi = landlock_abi();

    if (abi < 4) {
        return ENOTSUP;
    }

    landlock_ruleset_attr ruleset_attribute{};
    ruleset_attribute.handled_access_fs = landlock_handled_access(abi);

    const int ruleset = static_cast<int>(syscall(
        SYS_landlock_create_ruleset,
        &ruleset_attribute,
        sizeof(ruleset_attribute.handled_access_fs),
        0
    ));

    if (ruleset < 0) {
        return errno;
    }

    const __u64 read_file = LANDLOCK_ACCESS_FS_READ_FILE;
    const __u64 read_directory = LANDLOCK_ACCESS_FS_READ_DIR;
    const __u64 execute = LANDLOCK_ACCESS_FS_EXECUTE;
    const __u64 write_file = LANDLOCK_ACCESS_FS_WRITE_FILE;

    int error = add_landlock_rule(
        ruleset,
        executable,
        read_file | execute,
        true
    );

    if (error == 0 && !working_directory.empty()) {
        error = add_landlock_rule(
            ruleset,
            working_directory,
            read_file | read_directory,
            true
        );
    }

    if (error == 0) {
        // Landlock requires EXECUTE on the path hierarchy. Granting it only on
        // / allows the initial exec without granting read access to arbitrary
        // files under /.
        error = add_landlock_rule(
            ruleset,
            "/",
            execute,
            false
        );
    }

    if (error == 0) {
        for (const char* path : {"/usr", "/lib", "/lib64"}) {
            error = add_landlock_rule(
                ruleset,
                path,
                read_file | read_directory,
                false
            );

            if (error != 0) {
                break;
            }
        }
    }

    if (error == 0) {
        for (const char* path : {
                 "/etc/ld.so.cache",
                 "/etc/ld.so.preload"
             }) {
            error = add_landlock_rule(
                ruleset,
                path,
                read_file,
                false
            );

            if (error != 0) {
                break;
            }
        }
    }

    if (error == 0) {
        error = add_landlock_rule(
            ruleset,
            "/dev/null",
            read_file | write_file,
            false
        );
    }

    if (error == 0) {
        error = add_landlock_rule(
            ruleset,
            "/dev/urandom",
            read_file,
            false
        );
    }

    if (error == 0) {
        const int restricted = static_cast<int>(syscall(
            SYS_landlock_restrict_self,
            ruleset,
            0
        ));

        if (restricted != 0) {
            error = errno;
        }
    }

    (void)close(ruleset);
    return error;
#else
    (void)executable;
    (void)working_directory;
    return ENOTSUP;
#endif
}

bool seccomp_available() {
    errno = 0;
    return prctl(PR_GET_SECCOMP, 0, 0, 0, 0) >= 0;
}

int install_seccomp_filter() {
#ifdef SYS_seccomp
#if defined(__x86_64__)
    constexpr std::uint32_t native_arch = AUDIT_ARCH_X86_64;
#elif defined(__aarch64__)
    constexpr std::uint32_t native_arch = AUDIT_ARCH_AARCH64;
#elif defined(__arm__)
    constexpr std::uint32_t native_arch = AUDIT_ARCH_ARM;
#else
    return ENOTSUP;
#endif

    constexpr std::uint32_t deny_action =
        SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA);

    std::vector<sock_filter> filter;
    filter.reserve(160);

    filter.push_back(BPF_STMT(
        BPF_LD | BPF_W | BPF_ABS,
        offsetof(struct seccomp_data, arch)
    ));
    filter.push_back(BPF_JUMP(
        BPF_JMP | BPF_JEQ | BPF_K,
        native_arch,
        1,
        0
    ));
    filter.push_back(BPF_STMT(
        BPF_RET | BPF_K,
        SECCOMP_RET_KILL_PROCESS
    ));
    filter.push_back(BPF_STMT(
        BPF_LD | BPF_W | BPF_ABS,
        offsetof(struct seccomp_data, nr)
    ));

    const auto deny = [&](long number) {
        filter.push_back(BPF_JUMP(
            BPF_JMP | BPF_JEQ | BPF_K,
            static_cast<std::uint32_t>(number),
            0,
            1
        ));
        filter.push_back(BPF_STMT(BPF_RET | BPF_K, deny_action));
    };

#define SAOFARA_DENY_SYSCALL(name) deny(name)

#ifdef SYS_clone
    SAOFARA_DENY_SYSCALL(SYS_clone);
#endif
#ifdef SYS_clone3
    SAOFARA_DENY_SYSCALL(SYS_clone3);
#endif
#ifdef SYS_fork
    SAOFARA_DENY_SYSCALL(SYS_fork);
#endif
#ifdef SYS_vfork
    SAOFARA_DENY_SYSCALL(SYS_vfork);
#endif
#ifdef SYS_execveat
    SAOFARA_DENY_SYSCALL(SYS_execveat);
#endif
#ifdef SYS_kill
    SAOFARA_DENY_SYSCALL(SYS_kill);
#endif
#ifdef SYS_tkill
    SAOFARA_DENY_SYSCALL(SYS_tkill);
#endif
#ifdef SYS_tgkill
    SAOFARA_DENY_SYSCALL(SYS_tgkill);
#endif
#ifdef SYS_pidfd_open
    SAOFARA_DENY_SYSCALL(SYS_pidfd_open);
#endif
#ifdef SYS_pidfd_getfd
    SAOFARA_DENY_SYSCALL(SYS_pidfd_getfd);
#endif
#ifdef SYS_pidfd_send_signal
    SAOFARA_DENY_SYSCALL(SYS_pidfd_send_signal);
#endif
#ifdef SYS_socket
    SAOFARA_DENY_SYSCALL(SYS_socket);
#endif
#ifdef SYS_socketpair
    SAOFARA_DENY_SYSCALL(SYS_socketpair);
#endif
#ifdef SYS_connect
    SAOFARA_DENY_SYSCALL(SYS_connect);
#endif
#ifdef SYS_bind
    SAOFARA_DENY_SYSCALL(SYS_bind);
#endif
#ifdef SYS_listen
    SAOFARA_DENY_SYSCALL(SYS_listen);
#endif
#ifdef SYS_accept
    SAOFARA_DENY_SYSCALL(SYS_accept);
#endif
#ifdef SYS_accept4
    SAOFARA_DENY_SYSCALL(SYS_accept4);
#endif
#ifdef SYS_sendto
    SAOFARA_DENY_SYSCALL(SYS_sendto);
#endif
#ifdef SYS_sendmsg
    SAOFARA_DENY_SYSCALL(SYS_sendmsg);
#endif
#ifdef SYS_sendmmsg
    SAOFARA_DENY_SYSCALL(SYS_sendmmsg);
#endif
#ifdef SYS_recvfrom
    SAOFARA_DENY_SYSCALL(SYS_recvfrom);
#endif
#ifdef SYS_recvmsg
    SAOFARA_DENY_SYSCALL(SYS_recvmsg);
#endif
#ifdef SYS_recvmmsg
    SAOFARA_DENY_SYSCALL(SYS_recvmmsg);
#endif
#ifdef SYS_shutdown
    SAOFARA_DENY_SYSCALL(SYS_shutdown);
#endif
#ifdef SYS_setsockopt
    SAOFARA_DENY_SYSCALL(SYS_setsockopt);
#endif
#ifdef SYS_getsockopt
    SAOFARA_DENY_SYSCALL(SYS_getsockopt);
#endif
#ifdef SYS_getpeername
    SAOFARA_DENY_SYSCALL(SYS_getpeername);
#endif
#ifdef SYS_getsockname
    SAOFARA_DENY_SYSCALL(SYS_getsockname);
#endif
#ifdef SYS_ptrace
    SAOFARA_DENY_SYSCALL(SYS_ptrace);
#endif
#ifdef SYS_process_vm_readv
    SAOFARA_DENY_SYSCALL(SYS_process_vm_readv);
#endif
#ifdef SYS_process_vm_writev
    SAOFARA_DENY_SYSCALL(SYS_process_vm_writev);
#endif
#ifdef SYS_mount
    SAOFARA_DENY_SYSCALL(SYS_mount);
#endif
#ifdef SYS_umount2
    SAOFARA_DENY_SYSCALL(SYS_umount2);
#endif
#ifdef SYS_pivot_root
    SAOFARA_DENY_SYSCALL(SYS_pivot_root);
#endif
#ifdef SYS_chroot
    SAOFARA_DENY_SYSCALL(SYS_chroot);
#endif
#ifdef SYS_unshare
    SAOFARA_DENY_SYSCALL(SYS_unshare);
#endif
#ifdef SYS_setns
    SAOFARA_DENY_SYSCALL(SYS_setns);
#endif
#ifdef SYS_setuid
    SAOFARA_DENY_SYSCALL(SYS_setuid);
#endif
#ifdef SYS_setgid
    SAOFARA_DENY_SYSCALL(SYS_setgid);
#endif
#ifdef SYS_setreuid
    SAOFARA_DENY_SYSCALL(SYS_setreuid);
#endif
#ifdef SYS_setregid
    SAOFARA_DENY_SYSCALL(SYS_setregid);
#endif
#ifdef SYS_setresuid
    SAOFARA_DENY_SYSCALL(SYS_setresuid);
#endif
#ifdef SYS_setresgid
    SAOFARA_DENY_SYSCALL(SYS_setresgid);
#endif
#ifdef SYS_setgroups
    SAOFARA_DENY_SYSCALL(SYS_setgroups);
#endif
#ifdef SYS_capset
    SAOFARA_DENY_SYSCALL(SYS_capset);
#endif
#ifdef SYS_prctl
    SAOFARA_DENY_SYSCALL(SYS_prctl);
#endif
#ifdef SYS_seccomp
    SAOFARA_DENY_SYSCALL(SYS_seccomp);
#endif
#ifdef SYS_bpf
    SAOFARA_DENY_SYSCALL(SYS_bpf);
#endif
#ifdef SYS_perf_event_open
    SAOFARA_DENY_SYSCALL(SYS_perf_event_open);
#endif
#ifdef SYS_userfaultfd
    SAOFARA_DENY_SYSCALL(SYS_userfaultfd);
#endif
#ifdef SYS_io_uring_setup
    SAOFARA_DENY_SYSCALL(SYS_io_uring_setup);
#endif
#ifdef SYS_io_uring_enter
    SAOFARA_DENY_SYSCALL(SYS_io_uring_enter);
#endif
#ifdef SYS_io_uring_register
    SAOFARA_DENY_SYSCALL(SYS_io_uring_register);
#endif
#ifdef SYS_keyctl
    SAOFARA_DENY_SYSCALL(SYS_keyctl);
#endif
#ifdef SYS_add_key
    SAOFARA_DENY_SYSCALL(SYS_add_key);
#endif
#ifdef SYS_request_key
    SAOFARA_DENY_SYSCALL(SYS_request_key);
#endif
#ifdef SYS_open_by_handle_at
    SAOFARA_DENY_SYSCALL(SYS_open_by_handle_at);
#endif
#ifdef SYS_name_to_handle_at
    SAOFARA_DENY_SYSCALL(SYS_name_to_handle_at);
#endif
#ifdef SYS_fanotify_init
    SAOFARA_DENY_SYSCALL(SYS_fanotify_init);
#endif
#ifdef SYS_inotify_init
    SAOFARA_DENY_SYSCALL(SYS_inotify_init);
#endif
#ifdef SYS_inotify_init1
    SAOFARA_DENY_SYSCALL(SYS_inotify_init1);
#endif
#ifdef SYS_init_module
    SAOFARA_DENY_SYSCALL(SYS_init_module);
#endif
#ifdef SYS_finit_module
    SAOFARA_DENY_SYSCALL(SYS_finit_module);
#endif
#ifdef SYS_delete_module
    SAOFARA_DENY_SYSCALL(SYS_delete_module);
#endif
#ifdef SYS_kexec_load
    SAOFARA_DENY_SYSCALL(SYS_kexec_load);
#endif
#ifdef SYS_kexec_file_load
    SAOFARA_DENY_SYSCALL(SYS_kexec_file_load);
#endif
#ifdef SYS_reboot
    SAOFARA_DENY_SYSCALL(SYS_reboot);
#endif
#ifdef SYS_swapon
    SAOFARA_DENY_SYSCALL(SYS_swapon);
#endif
#ifdef SYS_swapoff
    SAOFARA_DENY_SYSCALL(SYS_swapoff);
#endif
#ifdef SYS_acct
    SAOFARA_DENY_SYSCALL(SYS_acct);
#endif
#ifdef SYS_settimeofday
    SAOFARA_DENY_SYSCALL(SYS_settimeofday);
#endif
#ifdef SYS_clock_settime
    SAOFARA_DENY_SYSCALL(SYS_clock_settime);
#endif
#ifdef SYS_clock_adjtime
    SAOFARA_DENY_SYSCALL(SYS_clock_adjtime);
#endif
#ifdef SYS_adjtimex
    SAOFARA_DENY_SYSCALL(SYS_adjtimex);
#endif

#undef SAOFARA_DENY_SYSCALL

    filter.push_back(BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW));

    sock_fprog program{};
    program.len = static_cast<unsigned short>(filter.size());
    program.filter = filter.data();

    if (syscall(
            SYS_seccomp,
            SECCOMP_SET_MODE_FILTER,
            0,
            &program
        ) != 0) {
        return errno;
    }

    return 0;
#else
    return ENOTSUP;
#endif
}

void child_setup(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy,
    int failure_fd
) {
    const auto fail = [&](SetupStage stage, int code) {
        const SetupFailure failure{stage, code};
        (void)write(failure_fd, &failure, sizeof(failure));
        _exit(127);
    };

    (void)setpgid(0, 0);

    const pid_t parent = getppid();
    if (prctl(PR_SET_PDEATHSIG, SIGKILL, 0, 0, 0) != 0) {
        fail(SetupStage::Child, errno);
    }

    if (getppid() != parent) {
        _exit(127);
    }

    (void)umask(077);
    close_unneeded_descriptors(failure_fd);

    if (!policy.working_directory.empty()) {
        if (chdir(policy.working_directory.c_str()) != 0) {
            fail(SetupStage::WorkingDirectory, errno);
        }
    }

    const bool isolate =
        policy.mode != SandboxMode::Disabled &&
        (policy.restrict_filesystem || policy.filter_syscalls);

    if (isolate) {
        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
            fail(SetupStage::Privileges, errno);
        }

        if (policy.restrict_filesystem) {
            const int filesystem_error = enable_landlock(
                std::filesystem::path(arguments[0]),
                policy.working_directory
            );

            if (filesystem_error != 0) {
                fail(SetupStage::Filesystem, filesystem_error);
            }
        }

        if (policy.filter_syscalls) {
            const int filter_error = install_seccomp_filter();

            if (filter_error != 0) {
                fail(SetupStage::SyscallFilter, filter_error);
            }
        }
    }

    std::vector<char*> argv;
    argv.reserve(arguments.size() + 1);

    for (const auto& argument : arguments) {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }

    argv.push_back(nullptr);

    // Apply address-space limits only once all setup allocations are done.
    const int limit_error = apply_resource_limits(policy);

    if (limit_error != 0) {
        fail(SetupStage::ResourceLimits, limit_error);
    }

    execvp(arguments[0].c_str(), argv.data());
    fail(SetupStage::Exec, errno);
}

#elif defined(__unix__) || defined(__APPLE__)

void child_setup_posix(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy,
    int failure_fd
) {
    const auto fail = [&](SetupStage stage, int code) {
        const SetupFailure failure{stage, code};
        (void)write(failure_fd, &failure, sizeof(failure));
        _exit(127);
    };

    (void)setpgid(0, 0);
    (void)umask(077);
    close_unneeded_descriptors(failure_fd);

    if (!policy.working_directory.empty()) {
        if (chdir(policy.working_directory.c_str()) != 0) {
            fail(SetupStage::WorkingDirectory, errno);
        }
    }

    std::vector<char*> argv;
    argv.reserve(arguments.size() + 1);

    for (const auto& argument : arguments) {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }

    argv.push_back(nullptr);

    const int limit_error = apply_resource_limits(policy);

    if (limit_error != 0) {
        fail(SetupStage::ResourceLimits, limit_error);
    }

    execvp(arguments[0].c_str(), argv.data());
    fail(SetupStage::Exec, errno);
}

#endif // __linux__ / POSIX

#if defined(__unix__) || defined(__APPLE__)

SandboxResult run_sandboxed_posix(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy,
    const SandboxCapabilities& capabilities
) {
    SandboxResult result;
    SandboxPolicy effective_policy = policy;

    if (effective_policy.mode == SandboxMode::BestEffort) {
        if (!capabilities.filesystem_restriction) {
            effective_policy.restrict_filesystem = false;
        }
        if (!capabilities.syscall_filter) {
            effective_policy.filter_syscalls = false;
        }
    }

    set_sandbox_metadata(result, capabilities, effective_policy);

    if (arguments.empty()) {
        result.error = "cannot start an empty command";
        return result;
    }

    if (effective_policy.timeout <= 0ms) {
        result.error = "process timeout must be positive";
        return result;
    }

    if (effective_policy.mode == SandboxMode::Required &&
        !capabilities.mandatory_satisfied) {
        result.error =
            "required native sandbox is unavailable: " +
            capabilities.detail;
        return result;
    }

    int error_pipe[2] = {-1, -1};

    if (pipe(error_pipe) != 0) {
        result.error = "cannot create process error pipe: " +
                       std::string(std::strerror(errno));
        return result;
    }

    int close_error = set_close_on_exec(error_pipe[0]);

    if (close_error == 0) {
        close_error = set_close_on_exec(error_pipe[1]);
    }

    if (close_error != 0) {
        (void)close(error_pipe[0]);
        (void)close(error_pipe[1]);
        result.error = "cannot configure process error pipe: " +
                       std::string(std::strerror(close_error));
        return result;
    }

    const pid_t process = fork();

    if (process < 0) {
        result.error = "cannot fork process: " +
                       std::string(std::strerror(errno));
        (void)close(error_pipe[0]);
        (void)close(error_pipe[1]);
        return result;
    }

    if (process == 0) {
        (void)close(error_pipe[0]);

#if defined(__linux__)
        child_setup(arguments, effective_policy, error_pipe[1]);
#else
        child_setup_posix(arguments, effective_policy, error_pipe[1]);
#endif
    }

    (void)close(error_pipe[1]);
    (void)setpgid(process, process);

    SetupFailure child_failure{};
    std::size_t received = 0;
    int read_error = 0;

    while (received < sizeof(child_failure)) {
        const ssize_t count = read(
            error_pipe[0],
            reinterpret_cast<char*>(&child_failure) + received,
            sizeof(child_failure) - received
        );

        if (count > 0) {
            received += static_cast<std::size_t>(count);
            continue;
        }

        if (count == 0) {
            break;
        }

        if (errno == EINTR) {
            continue;
        }

        read_error = errno;
        break;
    }

    (void)close(error_pipe[0]);

    if (read_error != 0) {
        signal_process_group(process, SIGKILL);
        int ignored_status = 0;
        (void)reap_process(process, ignored_status);
        result.error = "cannot read process startup status: " +
                       std::string(std::strerror(read_error));
        return result;
    }

    if (received == sizeof(child_failure)) {
        int ignored_status = 0;
        (void)reap_process(process, ignored_status);
        result.error = setup_failure_message(child_failure);
        return result;
    }

    const auto deadline =
        std::chrono::steady_clock::now() + effective_policy.timeout;

    while (true) {
        int status = 0;
        const pid_t waited = waitpid(process, &status, WNOHANG);

        if (waited == process) {
            SandboxResult child = status_result(status);
            child.backend = result.backend;
            child.isolation_degraded = result.isolation_degraded;
            return child;
        }

        if (waited < 0) {
            if (errno == EINTR) {
                continue;
            }

            const int wait_error = errno;
            signal_process_group(process, SIGKILL);
            int ignored_status = 0;
            (void)reap_process(process, ignored_status);
            result.error = "cannot wait for process: " +
                           std::string(std::strerror(wait_error));
            return result;
        }

        const auto now = std::chrono::steady_clock::now();
        const auto remaining = deadline - now;

        if (now >= deadline) {
            result.timed_out = true;
            signal_process_group(process, SIGTERM);

            const auto grace_deadline =
                now + effective_policy.termination_grace;
            bool exited = false;

            while (std::chrono::steady_clock::now() < grace_deadline) {
                const pid_t grace_waited = waitpid(process, &status, WNOHANG);

                if (grace_waited == process) {
                    exited = true;
                    break;
                }

                if (grace_waited < 0 && errno != EINTR) {
                    break;
                }

                std::this_thread::sleep_for(5ms);
            }

            if (!exited) {
                signal_process_group(process, SIGKILL);
                int final_status = 0;

                if (reap_process(process, final_status)) {
                    status = final_status;
                }
            }

            SandboxResult timed_out_result = status_result(status);
            timed_out_result.backend = result.backend;
            timed_out_result.isolation_degraded = result.isolation_degraded;
            timed_out_result.timed_out = true;
            timed_out_result.error =
                "process timed out after " +
                std::to_string(effective_policy.timeout.count()) + " ms";
            return timed_out_result;
        }

        const auto poll_interval =
            std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                10ms
            );
        std::this_thread::sleep_for(std::min(remaining, poll_interval));
    }
}

#endif // __unix__ || __APPLE__

#if defined(_WIN32)

std::wstring widen(std::string_view value) {
    if (value.empty()) {
        return {};
    }

    const int size = MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        nullptr,
        0
    );

    if (size <= 0) {
        return {};
    }

    std::wstring result(static_cast<std::size_t>(size), L'\0');
    (void)MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        value.data(),
        static_cast<int>(value.size()),
        result.data(),
        size
    );
    return result;
}

std::wstring quote_windows_argument(const std::wstring& argument) {
    const bool needs_quotes =
        argument.empty() ||
        argument.find_first_of(L" \t\n\v\"") != std::wstring::npos;

    if (!needs_quotes) {
        return argument;
    }

    std::wstring result = L"\"";
    std::size_t backslashes = 0;

    for (const wchar_t character : argument) {
        if (character == L'\\') {
            ++backslashes;
            continue;
        }

        if (character == L'"') {
            result.append(backslashes * 2 + 1, L'\\');
            result.push_back(L'"');
            backslashes = 0;
            continue;
        }

        result.append(backslashes, L'\\');
        backslashes = 0;
        result.push_back(character);
    }

    result.append(backslashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

std::wstring build_windows_command_line(
    const std::vector<std::string>& arguments
) {
    std::wstring command_line;

    for (const auto& argument : arguments) {
        if (!command_line.empty()) {
            command_line.push_back(L' ');
        }

        command_line += quote_windows_argument(widen(argument));
    }

    return command_line;
}

std::string windows_error_message(DWORD code) {
    return std::error_code(
        static_cast<int>(code),
        std::system_category()
    ).message();
}

SandboxResult run_sandboxed_windows(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy,
    const SandboxCapabilities& capabilities
) {
    SandboxResult result;
    result.backend = capabilities.backend;
    result.isolation_degraded =
        !capabilities.filesystem_restriction ||
        policy.mode == SandboxMode::Disabled ||
        (policy.mode == SandboxMode::BestEffort &&
         !capabilities.mandatory_satisfied);

    if (arguments.empty()) {
        result.error = "cannot start an empty command";
        return result;
    }

    if (policy.timeout <= 0ms) {
        result.error = "process timeout must be positive";
        return result;
    }

    if (policy.mode == SandboxMode::Required &&
        !capabilities.mandatory_satisfied) {
        result.error =
            "required native sandbox is unavailable: " +
            capabilities.detail;
        return result;
    }

    const std::wstring application = widen(arguments[0]);
    std::wstring command_line = build_windows_command_line(arguments);

    if (application.empty() || command_line.empty()) {
        result.error = "cannot encode process command line";
        return result;
    }

    HANDLE job = CreateJobObjectW(nullptr, nullptr);

    if (job == nullptr) {
        if (policy.mode == SandboxMode::Required) {
            result.error = "cannot create the process job object: " +
                           windows_error_message(GetLastError());
            return result;
        }
    } else {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION information{};
        information.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
            JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;

        if (policy.cpu_time_limit.count() > 0) {
            information.BasicLimitInformation.LimitFlags |=
                JOB_OBJECT_LIMIT_PROCESS_TIME;
            information.BasicLimitInformation
                .PerProcessUserTimeLimit.QuadPart =
                static_cast<LONGLONG>(policy.cpu_time_limit.count()) *
                10'000'000LL;
        }

        if (policy.memory_limit_bytes > 0) {
            information.BasicLimitInformation.LimitFlags |=
                JOB_OBJECT_LIMIT_PROCESS_MEMORY |
                JOB_OBJECT_LIMIT_JOB_MEMORY;
            const SIZE_T bytes = static_cast<SIZE_T>(
                std::min<std::uint64_t>(
                    policy.memory_limit_bytes,
                    std::numeric_limits<SIZE_T>::max()
                )
            );
            information.ProcessMemoryLimit = bytes;
            information.JobMemoryLimit = bytes;
        }

        if (policy.process_limit > 0) {
            information.BasicLimitInformation.LimitFlags |=
                JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
            information.BasicLimitInformation.ActiveProcessLimit =
                static_cast<DWORD>(policy.process_limit);
        }

        if (!SetInformationJobObject(
                job,
                JobObjectExtendedLimitInformation,
                &information,
                static_cast<DWORD>(sizeof(information))
            )) {
            const DWORD code = GetLastError();
            (void)CloseHandle(job);

            if (policy.mode == SandboxMode::Required) {
                result.error =
                    "cannot configure the process job object: " +
                    windows_error_message(code);
                return result;
            }

            job = nullptr;
        }
    }

    if (job != nullptr) {
        JOBOBJECT_BASIC_UI_RESTRICTIONS restrictions{};
        restrictions.UIRestrictionsClass =
            JOB_OBJECT_UILIMIT_DESKTOP |
            JOB_OBJECT_UILIMIT_DISPLAYSETTINGS |
            JOB_OBJECT_UILIMIT_EXITWINDOWS |
            JOB_OBJECT_UILIMIT_GLOBALATOMS |
            JOB_OBJECT_UILIMIT_HANDLES |
            JOB_OBJECT_UILIMIT_READCLIPBOARD |
            JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS |
            JOB_OBJECT_UILIMIT_WRITECLIPBOARD;

        if (!SetInformationJobObject(
                job,
                JobObjectBasicUIRestrictions,
                &restrictions,
                static_cast<DWORD>(sizeof(restrictions))
            ) && policy.mode == SandboxMode::Required) {
            const DWORD code = GetLastError();
            (void)CloseHandle(job);
            result.error = "cannot apply job UI restrictions: " +
                           windows_error_message(code);
            return result;
        }
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION process{};

    const std::wstring working_directory =
        policy.working_directory.empty()
            ? std::wstring{}
            : policy.working_directory.wstring();

    if (!CreateProcessW(
            application.c_str(),
            command_line.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_SUSPENDED | CREATE_NO_WINDOW,
            nullptr,
            policy.working_directory.empty()
                ? nullptr
                : working_directory.c_str(),
            &startup,
            &process
        )) {
        const DWORD code = GetLastError();

        if (job != nullptr) {
            (void)CloseHandle(job);
        }

        result.error = "cannot start process executable: " +
                       windows_error_message(code);
        return result;
    }

    if (job != nullptr && !AssignProcessToJobObject(job, process.hProcess)) {
        const DWORD code = GetLastError();

        if (policy.mode == SandboxMode::Required) {
            (void)TerminateProcess(process.hProcess, 1);
            (void)WaitForSingleObject(process.hProcess, INFINITE);
            (void)CloseHandle(process.hThread);
            (void)CloseHandle(process.hProcess);
            (void)CloseHandle(job);
            result.error = "cannot assign the process to its job object: " +
                           windows_error_message(code);
            return result;
        }

        (void)CloseHandle(job);
        job = nullptr;
        result.isolation_degraded = true;
    }

    if (ResumeThread(process.hThread) == static_cast<DWORD>(-1)) {
        const DWORD code = GetLastError();

        if (job != nullptr) {
            (void)TerminateJobObject(job, 1);
        } else {
            (void)TerminateProcess(process.hProcess, 1);
        }

        (void)WaitForSingleObject(process.hProcess, INFINITE);
        (void)CloseHandle(process.hThread);
        (void)CloseHandle(process.hProcess);

        if (job != nullptr) {
            (void)CloseHandle(job);
        }

        result.error = "cannot resume process: " +
                       windows_error_message(code);
        return result;
    }

    const auto timeout = static_cast<DWORD>(std::min<std::uint64_t>(
        static_cast<std::uint64_t>(policy.timeout.count()),
        static_cast<std::uint64_t>(INFINITE - 1)
    ));
    const DWORD waited = WaitForSingleObject(process.hProcess, timeout);

    if (waited == WAIT_TIMEOUT) {
        result.timed_out = true;

        if (job != nullptr) {
            (void)TerminateJobObject(job, 1);
        } else {
            (void)TerminateProcess(process.hProcess, 1);
        }

        (void)WaitForSingleObject(process.hProcess, INFINITE);
    } else if (waited != WAIT_OBJECT_0) {
        const DWORD code = GetLastError();

        if (job != nullptr) {
            (void)TerminateJobObject(job, 1);
        } else {
            (void)TerminateProcess(process.hProcess, 1);
        }

        (void)WaitForSingleObject(process.hProcess, INFINITE);
        (void)CloseHandle(process.hThread);
        (void)CloseHandle(process.hProcess);

        if (job != nullptr) {
            (void)CloseHandle(job);
        }

        result.error = "cannot wait for process: " +
                       windows_error_message(code);
        return result;
    }

    DWORD exit_code = 1;
    const bool has_exit_code = GetExitCodeProcess(
        process.hProcess,
        &exit_code
    ) != 0;
    const DWORD exit_code_error = has_exit_code ? 0 : GetLastError();

    (void)CloseHandle(process.hThread);
    (void)CloseHandle(process.hProcess);

    if (job != nullptr) {
        (void)CloseHandle(job);
    }

    if (!has_exit_code) {
        result.error = "cannot read process exit status: " +
                       windows_error_message(exit_code_error);
        return result;
    }

    result.launched = true;
    result.exit_code = static_cast<int>(exit_code);

    if (result.timed_out) {
        result.error = "process timed out after " +
                       std::to_string(policy.timeout.count()) + " ms";
    }

    return result;
}

#endif // _WIN32

} // namespace

SandboxCapabilities probe_sandbox() {
    SandboxCapabilities capabilities;

#if defined(__linux__)
    capabilities.resource_limits = true;
    capabilities.process_containment = true;
#if defined(__x86_64__) || defined(__aarch64__)
    capabilities.syscall_filter = seccomp_available();
#endif
    const long abi = landlock_abi();
    capabilities.filesystem_restriction = abi >= 4;
    capabilities.backend = capabilities.filesystem_restriction
        ? (capabilities.syscall_filter
               ? "linux-landlock-seccomp"
               : "linux-landlock")
        : "linux-resource-limits";
    capabilities.detail =
        "Landlock ABI " + std::to_string(abi) +
        (capabilities.syscall_filter
             ? ", seccomp denylist"
             : ", seccomp unavailable") +
        ", process group containment, rlimits";
    capabilities.mandatory_satisfied =
        capabilities.filesystem_restriction &&
        capabilities.syscall_filter &&
        capabilities.process_containment &&
        capabilities.resource_limits;
#elif defined(_WIN32)
    capabilities.resource_limits = true;
    capabilities.process_containment = true;
    capabilities.mandatory_satisfied = true;
    capabilities.backend = "windows-job-object";
    capabilities.detail =
        "Job Object limits and descendant containment; no filesystem or "
        "syscall sandbox";
#elif defined(__unix__) || defined(__APPLE__)
    capabilities.resource_limits = true;
    capabilities.process_containment = true;
    capabilities.backend = "posix-resource-limits";
    capabilities.detail =
        "POSIX rlimits and process group containment; no filesystem or "
        "syscall sandbox";
    capabilities.mandatory_satisfied = false;
#else
    capabilities.backend = "none";
    capabilities.detail = "process execution is not supported";
    capabilities.mandatory_satisfied = false;
#endif

    return capabilities;
}

SandboxResult run_sandboxed(
    const std::vector<std::string>& arguments,
    const SandboxPolicy& policy
) {
    const SandboxCapabilities capabilities = probe_sandbox();

#if defined(__unix__) || defined(__APPLE__)
    return run_sandboxed_posix(arguments, policy, capabilities);
#elif defined(_WIN32)
    return run_sandboxed_windows(arguments, policy, capabilities);
#else
    SandboxResult result;
    result.backend = capabilities.backend;
    result.error = "process execution is not supported on this platform";
    return result;
#endif
}

} // namespace saofara::backend
