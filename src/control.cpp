#include "control.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <thread>
#include "common.h"
#include "engine.h"

namespace control {
namespace {
std::thread gThread;
std::atomic<bool> gStop{false};
int gListenFd = -1;
int gWake[2] = {-1, -1};
std::function<std::string(const std::string&)> gCommand;

bool makeAddr(sockaddr_un& a) {
    const std::string p = socketPath();
    if (p.size() >= sizeof a.sun_path) return false;
    std::memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    std::memcpy(a.sun_path, p.c_str(), p.size());
    return true;
}

void serve(int fd) {
    std::string buf;
    char tmp[512];
    for (;;) {
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 5000) <= 0) return;
        ssize_t n = read(fd, tmp, sizeof tmp);
        if (n <= 0) return;
        buf.append(tmp, (size_t)n);
        if (buf.size() > 1 << 16) return;
        size_t nl;
        while ((nl = buf.find('\n')) != std::string::npos) {
            std::string line = buf.substr(0, nl);
            buf.erase(0, nl + 1);
            if (line.compare(0, 4, "pos ") == 0) {
                char* end;
                double x = std::strtod(line.c_str() + 4, &end);
                double y = std::strtod(end, nullptr);
                engine::feed((float)x, (float)y);
                continue;  // no reply: this is called hundreds of times a second
            }
            if (line.compare(0, 6, "click ") == 0) {  // click left | right, for the extensions
                engine::feedClick(line.compare(6, 5, "right") == 0);
                continue;
            }
            std::string reply = gCommand ? gCommand(line) : "error: not ready";
            reply += '\n';
            if (write(fd, reply.data(), reply.size()) < 0) return;
        }
    }
}
}  // namespace

std::string socketPath() { return app::runtimeDir() + "/cursor-trailblazer.sock"; }

bool send(const std::string& line, std::string& reply) {
    sockaddr_un a;
    if (!makeAddr(a)) return false;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    if (connect(fd, (sockaddr*)&a, sizeof a) != 0) { ::close(fd); return false; }
    std::string out = line + "\n";
    if (write(fd, out.data(), out.size()) < 0) { ::close(fd); return false; }
    reply.clear();
    pollfd p{fd, POLLIN, 0};
    if (poll(&p, 1, 3000) > 0) {
        char buf[1024];
        ssize_t n = read(fd, buf, sizeof buf);
        if (n > 0) reply.assign(buf, (size_t)n);
    }
    while (!reply.empty() && reply.back() == '\n') reply.pop_back();
    ::close(fd);
    return true;
}

bool listen(std::function<std::string(const std::string&)> command) {
    std::string r;
    if (send("ping", r)) return false;  // someone answers: already running
    sockaddr_un a;
    if (!makeAddr(a)) return false;
    unlink(a.sun_path);  // stale, from a crash
    gListenFd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (gListenFd < 0) return false;
    umask(0077);
    if (bind(gListenFd, (sockaddr*)&a, sizeof a) != 0 || ::listen(gListenFd, 8) != 0) {
        ::close(gListenFd);
        gListenFd = -1;
        return false;
    }
    if (pipe2(gWake, O_CLOEXEC) != 0) return false;
    gCommand = std::move(command);
    gStop = false;
    gThread = std::thread([] {
        for (;;) {
            pollfd p[2] = {{gListenFd, POLLIN, 0}, {gWake[0], POLLIN, 0}};
            if (poll(p, 2, -1) < 0) continue;
            if (p[1].revents) return;
            if (p[0].revents) {
                int c = accept4(gListenFd, nullptr, nullptr, SOCK_CLOEXEC);
                if (c >= 0) std::thread([c] { serve(c); ::close(c); }).detach();
            }
        }
    });
    return true;
}

void stop() {
    if (gListenFd < 0) return;
    if (write(gWake[1], "x", 1) < 0) {}
    gThread.join();
    ::close(gListenFd);
    ::close(gWake[0]);
    ::close(gWake[1]);
    gListenFd = -1;
    unlink(socketPath().c_str());
}

}  // namespace control
