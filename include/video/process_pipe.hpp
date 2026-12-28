#pragma once

#include <cstddef>
#include <cstdio>
#include <string>

namespace video
{
    // Puts quotes around one command-line argument (a path, a filter expression) so that
    // spaces and special characters inside it reach the program unchanged.
    // On Windows the argument must not contain a double quote (throws std::invalid_argument).
    std::string quote_arg(const std::string &arg);

    // Runs a command through the system shell, waits for it and returns its exit code
    // (0 normally means success). With discard_output the program's output is thrown away.
    int run_command(const std::string &commands, bool discard_output = false);

    enum class PipeMode
    {
        read,  // The pipe is connected to the command's standard output.
        write, // The pipe is connected to the command's standard input.
    };

    // Starts a command through the system shell with a pipe connected to its standard input.
    // Every byte given to write() arrives, unchanged, on the command's stdin.
    class ProcessPipe
    {
    public:
        // Throws std::runtime_error if the shell cannot be started. A command that does not
        // exist still "starts" (the shell runs, then fails): that shows up in close().
        explicit ProcessPipe(const std::string &commands, PipeMode mode = PipeMode::write);

        // Closes the pipe if it is still open. Never throws; call close() to see the exit code.
        ~ProcessPipe();

        // A pipe is a unique resource, so it cannot be copied.
        ProcessPipe(const ProcessPipe &) = delete;
        ProcessPipe &operator=(const ProcessPipe &) = delete;

        // Throws std::runtime_error if the process no longer reads its input (usually: it exited).
        void write(const void *data, std::size_t size);

        std::size_t read(void *data, std::size_t size);

        // Closes the pipe, waits for the process to finish and returns its exit code.
        // Safe to call more than once: later calls return the same code.
        int close();

    private:
        std::FILE *pipe_ = nullptr;
        int exit_code_ = 0;
    };
}
