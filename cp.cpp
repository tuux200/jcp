#include <iostream>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <string>
#include <cerrno>
#include <system_error>

enum class Result {
  Ok,
  Error,
  SameFile,
  NotRegular,
  SourceMissing,
  DestMissing,
  DestExists
};

class C {
private:
  int fd_ = -1;
  struct stat st_from;
  struct stat st_to;
public:
  C() = default;
  C(const C&) = delete;
  C& operator=(const C&) = delete;

  Result checkPaths(const char *path_from, const char *path_to) {
    int stat_f = stat(path_from, &st_from);

    if (stat_f == -1) {
      std::error_code ec(errno, std::system_category());
      std::cerr << "Error stat source " << ec.message() << '\n';
      return Result::SourceMissing;
    }

    if (!S_ISREG(st_from.st_mode)) {
      std::cerr << "source is not a reg file\n";
      return Result::NotRegular;
    }

    int stat_t = stat(path_to, &st_to);

    if (stat_t == -1) {
      std::error_code ec(errno, std::system_category());

      if (errno == ENOENT) {
        return Result::DestMissing;
      } else {
        std::cerr << "Error stat dest " << ec.message() << '\n';
        return Result::Error;
      }
    }

    if (!S_ISREG(st_to.st_mode)) {
      std::cerr << "dest is not a reg file\n";
      return Result::NotRegular;
    }

    if (st_from.st_dev == st_to.st_dev && st_from.st_ino == st_to.st_ino) {
      return Result::SameFile;
    }

    return Result::Ok;
  }

  Result fopen_read(const char *path) {
    if (fd_ != -1) {
      std::cerr << "This resource has already opened\n";
      return Result::Error;
    }

    fd_ = open(path, O_RDONLY);

    if (fd_ == -1) {
      std::error_code ec(errno, std::system_category());
      std::cerr << "Error open " << ec.message() << '\n';
      return Result::Error;
    }

    if (fstat(fd_, &st_from) == -1) {
      std::error_code ec(errno, std::system_category());
      std::cerr << "Error fstat source " << ec.message() << '\n';
      close(fd_);
      fd_ = -1;
      return Result::Error;
    }

    if (!S_ISREG(st_from.st_mode)) {
      std::cerr << "source is not a reg file\n";
      close(fd_);
      fd_ = -1;
      return Result::NotRegular;
    }

    return Result::Ok;
  }

  Result fopen_write(const char *path_to, const char *path_from) {
    if (fd_ != -1) {
      std::cerr << "This resource has already opened\n";
      return Result::Error;
    }

    Result check = checkPaths(path_from, path_to);

    if (check == Result::SameFile) {
      std::cerr << "source and destination are the same file\n";
      return Result::SameFile;
    }
    if (check != Result::Ok && check != Result::DestMissing) {
      return check;
    }

    fd_ = open(path_to, O_WRONLY | O_CREAT | O_TRUNC, 0644);

    if (fd_ == -1) {
      std::error_code ec(errno, std::system_category());
      std::cerr << "Open error " << ec.message() << '\n';
      return Result::Error;
    }

    return Result::Ok;
  }

  int get_fd() const { return fd_; }

  ~C() {
    if (fd_ != -1) {
      close(fd_);
    }
  }
};

bool fcp(int from_fd, int to_fd) {
    char buf[4096];

    while (true) {
        ssize_t r = read(from_fd, buf, sizeof(buf));

        if (r == 0) {
            break;
        }
        if (r == -1) {
            if (errno == EINTR) {
                continue;
            }
            std::error_code ec(errno, std::system_category());
            std::cerr << "Read error " << ec.message() << '\n';
            return false;
        }

        ssize_t written = 0;
        while (written < r) {
            ssize_t w = write(to_fd, buf + written, static_cast<size_t>(r - written));

            if (w > 0) {
                written += w;
            } else if (w == -1) {
                int saved_errno = errno;
                if (saved_errno == EINTR) {
                    continue;
                }
                std::error_code ec(saved_errno, std::system_category());
                std::cerr << "Write error " << ec.message() << '\n';
                return false;
            } else {
                std::cerr << "Write error: w == 0\n";
                return false;
            }
        }
    }

    return true;
}

int main(int argc, const char *argv[]) {
  if (argc != 3) {
    std::cerr << "Usage " << "cp <file path> <file path>" << '\n';
    return 1;
  }

  C c_f;
  C c_t;

  // from - argv[1] to - argv[2]

  if (c_f.fopen_read(argv[1]) != Result::Ok) {
    return 1;
  }

  if (c_t.fopen_write(argv[2], argv[1]) != Result::Ok) {
    return 1;
  }

  int from_fd = c_f.get_fd();
  int to_fd = c_t.get_fd();

  if (!fcp(from_fd, to_fd)) {
    return 1;
  }

  return 0;
}
