#include <pthread.h>

// GenMC runs such a program itself and needs its threads
void* idle(void*) { return nullptr; }

int main() {
    pthread_t thread;
    pthread_create(&thread, nullptr, idle, nullptr);
    return pthread_join(thread, nullptr);
}
