// main.cpp in the server's zip: a host that compiles and starts C++ by itself (Bot-Hosting) starts the ready-made program with it.
#include <cstdio>
#include <unistd.h>
int main() {
    const char* where[] = {"./start.sh", "/home/container/start.sh"};
    for (const char* f : where) if (!access(f, R_OK)) execl("/bin/sh", "sh", f, (char*)nullptr);
    perror("start.sh"); return 1;
}
