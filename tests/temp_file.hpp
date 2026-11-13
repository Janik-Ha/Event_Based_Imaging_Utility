#pragma once

#include <filesystem>
#include <fstream>
#include <random>
#include <string>

// Writes `content` to a uniquely named file in the temp directory and deletes it on destruction.
// Opened in binary mode so "\r\n" in the content is written exactly as given.
class TempFile
{
public:
    explicit TempFile(const std::string &content, const std::string &extension = ".csv")
    {
        std::random_device rd;
        std::mt19937_64 gen(rd());
        path_ = std::filesystem::temp_directory_path() /
                ("ebi_test_" + std::to_string(gen()) + extension);
        std::ofstream out(path_, std::ios::binary);
        out << content;
    }

    ~TempFile()
    {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }

    TempFile(const TempFile &) = delete;
    TempFile &operator=(const TempFile &) = delete;

    const std::filesystem::path &path() const { return path_; }

private:
    std::filesystem::path path_;
};
