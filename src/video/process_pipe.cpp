#include "video/process_pipe.hpp"

#include <cstdlib>
#include <stdexcept>

#ifndef _WIN32
#include <csignal>
#include <pthread.h>
#include <sys/wait.h>
#endif

namespace video
{
    namespace
    {
        // Returns the command in the form the system shell has to receive it.
        std::string for_shell(const std::string &commands)
        {
#ifdef _WIN32
            // _popen and std::system run "cmd.exe /c <command>". If <command> starts with a quote,
            // cmd.exe removes the first and the last quote of the whole line, which breaks a quoted
            // program path. One extra pair of quotes around everything absorbs that.
            return "\"" + commands + "\"";
#else
            return commands;
#endif
        }

        int exit_code_from(int status)
        {
#ifdef _WIN32
            return status;
#else
            // On POSIX the value packs the exit code together with signal information.
            return (status != -1 && WIFEXITED(status)) ? WEXITSTATUS(status) : -1;
#endif
        }

        class SigpipeGuard
        {
#ifndef _WIN32
        public:
            SigpipeGuard()
            {
                sigemptyset(&sigpipe_);
                sigaddset(&sigpipe_, SIGPIPE);
                was_pending_ = is_pending();
                pthread_sigmask(SIG_BLOCK, &sigpipe_, &old_mask_);
            }

            ~SigpipeGuard()
            {
                if (!was_pending_ && is_pending())
                {
                    int signal = 0;
                    sigwait(&sigpipe_, &signal);
                }
                pthread_sigmask(SIG_SETMASK, &old_mask_, nullptr);
            }

            SigpipeGuard(const SigpipeGuard &) = delete;
            SigpipeGuard &operator=(const SigpipeGuard &) = delete;

        private:
            static bool is_pending()
            {
                sigset_t pending;
                sigemptyset(&pending);
                sigpending(&pending);
                return sigismember(&pending, SIGPIPE) == 1;
            }

            sigset_t sigpipe_;
            sigset_t old_mask_;
            bool was_pending_ = false;
#endif
        };
    }

    std::string quote_arg(const std::string &arg)
    {
#ifdef _WIN32
        if (arg.find('"') != std::string::npos)
            throw std::invalid_argument("quote_arg: argument must not contain a double quote: " + arg);
        return "\"" + arg + "\"";
#else
        // Inside single quotes the shell takes everything literally, except a single quote
        // itself, which has to be written as '\''.
        std::string quoted = "'";
        for (char c : arg)
        {
            if (c == '\'')
                quoted += "'\\''";
            else
                quoted += c;
        }
        quoted += "'";
        return quoted;
#endif
    }

    int run_command(const std::string &commands, bool discard_output)
    {
        std::string full = commands;
        if (discard_output)
        {
#ifdef _WIN32
            full += " > NUL 2>&1";
#else
            full += " > /dev/null 2>&1";
#endif
        }
        return exit_code_from(std::system(for_shell(full).c_str()));
    }

    ProcessPipe::ProcessPipe(const std::string &commands, PipeMode mode)
    {
#ifdef _WIN32
        // "wb" = write, binary. In text mode Windows would insert a 0x0D byte before every
        // 0x0A byte, which corrupts pixel data.
        pipe_ = _popen(for_shell(commands).c_str(), mode == PipeMode::read ? "rb" : "wb");
#else
        pipe_ = popen(for_shell(commands).c_str(), mode == PipeMode::read ? "r" : "w");
#endif
        if (!pipe_)
            throw std::runtime_error("ProcessPipe: failed to open pipe");
    }

    ProcessPipe::~ProcessPipe()
    {
        close(); // close() does not throw, so this is safe in a destructor
    }

    void ProcessPipe::write(const void *data, std::size_t size)
    {
        if (!pipe_)
            throw std::runtime_error("ProcessPipe: write after close");
        [[maybe_unused]] const SigpipeGuard guard{};
        const std::size_t written = std::fwrite(data, 1, size, pipe_);
        if (written != size)
            throw std::runtime_error("ProcessPipe: the process stopped reading its input");
    }

    std::size_t ProcessPipe::read(void *data, std::size_t size)
    {
        if (!pipe_)
            return 0;
        return std::fread(data, 1, size, pipe_);
    
    }

    int ProcessPipe::close()
    {
        if (!pipe_)
            return exit_code_;

        std::FILE *pipe = pipe_;
        pipe_ = nullptr; // mark as closed first, so a second call returns early
        [[maybe_unused]] const SigpipeGuard guard{};
#ifdef _WIN32
        exit_code_ = exit_code_from(_pclose(pipe));
#else
        exit_code_ = exit_code_from(pclose(pipe));
#endif
        return exit_code_;
    }
}
