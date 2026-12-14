#include <sys/socket.h>
int receive(int fd, mmsghdr* m) { return recvmmsg(fd, m, 32, MSG_DONTWAIT, nullptr); }
