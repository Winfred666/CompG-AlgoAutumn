#include "pomni.hpp"
#include "reference.hpp"
#include "visibility.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

using Clock = std::chrono::steady_clock;

struct Progress {
    double seconds;
    int known, five;
};

int main(int argc, char** argv) {
    if (argc != 6) return 1;
    Pomni figure(std::stoi(argv[1]));
    int n = std::stoi(argv[2]), budget = std::stoi(argv[5]);
    Camera view{std::stod(argv[3]),std::stod(argv[4])};
    const auto& scene = figure.model.patches;
    auto curves = figure.model.curves(n);
    int total = curves.size()*steps;
    auto buffer = mmap(nullptr,sizeof(Progress)+total,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
    if (buffer == MAP_FAILED) return 1;
    auto& run = *new(buffer) Progress{};
    char* answer = reinterpret_cast<char*>(&run+1);
    std::fill_n(answer,total,'?');
    pid_t pid = fork();
    if (pid < 0) return 1;
    if (pid == 0) {
        auto start = Clock::now();
        alarm(budget);
        for (const auto& curve : curves) {
            for (int i = 0; i < steps; ++i) {
                auto p = curve.sample((i+.5)/steps);
#ifdef DENSE_B2
                bool value = visible(p,scene,view,n+1);
#else
                bool value = visible(p,scene,view);
#endif
                double t = std::chrono::duration<double>(Clock::now()-start).count();
                if (t > budget) _exit(124);
                answer[run.known++] = value ? '1' : '0';
                if (t <= 5) ++run.five;
                run.seconds = t;
            }
        }
        _exit(0);
    }
    int status;
    if (waitpid(pid,&status,0) < 0) return 1;
    bool timeout = WIFSIGNALED(status) ? WTERMSIG(status)==SIGALRM : WEXITSTATUS(status)==124;
    bool complete = status==0 && run.known==total;
    std::cout << (complete ? "complete" : timeout ? "timeout" : "failed") << ' '
              << std::setprecision(12) << (timeout ? budget : run.seconds) << ' ' << run.five << ' ';
    std::cout.write(answer,total) << '\n';
    munmap(buffer,sizeof(Progress)+total);
}
