#include "control.hpp"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace afx {
namespace {

bool sendAll(int fd, const std::string& data)
{
    size_t offset = 0;
    while (offset < data.size()) {
        const ssize_t written = send(fd, data.data() + offset, data.size() - offset, MSG_NOSIGNAL);
        if (written > 0) {
            offset += static_cast<size_t>(written);
            continue;
        }
        if (written < 0 && errno == EINTR) {
            continue;
        }
        return false;
    }
    return true;
}

void handleClient(int fd, const std::string& request,
                  const std::function<std::string()>& statusProvider,
                  const std::atomic<bool>& stop)
{
    const bool watch = request.rfind("WATCH", 0) == 0;
    do {
        std::string payload = statusProvider();
        if (payload.empty() || !sendAll(fd, payload + "\n")) {
            break;
        }
        if (!watch) {
            break;
        }
        for (int i = 0; i < 10 && !stop.load(std::memory_order_relaxed); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    } while (!stop.load(std::memory_order_relaxed));
    close(fd);
}

}

void controlServerLoop(const std::string& socketPath,
                       std::function<std::string()> statusProvider,
                       const std::atomic<bool>& stop,
                       Logger& logger)
{
    prctl(PR_SET_NAME, "[AFX/Control]", 0, 0, 0);
    sockaddr_un address{};
    if (socketPath.size() >= sizeof(address.sun_path)) {
        logger.error("控制 Socket 路径过长", "control socket path too long");
        return;
    }

    unlink(socketPath.c_str());
    const int server = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (server < 0) {
        logger.error("创建控制 Socket 失败: " + std::string(std::strerror(errno)),
                     "failed to create control socket: " + std::string(std::strerror(errno)));
        return;
    }

    address.sun_family = AF_UNIX;
    std::strncpy(address.sun_path, socketPath.c_str(), sizeof(address.sun_path) - 1);
    if (bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        logger.error("绑定控制 Socket 失败: " + std::string(std::strerror(errno)),
                     "failed to bind control socket: " + std::string(std::strerror(errno)));
        close(server);
        return;
    }
    chmod(socketPath.c_str(), 0600);
    chown(socketPath.c_str(), 0, 0);
    if (listen(server, 4) != 0) {
        logger.error("监听控制 Socket 失败: " + std::string(std::strerror(errno)),
                     "failed to listen on control socket: " + std::string(std::strerror(errno)));
        close(server);
        unlink(socketPath.c_str());
        return;
    }

    logger.info("控制 Socket 已启动: " + socketPath, "control socket ready: " + socketPath);

    while (!stop.load(std::memory_order_relaxed)) {
        pollfd descriptor{};
        descriptor.fd = server;
        descriptor.events = POLLIN;
        const int result = poll(&descriptor, 1, 500);
        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (result == 0) {
            continue;
        }
        const int client = accept(server, nullptr, nullptr);
        if (client < 0) {
            continue;
        }
        char buffer[64] = {};
        const ssize_t length = read(client, buffer, sizeof(buffer) - 1);
        std::string request;
        if (length > 0) {
            request.assign(buffer, static_cast<size_t>(length));
        }
        handleClient(client, request, statusProvider, stop);
    }

    close(server);
    unlink(socketPath.c_str());
    logger.info("控制 Socket 已停止", "control socket stopped");
}

int runControlClient(const std::string& socketPath, bool watch)
{
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return 1;
    }
    sockaddr_un address{};
    if (socketPath.size() >= sizeof(address.sun_path)) {
        close(fd);
        return 1;
    }
    address.sun_family = AF_UNIX;
    std::strncpy(address.sun_path, socketPath.c_str(), sizeof(address.sun_path) - 1);
    if (connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        close(fd);
        return 2;
    }

    const std::string request = watch ? "WATCH\n" : "STATUS\n";
    if (!sendAll(fd, request)) {
        close(fd);
        return 3;
    }

    char buffer[4096];
    while (true) {
        const ssize_t length = read(fd, buffer, sizeof(buffer));
        if (length > 0) {
            const ssize_t written = write(STDOUT_FILENO, buffer, static_cast<size_t>(length));
            if (written < 0) {
                break;
            }
            continue;
        }
        if (length < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    close(fd);
    return 0;
}

}
