#include "socket_message.hpp"

#include <cerrno>
#include <cstdio>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

ssize_t read_from_socket(int socket, char* message, std::size_t message_max_size, int flags) {
    
    if(flags == 1){flags = MSG_DONTWAIT;}
    else if(flags == 2){flags = MSG_PEEK;}
    else if(flags == 3){flags = MSG_WAITALL;}
    else {flags = 0;}
    const ssize_t bytes_read = recv(socket, message, message_max_size, flags);
    if (bytes_read == -1) {
        if ((flags & MSG_DONTWAIT) && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return -2;
        }
        perror("Read failed");
        return -1;
    }
    if (bytes_read == 0) {
        return 0;
    }
    return bytes_read;
}

ssize_t write_to_socket(int socket, const std::string& message, int flags) {
    if (flags == 1) {
        flags = MSG_DONTWAIT;
    } else if (flags == 2) {
        flags = MSG_PEEK;
    } else if (flags == 3) {
        flags = MSG_WAITALL;
    } else {
        flags = 0;
    }

    const ssize_t bytes_written =
        send(socket, message.c_str(), message.length(), flags | MSG_NOSIGNAL);
    if (bytes_written < 0 ||
        static_cast<std::size_t>(bytes_written) < message.length()) {
        perror("Write failed");
        return false;
    }
    return true;
}